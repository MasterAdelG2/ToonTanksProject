"""Builds everything under /Game/ToonTanks from the files in Tools/. Run it with Tools/build_content.ps1.

Steps can be picked with the environment variable TOON_STEPS, for example "meshes,tables".
Assets are updated in place, so references and anything added by hand in other assets stay intact.
"""

import json
import os
import sys

import unreal

TOOLS = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(TOOLS, "Art"))

ROOT = "/Game/ToonTanks"
GENERATED = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_intermediate_dir()), "ToonContent")
STEPS = [s for s in os.environ.get("TOON_STEPS", "textures,materials,meshes,icons,sounds,tables,maps").replace(" ", "").split(",") if s]

assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
edit = unreal.MaterialEditingLibrary


def srgb(r, g, b, a=1.0):
    def lin(v):
        v /= 255.0
        return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4
    return unreal.LinearColor(lin(r), lin(g), lin(b), a)


def save(asset):
    if not assets.save_loaded_asset(asset, False):
        raise RuntimeError("Could not save %s" % asset.get_path_name())


# ---------------------------------------------------------------------------------------------
# Materials
# ---------------------------------------------------------------------------------------------

class Graph:
    """Places nodes on a grid: column 0 is next to the result, higher columns are further left."""

    def __init__(self, name, **settings):
        path = "%s/Materials/%s" % (ROOT, name)
        self.mat = assets.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(name, ROOT + "/Materials", unreal.Material, unreal.MaterialFactoryNew())
        edit.delete_all_material_expressions(self.mat)
        for key, value in settings.items():
            self.mat.set_editor_property(key, value)

    def node(self, kind, column, row, **settings):
        n = edit.create_material_expression(self.mat, getattr(unreal, "MaterialExpression" + kind), -320 - column * 300, row * 190 - 380)
        for key, value in settings.items():
            n.set_editor_property(key, value)
        return n

    def wire(self, source, target, pin="", output=""):
        if not edit.connect_material_expressions(source, output, target, pin):
            raise RuntimeError("%s: cannot connect %s to %s.%s" % (self.mat.get_name(), source.get_name(), target.get_name(), pin))
        return target

    def op(self, kind, a, b, column, row, a_out="", b_out="", **settings):
        n = self.node(kind, column, row, **settings)
        self.wire(a, n, "A", a_out)
        if b is not None:
            self.wire(b, n, "B", b_out)
        return n

    def out(self, node, prop, output=""):
        edit.connect_material_property(node, output, getattr(unreal.MaterialProperty, prop))

    def number(self, name, value, column, row):
        return self.node("ScalarParameter", column, row, parameter_name=name, default_value=value)

    def color(self, name, value, column, row):
        return self.node("VectorParameter", column, row, parameter_name=name, default_value=value)

    def step(self, value, low, high, column, row, output=""):
        """0 below low, 1 above high, a soft edge in between."""
        n = self.node("SmoothStep", column, row, const_min=low, const_max=high)
        return self.wire(value, n, "Value", output)

    def mix(self, a, b, alpha, column, row):
        n = self.node("LinearInterpolate", column, row)
        self.wire(a, n, "A")
        self.wire(b, n, "B")
        return self.wire(alpha, n, "Alpha")

    def finish(self, instanced=False):
        self.mat.set_editor_property("used_with_instanced_static_meshes", instanced)
        edit.layout_material_expressions(self.mat)
        errors = edit.recompile_material(self.mat)
        if errors:
            raise RuntimeError("%s does not compile: %s" % (self.mat.get_name(), "; ".join(errors)))
        save(self.mat)


UNLIT = unreal.MaterialShadingModel.MSM_UNLIT
LIT = unreal.MaterialShadingModel.MSM_DEFAULT_LIT

# How bright a surface is in full shadow. Stands in for sky light, which phones would have to pay for.
AMBIENT = unreal.LinearColor(0.40, 0.44, 0.56, 1)


def matte(g):
    """No shine at all: flat toon surfaces, and the cheapest lighting a phone can do."""
    g.mat.set_editor_property("fully_rough", True)
    g.out(g.node("Constant", 0, 6, r=1.0), "MP_ROUGHNESS")
    g.out(g.node("Constant", 0, 7, r=0.0), "MP_SPECULAR")


def sunlit(g, color, column=0):
    """Lit by the sun, with a flat share of light that is there even in the shadow."""
    g.out(color, "MP_BASE_COLOR")
    return g.op("Multiply", color, g.node("Constant3Vector", column + 1, 4, constant=AMBIENT), column, 4)


def build_materials():
    # Everything solid: just its vertex colours
    g = Graph("M_Toon", shading_model=LIT)
    paint = g.node("Power", 2, 1, const_exponent=2.2)  # vertex colours are stored as sRGB
    g.wire(g.node("VertexColor", 3, 1), paint, "Base")
    g.out(sunlit(g, paint), "MP_EMISSIVE_COLOR")
    matte(g)
    g.finish(instanced=True)

    # Tanks: wherever vertex alpha is 0, the player's colour with a camouflage pattern on it
    g = Graph("M_Tank", shading_model=LIT)
    vertex = g.node("VertexColor", 8, 1)
    paint = g.node("Power", 7, 1, const_exponent=2.2)
    g.wire(vertex, paint, "Base")
    skin = g.node("TextureSampleParameter2D", 7, 5, parameter_name="Skin", texture=texture("Skins/T_Skin_Plain"))
    g.wire(g.node("TextureCoordinate", 8, 5, u_tiling=0.8, v_tiling=0.8), skin, "UVs")
    coat = g.op("Multiply", g.color("TeamColor", srgb(38, 166, 242), 7, 3), skin, 6, 3, b_out="RGB")
    look = g.node("LinearInterpolate", 4, 1)
    g.wire(g.op("Multiply", paint, coat, 5, 2), look, "A")
    g.wire(paint, look, "B")
    g.wire(vertex, look, "Alpha", "A")
    burnt = g.mix(look, g.node("Constant3Vector", 4, 3, constant=srgb(52, 50, 58)), g.number("Burnt", 0.0, 4, 4), 3, 1)
    flash = g.op("Multiply", g.number("Flash", 0.0, 3, 6), g.node("Constant3Vector", 3, 7, constant=unreal.LinearColor(0.9, 0.85, 0.75, 1)), 2, 6)
    g.out(g.op("Add", sunlit(g, burnt, 1), flash, 0, 5), "MP_EMISSIVE_COLOR")
    matte(g)
    g.finish()

    # The inside-out shell around every model
    g = Graph("M_Outline", shading_model=UNLIT)
    g.out(g.node("Constant3Vector", 0, 2, constant=srgb(22, 26, 46)), "MP_EMISSIVE_COLOR")
    g.finish(instanced=True)

    # One bright colour: aiming dots, team rings, blast rings
    g = Graph("M_Flat", shading_model=UNLIT)
    g.out(g.color("Color", unreal.LinearColor(1, 1, 1, 1), 0, 2), "MP_EMISSIVE_COLOR")
    g.finish(instanced=True)

    # The showroom's checkers, a nod to the grid of the first prototype
    g = Graph("M_Floor", shading_model=LIT)
    flat = g.node("ComponentMask", 6, 2, r=True, g=True, b=False, a=False)
    g.wire(g.node("WorldPosition", 7, 2), flat)
    whole = g.node("Floor", 4, 2)
    g.wire(g.op("Divide", flat, None, 5, 2, const_b=220.0), whole)
    sum_xy = g.node("DotProduct", 3, 2)
    g.wire(whole, sum_xy, "A")
    g.wire(g.node("Constant2Vector", 4, 3, r=0.5, g=0.5), sum_xy, "B")
    half = g.node("Frac", 2, 2)
    g.wire(sum_xy, half)
    checker = g.op("Multiply", half, None, 1, 2, const_b=2.0)
    ground = g.mix(g.color("ColorA", srgb(62, 104, 178), 1, 0), g.color("ColorB", srgb(52, 90, 160), 1, 1), checker, 0, 1)
    g.out(sunlit(g, ground), "MP_EMISSIVE_COLOR")
    matte(g)
    g.finish()

    # The land. ToonArena paints into the vertices how high (R), how steep (G) and how close to water (B) it is,
    # and in A where it bends: above 0.5 at the rim of a hill, below at its foot.
    g = Graph("M_Ground", shading_model=LIT)
    vertex = g.node("VertexColor", 13, 6)
    flat = g.node("ComponentMask", 13, 1, r=True, g=True, b=False, a=False)
    g.wire(g.node("WorldPosition", 14, 1), flat)

    def noise(size, row):
        sample = g.node("TextureSample", 11, row, texture=texture("Skins/T_Noise"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
        return g.wire(g.op("Divide", flat, None, 12, row, const_b=size), sample, "UVs")

    broad, small = noise(5200.0, 0), noise(1700.0, 2)
    # Patches of two greens with a clear edge, and some darker spots
    blend = g.node("LinearInterpolate", 10, 1, const_alpha=0.34)
    g.wire(broad, blend, "A", "R")
    g.wire(small, blend, "B", "G")
    ground = g.mix(g.color("ColorA", srgb(160, 205, 110), 9, -1), g.color("ColorB", srgb(140, 190, 95), 9, 0), g.step(blend, 0.478, 0.522, 9, 1), 8, 0)
    spots = g.op("Multiply", g.step(small, 0.79, 0.83, 9, 3, "G"), None, 8, 3, const_b=0.13)
    lighter = g.node("OneMinus", 7, 3)
    g.wire(spots, lighter)
    ground = g.op("Multiply", ground, lighter, 7, 0)
    # The top of a hill gets more sun
    sun = g.op("Add", g.op("Multiply", vertex, None, 7, 5, a_out="R", const_b=0.28), None, 6, 5, const_b=1.0)
    ground = g.op("Multiply", ground, sun, 6, 0)
    # Edges of bare earth and sand wander with the noise
    wander = g.op("Multiply", g.op("Subtract", small, None, 9, 5, a_out="G", const_b=0.5), None, 8, 5, const_b=0.22)
    grain = g.node("LinearInterpolate", 6, 3, const_a=0.86, const_b=1.08)
    g.wire(g.step(broad, 0.47, 0.5, 7, 4, "B"), grain, "Alpha")
    slope = g.op("Multiply", g.color("Slope", srgb(150, 108, 70), 6, 2), grain, 5, 2)
    ground = g.mix(ground, slope, g.step(g.op("Add", vertex, wander, 6, 6, a_out="G"), 0.30, 0.36, 5, 5), 4, 0)
    shore = g.color("Shore", srgb(235, 214, 160), 5, 7)
    # A sunny rim and a shaded foot make a hill stand out from above
    rim = g.op("Multiply", g.step(vertex, 0.60, 0.66, 4, 5, "A"), None, 3, 5, const_b=0.28)
    foot = g.op("Multiply", g.step(vertex, 0.36, 0.42, 4, 6, "A"), None, 3, 6, const_b=0.42)
    relief = g.op("Add", g.op("Add", rim, foot, 2, 5), None, 2, 6, const_b=0.58)
    ground = g.op("Multiply", ground, relief, 3, 0)
    wet = g.mix(shore, g.op("Multiply", shore, None, 4, 8, const_b=0.74), g.step(vertex, 0.70, 0.74, 4, 9, "B"), 3, 7)
    ground = g.mix(ground, wet, g.step(g.op("Add", vertex, wander, 5, 10, a_out="B"), 0.46, 0.52, 4, 10), 2, 0)
    # Outside the zone the ground turns red, with stripes that crawl
    distance = g.node("Distance", 6, 12)
    g.wire(flat, distance, "A")
    g.wire(g.node("Constant2Vector", 7, 13, r=0.0, g=0.0), distance, "B")
    beyond = g.op("Subtract", distance, g.number("ZoneRadius", 1000000.0, 6, 13), 5, 12)
    outside = g.node("Saturate", 3, 12)
    g.wire(g.op("Divide", beyond, None, 4, 12, const_b=14.0), outside)
    stripes = g.node("DotProduct", 6, 14)
    g.wire(flat, stripes, "A")
    g.wire(g.node("Constant2Vector", 7, 14, r=0.0066, g=0.0066), stripes, "B")
    moving = g.op("Add", stripes, g.op("Multiply", g.node("Time", 7, 15), None, 6, 15, const_b=0.35), 5, 14)
    stripe = g.node("Frac", 4, 14)
    g.wire(moving, stripe)
    hard = g.node("Round", 3, 14)
    g.wire(stripe, hard)
    red = g.mix(g.node("Constant3Vector", 3, 15, constant=srgb(214, 64, 58)), g.node("Constant3Vector", 3, 16, constant=srgb(186, 44, 48)), hard, 2, 14)
    final = g.mix(ground, red, outside, 1, 0)
    g.out(sunlit(g, final), "MP_EMISSIVE_COLOR")
    matte(g)
    g.finish()

    # Flat colour with drifting lighter patches
    g = Graph("M_Water", shading_model=UNLIT)
    world = g.node("WorldPosition", 7, 2)
    time = g.node("Time", 7, 4)

    def wave(scale_x, scale_y, speed, row):
        along = g.node("DotProduct", 5, row)
        mask = g.node("ComponentMask", 6, row, r=True, g=True, b=False, a=False)
        g.wire(world, mask)
        g.wire(mask, along, "A")
        g.wire(g.node("Constant2Vector", 6, row + 1, r=scale_x, g=scale_y), along, "B")
        drift = g.op("Multiply", time, None, 5, row + 1, const_b=speed)
        sine = g.node("Sine", 3, row)
        g.wire(g.op("Add", along, drift, 4, row), sine)
        return sine

    both = g.op("Multiply", wave(0.0021, 0.0032, 0.11, 0), wave(0.0034, -0.0019, -0.08, 3), 2, 2)
    patch = g.node("SmoothStep", 1, 2)
    g.wire(g.node("Constant", 2, 3, r=0.34), patch, "Min")
    g.wire(g.node("Constant", 2, 4, r=0.42), patch, "Max")
    g.wire(both, patch, "Value")
    base = g.color("Color", srgb(64, 168, 226), 2, 5)
    light = g.op("Add", base, g.node("Constant3Vector", 2, 6, constant=unreal.LinearColor(0.10, 0.16, 0.16, 1)), 1, 5)
    water = g.node("LinearInterpolate", 0, 2)
    g.wire(base, water, "A")
    g.wire(light, water, "B")
    g.wire(patch, water, "Alpha")
    g.out(water, "MP_EMISSIVE_COLOR")
    g.finish(instanced=True)

    # Smoke and fire balls: two flat tones
    g = Graph("M_Puff", shading_model=UNLIT)
    facing = g.node("DotProduct", 3, 2)
    g.wire(g.node("VertexNormalWS", 4, 1), facing, "A")
    g.wire(g.node("Constant3Vector", 4, 3, constant=unreal.LinearColor(-0.35, -0.3, 0.88, 0)), facing, "B")
    tone = g.node("SmoothStep", 2, 2)
    g.wire(g.node("Constant", 3, 3, r=0.05), tone, "Min")
    g.wire(g.node("Constant", 3, 4, r=0.25), tone, "Max")
    g.wire(facing, tone, "Value")
    shade = g.node("LinearInterpolate", 1, 2, const_a=0.62, const_b=1.0)
    g.wire(tone, shade, "Alpha")
    g.out(g.op("Multiply", g.color("Color", unreal.LinearColor(1, 1, 1, 1), 1, 4), shade, 0, 2), "MP_EMISSIVE_COLOR")
    g.finish(instanced=True)

    # The shield bubble: see-through in the middle, bright at the rim
    g = Graph("M_Shield", shading_model=UNLIT, blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT)
    g.out(g.color("Color", srgb(110, 210, 255), 0, 1), "MP_EMISSIVE_COLOR")
    rim = g.node("Fresnel", 2, 3, exponent=2.2, base_reflect_fraction=0.12)
    g.out(g.op("Multiply", rim, g.number("Strength", 0.85, 1, 4), 0, 3), "MP_OPACITY")
    g.finish()

    # The sky for the view out of the turret: pale at the horizon, deep blue above, white clouds
    g = Graph("M_Sky", shading_model=UNLIT, two_sided=True)
    away = g.op("Subtract", g.node("WorldPosition", 6, 2), g.node("ActorPositionWS", 6, 3), 5, 2)
    up = g.node("ComponentMask", 4, 2, r=False, g=False, b=True, a=False)
    g.wire(away, up)
    height = g.op("Divide", up, None, 3, 2, const_b=18000.0)
    sky = g.mix(g.node("Constant3Vector", 2, 0, constant=srgb(206, 234, 252)), g.node("Constant3Vector", 2, 1, constant=srgb(70, 146, 232)), g.step(height, 0.0, 0.62, 2, 2), 1, 1)
    cloud = g.node("LinearInterpolate", 0, 2)
    g.wire(sky, cloud, "A")
    g.wire(g.node("Constant3Vector", 1, 3, constant=srgb(250, 252, 255)), cloud, "B")
    g.wire(g.node("VertexColor", 1, 4), cloud, "Alpha", "R")
    g.out(cloud, "MP_EMISSIVE_COLOR")
    g.finish()
    unreal.log("ToonContent: 10 materials")


# ---------------------------------------------------------------------------------------------
# Meshes
# ---------------------------------------------------------------------------------------------

SPECIAL = {"SM_Sky": "M_Sky", "SM_Plane": "M_Water", "SM_Puff": "M_Puff", "SM_Bubble": "M_Shield", "SM_AimDot": "M_Flat", "SM_Ring": "M_Flat"}


def build_meshes():
    from models import MODELS

    material = {name: assets.load_asset("%s/Materials/%s" % (ROOT, name)) for name in ["M_Toon", "M_Tank", "M_Outline"] + list(SPECIAL.values())}
    geometry = unreal.GeometryScript_MeshEdits
    editor = unreal.get_default_object(unreal.StaticMeshEditorSubsystem)  # the live one is missing without the editor window

    for model in MODELS:
        dynamic = unreal.DynamicMesh()

        def append(points, normals, colors, tris, slot):
            buffers = unreal.GeometryScriptSimpleMeshBuffers()
            buffers.set_editor_property("vertices", [unreal.Vector(*p) for p in points])
            buffers.set_editor_property("normals", [unreal.Vector(*n) for n in normals])
            buffers.set_editor_property("uv0", [unreal.Vector2D(p[0] / 100.0, p[1] / 100.0) for p in points])
            buffers.set_editor_property("vertex_colors", colors)
            buffers.set_editor_property("triangles", [unreal.IntVector(*t) for t in tris])
            geometry.append_buffers_to_mesh(dynamic, buffers, slot)

        points, normals, colors, tris = model.body()
        # Stored as sRGB, which keeps dark colours precise in 8 bits. M_Toon turns them back.
        append(points, normals, [unreal.LinearColor(r / 255.0, g / 255.0, b / 255.0, a) for r, g, b, a in colors], tris, 0)
        usual = "M_Tank" if model.name.endswith(("_Hull", "_Turret")) else "M_Toon"
        slots = [("Paint", material[SPECIAL.get(model.name, usual)])]

        ink_points, ink_normals, ink_tris = model.ink()
        if ink_tris:
            append(ink_points, ink_normals, [unreal.LinearColor(0, 0, 0, 1)] * len(ink_points), ink_tris, 1)
            slots.append(("Ink", material["M_Outline"]))

        path = "%s/Meshes/%s" % (ROOT, model.name)
        if assets.does_asset_exist(path):
            mesh = assets.load_asset(path)
            options = unreal.GeometryScriptCopyMeshToAssetOptions()
            options.set_editor_property("enable_recompute_normals", False)
            options.set_editor_property("enable_recompute_tangents", False)
            unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(dynamic, mesh, options, unreal.GeometryScriptMeshWriteLOD())
        else:
            options = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
            options.set_editor_property("enable_recompute_normals", False)
            options.set_editor_property("enable_recompute_tangents", False)
            options.set_editor_property("enable_collision", False)
            result = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(dynamic, path, options)
            mesh = result[0] if isinstance(result, tuple) else result
        if not mesh:
            raise RuntimeError("Could not create %s" % path)

        materials = []
        for slot_name, slot_material in slots:
            entry = unreal.StaticMaterial()
            entry.set_editor_property("material_interface", slot_material)
            entry.set_editor_property("material_slot_name", slot_name)
            materials.append(entry)
        mesh.set_editor_property("static_materials", materials)
        if len(slots) > 1:
            editor.enable_section_cast_shadow(mesh, False, 0, 1)  # the outline would only cost shadow time
        save(mesh)
    unreal.log("ToonContent: %d meshes" % len(MODELS))


# ---------------------------------------------------------------------------------------------
# Textures, icons and sounds
# ---------------------------------------------------------------------------------------------

def texture(name):
    found = assets.load_asset("%s/%s" % (ROOT, name))
    if not found:
        raise RuntimeError("Missing %s. Run the textures step first." % name)
    return found


def build_textures():
    textures = import_folder(os.path.join(GENERATED, "Textures"), ".png", ROOT + "/Skins")
    for item in textures:
        numbers = item.get_name() == "T_Noise"
        item.set_editor_property("srgb", not numbers)
        item.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS if numbers else unreal.TextureCompressionSettings.TC_DEFAULT)
        item.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
        item.set_editor_property("never_stream", True)
        save(item)
    unreal.log("ToonContent: %d textures" % len(textures))


def import_folder(folder, extension, destination):
    tasks = []
    for name in sorted(os.listdir(folder)):
        if name.endswith(extension):
            task = unreal.AssetImportTask()
            task.set_editor_property("filename", os.path.join(folder, name))
            task.set_editor_property("destination_path", destination)
            task.set_editor_property("automated", True)
            task.set_editor_property("replace_existing", True)
            task.set_editor_property("save", False)
            tasks.append(task)
    tools.import_asset_tasks(tasks)
    loaded = [assets.load_asset("%s/%s" % (destination, os.path.splitext(os.path.basename(t.filename))[0])) for t in tasks]
    missing = [t.filename for t, a in zip(tasks, loaded) if not a]
    if missing:
        raise RuntimeError("Not imported: %s" % missing)
    return loaded


def build_icons():
    icons = import_folder(os.path.join(GENERATED, "Icons"), ".png", ROOT + "/UI/Icons")
    for texture in icons:
        texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
        texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE)
        texture.set_editor_property("filter", unreal.TextureFilter.TF_TRILINEAR)
        texture.set_editor_property("power_of_two_mode", unreal.TexturePowerOfTwoSetting.STRETCH_TO_POWER_OF_TWO)
        texture.set_editor_property("never_stream", True)
        save(texture)
    unreal.log("ToonContent: %d icons" % len(icons))


def build_sounds():
    sounds = import_folder(os.path.join(GENERATED, "Sounds"), ".wav", ROOT + "/Audio")
    for sound in sounds:
        sound.set_editor_property("looping", sound.get_name() == "S_Engine")
        save(sound)
    unreal.log("ToonContent: %d sounds" % len(sounds))


def build_brand():
    """Logo and title image. Tools/build_brand.ps1 makes the pictures first."""
    pictures = import_folder(os.path.join(GENERATED, "Brand", "Textures"), ".png", ROOT + "/UI/Brand")
    for picture in pictures:
        picture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        picture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
        picture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        picture.set_editor_property("never_stream", True)
        save(picture)
    unreal.log("ToonContent: %d brand pictures" % len(pictures))


# ---------------------------------------------------------------------------------------------
# Tables
# ---------------------------------------------------------------------------------------------

def build_tables():
    for name, source, struct in (("DT_Tanks", "tanks.json", unreal.ToonTankRow), ("DT_Arenas", "arenas.json", unreal.ToonArenaRow)):
        path = "%s/Data/%s" % (ROOT, name)
        if assets.does_asset_exist(path):
            table = assets.load_asset(path)
        else:
            factory = unreal.DataTableFactory()
            factory.set_editor_property("struct", struct.static_struct())
            table = tools.create_asset(name, ROOT + "/Data", unreal.DataTable, factory)
        with open(os.path.join(TOOLS, "Data", source), encoding="utf-8") as f:
            text = f.read()
        if not unreal.DataTableFunctionLibrary.fill_data_table_from_json_string(table, text):
            raise RuntimeError("Could not read %s" % source)
        rows = unreal.DataTableFunctionLibrary.get_data_table_row_names(table)
        if len(rows) != len(json.loads(text)):
            raise RuntimeError("%s has %d rows, expected %d" % (name, len(rows), len(json.loads(text))))
        save(table)
        unreal.log("ToonContent: %s with %d rows" % (name, len(rows)))


# ---------------------------------------------------------------------------------------------
# Maps
# ---------------------------------------------------------------------------------------------

def build_maps():
    # Only the full editor can place actors, so build_content.ps1 runs this step in one.
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    def spawn(cls, x=0, y=0, z=0, rotation=None, label=None):
        actor = actors.spawn_actor_from_class(cls, unreal.Vector(x, y, z), rotation or unreal.Rotator(0, 0, 0))
        if label:
            actor.set_actor_label(label)
        return actor

    def add_sun():
        sun = spawn(unreal.DirectionalLight, 0, 0, 2000, unreal.Rotator(roll=0, pitch=-52, yaw=38), "Sun")
        light = sun.get_component_by_class(unreal.DirectionalLightComponent)
        light.set_mobility(unreal.ComponentMobility.MOVABLE)
        light.set_editor_property("intensity", 2.6)
        light.set_editor_property("light_color", unreal.Color(r=255, g=246, b=228, a=255))
        light.set_editor_property("dynamic_shadow_distance_movable_light", 6500.0)
        light.set_editor_property("dynamic_shadow_cascades", 1)
        light.set_editor_property("shadow_bias", 0.4)

    def finish(world, name, mode):
        world.get_world_settings().set_editor_property("default_game_mode", mode)
        if not unreal.EditorLoadingAndSavingUtils.save_map(world, "%s/Maps/%s" % (ROOT, name)):
            raise RuntimeError("Could not save map %s" % name)
        unreal.log("ToonContent: map %s" % name)

    world = unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
    add_sun()
    spawn(unreal.ToonShowroom, label="Showroom")
    finish(world, "MainMenu", unreal.ToonMenuGameMode)

    world = unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
    add_sun()
    spawn(unreal.ToonArena, label="Arena")
    spawn(unreal.ToonShowroom, x=-30000, label="Showroom")
    finish(world, "Battle", unreal.ToonGameMode)


for step in STEPS:
    globals()["build_" + step]()
unreal.log("ToonContent: done (%s)" % ", ".join(STEPS))
