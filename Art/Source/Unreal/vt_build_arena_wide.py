"""Build L_Arena_Wide: a wider (80m) blockout version of L_Arena to try out. L_Arena itself is never changed.

  UnrealEditor-Cmd.exe VendingTower.uproject -ExecutePythonScript="<repo>/Art/Source/Unreal/vt_build_arena_wide.py" -unattended -nosplash -nullrhi

Copies L_Arena, pushes the outer walls from 32m to 40m, replaces the four closed shops with
walk-in ones, moves the props that left gaps too narrow for a character (capsule radius 50),
adds the new structures as textured boxes, and fills the rooms with furniture along the walls
(vt_build_room_art.py). Units cm; doors are 180cm or wider.
To rebuild, delete L_Arena_Wide.umap and run it again: edit this file, not the map.
"""
import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vt_build_room_art as room_art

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
MAT, PROPS = room_art.materials(), room_art.furniture()
by = {a.get_actor_label(): a for a in actors.get_all_level_actors()}
made = []


def box(name, x0, y0, z0, x1, y1, z1, color, build=False):
    a = actors.spawn_actor_from_class(unreal.StaticMeshActor, V((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2))
    a.set_actor_label(name)
    a.set_folder_path("Wide/" + name.split("_")[0])
    a.set_actor_scale3d(V((x1 - x0) / 100, (y1 - y0) / 100, (z1 - z0) / 100))
    c = a.static_mesh_component
    c.set_static_mesh(CUBE)
    c.set_material(0, MAT[color])
    if build:
        a.tags = ["Buildable"]
    made.append(name)
    return a


def trim(name, x0, y0, z0, x1, y1, z1, color):
    """Decoration only: nobody can bump into it."""
    a = box(name, x0, y0, z0, x1, y1, z1, color)
    a.static_mesh_component.set_collision_profile_name("NoCollision")
    a.static_mesh_component.set_editor_property("cast_shadow", False)


SMALL = ("cone", "paint", "plant")       # looks only: characters walk through these
count = {}


def prop(key, x, y, face, z=0):
    """Furniture at the bottom centre, front toward face (N/S = +Y/-Y, E/W = +X/-X)."""
    if key == "vending":
        mesh, scale = unreal.load_asset("/Game/VendingTower/Maps/Art/Props/SM_VT_Prop_Vending"), V(1, 0.9, 1.9)
    elif key == "crate":
        mesh, scale = unreal.load_asset("/Game/VendingTower/Maps/Art/Props/SM_VT_Prop_Crate"), V(1.2, 1.2, 1.2)
    else:
        mesh, scale = PROPS[key], V(1, 1, 1)
    count[key] = count.get(key, 0) + 1
    a = actors.spawn_actor_from_class(unreal.StaticMeshActor, V(x, y, z), unreal.Rotator(roll=0, pitch=0, yaw={"N": 0, "W": 90, "S": 180, "E": -90}[face]))
    a.set_actor_label("Prop_%s_%02d" % (key.capitalize(), count[key]))
    a.set_folder_path("Wide/Props")
    a.set_actor_scale3d(scale)
    a.static_mesh_component.set_static_mesh(mesh)
    if key in SMALL:
        a.static_mesh_component.set_collision_profile_name("NoCollision")


def room(name, x0, y0, x1, y1, doors, z=0, h=320, t=20, door_h=240, color="Building", roof="Roof",
         floor=None, frame="Trim", awning=None, windows=True):
    """Walk-in room. doors: (side, centre, width); N/S = +Y/-Y, E/W = +X/-X. A lintel closes the wall over each door."""
    box(name + "_Roof", x0, y0, z + h, x1, y1, z + h + 20, roof, True)
    if floor:
        box(name + "_Floor", x0 + t, y0 + t, z, x1 - t, y1 - t, z + 4, floor, True)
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

        def across(fn, tag, a, b, za, zb, col, out, extra=0):      # a piece that goes through the wall, sticking out by `out`
            n = "%s_%s_%s" % (name, side, tag)
            if side == "W": fn(n, x0 - out - extra, a, za, x0 + t + out, b, zb, col)
            if side == "E": fn(n, x1 - t - out, a, za, x1 + out + extra, b, zb, col)
            if side == "S": fn(n, a, y0 - out - extra, za, b, y0 + t + out, zb, col)
            if side == "N": fn(n, a, y1 - t - out, za, b, y1 + out + extra, zb, col)
        edge = [lo] + [v for c in cuts for v in c] + [hi]
        for i, (a, b) in enumerate(cuts):
            across(trim, "FrameA%d" % i, a - 12, a, z, z + door_h + 12, frame, 3)
            across(trim, "FrameB%d" % i, b, b + 12, z, z + door_h + 12, frame, 3)
            across(trim, "FrameT%d" % i, a, b, z + door_h, z + door_h + 12, frame, 3)
            if awning:
                n, (a, b) = "%s_%s_Awning%d" % (name, side, i), (a - 30, b + 30)
                k = {"W": (x0 - 70, a, x0, b), "E": (x1, a, x1 + 70, b), "S": (a, y0 - 70, b, y0), "N": (a, y1, b, y1 + 70)}[side]
                old = [by[o].get_actor_bounds(False) for o in by if o.startswith("Market_Shop_")]      # L_Arena's own awnings stay
                if not any(abs(o.x - (k[0] + k[2]) / 2) < e.x + (k[2] - k[0]) / 2 and abs(o.y - (k[1] + k[3]) / 2) < e.y + (k[3] - k[1]) / 2 for o, e in old):
                    box(n, k[0], k[1], z + 262, k[2], k[3], z + 270, awning, True)
        if windows and abs({"W": x0, "E": x1, "S": y0, "N": y1}[side]) < H:
            for i in range(0, len(edge), 2):
                if edge[i + 1] - edge[i] >= 200:
                    c = (edge[i] + edge[i + 1]) / 2
                    across(trim, "Sash%d" % i, c - 78, c + 78, z + 102, z + 228, frame, 3)
                    across(trim, "Glass%d" % i, c - 70, c + 70, z + 110, z + 220, "Glass", 5)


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
shift("Market_Stall_0", 0, 250)      # these two stood inside shop 2
shift("Market_Stall_1", 190, 0)
shift("Constr_Mixer", 280, 0)        # its nose was in the half wall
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
room("Shop1", 700, -1500, 1400, -800, [("N", 1180, 200), ("S", 1050, 200)], color="Cream", floor="Pavers", awning="AwningGreen")
room("Shop2", 700, -2900, 1400, -2000, [("N", 1100, 200), ("S", 1050, 200), ("W", -2680, 200)], color="Coral", floor="Wood", frame="TrimWood", awning="AwningRed")
box("Shop2_Inner", 720, -2460, 0, 1100, -2440, 320, "Coral")
room("Shop3", 2150, -2900, 2950, -2000, [("N", 2350, 200), ("S", 2750, 200)], color="Mint", floor="Pavers", awning="AwningYellow")
box("Shop3_Inner", 2550, -2620, 0, 2930, -2600, 320, "Mint")
room("Shop4", 2450, -1300, 2950, -700, [("N", 2700, 200), ("W", -1000, 200)], color="Sky", floor="Pavers", awning="AwningBlue")

# ------------------------------------------------------------------ 2 arcade: three rooms and a balcony floor on top
room("Arcade", 3450, -3000, 4000, -1000, [("W", c, 200) for c in (-2650, -2000, -1350)], color="Cream", floor="Pavers", awning="AwningBlue")
for i, (x0, x1, y) in enumerate(((3470, 3700, -2340), (3880, 4000, -2340), (3470, 3570, -1680), (3750, 4000, -1680))):
    box("Arcade_Inner_%d" % i, x0, y, 0, x1, y + 20, 320, "Cream")
stairs("Arcade_Stairs", 3450, -3400, 3650, -3000, "+y", 0, 340)
for i, (y0, y1) in enumerate(((-3000, -2450), (-2250, -1650), (-1450, -1000))):
    box("Arcade_Rail_%d" % i, 3450, y0, 340, 3470, y1, 440, "Rail")
box("Arcade_Upper_WallS", 3700, -2340, 340, 4000, -2320, 600, "Cream")
box("Arcade_Upper_WallN", 3700, -1680, 340, 4000, -1660, 600, "Cream")
box("Arcade_Upper_Roof", 3600, -2340, 600, 4000, -1660, 620, "Roof", True)

# ------------------------------------------------------------------ 3 back-alley store
room("Store", 900, -4000, 1900, -3450, [("N", 1100, 200), ("N", 1700, 200)], color="Block", floor="Wood", frame="TrimWood", awning="AwningRed")
box("Store_Inner", 1390, -4000, 0, 1410, -3650, 320, "Block")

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
room("Drain", 900, 3480, 2100, 3800, [("W", 3640, 280), ("E", 3640, 280), ("S", 1500, 200)], h=240, color="Concrete", roof="Concrete", windows=False)

# ------------------------------------------------------------------ 6 yard warehouse
room("Depot", -4000, -2700, -3350, -1100, [("E", -2350, 240), ("E", -1450, 240), ("N", -3700, 200)], color="Metal", floor="Stairs")
box("Depot_Inner", -4000, -1910, 0, -3640, -1890, 320, "Metal")

# ------------------------------------------------------------------ 7 two open containers and a bridge between their roofs
for i, x in enumerate((-2300, -1300)):
    room("Through%d" % i, x - 300, -3775, x + 300, -3525, [("E", -3650, 230), ("W", -3650, 230)], h=240, t=10, color=("Container_open", "ContainerRed")[i], roof=("Container_open", "ContainerRed")[i], floor="Wood", windows=False)
box("Through_Bridge", -2000, -3775, 240, -1600, -3525, 260, "Scaffold", True)

# ------------------------------------------------------------------ 8 park office
room("Office", -4000, 1000, -3500, 1900, [("E", 1200, 180), ("E", 1700, 180)], color="Mint", floor="Wood", frame="TrimWood", awning="AwningGreen")
box("Office_Inner", -4000, 1440, 0, -3520, 1460, 320, "Mint")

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
room("Bus", 2950, -150, 4000, 150, [("N", 3150, 180), ("N", 3750, 180), ("W", 0, 200)], h=240, t=10, color="Truck", roof="Truck", floor="Rail")

# ------------------------------------------------------------------ furniture, along the walls so the way stays open
for key, x, y, face, *z in (
        # shop 1: corner shop
        ("snackshelf", 1361, -1200, "W"), ("snackshelf", 1361, -1000, "W"), ("fridge", 761, -1435, "E"), ("fridge", 761, -1350, "E"),
        ("counter", 770, -950, "E"), ("boxes", 1335, -1430, "W"),
        # shop 2: diner in front, kitchen behind
        ("table", 780, -2120, "N"), ("table", 780, -2330, "N"), ("table", 1320, -2120, "N"), ("table", 1320, -2330, "N"), ("fridge", 960, -2397, "N"),
        ("counter", 1330, -2700, "W"), ("snackshelf", 860, -2481, "S"), ("boxes", 1335, -2830, "W"),
        # shop 3: snacks and a store room
        ("snackshelf", 2190, -2200, "E"), ("snackshelf", 2190, -2400, "E"), ("snackshelf", 2190, -2600, "E"), ("snackshelf", 2690, -2580, "N"),
        ("counter", 2880, -2250, "W"), ("boxes", 2880, -2670, "N"), ("boxes", 2215, -2830, "E"),
        # shop 4: drinks
        ("snackshelf", 2911, -1170, "W"), ("fridge", 2889, -1010, "W"), ("fridge", 2889, -925, "W"), ("counter", 2600, -1230, "N"), ("plant", 2520, -770, "S"),
        # arcade: vending machine corner, diner, shop, balcony
        ("vending", 3935, -2920, "W"), ("vending", 3935, -2815, "W"), ("vending", 3935, -2710, "W"), ("vending", 3935, -2605, "W"), ("sofa", 3600, -2933, "N"),
        ("table", 3920, -2230, "N"), ("table", 3920, -1770, "N"), ("counter", 3930, -2000, "W"),
        ("snackshelf", 3961, -1130, "W"), ("snackshelf", 3961, -1330, "W"), ("fridge", 3939, -1520, "W"), ("boxes", 3520, -1070, "S"),
        ("sofa", 3950, -2000, "W", 340), ("plant", 3940, -2250, "W", 340), ("boxes", 3950, -1735, "W", 340),
        # back-alley store
        ("snackshelf", 1861, -3870, "W"), ("rack", 990, -3935, "N"), ("rack", 1106, -3935, "N"), ("boxes", 1345, -3930, "N"), ("drum", 956, -3780, "E"),
        ("fridge", 1455, -3939, "N"), ("boxes", 1590, -3930, "N"), ("crate", 1960, -3540, "N"),
        # unfinished building: ground, second floor, roof
        ("drum", 3710, 1560, "N"), ("boxes", 3950, 2360, "W"), ("paint", 3710, 3040, "S"), ("rack", 3955, 2800, "W"), ("cone", 3270, 1470, "N"), ("cone", 3270, 3130, "N"),
        ("cone", 3560, 2660, "N"), ("lockers", 3480, 2610, "N", 320), ("paint", 3400, 1545, "N", 320), ("boxes", 3950, 1600, "W", 320), ("drum", 3400, 3055, "S", 320),
        ("drum", 3470, 3055, "S", 320), ("drum", 3960, 3060, "S", 640), ("paint", 3950, 1550, "W", 640), ("cone", 3340, 3060, "N", 640),
        # drain, through-container
        ("trash", 1250, 3741, "S"), ("boxes", -2400, -3722, "E"),
        # warehouse
        ("rack", -3935, -2600, "E"), ("rack", -3935, -2484, "E"), ("rack", -3935, -2368, "E"), ("rack", -3935, -2030, "E"), ("crate", -3640, -2620, "N"),
        ("desk", -3480, -2644, "N"), ("rack", -3935, -1810, "E"), ("rack", -3935, -1694, "E"), ("rack", -3935, -1450, "E"), ("drum", -3405, -1155, "W"),
        ("drum", -3405, -1225, "W"), ("drum", -3310, -1900, "E"), ("drum", -3310, -1970, "E"),
        # park office
        ("desk", -3944, 1230, "E"), ("lockers", -3850, 1409, "S"), ("plant", -3930, 1070, "E"), ("sofa", -3933, 1700, "E"), ("fridge", -3700, 1838, "S"),
        ("plant", -3930, 1515, "E"), ("crate", -3560, 1962, "N"),
        # tree house, bus, street
        ("boxes", -3420, 3130, "S", 260), ("plant", -3680, 3130, "S", 260),
        *(("busseat", x, -104, "N") for x in (3110, 3250, 3390, 3530, 3670, 3810)),
        ("plant", 3400, -2325, "W"), ("plant", 3400, -1675, "W"), ("plant", 3400, -1060, "W")):
    prop(key, x, y, face, *z)

by["SM_VT_Arena_Awning"].static_mesh_component.set_material(0, MAT["AwningRed"])
# every cube still in blockout colours takes the texture of the same name
for a in actors.get_all_level_actors():
    c = a.static_mesh_component if isinstance(a, unreal.StaticMeshActor) else None
    m = c.get_material(0).get_name() if c and c.get_num_materials() and c.get_material(0) else ""
    if m.startswith("MI_VT_Blockout_") and m[15:] in MAT:
        c.set_material(0, MAT[m[15:]])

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
