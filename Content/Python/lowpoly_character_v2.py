"""Low-Poly Character v2: silhouettes, soft bodies, clothes that never poke through.

Houdini's lpk_character_v2 HDA (Low-Poly-Nature-Kit/scripts/build_character_v2.py)
builds every piece of the character creator for one silhouette in a single cook:
the body (one soft skin, its joints bending smoothly), the haircuts, the beards,
the tops, the bottoms, the shoes, the hats and the extras.  Clothes are shells
around the body with the same bone weights, so they bend with it.  Every face
says which piece it belongs to and how it is painted (kept, skin, chosen colour).

Here each piece becomes a Skeletal Mesh on Quinn's skeleton, with the bones
moved to the silhouette's places (lowpoly_silhouettes.joints): the game puts them
together on the player (ForestLook.cpp) and Quinn's animations move them.

    python Tools/ue.py "import lowpoly_character_v2 as c; c.bake_all()"          # everything
    python Tools/ue.py "import lowpoly_character_v2 as c; c.bake_silhouette(5)"   # the chibi
"""
import json
import math
import os

import unreal

import iwb_river
import lowpoly_character as character
import lowpoly_character_parts as parts
import lowpoly_silhouettes as silhouettes

FOLDER = "/Game/LowPolyStudio/CharacterV2"
HOLDERS = FOLDER + "/Skeletons"
KIT = character.KIT
QUINN_MESH = character.QUINN_MESH

# How each face is painted (the vertex alpha, read by M_LPS_CharacterTint).
PAINT_ALPHA = {0: 0.0, 1: 0.5, 2: 1.0}


# --- The silhouette's bones ------------------------------------------------------

def holder(index, force=False):
    """A copy of Quinn whose bones sit where silhouette `index` has them (its pieces copy these bones)."""
    path = "%s/SKM_LPC2_Skeleton_s%d" % (HOLDERS, index)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        if not force:
            return unreal.load_asset(path)
        unreal.EditorAssetLibrary.delete_asset(path)
    unreal.EditorAssetLibrary.duplicate_asset(QUINN_MESH, path)
    mesh = unreal.load_asset(path)
    modifier = unreal.SkeletonModifier()
    modifier.set_skeletal_mesh(mesh)
    places = silhouettes.joints(index)
    for bone in silhouettes.ORDER:
        parent = silhouettes.QUINN[bone][0]
        if parent is None:
            continue
        parent_global = modifier.get_bone_transform(parent, True)
        local = modifier.get_bone_transform(bone, False)
        local.translation = parent_global.inverse_transform_location(unreal.Vector(*places[bone]))
        # The children follow (fingers, twist bones); the main ones are set in their turn.
        modifier.set_bone_transform(bone, local, True)
    if not modifier.commit_skeleton_to_skeletal_mesh():
        raise RuntimeError("could not move the bones of silhouette %d" % index)
    unreal.EditorAssetLibrary.save_loaded_asset(mesh, False)
    return mesh


def _bone_mesh(index):
    """A dynamic mesh carrying only the silhouette's bones (to copy them into each piece)."""
    mesh = unreal.DynamicMesh()
    options = unreal.GeometryScriptCopyMeshFromAssetOptions()
    request = unreal.GeometryScriptMeshReadLOD()
    mesh, _outcome = unreal.GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh(holder(index), mesh, options, request)
    return mesh


# --- One piece -------------------------------------------------------------------

def bake_piece(triangles, path, index, bones_mesh=None, physics=False):
    """
    triangles: [((x, y, z), (nx, ny, nz), (r, g, b, a), ((bone, weight), ...)) * 3, ...] in Unreal centimetres.
    Saved as a Skeletal Mesh on Quinn's skeleton with silhouette `index`'s bone places.
    """
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    if not triangles:
        return None
    vertices, normals, colors, uvs, tris = [], [], [], [], []
    for triangle in triangles:
        base = len(vertices)
        for position, normal, rgba, _weights in triangle:
            vertices.append(unreal.Vector(*position))
            normals.append(unreal.Vector(*normal))
            colors.append(unreal.LinearColor(*rgba))
            uvs.append(unreal.Vector2D(position[0] / 200.0, position[2] / 200.0))
        tris.append(unreal.IntVector(base, base + 1, base + 2))
    buffers = unreal.GeometryScriptSimpleMeshBuffers()
    for key, values in (("vertices", vertices), ("normals", normals), ("vertex_colors", colors), ("uv0", uvs), ("triangles", tris)):
        buffers.set_editor_property(key, values)
    mesh = unreal.DynamicMesh()
    mesh.append_buffers_to_mesh(buffers)

    lib = unreal.GeometryScript_BoneWeights
    lib.copy_bones_from_mesh(bones_mesh or _bone_mesh(index), mesh)
    lib.mesh_create_bone_weights(mesh)
    index_of = {}
    vertex = 0
    for triangle in triangles:
        for _position, _normal, _rgba, weights in triangle:
            entries = []
            for bone, weight in weights:
                if bone not in index_of:
                    _m, valid, bone_index = lib.get_bone_index(mesh, bone)
                    if not valid:
                        raise RuntimeError("Quinn has no bone named " + bone)
                    index_of[bone] = bone_index
                entry = unreal.GeometryScriptBoneWeight()
                entry.set_editor_property("bone_index", index_of[bone])
                entry.set_editor_property("weight", weight)
                entries.append(entry)
            lib.set_vertex_bone_weights(mesh, vertex, entries)
            vertex += 1

    quinn = unreal.load_asset(QUINN_MESH)
    options = unreal.GeometryScriptCreateNewSkeletalMeshAssetOptions()
    options.set_editor_property("enable_recompute_normals", False)
    options.set_editor_property("use_mesh_bone_proportions", True)
    options.set_editor_property("materials", {"Kit": parts.tint_material()})
    asset, _outcome = unreal.GeometryScript_NewAssetUtils.create_new_skeletal_mesh_asset_from_mesh(
        mesh, quinn.get_editor_property("skeleton"), path, options)
    if not asset:
        raise RuntimeError("Unreal could not create " + path)
    if physics:
        asset.set_editor_property("physics_asset", quinn.get_editor_property("physics_asset"))
    unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
    return asset


# --- A quick check of the bones, without Houdini ----------------------------------------

def _box_between(a, b, radius, bone, color):
    """Triangles of a square tube from a to b, all on `bone` (for test_sticks)."""
    ax = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
    length = math.sqrt(sum(c * c for c in ax)) or 1.0
    d = tuple(c / length for c in ax)
    ref = (0.0, 0.0, 1.0) if abs(d[2]) < 0.9 else (1.0, 0.0, 0.0)
    u = (d[1] * ref[2] - d[2] * ref[1], d[2] * ref[0] - d[0] * ref[2], d[0] * ref[1] - d[1] * ref[0])
    ul = math.sqrt(sum(c * c for c in u)) or 1.0
    u = tuple(c / ul for c in u)
    v = (d[1] * u[2] - d[2] * u[1], d[2] * u[0] - d[0] * u[2], d[0] * u[1] - d[1] * u[0])
    corners = []
    for end in (a, b):
        for su, sv in ((1, 1), (-1, 1), (-1, -1), (1, -1)):
            corners.append(tuple(end[i] + radius * (su * u[i] + sv * v[i]) for i in range(3)))
    quads = ((0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (3, 2, 1, 0), (4, 5, 6, 7))
    weights = ((bone, 1.0),)
    triangles = []
    for quad in quads:
        p = [corners[i] for i in quad]
        n = _normal(p[0], p[1], p[2])
        for tri in ((p[0], p[1], p[2]), (p[0], p[2], p[3])):
            triangles.append(tuple((pt, n, color, weights) for pt in tri))
    return triangles


def _normal(a, b, c):
    ab = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
    ac = (c[0] - a[0], c[1] - a[1], c[2] - a[2])
    n = (ab[1] * ac[2] - ab[2] * ac[1], ab[2] * ac[0] - ab[0] * ac[2], ab[0] * ac[1] - ab[1] * ac[0])
    length = math.sqrt(sum(x * x for x in n)) or 1.0
    return tuple(x / length for x in n)


def test_sticks(index):
    """A stick figure on silhouette `index` (one box per bone): checks the bones and the animations."""
    places = silhouettes.joints(index)
    triangles = []
    for bone in silhouettes.ORDER:
        parent = silhouettes.QUINN[bone][0]
        if parent in (None, "root"):
            continue
        triangles += _box_between(places[parent], places[bone], 4.0, parent, (1.0, 1.0, 1.0, 0.5))
    head = places["head"]
    triangles += _box_between(head, (head[0], head[1], head[2] + 25.0 * silhouettes.shape(index)["head"]),
                              11.0 * silhouettes.shape(index)["head"], "head", (1.0, 1.0, 1.0, 0.5))
    return bake_piece(triangles, "%s/Test/SKM_LPC2_Sticks_s%d" % (FOLDER, index), index, physics=True)


# --- Houdini: every piece of a silhouette in one cook ------------------------------------

COOK = """
import json
hou.hda.installFile(KIT + "/hda/lpk_character_v2.hda")
old = hou.node("/obj/lpc2_cook")
if old:
    old.destroy()
work = hou.node("/obj").createNode("geo", "lpc2_cook")
person = work.createNode("lpk_character_v2", "person")
person.parm("silhouette").set(SILHOUETTE)
person.parm("all_pieces").set(1)
person.parm("detail").set(DETAIL)
geo = person.geometry()
used = {}
points = []
weights = []
prims = []
for prim in geo.prims():
    corners = []
    normals = []
    for vertex in prim.vertices():
        point = vertex.point()
        index = used.get(point.number())
        if index is None:
            index = len(points)
            used[point.number()] = index
            points.append([round(c, 5) for c in point.position()])
            weights.append([point.attribValue("bone_a"), point.attribValue("bone_b"), round(point.attribValue("wb"), 4)])
        corners.append(index)
        normals.append([round(c, 4) for c in vertex.attribValue("N")])
    prims.append([prim.attribValue("piece"), prim.attribValue("paint"), round(prim.attribValue("shade"), 3),
                  [round(c, 4) for c in prim.attribValue("Cd")], corners, normals])
work.destroy()
print(json.dumps({"points": points, "weights": weights, "prims": prims}))
"""


def cook(index, detail=1):
    """Every piece of silhouette `index`, as Houdini made them (metres, Y up)."""
    code = COOK.replace("KIT", repr(KIT)).replace("SILHOUETTE", str(int(index))).replace("DETAIL", str(int(detail)))
    return json.loads(iwb_river._houdini(code, timeout=900.0).strip().splitlines()[-1])


def _to_unreal(v, scale=100.0):
    """Houdini (m, Y up, facing +Z) to Unreal (cm, Z up, facing +Y)."""
    return (v[0] * scale, v[2] * scale, v[1] * scale)


def pieces(index, detail=1):
    """{piece name: triangles for bake_piece} for silhouette `index`."""
    data = cook(index, detail)
    points = [_to_unreal(p) for p in data["points"]]
    weights = []
    for bone_a, bone_b, w in data["weights"]:
        if w > 0.001 and bone_b and bone_b != bone_a:
            weights.append(((bone_a, 1.0 - w), (bone_b, w)))
        else:
            weights.append(((bone_a, 1.0),))
    out = {}
    for piece, paint, shade, color, corners, normals in data["prims"]:
        if len(corners) < 3:
            continue
        if paint == 0:
            rgba = (color[0], color[1], color[2], 0.0)
        else:
            rgba = (shade, shade, shade, PAINT_ALPHA[paint])
        unormals = [_to_unreal(n, 1.0) for n in normals]
        triangles = out.setdefault(piece, [])
        for i in range(1, len(corners) - 1):
            ids = [0, i, i + 1]
            a, b, c = (points[corners[k]] for k in ids)
            cross = ((b[1] - a[1]) * (c[2] - a[2]) - (b[2] - a[2]) * (c[1] - a[1]),
                     (b[2] - a[2]) * (c[0] - a[0]) - (b[0] - a[0]) * (c[2] - a[2]),
                     (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]))
            n = tuple(sum(unormals[k][j] for k in ids) for j in range(3))
            # Unreal is left-handed: a face is seen from the side its corners turn away from.
            if cross[0] * n[0] + cross[1] * n[1] + cross[2] * n[2] > 0.0:
                ids = [0, i + 1, i]
            triangles.append(tuple((points[corners[k]], unormals[k], rgba, weights[corners[k]]) for k in ids))
    return out


def asset_name(piece, index):
    """body -> SKM_LPC2_Body_s3, hair_2 -> SKM_LPC2_Hair_2_s3 (the names ForestLook.cpp loads)."""
    parts_ = piece.split("_")
    kind = parts_[0].capitalize()
    return "SKM_LPC2_%s_s%d" % ("_".join([kind] + parts_[1:]), index)


def bake_silhouette(index, only=None, detail=1):
    """Every piece of silhouette `index` (about 32 meshes); only=['body', 'hair_0'] for a few."""
    holder(index, force=True)
    bones = _bone_mesh(index)
    made = 0
    for piece, triangles in sorted(pieces(index, detail).items()):
        if only and piece not in only:
            continue
        bake_piece(triangles, "%s/%s" % (FOLDER, asset_name(piece, index)), index, bones_mesh=bones, physics=piece == "body")
        made += 1
    unreal.log("Character v2: silhouette %d (%s), %d pieces" % (index, silhouettes.SILHOUETTES[index][0], made))
    return made


def bake_all(detail=1):
    """Every silhouette (7 x 32 meshes; a few minutes each)."""
    skeleton = unreal.load_asset(QUINN_MESH).get_editor_property("skeleton")
    unreal.ForestCharacterTools.use_mesh_proportions(skeleton)
    unreal.EditorAssetLibrary.save_loaded_asset(skeleton, False)
    return sum(bake_silhouette(index, detail=detail) for index in range(len(silhouettes.SILHOUETTES)))
