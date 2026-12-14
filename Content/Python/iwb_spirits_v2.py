"""The refined forest spirits: smooth turned shapes, a painted mask, a crown for each element.

- SM_IWB_SpiritBody: a hooded little spirit, its robe widening into soft folds and
  dissolving into light at the hem (M_IWB_SpiritBody: pale at the hood, the god's
  colour lower down, a glowing rim, the hem fading in a fine dither).
- SM_IWB_SpiritMask: an ivory mask with two closed crescent eyes, a blush and a
  glowing mark on the forehead (M_IWB_SpiritMask, painted by Tools/make_spirit_textures.py).
- Crowns: SM_IWB_SpiritLeaf (Forest), SM_IWB_SpiritDrop (Water), SM_IWB_SpiritFlame
  (Fire), SM_IWB_SpiritRing (Air), in M_IWB_Spirit.

UForestGods (C++) puts them together.

    python Tools/ue.py "import iwb_spirits_v2 as s; s.install()"
"""
import math
import os

import unreal

import iwb_spirits as first

FOLDER = first.FOLDER
BODY = FOLDER + "/M_IWB_SpiritBody"
MASK = FOLDER + "/M_IWB_SpiritMask"
VERSION = "spirits-5"

lib = unreal.MaterialEditingLibrary


def _smooth(a, b, x):
    t = min(1.0, max(0.0, (x - a) / (b - a)))
    return t * t * (3.0 - 2.0 * t)


def _write_mesh(name, material, vertices, normals, colors, uvs, triangles):
    path = FOLDER + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        asset = unreal.load_asset(path)
        if unreal.EditorAssetLibrary.get_metadata_tag(asset, "IWBGods") == VERSION:
            return asset
    else:
        unreal.EditorAssetLibrary.duplicate_asset("/Engine/BasicShapes/Plane", path)
    asset = unreal.load_asset(path)
    buffers = unreal.GeometryScriptSimpleMeshBuffers()
    for key, value in (("vertices", [unreal.Vector(*v) for v in vertices]), ("normals", [unreal.Vector(*n) for n in normals]),
                       ("vertex_colors", [unreal.LinearColor(c[0], c[1], c[2], 1.0) for c in colors]),
                       ("uv0", [unreal.Vector2D(*uv) for uv in uvs]), ("triangles", [unreal.IntVector(*t) for t in triangles])):
        buffers.set_editor_property(key, value)
    mesh = unreal.DynamicMesh()
    mesh.append_buffers_to_mesh(buffers)
    options = unreal.GeometryScriptCopyMeshToAssetOptions()
    options.set_editor_property("enable_recompute_normals", False)
    options.set_editor_property("replace_materials", True)
    options.set_editor_property("new_materials", [material])
    options.set_editor_property("new_material_slot_names", [name])
    unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(mesh, asset, options, unreal.GeometryScriptMeshWriteLOD())
    unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).remove_collisions(asset)
    unreal.EditorAssetLibrary.set_metadata_tag(asset, "IWBGods", VERSION)
    unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
    return asset


def _lathe(profile, segments=48, wobble=None, flatten=1.0):
    """Turn a profile [(z, r), ...] (top to bottom) around the Z axis.

    wobble(theta, z) multiplies the radius (folds of a robe, a flickering flame).
    Vertex colour R = height, 0 at the bottom, 1 at the top."""
    top = max(z for z, _ in profile)
    bottom = min(z for z, _ in profile)
    vertices, normals, colors, uvs, triangles = [], [], [], [], []
    for i, (z, r) in enumerate(profile):
        # The profile's slope gives the normal: outwards, tilted up or down.
        za, ra = profile[max(0, i - 1)]
        zb, rb = profile[min(len(profile) - 1, i + 1)]
        dz, dr = zb - za, rb - ra
        length = math.hypot(dz, dr) or 1.0
        n_out, n_up = -dz / length, dr / length
        for j in range(segments + 1):
            theta = j / float(segments) * 2.0 * math.pi
            k = wobble(theta, z) if wobble else 1.0
            vertices.append((math.cos(theta) * r * k, math.sin(theta) * r * k * flatten, z))
            nx, ny = math.cos(theta) * n_out, math.sin(theta) * n_out / max(flatten, 0.05)
            nl = math.sqrt(nx * nx + ny * ny + n_up * n_up) or 1.0
            normals.append((nx / nl, ny / nl, n_up / nl))
            colors.append(((z - bottom) / max(top - bottom, 1e-3), 0.0, 0.0))
            uvs.append((j / float(segments), i / float(len(profile) - 1)))
    row = segments + 1
    for i in range(len(profile) - 1):
        for j in range(segments):
            a = i * row + j
            b = a + row
            triangles += [(a, a + 1, b), (a + 1, b + 1, b)]
    return vertices, normals, colors, uvs, triangles


def _body_profile():
    """A hooded little spirit, its robe widening and falling into wisps (cm, top to bottom)."""
    return [(112, 0.0), (111, 4.0), (108, 9.0), (104, 13.0), (99, 16.0), (93, 17.5), (87, 17.8), (81, 17.0),
            (75, 15.0), (70, 13.2), (65, 13.8), (60, 15.5), (52, 18.0), (44, 20.5), (36, 22.5), (28, 24.0),
            (21, 24.5), (15, 23.5), (10, 20.0), (6, 14.0), (3, 7.0), (0, 0.0)]


def _robe_folds(theta, z):
    folds = 0.09 * math.sin(theta * 7.0 + z * 0.05) + 0.04 * math.sin(theta * 13.0)
    return 1.0 + folds * _smooth(56.0, 10.0, z)


def _mask_patch(rows=24, columns=32):
    """The front of a unit sphere, as a mask: u from the viewer's left to right, v from top to bottom."""
    t_min, t_max = math.radians(-58.0), math.radians(58.0)
    p_min, p_max = math.radians(-50.0), math.radians(50.0)
    vertices, normals, colors, uvs, triangles = [], [], [], [], []
    for i in range(rows + 1):
        phi = p_max - (p_max - p_min) * i / float(rows)
        for j in range(columns + 1):
            theta = t_max - (t_max - t_min) * j / float(columns)
            point = (math.cos(phi) * math.cos(theta), math.cos(phi) * math.sin(theta), math.sin(phi))
            vertices.append(point)
            normals.append(point)
            colors.append((1.0, 0.0, 0.0))
            uvs.append((j / float(columns), i / float(rows)))
    for i in range(rows):
        for j in range(columns):
            a = i * (columns + 1) + j
            b = a + columns + 1
            triangles += [(a, b, a + 1), (a + 1, b, b + 1)]
    return vertices, normals, colors, uvs, triangles


def _torus(segments=64, sides=10, tube=0.035):
    vertices, normals, colors, uvs, triangles = [], [], [], [], []
    for i in range(segments + 1):
        a = i / float(segments) * 2.0 * math.pi
        for j in range(sides + 1):
            b = j / float(sides) * 2.0 * math.pi
            vertices.append((math.cos(a) * (1.0 + tube * math.cos(b)), math.sin(a) * (1.0 + tube * math.cos(b)), tube * math.sin(b)))
            normals.append((math.cos(a) * math.cos(b), math.sin(a) * math.cos(b), math.sin(b)))
            colors.append((1.0, 0.0, 0.0))
            uvs.append((i / float(segments), j / float(sides)))
    for i in range(segments):
        for j in range(sides):
            p = i * (sides + 1) + j
            q = p + sides + 1
            triangles += [(p, q, p + 1), (p + 1, q, q + 1)]
    return vertices, normals, colors, uvs, triangles


def _mask_texture():
    path = FOLDER + "/T_IWB_SpiritMask"
    asset = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if asset and unreal.EditorAssetLibrary.get_metadata_tag(asset, "IWBGods") == VERSION:
        return asset
    source = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Media", "Spirits", "T_IWB_SpiritMask.png")
    task = unreal.AssetImportTask()
    for key, value in (("filename", source), ("destination_path", FOLDER), ("replace_existing", True), ("automated", True), ("save", False)):
        task.set_editor_property(key, value)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    asset = unreal.load_asset(path)
    unreal.EditorAssetLibrary.set_metadata_tag(asset, "IWBGods", VERSION)
    unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
    return asset


def _material(path, blend, build):
    material = unreal.load_asset(path)
    if material and unreal.EditorAssetLibrary.get_metadata_tag(material, "IWBGods") == VERSION:
        return material
    if not material:
        folder, name = path.rsplit("/", 1)
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
    lib.delete_all_material_expressions(material)
    material.set_editor_property("blend_mode", blend)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    build(first._Graph(material))
    first.curved.curve_material(material, save=False)
    lib.layout_material_expressions(material)
    lib.recompile_material(material)
    unreal.EditorAssetLibrary.set_metadata_tag(material, "IWBGods", VERSION)
    unreal.EditorAssetLibrary.save_loaded_asset(material, False)
    return material


def _build_body(g):
    """Pale and luminous at the hood, its own colour lower down, dissolving into light at the hem."""
    colour = g.node(unreal.MaterialExpressionVectorParameter, parameter_name="Color", default_value=unreal.LinearColor(0.6, 1.0, 0.7, 1.0))
    glow = g.node(unreal.MaterialExpressionScalarParameter, parameter_name="Glow", default_value=1.0)
    rgb = g.mask(colour, r=True, g=True, b=True)
    height = g.mask(g.node(unreal.MaterialExpressionVertexColor), r=True)
    ivory = g.node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(0.97, 0.95, 0.92, 1.0))
    pale = g.lerp(rgb, ivory, g.node(unreal.MaterialExpressionConstant, r=0.82))
    base = g.lerp(g.mul(rgb, 0.55), pale, g.power(height, 0.7))
    lib.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(g.node(unreal.MaterialExpressionConstant, r=0.6), "", unreal.MaterialProperty.MP_ROUGHNESS)
    low = g.power(g.one_minus(height), 3.0)
    rim = g.power(g.one_minus(g.facing()), 2.5)
    light = g.add(g.add(g.mul(rim, 0.25), g.mul(low, 0.6)), 0.02)
    lib.connect_material_property(g.mul(g.mul(rgb, glow), light), "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    # The hem fades out in a fine dither: the spirit floats on its own light.
    dither = g.node(unreal.MaterialExpressionMaterialFunctionCall,
                    material_function=unreal.load_asset("/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA"))
    g.link(g.saturate(g.sub(g.mul(height, 7.0), 0.1)), dither, "Alpha Threshold")
    lib.connect_material_property(dither, "", unreal.MaterialProperty.MP_OPACITY_MASK)


def _build_mask(g, texture):
    colour = g.node(unreal.MaterialExpressionVectorParameter, parameter_name="Color", default_value=unreal.LinearColor(0.6, 1.0, 0.7, 1.0))
    glow = g.node(unreal.MaterialExpressionScalarParameter, parameter_name="Glow", default_value=3.0)
    sample = g.node(unreal.MaterialExpressionTextureSample, texture=texture)
    g.link(g.node(unreal.MaterialExpressionTextureCoordinate), sample, "UVs")
    paint = g.mask(sample, r=True, g=True, b=True)
    lib.connect_material_property(paint, "", unreal.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(g.node(unreal.MaterialExpressionConstant, r=0.35), "", unreal.MaterialProperty.MP_ROUGHNESS)
    alpha = g.link(sample, g.node(unreal.MaterialExpressionComponentMask, r=True, g=False, b=False, a=False), "", "A")
    mark = g.mul(g.mul(g.mask(colour, r=True, g=True, b=True), glow), alpha)
    lib.connect_material_property(g.add(mark, g.mul(paint, 0.35)), "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)


def install():
    """Body, mask and the four crowns (leaf, drop, flame, ring)."""
    spirit, _ = first.install()
    texture = _mask_texture()
    body = _material(BODY, unreal.BlendMode.BLEND_MASKED, _build_body)
    mask = _material(MASK, unreal.BlendMode.BLEND_OPAQUE, lambda g: _build_mask(g, texture))
    made = [
        _write_mesh("SM_IWB_SpiritBody", body, *_lathe(_body_profile(), 64, _robe_folds)),
        _write_mesh("SM_IWB_SpiritMask", mask, *_mask_patch()),
        _write_mesh("SM_IWB_SpiritLeaf", spirit, *_lathe([(20, 0.0), (17, 2.2), (12, 4.0), (7, 3.8), (3, 2.2), (0, 0.0)], 24, None, 0.28)),
        _write_mesh("SM_IWB_SpiritDrop", spirit, *_lathe([(16, 0.0), (13, 1.2), (10, 2.8), (7, 4.4), (4, 5.0), (2, 4.2), (0.6, 2.4), (0, 0.0)], 32)),
        _write_mesh("SM_IWB_SpiritFlame", spirit, *_lathe([(34, 0.0), (30, 0.9), (25, 2.2), (19, 3.6), (13, 5.0), (8, 6.0), (4, 5.6), (1.5, 3.6), (0, 0.0)], 32,
                                                          lambda t, z: 1.0 + 0.2 * math.sin(t * 3.0 + z * 0.28))),
        _write_mesh("SM_IWB_SpiritRing", spirit, *_torus()),
    ]
    unreal.log("Refined spirits ready: " + ", ".join(m.get_name() for m in made))
    return made
