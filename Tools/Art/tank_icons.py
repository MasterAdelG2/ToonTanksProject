"""Draws a small see-through picture of every tank for the lobby.

    python tank_icons.py <output folder>
"""

import os
import sys

from preview import TANKS, collect, draw
from preview_png import save_rgba

KEY = (104, 176, 84)  # the previewer's background
W, H, FINE = 192, 144, 3


def picture(name):
    tris = collect(name, (38, 166, 242))
    reach = max(max(abs(p[0]), abs(p[1])) for pts, *_ in tris for p in pts)
    # Bigger tanks stay a little bigger, but every one fills its button.
    scale = 0.40 * W * FINE / (0.45 * reach + 0.55 * 120)
    pixels = draw(tris, (W * FINE, H * FINE), scale, pitch=-40, yaw=142)

    out = bytearray()
    for y in range(H):
        for x in range(W):
            block = [p for yy in range(y * FINE, (y + 1) * FINE) for p in pixels[yy * W * FINE + x * FINE:yy * W * FINE + (x + 1) * FINE]]
            solid = [p for p in block if p != KEY]
            if solid:
                out += bytes(sum(p[i] for p in solid) // len(solid) for i in range(3)) + bytes((255 * len(solid) // len(block),))
            else:
                out += bytes((22, 26, 46, 0))
    return bytes(out)


if __name__ == "__main__":
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    for name, row in TANKS.items():
        save_rgba(os.path.join(out, "T_Tank_%s.png" % row["Name"]), W, H, picture(name))
    print(len(TANKS), "tank pictures in", out)
