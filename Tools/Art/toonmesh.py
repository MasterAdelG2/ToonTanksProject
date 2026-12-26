"""A tiny low-poly modelling kit. Pure Python, no Unreal needed, so models can be previewed from a terminal.

A Model is a list of convex parts. Every part is flat shaded and gets its own ink outline: a slightly
bigger copy turned inside out, which costs a phone no extra shader work.

Axes are Unreal's: X forward, Y right, Z up, in centimetres.
"""

import math
import random

INK = (22, 26, 46)


class Paint:
    """A fixed colour, or the player's own colour (team=True) with an optional shade."""

    def __init__(self, rgb=(255, 255, 255), team=False, shade=1.0):
        self.rgb = tuple(max(0, min(255, c * shade)) for c in rgb)
        self.team = team


def team(shade=1.0):
    """The player's colour. White becomes that colour in the material, grey a darker version of it."""
    return Paint((255, 255, 255), True, shade)


def rgb(r, g, b):
    return Paint((r, g, b))


def _sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def _cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def _dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def _norm(a):
    length = math.sqrt(_dot(a, a)) or 1.0
    return (a[0] / length, a[1] / length, a[2] / length)


class Part:
    def __init__(self, faces, paint, outline=True, top=None, smooth=False):
        """faces: polygons as lists of points. top: another paint for faces that look up."""
        self.faces = faces
        self.paint = paint
        self.top = top
        self.outline = outline
        self.smooth = smooth

    def move(self, x=0, y=0, z=0):
        self.faces = [[(p[0] + x, p[1] + y, p[2] + z) for p in f] for f in self.faces]
        return self

    def turn(self, yaw=0, pitch=0, roll=0, about=(0, 0, 0)):
        """Degrees. Positive pitch lifts +X, positive yaw turns +X towards +Y."""
        cy, sy = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        cp, sp = math.cos(math.radians(pitch)), math.sin(math.radians(pitch))
        cr, sr = math.cos(math.radians(roll)), math.sin(math.radians(roll))

        def rot(p):
            x, y, z = p[0] - about[0], p[1] - about[1], p[2] - about[2]
            y, z = y * cr - z * sr, y * sr + z * cr
            x, z = x * cp - z * sp, x * sp + z * cp
            x, y = x * cy - y * sy, x * sy + y * cy
            return (x + about[0], y + about[1], z + about[2])

        self.faces = [[rot(p) for p in f] for f in self.faces]
        return self

    def center(self):
        pts = [p for f in self.faces for p in f]
        n = len(pts)
        return (sum(p[0] for p in pts) / n, sum(p[1] for p in pts) / n, sum(p[2] for p in pts) / n)

    def triangles(self):
        """Yields (a, b, c, normal), wound the way Unreal wants, facing away from the middle of the part."""
        mid = self.center()
        for face in self.faces:
            for i in range(1, len(face) - 1):
                a, b, c = face[0], face[i], face[i + 1]
                n = _cross(_sub(c, a), _sub(b, a))
                if _dot(n, n) < 1e-8:
                    continue
                if _dot(n, _sub(a, mid)) < 0:
                    b, c = c, b
                    n = (-n[0], -n[1], -n[2])
                yield a, b, c, _norm(n)


def box(size, paint, bevel=0.0, taper=(1.0, 1.0), **kw):
    """Stands on Z=0. bevel cuts the vertical edges and the top rim, taper narrows the top."""
    sx, sy, sz = size
    if bevel <= 0:
        t = [(sx / 2 * a, sy / 2 * b) for a, b in ((1, 1), (-1, 1), (-1, -1), (1, -1))]
        return prism(t, sz, paint, taper=taper, **kw)
    b = min(bevel, sx / 2.01, sy / 2.01)
    x, y = sx / 2, sy / 2
    outline = [(x, y - b), (x - b, y), (-x + b, y), (-x, y - b), (-x, -y + b), (-x + b, -y), (x - b, -y), (x, -y + b)]
    return prism(outline, sz, paint, rim=min(bevel * 0.8, sz * 0.45), taper=taper, **kw)


def prism(points, height, paint, rim=0.0, taper=(1.0, 1.0), **kw):
    """Extrudes a convex outline upwards. rim chamfers the top edge."""
    tx, ty = taper
    low = [(p[0], p[1], 0.0) for p in points]
    if rim > 0:
        k = 1 - rim / height
        mid_scale = (1 + (tx - 1) * k, 1 + (ty - 1) * k)
        mid = [(p[0] * mid_scale[0], p[1] * mid_scale[1], height - rim) for p in points]
        ext_x = max(abs(p[0]) for p in points) or 1
        ext_y = max(abs(p[1]) for p in points) or 1
        inset = (max(0.1, 1 - rim / ext_x), max(0.1, 1 - rim / ext_y))
        high = [(p[0] * tx * inset[0], p[1] * ty * inset[1], height) for p in points]
        rings = [low, mid, high]
    else:
        rings = [low, [(p[0] * tx, p[1] * ty, height) for p in points]]
    faces = [list(reversed(rings[0])), list(rings[-1])]
    n = len(points)
    for a, b in zip(rings, rings[1:]):
        for i in range(n):
            j = (i + 1) % n
            faces.append([a[i], a[j], b[j], b[i]])
    return Part(faces, paint, **kw)


def side_prism(points, width, paint, **kw):
    """Extrudes a convex outline drawn in the XZ plane sideways, centred on Y=0. Good for tracks and wedges."""
    left = [(p[0], -width / 2, p[1]) for p in points]
    right = [(p[0], width / 2, p[1]) for p in points]
    n = len(points)
    faces = [left, list(reversed(right))]
    for i in range(n):
        j = (i + 1) % n
        faces.append([left[i], left[j], right[j], right[i]])
    return Part(faces, paint, **kw)


def cylinder(radius, height, paint, sides=12, top_radius=None, **kw):
    """Stands on Z=0."""
    top_radius = radius if top_radius is None else top_radius
    ring = [(math.cos(2 * math.pi * (i + 0.5) / sides), math.sin(2 * math.pi * (i + 0.5) / sides)) for i in range(sides)]
    low = [(x * radius, y * radius, 0.0) for x, y in ring]
    faces = [list(reversed(low))]
    if top_radius > 0.01:
        high = [(x * top_radius, y * top_radius, height) for x, y in ring]
        faces.append(high)
        for i in range(sides):
            j = (i + 1) % sides
            faces.append([low[i], low[j], high[j], high[i]])
    else:
        for i in range(sides):
            faces.append([low[i], low[(i + 1) % sides], (0.0, 0.0, height)])
    return Part(faces, paint, **kw)


def barrel(x0, x1, radius, paint, y=0.0, z=0.0, sides=10, end_radius=None, **kw):
    """A cylinder along X from x0 to x1."""
    part = cylinder(radius, x1 - x0, paint, sides, end_radius, **kw)
    part.faces = [[(p[2] + x0, p[1] + y, -p[0] + z) for p in f] for f in part.faces]
    return part


def ball(radius, paint, detail=1, squash=(1, 1, 1), rough=0.0, seed=1, **kw):
    """An icosphere around the origin. rough pushes the points in and out for rocks and bushes."""
    t = (1 + math.sqrt(5)) / 2
    pts = [_norm(p) for p in [(-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t),
                              (0, -1, -t), (0, 1, -t), (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)]]
    tris = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6),
            (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10), (8, 6, 7), (9, 8, 1)]
    for _ in range(detail):
        cache, finer = {}, []

        def mid(i, j):
            key = (min(i, j), max(i, j))
            if key not in cache:
                a, b = pts[i], pts[j]
                pts.append(_norm(((a[0] + b[0]) / 2, (a[1] + b[1]) / 2, (a[2] + b[2]) / 2)))
                cache[key] = len(pts) - 1
            return cache[key]

        for a, b, c in tris:
            ab, bc, ca = mid(a, b), mid(b, c), mid(c, a)
            finer += [(a, ab, ca), (b, bc, ab), (c, ca, bc), (ab, bc, ca)]
        tris = finer
    rnd = random.Random(seed)
    scale = [radius * (1 + rnd.uniform(-rough, rough)) for _ in pts]
    pts = [(p[0] * s * squash[0], p[1] * s * squash[1], p[2] * s * squash[2]) for p, s in zip(pts, scale)]
    return Part([[pts[a], pts[b], pts[c]] for a, b, c in tris], paint, **kw)


def _push(normals, distance):
    """The shortest move that puts a corner this far outside every face that meets there."""
    m = [[sum(n[r] * n[c] for n in normals) + (1e-4 if r == c else 0.0) for c in range(3)] for r in range(3)]
    t = [distance * sum(n[r] for n in normals) for r in range(3)]

    def det(a):
        return (a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1])
                - a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0])
                + a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]))

    whole = det(m)
    move = [det([[t[r] if c == k else m[r][c] for c in range(3)] for r in range(3)]) / whole for k in range(3)]
    length = math.sqrt(_dot(move, move))
    longest = distance * 2.2  # a needle-sharp corner would grow a needle
    return tuple(v * min(1.0, longest / max(length, 1e-6)) for v in move)


class Model:
    def __init__(self, name, outline=2.6, shade=0.72):
        """outline: ink width in cm. shade: how dark the paint gets near the ground."""
        self.name = name
        self.outline = outline
        self.shade = shade
        self.parts = []

    def add(self, *parts):
        self.parts += parts
        return self

    def mirror(self, make):
        """Adds make(+1) and make(-1): left and right copies."""
        return self.add(make(1), make(-1))

    def bounds(self):
        pts = [p for part in self.parts for f in part.faces for p in f]
        return tuple(min(p[i] for p in pts) for i in range(3)), tuple(max(p[i] for p in pts) for i in range(3))

    def body(self):
        """Lists of points, normals, sRGB colours with paint alpha, and triangles."""
        points, normals, colors, tris = [], [], [], []
        lo, hi = self.bounds()
        height = max(hi[2] - lo[2], 1.0)
        for part in self.parts:
            soft = {}
            if part.smooth:
                for a, b, c, n in part.triangles():
                    for p in (a, b, c):
                        key = tuple(round(v, 2) for v in p)
                        s = soft.get(key, (0, 0, 0))
                        soft[key] = (s[0] + n[0], s[1] + n[1], s[2] + n[2])
            for a, b, c, n in part.triangles():
                paint = part.top if part.top and n[2] > 0.75 else part.paint
                base = len(points)
                for p in (a, b, c):
                    # A little darker towards the ground reads as contact shadow.
                    k = self.shade + (1 - self.shade) * min(1.0, (p[2] - lo[2]) / (height * 0.7))
                    points.append(p)
                    normals.append(_norm(soft[tuple(round(v, 2) for v in p)]) if part.smooth else n)
                    colors.append(tuple(v * k for v in paint.rgb) + (0.0 if paint.team else 1.0,))
                tris.append((base, base + 1, base + 2))
        return points, normals, colors, tris

    def ink(self):
        """The inside-out outline shell."""
        points, normals, tris = [], [], []
        # The shell stays above the ground, where it draws a line around the foot of whatever stands on it.
        lowest = self.bounds()[0][2]
        floor = 0.5 if abs(lowest) < 6 else lowest + 0.5
        for part in self.parts:
            if not part.outline or self.outline <= 0:
                continue
            around = {}
            faces = list(part.triangles())
            for a, b, c, n in faces:
                for p in (a, b, c):
                    ns = around.setdefault(tuple(round(v, 2) for v in p), [])
                    if all(_dot(n, m) < 0.999 for m in ns):
                        ns.append(n)
            index = {}
            for key, ns in around.items():
                move = _push(ns, self.outline)
                d = _norm(move)
                index[key] = len(points)
                points.append((key[0] + move[0], key[1] + move[1], max(key[2] + move[2], floor)))
                normals.append((-d[0], -d[1], -d[2]))
            for a, b, c, _ in faces:
                ia, ib, ic = (index[tuple(round(v, 2) for v in p)] for p in (a, b, c))
                tris.append((ia, ic, ib))
        return points, normals, tris
