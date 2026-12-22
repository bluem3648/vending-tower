"""Build L_Arena_Wide: a wider (80m) blockout version of L_Arena to try out. L_Arena itself is never changed.

  UnrealEditor-Cmd.exe VendingTower.uproject -ExecutePythonScript="<repo>/Art/Source/Unreal/vt_build_arena_wide.py" -unattended -nosplash -nullrhi

Copies L_Arena, pushes the outer walls from 32m to 40m, replaces the four closed shops with
walk-in ones, moves the props that left gaps too narrow for a character (capsule radius 50),
and adds the new structures as plain boxes (no art yet). Units cm; doors are 180cm or wider.
To rebuild, delete L_Arena_Wide.umap and run it again: edit this file, not the map.
"""
import math
import unreal

SRC, DST = "/Game/VendingTower/Maps/L_Arena", "/Game/VendingTower/Maps/L_Arena_Wide"
OLD, H = 3200, 4000
eal = unreal.EditorAssetLibrary
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
V = unreal.Vector
CUBE = unreal.load_asset("/Engine/BasicShapes/Cube")

if eal.does_asset_exist(DST):
    raise RuntimeError("delete Content/VendingTower/Maps/L_Arena_Wide.umap first, then run this again")
if not levels.new_level_from_template(DST, SRC):
    raise RuntimeError("could not copy " + SRC)
by = {a.get_actor_label(): a for a in actors.get_all_level_actors()}
made = []


def box(name, x0, y0, z0, x1, y1, z1, color, build=False):
    a = actors.spawn_actor_from_class(unreal.StaticMeshActor, V((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2))
    a.set_actor_label(name)
    a.set_folder_path("Wide/" + name.split("_")[0])
    a.set_actor_scale3d(V((x1 - x0) / 100, (y1 - y0) / 100, (z1 - z0) / 100))
    c = a.static_mesh_component
    c.set_static_mesh(CUBE)
    c.set_material(0, unreal.load_asset("/Game/VendingTower/Maps/Blockout/MI_VT_Blockout_" + color))
    if build:
        a.tags = ["Buildable"]
    made.append(name)
    return a


def room(name, x0, y0, x1, y1, doors, z=0, h=320, t=20, door_h=240, color="Building", roof="Roof"):
    """Walk-in room. doors: (side, centre, width); N/S = +Y/-Y, E/W = +X/-X. A lintel closes the wall over each door."""
    box(name + "_Roof", x0, y0, z + h, x1, y1, z + h + 20, roof, True)
    for side in "NSEW":
        cuts = sorted((c - w / 2, c + w / 2) for s, c, w in doors if s == side)
        lo, hi = (y0, y1) if side in "EW" else (x0, x1)

        def wall(tag, a, b, za, zb):
            if b - a < 1 or zb - za < 1:
                return
            n = "%s_%s%s" % (name, side, tag)
            if side == "W": box(n, x0, a, za, x0 + t, b, zb, color)
            if side == "E": box(n, x1 - t, a, za, x1, b, zb, color)
            if side == "S": box(n, a, y0, za, b, y0 + t, zb, color)
            if side == "N": box(n, a, y1 - t, za, b, y1, zb, color)
        p = lo
        for i, (a, b) in enumerate(cuts):
            wall(i, p, a, z, z + h)
            wall("%d_Lintel" % i, a, b, z + door_h, z + h)
            p = b
        wall(len(cuts), p, hi, z, z + h)


def stairs(name, x0, y0, x1, y1, d, z, top):
    """Solid 40cm steps filling the footprint, climbing toward d = '+x' or '+y'."""
    n = round(((x1 - x0) if d == "+x" else (y1 - y0)) / 40)
    for i in range(n):
        zt = z + (top - z) * (i + 1) / n
        if d == "+x": box("%s_%02d" % (name, i), x0 + 40 * i, y0, z, x0 + 40 * (i + 1), y1, zt, "Stairs")
        else: box("%s_%02d" % (name, i), x0, y0 + 40 * i, z, x1, y0 + 40 * (i + 1), zt, "Stairs")


def posts(name, xs, ys, top, half=15, color="Scaffold", z=0, skip=()):
    for i, x in enumerate(xs):
        for j, y in enumerate(ys):
            if (i, j) not in skip:
                box("%s_%d%d" % (name, i, j), x - half, y - half, z, x + half, y + half, top, color)


# ------------------------------------------------------------------ what changes in the copy
def drop(prefix, keep=()):
    for n in [n for n in by if n.startswith(prefix) and not n.endswith(keep)]:
        actors.destroy_actor(by.pop(n))


def shift(prefix, dx, dy):
    found = [a for n, a in by.items() if n.startswith(prefix)]
    if not found:
        raise RuntimeError("missing " + prefix)
    for a in found:
        a.set_actor_location(a.get_actor_location() + V(dx, dy, 0), False, False)


def place(prefix, x, y):
    for a in [a for n, a in by.items() if n.startswith(prefix)]:
        p = a.get_actor_location()
        a.set_actor_location(V(x, y, p.z), False, False)
        a.add_actor_world_rotation(unreal.Rotator(roll=0, pitch=0, yaw=90), False, False)


def show(prefix):      # draw the blockout cubes again where the merged art no longer matches
    for n, a in by.items():
        if n.startswith(prefix):
            a.set_actor_hidden_in_game(False)
            a.static_mesh_component.set_editor_property("hidden_in_game", False)
            a.static_mesh_component.set_visibility(True)


for i in "1234":
    drop("Market_Shop_" + i, keep=("_Awning",))
for n in ("SM_VT_Arena_Wall", "SM_VT_Arena_ContainerOpen", "SM_VT_Arena_Hedge"):
    drop(n)
shift("Yard_Container_08", -100, 0)
shift("Yard_Container_09", -100, -100)
shift("Yard_Pallets_4", -80, 0)
shift("Park_Bench_0", 0, -100)
shift("Constr_OpenContainer", -80, 0)
shift("Yard_OpenContainer_07", 0, 100)
shift("Market_Stall_4", 0, 60)
shift("Park_Hedge_3", 0, 60)
place("Market_Truck", 2600, -3600)
place("Yard_Container_06", -3500, -700)
for p in ("Yard_OpenContainer", "Constr_OpenContainer", "Park_Hedge"):
    show(p)

# The gazebo model has a railing under low eaves, so nobody could get in: plain posts and roof instead.
drop("Park_Gazebo_Roof_Art")
show("Park_Gazebo")
for n, a in by.items():
    if n.startswith("Park_Gazebo"):
        a.static_mesh_component.set_collision_profile_name("BlockAll")
box("Kiosk_Fill", 320, 320, 0, 455, 455, 110, "Wood")      # the counter ring was hollow

# ------------------------------------------------------------------ ground and bounds
by["Floor_Main"].set_actor_scale3d(V(2 * H / 100 + 4, 2 * H / 100 + 4, 0.2))
for n, (sx, sy) in {"N": (1, 0), "S": (-1, 0), "E": (0, 1), "W": (0, -1)}.items():
    for kind in ("Wall_", "Bound_"):
        a = by[kind + n]
        p, s = a.get_actor_location(), a.get_actor_scale3d()
        a.set_actor_location(V(sx * (H + 100), sy * (H + 100), p.z), False, False)
        a.set_actor_scale3d(V(2, 2 * H / 100 + 4, s.z) if sx else V(2 * H / 100, 2, s.z))
show("Wall_")
b = by["ExploreBounds"]
s = b.get_actor_scale3d()
b.set_actor_scale3d(V(s.x * H / OLD, s.y * H / OLD, s.z))
for name, sx, sy, col in (("Market", 1, -1, "Tile"), ("Construction", 1, 1, "Dirt"), ("Yard", -1, -1, "Asphalt"), ("Park", -1, 1, "Grass")):
    for tag, (a0, b0, a1, b1) in (("A", (OLD, 500, H, H)), ("B", (500, OLD, OLD, H))):
        xs, ys = sorted((sx * a0, sx * a1)), sorted((sy * b0, sy * b1))
        box("Ground_%s_%s" % (name, tag), xs[0], ys[0], 0, xs[1], ys[1], 2, col, True)
for n, r in (("N", (OLD, -500, H, 500)), ("S", (-H, -500, -OLD, 500)), ("E", (-500, OLD, 500, H)), ("W", (-500, -H, 500, -OLD))):
    box("Ground_Road_" + n, r[0], r[1], 0, r[2], r[3], 2, "Road", True)

# ------------------------------------------------------------------ 1 shops you can walk into
room("Shop1", 700, -1500, 1400, -800, [("N", 1180, 200), ("S", 1050, 200)])
box("Shop1_Shelf", 1300, -1300, 0, 1380, -1100, 200, "Wood")
room("Shop2", 700, -2900, 1400, -2000, [("N", 1100, 200), ("S", 1050, 200), ("W", -2500, 200)])
box("Shop2_Inner", 720, -2460, 0, 1100, -2440, 320, "Building")
box("Shop2_Shelf", 720, -2250, 0, 800, -2080, 200, "Wood")
room("Shop3", 2150, -2900, 2950, -2000, [("N", 2350, 200), ("S", 2750, 200)])
box("Shop3_Inner", 2550, -2620, 0, 2930, -2600, 320, "Building")
box("Shop3_Counter", 2800, -2350, 0, 2930, -2150, 110, "Wood")
room("Shop4", 2450, -1300, 2950, -700, [("N", 2700, 200), ("W", -1000, 200)])
box("Shop4_Shelf", 2850, -1280, 0, 2930, -1080, 200, "Wood")

# ------------------------------------------------------------------ 2 arcade: three rooms and a balcony floor on top
room("Arcade", 3450, -3000, 4000, -1000, [("W", c, 200) for c in (-2650, -2000, -1350)])
for i, (x0, x1, y) in enumerate(((3470, 3700, -2340), (3880, 4000, -2340), (3470, 3570, -1680), (3750, 4000, -1680))):
    box("Arcade_Inner_%d" % i, x0, y, 0, x1, y + 20, 320, "Building")
box("Arcade_Shelf", 3900, -2980, 0, 4000, -2780, 200, "Wood")
stairs("Arcade_Stairs", 3450, -3400, 3650, -3000, "+y", 0, 340)
for i, (y0, y1) in enumerate(((-3000, -2450), (-2250, -1650), (-1450, -1000))):
    box("Arcade_Rail_%d" % i, 3450, y0, 340, 3470, y1, 440, "Rail")
box("Arcade_Upper_WallS", 3700, -2340, 340, 4000, -2320, 600, "Building")
box("Arcade_Upper_WallN", 3700, -1680, 340, 4000, -1660, 600, "Building")
box("Arcade_Upper_Roof", 3600, -2340, 600, 4000, -1660, 620, "Roof", True)

# ------------------------------------------------------------------ 3 back-alley store
room("Store", 900, -4000, 1900, -3450, [("N", 1100, 200), ("N", 1700, 200)])
box("Store_Inner", 1390, -4000, 0, 1410, -3650, 320, "Building")
box("Store_Shelf", 1800, -3980, 0, 1880, -3780, 200, "Wood")
box("Store_Crate", 1900, -3600, 0, 2020, -3480, 120, "Crate", True)

# ------------------------------------------------------------------ 4 unfinished building: ground, second floor, roof
box("Site_Floor2", 3300, 1500, 300, 4000, 3100, 320, "Concrete", True)
posts("Site_Col1", (3320, 3980), (1520, 2040, 2560, 3080), 300, 20, "Concrete")
box("Site_WallA", 3300, 2280, 0, 3760, 2300, 300, "Concrete")
box("Site_WallB", 3640, 1500, 0, 3660, 1960, 300, "Concrete")
box("Site_WallC", 3640, 2620, 0, 3660, 3100, 300, "Concrete")
stairs("Site_StairsA", 3300, 1140, 3500, 1500, "+y", 0, 320)
posts("Site_Col2", (3320, 3980), (1520, 2040, 2560, 3080), 620, 20, "Concrete", 320, skip=((1, 1), (1, 2)))
stairs("Site_StairsB", 3800, 2000, 4000, 2400, "+y", 320, 640)
box("Site_RoofA", 3300, 1500, 620, 4000, 2000, 640, "Concrete", True)
box("Site_RoofB", 3300, 2000, 620, 3800, 2400, 640, "Concrete", True)
box("Site_RoofC", 3300, 2400, 620, 4000, 3100, 640, "Concrete", True)
box("Site_WallD", 3300, 2560, 320, 3700, 2580, 620, "Concrete")
box("Site_WallE", 3500, 1800, 320, 3520, 2200, 620, "Concrete")
box("Site_Low", 3300, 1700, 320, 3320, 2300, 430, "Concrete")

# ------------------------------------------------------------------ 5 drain pipe
room("Drain", 900, 3480, 2100, 3800, [("W", 3640, 280), ("E", 3640, 280), ("S", 1500, 200)], h=240, color="Concrete", roof="Concrete")

# ------------------------------------------------------------------ 6 yard warehouse
room("Depot", -4000, -2700, -3350, -1100, [("E", -2350, 240), ("E", -1450, 240), ("N", -3700, 200)])
box("Depot_Inner", -4000, -1910, 0, -3640, -1890, 320, "Building")
box("Depot_Crates", -4000, -2680, 0, -3740, -2440, 120, "Crate", True)

# ------------------------------------------------------------------ 7 two open containers and a bridge between their roofs
for i, x in enumerate((-2300, -1300)):
    room("Through%d" % i, x - 300, -3775, x + 300, -3525, [("E", -3650, 230), ("W", -3650, 230)], h=240, t=10, color="Container_open", roof="Container_open")
box("Through_Bridge", -2000, -3775, 240, -1600, -3525, 260, "Scaffold", True)

# ------------------------------------------------------------------ 8 park office
room("Office", -4000, 1000, -3500, 1900, [("E", 1200, 180), ("E", 1700, 180)])
box("Office_Inner", -4000, 1440, 0, -3520, 1460, 320, "Building")
box("Office_Crate", -3620, 1900, 0, -3500, 2020, 120, "Crate", True)

# ------------------------------------------------------------------ 9 tree house
box("Tree_Floor", -3750, 2800, 240, -3350, 3200, 260, "Wood", True)
posts("Tree_Post", (-3735, -3365), (2815, 3185), 240, 15, "Trunk")
stairs("Tree_Stairs", -3650, 2320, -3450, 2800, "+y", 0, 260)
box("Tree_WallW", -3750, 2800, 260, -3730, 3200, 500, "Wood")
box("Tree_WallN", -3730, 3180, 260, -3350, 3200, 500, "Wood")
box("Tree_WallE", -3370, 2980, 260, -3350, 3180, 500, "Wood")
box("Tree_Roof", -3750, 2800, 500, -3350, 3200, 520, "Roof", True)

# ------------------------------------------------------------------ 10 hedge maze
for i, (x0, y0, x1, y1) in enumerate(((-2700, 3300, -2000, 3350), (-1800, 3300, -900, 3350), (-2700, 3350, -2650, 3800), (-2450, 3560, -1500, 3610),
                                     (-2250, 3610, -2200, 3790), (-950, 3350, -900, 3780), (-1300, 3560, -1250, 4000), (-1700, 3800, -1650, 4000))):
    box("Maze_%d" % i, x0, y0, 0, x1, y1, 200, "Hedge")

# ------------------------------------------------------------------ 11 footbridge, 12 parked bus
box("Bridge_Deck", -500, -3750, 280, 500, -3500, 300, "Concrete", True)
posts("Bridge_Post", (-480, 480), (-3730, -3520), 280, 15, "Concrete")
stairs("Bridge_Stairs", -860, -3750, -500, -3500, "+x", 0, 300)
box("Bridge_RailS", -500, -3750, 300, 500, -3735, 400, "Rail")
box("Bridge_RailN", -500, -3515, 300, 500, -3500, 400, "Rail")
room("Bus", 2950, -150, 4000, 150, [("N", 3150, 180), ("N", 3750, 180), ("W", 0, 200)], h=240, t=10, color="Truck", roof="Truck")

# soft light inside the closed rooms, so nobody searches in the dark
for i, (x, y) in enumerate(((1050, -1150), (1050, -2230), (1050, -2680), (2550, -2300), (2550, -2750), (2700, -1000), (3730, -2660), (3730, -2000), (3730, -1340),
                            (1150, -3700), (1650, -3700), (-3680, -2300), (-3680, -1500), (-3750, 1220), (-3750, 1680), (1500, 3640), (3450, 0))):
    a = actors.spawn_actor_from_class(unreal.PointLight, V(x, y, 210))
    a.set_actor_label("RoomLight_%02d" % i)
    a.set_folder_path("Wide/Lights")
    c = a.point_light_component
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
    c.set_editor_property("intensity", 6.0)
    c.set_editor_property("attenuation_radius", 700.0)
    c.set_editor_property("cast_shadows", False)

if not levels.save_current_level():
    raise RuntimeError("could not save " + DST)
unreal.log("[VT] L_Arena_Wide: %d new boxes" % len(made))
