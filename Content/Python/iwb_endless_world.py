"""The endless world's level and its ground material (AForestEndlessWorld, ForestEndlessWorld.cpp).

    python Tools/ue.py "import iwb_endless_world as e; e.ground_material(); e.copy_level()"
    (restart Unreal on /Game/ThirdPerson/Lvl_EndlessForest)
    python Tools/ue.py "import iwb_endless_world as e; e.make_level()"

ground_material(): M_IWB_WorldGround, the ground's own colours from its vertices
(each region painted in C++), with the World Builder's snow, rain and round world.

make_level(): Lvl_EndlessForest, a copy of Lvl_ThirdPerson without what the World
Builder generated there (ground, trees, rocks, river, animals...), keeping the sky,
the weather, the sounds and the game manager, with one AForestEndlessWorld.
"""
import unreal

import interactive_world_builder as w

SOURCE_LEVEL = "/Game/ThirdPerson/Lvl_ThirdPerson"
LEVEL = "/Game/ThirdPerson/Lvl_EndlessForest"
MATERIAL = "/Game/WorldBuilder/Materials/M_IWB_WorldGround"
# What the World Builder made that the endless world replaces.
DROP_TAGS = ("IWB_Terrain", "IWB_Trees", "IWB_Rocks", "IWB_Grass", "IWB_Flowers", "IWB_Landmarks",
             "IWB_River", "IWB_Path", "IWB_Gameplay")
KEEP_CLASSES = ("ForestGameManager", "ForestSky")


def ground_material():
    lib = unreal.MaterialEditingLibrary
    material = unreal.load_asset(MATERIAL)
    if not material:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            "M_IWB_WorldGround", "/Game/WorldBuilder/Materials", unreal.Material, unreal.MaterialFactoryNew())
    lib.delete_all_material_expressions(material)
    colors = lib.create_material_expression(material, unreal.MaterialExpressionVertexColor, -1300, 200)
    # The vertex alpha says how much the season repaints the ground there (ForestEndlessWorld::GroundColor).
    w._weather_shading(material, colors, season_weight=colors, season_output="A")
    material.set_editor_property("used_with_static_lighting", False)
    w._finish_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material, False)
    return material


HORIZON_MATERIAL = "/Game/WorldBuilder/Sky/M_IWB_Horizon"


def horizon_material():
    """The far mountains and lake (AForestEndlessWorld::BuildHorizon): their painted colours lit
    by the sun's colour (the Light parameter, set each frame), not bent by the round world."""
    lib = unreal.MaterialEditingLibrary
    material = unreal.load_asset(HORIZON_MATERIAL)
    if not material:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            "M_IWB_Horizon", "/Game/WorldBuilder/Sky", unreal.Material, unreal.MaterialFactoryNew())
    lib.delete_all_material_expressions(material)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    colors = lib.create_material_expression(material, unreal.MaterialExpressionVertexColor, -600, 0)
    light = lib.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -600, 200)
    light.set_editor_property("parameter_name", "Light")
    light.set_editor_property("default_value", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    lit = lib.create_material_expression(material, unreal.MaterialExpressionMultiply, -300, 100)
    lib.connect_material_expressions(colors, "", lit, "A")
    lib.connect_material_expressions(light, "", lit, "B")
    lib.connect_material_property(lit, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    material.set_editor_property("used_with_static_lighting", False)
    lib.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material, False)
    return material


def copy_level():
    """Step 1: the copy of the level (then restart Unreal on it: switching levels while the
    LowPolyStudio panel is open crashes the editor, its preview holds the old level)."""
    if not unreal.EditorAssetLibrary.does_asset_exist(LEVEL):
        unreal.EditorAssetLibrary.duplicate_asset(SOURCE_LEVEL, LEVEL)
        unreal.EditorAssetLibrary.save_asset(LEVEL, False)
    return LEVEL


def make_level():
    """Step 2, with Lvl_EndlessForest open: drop the generated land, add the endless world."""
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    if not world.get_path_name().startswith(LEVEL):
        raise RuntimeError("Open %s first (copy_level, then restart Unreal on it)" % LEVEL)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    dropped = 0
    for actor in actors.get_all_level_actors():
        tags = [str(t) for t in actor.tags]
        if actor.get_class().get_name() in KEEP_CLASSES:
            continue
        if any(tag in tags for tag in DROP_TAGS):
            actors.destroy_actor(actor)
            dropped += 1
    world = [a for a in actors.get_all_level_actors() if a.get_class().get_name() == "ForestEndlessWorld"]
    if not world:
        endless = actors.spawn_actor_from_class(unreal.ForestEndlessWorld, unreal.Vector(0, 0, 0))
        endless.set_actor_label("ForestEndlessWorld")
        try:
            endless.set_editor_property("is_spatially_loaded", False)
        except Exception as error:
            unreal.log_warning("Endless world: {}".format(error))
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    print("Endless level ready: %s (%d generated actors removed)" % (LEVEL, dropped))
