"""Populate L_MainMenu background naturally with existing Vending Tower props.

Safe to re-run: deletes any previous actors in folder 'TitleBg' before respawning.
Also raises Title_Road top 1.5cm above Title_Grass to eliminate Z-fighting.
"""
import unreal

les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

PROPS = "/Game/VendingTower/Maps/Art/Props"
SURFACES = "/Game/VendingTower/Maps/Art/Surfaces"
ITEMS = "/Game/VendingTower/Items/Art"

MESH_CACHE = {}
MAT_CACHE = {}


def load_mesh(path):
    if path not in MESH_CACHE:
        MESH_CACHE[path] = unreal.load_asset(path)
    return MESH_CACHE[path]


def load_mat(path):
    if path not in MAT_CACHE:
        MAT_CACHE[path] = unreal.load_asset(path)
    return MAT_CACHE[path]


def spawn_prop(label, prop_name, x, y, yaw, sx, sy, sz, z=0.0):
    mesh = load_mesh(f"{PROPS}/SM_VT_Prop_{prop_name}.SM_VT_Prop_{prop_name}")
    if not mesh:
        unreal.log_warning(f"[VT-MenuBg] Missing prop mesh: {prop_name}")
        return None
    a = eas.spawn_actor_from_class(
        unreal.StaticMeshActor,
        unreal.Vector(float(x), float(y), float(z)),
        unreal.Rotator(roll=0.0, pitch=0.0, yaw=float(yaw)),
    )
    a.set_actor_label(f"TitleBg_{label}")
    # SM_VT_Prop_* are normalized to 100x100x100cm with bottom-center pivot
    a.set_actor_scale3d(unreal.Vector(float(sx) / 100.0, float(sy) / 100.0, float(sz) / 100.0))
    c = a.static_mesh_component
    c.set_static_mesh(mesh)
    mat = load_mat(f"{PROPS}/MI_VT_Prop_{prop_name}.MI_VT_Prop_{prop_name}")
    if mat:
        c.set_material(0, mat)
    c.set_collision_profile_name("NoCollision")
    a.set_folder_path("TitleBg")
    return a


def spawn_bush(label, x, y, yaw, width, height):
    """Sink a Tree prop so only its lush leafy crown reads as a natural shrub (avoids broken Hedge material)."""
    sz = height * 2.45
    z = -height * 1.45
    return spawn_prop(label, "Tree", x, y, yaw, width, width * 0.92, sz, z=z)


def spawn_shape(label, shape_name, mat_path, x, y, z, yaw, sx, sy, sz):
    mesh = load_mesh(f"/Engine/BasicShapes/{shape_name}.{shape_name}")
    mat = load_mat(mat_path)
    a = eas.spawn_actor_from_class(
        unreal.StaticMeshActor,
        unreal.Vector(float(x), float(y), float(z)),
        unreal.Rotator(roll=0.0, pitch=0.0, yaw=float(yaw)),
    )
    a.set_actor_label(f"TitleBg_{label}")
    a.set_actor_scale3d(unreal.Vector(float(sx) / 100.0, float(sy) / 100.0, float(sz) / 100.0))
    c = a.static_mesh_component
    c.set_static_mesh(mesh)
    if mat:
        c.set_material(0, mat)
    c.set_collision_profile_name("NoCollision")
    a.set_folder_path("TitleBg")
    return a


def spawn_item(label, kind, design_idx, x, y, z, yaw, scale=1.0):
    mesh = load_mesh(f"{ITEMS}/SM_VT_Item_{kind}.SM_VT_Item_{kind}")
    mat = load_mat(f"{ITEMS}/MI_VT_Item_{kind}_{design_idx:02d}.MI_VT_Item_{kind}_{design_idx:02d}")
    if not mesh:
        return None
    a = eas.spawn_actor_from_class(
        unreal.StaticMeshActor,
        unreal.Vector(float(x), float(y), float(z)),
        unreal.Rotator(roll=0.0, pitch=0.0, yaw=float(yaw)),
    )
    a.set_actor_label(f"TitleBg_{label}")
    a.set_actor_scale3d(unreal.Vector(scale, scale, scale))
    c = a.static_mesh_component
    c.set_static_mesh(mesh)
    if mat:
        c.set_material(0, mat)
    c.set_collision_profile_name("NoCollision")
    a.set_folder_path("TitleBg")
    return a


def fix_road_zfighting(actors_by_label):
    grass = actors_by_label.get("Title_Grass")
    road = actors_by_label.get("Title_Road")
    if not grass or not road:
        return
    gc, ge = grass.get_actor_bounds(False)
    grass_top = gc.z + ge.z
    road_local_top = road.static_mesh_component.get_local_bounds()[1].z
    loc = road.get_actor_location()
    road_top = grass_top + 1.5
    loc.z = road_top - road_local_top * road.get_actor_scale3d().z
    road.set_actor_location(loc, False, False)
    unreal.log(f"[VT-MenuBg] Raised Title_Road top to {road_top:.2f} (grass top {grass_top:.2f})")


def main():
    if not les.load_level("/Game/VendingTower/Maps/L_MainMenu"):
        raise RuntimeError("Could not load L_MainMenu")

    removed = 0
    for a in list(eas.get_all_level_actors()):
        if a.get_actor_label().startswith("TitleBg_"):
            eas.destroy_actor(a)
            removed += 1
    if removed:
        unreal.log(f"[VT-MenuBg] Removed {removed} previous TitleBg actors")

    by_label = {a.get_actor_label(): a for a in eas.get_all_level_actors()}
    fix_road_zfighting(by_label)

    # Expand ground gently so no cliff edge shows on either side
    if "Title_Grass" in by_label:
        by_label["Title_Grass"].set_actor_scale3d(unreal.Vector(160.0, 160.0, 1.0))

    # --- 1. Soft rolling grassy hills (uses MI_VT_WorldGround_Grass so Metal SM6 renders lush green!) ---
    grass_mat = f"{SURFACES}/MI_VT_WorldGround_Grass.MI_VT_WorldGround_Grass"
    hills = [
        ("Hill_0", 4200, -1000, -340,  12, 3400, 4400, 1450),
        ("Hill_1", 4350,  1450, -300, -10, 3600, 5000, 1680),
        ("Hill_2", 3450,  3450, -320,  25, 3200, 4400, 1520),
        ("Hill_3", 1450,  4200, -310,  72, 3000, 4800, 1550),
        ("Hill_4", 3650, -3000, -360, -18, 3000, 4200, 1300),
    ]
    for label, x, y, z, yaw, sx, sy, sz in hills:
        spawn_shape(label, "Sphere", grass_mat, x, y, z, yaw, sx, sy, sz)

    # --- 2. Natural neighborhood shopping street & cozy park ---
    # Store already sits at (1700, -100) facing -X. Keep its front doorway clear!
    spawn_prop("Shop_Right1",    "Shop",      1920,  960, 180, 620, 660, 440)
    spawn_prop("Stall_Plaza",    "Stall",     1420,  440, 168, 285, 205, 245)
    spawn_prop("Kiosk_Right",    "Kiosk",     1590, 1980, 195, 240, 240, 285)
    spawn_prop("Shop_Back1",     "Shop",      2760,  520, 180, 740, 780, 580)
    spawn_prop("Store_Back2",    "Store",     2820, 1660, 178, 720, 960, 520)
    spawn_prop("Container_Back", "Container", 2520, 2600,  90, 640, 260, 275)
    spawn_prop("Cabin_FarLeft",  "Cabin",     2460, -820, 165, 360, 280, 290)

    # Vending machines neatly flanking the store's RIGHT side (door stays wide open!)
    spawn_prop("Vending_Side1",  "Vending",   1315,  245, 180,  90, 100, 190)
    spawn_prop("Vending_Side2",  "Vending",   1315,  140, 180,  90, 100, 190)

    # Delivery truck parked farther down the street, completely clear of the Gazebo arches
    spawn_prop("Truck_Street",   "Truck",      980, 3450, -88, 540, 240, 280)

    # Right-side park gazebo (clean breathing room around it)
    spawn_prop("Gazebo_Park",    "Gazebo",     420, 1480,  22, 400, 400, 335)

    # Street & park benches
    spawn_prop("Bench_Sidewalk", "Bench",     1275,  -40,  90, 160,  55,  50)
    spawn_prop("Bench_Park1",    "Bench",      515,  960, 102, 165,  55,  50)
    spawn_prop("Bench_Park2",    "Bench",      165, 1210,  42, 160,  55,  50)

    # Subtle grounded crates/pallets near stall, shop, and left corner
    spawn_prop("Crate_Stall1",   "Crate",     1335,  670,  16,  86,  86,  80)
    spawn_prop("Crate_Stall2",   "Crate",     1415,  730, -10,  68,  68,  65)
    spawn_prop("Pallets_Shop",   "Pallets",   1510, 1120,  92, 130, 110,  22)
    spawn_prop("Crate_Left2",    "Crate",      210, -645,  32,  78,  78,  72)
    spawn_prop("Pallets_Left",   "Pallets",    335, -670, -18, 120, 100,  20)

    # Small stray drink props grounding the stacked soda tower
    spawn_item("StrayCan_1",   "Can",   2, 485, 645, 0.0,  28, 0.62)
    spawn_item("StraySnack_1", "Snack", 1, 370, 625, 0.0, -22, 0.58)

    # --- 3. Lush green bushes (sunk Tree crowns) along sidewalk, park & foreground edge ---
    bushes = [
        # Sidewalk edge bushes (replaces gray blocks!)
        ("Bush_SW1",  1295,  885,  24, 240, 105),
        ("Bush_SW2",  1295, 1060, 145, 200,  86),
        ("Bush_SW3",  1310, 1445,  72, 235, 100),
        ("Bush_SW4",  1300, 1620, 210, 195,  82),
        # Around gazebo & right park corner
        ("Bush_Pk1",   475, 1140,  18, 220,  92),
        ("Bush_Pk2",   305, 1245, 130, 185,  78),
        ("Bush_Pk3",   145, 1525,  65, 230,  96),
        ("Bush_Pk4",   715, 1740, 180, 250, 105),
        ("Bush_Pk5",   920, 1795,  45, 210,  88),
        # Soft corner bush behind left side of store/crate
        ("Bush_L1",   1310, -560,  38, 230,  95),
        ("Bush_L2",    960, -685, 112, 200,  84),
        # Tiny foreground framing tufts at far right/left edges only
        ("Bush_FG_R",  -60,  835,  55, 165,  68),
        ("Bush_FG_R2",  80,  970, 160, 145,  60),
    ]
    for label, x, y, yaw, w, h in bushes:
        spawn_bush(label, x, y, yaw, w, h)

    # --- 4. Clustered natural trees (varied heights/rotations, NOT an even picket fence) ---
    trees = [
        # Cluster behind store (calm left-side frame behind UI text)
        ("Tree_StoreBackL", 2320, -620,  35, 490, 490, 760),
        ("Tree_StoreBackC", 2420,  110, 115, 420, 420, 660),
        ("Tree_FarLeft1",   1760, -980,  62, 470, 470, 720),
        ("Tree_FarLeft2",   1280,-1120, 195, 390, 390, 600),
        # Natural grove framing the gazebo & right park (leaves blue sky gap behind fighters & soda stack!)
        ("Tree_Park1",       190, 1760,  48, 520, 520, 810),
        ("Tree_Park2",       640, 1940, 140, 460, 460, 720),
        ("Tree_Park3",      1180, 2140,  22, 410, 410, 630),
        ("Tree_Park4",      1860, 2240, 210, 500, 500, 780),
        ("Tree_Park5",      2360, 1340, 160, 460, 460, 720),
        ("Tree_ShopSide",   2120,  580,  75, 410, 410, 640),
        # Distant skyline grove breaking up horizon smoothly
        ("Tree_Sky1",       3180, -240, 125, 580, 580, 900),
        ("Tree_Sky2",       3320, 1080,  40, 620, 620, 960),
        ("Tree_Sky3",       3050, 2250, 200, 580, 580, 890),
        ("Tree_Sky4",       2680, 3050,  95, 560, 560, 850),
    ]
    for label, x, y, yaw, sx, sy, sz in trees:
        spawn_prop(label, "Tree", x, y, yaw, sx, sy, sz)

    if not les.save_current_level():
        raise RuntimeError("Failed to save L_MainMenu")
    unreal.log("[VT-MenuBg] Saved L_MainMenu with polished natural background!")


if __name__ == "__main__":
    main()
