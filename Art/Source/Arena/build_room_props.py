"""Export the furniture that fills the rooms of L_Arena_Wide and L_Arena_Subway (Blender 5.3, headless).

  & "C:\\Program Files\\Blender Foundation\\Blender 5.3\\blender.exe" --background --factory-startup --python Art/Source/Arena/build_room_props.py

Reads Props/meshy/<key>.glb (made with Meshy, not in git) and writes Export/Room/SM_VT_Prop_<Key>.fbx + T_VT_Prop_<Key>_BaseColor.png.
Real size, pivot at the bottom centre, front toward +Y in Unreal.
"""
import bpy, os, sys
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True
import prop_mesh
import screens
OUT = os.path.join(HERE, "Export", "Room")
os.makedirs(OUT, exist_ok=True)
# key: height, depth, width in cm (None or missing keeps the model's own proportion)
SIZE = {"snackshelf": (200, None), "boxes": (120, None), "fridge": (200, None), "counter": (None, None, 160), "table": (75, None),
        "drum": (90, None), "lockers": (170, 60), "desk": (100, None), "sofa": (90, None), "cone": (70, None), "paint": (50, None),
        "plant": (70, None), "rack": (260, 90), "busseat": (120, None), "trash": (90, None),
        # subway station
        "infokiosk": (200, None), "ticketmachine": (200, None), "metalbench": (110, None), "arcade": (185, None), "claw": (210, None),
        "clothes": (165, None), "bookshelf": (230, None), "bakery": (120, 80), "cafe": (125, 80), "flowers": (170, None), "toilet": (85, None),
        "sink": (30, 60), "generator": (190, None), "cosmetics": (185, 45, 183), "foodcart": (230, 150)}
ONLY = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else SIZE      # "-- toilet sink" rebuilds just those

for key, (height, depth, *width) in SIZE.items():
    if key not in ONLY:
        continue
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=os.path.join(HERE, "Props", "meshy", key + ".glb"))
    meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    for o in meshes:
        o.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    if len(meshes) > 1:
        bpy.ops.object.join()
    ob = bpy.context.view_layer.objects.active
    bpy.ops.object.parent_clear(type="CLEAR_KEEP_TRANSFORM")
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    vs = [v.co for v in ob.data.vertices]
    mn = Vector([min(v[i] for v in vs) for i in range(3)])
    mx = Vector([max(v[i] for v in vs) for i in range(3)])
    f = height / 100 / (mx.z - mn.z) if height else width[0] / 100 / (mx.x - mn.x)
    fy = depth / 100 / (mx.y - mn.y) if depth else f
    fx = width[0] / 100 / (mx.x - mn.x) if width else f
    ob.data.transform(Matrix.Diagonal((fx, fy, f, 1)) @ Matrix.Translation(-Vector(((mn.x + mx.x) / 2, (mn.y + mx.y) / 2, mn.z))))
    name = "SM_VT_Prop_" + key.capitalize()
    ob.name = ob.data.name = name
    mat = ob.active_material
    img = next(n.image for n in mat.node_tree.nodes if n.type == "TEX_IMAGE" and n.image)
    if key in screens.ON:
        prop_mesh.add_screen(ob.data, *screens.ON[key])
    prop_mesh.repair(ob.data, key, img)
    img.scale(1024, 1024)
    img.filepath_raw = os.path.join(OUT, "T_VT_Prop_%s_BaseColor.png" % key.capitalize())
    img.file_format = "PNG"
    img.save()
    mat.name = "M_" + name
    for o in bpy.data.objects:
        o.select_set(o == ob)
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, name + ".fbx"), use_selection=True, object_types={"MESH"},
                             apply_scale_options="FBX_SCALE_NONE", mesh_smooth_type="FACE", path_mode="STRIP")
    print("[VT]", key, [round(d * 100) for d in ((mx.x - mn.x) * fx, (mx.y - mn.y) * fy, (mx.z - mn.z) * f)], len(ob.data.polygons))
