"""The house pieces of the game's building mode (M, see ForestHouse in the C++).

Imports a few modular pieces of the Kenney Fantasy Town Kit (CC0, in Downloads)
into /Game/WorldBuilder/Imported/FantasyTown/House, and makes one material for
all of them: the kit's colour atlas, with the round-world curve on top.

    import iwb_house_kit as hk
    hk.import_kit()     # meshes + colormap texture
    hk.make_material()  # M_IWB_HouseKit
    hk.report()         # sizes, to check the C++ offsets
"""
import os

import unreal

KIT = os.path.join(os.path.expanduser("~"), "Downloads", "kenney_fantasy-town-kit_2.0", "Models", "FBX format")
DESTINATION = "/Game/WorldBuilder/Imported/FantasyTown/House"
MATERIAL = "/Game/WorldBuilder/Materials/M_IWB_HouseKit"
TEXTURE = DESTINATION + "/colormap"
PIECES = (
    "planks",
    "wall-block",
    "wall-wood",
    "wall-wood-doorway-square",
    "wall-wood-window-shutters",
    "wall",
    "wall-wood-half",
    "roof-gable",
    "stairs-wood",
)


def _task(filename, options=None):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", filename)
    task.set_editor_property("destination_path", DESTINATION)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    if options:
        task.set_editor_property("options", options)
    return task


def import_kit():
    tasks = [_task(os.path.join(KIT, "Textures", "colormap.png"))]
    for piece in PIECES:
        options = unreal.FbxImportUI()
        options.set_editor_property("import_mesh", True)
        options.set_editor_property("import_as_skeletal", False)
        options.set_editor_property("import_materials", False)
        options.set_editor_property("import_textures", False)
        data = options.get_editor_property("static_mesh_import_data")
        data.set_editor_property("combine_meshes", True)
        data.set_editor_property("auto_generate_collision", False)
        tasks.append(_task(os.path.join(KIT, piece + ".fbx"), options))
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for task in tasks:
        print("imported", list(task.get_editor_property("imported_object_paths")))
    unreal.EditorAssetLibrary.save_directory(DESTINATION, only_if_is_dirty=False, recursive=True)


def make_material():
    lib = unreal.MaterialEditingLibrary
    material = unreal.load_asset(MATERIAL)
    if material:
        unreal.EditorAssetLibrary.delete_asset(MATERIAL)
    folder, name = MATERIAL.rsplit("/", 1)
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
    texture = unreal.load_asset(TEXTURE)
    sample = lib.create_material_expression(material, unreal.MaterialExpressionTextureSample, -500, 0)
    sample.set_editor_property("texture", texture)
    # A tint to dim or warm the kit's bright colours (1 = as painted).
    tint = lib.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -500, 260)
    tint.set_editor_property("parameter_name", "Tint")
    tint.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
    colour = lib.create_material_expression(material, unreal.MaterialExpressionMultiply, -220, 80)
    lib.connect_material_expressions(sample, "RGB", colour, "A")
    lib.connect_material_expressions(tint, "", colour, "B")
    lib.connect_material_property(colour, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = lib.create_material_expression(material, unreal.MaterialExpressionConstant, -220, 260)
    rough.set_editor_property("r", 0.85)
    lib.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    import iwb_curved_world
    iwb_curved_world.curve_material(material, save=False)
    lib.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material, False)
    print("material", material.get_path_name())


def report():
    for piece in PIECES:
        mesh = unreal.load_asset(DESTINATION + "/" + piece)
        if not mesh:
            print(piece, "MISSING")
            continue
        box = mesh.get_bounding_box()
        print(piece, "min", box.min, "max", box.max, "sections", mesh.get_num_sections(0))
