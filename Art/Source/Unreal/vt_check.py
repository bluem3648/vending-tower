"""Print sizes, pivots, skeletons and clip lengths of the imported art (read-only).
Run like vt_build_content.py."""
import unreal
eal = unreal.EditorAssetLibrary


def p(*a):
    msg = "[VTCHECK] " + " ".join(str(x) for x in a)
    unreal.log(msg)


def bounds_cm(box):
    mn, mx = box.min, box.max
    return ("size", [round(mx.x - mn.x), round(mx.y - mn.y), round(mx.z - mn.z)],
            "min", [round(mn.x), round(mn.y), round(mn.z)], "max", [round(mx.x), round(mx.y), round(mx.z)])


def sphere_bounds(b):
    o, e = b.origin, b.box_extent
    return ("size", [round(e.x * 2), round(e.y * 2), round(e.z * 2)], "min z", round(o.z - e.z), "center", [round(o.x), round(o.y)])


for path in eal.list_assets("/Game/VendingTower", recursive=True):
    a = unreal.load_asset(path)
    name = a.get_name()
    if isinstance(a, unreal.StaticMesh):
        tris = a.get_num_triangles(0) if hasattr(a, "get_num_triangles") else "?"
        sml = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
        ncol = "convex %d simple %d" % (sml.get_convex_collision_count(a), sml.get_simple_collision_count(a))
        mats = [m.get_name() if m else None for m in [a.get_material(i) for i in range(len(a.get_editor_property("static_materials")))]]
        p("SM", name, "tris", tris, "collision", ncol, *bounds_cm(a.get_bounding_box()), "mats", mats)
    elif isinstance(a, unreal.SkeletalMesh):
        skel = a.get_editor_property("skeleton")
        skel = skel or getattr(a, "skeleton", None)
        p("SK", name, "skeleton", skel.get_name() if skel else None, *sphere_bounds(a.get_bounds()), "imported", *sphere_bounds(a.get_imported_bounds()),
          "physics", a.get_editor_property("physics_asset").get_name() if a.get_editor_property("physics_asset") else None)
    elif isinstance(a, unreal.AnimSequence):
        skel = a.get_editor_property("skeleton")
        p("ANIM", name, "skeleton", skel.get_name() if skel else None, "len s", round(a.get_play_length(), 3),
          "frames", a.get_editor_property("number_of_sampled_keys") if hasattr(a, "number_of_sampled_keys") else "")
    elif isinstance(a, unreal.Skeleton):
        bones = [str(a.get_bone_name(i)) if hasattr(a, "get_bone_name") else "" for i in range(0)]
        p("SKEL", name)
p("DONE")
unreal.SystemLibrary.quit_editor()
