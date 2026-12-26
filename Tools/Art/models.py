"""Every model in the game. Change a number, run Tools/build_content.ps1, and the asset is rebuilt.

Tanks are two models: a hull standing on the ground, and a turret whose origin is the turret ring.
Keep MuzzleLength, TurretPivot and Radius in Tools/Data/tanks.json in step with the shapes here.
"""

import math

from toonmesh import Model, ball, barrel, box, cylinder, prism, rgb, side_prism, team

TRACK = rgb(58, 62, 80)
TREAD = rgb(88, 94, 116)
METAL = rgb(172, 180, 198)
STEEL = rgb(116, 124, 146)
DARK = rgb(44, 48, 66)
GLASS = rgb(40, 62, 98)
LAMP = rgb(255, 232, 140)
RED = rgb(232, 74, 66)
ORANGE = rgb(255, 158, 36)
YELLOW = rgb(255, 212, 56)
WHITE = rgb(246, 247, 250)
WOOD = rgb(196, 138, 78)
WOOD_DARK = rgb(150, 98, 52)

MODELS = []


def model(name, **kw):
    m = Model(name, **kw)
    MODELS.append(m)
    return m


# ---------------------------------------------------------------------------------------------
# Tanks
# ---------------------------------------------------------------------------------------------

def tracks(m, length, width, height, offset, wheels=4):
    """A pair of chunky caterpillar tracks."""
    x, z = length / 2, height
    shape = [(x - z * 0.55, 0), (x, z * 0.45), (x - z * 0.1, z), (-x + z * 0.1, z), (-x, z * 0.45), (-x + z * 0.55, 0)]
    for s in (1, -1):
        m.add(side_prism(shape, width, TRACK).move(y=s * offset))
        for i in range(wheels):
            t = (i + 0.5) / wheels - 0.5
            m.add(cylinder(z * 0.3, 5, STEEL, 8, outline=False).turn(roll=-90 * s).move(t * (length - z), s * (offset + width / 2), z * 0.48))
        # Tread plates across the top
        n = max(4, int(length / 24))
        for i in range(n):
            t = (i + 0.5) / n - 0.5
            m.add(box((8, width * 0.98, 3), TREAD, outline=False).move(t * (length - z * 0.7), s * offset, z))


def hatch(radius, z, x=0, y=0):
    return [cylinder(radius, 5, team(0.78), 10).move(x, y, z), box((radius * 0.9, 3.5, 3.5), DARK, outline=False).move(x, y, z + 5)]


# 1. Ranger: the all-rounder, and a nod to the blue tank of the first prototype
m = model("SM_Ranger_Hull")
tracks(m, 138, 32, 36, 47)
m.add(box((116, 70, 34), team(), 9, (0.94, 0.94)).move(z=15))
m.add(box((36, 126, 7), team(0.8), 3).move(38, 0, 37), box((36, 126, 7), team(0.8), 3).move(-40, 0, 37))
m.mirror(lambda s: cylinder(8, 6, LAMP, 8).turn(pitch=90).move(60, s * 24, 33))
m.mirror(lambda s: barrel(-70, -52, 6, STEEL, s * 22, 38))
m = model("SM_Ranger_Turret")
m.add(cylinder(33, 7, DARK, 12))
m.add(box((72, 66, 34), team(), 13, (0.86, 0.86), top=team(0.93)).move(-4, 0, 6))
m.add(box((12, 46, 13), GLASS, 3).move(29, 0, 17))
m.add(*hatch(15, 39, -12, 8))
m.add(barrel(28, 92, 8.5, METAL, 0, 21), barrel(88, 108, 12.5, STEEL, 0, 21))
m.add(cylinder(1.8, 40, DARK, 5, outline=False).move(-30, -22, 34), ball(4.5, RED, 0).move(-30, -22, 76))

# 2. Dash: a tiny buggy on four fat wheels
m = model("SM_Dash_Hull")
for sx in (1, -1):
    for s in (1, -1):
        r = 19 if sx < 0 else 16
        m.add(cylinder(r, 18, TRACK, 10).turn(roll=-90 * s).move(sx * 31, s * 30, r))
        m.add(cylinder(r * 0.5, 4, YELLOW, 8, outline=False).turn(roll=-90 * s).move(sx * 31, s * 48, r))
m.add(side_prism([(54, 14), (50, 24), (8, 38), (-44, 38), (-48, 16)], 50, team()))
m.add(side_prism([(-30, 38), (-52, 38), (-62, 56), (-50, 56)], 8, team(0.75)).move(y=22), side_prism([(-30, 38), (-52, 38), (-62, 56), (-50, 56)], 8, team(0.75)).move(y=-22))
m.add(box((18, 74, 5), team(0.88), 3).move(-56, 0, 55))
m.mirror(lambda s: cylinder(5.5, 5, LAMP, 7).turn(pitch=70).move(48, s * 15, 25))
m = model("SM_Dash_Turret")
m.add(cylinder(21, 5, DARK, 10))
m.add(prism([(26, 9), (26, -9), (4, -21), (-24, -16), (-24, 16), (4, 21)], 20, team(), 5, (0.8, 0.8), top=team(0.93)).move(z=4))
m.add(box((9, 20, 7), GLASS, 2).move(17, 0, 12))
m.add(barrel(18, 62, 5.5, METAL, 0, 13), barrel(58, 70, 8, STEEL, 0, 13))

# 3. Goliath: a rolling fortress
m = model("SM_Goliath_Hull", outline=3.2)
tracks(m, 212, 50, 54, 74, 5)
m.add(box((178, 108, 50), team(), 14, (0.92, 0.94)).move(z=22))
m.add(box((60, 196, 10), team(0.78), 4).move(58, 0, 55), box((60, 196, 10), team(0.78), 4).move(-58, 0, 55))
m.add(side_prism([(108, 26), (104, 50), (78, 70), (70, 26)], 92, team(0.85)))
m.mirror(lambda s: cylinder(10, 8, LAMP, 8).turn(pitch=80).move(96, s * 34, 50))
m.mirror(lambda s: barrel(-112, -80, 9, STEEL, s * 30, 56))
m.mirror(lambda s: box((28, 14, 14), STEEL, 3).move(-20, s * 88, 64))
m = model("SM_Goliath_Turret", outline=3.2)
m.add(cylinder(54, 9, DARK, 14))
m.add(prism([(58, 30), (58, -30), (30, -58), (-56, -52), (-66, -34), (-66, 34), (-56, 52), (30, 58)], 46, team(), 12, (0.86, 0.86), top=team(0.92)).move(z=8))
m.mirror(lambda s: box((62, 12, 30), team(0.75), 4).move(-6, s * 58, 14))
m.add(box((16, 40, 14), GLASS, 3).move(47, 0, 28))
m.add(*hatch(19, 53, -24, 18))
m.add(barrel(46, 134, 15, METAL, 0, 28), barrel(128, 158, 22, STEEL, 0, 28), barrel(96, 106, 19, STEEL, 0, 28))
m.add(box((26, 34, 16), STEEL, 4).move(-28, -20, 53), barrel(-16, 24, 4.5, DARK, -20, 62))

# 4. Longshot: thin, with a very long gun
m = model("SM_Longshot_Hull")
tracks(m, 146, 24, 30, 42, 5)
m.add(side_prism([(76, 18), (60, 34), (-60, 40), (-70, 20)], 62, team()))
m.add(box((40, 92, 6), team(0.78), 3).move(-34, 0, 31))
m.mirror(lambda s: box((34, 12, 12), rgb(116, 128, 84), 4).move(-46, s * 38, 37))
m.add(cylinder(6, 5, LAMP, 8).turn(pitch=60).move(64, 0, 31))
m = model("SM_Longshot_Turret")
m.add(cylinder(27, 5, DARK, 12))
m.add(prism([(34, 13), (34, -13), (6, -27), (-40, -22), (-40, 22), (6, 27)], 24, team(), 7, (0.82, 0.82), top=team(0.93)).move(z=4))
m.add(barrel(28, 150, 5.8, METAL, 0, 17), barrel(146, 170, 9.5, STEEL, 0, 17), barrel(70, 84, 8.5, STEEL, 0, 17))
m.add(barrel(-14, 24, 7.5, DARK, 14, 34, 8), barrel(24, 28, 6, rgb(110, 214, 255), 14, 34, 8, outline=False))
m.add(*hatch(11, 27, -20, -6))

# 5. Hornet: a spinning gun and a big drum of ammunition
m = model("SM_Hornet_Hull")
tracks(m, 122, 28, 34, 42)
m.add(box((104, 64, 30), team(), 10, (0.9, 0.9)).move(z=16))
for i, x in enumerate((-36, -10, 16)):
    m.add(box((11, 66, 5), DARK, 2, outline=False).move(x, 0, 44))
m.mirror(lambda s: cylinder(6, 5, LAMP, 8).turn(pitch=80).move(52, s * 20, 32))
m = model("SM_Hornet_Turret")
m.add(cylinder(30, 6, DARK, 12))
m.add(ball(33, team(), 1, (1, 1, 0.82)).move(-4, 0, 14))
m.add(cylinder(21, 28, STEEL, 12).turn(roll=90).move(-8, 46, 18), cylinder(9, 31, YELLOW, 8, outline=False).turn(roll=90).move(-8, 47.5, 18))
m.add(box((10, 26, 9), GLASS, 2).move(24, 0, 24))
for i in range(6):
    a = math.pi * 2 * i / 6
    m.add(barrel(22, 84, 4.2, METAL, math.cos(a) * 9.5, 16 + math.sin(a) * 9.5, 6, outline=False))
m.add(barrel(20, 34, 16, STEEL, 0, 16, 10), barrel(66, 76, 15.5, DARK, 0, 16, 10))

# 6. Scatter: short, wide and loud
m = model("SM_Scatter_Hull")
tracks(m, 132, 38, 40, 50)
m.add(prism([(66, 18), (66, -18), (44, -36), (-58, -36), (-58, 36), (44, 36)], 36, team(), 9, (0.94, 0.94)).move(z=16))
m.add(side_prism([(80, 10), (80, 30), (60, 42), (60, 10)], 72, STEEL))
m.mirror(lambda s: box((60, 34, 8), team(0.8), 4).move(-8, s * 50, 40))
m = model("SM_Scatter_Turret")
m.add(cylinder(35, 7, DARK, 12))
m.add(cylinder(39, 30, team(), 9, 32, top=team(0.93)).move(-4, 0, 6))
m.add(box((12, 34, 10), GLASS, 3).move(26, 0, 24))
m.add(barrel(24, 58, 14, METAL, 0, 19, 10, 17), barrel(54, 82, 18, STEEL, 0, 19, 10, 27))
m.add(barrel(80, 83, 21, DARK, 0, 19, 10, outline=False))
m.mirror(lambda s: box((30, 9, 14), team(0.75), 3).move(-14, s * 34, 12))
m.add(*hatch(14, 36, -14))

# 7. Boomer: a mortar on tracks
m = model("SM_Boomer_Hull", outline=2.9)
tracks(m, 164, 36, 40, 58, 5)
m.add(box((140, 84, 32), team(), 10, (0.95, 0.95)).move(z=18))
m.mirror(lambda s: side_prism([(-70, 34), (-100, 6), (-92, 0), (-62, 24)], 12, STEEL).move(y=s * 34))
m.add(box((34, 118, 8), team(0.8), 3).move(48, 0, 41))
m.mirror(lambda s: cylinder(8, 6, LAMP, 8).turn(pitch=90).move(72, s * 30, 36))
for i in range(3):
    m.add(cylinder(8, 20, ORANGE, 8, outline=False).move(-54, -22 + i * 22, 50), cylinder(8, 10, DARK, 8, 0, outline=False).move(-54, -22 + i * 22, 70))
m = model("SM_Boomer_Turret", outline=2.9)
m.add(cylinder(43, 8, DARK, 14))
m.mirror(lambda s: box((62, 14, 44), team(), 6, (0.8, 1.0)).move(-4, s * 28, 6))
m.add(box((22, 50, 34), team(0.82), 6).move(-34, 0, 7))
m.add(barrel(-26, 62, 20, METAL, 0, 0, 12).turn(pitch=20).move(6, 0, 28), barrel(58, 80, 26, STEEL, 0, 0, 12).turn(pitch=20).move(6, 0, 28))
m.add(barrel(79, 82, 19, DARK, 0, 0, 12, outline=False).turn(pitch=20).move(6, 0, 28))

# 8. Gemini: two of everything
m = model("SM_Gemini_Hull")
tracks(m, 150, 34, 38, 53)
m.add(box((128, 82, 34), team(), 11, (0.94, 0.94)).move(z=16))
m.add(box((120, 12, 6), WHITE, 2, outline=False).move(0, 0, 50))
m.add(box((30, 136, 8), team(0.8), 3).move(-46, 0, 39))
m.mirror(lambda s: cylinder(8, 6, LAMP, 8).turn(pitch=90).move(65, s * 28, 34))
m.mirror(lambda s: barrel(-78, -56, 6.5, STEEL, s * 28, 40))
m = model("SM_Gemini_Turret")
m.add(cylinder(38, 7, DARK, 12))
m.add(box((74, 88, 30), team(), 14, (0.88, 0.9), top=team(0.93)).move(-4, 0, 6))
m.add(box((60, 12, 6), WHITE, 2, outline=False).move(-6, 0, 36))
m.add(box((10, 20, 11), GLASS, 2).move(31, 0, 18))
for s in (1, -1):
    m.add(box((30, 26, 24), team(0.8), 6).move(22, s * 27, 9))
    m.add(barrel(32, 92, 8, METAL, s * 27, 21), barrel(88, 106, 11.5, STEEL, s * 27, 21))
    m.add(*hatch(12, 36, -20, s * 24))

# 9. Ricochet: a long flat gun that fires rubber-hard balls
m = model("SM_Ricochet_Hull")
tracks(m, 140, 30, 34, 45)
m.add(prism([(74, 0), (52, -34), (-60, -34), (-70, -18), (-70, 18), (-60, 34), (52, 34)], 32, team(), 9, (0.92, 0.92)).move(z=15))
m.mirror(lambda s: side_prism([(50, 34), (44, 46), (-54, 52), (-62, 34)], 12, team(0.78)).move(y=s * 44))
m.mirror(lambda s: cylinder(6.5, 5, LAMP, 8).turn(pitch=80).move(56, s * 18, 32))
m.add(barrel(-76, -58, 8, STEEL, 0, 36))
m = model("SM_Ricochet_Turret")
m.add(cylinder(32, 6, DARK, 12))
m.add(prism([(38, 16), (38, -16), (8, -32), (-34, -24), (-34, 24), (8, 32)], 27, team(), 8, (0.84, 0.84), top=team(0.93)).move(z=5))
m.add(box((9, 22, 9), GLASS, 2).move(30, 0, 18))
m.add(barrel(30, 100, 7.5, METAL, 0, 17), barrel(48, 62, 13, rgb(255, 206, 60), 0, 17, 10), barrel(70, 84, 13, rgb(255, 206, 60), 0, 17, 10), barrel(98, 116, 12, STEEL, 0, 17))
m.mirror(lambda s: cylinder(9, 12, ORANGE, 10).move(-18, s * 13, 31))
m.mirror(lambda s: ball(9, YELLOW, 1, (1, 1, 0.7), outline=False).move(-18, s * 13, 43))

# 10. Dozer: a plough with a tank behind it
m = model("SM_Dozer_Hull", outline=3.0)
tracks(m, 176, 42, 46, 62, 5)
m.add(box((146, 88, 42), team(), 11, (0.93, 0.94)).move(-6, 0, 19))
m.add(box((40, 160, 9), team(0.78), 4).move(-44, 0, 47))
m.add(side_prism([(92, 2), (112, 2), (104, 22), (106, 42), (116, 58), (100, 58), (92, 40)], 196, YELLOW))
for y in (-72, -36, 0, 36, 72):
    m.add(side_prism([(101, 6), (112, 6), (106, 22), (108, 40), (113, 52), (108, 54), (100, 40)], 13, DARK, outline=False).move(y=y))
m.mirror(lambda s: box((44, 13, 13), STEEL, 3).move(76, s * 34, 18))
m.mirror(lambda s: cylinder(8, 7, LAMP, 8).turn(pitch=80).move(62, s * 26, 48))
m.mirror(lambda s: cylinder(7, 34, STEEL, 8).move(-62, s * 28, 58))
m = model("SM_Dozer_Turret", outline=3.0)
m.add(cylinder(42, 8, DARK, 14))
m.add(box((80, 78, 34), team(), 12, (0.84, 0.86), top=team(0.93)).move(-8, 0, 7))
m.add(box((13, 50, 15), GLASS, 3).move(28, 0, 19))
m.add(*hatch(16, 41, -20, -12))
m.add(barrel(30, 78, 12, METAL, 0, 22), barrel(72, 94, 17, STEEL, 0, 22))
m.add(cylinder(8, 9, ORANGE, 8).move(8, 22, 41))

# ---------------------------------------------------------------------------------------------
# Shells and pickups
# ---------------------------------------------------------------------------------------------

m = model("SM_Shell", outline=2.4, shade=1.0)
m.add(barrel(-15, 7, 9, ORANGE, sides=10), barrel(7, 24, 9, YELLOW, sides=10, end_radius=1.5), barrel(-19, -15, 7, DARK, sides=10, outline=False))
m = model("SM_Shell_Big", outline=2.6, shade=1.0)
m.add(ball(12, DARK, 1), barrel(-3, 3, 12.8, ORANGE, sides=12, outline=False), barrel(-20, -9, 8, STEEL, sides=8, end_radius=6))

m = model("SM_Pickup_Fuel", shade=0.85)
m.add(box((30, 54, 62), rgb(255, 152, 28), 6).move(z=-30), box((32, 40, 9), rgb(255, 206, 80), 0, outline=False).move(z=-8))
m.add(box((12, 34, 8), rgb(200, 104, 14), 3).move(0, -6, 36), cylinder(8, 14, DARK, 8).move(0, 19, 31))
m.mirror(lambda s: cylinder(15, 2.5, rgb(255, 240, 200), 10, outline=False).turn(pitch=-90 * s).move(s * 14.5, -2, -2))

m = model("SM_Pickup_Health", shade=0.85)
m.add(box((50, 64, 44), rgb(70, 200, 104), 7).move(z=-24), box((30, 10, 4), WHITE, 0, outline=False).move(z=20), box((10, 30, 4), WHITE, 0, outline=False).move(z=20.2))
m.mirror(lambda s: box((4, 30, 10), WHITE, 0, outline=False).move(s * 25, 0, -8))
m.mirror(lambda s: box((4, 10, 28), WHITE, 0, outline=False).move(s * 25.2, 0, -17))
m.add(box((8, 26, 8), DARK, 2).move(-18, 0, 20))


def chevron(x, paint):
    """Two bars that meet in a point facing +X."""
    parts = []
    for s in (1, -1):
        pts = [(x + 20, 0), (x + 2, 0), (x - 16, s * 34), (x + 2, s * 34)]
        parts.append(prism(pts, 15, paint, 3).move(z=-6))
    return parts


m = model("SM_Pickup_Speed", shade=0.9)
m.add(*chevron(18, YELLOW), *chevron(-6, rgb(255, 176, 32)), *chevron(-30, rgb(240, 128, 28)))

m = model("SM_Pickup_Shield", shade=0.9)
shield = [(34, -30), (34, 30), (4, 34), (-22, 22), (-40, 0), (-22, -22), (4, -34)]
m.add(prism(shield, 13, rgb(52, 156, 240), 4).move(z=-6))
m.add(prism([(p[0] * 0.66, p[1] * 0.66) for p in shield], 16, WHITE, 2, outline=False).move(z=-6))
m.add(prism([(p[0] * 0.4, p[1] * 0.4) for p in shield], 19, rgb(52, 156, 240), 2, outline=False).move(z=-6))

m = model("SM_Pickup_Ammo", shade=0.85)
OLIVE = rgb(116, 142, 78)
m.add(box((44, 76, 34), OLIVE, 5).move(z=-30), box((47, 79, 8), rgb(86, 108, 58), 3).move(z=-16))
m.mirror(lambda s: box((3, 44, 9), YELLOW, 0, outline=False).move(s * 22.5, 0, -10))
for y in (-24, 0, 24):
    m.add(cylinder(9.5, 34, rgb(255, 188, 60), 9).move(0, y, -2), cylinder(9.5, 20, rgb(240, 90, 48), 9, 1.5).move(0, y, 32))

m = model("SM_Pickup_Damage", shade=0.9)
m.add(barrel(-36, 8, 23, rgb(226, 62, 76), sides=12), barrel(8, 44, 23, rgb(255, 214, 70), sides=12, end_radius=3), barrel(-42, -36, 25, DARK, sides=12))
m.add(barrel(-24, -14, 24, WHITE, sides=12, outline=False))

m = model("SM_Pickup_Radar", shade=0.9)
m.add(cylinder(26, 10, DARK, 12).move(z=-32), cylinder(8, 26, STEEL, 8).move(z=-24))
m.add(cylinder(12, 16, rgb(120, 255, 190), 14, 40).turn(pitch=-32).move(4, 0, 0), cylinder(33, 3, rgb(46, 120, 104), 14, outline=False).turn(pitch=-32).move(-5, 0, 14))
m.add(barrel(0, 26, 3, WHITE, sides=6, outline=False).turn(pitch=58).move(-4, 0, 14), ball(7, RED, 1).move(12, 0, 40))

# Lies almost flat on the ground. The ring around it is a part of its own.
m = model("SM_Mine", outline=2.4, shade=0.9)
m.add(cylinder(30, 9, rgb(74, 80, 102), 12, 26), cylinder(20, 7, rgb(98, 106, 132), 12, 16).move(z=8), cylinder(7, 6, RED, 8).move(z=14))
for i in range(6):
    a = 2 * math.pi * i / 6
    m.add(cylinder(4, 8, STEEL, 6, 3).move(23 * math.cos(a), 23 * math.sin(a), 7))

# Earth and sandbags around a tank of one metre radius. Scaled to the real one.
m = model("SM_Trench", outline=2.6, shade=0.72)
for i in range(16):
    a = 2 * math.pi * i / 16
    m.add(ball(30, rgb(150, 108, 68) if i % 2 else rgb(132, 94, 60), 1, (1, 1, 0.62), 0.12, i + 40).move(128 * math.cos(a), 128 * math.sin(a), 6))
for i in range(11):
    a = 2 * math.pi * (i + 0.5) / 11
    m.add(box((26, 58, 20), rgb(222, 190, 132) if i % 2 else rgb(206, 172, 116), 8).turn(yaw=math.degrees(a)).move(118 * math.cos(a), 118 * math.sin(a), 24))

# Only seen from the turret. Black takes the colours of the sky, white stays a cloud. See M_Sky.
m = model("SM_Sky", outline=0, shade=1.0)
m.add(ball(18000, rgb(0, 0, 0), 3, smooth=True))
for i, (yaw, high, size) in enumerate(((8, 15, 1.0), (47, 22, 0.8), (83, 13, 1.2), (128, 19, 0.9), (166, 14, 1.1), (205, 24, 0.75), (242, 14, 1.15), (281, 20, 0.9), (322, 12, 1.0))):
    a, h = math.radians(yaw), math.radians(high)
    x, y, z = 15500 * math.cos(h) * math.cos(a), 15500 * math.cos(h) * math.sin(a), 15500 * math.sin(h)
    for side, lift, r in ((-1.5, 0, 0.6), (-0.6, 0.3, 0.9), (0.5, 0.35, 1.0), (1.5, 0, 0.62)):
        m.add(ball(1150 * size * r, WHITE, 1, (1, 1, 0.62), 0.05, i + 3).move(x - math.sin(a) * side * 1150 * size, y + math.cos(a) * side * 1150 * size, z + lift * 900 * size))

# A flat ring with an inner edge at 94 cm: scaled to the size of a tank or of an explosion
m = model("SM_Ring", outline=0, shade=1.0)
SEGMENTS = 36
for i in range(SEGMENTS):
    a, b = 2 * math.pi * i / SEGMENTS, 2 * math.pi * (i + 1) / SEGMENTS
    m.add(prism([(100 * math.cos(a), 100 * math.sin(a)), (100 * math.cos(b), 100 * math.sin(b)), (92 * math.cos(b), 92 * math.sin(b)), (92 * math.cos(a), 92 * math.sin(a))], 2, WHITE))

m = model("SM_AimDot", outline=2.2, shade=1.0)
m.add(cylinder(10, 1, WHITE, 10))
m = model("SM_Puff", outline=0, shade=1.0)
m.add(ball(50, WHITE, 1))
m = model("SM_Bubble", outline=0, shade=1.0)
m.add(ball(50, WHITE, 2, smooth=True))

# ---------------------------------------------------------------------------------------------
# Arena. A cell is 220 x 220.
# ---------------------------------------------------------------------------------------------

# The floor of the showroom and the water in every pond. The ground itself is made by ToonArena.
m = model("SM_Plane", outline=0, shade=1.0)
m.add(box((100, 100, 1), WHITE, 0).move(z=-1))


def bricks(name, light, mid, dark):
    m = model(name, outline=3.4, shade=0.78)
    m.add(box((214, 214, 66), mid, 10, top=light), box((206, 206, 64), light, 10).move(z=62))
    m.add(box((222, 222, 18), dark, 12, top=mid).move(z=120))
    m.add(box((150, 150, 6), light, 10, outline=False).move(z=136))
    for s in (1, -1):
        for y, z, w in ((-58, 20, 62), (46, 14, 78), (-20, 78, 84), (70, 84, 50)):
            m.add(box((6, w, 30), dark, 0, outline=False).move(s * 105, y * s, z), box((w, 6, 30), dark, 0, outline=False).move(y * s, s * 105, z))
    return m


bricks("SM_Wall_Brick", rgb(214, 206, 196), rgb(188, 178, 170), rgb(150, 142, 142))
bricks("SM_Wall_Sand", rgb(244, 206, 140), rgb(230, 184, 114), rgb(198, 148, 86))



def cracks(m, reach, top, paint, seed):
    """Dark zigzags over the top and down the sides, so everybody sees that this wall gives way."""
    import random
    rnd = random.Random(seed)
    for start in range(3):
        angle = 2.1 * start + rnd.uniform(-0.3, 0.3)
        x, y = rnd.uniform(-14, 14), rnd.uniform(-14, 14)
        while max(abs(x), abs(y)) < reach - 8:
            turn = angle + rnd.uniform(-0.7, 0.7)
            length = rnd.uniform(26, 40)
            nx, ny = x + math.cos(turn) * length, y + math.sin(turn) * length
            nx, ny = max(-reach, min(reach, nx)), max(-reach, min(reach, ny))
            size = math.hypot(nx - x, ny - y)
            if size < 4:
                break
            m.add(box((size + 6, 9, 5), paint, 0, outline=False).turn(yaw=math.degrees(math.atan2(ny - y, nx - x))).move((x + nx) / 2, (y + ny) / 2, top - 2))
            x, y = nx, ny
        # and down the side it ran into
        side = (1, 0) if abs(x) > abs(y) else (0, 1)
        sign = 1 if (x if side[0] else y) > 0 else -1
        for i in range(3):
            shift = rnd.uniform(-12, 12)
            low = top - 34 - i * 30
            if low < 0:
                break
            spot = (sign * (reach + 1), y + shift) if side[0] else (x + shift, sign * (reach + 1))
            m.add(box((5, 9, 36) if side[0] else (9, 5, 36), paint, 0, outline=False).move(spot[0], spot[1], low))


def cracked(name, light, mid, dark):
    """A lower wall with chipped corners, and the heap it is just before it falls."""
    m = model("SM_Cracked_" + name, outline=3.4, shade=0.8)
    m.add(prism([(104, 74), (74, 104), (-88, 104), (-104, 88), (-104, -62), (-62, -104), (92, -104), (104, -92)], 104, mid, 7, (0.98, 0.98), top=light))
    m.add(box((70, 52, 26), light, 8).turn(yaw=14).move(-34, 40, 100), box((52, 40, 20), mid, 6).turn(yaw=-20).move(44, -46, 100))
    cracks(m, 101, 105, dark, 5)
    m = model("SM_Cracked_%s_Hit" % name, outline=3.4, shade=0.8)
    m.add(prism([(104, 40), (50, 104), (-70, 104), (-104, 64), (-104, -40), (-40, -104), (64, -104), (104, -66)], 58, mid, 7, (0.95, 0.95), top=light))
    for x, y, z, w, d, h, yaw in ((-36, 34, 54, 76, 54, 40, 24), (46, -38, 54, 60, 48, 30, -31), (40, 52, 52, 40, 34, 22, 50), (-54, -46, 52, 46, 40, 26, 8), (92, 84, 0, 40, 34, 24, 36), (-94, 92, 0, 34, 30, 20, -18), (88, -94, 0, 36, 32, 22, 12)):
        m.add(box((w, d, h), light if (w + d) % 4 else mid, 5).turn(yaw=yaw).move(x, y, z))
    cracks(m, 96, 59, dark, 9)


cracked("Brick", rgb(222, 198, 176), rgb(200, 164, 138), rgb(82, 62, 60))
cracked("Sand", rgb(250, 222, 166), rgb(238, 198, 132), rgb(122, 80, 44))
cracked("Ice", rgb(226, 246, 255), rgb(178, 222, 246), rgb(58, 106, 158))

m = model("SM_Wall_Ice", outline=3.4, shade=0.82)
m.add(box((214, 214, 128), rgb(150, 214, 244), 26, (0.92, 0.92), top=rgb(222, 244, 255)))
m.add(prism([(60, -20), (30, 50), (-40, 40), (-60, -30), (10, -60)], 30, rgb(196, 234, 252), 8, (0.8, 0.8), top=WHITE).move(z=122))
m.mirror(lambda s: box((8, 60, 50), rgb(204, 238, 254), 0, outline=False).move(s * 104, s * 30, 40))

m = model("SM_Wall_Hedge", outline=3.6, shade=0.62)
m.add(box((216, 216, 96), rgb(70, 164, 72), 26))
for i, (x, y, r) in enumerate(((-58, -56, 62), (56, -60, 58), (60, 56, 64), (-54, 60, 58), (0, 0, 68))):
    m.add(ball(r, rgb(84, 186, 80) if i % 2 else rgb(98, 200, 90), 1, (1, 1, 0.72), 0.09, i + 3).move(x, y, 96))

m = model("SM_Wall_Mesa", outline=3.6, shade=0.66)
m.add(box((218, 218, 70), rgb(204, 112, 62), 22), box((206, 202, 60), rgb(228, 144, 82), 26).move(3, -4, 68), box((186, 190, 40), rgb(240, 168, 100), 26, top=rgb(250, 190, 122)).move(-5, 4, 126))

m = model("SM_Wall_Snow", outline=3.6, shade=0.74)
m.add(box((218, 218, 88), rgb(178, 206, 232), 24))
for i, (x, y, r) in enumerate(((-52, -50, 70), (54, -52, 64), (52, 54, 70), (-52, 54, 66), (0, 0, 74))):
    m.add(ball(r, WHITE if i % 2 else rgb(236, 244, 252), 1, (1, 1, 0.62), 0.06, i + 11).move(x, y, 90))

m = model("SM_Tree_Round", outline=3.4, shade=0.66)
m.add(cylinder(20, 84, rgb(150, 100, 60), 7, 14))
m.add(ball(88, rgb(92, 190, 82), 1, (1, 1, 0.84), 0.08, 2).move(0, 0, 136), ball(58, rgb(122, 212, 96), 1, (1, 1, 0.85), 0.08, 5).move(30, -26, 190))

m = model("SM_Tree_Pine", outline=3.4, shade=0.7)
m.add(cylinder(17, 60, rgb(132, 90, 58), 7))
for r, z, h in ((98, 44, 92), (78, 100, 84), (54, 152, 84)):
    m.add(cylinder(r, h, rgb(54, 136, 104), 8, 6).move(z=z))
    m.add(cylinder(r * 0.6, h * 0.56, WHITE, 8, 3, outline=False).move(z=z + h * 0.5))

m = model("SM_Cactus", outline=3.2, shade=0.74)
m.add(cylinder(34, 150, rgb(86, 176, 92), 8, 29), ball(29, rgb(104, 196, 104), 1, (1, 1, 0.8)).move(z=150))
m.add(cylinder(17, 44, rgb(86, 176, 92), 7).turn(roll=-90).move(0, 22, 74), cylinder(17, 62, rgb(98, 190, 100), 7, 14).move(0, 66, 62))
m.add(cylinder(16, 40, rgb(86, 176, 92), 7).turn(roll=90).move(0, -22, 98), cylinder(16, 46, rgb(98, 190, 100), 7, 13).move(0, -60, 86))
m.add(ball(12, rgb(255, 120, 170), 0).move(6, 0, 178))

# What a crusher leaves of a tree: a stump and a flat crown. Low enough to drive over.
m = model("SM_Tree_Round_Down", outline=2.6, shade=0.8)
m.add(cylinder(19, 20, rgb(150, 100, 60), 7, 16), cylinder(13, 1, rgb(232, 196, 138), 7, outline=False).move(z=20))
for i, (x, y, r) in enumerate(((52, 18, 50), (-34, 46, 44), (-30, -46, 48), (38, -44, 36))):
    m.add(ball(r, rgb(92, 190, 82) if i % 2 else rgb(76, 166, 72), 1, (1, 1, 0.24), 0.12, i + 2).move(x, y, 8))
m = model("SM_Tree_Pine_Down", outline=2.6, shade=0.8)
m.add(cylinder(17, 20, rgb(132, 90, 58), 7, 14), cylinder(11, 1, rgb(226, 190, 140), 7, outline=False).move(z=20))
for i, (x, y, r) in enumerate(((60, 0, 50), (104, 6, 34), (-24, 44, 40), (-30, -42, 38))):
    m.add(cylinder(r, 15, rgb(54, 136, 104) if i % 2 else rgb(46, 118, 92), 8, r * 0.5).move(x, y, 0), cylinder(r * 0.45, 5, WHITE, 8, r * 0.2, outline=False).move(x, y, 14))
m = model("SM_Cactus_Down", outline=2.6, shade=0.8)
m.add(cylinder(32, 16, rgb(86, 176, 92), 8, 28), cylinder(20, 1, rgb(196, 230, 160), 8, outline=False).move(z=16))
m.add(barrel(24, 118, 17, rgb(98, 190, 100), 16, 12, 8), barrel(-92, -30, 13, rgb(86, 176, 92), -22, 10, 8), ball(9, rgb(255, 120, 170), 0).move(124, 16, 12))

for name, a, b in (("SM_Rock_Grey", rgb(168, 172, 184), rgb(142, 146, 162)), ("SM_Rock_Sand", rgb(230, 172, 108), rgb(208, 142, 84)), ("SM_Rock_Snow", rgb(214, 230, 244), rgb(150, 170, 196))):
    m = model(name, outline=3.4, shade=0.68)
    m.add(ball(96, a, 1, (1, 0.94, 0.74), 0.13, 7).move(z=44), ball(50, b, 1, (1, 1, 0.8), 0.14, 9).move(58, 48, 26), ball(38, b, 1, (1, 1, 0.8), 0.14, 4).move(-62, -46, 20))

m = model("SM_Crate", outline=3.2, shade=0.8)
m.add(box((176, 176, 146), WOOD, 0))
for s in (1, -1):
    for t in (1, -1):
        m.add(box((26, 26, 154), WOOD_DARK, 4).move(s * 80, t * 80, -2))
    m.add(box((186, 24, 14), WOOD_DARK, 3).move(0, s * 80, 140), box((24, 186, 14), WOOD_DARK, 3).move(s * 80, 0, 140))
m.add(box((200, 24, 8), WOOD_DARK, 0, outline=False).turn(yaw=45).move(z=142))

m = model("SM_Crate_Hit", outline=3.2, shade=0.8)
m.add(box((168, 168, 104), WOOD, 0))
for s in (1, -1):
    for t in (1, -1):
        m.add(box((26, 26, 112 if s * t > 0 else 84), WOOD_DARK, 4).move(s * 78, t * 78, -2))
m.add(box((178, 24, 14), WOOD_DARK, 3).turn(yaw=7).move(0, 76, 98), box((24, 120, 14), WOOD_DARK, 3).turn(yaw=-16).move(70, -24, 100))
m.add(box((150, 34, 9), rgb(214, 160, 98), 0).turn(yaw=28, pitch=5).move(-6, -14, 104), box((96, 30, 9), rgb(170, 116, 62), 0).turn(yaw=-52, pitch=-7).move(24, 30, 106))
m.add(box((60, 70, 6), DARK, 0, outline=False).turn(yaw=20).move(-36, 34, 101))
m.add(box((70, 20, 9), WOOD_DARK, 0).turn(yaw=62).move(98, 64, 0), box((56, 18, 9), WOOD, 0).turn(yaw=-24).move(-60, -102, 0))

# ---------------------------------------------------------------------------------------------
# Small plants and stones. No outlines: they are part of the ground, not something to drive around.
# ---------------------------------------------------------------------------------------------


def tuft(m, blades, height, spread, paints, seed):
    """Blades of grass that lean outwards."""
    import random
    rnd = random.Random(seed)
    for i in range(blades):
        a = 2 * math.pi * i / blades + rnd.uniform(-0.4, 0.4)
        r, h, lean = rnd.uniform(0.2, 1.0) * spread, height * rnd.uniform(0.7, 1.1), rnd.uniform(8, 20)
        c, s = math.cos(a), math.sin(a)
        x, y = c * r, s * r
        base = [(x + s * 5, y - c * 5, 0), (x - s * 5, y + c * 5, 0), (x + c * 5, y + s * 5, 0)]
        tip = (x + c * lean, y + s * lean, h)
        part = cylinder(1, 1, paints[i % len(paints)], 3, outline=False)
        part.faces = [list(reversed(base)), [base[0], base[1], tip], [base[1], base[2], tip], [base[2], base[0], tip]]
        m.add(part)


m = model("SM_Grass", outline=0, shade=0.86)
tuft(m, 7, 34, 24, [rgb(98, 176, 62), rgb(122, 198, 78), rgb(84, 158, 56)], 3)
m = model("SM_Flowers", outline=0, shade=0.9)
tuft(m, 5, 24, 26, [rgb(98, 176, 62), rgb(84, 158, 56)], 8)
for x, y, z, paint in ((-22, 10, 30, WHITE), (16, -20, 34, YELLOW), (20, 22, 28, rgb(255, 128, 176)), (-8, -28, 26, WHITE), (-30, -14, 22, YELLOW)):
    m.add(cylinder(9, 3, paint, 6, 7, outline=False).move(x, y, z), cylinder(3.5, 2, ORANGE, 5, outline=False).move(x, y, z + 3))
m = model("SM_DryGrass", outline=0, shade=0.86)
tuft(m, 8, 40, 20, [rgb(206, 176, 92), rgb(186, 152, 74), rgb(222, 194, 116)], 12)
for name, a, b in (("SM_Pebbles_Grey", rgb(166, 170, 180), rgb(140, 146, 158)), ("SM_Pebbles_Sand", rgb(214, 158, 98), rgb(188, 130, 78)), ("SM_Pebbles_Snow", rgb(170, 190, 214), rgb(146, 168, 196))):
    m = model(name, outline=0, shade=0.8)
    m.add(ball(17, a, 0, (1, 0.9, 0.6), 0.12, 3, outline=False).move(0, 0, 4), ball(11, b, 0, (1, 1, 0.6), 0.1, 5, outline=False).move(27, 12, 3), ball(8, a, 0, (1, 1, 0.6), 0.1, 7, outline=False).move(-14, 25, 2))
m = model("SM_SnowLumps", outline=0, shade=0.9)
m.add(ball(34, WHITE, 1, (1, 0.8, 0.26), 0.06, 3, outline=False), ball(22, rgb(236, 245, 253), 1, (1, 1, 0.3), 0.06, 6, outline=False).move(38, 18, 0), ball(15, WHITE, 1, (1, 1, 0.32), 0.05, 9, outline=False).move(-28, 28, 0))

m = model("SM_Podium", outline=4, shade=0.86)
m.add(cylinder(190, 22, rgb(44, 58, 108), 28), cylinder(172, 34, rgb(250, 192, 44), 28), cylinder(150, 36, rgb(255, 226, 128), 28, outline=False), cylinder(128, 37, rgb(250, 192, 44), 28, outline=False))
