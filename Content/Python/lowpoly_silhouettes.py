"""The character's silhouettes: one skeleton per body shape, all on Quinn's bones.

Quinn's animations move any of them: the bones keep Quinn's names and
hierarchy, only their places change (shorter legs, a bigger head, a hunched
back).  Unreal plays the clips with each mesh's own bone lengths because the
skeleton's bones are set to "Skeleton" translation retargeting
(UForestCharacterTools::UseMeshProportions).

joints(index) gives the places of the main bones in Unreal component space
(centimetres, Z up, facing +Y), the same numbers for Houdini (which builds the
body around them, lpk_character_v2) and for Unreal (which moves the bones of
each baked piece there, lowpoly_character_v2).  Pure Python: no `unreal` or
`hou` needed.
"""

# Quinn's main bones in its reference pose (SKM_Quinn_Simple): (parent, x, y, z).
QUINN = {
    "root": (None, 0.0, 0.0, 0.0),
    "pelvis": ("root", 0.0, 2.38, 98.69),
    "spine_01": ("pelvis", 0.0, 2.22, 101.16),
    "spine_02": ("spine_01", 0.0, 3.4, 106.01),
    "spine_03": ("spine_02", 0.0, 4.31, 113.58),
    "spine_04": ("spine_03", 0.0, 3.77, 122.41),
    "spine_05": ("spine_04", 0.0, 0.13, 139.53),
    "neck_01": ("spine_05", 0.0, -2.39, 151.18),
    "neck_02": ("neck_01", 0.0, -1.09, 156.88),
    "head": ("neck_02", 0.0, 0.14, 162.5),
    "clavicle_l": ("spine_05", 0.93, -2.09, 145.02),
    "upperarm_l": ("clavicle_l", 16.06, -2.51, 142.84),
    "lowerarm_l": ("upperarm_l", 32.4, -1.76, 121.24),
    "hand_l": ("lowerarm_l", 45.47, 14.37, 105.44),
    "clavicle_r": ("spine_05", -0.93, -2.09, 145.02),
    "upperarm_r": ("clavicle_r", -16.06, -2.51, 142.84),
    "lowerarm_r": ("upperarm_r", -32.4, -1.76, 121.24),
    "hand_r": ("lowerarm_r", -45.47, 14.37, 105.44),
    "thigh_l": ("pelvis", 11.15, 2.65, 95.47),
    "calf_l": ("thigh_l", 13.06, 1.7, 49.77),
    "foot_l": ("calf_l", 14.68, 0.04, 8.13),
    "ball_l": ("foot_l", 16.63, 13.32, 1.17),
    "thigh_r": ("pelvis", -11.15, 2.65, 95.47),
    "calf_r": ("thigh_r", -13.06, 1.7, 49.77),
    "foot_r": ("calf_r", -14.68, 0.04, 8.13),
    "ball_r": ("foot_r", -16.63, 13.32, 1.17),
}

# Parents before children.
ORDER = tuple(QUINN)

# Each silhouette: how long the legs, the torso, the arms and the neck are, how big the
# head is, how wide the body, the shoulders and the hips, a hunch (cm forward, the
# upper back and the head) and a round belly (0..1).  Names in English and French.
SILHOUETTES = (
    # name, French, legs, torso, arms, neck, head, width, shoulders, hips, hunch, belly, eyes
    ("Average", "Moyen", 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 0.0, 0.0, 1.0),
    ("Tall and slim", "Grand et mince", 1.14, 1.1, 1.12, 1.2, 0.95, 0.8, 0.95, 0.88, 0.0, 0.0, 1.0),
    ("Sturdy", "Costaud", 0.94, 1.0, 1.0, 0.75, 1.05, 1.35, 1.22, 1.15, 0.0, 0.55, 0.95),
    ("Grandma", "Grand-mère", 0.78, 0.84, 0.9, 0.7, 1.12, 1.1, 0.9, 1.3, 10.0, 0.5, 1.0),
    ("Child", "Enfant", 0.64, 0.68, 0.7, 0.65, 1.32, 0.85, 0.82, 0.85, 0.0, 0.25, 1.25),
    ("Chibi", "Chibi", 0.42, 0.46, 0.52, 0.45, 2.0, 1.0, 0.85, 0.92, 0.0, 0.35, 1.45),
    ("Tiny chibi", "Hyper chibi", 0.28, 0.32, 0.4, 0.3, 2.9, 1.1, 0.8, 0.95, 0.0, 0.45, 1.6),
)

KEYS = ("legs", "torso", "arms", "neck", "head", "width", "shoulders", "hips", "hunch", "belly", "eyes")


def shape(index):
    """The proportions of a silhouette as a dict (legs, torso, arms...)."""
    row = SILHOUETTES[index]
    return dict(zip(KEYS, row[2:]))


def _add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def _sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def _scale(v, x, y, z):
    return (v[0] * x, v[1] * y, v[2] * z)


def joints(index):
    """{bone: (x, y, z)}: where each main bone of this silhouette is, in Unreal centimetres."""
    s = shape(index)
    q = {bone: (x, y, z) for bone, (_parent, x, y, z) in QUINN.items()}
    out = {"root": (0.0, 0.0, 0.0)}

    def rel(bone, parent, sx, sy, sz):
        return _scale(_sub(q[bone], q[parent]), sx, sy, sz)

    # Legs, from the ground up: the feet stay on the ground, the legs get longer or shorter.
    foot = 0.55 + 0.45 * s["legs"]
    for side, sign in (("l", 1.0), ("r", -1.0)):
        hip_x = q["thigh_" + side][0] * s["hips"]
        ankle = (q["foot_" + side][0] * s["hips"], q["foot_" + side][1], q["foot_" + side][2] * foot)
        out["foot_" + side] = ankle
        out["ball_" + side] = _add(ankle, rel("ball_" + side, "foot_" + side, 1.0, foot, foot))
        knee_drop = q["calf_" + side][2] - q["foot_" + side][2]
        out["calf_" + side] = (q["calf_" + side][0] * s["hips"], q["calf_" + side][1], ankle[2] + knee_drop * s["legs"])
        thigh_drop = q["thigh_" + side][2] - q["calf_" + side][2]
        out["thigh_" + side] = (hip_x, q["thigh_" + side][1], out["calf_" + side][2] + thigh_drop * s["legs"])
    hip_z = out["thigh_l"][2]

    # Pelvis and spine: the torso's length; the hunch pushes the upper back forward.
    out["pelvis"] = (0.0, q["pelvis"][1], hip_z + (q["pelvis"][2] - q["thigh_l"][2]) * s["torso"])
    hunch = {"spine_03": 0.15, "spine_04": 0.45, "spine_05": 0.8, "neck_01": 1.0, "neck_02": 1.1, "head": 1.2}
    previous = "pelvis"
    for bone in ("spine_01", "spine_02", "spine_03", "spine_04", "spine_05"):
        step = rel(bone, previous, 1.0, 1.0, s["torso"])
        out[bone] = _add(out[previous], step)
        previous = bone
    for bone in ("spine_03", "spine_04", "spine_05"):
        out[bone] = _add(out[bone], (0.0, s["hunch"] * hunch[bone], -s["hunch"] * 0.15 * hunch[bone]))
    # The neck, and the head carried a little low when hunched.
    previous = "spine_05"
    for bone in ("neck_01", "neck_02", "head"):
        step = rel(bone, "spine_05" if bone == "neck_01" else ("neck_01" if bone == "neck_02" else "neck_02"), 1.0, 1.0, s["neck"])
        out[bone] = _add(out[previous], step)
        out[bone] = _add(out[bone], (0.0, s["hunch"] * (hunch[bone] - hunch[previous] if previous in hunch else 0.0), -s["hunch"] * 0.2))
        previous = bone

    # Shoulders and arms.
    for side in ("l", "r"):
        out["clavicle_" + side] = _add(out["spine_05"], rel("clavicle_" + side, "spine_05", s["shoulders"], 1.0, s["torso"]))
        out["upperarm_" + side] = _add(out["clavicle_" + side], rel("upperarm_" + side, "clavicle_" + side, s["shoulders"] * s["width"] ** 0.3, 1.0, 1.0))
        out["lowerarm_" + side] = _add(out["upperarm_" + side], rel("lowerarm_" + side, "upperarm_" + side, s["arms"], s["arms"], s["arms"]))
        out["hand_" + side] = _add(out["lowerarm_" + side], rel("hand_" + side, "lowerarm_" + side, s["arms"], s["arms"], s["arms"]))
    return out


def height(index):
    """The top of the head, roughly (cm): for cameras and the creator."""
    j = joints(index)
    return j["head"][2] + 24.0 * shape(index)["head"]


if __name__ == "__main__":
    for i, row in enumerate(SILHOUETTES):
        j = joints(i)
        print(row[0], "pelvis %.0f" % j["pelvis"][2], "head %.0f" % j["head"][2], "top %.0f" % height(i))
