"""Draws models to a PNG without starting Unreal, seen from the game's camera angle.

    python preview.py out.png SM_Ranger SM_Dash SM_Crate ...

A tank name without _Hull or _Turret draws both parts together.
"""

import json
import math
import os
import sys

from models import MODELS
from preview_png import save_rgb

HERE = os.path.dirname(os.path.abspath(__file__))
BY_NAME = {m.name: m for m in MODELS}
TANKS = {t["Hull"].rsplit("/", 1)[1].split(".")[0][:-5]: t for t in json.load(open(os.path.join(HERE, "..", "Data", "tanks.json"), encoding="utf-8"))}
TEAM = [(38, 166, 242), (240, 72, 72), (255, 200, 40), (70, 200, 105), (170, 95, 235), (255, 135, 35), (245, 245, 245), (255, 120, 190), (45, 212, 196), (150, 100, 62)]


def collect(name, color):
    """Triangles as (three points, three colours, normal)."""
    out = []

    def add(model, offset, yaw=0.0):
        cy, sy = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))

        def place(p):
            return (p[0] * cy - p[1] * sy + offset[0], p[0] * sy + p[1] * cy + offset[1], p[2] + offset[2])

        pts, normals, cols, tris = model.body()
        for t in tris:
            n = normals[t[0]]
            n = (n[0] * cy - n[1] * sy, n[0] * sy + n[1] * cy, n[2])
            c = [tuple(cols[i][k] * (color[k] / 255 if cols[i][3] < 0.5 else 1) for k in range(3)) for i in t]
            out.append(([place(pts[i]) for i in t], c, n, False))
        pts, _, tris = model.ink()
        for t in tris:
            out.append(([place(pts[i]) for i in t], [(22, 26, 46)] * 3, None, True))

    if name in BY_NAME:
        add(BY_NAME[name], (0, 0, 0))
    else:
        pivot = TANKS[name]["TurretPivot"]
        add(BY_NAME[name + "_Hull"], (0, 0, 0))
        add(BY_NAME[name + "_Turret"], (pivot["X"], pivot["Y"], pivot["Z"]), 25)
    return out


def draw(tris, size, scale, pitch=-52, yaw=-35):
    w, h = size
    img = [(104, 176, 84)] * (w * h)
    depth = [1e9] * (w * h)
    cy, sy = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    cp, sp = math.cos(math.radians(pitch)), math.sin(math.radians(pitch))
    light = (-0.42, -0.36, 0.83)

    def view(p):
        x, y = p[0] * cy - p[1] * sy, p[0] * sy + p[1] * cy
        ahead = x * cp + p[2] * sp
        up = -x * sp + p[2] * cp
        return (w / 2 + y * scale, h * 0.6 - up * scale, ahead)

    for pts, cols, n, _ in tris:
        # Unreal winds front faces the other way round on a screen whose Y axis points down.
        a, c, b = (view(p) for p in pts)
        cols = (cols[0], cols[2], cols[1])
        area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
        if area <= 0.01:  # seen from behind
            continue
        k = 1.0
        if n:
            nx, ny = n[0] * cy - n[1] * sy, n[0] * sy + n[1] * cy
            k = 0.52 + 0.6 * max(0.0, nx * light[0] + ny * light[1] + n[2] * light[2])
        for y in range(max(0, int(min(a[1], b[1], c[1]))), min(h - 1, int(max(a[1], b[1], c[1]))) + 1):
            for x in range(max(0, int(min(a[0], b[0], c[0]))), min(w - 1, int(max(a[0], b[0], c[0]))) + 1):
                px, py = x + 0.5, y + 0.5
                u = ((px - a[0]) * (c[1] - a[1]) - (py - a[1]) * (c[0] - a[0])) / area
                v = ((b[0] - a[0]) * (py - a[1]) - (b[1] - a[1]) * (px - a[0])) / area
                if u < 0 or v < 0 or u + v > 1:
                    continue
                d = a[2] + u * (b[2] - a[2]) + v * (c[2] - a[2])
                i = y * w + x
                if d < depth[i]:
                    depth[i] = d
                    img[i] = tuple(min(255, int((cols[0][j] * (1 - u - v) + cols[1][j] * u + cols[2][j] * v) * k)) for j in range(3))
    return img


if __name__ == "__main__":
    path, names = sys.argv[1], sys.argv[2:] or list(TANKS)
    cw, ch, cols = 330, 270, 4
    rows = (len(names) + cols - 1) // cols
    sheet = [(255, 255, 255)] * (cw * cols * ch * rows)
    for i, name in enumerate(names):
        tris = collect(name, TEAM[i % len(TEAM)])
        reach = max(max(abs(p[0]), abs(p[1]), p[2] * 0.8) for pts, *_ in tris for p in pts)
        cell = draw(tris, (cw, ch), min(1.05, 135 / reach) if name in TANKS else 118 / reach)
        for y in range(ch):
            start = ((i // cols) * ch + y) * cw * cols + (i % cols) * cw
            sheet[start:start + cw] = cell[y * cw:(y + 1) * cw]
    save_rgb(path, cw * cols, ch * rows, b"".join(bytes(p) for p in sheet))
    print(path, sum(len(m.body()[3]) + len(m.ink()[2]) for m in MODELS), "triangles in", len(MODELS), "models")
