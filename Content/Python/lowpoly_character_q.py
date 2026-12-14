"""Characters v3, the "Wanderers": low-poly Quaternius characters with floating hands and hair.

Low-Poly-Nature-Kit/scripts/build_character_q.py (Houdini) writes every piece of a base
(0 = woman, 1 = man) to captures/character_q_<base>.json: triangles in Unreal
centimetres, painted (keep / skin / chosen colour), with Quinn's bone names, already
in Quinn's A pose.  Here each piece becomes a Skeletal Mesh on Quinn's skeleton, its
bones moved to the base's own places (like the silhouettes of lowpoly_character_v2),
named for silhouette 7 (woman) and 8 (man): SKM_LPC2_Body_s7, SKM_LPC2_Hair_3_s7...
so the character creator (ForestLook.cpp) wears them like the other bodies.

    python Tools/ue.py "import lowpoly_character_q as q; q.bake_all()"
"""
import json

import unreal

import lowpoly_character as character
import lowpoly_character_v2 as v2

KIT = character.KIT
FOLDER = v2.FOLDER
HOLDERS = v2.HOLDERS
QUINN_MESH = character.QUINN_MESH
FIRST_SILHOUETTE = 7          # base b, shape s -> silhouette 7 + 5 b + s
SHAPES = 5                    # Wanderer, Pear, Pebble, Twig, Bear (build_character_q.SHAPES)


def silhouette(base, shape):
    return FIRST_SILHOUETTE + base * SHAPES + shape


def data(base, shape=0):
    with open("%s/captures/character_q_%d_%d.json" % (KIT, base, shape), encoding="utf-8") as handle:
        return json.load(handle)


def holder(base, joints, shape=0):
    """A copy of Quinn whose bones sit where this base (in this silhouette) has them."""
    index = silhouette(base, shape)
    path = "%s/SKM_LPC2_Skeleton_s%d" % (HOLDERS, index)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    unreal.EditorAssetLibrary.duplicate_asset(QUINN_MESH, path)
    mesh = unreal.load_asset(path)
    modifier = unreal.SkeletonModifier()
    modifier.set_skeletal_mesh(mesh)
    # Parents before children: the main bones in Quinn's order, then the fingers.
    order = [b for b in v2.silhouettes.ORDER if b in joints]
    for side in ("l", "r"):
        for finger in ("thumb", "index", "middle", "ring", "pinky"):
            for step in ("01", "02", "03"):
                bone = "%s_%s_%s" % (finger, step, side)
                if bone in joints:
                    order.append(bone)
    for bone in order:
        parent = modifier.get_parent_name(bone)
        if not parent or str(parent) == "None":
            continue
        parent_global = modifier.get_bone_transform(parent, True)
        local = modifier.get_bone_transform(bone, False)
        local.translation = parent_global.inverse_transform_location(unreal.Vector(*joints[bone]))
        modifier.set_bone_transform(bone, local, True)
    if not modifier.commit_skeleton_to_skeletal_mesh():
        # Also False when the bones already sit there ("No modification needed").
        unreal.log_warning("Characters v3: the bones of base %d were not changed" % base)
    unreal.EditorAssetLibrary.save_loaded_asset(mesh, False)
    return mesh


def bake_base(base, shape=0, only=None):
    found = data(base, shape)
    index = silhouette(base, shape)
    mesh = holder(base, found["joints"], shape)
    bones = unreal.DynamicMesh()
    bones, _outcome = unreal.GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh(
        mesh, bones, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())
    made = 0
    for piece, triangles in sorted(found["pieces"].items()):
        if only and piece not in only:
            continue
        corners = [tuple((tuple(p), tuple(n), tuple(c), tuple((b, w) for b, w in weights)) for p, n, c, weights in triangle)
                   for triangle in triangles]
        v2.bake_piece(corners, "%s/%s" % (FOLDER, v2.asset_name(piece, index)), index, bones_mesh=bones, physics=piece == "body")
        made += 1
    unreal.log("Characters v3: base %d -> silhouette %d, %d pieces" % (base, index, made))
    return made


def bake_all():
    skeleton = unreal.load_asset(QUINN_MESH).get_editor_property("skeleton")
    unreal.ForestCharacterTools.use_mesh_proportions(skeleton)
    unreal.EditorAssetLibrary.save_loaded_asset(skeleton, False)
    return sum(bake_base(base, shape) for base in (0, 1) for shape in range(SHAPES))
