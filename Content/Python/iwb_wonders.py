"""The wonders of the endless world: their water and their steam (assets only).

AForestEndlessWorld (ForestWonders) digs the basins and lays these in Play:

- M_IWB_GlowPool: dark teal water that lights up blue-green at night, with
  drifting light and sparkles (reads Night from MPC_IWB_Weather).
- M_IWB_AcidLake: bright yellow-green water, glowing, with bubbles that swell
  and pop.
- M_IWB_HotSpring: milky turquoise in the middle, an orange mineral ring at the
  shore.
- SM_IWB_Steam + M_IWB_Steam: low-poly puffs rising, growing and fading in a
  loop (the material moves them; per column Tint, Strength, Phase).

The water discs carry UVs with (0.5, 0.5) in the middle and the shore on the
circle of radius 0.5, so the materials know how far from the shore a point is.
All are curved like the rest of the world (iwb_curved_world).

    python Tools/ue.py "import iwb_wonders as w; w.install()"
"""
import math
import random

import unreal

import iwb_curved_world as curve
import lowpoly_night as night

FOLDER = "/Game/WorldBuilder/Wonders"
VERSION = "wonders-1"
STEAM_PUFFS = 9
STEAM_HEIGHT = 1100.0   # cm a puff rises before it is gone

lib = unreal.MaterialEditingLibrary


def _material(name, blend, shading, build):
    path = FOLDER + "/" + name
    material = unreal.load_asset(path)
    if material and unreal.EditorAssetLibrary.get_metadata_tag(material, "IWBWonders") == VERSION:
        return material
    if not material:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    lib.delete_all_material_expressions(material)
    material.set_editor_property("blend_mode", blend)
    material.set_editor_property("shading_model", shading)
    material.set_editor_property("two_sided", False)
    g = night._Graph(material)
    build(g)
    lib.layout_material_expressions(material)
    curve.curve_material(material, save=False)
    lib.recompile_material(material)
    unreal.EditorAssetLibrary.set_metadata_tag(material, "IWBWonders", VERSION)
    unreal.EditorAssetLibrary.save_loaded_asset(material, False)
    return material


def _connect(value, prop):
    lib.connect_material_property(value, "", prop)


def _shore(g):
    """0 in the middle of the water, 1 at the shore."""
    uv = g.node(unreal.MaterialExpressionTextureCoordinate)
    centred = g.sub(uv, g.node(unreal.MaterialExpressionConstant2Vector, r=0.5, g=0.5))
    return g.saturate(g.mul(g.unary(unreal.MaterialExpressionLength, centred), 2.0))


def _noise(g, scale, speed, levels=2, lo=0.0, hi=1.0):
    """Moving noise over the water: world XY / scale, the time as its third axis."""
    position = g.node(unreal.MaterialExpressionWorldPosition)
    flat = g.mul(g.mask(position, r=True, g=True), 1.0 / scale)
    time = g.mul(g.node(unreal.MaterialExpressionTime), speed)
    point = g.append(flat, time)
    noise = g.node(unreal.MaterialExpressionNoise, scale=1.0, levels=levels, output_min=lo, output_max=hi, quality=1)
    g.link(point, noise, "Position")
    return noise


def _build_glow_pool(g):
    shore = _shore(g)
    night_ = g.param("Night")
    deep, light = g.colour(0.0, 0.035, 0.06), g.colour(0.03, 0.2, 0.24)
    _connect(g.lerp(deep, light, shore), unreal.MaterialProperty.MP_BASE_COLOR)
    _connect(g.const(0.04), unreal.MaterialProperty.MP_ROUGHNESS)
    _connect(g.const(0.9), unreal.MaterialProperty.MP_SPECULAR)
    # Slow drifting light in the water, brightest in the middle.
    drift = _noise(g, 260.0, 0.12)
    middle = g.one_minus(g.mul(shore, 0.55))
    glow = g.mul(g.mul(g.add(g.mul(drift, 0.8), 0.35), middle), g.add(g.mul(night_, 9.0), 0.35))
    colour = g.lerp(g.colour(0.05, 0.55, 1.0), g.colour(0.1, 1.0, 0.75), drift)
    body = g.mul(colour, glow)
    # Sparkles: the brightest specks of a fine, quick noise, only at night.
    fine = _noise(g, 22.0, 0.6, levels=1)
    specks = g.saturate(g.mul(g.sub(fine, 0.82), 6.0))
    sparkle = g.mul(g.mul(specks, night_), 45.0)
    _connect(g.add(body, g.mul(g.colour(0.6, 1.0, 1.0), sparkle)), unreal.MaterialProperty.MP_EMISSIVE_COLOR)


def _build_acid_lake(g):
    shore = _shore(g)
    night_ = g.param("Night")
    _connect(g.lerp(g.colour(0.28, 0.62, 0.02), g.colour(0.7, 0.78, 0.12), shore), unreal.MaterialProperty.MP_BASE_COLOR)
    _connect(g.const(0.15), unreal.MaterialProperty.MP_ROUGHNESS)
    swirl = _noise(g, 180.0, 0.08)
    glow = g.mul(g.add(g.mul(swirl, 0.6), 0.4), g.add(g.mul(night_, 4.0), 0.7))
    body = g.mul(g.colour(0.35, 1.0, 0.05), glow)
    # Bubbles: round spots of a quick noise, swelling and popping.
    bubbles = _noise(g, 45.0, 0.9, levels=1)
    spots = g.saturate(g.mul(g.sub(bubbles, 0.72), 9.0))
    _connect(g.add(body, g.mul(g.colour(0.9, 1.0, 0.4), g.mul(spots, g.add(g.mul(night_, 8.0), 2.0)))), unreal.MaterialProperty.MP_EMISSIVE_COLOR)


def _build_hot_spring(g):
    shore = _shore(g)
    night_ = g.param("Night")
    ring = g.saturate(g.mul(g.sub(shore, 0.72), 4.0))
    water = g.lerp(g.colour(0.02, 0.33, 0.45), g.colour(0.2, 0.62, 0.66), g.saturate(g.mul(shore, 1.4)))
    _connect(g.lerp(water, g.colour(0.78, 0.4, 0.1), ring), unreal.MaterialProperty.MP_BASE_COLOR)
    _connect(g.lerp(g.const(0.05), g.const(0.7), ring), unreal.MaterialProperty.MP_ROUGHNESS)
    shimmer = _noise(g, 140.0, 0.25)
    glow = g.mul(g.mul(g.one_minus(ring), g.add(g.mul(shimmer, 0.5), 0.5)), g.add(g.mul(night_, 1.6), 0.15))
    _connect(g.mul(g.colour(0.1, 0.6, 0.65), glow), unreal.MaterialProperty.MP_EMISSIVE_COLOR)


def _build_steam(g):
    """Each puff (vertex colour R = its phase, G/B = its sideways drift) rises, grows and fades."""
    colors = g.node(unreal.MaterialExpressionVertexColor)
    time = g.node(unreal.MaterialExpressionTime)
    phase = g.node(unreal.MaterialExpressionScalarParameter, parameter_name="Phase", default_value=0.0)
    t = g.frac(g.add(g.add(g.mul(time, 0.09), g.mask(colors, r=True)), phase))
    # Where the vertex is around its puff's middle (every puff is built around the mesh's origin).
    local = g.sub(g.node(unreal.MaterialExpressionWorldPosition), g.node(unreal.MaterialExpressionObjectPositionWS))
    grow = g.add(g.mul(t, 2.6), 0.0)
    swell = g.mul(local, grow)
    side = g.sub(g.append(g.mask(colors, g=True), g.mask(colors, b=True)), g.node(unreal.MaterialExpressionConstant2Vector, r=0.5, g=0.5))
    wander = g.mul(side, g.add(g.mul(t, 520.0), 60.0))
    breeze = g.mul(g.mul(t, t), 260.0)
    sideways = g.add(wander, g.append(breeze, g.const(0.0)))
    rise = g.mul(t, STEAM_HEIGHT)
    offset = g.add(swell, g.append(sideways, rise))
    lib.connect_material_property(offset, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    # Thickest a little after it leaves the water, gone at the top.
    fade = g.mul(g.saturate(g.mul(t, 6.0)), g.mul(g.one_minus(t), g.one_minus(t)))
    strength = g.node(unreal.MaterialExpressionScalarParameter, parameter_name="Strength", default_value=1.0)
    _connect(g.saturate(g.mul(g.mul(fade, strength), 0.75)), unreal.MaterialProperty.MP_OPACITY)
    tint = g.node(unreal.MaterialExpressionVectorParameter, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1))
    # Soft white by day, a dim grey-blue at night (it catches the glow of the water around it).
    light = g.lerp(g.const(1.2), g.const(0.12), g.param("Night"))
    _connect(g.mul(tint, light), unreal.MaterialProperty.MP_EMISSIVE_COLOR)


def _icosphere():
    """A low-poly ball (20 faces) of radius 1."""
    t = (1.0 + math.sqrt(5.0)) / 2.0
    points = [(-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t), (0, -1, -t), (0, 1, -t),
              (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)]
    norm = math.sqrt(1 + t * t)
    points = [(x / norm, y / norm, z / norm) for x, y, z in points]
    faces = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6),
             (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10),
             (8, 6, 7), (9, 8, 1)]
    return points, faces


def steam_mesh():
    material = _material("M_IWB_Steam", unreal.BlendMode.BLEND_TRANSLUCENT, unreal.MaterialShadingModel.MSM_UNLIT, _build_steam)
    path = FOLDER + "/SM_IWB_Steam"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        asset = unreal.load_asset(path)
        if asset and unreal.EditorAssetLibrary.get_metadata_tag(asset, "IWBWonders") == VERSION:
            return asset
    else:
        # (Copying fails while the game runs in the editor: stop Play first.)
        unreal.EditorAssetLibrary.duplicate_asset("/Engine/BasicShapes/Plane", path)
    asset = unreal.load_asset(path)
    rng = random.Random(7)
    points, faces = _icosphere()
    vertices, colors, normals, triangles = [], [], [], []
    for puff in range(STEAM_PUFFS):
        size = rng.uniform(55.0, 85.0)
        colour = unreal.LinearColor(puff / float(STEAM_PUFFS), rng.random(), rng.random(), 1.0)
        spin = rng.uniform(0.0, math.pi)
        for a, b, c in faces:
            base = len(vertices)
            for index in (a, c, b):
                x, y, z = points[index]
                x, y = x * math.cos(spin) - y * math.sin(spin), x * math.sin(spin) + y * math.cos(spin)
                vertices.append(unreal.Vector(x * size, y * size, z * size * 0.8))
                normals.append(unreal.Vector(x, y, z))
                colors.append(colour)
            triangles.append(unreal.IntVector(base, base + 1, base + 2))
    buffers = unreal.GeometryScriptSimpleMeshBuffers()
    for key, values in (("vertices", vertices), ("normals", normals), ("vertex_colors", colors), ("triangles", triangles)):
        buffers.set_editor_property(key, values)
    mesh = unreal.DynamicMesh()
    mesh.append_buffers_to_mesh(buffers)
    options = unreal.GeometryScriptCopyMeshToAssetOptions()
    options.set_editor_property("enable_recompute_normals", False)
    options.set_editor_property("replace_materials", True)
    options.set_editor_property("new_materials", [material])
    options.set_editor_property("new_material_slot_names", ["Steam"])
    unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(mesh, asset, options, unreal.GeometryScriptMeshWriteLOD())
    unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).remove_collisions(asset)
    unreal.EditorAssetLibrary.set_metadata_tag(asset, "IWBWonders", VERSION)
    unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
    return asset


def install():
    lit, opaque = unreal.MaterialShadingModel.MSM_DEFAULT_LIT, unreal.BlendMode.BLEND_OPAQUE
    made = [_material("M_IWB_GlowPool", opaque, lit, _build_glow_pool),
            _material("M_IWB_AcidLake", opaque, lit, _build_acid_lake),
            _material("M_IWB_HotSpring", opaque, lit, _build_hot_spring),
            steam_mesh()]
    unreal.log("Wonders ready: " + ", ".join(m.get_name() for m in made))
    return made
