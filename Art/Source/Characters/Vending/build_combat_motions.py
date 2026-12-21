"""Export combat locomotion from the checked-in vending rig.

blender -b SK_VT_Vending.blend --python-exit-code 1 --python build_combat_motions.py
"""

from math import cos, pi, sin, sqrt, tau
from pathlib import Path

import bpy
from mathutils import Matrix, Quaternion, Vector


SCENE = bpy.context.scene
RIG = bpy.data.objects["Armature"]
BONES = RIG.pose.bones
OUT = Path(__file__).resolve().parent / "Export"
FORWARD = Vector((1, 0, 0))
PITCH = Vector((0, 1, 0))
UP = Vector((0, 0, 1))


def assign(action):
    RIG.animation_data.action = action
    if action.slots:
        RIG.animation_data.action_slot = action.slots[0]


def set_source_pose(action, frame):
    assign(bpy.data.actions[action])
    SCENE.frame_set(frame)


def write_clip(name, frames):
    action = bpy.data.actions.new(name)
    assign(action)
    for frame, pose in enumerate(frames, start=1):
        for bone in BONES:
            if bone.name not in pose:
                continue
            bone.matrix_basis = pose[bone.name]
            bone.keyframe_insert("location", frame=frame)
            bone.keyframe_insert("rotation_quaternion", frame=frame)
    SCENE.frame_start = 1
    SCENE.frame_end = len(frames)
    SCENE.frame_set(1)
    bpy.ops.object.select_all(action="DESELECT")
    RIG.select_set(True)
    bpy.context.view_layer.objects.active = RIG
    bpy.ops.export_scene.fbx(
        filepath=str(OUT / f"{name}.fbx"), use_selection=True,
        object_types={"ARMATURE"}, apply_scale_options="FBX_SCALE_NONE",
        add_leaf_bones=False, use_armature_deform_only=False, bake_anim=True,
        bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False,
        bake_anim_force_startend_keying=True, bake_anim_simplify_factor=0.0,
    )


def snapshot():
    return {bone.name: bone.matrix_basis.copy() for bone in BONES
            if bone.name != "root" and not bone.name.startswith("socket_")}


def pitch_bone(name, angle, offset=Vector((0, 0, 0))):
    bone = BONES[name]
    bone.matrix = Matrix.LocRotScale(
        bone.head + offset, Quaternion(PITCH, angle) @ bone.matrix.to_quaternion(), None
    )
    bpy.context.view_layer.update()


def aim_segment(bone, joint, target):
    rest_rotation = bone.bone.matrix_local.to_quaternion()
    rest_direction = rest_rotation @ PITCH
    rotation = rest_direction.rotation_difference(target - joint) @ rest_rotation
    bone.matrix = Matrix.LocRotScale(joint, rotation, None)
    bpy.context.view_layer.update()


def plant_leg(side, phase):
    thigh, shin, foot = (BONES[side + part] for part in ("UpLeg", "Leg", "Foot"))
    hip = thigh.head.copy()
    # Each foot travels backward at 5 m/s while planted, then lifts and recovers.
    stance = 0.40
    if phase < stance:
        x = 0.38 - 1.2 * phase / stance
        lift = 0
        pitch = 0
    else:
        swing = (phase - stance) / (1 - stance)
        smooth = swing * swing * (3 - 2 * swing)
        x = -0.82 + 1.2 * smooth
        lift = 0.44 * sin(pi * swing)
        pitch = 0.48 * sin(tau * swing)
    ankle = Vector((x, foot.bone.head_local.y, 0.16 + lift))
    reach = ankle - hip
    direction = reach.normalized()
    upper, lower = thigh.length, shin.length
    length = min(reach.length, upper + lower - 0.004)
    ankle = hip + length * direction
    along = (upper * upper - lower * lower + length * length) / (2 * length)
    knee_forward = (FORWARD - direction * FORWARD.dot(direction)).normalized()
    knee = hip + direction * along + knee_forward * sqrt(max(0, upper * upper - along * along))
    aim_segment(thigh, hip, knee)
    aim_segment(shin, knee, ankle)
    foot.matrix = Matrix.LocRotScale(
        ankle, Quaternion(PITCH, pitch) @ foot.bone.matrix_local.to_quaternion(), None
    )
    bpy.context.view_layer.update()
    assert (foot.head - ankle).length < 0.001


def run_frames():
    frames = []
    # An 18-frame stride repeats every 0.6 s at the rig's 30 fps.
    for index in range(18):
        phase = index / 18
        set_source_pose("A_VT_Idle", 1)
        pitch_bone("Hips", 0.13, Vector((-0.14, 0, -0.225 - 0.065 * sin(2 * tau * phase))))
        for side, step in (("Left", phase), ("Right", (phase + 0.5) % 1)):
            plant_leg(side, step)
            pitch_bone(side + "Arm", 0.12 + 0.49 * cos(tau * (step - 0.18)))
            pitch_bone(side + "ForeArm", -0.55)
        frames.append(snapshot())
    return frames + [frames[0]]


def jump_frames():
    # This span runs from takeoff to contact, with capsule movement providing the rise.
    frames = []
    for frame in range(16, 35):
        set_source_pose("A_VT_Jump", frame)
        hip = BONES["Hips"]
        height = max(0, hip.head.z - 1.14)
        pitch_bone("Hips", 0, -UP * height)
        frames.append(snapshot())
    return frames


def hit_frames():
    frames = []
    # Recoil starts on contact. The capsule handles the displacement from the hit.
    for index in range(12):
        set_source_pose("A_VT_Idle", 1)
        recovery = 1 - index / 11
        recoil = recovery * (0.65 + 0.55 * sin(pi * (1 - recovery)))
        pitch_bone("Hips", -0.43 * recoil, Vector((-0.08, 0, -0.09)) * recoil)
        for side in ("Left", "Right"):
            pitch_bone(side + "Arm", -0.32 * recoil)
            pitch_bone(side + "ForeArm", -0.38 * recoil)
        frames.append(snapshot())
    return frames


SCENE.render.fps = 30
for clip, make_frames in (
    ("A_VT_Run", run_frames),
    ("A_VT_JumpAir", jump_frames),
    ("A_VT_HitImpact", hit_frames),
):
    write_clip(clip, make_frames())
