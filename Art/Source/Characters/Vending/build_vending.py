"""Build SK_VT_Vending and its animations from the Meshy downloads.

Run (from the repo root):
  blender --background --factory-startup --python Art/Source/Characters/Vending/build_vending.py

Inputs (meshy/):  rigged_red.fbx, rigged_red.glb, blue_static.glb, anims_30fps.fbx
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
    "Idle": "A_VT_Idle",
    "Casual_Walk_inplace": "A_VT_Walk",
    "Regular_Jump": "A_VT_Jump",
    "Right_Jab_from_Guard": "A_VT_Punch",
    "Boxing_Guard_Right_Straight_Kick": "A_VT_Kick",
    "Hit_Reaction": "A_VT_HitReact",
    "Chest_Pound_Taunt": "A_VT_Victory",
}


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

# Animations: take the actions from the Meshy animation file.
before = set(bpy.data.objects)
bpy.ops.import_scene.fbx(filepath=os.path.join(SRC, "anims_30fps.fbx"))
for o in set(bpy.data.objects) - before:
    bpy.data.objects.remove(o, do_unlink=True)
actions = {}
for act in list(bpy.data.actions):
    key = act.name.split("|")[-1]
    if key in CLIP_NAMES:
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

# ---------------------------------------------------------------- hit frames
scene = bpy.context.scene


def world_head(bone):
    pb = arm.pose.bones[bone]
    return arm.matrix_world @ pb.head


def reach_report(act, bone):
    assign(arm, act)
    best = None
    a0, a1 = (int(x) for x in act.frame_range)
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
    rng = jump_ranges.get(name) or tuple(int(x) for x in act.frame_range)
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
    bpy.data.objects.remove(floor, do_unlink=True)
    bpy.data.objects.remove(label, do_unlink=True)

for act in actions.values():
    act.use_fake_user = True      # keep the clips in the .blend
if tex:
    tex.image = img_red
assign(arm, None)
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(HERE, "SK_VT_Vending.blend"))
log("DONE")
