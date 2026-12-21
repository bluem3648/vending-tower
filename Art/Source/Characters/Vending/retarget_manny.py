"""Retarget a UE5 Mannequin (Manny) clip onto the Vending (Meshy) rig and save the action in a .blend.

Run headless:
  blender --background --factory-startup --python retarget_manny.py -- <manny_clip.fbx> <meshy_rig.fbx> <out.blend> <ActionName>

The Meshy rig rests in a T-pose, Manny in its own reference pose. Each target bone is first swung so its rest
direction matches the source bone's rest direction, then follows the source bone's rotation from its rest.
Hips also move, scaled by the hip height ratio. build_vending.py picks the action up like a Meshy clip.
"""
import sys
import bpy
from mathutils import Matrix, Vector

argv = sys.argv[sys.argv.index("--") + 1:]
SRC_FBX, RIG_FBX, OUT_BLEND, ACTION_NAME = argv[:4]

MAP = {
    "Hips": "pelvis",
    "Spine02": "spine_02", "Spine01": "spine_03", "Spine": "spine_05",
    "neck": "neck_01", "Head": "head",
    "LeftShoulder": "clavicle_l", "LeftArm": "upperarm_l", "LeftForeArm": "lowerarm_l", "LeftHand": "hand_l",
    "RightShoulder": "clavicle_r", "RightArm": "upperarm_r", "RightForeArm": "lowerarm_r", "RightHand": "hand_r",
    "LeftUpLeg": "thigh_l", "LeftLeg": "calf_l", "LeftFoot": "foot_l", "LeftToeBase": "ball_l",
    "RightUpLeg": "thigh_r", "RightLeg": "calf_r", "RightFoot": "foot_r", "RightToeBase": "ball_r",
}


def log(*a):
    print("[RT]", *a, flush=True)


bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene

before = set(bpy.data.objects)
bpy.ops.import_scene.fbx(filepath=RIG_FBX)
tgt = [o for o in set(bpy.data.objects) - before if o.type == "ARMATURE"][0]
for a in list(bpy.data.actions):
    bpy.data.actions.remove(a)
tgt.animation_data_clear()

before = set(bpy.data.objects)
bpy.ops.import_scene.fbx(filepath=SRC_FBX)
src = [o for o in set(bpy.data.objects) - before if o.type == "ARMATURE"][0]
src_act = src.animation_data.action
f0, f1 = (int(round(x)) for x in src_act.frame_range)
log("source", src.name, src_act.name, f0, f1)


def rot3(m):
    q = m.to_3x3().normalized().to_quaternion()
    q.normalize()
    return q


def world_rest(arm, name):
    return arm.matrix_world @ arm.data.bones[name].matrix_local


def world_pose(arm, name):
    return arm.matrix_world @ arm.pose.bones[name].matrix


# facing: both rigs' left hip should point the same way
def side(arm, l, r):
    v = world_rest(arm, l).translation - world_rest(arm, r).translation
    v.z = 0
    return v.normalized()


yaw = side(src, "thigh_l", "thigh_r").rotation_difference(side(tgt, "LeftUpLeg", "RightUpLeg"))
Y = yaw.to_matrix().to_4x4()
log("facing correction (deg)", round(yaw.angle * 57.2958, 1))

order = [b.name for b in tgt.data.bones if b.name in MAP]   # bones are listed parents first

# Bone directions from joint to joint: Manny's bone axes don't run along the bones after FBX import.
NEXT = {
    "Hips": "Spine02", "Spine02": "Spine01", "Spine01": "Spine", "Spine": "neck", "neck": "Head",
    "LeftShoulder": "LeftArm", "LeftArm": "LeftForeArm", "LeftForeArm": "LeftHand",
    "RightShoulder": "RightArm", "RightArm": "RightForeArm", "RightForeArm": "RightHand",
    "LeftUpLeg": "LeftLeg", "LeftLeg": "LeftFoot", "LeftFoot": "LeftToeBase",
    "RightUpLeg": "RightLeg", "RightLeg": "RightFoot", "RightFoot": "RightToeBase",
}


def joint(arm, name, y=None):
    m = world_rest(arm, name)
    return (y @ m).translation if y else m.translation


corr = {}
for t in order:
    if t in NEXT:
        n = NEXT[t]
        sd = joint(src, MAP[n], Y) - joint(src, MAP[t], Y)
        td = joint(tgt, n) - joint(tgt, t)
        corr[t] = td.normalized().rotation_difference(sd.normalized())   # swing target rest onto source rest
    else:
        parent = tgt.data.bones[t].parent
        corr[t] = corr.get(parent.name) if parent else None
        if corr[t] is None:
            corr[t] = Vector((0, 0, 1)).rotation_difference(Vector((0, 0, 1)))

src_hip_rest = (Y @ world_rest(src, "pelvis")).translation
tgt_hip_rest = world_rest(tgt, "Hips").translation
scale = tgt_hip_rest.z / max(src_hip_rest.z, 1e-4)
log("hip scale", round(scale, 3))

act = bpy.data.actions.new(ACTION_NAME)
tgt.animation_data_create()
tgt.animation_data.action = act
for pb in tgt.pose.bones:
    pb.rotation_mode = "QUATERNION"
tinv = tgt.matrix_world.inverted()

for f in range(f0, f1 + 1):
    scene.frame_set(f)
    for t in order:
        s = MAP[t]
        pb = tgt.pose.bones[t]
        delta = rot3(Y @ world_pose(src, s)) @ rot3(Y @ world_rest(src, s)).inverted()
        want = delta @ corr[t] @ rot3(world_rest(tgt, t))
        if t == "Hips":
            moved = (Y @ world_pose(src, s)).translation - src_hip_rest
            loc = tgt_hip_rest + moved * scale
        else:
            loc = world_pose(tgt, t).translation
        pb.matrix = tinv @ Matrix.LocRotScale(loc, want, Vector((1, 1, 1))) @ Matrix.Diagonal(tgt.matrix_world.to_scale().to_4d())
        bpy.context.view_layer.update()
        pb.keyframe_insert("rotation_quaternion", frame=f)
        if t == "Hips":
            pb.keyframe_insert("location", frame=f)

act.use_fake_user = True
for o in list(bpy.data.objects):
    if o is not tgt:
        bpy.data.objects.remove(o, do_unlink=True)
bpy.data.libraries.write(OUT_BLEND, {act}, fake_user=True)
log("saved", OUT_BLEND, ACTION_NAME, f0, f1)
