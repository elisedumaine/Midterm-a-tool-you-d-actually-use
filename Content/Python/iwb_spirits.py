"""Materials for the forest gods (UForestGods, C++): the spirits and the glimmer of what can be picked up.

- M_IWB_Spirit: the little forest spirits and the shrines' orbs.  Lit like the
  rest of the world, with their own light: Color (base), Glow (how much they
  shine), a soft rim of light around them.
- M_IWB_Glimmer: an overlay laid on everything the player can pick up nearby,
  a rim of light that breathes slowly (Tint, Glow); food glows warm gold.

Both are curved like the rest of the world (iwb_curved_world).

    python Tools/ue.py "import iwb_spirits as s; s.install()"
"""
import unreal

import iwb_curved_world as curved
from iwb_night_life import _Graph

FOLDER = "/Game/WorldBuilder/Gods"
SPIRIT = FOLDER + "/M_IWB_Spirit"
GLIMMER = FOLDER + "/M_IWB_Glimmer"
VERSION = "gods-2"

lib = unreal.MaterialEditingLibrary


def _material(path, blend, shading, build, usage=()):
    material = unreal.load_asset(path)
    if material and unreal.EditorAssetLibrary.get_metadata_tag(material, "IWBGods") == VERSION:
        return material
    if not material:
        folder, name = path.rsplit("/", 1)
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, folder, unreal.Material, unreal.MaterialFactoryNew())
    lib.delete_all_material_expressions(material)
    material.set_editor_property("blend_mode", blend)
    material.set_editor_property("shading_model", shading)
    build(_Graph(material))
    for flag in usage:
        material.set_editor_property(flag, True)
    curved.curve_material(material, save=False)
    lib.layout_material_expressions(material)
    lib.recompile_material(material)
    unreal.EditorAssetLibrary.set_metadata_tag(material, "IWBGods", VERSION)
    unreal.EditorAssetLibrary.save_loaded_asset(material, False)
    return material


def _build_spirit(g):
    colour = g.node(unreal.MaterialExpressionVectorParameter, parameter_name="Color",
                    default_value=unreal.LinearColor(0.6, 1.0, 0.7, 1.0))
    glow = g.node(unreal.MaterialExpressionScalarParameter, parameter_name="Glow", default_value=1.0)
    rgb = g.mask(colour, r=True, g=True, b=True)
    lib.connect_material_property(rgb, "", unreal.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(g.node(unreal.MaterialExpressionConstant, r=0.75), "", unreal.MaterialProperty.MP_ROUGHNESS)
    # Its own soft light, brighter at the edges like a lantern of paper.
    rim = g.add(g.power(g.one_minus(g.facing()), 2.0), 0.25)
    lib.connect_material_property(g.mul(g.mul(rgb, glow), rim), "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)


def _build_glimmer(g):
    g.material.set_editor_property("two_sided", False)
    tint = g.node(unreal.MaterialExpressionVectorParameter, parameter_name="Tint",
                  default_value=unreal.LinearColor(1.0, 0.8, 0.35, 1.0))
    glow = g.node(unreal.MaterialExpressionScalarParameter, parameter_name="Glow", default_value=1.0)
    # Low-poly faces are flat, so a rim alone hardly shows: the whole thing glows, its edges more.
    rim = g.mul(g.add(g.power(g.one_minus(g.facing()), 2.0), 0.4), 2.0)
    # It breathes: a slow pulse, a little out of step from one thing to the next.
    time = g.node(unreal.MaterialExpressionTime)
    position = g.node(unreal.MaterialExpressionObjectPositionWS)
    phase = g.mul(g.mask(position, r=True), 0.01)
    pulse = g.add(g.mul(g.unary(unreal.MaterialExpressionSine, g.add(g.mul(time, 2.4), phase)), 0.45), 0.65)
    lib.connect_material_property(g.mul(g.mul(g.mask(tint, r=True, g=True, b=True), glow), g.mul(rim, pulse)), "",
                                  unreal.MaterialProperty.MP_EMISSIVE_COLOR)


def install():
    spirit = _material(SPIRIT, unreal.BlendMode.BLEND_OPAQUE, unreal.MaterialShadingModel.MSM_DEFAULT_LIT, _build_spirit)
    glimmer = _material(GLIMMER, unreal.BlendMode.BLEND_ADDITIVE, unreal.MaterialShadingModel.MSM_UNLIT, _build_glimmer,
                        ("used_with_instanced_static_meshes",))
    unreal.log("Forest gods materials ready: {} {}".format(spirit.get_path_name(), glimmer.get_path_name()))
    return spirit, glimmer
