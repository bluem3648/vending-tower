"""Build SK_VT_Vending and its animations from the Meshy downloads.

Run (from the repo root):
  blender --background --factory-startup --python Art/Source/Characters/Vending/build_vending.py

Inputs (meshy/):  rigged_red.fbx, rigged_red.glb, blue_static.glb, anims_30fps.fbx,
                   combo_punch_a.fbx, combo_kick.fbx, guard.fbx (Meshy animate, 30fps)
Outputs (Export/): SK_VT_Vending.fbx, A_VT_*.fbx, T_VT_Vending_Red_BaseColor.png,
                   T_VT_Vending_Blue_BaseColor.png, preview PNGs
Also saves SK_VT_Vending.blend next to this script.

What it does (docs/03-3D-아트.md):
- The vending machine body is rigid: every body vertex is bound 100% to Hips, and the
  spine/neck/head bones are stripped from every animation, so only the limbs deform.
- Adds a `root` bone at the floor between the feet (parent of Hips).
- Applies the 0.01 FBX import scale so the export is 180cm tall at scale 1.
- Renames the clips to the A_VT_* names and splits the jump into Start / Loop / Land.
"""
import bpy, bmesh, os, sys, math
from mathutils import Vector, Matrix

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "meshy")
OUT = os.path.join(HERE, "Export")
os.makedirs(OUT, exist_ok=True)

# Body box bounds (meters, after import) measured from the mesh profile.
BODY_MIN_Z = 0.93
BODY_MAX_ABS_X = 0.305   # half body width, left-right (Y after the turn)
RIGID_BONE = "Hips"
FROZEN_BONES = {"Spine02", "Spine01", "Spine", "neck", "Head", "headfront", "head_end"}

CLIP_NAMES = {
    "Swim_Idle": "A_VT_GhostFloat",   # stacking-phase ghost: treading the air
    # emotes on keys 1-4: Gangnam Groove (Meshy 74), twerk (Dimhallow's Manny clip retargeted by
    # retarget_manny.py), headspin (Meshy 395 Breakdance 1990), flexing (Meshy 388)
    "Gangnam_Groove": "A_VT_Emote1",
    "Twerk": "A_VT_Emote2",
    "Breakdance_1990": "A_VT_Emote3",
    "Show_Both_Arm_Muscles": "A_VT_Emote4",
    "Idle": "A_VT_Idle",
    "Casual_Walk_inplace": "A_VT_Walk",
    "run_fast_2_inplace": "A_VT_Run",          # Meshy 658 Run Fast 2 (in place)
    "Regular_Jump": "A_VT_Jump",
    "Right_Jab_from_Guard": "A_VT_Punch",
    "Boxing_Guard_Right_Straight_Kick": "A_VT_Kick",
    "Hit_Reaction": "A_VT_HitReact",
    "Chest_Pound_Taunt": "A_VT_Victory",
    # skills / knock-down (meshy/skills.fbx: Meshy 608, 344, 183, 421)
    "BeHit_FlyUp_inplace": "SRC_FlyUp",
    "Stand_Up1": "SRC_StandUp",
    "Shot_and_Fall_Backward": "A_VT_Die",
    "Over_Shoulder_Throw": "SRC_Throw",
    # left-click combo sources (rebuilt into A_VT_Combo1..5 below, then dropped)
    "Left_Jab_from_Guard": "SRC_LeftJab",
    "Spartan_Kick": "SRC_Spartan",
    "Lunge_Spin_Kick": "SRC_SpinKick",
}
ANIM_FILES = ["anims_30fps.fbx", "combo_punch_a.fbx", "combo_kick.fbx", "run_fast.fbx", "skills.fbx", "ghost.fbx",
              "emote_candidates.fbx", "breakdance.fbx", "twerk.blend"]

# Left-click combo: (clip, source, source frames or None = trim automatically, striking bone, in place).
# Every step is cut where the move leaves / returns to the boxing guard, and its first and
# last frames are blended into one shared guard pose, so any step chains into the next
# without a pop.
COMBO = [
    ("A_VT_Combo1", "SRC_LeftJab", (7, 35), "LeftHand", False),         # left jab
    ("A_VT_Combo2", "A_VT_Punch", (7, 34), "RightHand", False),         # right jab
    ("A_VT_Combo3", "SRC_Spartan", (13, 32), "RightToeBase", False),    # front push kick
    ("A_VT_Combo4", "SRC_SpinKick", None, "LeftToeBase", True),         # spinning back kick, made in place (finisher)
]
GUARD_OUT = 0.30         # how far in front of the box front the crossed wrists sit (m)
# Punches are upper-body clips (layered on the locomotion while moving): the box stays in
# the guard pose and the arms keep the swing they had in world space, so they still hit
# straight forward when the legs below are walking.
UPPER_ONLY = set()       # none for now: the punches are full-body clips
COMBO_BLEND = 6          # frames blended into the guard pose at each end
SKILL_SRC = {"SRC_FlyUp", "SRC_StandUp", "SRC_Throw"}   # used after the combo build, dropped after
GUARD_POSE = ("A_VT_Punch", 1)   # the boxing guard every combo step starts and ends in

# Right-click guard: upper body only. Arms crossed in an X in front of the box; the
# AnimBP layers it on the locomotion from LeftShoulder / RightShoulder down.
ARM_BONES = [s + b for s in ("Left", "Right") for b in ("Shoulder", "Arm", "ForeArm", "Hand")]

def log(*a):
    print("[VT]", *a)


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.render.fps = 30


# ---------------------------------------------------------------- textures
def extract_texture(glb, out_png):
    reset()
    bpy.ops.import_scene.gltf(filepath=glb)
    imgs = [i for i in bpy.data.images if i.size[0] > 0]
    img = max(imgs, key=lambda i: i.size[0] * i.size[1])
    img.filepath_raw = out_png
    img.file_format = "PNG"
    img.save()
    log("texture", os.path.basename(out_png), tuple(img.size))


TEX_RED = os.path.join(OUT, "T_VT_Vending_Red_BaseColor.png")
TEX_BLUE = os.path.join(OUT, "T_VT_Vending_Blue_BaseColor.png")
extract_texture(os.path.join(SRC, "rigged_red.glb"), TEX_RED)
extract_texture(os.path.join(SRC, "blue_static.glb"), TEX_BLUE)

# ---------------------------------------------------------------- character
reset()
bpy.ops.import_scene.fbx(filepath=os.path.join(SRC, "rigged_red.fbx"))
arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
mesh = next(o for o in bpy.data.objects if o.type == "MESH")
arm.name = arm.data.name = "Armature"   # UE drops an armature object named "Armature"
mesh.name = mesh.data.name = "SK_VT_Vending"
import_scale = arm.scale.x

# Animations: take the actions from the Meshy animation files (first copy of each clip).
actions = {}
for fname in ANIM_FILES:
    before, before_acts = set(bpy.data.objects), set(bpy.data.actions)
    if fname.endswith(".blend"):      # an action saved by retarget_manny.py
        with bpy.data.libraries.load(os.path.join(SRC, fname)) as (src_data, dst_data):
            dst_data.actions = list(src_data.actions)
    else:
        bpy.ops.import_scene.fbx(filepath=os.path.join(SRC, fname))
    for o in set(bpy.data.objects) - before:
        bpy.data.objects.remove(o, do_unlink=True)
    for act in list(set(bpy.data.actions) - before_acts):
        key = [p for p in act.name.split("|") if not p.startswith("_")][-1].split(".")[0]
        if key.lower() == "baselayer":   # some Meshy exports end in a layer name
            key = [p for p in act.name.split("|") if p.lower() != "baselayer"][-1].split(".")[0]
        if key in CLIP_NAMES and CLIP_NAMES[key] not in actions:
            actions[CLIP_NAMES[key]] = act
        else:
            bpy.data.actions.remove(act)
log("actions", sorted(actions))


def fcurves_of(act):
    """Blender 4.4+ layered actions keep fcurves in channelbags."""
    if hasattr(act, "layers") and act.layers:
        out = []
        for layer in act.layers:
            for strip in layer.strips:
                for bag in strip.channelbags:
                    out.append((bag.fcurves, list(bag.fcurves)))
        return out
    return [(act.fcurves, list(act.fcurves))]


def assign(obj, act):
    """Assign an action and, on Blender 4.4+, its first slot (imported slots keep the
    source object's name, so Blender does not pick one by itself)."""
    obj.animation_data_create()
    obj.animation_data.action = act
    if act is not None and hasattr(act, "slots") and act.slots:
        obj.animation_data.action_slot = act.slots[0]


def bone_of(path):
    if path.startswith('pose.bones["'):
        return path.split('"')[1]
    return None


# Meshy characters face -Y. Turn 90 degrees so the front is +X (docs: front = +X;
# Blender +X comes into Unreal as +X), then apply: unparent, apply on both, reparent.
arm.rotation_euler.z += math.radians(90)
bpy.context.view_layer.update()
bpy.ops.object.select_all(action="DESELECT")
mesh.select_set(True); bpy.context.view_layer.objects.active = mesh
bpy.ops.object.parent_clear(type="CLEAR_KEEP_TRANSFORM")
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
bpy.ops.object.select_all(action="DESELECT")
arm.select_set(True); bpy.context.view_layer.objects.active = arm
arm.animation_data_clear()
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
mesh.parent = arm
mesh.matrix_parent_inverse.identity()
for m in mesh.modifiers:
    if m.type == "ARMATURE":
        m.object = arm

# Scale bone translation keys and drop the frozen bones' keys.
for name, act in actions.items():
    for coll, curves in fcurves_of(act):
        for fc in curves:
            b = bone_of(fc.data_path)
            # Object-level curves (Meshy keys the armature at scale 0.01) are dropped:
            # the scale is applied. Spine keys stay for now; the bake below folds them in.
            if b is None:
                coll.remove(fc)
                continue
            if fc.data_path.endswith(".location"):
                for kp in fc.keyframe_points:
                    kp.co.y *= import_scale
                    kp.handle_left.y *= import_scale
                    kp.handle_right.y *= import_scale

# Add the root bone at the floor and parent Hips to it.
bpy.ops.object.mode_set(mode="EDIT")
eb = arm.data.edit_bones
root = eb.new("root")
root.head = (0, 0, 0)
root.tail = (0, 0.2, 0)   # points along +Y (behind the character), any length works
eb["Hips"].parent = root

# Socket points from the docs (4-3) as small helper bones: Unreal's attach and
# GetSocketLocation take a bone name the same way as a socket name.
def helper(name, parent, head):
    b = eb.new(name)
    b.head = head
    b.tail = Vector(head) + Vector((0, 0, 0.05))
    b.parent = eb[parent]
    b.use_deform = False

hand, fore = eb["RightHand"], eb["RightForeArm"]
helper("socket_hand_r", "RightHand", hand.head + (hand.head - fore.head).normalized() * 0.17)
toe = eb["RightToeBase"]
helper("socket_foot_r", "RightToeBase", toe.head + Vector((0.12, 0, -0.01)))
helper("socket_dispense", "Hips", Vector((0.13, 0, 1.02)))   # PUSH flap, front-bottom of the box
bpy.ops.object.mode_set(mode="OBJECT")

# Rigid body: body islands go 100% to Hips.
bm = bmesh.new(); bm.from_mesh(mesh.data); bm.verts.ensure_lookup_table()
seen, body_verts = set(), []
for v in bm.verts:
    if v.index in seen:
        continue
    stack, comp = [v], []
    seen.add(v.index)
    while stack:
        x = stack.pop(); comp.append(x)
        for e in x.link_edges:
            o = e.other_vert(x)
            if o.index not in seen:
                seen.add(o.index); stack.append(o)
    if all(p.co.z >= BODY_MIN_Z and abs(p.co.y) <= BODY_MAX_ABS_X for p in comp):
        body_verts.extend(p.index for p in comp)
bm.free()
groups = list(mesh.vertex_groups)
for g in groups:
    g.remove(body_verts)
mesh.vertex_groups[RIGID_BONE].add(body_verts, 1.0, "REPLACE")
# Limb vertices that still lean on frozen bones are equivalent to Hips now; leave them.
log("rigid body verts", len(body_verts), "of", len(mesh.data.vertices))

# ---------------------------------------------------------------- rigid bake
# The source clips bend the spine. The body box can't bend, so per frame:
#  - Hips keeps the source hip position but takes the source chest (Spine) rotation,
#    so the box faces where the chest faced and punches still aim forward;
#  - spine/neck/head stay at rest relative to Hips;
#  - every limb bone copies its source world rotation.
FOLLOW_BONE = "Spine"
scene = bpy.context.scene
src = arm.copy(); src.data = arm.data.copy(); src.name = "SRC"
scene.collection.objects.link(src)
mesh.hide_viewport = True   # skip skinning while baking
R = {b.name: b.matrix_local.copy() for b in arm.data.bones}
hips_off = R[FOLLOW_BONE].to_quaternion().inverted() @ R["Hips"].to_quaternion()
order = []
def walk(b):
    order.append(b.name)
    for c in b.children:
        walk(c)
walk(arm.data.bones["root"])
for pb in arm.pose.bones:
    pb.rotation_mode = "QUATERNION"

baked = {}
for name, act in actions.items():
    assign(src, act)
    assign(arm, None)
    new = bpy.data.actions.new(name)
    assign(arm, new)
    a0, a1 = (int(x) for x in act.frame_range)
    for f in range(a0, a1 + 1):
        scene.frame_set(f)
        S = {pb.name: pb.matrix.copy() for pb in src.pose.bones}
        P = {}
        for bn in order:
            b = arm.data.bones[bn]
            pb = arm.pose.bones[bn]
            rest_in_parent = (P[b.parent.name] @ R[b.parent.name].inverted() @ R[bn]) if b.parent else R[bn].copy()
            if bn == "root" or bn in FROZEN_BONES:
                want = rest_in_parent
            elif bn == "Hips":
                rot = S[FOLLOW_BONE].to_quaternion() @ hips_off
                want = Matrix.LocRotScale(S["Hips"].translation, rot, None)
            else:
                want = Matrix.LocRotScale(rest_in_parent.translation, S[bn].to_quaternion(), None)
            basis = rest_in_parent.inverted() @ want
            P[bn] = want
            if bn == "root" or bn in FROZEN_BONES:
                continue
            pb.matrix_basis = basis
            pb.keyframe_insert("rotation_quaternion", frame=f)
            if bn == "Hips":
                pb.keyframe_insert("location", frame=f)
    baked[name] = new
    log("baked", name, a0, a1)
for act in actions.values():
    bpy.data.actions.remove(act)
actions = baked
bpy.data.objects.remove(src, do_unlink=True)
mesh.hide_viewport = False

# Material: one slot named for the UE master material.
mat = mesh.data.materials[0]
mat.name = "M_VT_Vending"

# ---------------------------------------------------------------- jump split
def hips_z_curve(act):
    for coll, curves in fcurves_of(act):
        for fc in curves:
            if fc.data_path == 'pose.bones["Hips"].location' and fc.array_index == 1:
                return fc   # Hips local Y = world up for this rig's rest orientation
    return None


jump = actions.pop("A_VT_Jump")
fc = hips_z_curve(jump)
f0, f1 = (int(x) for x in jump.frame_range)
zs = {f: fc.evaluate(f) for f in range(f0, f1 + 1)} if fc else {}
if zs:
    rest = zs[f0]
    peak = max(zs, key=zs.get)
    crouch = min((f for f in zs if f < peak), key=zs.get, default=f0)
    takeoff = next((f for f in range(crouch, peak) if zs[f] > rest), peak)
    land = next((f for f in range(peak, f1 + 1) if zs[f] <= rest), f1)
    log("jump", dict(rest=round(rest, 3), crouch=crouch, takeoff=takeoff, peak=peak, land=land, end=f1))
    jump_ranges = {
        "A_VT_JumpStart": (f0, takeoff),
        "A_VT_JumpLoop": (max(takeoff, peak - 3), min(land, peak + 3)),
        "A_VT_JumpLand": (land, f1),
    }
else:
    jump_ranges = {"A_VT_JumpStart": (f0, f1)}
for n in jump_ranges:
    actions[n] = jump
clip_ranges = dict(jump_ranges)

# ---------------------------------------------------------------- combo + guard
LIMBS = ["RightHand", "LeftHand", "RightToeBase", "LeftToeBase"]
KEYED = [b.name for b in arm.data.bones if b.name != "root" and b.name not in FROZEN_BONES
         and not b.name.startswith("socket_")]


def sample(act, f):
    assign(arm, act)
    scene.frame_set(f)
    return {bn: (arm.pose.bones[bn].location.copy(), arm.pose.bones[bn].rotation_quaternion.copy()) for bn in KEYED}


def limb_rel():
    h = arm.pose.bones["Hips"].head
    return [arm.pose.bones[b].head - h for b in LIMBS]


def write_action(name, poses):
    act = bpy.data.actions.new(name)
    assign(arm, act)
    for i, p in enumerate(poses, start=1):
        for bn, (loc, rot) in p.items():
            pb = arm.pose.bones[bn]
            pb.rotation_quaternion = rot
            pb.keyframe_insert("rotation_quaternion", frame=i)
            if bn == "Hips":
                pb.location = loc
                pb.keyframe_insert("location", frame=i)
    return act


G = sample(actions[GUARD_POSE[0]], GUARD_POSE[1])
assign(arm, actions[GUARD_POSE[0]]); scene.frame_set(GUARD_POSE[1]); G_rel = limb_rel()


def smooth(x):
    x = min(max(x, 0.0), 1.0)
    return x * x * (3 - 2 * x)


def aim(bn, direction):
    pb = arm.pose.bones[bn]
    M = pb.matrix.copy()
    cur = (M.to_3x3() @ Vector((0, 1, 0))).normalized()
    R = cur.rotation_difference(direction.normalized())
    pb.matrix = Matrix.LocRotScale(M.translation, R @ M.to_quaternion(), None)
    bpy.context.view_layer.update()

def set_pose(p):
    for bn, (loc, rot) in p.items():
        arm.pose.bones[bn].location, arm.pose.bones[bn].rotation_quaternion = loc, rot
    bpy.context.view_layer.update()


def two_bone_chain(names, target):
    """Point a 2-bone chain (upper, lower, end) so the end bone's head lands on target,
    keeping the bend in the plane the joint already bends in."""
    up, mid, end = (arm.pose.bones[n] for n in names)
    S = up.head.copy()
    L1, L2 = (mid.head - up.head).length, (end.head - mid.head).length
    d_vec = target - S
    d = max(min(d_vec.length, 0.995 * (L1 + L2)), abs(L1 - L2) + 1e-3)
    dirn = d_vec.normalized()
    bend = mid.head - S
    P = bend - dirn * bend.dot(dirn)
    P = P.normalized() if P.length > 1e-4 else Vector((1, 0, 0))
    a = (L1 * L1 + d * d - L2 * L2) / (2 * d)
    h = math.sqrt(max(L1 * L1 - a * a, 0.0))
    E = S + dirn * a + P * h
    aim(names[0], E - S)
    aim(names[1], S + dirn * d - arm.pose.bones[names[1]].head)


def make_in_place(poses):
    """Take the travel out of a clip that steps around: the hips stay over the start
    spot (only the up/down motion stays), and a foot that is planted on the floor is
    held on its spot in the starting stance with leg IK, so the feet don't skate along
    with the removed travel. Feet in the air keep their motion."""
    hp = arm.pose.bones["Hips"]
    feet = {s: (s + "UpLeg", s + "Leg", s + "Foot") for s in ("Left", "Right")}
    assign(arm, None)
    # Anchor: the shared guard pose every combo step starts and ends in. (The trimmed clip
    # can start mid-step, already moved off the spot; anchoring to its first frame left
    # that offset in, and the blend in and out of the guard pose turned it into a slide.)
    set_pose(G)
    anchor_xy = hp.matrix.translation.xy.copy()
    stance = {s: arm.pose.bones[c[2]].head.copy() for s, c in feet.items()}
    orig, hips_xy = [], []
    for p in poses:
        set_pose(p)
        orig.append({s: arm.pose.bones[c[2]].head.copy() for s, c in feet.items()})
        hips_xy.append(hp.matrix.translation.xy.copy())
    floor = {s: min(o[s].z for o in orig) for s in feet}     # each ankle's lowest point in the clip
    for i, p in enumerate(poses):
        set_pose(p)
        foot_rot = {s: arm.pose.bones[c[2]].matrix.to_quaternion() for s, c in feet.items()}
        M = hp.matrix.copy()
        M.translation.x, M.translation.y = anchor_xy.x, anchor_xy.y
        hp.matrix = M
        bpy.context.view_layer.update()
        drift = hips_xy[i] - anchor_xy
        for s, chain in feet.items():
            free = orig[i][s] - Vector((drift.x, drift.y, 0))
            lock = Vector((stance[s].x, stance[s].y, orig[i][s].z))
            # A foot on the floor is held on its stance spot; a raised foot (the kick) keeps
            # its own motion. The hold fades out between 5 and 20cm above the floor.
            w = smooth(1 - (orig[i][s].z - floor[s] - 0.05) / 0.15)
            two_bone_chain(chain, free.lerp(lock, w))
            fb = arm.pose.bones[chain[2]]
            fb.matrix = Matrix.LocRotScale(fb.matrix.translation, foot_rot[s], None)
            bpy.context.view_layer.update()
        poses[i] = {bn: (arm.pose.bones[bn].location.copy(), arm.pose.bones[bn].rotation_quaternion.copy()) for bn in KEYED}
    log("in place", "ankle floor z", {s: round(v, 3) for s, v in floor.items()})


combo_strike = {}
for name, srcname, rng, bone, in_place in COMBO:
    src_act = actions[srcname]
    a0, a1 = (int(x) for x in src_act.frame_range)
    if rng is None:          # trim the wind-up: start a few frames before the move leaves the guard
        assign(arm, src_act)
        dev = {}
        for f in range(a0, a1 + 1):
            scene.frame_set(f)
            dev[f] = sum((a - b).length for a, b in zip(limb_rel(), G_rel)) * 100 / 4
        base = min(dev[a0], dev[a1])
        moving = [f for f in dev if dev[f] > base + 8]
        rng = (max(a0, min(moving) - 3), a1 if in_place else min(a1, max(moving) + 3)) if moving else (a0, a1)
    r0, r1 = rng
    poses = [sample(src_act, f) for f in range(r0, r1 + 1)]
    q0, q1 = poses[0]["Hips"][1], poses[-1]["Hips"][1]
    turn = math.degrees((q1 @ q0.inverted()).to_euler().y)    # Hips local Y is world up
    if in_place:
        make_in_place(poses)
    if name in UPPER_ONLY:
        assign(arm, None)
        for i, p in enumerate(poses):
            for bn, (loc, rot) in p.items():
                arm.pose.bones[bn].location, arm.pose.bones[bn].rotation_quaternion = loc, rot
            bpy.context.view_layer.update()
            world = {bn: arm.pose.bones[bn].matrix.to_quaternion() for bn in ARM_BONES}
            for bn, (loc, rot) in G.items():
                if bn not in ARM_BONES:
                    arm.pose.bones[bn].location, arm.pose.bones[bn].rotation_quaternion = loc, rot
            bpy.context.view_layer.update()
            for bn in ARM_BONES:          # parent first: Shoulder, Arm, ForeArm, Hand
                pb = arm.pose.bones[bn]
                pb.matrix = Matrix.LocRotScale(pb.matrix.translation, world[bn], None)
                bpy.context.view_layer.update()
            poses[i] = {bn: (arm.pose.bones[bn].location.copy(), arm.pose.bones[bn].rotation_quaternion.copy()) for bn in KEYED}
    n = len(poses)
    for i, p in enumerate(poses):
        w = max(1 - smooth(i / COMBO_BLEND), 1 - smooth((n - 1 - i) / COMBO_BLEND))
        if w <= 0:
            continue
        for bn, (loc, rot) in p.items():
            gl, gr = G[bn]
            if rot.dot(gr) < 0:
                gr = -gr
            p[bn] = (loc.lerp(gl, w), rot.slerp(gr, w))
    actions[name] = write_action(name, poses)
    clip_ranges[name] = (1, n)
    if in_place:
        set_pose(G)
        g_h = arm.pose.bones["Hips"].head.xy.copy()
        g_f = {s: arm.pose.bones[s + "Foot"].head.copy() for s in ("Left", "Right")}
        hmax, fmax = 0, {"Left": 0, "Right": 0}
        assign(arm, actions[name])
        for f in range(1, n + 1):
            scene.frame_set(f)
            hmax = max(hmax, (arm.pose.bones["Hips"].head.xy - g_h).length)
            for s in fmax:
                p = arm.pose.bones[s + "Foot"].head
                if p.z < g_f[s].z + 0.05:            # only while the foot is on the floor
                    fmax[s] = max(fmax[s], (p.xy - g_f[s].xy).length)
        log("in place check", name, "hips drift max cm", round(hmax * 100),
            "planted foot drift max cm", {s: round(v * 100) for s, v in fmax.items()})
    combo_strike[name] = bone
    log("combo", name, "from", srcname, rng, "frames", n, "hips turn deg %.0f" % turn)
for k in [k for k in actions if k.startswith("SRC_") and k not in SKILL_SRC]:
    bpy.data.actions.remove(actions.pop(k))


# Guard: the boxing guard with both forearms crossed in an X in front of the box.
def body_front_x():
    return max(mesh.data.vertices[i].co.x for i in body_verts)



def two_bone(side, target, pole_dir):
    up, fore, hand = arm.pose.bones[side + "Arm"], arm.pose.bones[side + "ForeArm"], arm.pose.bones[side + "Hand"]
    S = up.head.copy()
    L1, L2 = (fore.head - up.head).length, (hand.head - fore.head).length
    d_vec = target - S
    d = min(d_vec.length, 0.97 * (L1 + L2))
    dirn = d_vec.normalized()
    a = (L1 * L1 + d * d - L2 * L2) / (2 * d)
    h = math.sqrt(max(L1 * L1 - a * a, 0.0))
    P = (pole_dir - dirn * pole_dir.dot(dirn)).normalized()
    E = S + dirn * a + P * h
    aim(side + "Arm", E - S)
    aim(side + "ForeArm", S + dirn * d - arm.pose.bones[side + "ForeArm"].head)


assign(arm, None)
set_pose(G)
# Everything is placed in the box's own frame (rest space carried by the posed Hips):
# in the guard pose the box is turned, so world +X is not the box front.
BOX = {"x0": min(mesh.data.vertices[i].co.x for i in body_verts), "x1": body_front_x(),
       "y": max(abs(mesh.data.vertices[i].co.y) for i in body_verts),
       "z0": min(mesh.data.vertices[i].co.z for i in body_verts), "z1": max(mesh.data.vertices[i].co.z for i in body_verts)}
T = arm.pose.bones["Hips"].matrix @ arm.data.bones["Hips"].matrix_local.inverted()
fx = BOX["x1"]
zc = (arm.data.bones["LeftArm"].head_local.z + arm.data.bones["RightArm"].head_local.z) / 2
# Elbows forward and out past the box sides; wrists cross in an X in front of the
# box's upper face, the right forearm a little in front of the left.
def place_arm(side, elbow_toward, wrist_toward):
    """Upper arm aimed from the shoulder toward elbow_toward, forearm from the elbow toward
    wrist_toward (both points in the box frame); bone lengths stay as they are."""
    aim(side + "Arm", T @ elbow_toward - arm.pose.bones[side + "Arm"].head)
    aim(side + "ForeArm", T @ wrist_toward - arm.pose.bones[side + "ForeArm"].head)


sy = BOX["y"] + GUARD_OUT * 0.5          # elbows sit out past the box sides
# right arm (box side -Y): elbow out on the right, wrist crosses to the left, a bit higher
place_arm("Right", Vector((fx + 0.05, -sy, zc - 0.02)), Vector((fx + GUARD_OUT, 0.14, zc + 0.14)))
# left arm (box side +Y): elbow out on the left, wrist crosses to the right, just behind
place_arm("Left", Vector((fx + 0.02, sy, zc - 0.06)), Vector((fx + GUARD_OUT - 0.05, -0.14, zc + 0.08)))


def inside_box_report():
    """How much of each arm bone runs inside the box (sampled along the bone)."""
    Ti = T.inverted()
    out = {}
    for bn in ("LeftArm", "LeftForeArm", "RightArm", "RightForeArm"):
        pb = arm.pose.bones[bn]
        pts = [Ti @ pb.head.lerp(pb.tail, k / 10) for k in range(11)]
        out[bn] = sum(1 for p in pts if BOX["x0"] < p.x < BOX["x1"] and abs(p.y) < BOX["y"] and BOX["z0"] < p.z < BOX["z1"]) * 10
    return out
log("guard inside box %", inside_box_report(), "box", {k: round(v, 2) for k, v in BOX.items()})
guard_pose = {bn: (arm.pose.bones[bn].location.copy(), arm.pose.bones[bn].rotation_quaternion.copy()) for bn in KEYED}
actions["A_VT_Guard"] = write_action("A_VT_Guard", [guard_pose] * 30)
clip_ranges["A_VT_Guard"] = (1, 30)
# guard while moving: the walk cycle with the guard arms (single-node playback, so the split is baked in)
_w = actions["A_VT_Walk"]
_r = clip_ranges.get("A_VT_Walk") or tuple(int(v) for v in _w.frame_range)
_gw = []
GUARD_CROUCH = 0.16   # metres the body sinks while guard-walking
for _f in range(_r[0], _r[1] + 1):
    _p = sample(_w, _f)
    for _bn in ARM_BONES:
        _p[_bn] = guard_pose[_bn]
    # crouch: hips down, legs IK'd back onto the same foot spots
    set_pose(_p)
    _feet = {s: arm.pose.bones[s + "Foot"].head.copy() for s in ("Left", "Right")}
    _hb = arm.pose.bones["Hips"]
    _M = _hb.matrix.copy()
    _M.translation += arm.matrix_world.inverted().to_3x3() @ Vector((0, 0, -GUARD_CROUCH))
    _hb.matrix = _M
    bpy.context.view_layer.update()
    for s in ("Left", "Right"):
        two_bone_chain((s + "UpLeg", s + "Leg", s + "Foot"), _feet[s])
    _p = {bn: (arm.pose.bones[bn].location.copy(), arm.pose.bones[bn].rotation_quaternion.copy()) for bn in KEYED}
    _gw.append(_p)
actions["A_VT_GuardWalk"] = write_action("A_VT_GuardWalk", _gw)
clip_ranges["A_VT_GuardWalk"] = (1, len(_gw))
log("guard walk frames", len(_gw), "walk range", _r)

# ---- knock-down (skill hits): thrown back onto the floor, lie a moment, get up. One clip,
# the stand-up moved onto the spot the fall ended on and eased back to the start spot.
# (A_VT_Die, the HP-out fall, stays down: no stand-up.)
def clip_poses(act, a=None, b=None, step=1):
    r = tuple(int(v) for v in act.frame_range)
    return [sample(act, f) for f in range(a or r[0], (b or r[1]) + 1, step)]
_hp = arm.pose.bones["Hips"]
def _hips(p):
    set_pose(p)
    return _hp.matrix.translation.copy()
def _shift(p, d):
    set_pose(p)
    M = _hp.matrix.copy(); M.translation += d; _hp.matrix = M
    bpy.context.view_layer.update()
    return {bn: (arm.pose.bones[bn].location.copy(), arm.pose.bones[bn].rotation_quaternion.copy()) for bn in KEYED}
if "SRC_FlyUp" in actions and "SRC_StandUp" in actions:
    _su = actions["SRC_StandUp"]; _r = tuple(int(v) for v in _su.frame_range)
    _zs = []
    for _f in range(_r[0], _r[1] + 1):
        assign(arm, _su); scene.frame_set(_f); _zs.append(_hp.head.z)
    _stand = next(i for i, z in enumerate(_zs) if z >= 0.97 * _zs[-1])
    fly = clip_poses(actions["SRC_FlyUp"])
    up = clip_poses(_su, _r[0], min(_r[1], _r[0] + _stand + 10), 2)   # twice as fast, idle tail cut
    assign(arm, None)
    f0, f1, u0, u1 = _hips(fly[0]), _hips(fly[-1]), _hips(up[0]), _hips(up[-1])
    D0, D1 = f1 - u0, Vector((f0.x - u1.x, f0.y - u1.y, 0))
    kd = list(fly) + [fly[-1]] * 12          # lie there 0.4s
    B = 8
    for i, p in enumerate(up):
        q = _shift(p, D0.lerp(D1, smooth(i / max(1, len(up) - 1))))
        if i < B:   # roll from the fall's last pose into the stand-up's first
            w = smooth((i + 1) / (B + 1))
            q = {bn: (fly[-1][bn][0].lerp(q[bn][0], w), fly[-1][bn][1].slerp(q[bn][1], w)) for bn in q}
        kd.append(q)
    actions["A_VT_KnockDown"] = write_action("A_VT_KnockDown", kd)
    clip_ranges["A_VT_KnockDown"] = (1, len(kd))
    log("knock down frames", len(kd), "fall", len(fly), "stand", len(up), "lying gap", round((f1 - u0).length, 2))
if "SRC_Throw" in actions:
    # item throw: cut a few frames after the release (hand furthest from the hips)
    _ta = actions["SRC_Throw"]; _r = tuple(int(v) for v in _ta.frame_range); _best = (0, _r[0])
    for _f in range(_r[0], _r[1] + 1):
        assign(arm, _ta); scene.frame_set(_f)
        _d = arm.pose.bones["RightHand"].head - _hp.head; _d.z = 0
        if _d.length > _best[0]: _best = (_d.length, _f)
    th = clip_poses(_ta, _r[0], min(_r[1], _best[1] + 14))
    actions["A_VT_Throw"] = write_action("A_VT_Throw", th)
    clip_ranges["A_VT_Throw"] = (1, len(th))
    log("throw frames", len(th), "release frame", _best[1] - _r[0] + 1, "release t=%.2f" % ((_best[1] - _r[0]) / 30.0))
for k in [k for k in actions if k.startswith("SRC_")]:
    bpy.data.actions.remove(actions.pop(k))

# ---- emotes: face the front, stay on the floor, twerk hands on the knees
def _capture():
    return {bn: (arm.pose.bones[bn].location.copy(), arm.pose.bones[bn].rotation_quaternion.copy()) for bn in KEYED}
def _mesh_min_z():
    ev = mesh.evaluated_get(bpy.context.evaluated_depsgraph_get())
    me = ev.to_mesh()
    z = min((ev.matrix_world @ v.co).z for v in me.vertices)
    ev.to_mesh_clear()
    return z
def _side():
    s = arm.pose.bones["LeftUpLeg"].head - arm.pose.bones["RightUpLeg"].head
    s.z = 0
    return s.normalized()
assign(arm, None)
for _pb in arm.pose.bones:
    _pb.matrix_basis.identity()
bpy.context.view_layer.update()
REST_MIN_Z = _mesh_min_z()

def fix_emote(name, face_front=False, hands_to_knees=False, ground=False):
    if name not in actions:
        return
    old = actions[name]
    poses = clip_poses(old)
    bpy.data.actions.remove(old)
    assign(arm, None)
    if face_front:
        # the hips' average heading over the clip turned onto +X (left hip toward +Y)
        sx = sy = 0.0
        for p in poses:
            set_pose(p); s = _side()
            yaw = math.atan2(s.y, s.x) - math.pi / 2
            sx += math.cos(yaw); sy += math.sin(yaw)
        turn = Matrix.Rotation(-math.atan2(sy, sx), 4, "Z")
        out = []
        for p in poses:
            set_pose(p); _hp.matrix = turn @ _hp.matrix; bpy.context.view_layer.update(); out.append(_capture())
        poses = out
        log("emote", name, "turned to the front by", round(math.degrees(math.atan2(sy, sx)), 1), "deg")
    if hands_to_knees:
        # our arms are longer than the source's: bend them so the hands rest on the knees
        out = []
        for p in poses:
            set_pose(p)
            s = _side()
            fwd = Vector((s.y, -s.x, 0.0))
            for side, sign in (("Left", 1.0), ("Right", -1.0)):
                knee = arm.pose.bones[side + "Leg"].head
                two_bone(side, knee + fwd * 0.07 + Vector((0, 0, 0.03)), s * sign + Vector((0, 0, 0.4)))
            out.append(_capture())
        poses = out
    if ground:
        # lift the whole body wherever the mesh dips under the floor (feet, the box in a headspin)
        out, top = [], 0.0
        for p in poses:
            set_pose(p)
            dz = max(0.0, REST_MIN_Z - _mesh_min_z())
            if dz > 0:
                M = _hp.matrix.copy(); M.translation.z += dz; _hp.matrix = M
                bpy.context.view_layer.update()
            top = max(top, dz)
            out.append(_capture())
        poses = out
        log("emote", name, "lifted off the floor up to cm", round(top * 100, 1))
    actions[name] = write_action(name, poses)
    clip_ranges[name] = (1, len(poses))

fix_emote("A_VT_Emote1", face_front=True)
fix_emote("A_VT_Emote2", hands_to_knees=True, ground=True)
fix_emote("A_VT_Emote3", ground=True)


# ---------------------------------------------------------------- hit frames
scene = bpy.context.scene


def world_head(bone):
    pb = arm.pose.bones[bone]
    return arm.matrix_world @ pb.head


def reach_report(act, bone, rng=None):
    assign(arm, act)
    best = None
    a0, a1 = rng or (int(x) for x in act.frame_range)
    for f in range(a0, a1 + 1):
        scene.frame_set(f)
        p = world_head(bone)
        fwd = p.x           # the character faces +X
        if best is None or fwd > best[1]:
            best = (f, fwd, p.z)
    return best


hit = {}
for clip, bone in (("A_VT_Punch", "RightHand"), ("A_VT_Kick", "RightToeBase")):
    f, fwd, z = reach_report(actions[clip], bone)
    hit[clip] = f
    log("hit", clip, "frame", f, "(start 1)", "forward reach cm", round(fwd * 100), "height cm", round(z * 100))
for clip, bone in combo_strike.items():
    f, fwd, z = reach_report(actions[clip], bone, clip_ranges[clip])
    hit[clip] = f
    r0 = clip_ranges[clip][0]
    log("hit", clip, bone, "clip frame", f - r0, "sec %.2f" % ((f - r0) / 30), "len sec %.2f" % ((clip_ranges[clip][1] - r0) / 30),
        "forward reach cm", round(fwd * 100), "height cm", round(z * 100))

# ---------------------------------------------------------------- export
def export(path, with_mesh, act=None, frange=None):
    bpy.ops.object.select_all(action="DESELECT")
    arm.select_set(True)
    if with_mesh:
        mesh.select_set(True)
    bpy.context.view_layer.objects.active = arm
    assign(arm, act)
    if frange:
        scene.frame_start, scene.frame_end = frange
    bpy.ops.export_scene.fbx(
        filepath=path, use_selection=True, object_types={"ARMATURE", "MESH"},
        apply_scale_options="FBX_SCALE_NONE", add_leaf_bones=False,
        use_armature_deform_only=False, bake_anim=act is not None,
        bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False,
        bake_anim_force_startend_keying=True, bake_anim_simplify_factor=0.0,
        mesh_smooth_type="FACE", path_mode="STRIP")
    log("export", os.path.basename(path), frange or "")


# Rest pose for the mesh export.
assign(arm, None)
for pb in arm.pose.bones:
    pb.matrix_basis.identity()
export(os.path.join(OUT, "SK_VT_Vending.fbx"), True)

for name, act in sorted(actions.items()):
    rng = clip_ranges.get(name) or tuple(int(x) for x in act.frame_range)
    export(os.path.join(OUT, name + ".fbx"), False, act, rng)

# ---------------------------------------------------------------- previews
img_red = bpy.data.images.load(TEX_RED)
img_blue = bpy.data.images.load(TEX_BLUE)
nt = mat.node_tree
tex = next((n for n in nt.nodes if n.type == "TEX_IMAGE"), None)
scene.render.engine = "BLENDER_WORKBENCH"
scene.display.shading.light = "STUDIO"
scene.display.shading.color_type = "TEXTURE"
scene.render.resolution_x, scene.render.resolution_y = 640, 640
scene.render.film_transparent = True
cam_data = bpy.data.cameras.new("cam"); cam = bpy.data.objects.new("cam", cam_data)
scene.collection.objects.link(cam); scene.camera = cam
cam.location = (3.4, -2.6, 1.4)
direction = Vector((0, 0, 0.95)) - cam.location
cam.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
cam_data.lens = 40

shots = [("rest_red", None, 1, img_red), ("rest_blue", None, 1, img_blue),
         ("punch_hit", actions["A_VT_Punch"], hit["A_VT_Punch"], img_red),
         ("kick_hit", actions["A_VT_Kick"], hit["A_VT_Kick"], img_blue)]
for label, act, frame, img in shots:
    if tex:
        tex.image = img
    assign(arm, act)
    if act is None:
        for pb in arm.pose.bones:
            pb.matrix_basis.identity()
    scene.frame_set(frame)
    scene.render.filepath = os.path.join(OUT, "preview_%s.png" % label)
    bpy.ops.render.render(write_still=True)
    log("preview", label)

# ---------------------------------------------------------------- motion videos
# VT_VIDEO=1 renders one MP4 per clip into Export/Videos (for review, not for the repo).
def video_output(path):
    s = scene.render
    try:
        s.image_settings.media_type = "VIDEO"      # Blender 4.5+
    except (AttributeError, TypeError):
        pass
    s.image_settings.file_format = "FFMPEG"
    s.ffmpeg.format = "MPEG4"
    s.ffmpeg.codec = "H264"
    s.ffmpeg.constant_rate_factor = "HIGH"
    s.filepath = path


if os.environ.get("VT_VIDEO") == "1":
    vids = os.path.join(OUT, "Videos")
    os.makedirs(vids, exist_ok=True)
    scene.render.film_transparent = False
    scene.world = bpy.data.worlds.new("w")
    scene.world.color = (0.82, 0.84, 0.88)
    scene.display.shading.show_shadows = True
    bpy.ops.mesh.primitive_plane_add(size=8, location=(0, 0, 0))
    floor = bpy.context.object
    floor.data.materials.append(bpy.data.materials.new("floor"))
    floor.data.materials[0].diffuse_color = (0.55, 0.56, 0.6, 1)
    scene.display.shading.color_type = "TEXTURE"
    cam.location = (3.5, -2.5, 1.55)
    cam.rotation_euler = (Vector((0.3, 0, 0.95)) - cam.location).to_track_quat("-Z", "Y").to_euler()
    txt_curve = bpy.data.curves.new("label", "FONT")
    label = bpy.data.objects.new("label", txt_curve)
    scene.collection.objects.link(label)
    txt_curve.size = 0.085
    label.parent = cam                      # pinned to the top-left of the frame
    label.location = (-1.25, 1.2, -3.0)
    label.data.materials.append(bpy.data.materials.new("txt"))
    label.data.materials[0].diffuse_color = (0.05, 0.05, 0.08, 1)
    scene.render.resolution_x, scene.render.resolution_y = 720, 720
    jump_whole = None
    for name in ("A_VT_Idle", "A_VT_Walk", "A_VT_JumpStart", "A_VT_Punch", "A_VT_Kick", "A_VT_HitReact", "A_VT_Victory"):
        act = actions[name]
        a0, a1 = (int(x) for x in act.frame_range)
        title = name
        if name == "A_VT_JumpStart":                 # show the whole jump: Start -> Loop -> Land
            title = "A_VT_Jump (Start %d-%d / Loop %d-%d / Land %d-%d)" % (
                *jump_ranges["A_VT_JumpStart"], *jump_ranges["A_VT_JumpLoop"], *jump_ranges["A_VT_JumpLand"])
        elif name in hit:
            title = "%s  (hit frame %d)" % (name, hit[name])
        txt_curve.body = title
        if tex:
            tex.image = img_blue if name in ("A_VT_Kick", "A_VT_Walk", "A_VT_Victory") else img_red
        assign(arm, act)
        scene.frame_start, scene.frame_end = a0, a1
        video_output(os.path.join(vids, name.replace("Start", "") + ".mp4"))
        bpy.ops.render.render(animation=True)
        log("video", name, a0, a1)

    # Chained previews: the clips played back to back, the way the montage will.
    def sequence_video(out_name, segments, img, arms=None):
        seq = bpy.data.actions.new("PREVIEW_" + out_name)
        marks, t = [], 1
        poses = []
        for clip, reps in segments:
            r0, r1 = clip_ranges.get(clip) or tuple(int(x) for x in actions[clip].frame_range)
            assign(arm, actions[clip])
            for _ in range(reps):
                marks.append((t, clip))
                for f in range(r0, r1 + 1):
                    scene.frame_set(f)
                    p = {pb.name: (pb.location.copy(), pb.rotation_quaternion.copy()) for pb in arm.pose.bones}
                    if arms:     # upper/lower split, as the AnimBP layers it (local space)
                        p.update({bn: arms[bn] for bn in ARM_BONES})
                    poses.append(p)
                    t += 1
        assign(arm, seq)
        for i, p in enumerate(poses, start=1):
            for bn, (loc, rot) in p.items():
                pb = arm.pose.bones[bn]
                pb.location, pb.rotation_quaternion = loc, rot
                pb.keyframe_insert("rotation_quaternion", frame=i)
                if bn == "Hips":
                    pb.keyframe_insert("location", frame=i)

        def set_label(sc, *_):
            cur = [c for s, c in marks if s <= sc.frame_current]
            if cur:
                txt_curve.body = "%s  %s" % (out_name, cur[-1])
        bpy.app.handlers.frame_change_pre.append(set_label)
        if tex:
            tex.image = img
        scene.frame_start, scene.frame_end = 1, len(poses)
        video_output(os.path.join(vids, out_name + ".mp4"))
        bpy.ops.render.render(animation=True)
        bpy.app.handlers.frame_change_pre.remove(set_label)
        bpy.data.actions.remove(seq)
        log("video", out_name, len(poses))

    sequence_video("LeftClick_Combo", [("A_VT_Combo%d" % i, 1) for i in range(1, 5)], img_red)
    def layered_video(out_name, lower, uppers, img):
        """Upper clips on the arms (LeftShoulder / RightShoulder down), lower clip on the rest."""
        l0, l1 = tuple(int(x) for x in actions[lower].frame_range)
        poses, marks, t = [], [], 1
        for clip in uppers:
            r0, r1 = clip_ranges.get(clip) or tuple(int(x) for x in actions[clip].frame_range)
            marks.append((t, clip))
            for f in range(r0, r1 + 1):
                up = sample(actions[clip], f)
                lf = l0 + (t - 1) % (l1 - l0 + 1)
                p = sample(actions[lower], lf)
                p.update({bn: up[bn] for bn in ARM_BONES})
                poses.append(p)
                t += 1
        seq = write_action("PREVIEW_" + out_name, poses)

        def set_label(sc, *_):
            cur = [c for s, c in marks if s <= sc.frame_current]
            if cur:
                txt_curve.body = "%s  %s + %s legs" % (out_name, cur[-1], lower)
        bpy.app.handlers.frame_change_pre.append(set_label)
        if tex:
            tex.image = img
        assign(arm, seq)
        scene.frame_start, scene.frame_end = 1, len(poses)
        video_output(os.path.join(vids, out_name + ".mp4"))
        bpy.ops.render.render(animation=True)
        bpy.app.handlers.frame_change_pre.remove(set_label)
        bpy.data.actions.remove(seq)
        log("video", out_name, len(poses))

    sequence_video("LeftClick_Combo_x2", [("A_VT_Combo%d" % i, 1) for i in range(1, 5)] * 2, img_blue)
    sequence_video("RightClick_Guard_Idle_Walk", [("A_VT_Idle", 1), ("A_VT_Walk", 1)], img_blue, arms=guard_pose)
    # Guard close-ups from three sides (are the arms clear of the box?)
    scene.render.image_settings.media_type = "IMAGE" if hasattr(scene.render.image_settings, "media_type") else None
    scene.render.image_settings.file_format = "PNG"
    tex.image = img_blue
    assign(arm, actions["A_VT_Guard"]); scene.frame_set(1)
    for tag, loc in (("front", (2.6, -0.6, 1.5)), ("side", (0.4, -2.8, 1.4)), ("top", (1.6, -1.0, 2.9))):
        cam.location = loc
        cam.rotation_euler = (Vector((0.15, 0, 1.3)) - cam.location).to_track_quat("-Z", "Y").to_euler()
        txt_curve.body = "A_VT_Guard  " + tag
        scene.render.filepath = os.path.join(vids, "guard_%s.png" % tag)
        bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(floor, do_unlink=True)
    bpy.data.objects.remove(label, do_unlink=True)

for act in actions.values():
    act.use_fake_user = True      # keep the clips in the .blend
if tex:
    tex.image = img_red
assign(arm, None)
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(HERE, "SK_VT_Vending.blend"))
log("DONE")
