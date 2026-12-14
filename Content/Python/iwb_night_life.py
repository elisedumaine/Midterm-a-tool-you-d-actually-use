"""Materials for the glowing life of the night (C++ UForestNightLife).

- M_IWB_NightGlow: additive, unlit, for instanced meshes.  Each instance
  carries its own colour and brightness in its custom data, so one material
  draws every firefly, moth wing, spore and glowing mushroom:
      0, 1, 2 = colour,  3 = brightness,  4 = shape (0 = soft ball, 1 = wing)
  A ball is bright in its middle and fades to its rim (a soft halo); a wing
  is a rounded petal of light with brighter veins.
- M_IWB_NightAura: an overlay drawn over the animals at night: a glowing rim
  that breathes slowly (Tint, Glow, Phase set per animal).

Both follow the round world, like everything else on the ground.

    python Tools/ue.py "import iwb_night_life as n; n.install()"
"""
import unreal

import iwb_curved_world as curved

FOLDER = "/Game/WorldBuilder/Night"
GLOW = FOLDER + "/M_IWB_NightGlow"
AURA = FOLDER + "/M_IWB_NightAura"
VERSION = "nightlife-2"

lib = unreal.MaterialEditingLibrary


class _Graph:
    def __init__(self, material):
        self.material = material

    def node(self, cls, **props):
        item = lib.create_material_expression(self.material, cls, 0, 0)
        for key, value in props.items():
            item.set_editor_property(key, value)
        return item

    def link(self, a, b, pin="", out=""):
        lib.connect_material_expressions(a, out, b, pin)
        return b

    def op(self, cls, a, b, a_out="", b_out=""):
        """a OP b; b may be a number."""
        if isinstance(b, (int, float)):
            return self.link(a, self.node(cls, const_b=float(b)), "A", a_out)
        item = self.node(cls)
        self.link(a, item, "A", a_out)
        return self.link(b, item, "B", b_out)

    def mul(self, a, b, a_out="", b_out=""):
        return self.op(unreal.MaterialExpressionMultiply, a, b, a_out, b_out)

    def add(self, a, b, a_out="", b_out=""):
        return self.op(unreal.MaterialExpressionAdd, a, b, a_out, b_out)

    def sub(self, a, b, a_out="", b_out=""):
        return self.op(unreal.MaterialExpressionSubtract, a, b, a_out, b_out)

    def power(self, a, exponent):
        return self.link(a, self.node(unreal.MaterialExpressionPower, const_exponent=float(exponent)), "Base")

    def unary(self, cls, a, out=""):
        return self.link(a, self.node(cls), "", out)

    def saturate(self, a):
        return self.unary(unreal.MaterialExpressionSaturate, a)

    def one_minus(self, a):
        return self.unary(unreal.MaterialExpressionOneMinus, a)

    def lerp(self, a, b, alpha):
        item = self.node(unreal.MaterialExpressionLinearInterpolate)
        self.link(a, item, "A")
        self.link(b, item, "B")
        return self.link(alpha, item, "Alpha")

    def append(self, a, b):
        item = self.node(unreal.MaterialExpressionAppendVector)
        self.link(a, item, "A")
        return self.link(b, item, "B")

    def mask(self, a, r=False, g=False, b=False):
        return self.link(a, self.node(unreal.MaterialExpressionComponentMask, r=r, g=g, b=b, a=False))

    def data(self, index, default=0.0):
        return self.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=index, const_default_value=default)

    def facing(self):
        """1 where the surface faces the camera, 0 at its rim."""
        normal = self.node(unreal.MaterialExpressionVertexNormalWS)
        camera = self.node(unreal.MaterialExpressionCameraVectorWS)
        return self.saturate(self.op(unreal.MaterialExpressionDotProduct, normal, camera))


def _material(path, build, usage):
    material = unreal.load_asset(path)
    if material and unreal.EditorAssetLibrary.get_metadata_tag(material, "IWBNightLife") == VERSION:
        return material
    if not material:
        folder, name = path.rsplit("/", 1)
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, folder, unreal.Material, unreal.MaterialFactoryNew())
    lib.delete_all_material_expressions(material)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    build(_Graph(material))
    for flag in usage:
        material.set_editor_property(flag, True)
    curved.curve_material(material, save=False)
    lib.layout_material_expressions(material)
    lib.recompile_material(material)
    unreal.EditorAssetLibrary.set_metadata_tag(material, "IWBNightLife", VERSION)
    unreal.EditorAssetLibrary.save_loaded_asset(material, False)
    return material


def _build_glow(g):
    g.material.set_editor_property("two_sided", True)
    colour = g.append(g.append(g.data(0, 1.0), g.data(1, 1.0)), g.data(2, 0.6))
    bright = g.data(3, 1.0)
    shape = g.data(4, 0.0)
    # Ball: a hot core and a soft halo.
    face = g.facing()
    ball = g.add(g.power(face, 6.0), g.mul(g.power(face, 1.5), 0.35))
    # Wing: a rounded petal, brighter along a few veins from the body.
    uv = g.node(unreal.MaterialExpressionTextureCoordinate)
    centred = g.mul(g.sub(uv, 0.5), 2.0)
    reach = g.unary(unreal.MaterialExpressionLength, centred)
    petal = g.power(g.saturate(g.one_minus(reach)), 0.55)
    angle = g.node(unreal.MaterialExpressionArctangent2Fast)
    g.link(g.mask(centred, g=True), angle, "Y")
    g.link(g.mask(centred, r=True), angle, "X")
    ribs = g.unary(unreal.MaterialExpressionAbs, g.unary(unreal.MaterialExpressionSine, g.mul(angle, 5.0)))
    veins = g.add(g.mul(g.power(ribs, 12.0), 0.8), 0.6)
    rim = g.mul(g.power(g.saturate(g.mul(reach, 1.15)), 6.0), 1.4)
    wing = g.mul(petal, g.add(veins, rim))
    light = g.lerp(ball, wing, shape)
    lib.connect_material_property(g.mul(g.mul(colour, bright), light), "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)


def _build_aura(g):
    tint = g.node(unreal.MaterialExpressionVectorParameter, parameter_name="Tint",
                  default_value=unreal.LinearColor(0.3, 0.9, 1.0, 1.0))
    glow = g.node(unreal.MaterialExpressionScalarParameter, parameter_name="Glow", default_value=0.0)
    phase = g.node(unreal.MaterialExpressionScalarParameter, parameter_name="Phase", default_value=0.0)
    # A rim of light (fresnel) plus a faint glow over the whole body.
    rim = g.add(g.power(g.one_minus(g.facing()), 2.5), 0.08)
    # Slow waves of light running along the body, like a jellyfish.
    position = g.node(unreal.MaterialExpressionWorldPosition)
    time = g.node(unreal.MaterialExpressionTime)
    flat = g.mask(position, r=True, g=True)
    slant = g.node(unreal.MaterialExpressionConstant2Vector, r=0.7, g=0.7)
    along = g.add(g.mul(g.op(unreal.MaterialExpressionDotProduct, flat, slant), 0.035), g.mul(time, 1.3))
    wave = g.add(g.mul(g.unary(unreal.MaterialExpressionSine, g.add(along, phase)), 0.35), 0.75)
    lib.connect_material_property(g.mul(g.mul(tint, glow), g.mul(rim, wave)), "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)


def install():
    glow = _material(GLOW, _build_glow, ("used_with_instanced_static_meshes",))
    aura = _material(AURA, _build_aura, ("used_with_skeletal_mesh",))
    unreal.log("Night life materials ready: {} {}".format(glow.get_path_name(), aura.get_path_name()))
    return glow, aura
