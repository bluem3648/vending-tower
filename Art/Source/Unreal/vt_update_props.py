"""Bring every prop of Art/Source/Arena/Export (and Export/Room) into Unreal again, in place. The maps are not opened.

VT_PROPS=Shop,Store brings only these outdoor props (and the window pictures).
Run after build_arena_art.py / build_room_props.py:  UnrealEditor-Cmd <uproject> -ExecutePythonScript=<this file>
"""
import os
import sys
import unreal
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
import vt_build_room_art as room

SRC = os.path.dirname(room.EXP)
eal, mel = room.eal, room.mel
only = [k for k in os.environ.get("VT_PROPS", "").split(",") if k]
done = {} if only else room.furniture()
room.glass()
window = room.windows()
for f in sorted(os.listdir(SRC)):
    if not (f.startswith("SM_VT_Prop_") and f.endswith(".fbx")):
        continue
    key = f[len("SM_VT_Prop_"):-4]
    if only and key not in only:
        continue
    o = unreal.FbxImportUI()
    o.import_materials = o.import_textures = o.automated_import_should_detect_type = False
    o.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    o.static_mesh_import_data.combine_meshes = True
    o.static_mesh_import_data.auto_generate_collision = False
    room.keep_normals(o)
    out = []
    for name, ext, options in ((f[:-4], ".fbx", o), ("T_VT_Prop_%s_BaseColor" % key, ".png", None)):
        t = unreal.AssetImportTask()
        t.filename, t.destination_path, t.destination_name = os.path.join(SRC, name + ext), room.ART + "/Props", name
        t.automated = t.replace_existing = True
        t.options = options
        room.tools.import_asset_tasks([t])
        out.append(unreal.load_asset(room.ART + "/Props/" + name))
    mesh, tex = out
    mi = unreal.load_asset(room.ART + "/Props/MI_VT_Prop_" + key)      # the materials keep their settings
    mel.set_material_instance_texture_parameter_value(mi, "BaseColor", tex)
    for i, slot in enumerate(mesh.static_materials):
        mesh.set_material(i, window if str(slot.material_slot_name) == "Window" else mi)
    mesh.get_editor_property("body_setup").set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    for a in (tex, mi, mesh):
        eal.save_loaded_asset(a)
    done[key.lower()] = mesh
for key, mesh in sorted(done.items()):
    b = mesh.get_bounding_box()
    unreal.log("[VT] prop %-14s %4d x %4d x %4d cm, %6d tris, slots %s" % (
        key, b.max.x - b.min.x, b.max.y - b.min.y, b.max.z - b.min.z, mesh.get_num_triangles(0), [str(s.material_slot_name) for s in mesh.static_materials]))
