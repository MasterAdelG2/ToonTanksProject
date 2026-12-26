"""Draws the interface icons as PNG files with soft edges.

    python icons.py <output folder>

Shapes are signed distance functions on a square from -1 to 1, with Y pointing down.
"""

import math
import os
import sys

from preview_png import save_rgba

SIZE = 192
INK = (22, 26, 46)
WHITE = (255, 255, 255)
YELLOW = (255, 206, 48)
ORANGE = (255, 146, 36)
RED = (236, 70, 74)
GREEN = (74, 208, 108)
BLUE = (64, 170, 250)


# ---- Shapes ----------------------------------------------------------------------------------

def circle(cx, cy, r):
    return lambda x, y: math.hypot(x - cx, y - cy) - r


def box(cx, cy, hx, hy, r=0.0, angle=0.0):
    c, s = math.cos(math.radians(angle)), math.sin(math.radians(angle))

    def f(x, y):
        dx, dy = x - cx, y - cy
        px, py = abs(dx * c + dy * s) - hx + r, abs(-dx * s + dy * c) - hy + r
        return math.hypot(max(px, 0), max(py, 0)) + min(max(px, py), 0) - r
    return f


def line(x1, y1, x2, y2, r):
    dx, dy = x2 - x1, y2 - y1
    k = dx * dx + dy * dy

    def f(x, y):
        t = max(0.0, min(1.0, ((x - x1) * dx + (y - y1) * dy) / k))
        return math.hypot(x - x1 - dx * t, y - y1 - dy * t) - r
    return f


def poly(points, r=0.0):
    n = len(points)

    def f(x, y):
        best, inside = 1e9, False
        for i in range(n):
            (ax, ay), (bx, by) = points[i], points[(i + 1) % n]
            ex, ey, wx, wy = bx - ax, by - ay, x - ax, y - ay
            t = max(0.0, min(1.0, (wx * ex + wy * ey) / (ex * ex + ey * ey)))
            best = min(best, math.hypot(wx - ex * t, wy - ey * t))
            if (ay > y) != (by > y) and x < (bx - ax) * (y - ay) / (by - ay) + ax:
                inside = not inside
        return (-best if inside else best) - r
    return f


def arc(cx, cy, radius, thick, start, end):
    """Degrees, clockwise from the right."""
    mid, half = math.radians((start + end) / 2), math.radians(abs(end - start) / 2)

    def f(x, y):
        dx, dy = x - cx, y - cy
        a = math.atan2(dy, dx) - mid
        a = (a + math.pi) % (2 * math.pi) - math.pi
        if abs(a) <= half:
            return abs(math.hypot(dx, dy) - radius) - thick
        return min(math.hypot(dx - radius * math.cos(mid + s * half), dy - radius * math.sin(mid + s * half)) for s in (1, -1)) - thick
    return f


def join(*shapes):
    return lambda x, y: min(s(x, y) for s in shapes)


def cut(a, *others):
    return lambda x, y: max(a(x, y), *(-o(x, y) for o in others))


def both(a, b):
    return lambda x, y: max(a(x, y), b(x, y))


def flip(a):
    return lambda x, y: a(-x, y)


def star(points, outer, inner, turn=0.0):
    return poly([((outer if i % 2 == 0 else inner) * math.cos(math.pi * i / points + math.radians(turn)),
                  (outer if i % 2 == 0 else inner) * math.sin(math.pi * i / points + math.radians(turn))) for i in range(points * 2)], 0.03)


# ---- Icons: a list of (shape, colour), bottom first. The outline goes around all of them. ----

def shell(x, y, h, w, body, tip):
    return [(join(box(x, y + h * 0.3, w, h * 0.42, 0.04)), body),
            (poly([(x - w, y - h * 0.12), (x + w, y - h * 0.12), (x + w * 0.62, y - h * 0.55), (x, y - h * 0.78), (x - w * 0.62, y - h * 0.55)], 0.01), tip)]


def bolt(cx, cy, s):
    return poly([(cx + x * s, cy + y * s) for x, y in ((0.14, -0.9), (-0.46, 0.12), (-0.04, 0.12), (-0.16, 0.9), (0.48, -0.2), (0.06, -0.2))], 0.03)


def wave(y0, thick):
    """A wavy line across the whole icon."""
    return lambda x, y: max(abs(y - y0 - 0.1 * math.sin(x * 7.4)) * 0.86 - thick, abs(x) - 0.84)


def flame(cx, cy, s):
    return join(circle(cx, cy + 0.3 * s, 0.46 * s), poly([(cx + x * s, cy + y * s) for x, y in ((-0.45, 0.22), (-0.42, -0.12), (-0.24, -0.42), (-0.06, -0.9), (0.14, -0.4), (0.26, -0.56), (0.44, -0.08), (0.45, 0.22))], 0.01))


def wrench(cx, cy, s, tilt=1):
    """Head at the top right, or at the top left with tilt -1."""
    return cut(join(line(cx - 0.42 * s * tilt, cy + 0.42 * s, cx + 0.24 * s * tilt, cy - 0.24 * s, 0.13 * s), circle(cx + 0.36 * s * tilt, cy - 0.36 * s, 0.3 * s)),
               box(cx + 0.52 * s * tilt, cy - 0.52 * s, 0.24 * s, 0.11 * s, 0.0, -45 * tilt))


STEEL = (150, 160, 186)


def turn_arrow():
    ring = arc(0, 0.16, 0.56, 0.13, 180, 318)
    head = poly([(-0.92, 0.12), (-0.2, 0.12), (-0.56, 0.62)], 0.03)
    return join(ring, head)


SHIELD = [(0, -0.8), (0.62, -0.58), (0.62, 0.02), (0.4, 0.46), (0, 0.8), (-0.4, 0.46), (-0.62, 0.02), (-0.62, -0.58)]
WORLD = circle(0, 0, 0.74)

ICONS = {
    "Fuel": [(join(box(0, 0.12, 0.5, 0.64, 0.12), box(0.26, -0.62, 0.14, 0.16, 0.04)), ORANGE),
             (cut(box(-0.18, -0.6, 0.26, 0.16, 0.06), box(-0.18, -0.55, 0.13, 0.08, 0.03)), ORANGE),
             (join(circle(0, 0.26, 0.22), poly([(-0.2, 0.18), (0.2, 0.18), (0, -0.22)], 0.01)), WHITE)],
    "Health": [(join(box(0, 0, 0.26, 0.76, 0.1), box(0, 0, 0.76, 0.26, 0.1)), GREEN), (join(box(0, -0.42, 0.13, 0.2, 0.06), box(-0.42, -0.08, 0.2, 0.06, 0.05)), (190, 250, 200))],
    "Speed": [(poly([(-0.78, -0.62), (-0.36, -0.62), (0.1, 0), (-0.36, 0.62), (-0.78, 0.62), (-0.34, 0)], 0.03), ORANGE),
              (poly([(-0.08, -0.62), (0.34, -0.62), (0.82, 0), (0.34, 0.62), (-0.08, 0.62), (0.36, 0)], 0.03), YELLOW)],
    "Shield": [(poly(SHIELD, 0.04), BLUE), (poly([(p[0] * 0.66, p[1] * 0.66) for p in SHIELD], 0.02), WHITE), (poly([(p[0] * 0.42, p[1] * 0.42) for p in SHIELD], 0.02), BLUE)],
    "FireRate": shell(-0.54, 0.1, 1.0, 0.18, ORANGE, YELLOW) + shell(0, -0.06, 1.0, 0.18, ORANGE, YELLOW) + shell(0.54, 0.1, 1.0, 0.18, ORANGE, YELLOW),
    "Damage": shell(0, 0.06, 1.02, 0.4, RED, YELLOW) + [(box(0, 0.2, 0.41, 0.08), WHITE)],
    "Ammo": shell(-0.42, -0.24, 0.86, 0.15, ORANGE, YELLOW) + shell(0, -0.3, 0.86, 0.15, ORANGE, YELLOW) + shell(0.42, -0.24, 0.86, 0.15, ORANGE, YELLOW) + [(box(0, 0.4, 0.74, 0.36, 0.07), (116, 142, 78)), (box(0, 0.4, 0.44, 0.09, 0.03), YELLOW)],
    "Eye": [(both(circle(0, 0.5, 0.94), circle(0, -0.5, 0.94)), WHITE), (circle(0, 0, 0.32), BLUE), (circle(0, 0, 0.15), INK)],
    "Map": [(join(poly([(-0.82, -0.44), (-0.28, -0.66), (-0.28, 0.5), (-0.82, 0.72)], 0.02), poly([(0.28, -0.44), (0.82, -0.66), (0.82, 0.5), (0.28, 0.72)], 0.02)), (206, 238, 176)),
            (poly([(-0.28, -0.66), (0.28, -0.44), (0.28, 0.72), (-0.28, 0.5)], 0.02), (142, 204, 120)),
            (join(line(-0.6, 0.36, -0.36, 0.2, 0.05), line(-0.16, 0.24, 0.06, 0.36, 0.05)), WHITE),
            (join(circle(0.3, -0.36, 0.3), poly([(0.04, -0.22), (0.56, -0.22), (0.3, 0.3)], 0.02)), RED), (circle(0.3, -0.36, 0.12), WHITE)],
    "Zoom": [(line(0.26, 0.26, 0.72, 0.72, 0.13), (206, 146, 82)), (circle(-0.16, -0.16, 0.6), WHITE), (circle(-0.16, -0.16, 0.44), BLUE),
             (join(box(-0.16, -0.16, 0.27, 0.08, 0.03), box(-0.16, -0.16, 0.08, 0.27, 0.03)), WHITE)],
    # Abilities
    "Scout": [(line(0.26, 0.26, 0.72, 0.72, 0.13), (206, 146, 82)), (circle(-0.16, -0.16, 0.6), WHITE), (circle(-0.16, -0.16, 0.44), (58, 86, 140)),
              (join(circle(-0.16, -0.1, 0.2), *[line(-0.16, -0.1, -0.16 + 0.32 * math.cos(math.radians(a)), -0.1 + 0.32 * math.sin(math.radians(a)), 0.05) for a in (200, 235, 270, 305, 340)]), RED)],
    "Wave": [(join(box(-0.06, -0.16, 0.5, 0.18, 0.1), box(-0.14, -0.44, 0.28, 0.16, 0.08), line(0.08, -0.46, 0.68, -0.54, 0.06)), WHITE), (wave(0.24, 0.12), BLUE), (wave(0.58, 0.12), (120, 206, 255))],
    "Minigun": [(circle(0, 0, 0.8), STEEL), (join(*[circle(0.47 * math.cos(math.radians(a)), 0.47 * math.sin(math.radians(a)), 0.18) for a in range(30, 390, 60)]), INK), (circle(0, 0, 0.2), YELLOW)],
    "Salvage": [(cut(join(circle(-0.14, -0.14, 0.46), *[box(-0.14 + 0.5 * math.cos(math.radians(a)), -0.14 + 0.5 * math.sin(math.radians(a)), 0.15, 0.13, 0.03, a) for a in range(0, 360, 45)]), circle(-0.14, -0.14, 0.18)), STEEL),
                (join(box(0.4, 0.4, 0.15, 0.42, 0.05), box(0.4, 0.4, 0.42, 0.15, 0.05)), GREEN)],
    "SelfRepair": [(join(arc(0, 0, 0.72, 0.09, 200, 330), poly([(0.86, -0.62), (0.82, -0.06), (0.36, -0.36)], 0.02), arc(0, 0, 0.72, 0.09, 20, 150), poly([(-0.86, 0.62), (-0.82, 0.06), (-0.36, 0.36)], 0.02)), GREEN), (wrench(0, 0, 0.82), WHITE)],
    "Emp": [(join(arc(0, 0, 0.76, 0.07, -42, 42), arc(0, 0, 0.76, 0.07, 138, 222)), (110, 210, 255)), (bolt(0, 0, 0.9), YELLOW)],
    "Smoke": [(join(circle(-0.4, 0.24, 0.36), circle(0.42, 0.24, 0.36), circle(0.02, -0.14, 0.48), box(0, 0.36, 0.42, 0.24, 0.1)), (214, 220, 232)), (join(circle(-0.16, -0.24, 0.17), circle(0.36, 0.16, 0.13)), WHITE)],
    "Trench": [(join(box(-0.1, -0.16, 0.34, 0.24, 0.1), line(0.1, -0.22, 0.72, -0.36, 0.08)), WHITE), (poly([(-0.86, 0.72), (-0.62, 0.08), (0.62, 0.08), (0.86, 0.72)], 0.05), (150, 108, 68)),
               (join(box(-0.42, 0.24, 0.19, 0.11, 0.09), box(0.02, 0.24, 0.19, 0.11, 0.09), box(0.46, 0.24, 0.19, 0.11, 0.09), box(-0.22, 0.52, 0.19, 0.11, 0.09), box(0.24, 0.52, 0.19, 0.11, 0.09)), (226, 194, 138))],
    "Disguise": [(box(0, 0.62, 0.13, 0.22, 0.04), (160, 108, 62)), (join(circle(-0.3, 0.06, 0.4), circle(0.32, 0.06, 0.4), circle(0, -0.34, 0.46)), (92, 190, 82)), (join(circle(-0.2, -0.08, 0.16), circle(0.2, -0.08, 0.16)), WHITE), (join(circle(-0.16, -0.06, 0.075), circle(0.24, -0.06, 0.075)), INK)],
    "Overdrive": shell(-0.5, 0.18, 1.0, 0.18, ORANGE, YELLOW) + shell(0.5, 0.18, 1.0, 0.18, ORANGE, YELLOW) + [(join(poly([(0, -0.84), (0.34, -0.4), (0.14, -0.4), (0.14, -0.02), (-0.14, -0.02), (-0.14, -0.4), (-0.34, -0.4)], 0.02), box(0, 0.26, 0.14, 0.12, 0.02), box(0, 0.62, 0.14, 0.1, 0.02)), RED)],
    "Flame": [(flame(0, 0, 0.96), ORANGE), (flame(0.02, 0.26, 0.56), YELLOW)],
    "Artillery": [(cut(lambda x, y: (math.hypot(x, (y - 0.56) * 2.1) - 0.8) * 0.5, lambda x, y: (math.hypot(x, (y - 0.56) * 2.1) - 0.52) * 0.5), RED),
                  (box(0.02, -0.26, 0.17, 0.3, 0.03), ORANGE), (poly([(-0.15, 0.04), (0.19, 0.04), (0.12, 0.26), (0.02, 0.42), (-0.08, 0.26)], 0.01), YELLOW), (join(line(-0.4, -0.66, -0.4, -0.2, 0.06), line(0.44, -0.66, 0.44, -0.2, 0.06)), WHITE)],
    "Mine": [(join(*[line(0, 0.3, 0.72 * math.cos(math.radians(a)), 0.3 + 0.72 * math.sin(math.radians(a)), 0.07) for a in (205, 237, 270, 303, 335)]), STEEL), (both(circle(0, 0.34, 0.56), box(0, -0.12, 0.8, 0.5)), (86, 94, 122)), (box(0, 0.48, 0.74, 0.14, 0.08), (58, 64, 88)), (circle(0, 0.12, 0.14), RED)],
    "Reflector": [(arc(0.5, 0, 0.92, 0.1, 130, 230), (255, 210, 90)), (join(line(0.74, -0.52, 0.02, -0.06, 0.09), line(0.02, -0.06, 0.52, 0.36, 0.09), poly([(0.3, 0.52), (0.82, 0.62), (0.7, 0.1)], 0.02)), WHITE)],
    "Charge": [(join(line(-0.84, -0.4, -0.4, -0.4, 0.06), line(-0.84, 0.0, -0.52, 0.0, 0.06), line(-0.84, 0.4, -0.4, 0.4, 0.06)), WHITE), (poly([(-0.3, -0.5), (0.1, -0.5), (0.52, 0), (0.1, 0.5), (-0.3, 0.5), (0.08, 0)], 0.03), ORANGE), (poly([(0.5, -0.74), (0.76, -0.74), (0.66, -0.3), (0.66, 0.3), (0.76, 0.74), (0.5, 0.74), (0.56, 0.3), (0.56, -0.3)], 0.03), STEEL)],
    "Radar": [(circle(0, 0, 0.78), (30, 118, 100)), (poly([(0, 0), (0.24, -0.72), (0.7, -0.3)], 0.02), (96, 236, 176)),
              (join(arc(0, 0, 0.74, 0.05, 0, 360), arc(0, 0, 0.4, 0.035, 0, 360), line(0, 0, 0.24, -0.72, 0.045)), (170, 255, 214)), (join(circle(-0.34, 0.3, 0.13), circle(0.36, 0.2, 0.1)), RED)],
    "Crush": [(poly([(-0.27, -0.82), (0.27, -0.82), (0.27, -0.24), (0.6, -0.24), (0, 0.36), (-0.6, -0.24), (-0.27, -0.24)], 0.03), WHITE), (box(0, 0.64, 0.8, 0.14, 0.1), RED)],
    "Feather": [(line(-0.78, 0.8, -0.3, 0.3, 0.06), WHITE), (poly([(-0.52, 0.52), (-0.58, 0.02), (-0.2, -0.46), (0.34, -0.72), (0.74, -0.78), (0.68, -0.34), (0.4, 0.14), (0.0, 0.46)], 0.03), (150, 214, 255)),
                (join(line(-0.46, 0.46, 0.44, -0.5, 0.035), line(-0.16, 0.16, 0.2, 0.2, 0.03), line(0.06, -0.08, 0.42, -0.06, 0.03)), WHITE)],
    "Hammer": [(line(-0.56, 0.72, 0.12, -0.06, 0.11), (206, 146, 82)), (box(0.2, -0.26, 0.54, 0.25, 0.06, 49), (196, 204, 222)), (box(0.44, -0.02, 0.08, 0.25, 0.03, 49), (140, 150, 176))],
    "Blast": [(join(arc(0, 0.1, 0.76, 0.07, -38, 38), arc(0, 0.1, 0.76, 0.07, 142, 218)), ORANGE), (join(line(0.1, -0.36, 0.26, -0.62, 0.06), circle(0, 0.14, 0.48)), (72, 78, 100)), (circle(0.3, -0.7, 0.13), YELLOW), (circle(-0.16, -0.04, 0.12), WHITE)],
    "Pierce": [(join(box(-0.22, 0, 0.11, 0.62, 0.06), box(0.24, 0, 0.11, 0.62, 0.06)), (120, 176, 240)), (join(line(-0.82, 0, 0.5, 0, 0.085), poly([(0.5, -0.27), (0.86, 0), (0.5, 0.27)], 0.03)), YELLOW)],
    "Bounce": [(box(0, 0.72, 0.8, 0.1, 0.06), (120, 176, 240)), (join(line(-0.76, -0.54, -0.1, 0.44, 0.09), line(-0.1, 0.44, 0.42, -0.34, 0.09), poly([(0.12, -0.36), (0.66, -0.72), (0.68, -0.08)], 0.03)), YELLOW)],
    "Hill": [(poly([(-0.86, 0.62), (-0.3, -0.24), (-0.02, 0.1), (0.24, -0.1), (0.86, 0.62)], 0.05), (96, 188, 84)), (join(line(0.26, -0.18, 0.26, -0.8, 0.05), poly([(0.3, -0.82), (0.76, -0.64), (0.3, -0.44)], 0.02)), WHITE), (poly([(-0.3, -0.22), (-0.12, 0.0), (-0.3, 0.1), (-0.5, 0.08)], 0.02), (190, 240, 160))],
    "ShellSpeed": [(join(line(-0.84, -0.3, -0.36, -0.3, 0.07), line(-0.7, 0, -0.3, 0, 0.07), line(-0.84, 0.3, -0.36, 0.3, 0.07)), WHITE), (box(0.2, 0, 0.36, 0.28, 0.06), ORANGE), (poly([(0.54, -0.28), (0.68, -0.2), (0.88, 0), (0.68, 0.2), (0.54, 0.28)], 0.01), YELLOW)],
    "Paint": [(cut(circle(0, 0, 0.78), circle(0.36, 0.38, 0.19)), (244, 230, 206)), (circle(-0.42, 0.08, 0.17), RED), (circle(-0.2, -0.42, 0.17), YELLOW), (circle(0.28, -0.42, 0.17), GREEN), (circle(-0.14, 0.46, 0.17), BLUE)],
    "Spin": [(join(arc(0, -0.3, 0.74, 0.1, 28, 152), poly([(0.86, -0.38), (0.95, 0.14), (0.38, -0.12)], 0.03), poly([(-0.86, -0.38), (-0.95, 0.14), (-0.38, -0.12)], 0.03)), WHITE)],
    "Swap": [(join(line(-0.66, -0.32, 0.4, -0.32, 0.12), poly([(0.34, -0.72), (0.84, -0.32), (0.34, 0.08)], 0.03)), WHITE), (join(line(0.66, 0.38, -0.4, 0.38, 0.12), poly([(-0.34, -0.02), (-0.84, 0.38), (-0.34, 0.78)], 0.03)), (180, 200, 240))],
    "Size": [(join(box(0, 0, 0.26, 0.26, 0.05), *[join(line(sx * 0.42, sy * 0.42, sx * 0.72, sy * 0.72, 0.075), line(sx * 0.72, sy * 0.72, sx * 0.38, sy * 0.72, 0.075), line(sx * 0.72, sy * 0.72, sx * 0.72, sy * 0.38, 0.075)) for sx in (1, -1) for sy in (1, -1)]), WHITE)],
    "Range": [(join(arc(0, 0, 0.54, 0.09, 0, 360), line(0, -0.82, 0, -0.4, 0.08), line(0, 0.82, 0, 0.4, 0.08), line(-0.82, 0, -0.4, 0, 0.08), line(0.82, 0, 0.4, 0, 0.08)), WHITE), (circle(0, 0, 0.14), RED)],
    "Back": [(join(line(-0.6, 0, 0.66, 0, 0.16), line(-0.6, 0, -0.08, -0.5, 0.16), line(-0.6, 0, -0.08, 0.5, 0.16)), WHITE)],
    "Left": [(join(line(0.26, -0.56, -0.3, 0, 0.18), line(-0.3, 0, 0.26, 0.56, 0.18)), WHITE)],
    "Right": [(join(line(-0.26, -0.56, 0.3, 0, 0.18), line(0.3, 0, -0.26, 0.56, 0.18)), WHITE)],
    "GunLeft": [(turn_arrow(), WHITE)],
    "GunRight": [(flip(turn_arrow()), WHITE)],
    "Fire": [(star(8, 0.82, 0.46), YELLOW), (star(8, 0.52, 0.28, 22.5), WHITE)],
    "Menu": [(join(*[box(0, y, 0.62, 0.12, 0.1) for y in (-0.46, 0, 0.46)]), WHITE)],
    "Gear": [(cut(join(circle(0, 0, 0.54), *[box(0.6 * math.cos(math.radians(a)), 0.6 * math.sin(math.radians(a)), 0.18, 0.15, 0.04, a) for a in range(0, 360, 45)]), circle(0, 0, 0.23)), WHITE)],
    "Pencil": [(box(0.12, -0.12, 0.56, 0.2, 0.04, -45), YELLOW), (poly([(-0.76, 0.76), (-0.64, 0.24), (-0.24, 0.64)], 0.02), WHITE), (box(0.54, -0.54, 0.14, 0.2, 0.06, -45), RED)],
    "Wifi": [(join(circle(0, 0.54, 0.15), arc(0, 0.54, 0.44, 0.1, 225, 315), arc(0, 0.54, 0.78, 0.1, 225, 315), arc(0, 0.54, 1.12, 0.1, 227, 313)), WHITE)],
    "Globe": [(WORLD, WHITE), (both(circle(0, 0, 0.62), join(box(0, 0, 0.05, 0.8), box(0, 0, 0.8, 0.05), arc(-0.62, 0, 0.92, 0.045, -45, 45), arc(0.62, 0, 0.92, 0.045, 135, 225), box(0, -0.36, 0.8, 0.045), box(0, 0.36, 0.8, 0.045))), (40, 120, 210))],
    "Robot": [(join(line(0, -0.72, 0, -0.4, 0.06), circle(0, -0.74, 0.12), box(-0.74, 0.1, 0.1, 0.2, 0.05), box(0.74, 0.1, 0.1, 0.2, 0.05)), (190, 200, 220)), (box(0, 0.12, 0.64, 0.52, 0.18), WHITE),
              (join(circle(-0.26, 0.02, 0.14), circle(0.26, 0.02, 0.14), box(0, 0.38, 0.28, 0.06, 0.05)), INK)],
    "Flag": [(line(-0.5, -0.72, -0.5, 0.78, 0.09), WHITE), (poly([(-0.4, -0.7), (0.1, -0.56), (0.74, -0.68), (0.56, -0.28), (0.74, 0.12), (0.1, 0.24), (-0.4, 0.1)], 0.02), YELLOW)],
    "Refresh": [(join(arc(0, 0, 0.54, 0.13, -40, 215), poly([(0.1, -0.66), (0.78, -0.66), (0.62, 0.02)], 0.03)), WHITE)],
    "Crown": [(poly([(-0.74, -0.42), (-0.36, 0.0), (0, -0.64), (0.36, 0.0), (0.74, -0.42), (0.58, 0.56), (-0.58, 0.56)], 0.04), YELLOW), (join(circle(0, 0.26, 0.12), circle(-0.34, 0.3, 0.08), circle(0.34, 0.3, 0.08)), RED)],
    "Check": [(join(line(-0.56, 0.06, -0.16, 0.46, 0.17), line(-0.16, 0.46, 0.6, -0.42, 0.17)), GREEN)],
    "Dots": [(join(circle(-0.5, 0, 0.16), circle(0, 0, 0.16), circle(0.5, 0, 0.16)), (170, 184, 220))],
    "Tank": [(join(box(0, 0.42, 0.74, 0.24, 0.2), box(-0.06, 0.02, 0.5, 0.22, 0.08), box(-0.14, -0.3, 0.3, 0.2, 0.1), line(0.1, -0.32, 0.8, -0.42, 0.075)), WHITE), (join(*[circle(x, 0.43, 0.1) for x in (-0.46, -0.15, 0.15, 0.46)]), INK)],
    "Skull": [(join(circle(0, -0.14, 0.62), box(0, 0.44, 0.34, 0.26, 0.08)), WHITE), (join(circle(-0.25, -0.1, 0.17), circle(0.25, -0.1, 0.17), poly([(0, 0.1), (0.1, 0.28), (-0.1, 0.28)], 0.01), box(-0.1, 0.6, 0.025, 0.12), box(0.1, 0.6, 0.025, 0.12)), INK)],
}

# Tinted by the game, so plain white and no outline
PLAIN = {
    "Chevron": [(join(line(-0.24, -0.56, 0.34, 0, 0.17), line(0.34, 0, -0.24, 0.56, 0.17)), WHITE)],
    "Pointer": [(poly([(0.82, 0), (-0.6, -0.72), (-0.26, 0), (-0.6, 0.72)], 0.06), WHITE)],
}


def render(job):
    folder, name, layers, outlined = job
    px = 2.0 / SIZE
    pixels = bytearray()
    zoom = 1.0 / 0.9  # leaves room for the outline
    for row in range(SIZE):
        for col in range(SIZE):
            x, y = ((col + 0.5) * px - 1) * zoom, ((row + 0.5) * px - 1) * zoom
            d = [shape(x, y) for shape, _ in layers]
            r = g = b = a = 0.0
            if outlined:
                a = max(0.0, min(1.0, 0.5 - (min(d) - 0.085) / (px * zoom)))
                r, g, b = INK
            for dist, (_, color) in zip(d, layers):
                k = max(0.0, min(1.0, 0.5 - dist / (px * zoom)))
                if k > 0:
                    r, g, b = (color[0] * k + r * (1 - k), color[1] * k + g * (1 - k), color[2] * k + b * (1 - k)) if a > 0 else color
                    a = k + a * (1 - k)
            if a <= 0:  # keeps soft edges from picking up black
                r, g, b = INK if outlined else WHITE
            pixels += bytes((int(r + 0.5), int(g + 0.5), int(b + 0.5), int(a * 255 + 0.5)))
    save_rgba(os.path.join(folder, "T_%s.png" % name), SIZE, SIZE, bytes(pixels))
    return name


if __name__ == "__main__":
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    jobs = [(out, n, i, True) for n, i in ICONS.items()] + [(out, n, i, False) for n, i in PLAIN.items()]
    for job in jobs:
        render(job)
    print(len(jobs), "icons in", out)
