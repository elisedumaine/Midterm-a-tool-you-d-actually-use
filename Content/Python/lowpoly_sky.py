"""The night sky of the living sky: stars, the Milky Way, the Moon and the aurora.

AForestSky (C++) drives them in Play: it keeps each piece around the camera,
turns the stars and the Milky Way slowly around the celestial pole, places the
Moon on its path with its phase, and sets three values in MPC_IWB_Weather:
Starlight (the stars come out in the blue hour), MilkyWay (only on dark,
clear nights) and Aurora (some nights only).

Every piece is a unit-sphere mesh pushed out to SKY_DISTANCE around the
camera by its material, beyond the clouds, so real clouds pass in front of
the stars and the Moon.  The textures are painted by Tools/make_sky_textures.py.

    python Tools/ue.py "import lowpoly_sky as s; s.install()"
"""
import math
import os
import random

import unreal

import interactive_world_builder as w
import lowpoly_night as night

VERSION = "sky-2"
MATERIAL_VERSION = "sky-mat-2"   # bump to rebuild only the materials (tuning)
FOLDER = "/Game/WorldBuilder/Sky"
SKY_DISTANCE = 2500000.0      # cm: 25 km, above the cloud layer (5 to 15 km)
STAR_COUNT = 5200
PARAMETERS = ("Starlight", "MilkyWay", "Aurora")
TEXTURES = ("T_IWB_MilkyWay", "T_IWB_Moon")

lib = unreal.MaterialEditingLibrary


def ensure_parameters():
    """Starlight, MilkyWay and Aurora join the weather parameter collection."""
    collection = w._weather_collection()
    params = list(collection.get_editor_property("scalar_parameters"))
    names = {str(p.get_editor_property("parameter_name")) for p in params}
    missing = [name for name in PARAMETERS if name not in names]
    for name in missing:
        param = unreal.CollectionScalarParameter()
        param.set_editor_property("parameter_name", name)
        param.set_editor_property("default_value", 0.0)
        params.append(param)
    if missing:
        collection.set_editor_property("scalar_parameters", params)
        unreal.EditorAssetLibrary.save_loaded_asset(collection, False)
    return collection


def textures():
    """Import (or re-import) the painted textures from Media/Sky."""
    source = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Media", "Sky")
    result = {}
    for name in TEXTURES:
        path = FOLDER + "/" + name
        asset = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
        if not asset or unreal.EditorAssetLibrary.get_metadata_tag(asset, "IWBSky") != VERSION:
            task = unreal.AssetImportTask()
            task.set_editor_property("filename", os.path.join(source, name + ".png"))
            task.set_editor_property("destination_path", FOLDER)
            task.set_editor_property("replace_existing", True)
            task.set_editor_property("automated", True)
            task.set_editor_property("save", False)
            unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
            asset = unreal.load_asset(path)
            asset.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_SKYBOX)
            asset.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
            unreal.EditorAssetLibrary.set_metadata_tag(asset, "IWBSky", VERSION)
            unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
        result[name] = asset
    return result


# --- Materials -----------------------------------------------------------------------------

def _material(name, build, blend=unreal.BlendMode.BLEND_ADDITIVE, sort=False):
    path = FOLDER + "/" + name
    material = unreal.load_asset(path)
    if material and unreal.EditorAssetLibrary.get_metadata_tag(material, "IWBSky") == MATERIAL_VERSION:
        return material
    if not material:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    lib.delete_all_material_expressions(material)
    material.set_editor_property("blend_mode", blend)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    # Clouds in front of the sky pieces hide them; the height fog does not wash them out.
    material.set_editor_property("use_translucency_vertex_fog", True)
    material.set_editor_property("apply_cloud_fogging", True)
    build(night._Graph(material))
    lib.layout_material_expressions(material)
    lib.recompile_material(material)
    unreal.EditorAssetLibrary.set_metadata_tag(material, "IWBSky", MATERIAL_VERSION)
    unreal.EditorAssetLibrary.save_loaded_asset(material, False)
    return material


def _sky_direction(g):
    """Unit direction from the piece's centre (the camera) to this vertex."""
    local = g.sub(g.node(unreal.MaterialExpressionWorldPosition), g.node(unreal.MaterialExpressionObjectPositionWS))
    return local, g.unary(unreal.MaterialExpressionNormalize, local)


def _push_out(g, local, scale=SKY_DISTANCE):
    """The component sits on the camera: push each vertex out to the sky."""
    target = g.add(g.node(unreal.MaterialExpressionCameraPositionWS), g.mul(local, scale))
    offset = g.sub(target, g.node(unreal.MaterialExpressionWorldPosition))
    lib.connect_material_property(offset, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)


def _above_horizon(g, direction, sharpness):
    return g.saturate(g.mul(g.mask(direction, b=True), sharpness))


def _build_stars(g):
    """Vertex colour: R brightness, G twinkle phase, B colour (0 blue-white, 0.5 white, 1 orange)."""
    colors = g.node(unreal.MaterialExpressionVertexColor)
    local, direction = _sky_direction(g)
    up = g.mask(direction, b=True)
    kind = g.mask(colors, b=True)
    white = g.lerp(g.colour(0.62, 0.74, 1.0), g.colour(1.0, 0.97, 0.92), g.saturate(g.mul(kind, 2.0)))
    tint = g.lerp(white, g.colour(1.0, 0.72, 0.45), g.saturate(g.sub(g.mul(kind, 2.0), 1.0)))
    # Twinkle, much stronger low in the sky where the air is thick.
    time = g.node(unreal.MaterialExpressionTime)
    wave = g.sine(g.add(g.mul(time, 0.45), g.mul(colors, 60.0, "G")))
    flicker = g.sine(g.add(g.mul(time, 1.7), g.mul(colors, 37.0, "G")))
    depth = g.add(g.mul(g.one_minus(g.saturate(g.mul(up, 3.0))), 0.45), 0.12)
    twinkle = g.add(g.mul(g.mul(g.mul(wave, flicker), depth), 1.0), 1.0)
    strength = g.node(unreal.MaterialExpressionScalarParameter, parameter_name="Strength", default_value=14.0)
    glow = g.mul(g.mul(g.mul(colors, strength, "R"), twinkle), g.mul(g.param("Starlight"), _above_horizon(g, direction, 12.0)))
    g.emissive(g.mul(tint, glow))
    _push_out(g, local)


def _build_milky_way(g, texture):
    local, direction = _sky_direction(g)
    sample = g.node(unreal.MaterialExpressionTextureSample, texture=texture, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    g.link(g.node(unreal.MaterialExpressionTextureCoordinate), sample, "UVs")
    strength = g.node(unreal.MaterialExpressionScalarParameter, parameter_name="Strength", default_value=0.22)
    glow = g.mul(g.mul(g.param("MilkyWay"), strength), _above_horizon(g, direction, 5.0))
    g.emissive(g.mul(sample, glow, "RGB"))
    _push_out(g, local)


def _build_moon(g, texture):
    """A real little sphere: the side facing the sun is lit, so the phases come by themselves.

    SunDirection (towards the sun) and Brightness are set by AForestSky."""
    normal = g.node(unreal.MaterialExpressionVertexNormalWS)
    sun = g.node(unreal.MaterialExpressionVectorParameter, parameter_name="SunDirection",
                 default_value=unreal.LinearColor(1.0, 0.0, 0.0, 0.0))
    dot = g.node(unreal.MaterialExpressionDotProduct)
    g.link(normal, dot, "A")
    g.link(g.mask(sun, r=True, g=True, b=True), dot, "B")
    lit = g.saturate(g.mul(g.add(dot, 0.04), 1.6))
    # Only the hemisphere facing the camera (the mesh is two-sided).
    facing = g.node(unreal.MaterialExpressionDotProduct)
    g.link(normal, facing, "A")
    g.link(g.node(unreal.MaterialExpressionCameraVectorWS), facing, "B")
    front = g.saturate(g.mul(facing, 50.0))
    sample = g.node(unreal.MaterialExpressionTextureSample, texture=texture, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    g.link(g.node(unreal.MaterialExpressionTextureCoordinate), sample, "UVs")
    brightness = g.node(unreal.MaterialExpressionScalarParameter, parameter_name="Brightness", default_value=3.0)
    light = g.add(g.mul(lit, brightness), 0.025)          # a whisper of earthshine on the dark side
    g.emissive(g.mul(g.mul(g.mul(sample, light, "RGB"), g.colour(1.0, 0.96, 0.9)), front))
    # By day the dark side is invisible; at night the whole disc hides the stars behind it.
    cover = g.node(unreal.MaterialExpressionMax)
    g.link(g.saturate(g.mul(lit, 4.0)), cover, "A")
    g.link(g.mul(g.param("Starlight"), 0.97), cover, "B")
    lib.connect_material_property(g.mul(cover, front), "", unreal.MaterialProperty.MP_OPACITY)


def _build_aurora(g):
    """Curtains of green light with crimson and violet tops, rippling slowly, with vertical rays."""
    uv = g.node(unreal.MaterialExpressionTextureCoordinate)
    u, v = g.mask(uv, r=True), g.mask(uv, g=True)
    time = g.node(unreal.MaterialExpressionTime)
    ray_a = g.sine(g.add(g.mul(u, 31.0), g.mul(time, 0.06)))
    ray_b = g.sine(g.sub(g.mul(u, 11.0), g.mul(time, 0.035)))
    ray_c = g.sine(g.add(g.mul(u, 73.0), g.mul(time, 0.11)))
    rays = g.add(g.mul(g.mul(g.mul(ray_a, ray_b), g.add(g.mul(ray_c, 0.3), 0.7)), 0.5), 0.55)
    ends = g.mul(g.saturate(g.mul(u, 5.0)), g.saturate(g.mul(g.one_minus(u), 5.0)))
    top = g.one_minus(v)
    height = g.mul(g.saturate(g.mul(v, 10.0)), g.mul(top, g.mul(top, top)))
    height = g.add(height, g.mul(g.saturate(g.mul(v, 3.0)), g.mul(top, 0.25)))
    pulse = g.add(g.mul(g.sine(g.add(g.mul(time, 0.025), g.mul(u, 1.3))), 0.4), 0.6)
    low = g.lerp(g.colour(0.05, 1.0, 0.45), g.colour(0.15, 0.9, 0.75), g.saturate(g.mul(u, 1.5)))
    colour = g.lerp(low, g.colour(0.95, 0.15, 0.55), g.saturate(g.sub(g.mul(v, 1.6), 0.35)))
    layer = g.node(unreal.MaterialExpressionVertexColor)
    glow = g.mul(g.mul(g.mul(rays, ends), g.mul(height, pulse)), g.mul(g.param("Aurora"), 0.9))
    g.emissive(g.mul(colour, g.mul(glow, layer, "", "R")))
    # The curtain folds back and forth along its length.
    wave = g.mul(g.sine(g.add(g.mul(u, 3.0), g.mul(time, 0.012))), 0.03)
    zero = g.const(0.0)
    local, direction = _sky_direction(g)
    _push_out(g, g.add(local, g.append(g.append(zero, zero), wave)))


# --- Meshes -----------------------------------------------------------------------------------

def _write_mesh(name, material, vertices, normals, colors, triangles, uvs=None):
    path = FOLDER + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        asset = unreal.load_asset(path)
        if asset and unreal.EditorAssetLibrary.get_metadata_tag(asset, "IWBSky") == VERSION:
            asset.set_material(0, material)
            return asset
    else:
        unreal.EditorAssetLibrary.duplicate_asset("/Engine/BasicShapes/Plane", path)
    asset = unreal.load_asset(path)
    buffers = unreal.GeometryScriptSimpleMeshBuffers()
    values = [("vertices", [unreal.Vector(*v) for v in vertices]), ("normals", [unreal.Vector(*n) for n in normals]),
              ("vertex_colors", [unreal.LinearColor(c[0], c[1], c[2], 1.0) for c in colors]),
              ("triangles", [unreal.IntVector(*t) for t in triangles])]
    if uvs:
        values.append(("uv0", [unreal.Vector2D(*uv) for uv in uvs]))
    for key, value in values:
        buffers.set_editor_property(key, value)
    mesh = unreal.DynamicMesh()
    mesh.append_buffers_to_mesh(buffers)
    options = unreal.GeometryScriptCopyMeshToAssetOptions()
    options.set_editor_property("enable_recompute_normals", False)
    options.set_editor_property("enable_recompute_tangents", False)
    options.set_editor_property("replace_materials", True)
    options.set_editor_property("new_materials", [material])
    options.set_editor_property("new_material_slot_names", [name])
    unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(mesh, asset, options, unreal.GeometryScriptMeshWriteLOD())
    unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).remove_collisions(asset)
    unreal.EditorAssetLibrary.set_metadata_tag(asset, "IWBSky", VERSION)
    unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
    return asset


def _uv_sphere(rows, columns):
    """A unit sphere whose UVs match the equirectangular textures (u = azimuth, v = 0 at the top)."""
    vertices, uvs, triangles = [], [], []
    for i in range(rows + 1):
        v = i / float(rows)
        elevation = math.pi / 2 - v * math.pi
        for j in range(columns + 1):
            u = j / float(columns)
            azimuth = u * 2 * math.pi
            vertices.append((math.cos(elevation) * math.cos(azimuth), math.cos(elevation) * math.sin(azimuth), math.sin(elevation)))
            uvs.append((u, v))
    for i in range(rows):
        for j in range(columns):
            a = i * (columns + 1) + j
            b = a + columns + 1
            triangles += [(a, b, a + 1), (a + 1, b, b + 1)]
    return vertices, uvs, triangles


def stars_mesh():
    """STAR_COUNT tiny octahedra over the whole sphere (the sky turns): few bright stars, many faint ones."""
    material = _material("M_IWB_StarsV2", _build_stars)
    rng = random.Random(77)
    vertices, normals, colors, triangles = [], [], [], []
    for index in range(STAR_COUNT):
        z = rng.uniform(-1.0, 1.0)
        a = rng.uniform(0.0, 2.0 * math.pi)
        r = math.sqrt(1.0 - z * z)
        centre = (r * math.cos(a), r * math.sin(a), z)
        # Like real magnitudes: each step fainter is about 2.5 times more numerous.
        brightness = 0.04 + 0.96 * rng.random() ** 5.5
        if index < 14:
            brightness = rng.uniform(0.75, 1.0)
        size = 0.00045 + 0.0011 * math.sqrt(brightness)
        kind = min(1.0, max(0.0, rng.gauss(0.45, 0.22)))
        colour = (brightness, rng.random(), kind)
        tips = [(size, 0, 0), (-size, 0, 0), (0, size, 0), (0, -size, 0), (0, 0, size), (0, 0, -size)]
        corners = [tuple(c + t for c, t in zip(centre, tip)) for tip in tips]
        for a_, b_, c_ in ((0, 2, 4), (2, 1, 4), (1, 3, 4), (3, 0, 4), (2, 0, 5), (1, 2, 5), (3, 1, 5), (0, 3, 5)):
            base = len(vertices)
            for corner in (a_, b_, c_):
                vertices.append(corners[corner])
                colors.append(colour)
                normals.append(centre)
            triangles.append((base, base + 1, base + 2))
    return _write_mesh("SM_IWB_StarsV2", material, vertices, normals, colors, triangles)


def milky_way_mesh(texture):
    material = _material("M_IWB_MilkyWay", lambda g: _build_milky_way(g, texture))
    vertices, uvs, triangles = _uv_sphere(48, 96)
    return _write_mesh("SM_IWB_MilkyWay", material, vertices, vertices, [(1, 0, 0)] * len(vertices), triangles, uvs)


def moon_mesh(texture):
    material = _material("M_IWB_Moon", lambda g: _build_moon(g, texture), blend=unreal.BlendMode.BLEND_TRANSLUCENT)
    vertices, uvs, triangles = _uv_sphere(32, 64)
    return _write_mesh("SM_IWB_Moon", material, vertices, vertices, [(1, 0, 0)] * len(vertices), triangles, uvs)


def aurora_mesh():
    """Three folded curtains low over the northern horizon (+X), on the unit sphere."""
    material = _material("M_IWB_AuroraV2", _build_aurora)
    vertices, colors, uvs, triangles = [], [], [], []
    columns = 200
    for centre, width, low, tall, strength in ((0.0, 160.0, 7.0, 30.0, 1.0), (40.0, 100.0, 14.0, 22.0, 0.6),
                                               (-45.0, 80.0, 11.0, 18.0, 0.45)):
        start = len(vertices)
        for i in range(columns + 1):
            u = i / float(columns)
            azimuth = centre - width / 2.0 + width * u
            base = low + 5.0 * math.sin(u * math.pi * 3.0 + centre) + 2.0 * math.sin(u * math.pi * 11.0)
            for v in (0.0, 1.0):
                vertices.append(night._dome(azimuth, base + tall * v))
                colors.append((strength, 0.0, 0.0))
                uvs.append((u, v))
        for i in range(columns):
            a = start + i * 2
            triangles += [(a, a + 2, a + 1), (a + 1, a + 2, a + 3)]
    return _write_mesh("SM_IWB_AuroraV2", material, vertices, vertices, colors, triangles, uvs)


def dress(sky):
    """Give the living sky its night pieces (the C++ components Stars, MilkyWay, Moon, Aurora)."""
    ensure_parameters()
    maps = textures()
    sky.get_editor_property("stars").set_static_mesh(stars_mesh())
    sky.get_editor_property("milky_way").set_static_mesh(milky_way_mesh(maps["T_IWB_MilkyWay"]))
    sky.get_editor_property("moon").set_static_mesh(moon_mesh(maps["T_IWB_Moon"]))
    sky.get_editor_property("aurora").set_static_mesh(aurora_mesh())


def install():
    """Dress every living sky in the open level and save the level."""
    sky_class = w._gameplay_class("ForestSky")
    skies = [a for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
             if sky_class and isinstance(a, sky_class)]
    for sky in skies:
        dress(sky)
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    unreal.log("Night sky: {} living sky(s) dressed.".format(len(skies)))
    return skies
