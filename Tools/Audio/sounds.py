"""Synthesises every sound effect. No samples, so there is nothing to license.

    python sounds.py <output folder>
"""

import math
import os
import random
import struct
import sys
import wave

RATE = 32000


class Clip:
    def __init__(self, seconds):
        self.n = int(seconds * RATE)
        self.s = [0.0] * self.n

    def add(self, fn, start=0.0, length=None, gain=1.0):
        """fn(t) gives a sample t seconds after the start."""
        first = int(start * RATE)
        count = self.n - first if length is None else min(int(length * RATE), self.n - first)
        for i in range(count):
            self.s[first + i] += fn(i / RATE) * gain
        return self

    def save(self, folder, name, peak=0.89, loop=False):
        top = max(abs(v) for v in self.s) or 1.0
        fade = 0 if loop else min(self.n, int(0.006 * RATE))
        data = bytearray()
        for i, v in enumerate(self.s):
            k = min(1.0, (self.n - 1 - i) / fade) if fade else 1.0
            data += struct.pack("<h", int(max(-1.0, min(1.0, v / top * peak * k)) * 32767))
        with wave.open(os.path.join(folder, "S_%s.wav" % name), "wb") as f:
            f.setnchannels(1)
            f.setsampwidth(2)
            f.setframerate(RATE)
            f.writeframes(bytes(data))


def decay(t, tau):
    return math.exp(-t / tau)


def sweep(f0, f1, tau, seconds, seed=0):
    """A tone that falls (or rises) from f0 to f1."""
    phase, table = 0.0, []
    for i in range(int(seconds * RATE) + 1):
        table.append(math.sin(phase))
        phase += 2 * math.pi * (f1 + (f0 - f1) * math.exp(-(i / RATE) / tau)) / RATE
    return lambda t: table[min(len(table) - 1, int(t * RATE))]


def noise(cut0, cut1, tau, seconds, seed):
    """Noise through a low-pass filter that closes from cut0 to cut1 Hz."""
    rnd = random.Random(seed)
    a = b = 0.0
    table = []
    for i in range(int(seconds * RATE) + 1):
        cut = cut1 + (cut0 - cut1) * math.exp(-(i / RATE) / tau)
        k = 1 - math.exp(-2 * math.pi * cut / RATE)
        a += k * (rnd.uniform(-1, 1) - a)
        b += k * (a - b)
        table.append(b)
    return lambda t: table[min(len(table) - 1, int(t * RATE))]


def tone(freq, shape="soft"):
    def f(t):
        p = 2 * math.pi * freq * t
        if shape == "soft":
            return math.sin(p) + 0.28 * math.sin(2 * p) + 0.12 * math.sin(3 * p)
        return math.sin(p) + 0.5 * math.sin(2 * p) + 0.36 * math.sin(3 * p) + 0.22 * math.sin(4 * p) + 0.14 * math.sin(5 * p)
    return f


def env(fn, tau, attack=0.002):
    return lambda t: fn(t) * min(1.0, t / attack) * decay(t, tau)


def crunch(fn, drive):
    return lambda t: math.tanh(fn(t) * drive)


def notes(clip, sequence, shape="bright", tau=0.22, gain=0.5):
    for start, freq in sequence:
        clip.add(env(tone(freq, shape), tau, 0.004), start, tau * 5, gain)
        clip.add(env(tone(freq * 2, "soft"), tau * 0.6, 0.004), start, tau * 4, gain * 0.25)
    return clip


def build(folder):
    os.makedirs(folder, exist_ok=True)

    Clip(0.3).add(crunch(env(sweep(230, 62, 0.035, 0.3), 0.075), 2.2), gain=0.9).add(env(noise(5200, 500, 0.03, 0.3, 1), 0.045), gain=2.2).save(folder, "Shot")
    Clip(0.6).add(crunch(env(sweep(170, 38, 0.06, 0.6), 0.17), 2.6), gain=1.0).add(env(noise(3600, 260, 0.06, 0.6, 2), 0.1), gain=2.6).save(folder, "ShotHeavy")
    Clip(0.13).add(env(sweep(560, 170, 0.018, 0.13), 0.026), gain=0.7).add(env(noise(6800, 1500, 0.015, 0.13, 3), 0.018), gain=1.9).save(folder, "ShotLight", 0.7)

    hit = Clip(0.32)
    for f, g, tau in ((523, 0.5, 0.06), (1187, 0.4, 0.045), (1911, 0.28, 0.03), (2760, 0.16, 0.02)):
        hit.add(env(lambda t, f=f: math.sin(2 * math.pi * f * t), tau), gain=g)
    hit.add(env(sweep(210, 70, 0.03, 0.3), 0.06), gain=0.9).add(env(noise(4200, 700, 0.02, 0.3, 4), 0.025), gain=1.5).save(folder, "Hit")
    Clip(0.22).add(env(sweep(150, 60, 0.03, 0.22), 0.045), gain=0.9).add(env(noise(1700, 300, 0.03, 0.22, 5), 0.04), gain=2.6).save(folder, "HitWall", 0.75)

    Clip(0.95).add(crunch(env(sweep(120, 30, 0.09, 0.95), 0.24), 2.4)).add(env(noise(3000, 130, 0.13, 0.95, 6), 0.21), gain=3.4).save(folder, "Boom")
    big = Clip(1.7).add(crunch(env(sweep(135, 26, 0.12, 1.7), 0.42), 2.8)).add(env(noise(4200, 110, 0.2, 1.7, 7), 0.36), gain=3.8)
    rnd = random.Random(8)
    for _ in range(16):  # bits and pieces raining down
        f = rnd.uniform(500, 2100)
        big.add(env(lambda t, f=f: math.sin(2 * math.pi * f * t), 0.02), rnd.uniform(0.28, 1.25), 0.1, rnd.uniform(0.05, 0.15))
    big.save(folder, "TankDestroyed", 0.95)

    Clip(0.34).add(env(lambda t: math.sin(2 * math.pi * 940 * t + 3.2 * math.sin(2 * math.pi * 211 * t)), 0.07)).add(env(sweep(1500, 720, 0.08, 0.34), 0.08), gain=0.5).save(folder, "ShieldHit", 0.7)

    # Metal folding up under something very heavy
    crush = Clip(0.95).add(crunch(env(sweep(96, 34, 0.1, 0.95), 0.2), 2.6)).add(env(noise(2600, 180, 0.1, 0.95, 21), 0.16), gain=2.8)
    rnd = random.Random(22)
    for i in range(9):
        f, start = rnd.uniform(240, 900), 0.02 + i * rnd.uniform(0.03, 0.055)
        crush.add(env(lambda t, f=f: math.tanh(2.2 * math.sin(2 * math.pi * f * t * (1 - 0.35 * t) + 2.4 * math.sin(2 * math.pi * f * 0.37 * t))), 0.05), start, 0.24, rnd.uniform(0.16, 0.34))
    crush.save(folder, "Crush", 0.95)

    # Boards and stones falling apart
    broken = Clip(0.8).add(env(noise(3800, 300, 0.05, 0.8, 23), 0.09), gain=2.6).add(env(sweep(180, 60, 0.04, 0.8), 0.09), gain=0.8)
    for _ in range(14):
        f, start = rnd.uniform(160, 620), rnd.uniform(0.02, 0.5)
        broken.add(env(lambda t, f=f: math.sin(2 * math.pi * f * t) + 0.5 * math.sin(2 * math.pi * f * 2.76 * t), 0.022), start, 0.12, rnd.uniform(0.12, 0.3) * (1 - start))
    broken.save(folder, "Break", 0.85)

    # A hard ball off a hard wall
    Clip(0.22).add(env(sweep(1500, 820, 0.02, 0.22), 0.045), gain=0.8).add(env(lambda t: math.sin(2 * math.pi * 2350 * t), 0.02), gain=0.4).add(env(noise(5200, 1500, 0.01, 0.22, 24), 0.01), gain=1.2).save(folder, "Bounce", 0.7)

    # ---- Abilities ----

    # A charge that rises, snaps and hums away
    zap = Clip(0.9).add(env(sweep(180, 1900, 0.09, 0.2), 0.16), gain=0.5, length=0.16)
    zap.add(crunch(env(lambda t: math.sin(2 * math.pi * 92 * t + 6 * math.sin(2 * math.pi * 47 * t)), 0.22), 2.0), 0.13, gain=0.9)
    zap.add(env(noise(7500, 1200, 0.06, 0.7, 31), 0.09), 0.13, gain=2.0).save(folder, "Emp", 0.85)
    Clip(0.9).add(env(noise(4200, 900, 0.3, 0.9, 32), 0.3, 0.05), gain=1.0).add(env(sweep(170, 80, 0.05, 0.3), 0.06), gain=0.5, length=0.3).save(folder, "Smoke", 0.6)
    dig = Clip(0.8)
    for i, start in enumerate((0.0, 0.16, 0.3)):
        dig.add(env(noise(1900, 260, 0.05, 0.4, 33 + i), 0.085), start, 0.4, 2.4).add(env(sweep(130, 58, 0.03, 0.3), 0.06), start, 0.3, 0.8)
    dig.save(folder, "Dig", 0.8)
    rustle = Clip(0.55)
    for i, start in enumerate((0.0, 0.09, 0.2, 0.28)):
        rustle.add(env(noise(6500, 2600, 0.05, 0.25, 40 + i), 0.05, 0.012), start, 0.25, 0.9 - i * 0.15)
    rustle.save(folder, "Rustle", 0.5)
    rising = Clip(0.7).add(env(lambda t: math.tanh(1.8 * math.sin(2 * math.pi * (120 * t + 260 * t * t))), 0.5, 0.02), gain=0.8)
    rising.add(env(noise(5000, 2200, 0.2, 0.7, 45), 0.3, 0.1), gain=0.6).save(folder, "Overdrive", 0.75)
    Clip(0.26).add(env(sweep(420, 210, 0.02, 0.2), 0.03), gain=0.8, length=0.2).add(env(tone(1240, "soft"), 0.03), 0.13, 0.13, 0.4).save(folder, "Mine", 0.65)
    notes(Clip(0.5), [(0.0, 1567.98), (0.06, 1174.66)], "bright", 0.07, 0.4).save(folder, "Defuse", 0.65)
    Clip(0.7).add(env(lambda t: math.sin(2 * math.pi * (520 + 700 * t) * t + 2.2 * math.sin(2 * math.pi * 9 * t)), 0.24, 0.04)).add(env(tone(1318.5, "soft"), 0.16, 0.05), gain=0.35).save(folder, "Reflector", 0.65)
    Clip(0.42).add(env(lambda t: math.sin(2 * math.pi * 1720 * t + 2.6 * math.sin(2 * math.pi * 388 * t)), 0.09)).add(env(sweep(2600, 1300, 0.05, 0.4), 0.06), gain=0.5).save(folder, "Reflect", 0.75)
    roar = Clip(0.95).add(env(lambda t: math.tanh(2.6 * math.sin(2 * math.pi * (64 * t + 46 * t * t) + 0.8 * math.sin(2 * math.pi * 31 * t))), 0.42, 0.03), gain=0.9)
    roar.add(env(noise(1700, 600, 0.3, 0.95, 47), 0.32, 0.04), gain=1.5).save(folder, "Charge", 0.85)
    Clip(0.5).add(env(noise(1500, 700, 0.25, 0.5, 48), 0.24, 0.07), gain=1.0).add(env(sweep(90, 60, 0.1, 0.5), 0.2, 0.05), gain=0.25).save(folder, "Flame", 0.6)
    whistle = sweep(1750, 520, 0.9, 1.5)
    Clip(1.5).add(lambda t: whistle(t) * min(1.0, t / 0.25) * (0.35 + 0.65 * t / 1.5) * (1 - max(0.0, t - 1.35) / 0.15)).save(folder, "Whistle", 0.5)
    Clip(0.8).add(env(noise(8000, 3000, 0.3, 0.8, 49), 0.26, 0.01), gain=1.0).add(env(tone(740, "soft"), 0.05), gain=0.4, length=0.2).save(folder, "Overheat", 0.6)
    Clip(0.09).add(env(sweep(900, 380, 0.008, 0.09), 0.01, 0.0008)).add(env(noise(5200, 1500, 0.01, 0.09, 50), 0.007), gain=0.9).save(folder, "Empty", 0.55)

    notes(Clip(0.62), [(0.0, 659.3), (0.07, 880.0), (0.14, 1318.5)], tau=0.09).save(folder, "Pickup", 0.75)
    notes(Clip(0.2), [(0.0, 587.3)], "soft", 0.05).save(folder, "Beep", 0.7)
    notes(Clip(0.75), [(0.0, 880.0), (0.0, 1174.7), (0.0, 587.3)], tau=0.15).save(folder, "Go", 0.8)
    # Buttons: a round pop with a bright top, long and high enough for the speaker of a phone
    Clip(0.16).add(env(sweep(520, 1150, 0.02, 0.16), 0.032, 0.001)).add(env(tone(2093, "soft"), 0.022, 0.001), gain=0.45).add(env(noise(7000, 2500, 0.01, 0.16, 9), 0.006), gain=0.7).save(folder, "Click", 0.8)

    notes(Clip(2.5), [(0.0, 392.0), (0.14, 523.3), (0.28, 659.3), (0.42, 784.0), (0.66, 659.3), (0.8, 784.0), (0.8, 1046.5), (0.8, 523.3)], tau=0.3).save(folder, "Victory", 0.85)
    notes(Clip(1.7), [(0.0, 523.3), (0.2, 440.0), (0.4, 349.2), (0.4, 220.0)], "soft", 0.32).save(folder, "RoundOver", 0.75)

    # One second that joins up with itself: every part completes whole cycles.
    engine = Clip(1.0)
    for f, g in ((44, 0.9), (88, 0.8), (132, 0.5), (176, 0.34), (264, 0.18), (352, 0.1)):
        engine.add(lambda t, f=f: math.sin(2 * math.pi * f * t + f), gain=g)
    engine.s = [math.tanh(v * 0.9) * (0.84 + 0.16 * math.sin(2 * math.pi * 11 * i / RATE)) for i, v in enumerate(engine.s)]
    engine.save(folder, "Engine", 0.7, loop=True)
    print(len([f for f in os.listdir(folder) if f.endswith(".wav")]), "sounds in", folder)


if __name__ == "__main__":
    build(sys.argv[1])
