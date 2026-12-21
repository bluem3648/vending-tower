"""Top-down and perspective preview of arena_layout.json (Blender, no Unreal needed).

  blender --background --factory-startup --python Art/Source/Arena/preview_arena.py
"""
import bpy, json, os, math
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
L = json.load(open(os.path.join(HERE, "arena_layout.json"), encoding="utf-8"))
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
mats = {}
for k, rgb in L["colors"].items():
    m = bpy.data.materials.new(k); m.diffuse_color = (*rgb, 1); mats[k] = m
green = bpy.data.materials.new("start"); green.diffuse_color = (0.1, 1.0, 0.2, 1)

for b in L["boxes"]:
    if b.get("hidden"):
        continue
    sx, sy, sz = (v / 100 for v in b["s"])
    bpy.ops.mesh.primitive_cube_add(size=1, location=(b["c"][0] / 100, b["c"][1] / 100, b["z"] / 100 + sz / 2))
    ob = bpy.context.object; ob.scale = (sx, sy, sz); ob.name = b["name"]
    ob.data.materials.append(mats[b["color"]])
for p in L["player_starts"]:
    bpy.ops.mesh.primitive_cone_add(radius1=0.6, depth=1.8, location=(p["c"][0] / 100, p["c"][1] / 100, 0.9))
    bpy.context.object.data.materials.append(green)
    bpy.ops.mesh.primitive_cube_add(size=1, location=(p["c"][0] / 100 + math.cos(math.radians(p["yaw"])) * 1.2,
                                                      p["c"][1] / 100 + math.sin(math.radians(p["yaw"])) * 1.2, 0.2))
    bpy.context.object.scale = (0.8, 0.3, 0.3)
    bpy.context.object.rotation_euler.z = math.radians(p["yaw"])
    bpy.context.object.data.materials.append(green)

scene.render.engine = "BLENDER_WORKBENCH"
scene.display.shading.light = "STUDIO"
scene.display.shading.color_type = "MATERIAL"
scene.display.shading.show_shadows = True
scene.render.resolution_x = scene.render.resolution_y = 1100
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); scene.collection.objects.link(cam); scene.camera = cam
for label, loc, target, ortho in (("top", (0, 0, 80), (0, 0, 0), L.get("size_cm", 4000) / 100 + 4), ("persp", (-52, -44, 40), (0, 0, 0), None),
                                     ("persp2", (46, 40, 22), (-2, -2, 0), None)):
    cam.location = loc
    cam.rotation_euler = (Vector(target) - Vector(loc)).to_track_quat("-Z", "X" if label == "top" else "Y").to_euler()
    cam.data.type = "ORTHO" if ortho else "PERSP"
    if ortho:
        cam.data.ortho_scale = ortho
    else:
        cam.data.lens = 30
    scene.render.filepath = os.path.join(HERE, "preview_arena_%s.png" % label)
    bpy.ops.render.render(write_still=True)
print("[VT] DONE")
