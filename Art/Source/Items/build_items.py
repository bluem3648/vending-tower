"""Build the 4 stackable items and their color variants (docs/03-3D-아트.md section 2).

Run (from the repo root):
  blender --background --factory-startup --python Art/Source/Items/build_items.py

Inputs (meshy/): <Type>_01.glb .. <Type>_04.glb and <Type>_0N_base_color.png.
  _01 is the generated model, _02.._04 are Meshy retextures of the same mesh and UVs.
Outputs (Export/):
  SM_VT_Item_<Type>.fbx                    one mesh per type, sized to the doc table,
                                           pivot at bottom center, front (label) = +X,
                                           with a UCX_ collision (box for Snack, hull otherwise)
  T_VT_Item_<Type>_0N_BaseColor.png        one texture per design; same UVs, so any
                                           design works on the mesh (MI_VT_Item_<Type>_0N)
  preview_items.png
"""
import bpy, bmesh, os, glob, math, shutil
from mathutils import Vector, Matrix

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "meshy")
OUT = os.path.join(HERE, "Export")
os.makedirs(OUT, exist_ok=True)

# name: (width Y, depth X, height Z) in cm, collision kind
SPEC = {
    "Can": ((40, 40, 50), "hull"),
    "Snack": ((70, 50, 25), "box"),
    "PetBottle": ((30, 30, 80), "hull"),
    "GlassBottle": ((30, 30, 75), "hull"),
}

MAX_TRIS = 1500
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene


def import_glb(path):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    new = [o for o in bpy.data.objects if o not in before]
    meshes = [o for o in new if o.type == "MESH"]
    bpy.ops.object.select_all(action="DESELECT")
    for o in meshes:
        o.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    if len(meshes) > 1:
        bpy.ops.object.join()
    ob = bpy.context.view_layer.objects.active
    bpy.ops.object.parent_clear(type="CLEAR_KEEP_TRANSFORM")
    for o in new:
        if o != ob and o.name in bpy.data.objects:
            bpy.data.objects.remove(o, do_unlink=True)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    return ob


def normalize(ob, dims_cm):
    """Turn the front (-Y from glTF) to +X, then fit the doc box exactly with the
    pivot at the bottom center."""
    me = ob.data
    me.transform(Matrix.Rotation(math.radians(90), 4, "Z"))
    vs = [v.co for v in me.vertices]
    mn = Vector((min(v.x for v in vs), min(v.y for v in vs), min(v.z for v in vs)))
    mx = Vector((max(v.x for v in vs), max(v.y for v in vs), max(v.z for v in vs)))
    w, d, h = (c / 100 for c in dims_cm)
    size = mx - mn
    S = Matrix.Diagonal((d / size.x, w / size.y, h / size.z, 1))
    T = Matrix.Translation((-(mn.x + mx.x) / 2, -(mn.y + mx.y) / 2, -mn.z))
    me.transform(S @ T)
    me.update()
    return size


def collision(ob, kind):
    name = "UCX_" + ob.name + "_00"
    bm = bmesh.new()
    if kind == "box":
        vs = [v.co for v in ob.data.vertices]
        mn = Vector((min(v.x for v in vs), min(v.y for v in vs), min(v.z for v in vs)))
        mx = Vector((max(v.x for v in vs), max(v.y for v in vs), max(v.z for v in vs)))
        r = bmesh.ops.create_cube(bm, size=1.0)
        bmesh.ops.transform(bm, matrix=Matrix.Translation((mn + mx) / 2) @ Matrix.Diagonal((*(mx - mn), 1)), verts=r["verts"])
    else:
        # 16-sided hull of the silhouette: rings at a few heights, radius from the mesh
        vs = [v.co for v in ob.data.vertices]
        h = max(v.z for v in vs)
        rings = []
        for t in (0.0, 0.5, 0.75, 1.0):
            z0, z1 = h * max(t - 0.12, 0), h * min(t + 0.12, 1)
            band = [v for v in vs if z0 <= v.z <= z1] or vs
            r = max(math.hypot(v.x, v.y) for v in band)
            rings.append((h * t, r))
        pts = []
        for z, r in rings:
            for k in range(16):
                a = 2 * math.pi * k / 16
                pts.append(bm.verts.new((r * math.cos(a), r * math.sin(a), z)))
        bmesh.ops.convex_hull(bm, input=pts)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me); bm.free()
    col = bpy.data.objects.new(name, me)
    scene.collection.objects.link(col)
    col.display_type = "WIRE"
    col.hide_render = True
    return col


def tris(ob):
    return sum(len(p.vertices) - 2 for p in ob.data.polygons)


lineup = []
for row, (kind, (dims, ckind)) in enumerate(SPEC.items()):
    files = sorted(glob.glob(os.path.join(SRC, kind + "_0*.glb")))
    base = None
    for i, path in enumerate(files):
        var = os.path.splitext(os.path.basename(path))[0]            # Can_02
        ob = import_glb(path)
        raw = normalize(ob, dims)
        tex_src = os.path.join(SRC, var + "_base_color.png")
        tex_dst = os.path.join(OUT, "T_VT_Item_%s_BaseColor.png" % var)
        shutil.copyfile(tex_src, tex_dst)
        if i == 0:
            base = ob
            if tris(ob) > MAX_TRIS:                     # doc limit: items <= 1,500 tri
                mod = ob.modifiers.new("dec", "DECIMATE")
                mod.ratio = (MAX_TRIS - 40) / tris(ob)
                bpy.context.view_layer.objects.active = ob
                bpy.ops.object.modifier_apply(modifier=mod.name)
            ob.name = ob.data.name = "SM_VT_Item_" + kind
            for slot in ob.material_slots:
                slot.material.name = "M_VT_Item"
            col = collision(ob, ckind)
            bpy.ops.object.select_all(action="DESELECT")
            ob.select_set(True); col.select_set(True)
            bpy.context.view_layer.objects.active = ob
            bpy.ops.export_scene.fbx(
                filepath=os.path.join(OUT, ob.name + ".fbx"), use_selection=True,
                object_types={"MESH"}, apply_scale_options="FBX_SCALE_NONE",
                mesh_smooth_type="FACE", path_mode="STRIP")
            print("[VT] export", ob.name, "tris", tris(ob), "raw size m", tuple(round(c, 3) for c in raw),
                  "collision", ckind, tris(col))
        else:
            print("[VT] variant", var, tris(ob), "(preview only; the texture goes on the base mesh)")
        ob.location = (0, (i - 1.5) * 0.9, 0)
        ob.location.x = -row * 1.2
        lineup.append(ob)
    for o in scene.objects:
        if o.name.startswith("UCX_"):
            o.hide_viewport = True

# preview of every design
scene.render.engine = "BLENDER_WORKBENCH"
scene.display.shading.light = "STUDIO"
scene.display.shading.color_type = "TEXTURE"
scene.render.resolution_x, scene.render.resolution_y = 1000, 900
scene.render.film_transparent = True
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
scene.collection.objects.link(cam); scene.camera = cam
cam.data.type = "ORTHO"; cam.data.ortho_scale = 5.2
cam.location = (5.0, 0, 4.2)
cam.rotation_euler = (Vector((-1.8, 0, 0.2)) - cam.location).to_track_quat("-Z", "Y").to_euler()
scene.render.filepath = os.path.join(OUT, "preview_items.png")
bpy.ops.render.render(write_still=True)
bpy.data.objects.remove(cam, do_unlink=True)
for o in lineup:
    o.location = (0, 0, 0) if o.name.startswith("SM_VT_") else o.location
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(HERE, "SM_VT_Items.blend"))
print("[VT] DONE")
