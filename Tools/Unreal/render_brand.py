"""Renders the two pictures the game is presented with: a battle for the title image, and one tank for the icon.

Everything in them is from the game itself. Run it with Tools/build_brand.ps1, which adds the logo and makes all sizes.
Nothing is saved in the project: the scene only exists while this script runs.
"""

import json
import math
import os
import random

import unreal

TOOLS = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_intermediate_dir()), "ToonContent", "Brand")
QUICK = os.environ.get("TOON_QUICK") == "1"  # small pictures, to try something out
ROOT = "/Game/ToonTanks"
FAR = 60000.0  # the icon's tank stands up here, away from the battle

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
load = unreal.EditorAssetLibrary.load_asset
rnd = random.Random(7)


def srgb(r, g, b):
    def lin(v):
        v /= 255.0
        return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4
    return unreal.LinearColor(lin(r), lin(g), lin(b), 1.0)


def rot(pitch=0.0, yaw=0.0, roll=0.0):
    return unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw)


def spawn(cls, location, rotation=None):
    return actors.spawn_actor_from_class(cls, location, rotation or rot())


def mesh(name, location, rotation=None, scale=1.0, shadow=True):
    actor = spawn(unreal.StaticMeshActor, location, rotation)
    part = actor.static_mesh_component
    part.set_mobility(unreal.ComponentMobility.MOVABLE)
    part.set_static_mesh(load("%s/Meshes/%s" % (ROOT, name)))
    part.set_cast_shadow(shadow)
    actor.set_actor_scale3d(scale if isinstance(scale, unreal.Vector) else unreal.Vector(scale, scale, scale))
    return actor, part


def paint(part, material, **colors):
    dynamic = part.create_dynamic_material_instance(0, load("%s/Materials/%s" % (ROOT, material)))
    for name, value in colors.items():
        if isinstance(value, str):
            dynamic.set_texture_parameter_value(name, load("%s/Skins/T_Skin_%s" % (ROOT, value)))
        else:
            dynamic.set_vector_parameter_value(name, value)
    return dynamic


TANKS = {t["Name"]: t for t in json.load(open(os.path.join(TOOLS, "Data", "tanks.json"), encoding="utf-8"))}


def tank(name, location, body, gun, color, skin="Plain"):
    """body: rotation of the hull. gun: where the turret points, relative to the hull. Returns where the muzzle is."""
    _, hull = mesh("SM_%s_Hull" % name, location, body)
    paint(hull, "M_Tank", TeamColor=color, Skin=skin)
    pivot = TANKS[name]["TurretPivot"]
    place = unreal.Transform(location=location, rotation=body, scale=unreal.Vector(1, 1, 1))
    ring = unreal.MathLibrary.transform_location(place, unreal.Vector(pivot["X"], pivot["Y"], pivot["Z"]))
    aim = unreal.MathLibrary.compose_rotators(gun, body)
    _, turret = mesh("SM_%s_Turret" % name, ring, aim)
    paint(turret, "M_Tank", TeamColor=color, Skin=skin)
    forward = unreal.MathLibrary.get_forward_vector(aim)
    return ring + forward * TANKS[name]["MuzzleLength"] + unreal.Vector(0, 0, 21), forward


def puff(location, size, color):
    _, part = mesh("SM_Puff", location, rot(rnd.uniform(0, 360), rnd.uniform(0, 360)), size / 100.0, False)
    paint(part, "M_Puff", Color=color)


WHITE, GREY, DARK = srgb(250, 250, 250), srgb(196, 202, 212), srgb(74, 76, 92)
FIRE, SPARK, DIRT = srgb(255, 128, 32), srgb(255, 214, 64), srgb(214, 190, 150)


def cloud(middle, radius, count, size, colors, flat=1.0):
    for _ in range(count):
        a, h, r = rnd.uniform(0, 2 * math.pi), rnd.uniform(-1, 1), radius * rnd.random() ** 0.45
        k = math.sqrt(1 - h * h)
        spot = unreal.Vector(math.cos(a) * k, math.sin(a) * k, h * flat) * r
        puff(middle + spot, size * rnd.uniform(0.6, 1.1), rnd.choice(colors))


def explosion(middle, size):
    cloud(middle + unreal.Vector(30, 0, size * 0.1), size * 0.9, 34, size * 0.8, [DARK, DARK, GREY])
    cloud(middle + unreal.Vector(-size * 0.25, 0, 0), size * 0.72, 34, size * 0.62, [FIRE])
    cloud(middle + unreal.Vector(-size * 0.55, 0, 0), size * 0.42, 18, size * 0.5, [SPARK, SPARK, WHITE])
    for _ in range(26):  # pieces that fly
        a, up = rnd.uniform(0, 2 * math.pi), rnd.uniform(0.15, 1.0)
        way = unreal.Vector(math.cos(a) * 0.5, math.sin(a), up)
        puff(middle + way * size * rnd.uniform(1.25, 2.1), size * rnd.uniform(0.07, 0.2), rnd.choice([DARK, FIRE, SPARK]))


def shot(muzzle, forward, flight, bend=0.0, big=1.0):
    """Flash at the barrel, and a shell with its trail."""
    for i in range(5):
        puff(muzzle + forward * (10 + i * 13), (70 - i * 7) * big, [SPARK, WHITE, SPARK, FIRE, SPARK][i])
    cloud(muzzle + forward * 16, 42 * big, 9, 36 * big, [WHITE, GREY])
    side = unreal.Vector(-forward.y, forward.x, 0)
    steps = int(flight / 34)
    for i in range(steps):
        t = i / steps
        puff(muzzle + forward * flight * t + side * bend * t * t, (18 + 22 * (1 - t)) * big, WHITE if i % 3 else GREY)
    mesh("SM_Shell", muzzle + forward * (flight + 26) + side * bend, unreal.MathLibrary.make_rot_from_x(forward), 2.1 * big, False)


def eye(name, width, height, location, rotation, fov):
    """A camera that writes a PNG."""
    camera = spawn(unreal.SceneCapture2D, location, rotation)
    lens = camera.capture_component2d
    film = unreal.RenderingLibrary.create_render_target2d(world, 64, 64, unreal.TextureRenderTargetFormat.RTF_RGBA8, srgb(0, 0, 0), False)
    film.set_editor_property("target_gamma", 2.2)  # like a screen
    unreal.RenderingLibrary.resize_render_target2d(film, width, height)  # last, because the line above cuts big ones to 2048
    lens.set_editor_property("texture_target", film)
    lens.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
    lens.set_editor_property("capture_every_frame", False)
    lens.set_editor_property("capture_on_movement", False)
    lens.set_editor_property("fov_angle", fov)
    # The same picture settings as the camera in the game: colours as they are, no film look
    look = unreal.PostProcessSettings()
    for key, value in (("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL), ("auto_exposure_apply_physical_camera_exposure", False), ("auto_exposure_bias", 0.0), ("vignette_intensity", 0.0),
                       ("motion_blur_amount", 0.0), ("tone_curve_amount", 0.0), ("expand_gamut", 0.0), ("blue_correction", 0.0), ("bloom_intensity", 0.0)):
        look.set_editor_property("override_" + key, True)
        look.set_editor_property(key, value)
    lens.set_editor_property("post_process_settings", look)
    lens.set_editor_property("post_process_blend_weight", 1.0)

    def take(suffix=""):
        lens.capture_scene()
        unreal.RenderingLibrary.export_render_target(world, lens.texture_target, OUT, "%s%s.png" % (name, suffix))
        unreal.log("ToonBrand: %s%s" % (name, suffix))
    return take


world = None
walls = {}


def build():
    global world, title, icon
    world = unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
    os.makedirs(OUT, exist_ok=True)

    sun = spawn(unreal.DirectionalLight, unreal.Vector(0, 0, 2000), rot(-40, 28))
    light = sun.get_component_by_class(unreal.DirectionalLightComponent)
    light.set_mobility(unreal.ComponentMobility.MOVABLE)
    light.set_editor_property("intensity", 2.6)
    light.set_editor_property("light_color", unreal.Color(r=255, g=246, b=228, a=255))
    light.set_editor_property("dynamic_shadow_distance_movable_light", 9000.0)
    light.set_editor_property("dynamic_shadow_cascades", 3)

    # ---------------------------------------------------------------------------------------------
    # The battle
    # ---------------------------------------------------------------------------------------------

    spawn(unreal.ToonArena, unreal.Vector(0, 0, 0))
    HERE = unreal.Vector(-3330, 840, 74)
    mesh("SM_Sky", unreal.Vector(HERE.x, HERE.y, 0), rot(yaw=30), 1.0, False)

    def at(ahead, aside, up=0.0):
        """A place as the camera sees it."""
        return unreal.Vector(HERE.x + ahead, HERE.y + aside, up)

    BLUE, RED, LIME, PURPLE = srgb(38, 166, 242), srgb(240, 72, 72), srgb(160, 224, 48), srgb(160, 96, 236)

    tank("Ranger", at(465, -40), rot(yaw=200), rot(4, -58), BLUE)
    cloud(at(590, -60, 22), 95, 16, 58, [DIRT, WHITE], 0.4)

    # Fires into the picture
    muzzle, way = tank("Goliath", at(880, 365), rot(yaw=203), rot(3, 27), RED, "Tiger")
    shot(muzzle, way, 95)
    cloud(at(1060, 450, 30), 130, 18, 80, [DIRT, WHITE], 0.4)

    # Jumps out of the explosion
    tank("Dash", at(740, -335, 98), rot(15, 122, 11), rot(0, 40), LIME)
    cloud(at(840, -420, 26), 110, 24, 60, [DIRT, DIRT, WHITE], 0.4)

    muzzle, way = tank("Hornet", at(1500, 170), rot(yaw=205), rot(2, -30), PURPLE, "Digital")
    shot(muzzle, way, 170, -20, 0.8)

    # Where the logo does not cover them
    explosion(at(1900, -690, 200), 250)
    explosion(at(2700, 1460, 210), 230)

    # ---------------------------------------------------------------------------------------------
    # The icon
    # ---------------------------------------------------------------------------------------------

    tank("Ranger", unreal.Vector(0, 0, FAR), rot(yaw=180), rot(4, 27), BLUE)
    for name, color in (("black", unreal.LinearColor(0, 0, 0, 1)), ("white", unreal.LinearColor(1, 1, 1, 1))):
        _, walls[name] = mesh("SM_Plane", unreal.Vector(1500, 0, FAR), rot(90), unreal.Vector(90, 90, 1), False)
        paint(walls[name], "M_Flat", Color=color)

    k = 1 if QUICK else 2  # twice the size that is needed, for smooth edges
    title = eye("title", 1920 * k, 1080 * k, HERE, rot(5, 0), 62)
    icon = eye("icon", 1024 * k, 1024 * k, unreal.Vector(-300, -96, FAR + 172), rot(-21, 17), 50)


# Shaders and textures need a while. The editor keeps running until the pictures are taken.
state = {"frames": 0, "time": 0.0}


def tick(delta):
    state["frames"] += 1
    state["time"] += delta
    if state["frames"] < 40 or state["time"] < 12.0:
        return
    unreal.unregister_slate_post_tick_callback(handle)
    try:
        title()
        title()  # the first picture after a pause can miss something
        for name in walls:
            for other, wall in walls.items():
                wall.set_visibility(other == name)
            icon("_" + name)
            icon("_" + name)
        unreal.log("ToonBrand: done")
    finally:
        unreal.SystemLibrary.quit_editor()


try:
    build()
    handle = unreal.register_slate_post_tick_callback(tick)
except Exception as problem:
    unreal.log_error("ToonBrand: %s" % problem)
    unreal.SystemLibrary.quit_editor()
    raise
