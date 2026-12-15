"""Quaternius' Universal Animation Library (CC0) on the Wanderers.

1. import_pack(): the glTF (root motion off) into /Game/WorldBuilder/Animation/UAL: its own skeleton,
   mannequin and 43 animations.
2. retarget(): an IK Rig for it and for Quinn, a retargeter, and every clip copied onto
   Quinn's skeleton (which all the Wanderers share) into /Game/WorldBuilder/Animation/UAL/OnQuinn.
3. straighten(): upright copies of the walk, jog and sprint (the pack runs bent like a sprinter)
   in /Game/WorldBuilder/Animation/UAL/Upright.
4. use_in_blend_space(): the idle, walk, jog and sprint in BS_Wanderer, played by ABP_Wanderer
   (copies of the template's blend space and ABP_Unarmed).
5. use_in_anim_blueprint(): ABP_Wanderer plays BS_Wanderer and the pack's idle, its foot IK rig off.

    python Tools/ue.py "import iwb_ual as u; u.import_pack(); u.retarget(); [u.straighten(c) for c in u.STAND_TALL]; u.use_in_blend_space(); u.use_in_anim_blueprint()"
"""
import math
import os

import unreal

PACK = os.path.expanduser("~/Documents/Quaternius/UAL/Universal Animation Library[Standard]/Unreal-Godot/UAL1_Standard.glb")
# In the project (/Game/Characters is mounted from the engine's templates: nothing goes there).
FOLDER = "/Game/WorldBuilder/Animation/UAL"
ON_QUINN = FOLDER + "/OnQuinn"
QUINN_MESH = "/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple"


def import_pack():
    task = unreal.AssetImportTask()
    task.filename = PACK
    task.destination_path = FOLDER
    task.automated = True
    task.replace_existing = True
    task.save = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    paths = list(task.imported_object_paths)
    unreal.log("UAL: %d assets imported" % len(paths))
    return paths


def assets(cls):
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    found = registry.get_assets_by_path(FOLDER, recursive=False)
    return [a.get_asset() for a in found if a.asset_class_path.asset_name == cls]


def _fresh(name, folder, cls, factory):
    path = "%s/%s" % (folder, name)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, cls, factory)


def _rig(name, mesh):
    rig = _fresh(name, FOLDER, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    controller = unreal.IKRigController.get_controller(rig)
    controller.set_skeletal_mesh(mesh)
    matched = controller.apply_auto_generated_retarget_definition()
    controller.apply_auto_fbik()
    unreal.log("UAL: IK Rig %s (known template: %s), %d chains" % (name, matched, len(controller.get_retarget_chains())))
    unreal.EditorAssetLibrary.save_loaded_asset(rig, False)
    return rig


def source_mesh():
    return unreal.load_asset(FOLDER + "/UAL1_Standard/SkeletalMeshes/UAL1_Standard")


def clips():
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    found = registry.get_assets_by_path(FOLDER + "/UAL1_Standard/SkeletalMeshes", recursive=False)
    return [a for a in found if a.asset_class_path.asset_name == "AnimSequence"]


def retarget():
    """Every clip onto Quinn's skeleton, named UAL_<clip> in /Game/Characters/UAL/OnQuinn."""
    source, target = source_mesh(), unreal.load_asset(QUINN_MESH)
    source_rig = _rig("IK_UAL", source)
    target_rig = _rig("IK_Quinn_UAL", target)
    retargeter = _fresh("RTG_UAL_to_Quinn", FOLDER, unreal.IKRetargeter, unreal.IKRetargetFactory())
    controller = unreal.IKRetargeterController.get_controller(retargeter)
    controller.set_ik_rig(unreal.RetargetSourceOrTarget.SOURCE, source_rig)
    controller.set_ik_rig(unreal.RetargetSourceOrTarget.TARGET, target_rig)
    controller.add_default_ops()
    controller.assign_ik_rig_to_all_ops(unreal.RetargetSourceOrTarget.TARGET, target_rig)
    controller.auto_map_chains(unreal.AutoMapChainType.FUZZY, True)
    # The pack stands in a T pose, Quinn in an A pose: line the chains up before copying.
    controller.auto_align_all_bones(unreal.RetargetSourceOrTarget.TARGET)
    unreal.EditorAssetLibrary.save_loaded_asset(retargeter, False)
    sequences = clips()
    made = unreal.IKRetargetBatchOperation.duplicate_and_retarget(
        sequences, source, target, retargeter, search="UAL1_Standard", replace="UAL_",
        target_path=ON_QUINN, include_referenced_assets=False, overwrite_existing_files=True)
    for asset in made:
        unreal.EditorAssetLibrary.save_asset(str(asset.package_name), False)
    unreal.log("UAL: %d clips retargeted onto Quinn" % len(made))
    return len(made)


SPINE = ("spine_01", "spine_02", "spine_03", "spine_04", "spine_05")
UPRIGHT = FOLDER + "/Upright"
# The pack runs bent like a sprinter: on a Wanderer the back leans 33 deg forward in the jog,
# 46 in the sprint, 10 standing. A forest wanderer stands taller: how far forward each clip's
# back still leans once straightened, as seen on a Wanderer.
STAND_TALL = {"Walk_Loop": 12.0, "Jog_Fwd_Loop": 16.0, "Sprint_Loop": 22.0}
# The Wanderers' spine bones sit differently from Quinn's (7 deg more lean for the same clip):
# measure on one of them (all the silhouettes agree within a degree).
WANDERER = "/Game/LowPolyStudio/CharacterV2/SKM_LPC2_Body_s7"


def _lean(anim, keys):
    """The back's mean forward lean over the clip on a Wanderer (degrees, pelvis to neck, from the side)."""
    X = unreal.AnimPoseExtensions
    options = unreal.AnimPoseEvaluationOptions()
    options.set_editor_property("optional_skeletal_mesh", unreal.load_asset(WANDERER))
    total = 0.0
    for frame in range(keys):
        pose = X.get_anim_pose_at_frame(anim, frame, options)
        a = X.get_bone_pose(pose, "pelvis", unreal.AnimPoseSpaces.WORLD).translation
        b = X.get_bone_pose(pose, "neck_01", unreal.AnimPoseSpaces.WORLD).translation
        # The skeleton faces +Y in its own space: forward is +Y, up +Z.
        total += math.degrees(math.atan2(b.y - a.y, b.z - a.z))
    return total / keys


def _unbend(source, anim, keys, degrees):
    """anim = source with the back raised by `degrees` around the side axis (+X): the spine's
    five bones each take a fifth, so the back unbends evenly and the legs keep their step."""
    turn = unreal.Quat()
    turn.set_from_euler(unreal.Vector(-degrees, 0.0, 0.0))
    chain = ("pelvis",) + SPINE
    tracks = {bone: ([], [], []) for bone in SPINE}
    for frame in range(keys):
        local = unreal.AnimationLibrary.get_bone_poses_for_frame(source, list(chain), frame, False)
        parent_old = parent_new = None
        for index, bone in enumerate(chain):
            rotation = local[index].rotation
            world_old = rotation if parent_old is None else parent_old.multiply(rotation)
            if index == 0:
                world_new = world_old
            else:
                part = unreal.Quat.slerp_quat(unreal.Quat(), turn, index / len(SPINE))
                world_new = part.multiply(world_old)
                positions, rotations, scales = tracks[bone]
                positions.append(local[index].translation)
                rotations.append(parent_new.inversed().multiply(world_new).normalized())
                scales.append(local[index].scale3d)
            parent_old, parent_new = world_old, world_new
    controller = anim.get_editor_property("controller")
    for bone, (positions, rotations, scales) in tracks.items():
        controller.set_bone_track_keys(bone, positions, rotations, scales)


def straighten(clip, lean=None):
    """UAL_<clip>_Upright in UPRIGHT: UAL_<clip> with the back raised to `lean` degrees (STAND_TALL)."""
    lean = STAND_TALL[clip] if lean is None else lean
    source = unreal.load_asset("%s/UAL_%s" % (ON_QUINN, clip))
    path = "%s/UAL_%s_Upright" % (UPRIGHT, clip)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    anim = unreal.EditorAssetLibrary.duplicate_asset(source.get_path_name(), path)
    keys = anim.get_editor_property("data_model_interface").get_number_of_keys()
    now = _lean(source, keys)
    # The bones don't add up exactly: a second pass scales the turn by what the first one achieved.
    turn = now - lean
    _unbend(source, anim, keys, turn)
    after = _lean(anim, keys)
    if abs(now - after) > 0.5:
        turn *= (now - lean) / (now - after)
        _unbend(source, anim, keys, turn)
        after = _lean(anim, keys)
    unreal.EditorAssetLibrary.save_loaded_asset(anim, False)
    unreal.log("UAL: %s back %.1f -> %.1f deg on a Wanderer" % (clip, now, after))
    return anim


TEMPLATE_BLEND_SPACE = "/Game/Characters/Mannequins/Anims/Unarmed/BS_Idle_Walk_Run"
BLEND_SPACE = "/Game/WorldBuilder/Animation/BS_Wanderer"
# The pack's own paces (measured from its root motion file, cm/s): the game walks at 460
# (mostly the jog) and runs at 820 (the sprint).
# (On the blend space grid, every 25 cm/s: the jog's 536 becomes 525.)
PACES = (("Idle_Loop", 0.0), ("Walk_Loop", 100.0), ("Jog_Fwd_Loop", 525.0), ("Sprint_Loop", 825.0))


def _clip_path(clip):
    """The straightened copy when there is one (straighten())."""
    if clip in STAND_TALL:
        return "%s/UAL_%s_Upright" % (UPRIGHT, clip)
    return "%s/UAL_%s" % (ON_QUINN, clip)


def use_in_blend_space():
    """BS_Wanderer (a copy of the template's BS_Idle_Walk_Run): the pack's idle, walk, jog and sprint."""
    if not unreal.EditorAssetLibrary.does_asset_exist(BLEND_SPACE):
        unreal.EditorAssetLibrary.duplicate_asset(TEMPLATE_BLEND_SPACE, BLEND_SPACE)
    space = unreal.load_asset(BLEND_SPACE)
    axes = space.get_editor_property("blend_parameters")
    speed = axes[1]
    speed.set_editor_property("max", 825.0)
    speed.set_editor_property("grid_num", 33)
    space.set_editor_property("blend_parameters", axes)
    animations, values = [], []
    # The character always faces where it goes: every direction plays the forward clips.
    for direction in range(-180, 181, 45):
        for clip, pace in PACES:
            animations.append(unreal.load_asset(_clip_path(clip)))
            values.append(unreal.Vector(direction, pace, 0.0))
    # In C++: it rebuilds the blend space's triangulation (Python alone leaves the old one).
    made = unreal.ForestCharacterTools.set_blend_space_samples(space, animations, values)
    unreal.EditorAssetLibrary.save_loaded_asset(space, False)
    unreal.log("UAL: blend space now %d samples" % made)
    return made


ANIM_BLUEPRINT = "/Game/WorldBuilder/Animation/ABP_Wanderer"
# ABP_Wanderer's states (from the template's ABP_Unarmed) that play the pack's clips. The jump keeps
# Quinn's: the pack's takes a 1.3 s run-up and lands in a deep crouch, too slow for the game's jump.
STATE_CLIPS = {"Idle": "Idle_Loop"}


def use_in_anim_blueprint():
    """ABP_Wanderer: the blend space for walk / run, the pack's idle (STATE_CLIPS),
    the template's foot IK rig off (it pulled the Wanderers' shorter legs)."""
    abp = unreal.load_asset(ANIM_BLUEPRINT)
    space = unreal.load_asset(BLEND_SPACE)
    package = abp.get_outermost()
    for node in unreal.ObjectIterator(unreal.AnimGraphNode_Base):
        if node.get_outermost() != package:
            continue
        kind = node.get_class().get_name()
        if kind not in ("AnimGraphNode_BlendSpacePlayer", "AnimGraphNode_SequencePlayer", "AnimGraphNode_ControlRig"):
            continue
        inner = node.get_editor_property("node")
        if kind == "AnimGraphNode_BlendSpacePlayer":
            inner.set_editor_property("blend_space", space)
        elif kind == "AnimGraphNode_SequencePlayer" and node.get_outer().get_name() in STATE_CLIPS:
            clip = STATE_CLIPS[node.get_outer().get_name()]
            inner.set_editor_property("sequence", unreal.load_asset("%s/UAL_%s" % (ON_QUINN, clip)))
        elif kind == "AnimGraphNode_ControlRig":
            inner.set_editor_property("alpha", 0.0)
        else:
            continue
        node.set_editor_property("node", inner)
    unreal.BlueprintEditorLibrary.compile_blueprint(abp)
    unreal.EditorAssetLibrary.save_loaded_asset(abp, False)
    unreal.log("UAL: %s uses the pack's idle and paces" % abp.get_name())
