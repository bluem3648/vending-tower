"""Review video of the crane: the hook swings +-60cm every 1.6s (docs: CranePawn
SwingAmplitude / SwingPeriod), drops a can, a new one hangs after 0.8s (ReloadDelay).

  blender --background --factory-startup --python Art/Source/Crane/render_crane_video.py
Needs SM_VT_Crane.blend (build_crane.py) and ../Items/SM_VT_Items.blend (build_items.py).
Writes Export/Videos/Crane_Swing_Drop.mp4 (for review, not for the repo).
"""
import bpy, os, math
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "Export", "Videos")
os.makedirs(OUT, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene


def append(blend, name):
    with bpy.data.libraries.load(blend, link=False) as (src, dst):
        dst.objects = [name]
    ob = dst.objects[0]
    scene.collection.objects.link(ob)
    return ob


arm = append(os.path.join(HERE, "SM_VT_Crane.blend"), "SM_VT_Crane_Arm")
hook = append(os.path.join(HERE, "SM_VT_Crane.blend"), "SM_VT_Crane_Hook")
items_blend = os.path.join(HERE, "..", "Items", "SM_VT_Items.blend")
FPS, AMP, PERIOD, RELOAD = 30, 0.6, 1.6, 0.8
TOWER_TOP = -2.5            # crane Z = tower top + 250cm (CraneClearance)
scene.render.fps = FPS

# a small tower to drop onto
bpy.ops.mesh.primitive_cube_add(size=1, location=(0, 0, TOWER_TOP - 0.6))
tower = bpy.context.object; tower.scale = (0.9, 0.9, 1.2)
tower.data.materials.append(bpy.data.materials.new("tower"))
tower.data.materials[0].diffuse_color = (0.75, 0.72, 0.66, 1)

# drop when the hook passes the center (every half period) so the items stack
drops = [(int(1.6 * FPS), "SM_VT_Item_Can"), (int(3.2 * FPS), "SM_VT_Item_Snack"),
         (int(4.8 * FPS), "SM_VT_Item_PetBottle")]
end = int(6.4 * FPS)
scene.frame_start, scene.frame_end = 1, end


def hook_y(f):
    return AMP * math.sin(2 * math.pi * (f / FPS) / PERIOD)


for f in range(1, end + 1):
    hook.location = (0, hook_y(f), 0)
    hook.keyframe_insert("location", frame=f)

stack_z = TOWER_TOP
prev_drop = -10 ** 6
for i, (fd, name) in enumerate(drops):
    it = append(items_blend, name)
    it.name = "%s_%d" % (name, i)
    h = max((it.matrix_world @ Vector(c)).z for c in it.bound_box)
    appear = prev_drop + int(RELOAD * FPS) if i else 1
    y0 = hook_y(fd)
    land = None
    for f in range(1, end + 1):
        if f < appear:
            it.hide_render = True; it.keyframe_insert("hide_render", frame=f)
            continue
        it.hide_render = False; it.keyframe_insert("hide_render", frame=f)
        if f <= fd:
            loc = (0, hook_y(f), -h - 0.02)          # hangs right under the claw tip (pivot)
        else:
            t = (f - fd) / FPS
            z = -h - 0.02 - 0.5 * 9.8 * t * t
            if z <= stack_z:
                z = stack_z
                land = land or f
            loc = (0, y0, z)
        it.location = loc
        it.keyframe_insert("location", frame=f)
    stack_z += h
    prev_drop = fd

scene.render.engine = "BLENDER_WORKBENCH"
scene.display.shading.light = "STUDIO"
scene.display.shading.color_type = "TEXTURE"
scene.display.shading.show_shadows = True
scene.world = bpy.data.worlds.new("w"); scene.world.color = (0.82, 0.84, 0.88)
scene.render.resolution_x, scene.render.resolution_y = 960, 720
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); scene.collection.objects.link(cam); scene.camera = cam
cam.location = (8.5, -1.6, 0.2)
cam.rotation_euler = (Vector((0, 0, -0.9)) - cam.location).to_track_quat("-Z", "Y").to_euler()
cam.data.lens = 35
r = scene.render
try:
    r.image_settings.media_type = "VIDEO"
except (AttributeError, TypeError):
    pass
r.image_settings.file_format = "FFMPEG"
r.ffmpeg.format = "MPEG4"; r.ffmpeg.codec = "H264"; r.ffmpeg.constant_rate_factor = "HIGH"
r.filepath = os.path.join(OUT, "Crane_Swing_Drop.mp4")
bpy.ops.render.render(animation=True)
print("[VT] DONE")
