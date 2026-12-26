"""Draws the few textures of the game: camouflage patterns and the noise the ground is made of.

    python textures.py <output folder>

All of them repeat without a seam. The patterns are shades of grey: a tank multiplies them with its
player's colour, so everybody stays easy to recognise whatever they wear.
"""

import math
import os
import random
import sys

from preview_png import save_rgb

SIZE = 256
LIGHT, MIDDLE, DEEP = 1.0, 0.70, 0.45


class Lattice:
    """Smooth noise between -1 and 1 on a grid of random values that wraps around."""

    def __init__(self, period, seed):
        rnd = random.Random(seed)
        self.period = period
        self.values = [[rnd.uniform(-1, 1) for _ in range(period)] for _ in range(period)]

    def at(self, u, v):
        x, y = u * self.period, v * self.period
        i, j = math.floor(x), math.floor(y)
        fx, fy = x - i, y - j
        fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
        i0, j0, i1, j1 = i % self.period, j % self.period, (i + 1) % self.period, (j + 1) % self.period
        a = self.values[j0][i0] * (1 - fx) + self.values[j0][i1] * fx
        b = self.values[j1][i0] * (1 - fx) + self.values[j1][i1] * fx
        return a * (1 - fy) + b * fy


class Clouds:
    """Several sizes of noise on top of each other."""

    def __init__(self, period, seed, layers=3):
        self.layers = [(Lattice(period * 2 ** i, seed + i), 0.55 ** i) for i in range(layers)]

    def at(self, u, v):
        return sum(layer.at(u, v) * share for layer, share in self.layers)


class Seeds:
    """Points scattered on a tile, for spots and splinters."""

    def __init__(self, across, seed):
        rnd = random.Random(seed)
        self.points = [((x + rnd.uniform(0.15, 0.85)) / across, (y + rnd.uniform(0.15, 0.85)) / across, rnd.random()) for x in range(across) for y in range(across)]

    def nearest(self, u, v, distance):
        """Distance to the nearest point, to the second nearest, and the random number of the nearest."""
        best, second, tag = 9.0, 9.0, 0.0
        for px, py, number in self.points:
            dx, dy = (u - px + 0.5) % 1.0 - 0.5, (v - py + 0.5) % 1.0 - 0.5
            d = distance(dx, dy)
            if d < best:
                best, second, tag = d, best, number
            elif d < second:
                second = d
        return best, second, tag


def woodland():
    dark, deep = Clouds(4, 11, 2), Clouds(4, 47, 2)
    return lambda u, v: DEEP if deep.at(u, v) > 0.34 else MIDDLE if dark.at(u, v) > 0.08 else LIGHT


def digital():
    dark, deep, blocks = Clouds(4, 5, 3), Clouds(4, 91, 3), 26

    def tone(u, v):
        u, v = (math.floor(u * blocks) + 0.5) / blocks, (math.floor(v * blocks) + 0.5) / blocks
        return DEEP if deep.at(u, v) > 0.36 else MIDDLE if dark.at(u, v) > 0.1 else LIGHT
    return tone


def tiger():
    bend, gaps = Clouds(3, 23, 2), Clouds(4, 61, 2)

    def tone(u, v):
        stripe = math.sin(2 * math.pi * (5 * v + 0.42 * bend.at(u, v)))
        return DEEP * 0.72 if stripe > 0.52 - 0.5 * gaps.at(u, v) else LIGHT
    return tone


def splinter():
    shards = Seeds(5, 7)

    def tone(u, v):
        _, _, number = shards.nearest(u, v, lambda x, y: abs(x * 0.9 + y * 0.5) + 0.62 * abs(y - x * 0.35))
        return DEEP if number > 0.74 else MIDDLE if number > 0.4 else LIGHT
    return tone


def spots():
    middles, edge = Seeds(5, 19), Clouds(8, 3, 2)

    def tone(u, v):
        d, _, _ = middles.nearest(u, v, math.hypot)
        d += 0.016 * edge.at(u, v)
        return MIDDLE if d < 0.036 else DEEP * 0.8 if d < 0.072 else LIGHT
    return tone


def waves():
    bend = Clouds(3, 77, 2)

    def tone(u, v):
        band = (4 * v + 0.3 * math.sin(2 * math.pi * 2 * u) + 0.26 * bend.at(u, v)) % 1.0
        return DEEP if band < 0.26 else MIDDLE if band < 0.56 else LIGHT
    return tone


def dazzle():
    fields = Seeds(2, 31)

    def tone(u, v):
        _, _, number = fields.nearest(u, v, lambda x, y: abs(x) + abs(y))
        a, b = ((4, 4), (5, -3), (0, 6), (6, 1))[int(number * 4) % 4]
        return DEEP * 0.72 if (a * u + b * v) % 1.0 < 0.5 else LIGHT
    return tone


SKINS = {"Plain": lambda: lambda u, v: LIGHT, "Woodland": woodland, "Digital": digital, "Tiger": tiger, "Splinter": splinter, "Spots": spots, "Waves": waves, "Dazzle": dazzle}


def draw_skin(folder, name):
    tone = SKINS[name]()
    size = 16 if name == "Plain" else SIZE
    data = bytearray()
    for row in range(size):
        for col in range(size):
            # Four samples per pixel keep the edges smooth
            grey = sum(tone((col + dx) / size, (row + dy) / size) for dx in (0.25, 0.75) for dy in (0.25, 0.75)) / 4
            data += bytes((int(grey * 255 + 0.5),)) * 3
    save_rgb(os.path.join(folder, "T_Skin_%s.png" % name), size, size, bytes(data))


def draw_noise(folder):
    """Red: broad patches. Green: small ones. Blue: fine grain."""
    size = SIZE * 2  # the ground is seen up close
    channels = [Clouds(4, 101, 2), Clouds(8, 202, 3), Clouds(16, 303, 2)]
    fields = [[c.at((col + 0.5) / size, (row + 0.5) / size) for row in range(size) for col in range(size)] for c in channels]
    # Spread evenly over 0 to 255: then "above 128" is exactly half of the ground.
    even = []
    for field in fields:
        order = sorted(range(len(field)), key=field.__getitem__)
        ranks = bytearray(len(field))
        for rank, index in enumerate(order):
            ranks[index] = rank * 256 // len(order)
        even.append(ranks)
    save_rgb(os.path.join(folder, "T_Noise.png"), size, size, bytes(v for pixel in zip(*even) for v in pixel))


if __name__ == "__main__":
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    for skin in SKINS:
        draw_skin(out, skin)
    draw_noise(out)
    print(len(SKINS) + 1, "textures in", out)
