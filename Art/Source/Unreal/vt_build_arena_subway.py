"""Build L_Arena_Subway: a two-storey subway station (90 x 60 m). Shops and gates upstairs, platforms and trains below.

  UnrealEditor-Cmd.exe VendingTower.uproject -ExecutePythonScript="<repo>/Art/Source/Unreal/vt_build_arena_subway.py" -unattended -nosplash -nullrhi

Needs the exports of Art/Source/Arena/build_subway_kit.py, build_subway_pictures.py and build_room_props.py.
Copies the game settings and markers of L_Arena, removes everything else and builds the station from textured boxes, props and signs.
To rebuild, delete L_Arena_Subway.umap and run it again: edit this file, not the map.
Units cm. Lower floor at 0 (tracks at -110), upper floor at 700. Doors are 180 or wider, passages 115 or wider (capsule radius 50).
"""
import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vt_build_room_art as room_art
import vt_build_subway_art as subway_art

SRC, DST = "/Game/VendingTower/Maps/L_Arena", "/Game/VendingTower/Maps/L_Arena_Subway"
X, Y, UP, TOP = 4500, 3000, 700, 1300          # half size, upper floor, upper ceiling
EDGE, BACK, LANE = 745, 1105, 925              # island edge, side platform edge, middle of a track
eal = unreal.EditorAssetLibrary
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
V = unreal.Vector
CUBE = unreal.load_asset("/Engine/BasicShapes/Cube")

if eal.does_asset_exist(DST):
    raise RuntimeError("delete Content/VendingTower/Maps/L_Arena_Subway.umap first, then run this again")
if not levels.new_level_from_template(DST, SRC):
    raise RuntimeError("could not copy " + SRC)
MAT, MESH, SIGN = subway_art.build()
PROPS = room_art.furniture(rebuild=False)
for a in actors.get_all_level_actors():
    if not isinstance(a, (unreal.PlayerStart, unreal.TriggerBox)):
        actors.destroy_actor(a)
by = {a.get_actor_label(): a for a in actors.get_all_level_actors()}
count = {}


# ------------------------------------------------------------------ building blocks
def put(mesh, name, x, y, z, yaw=0, scale=(1, 1, 1), folder=None, solid=True, shadow=True):
    a = actors.spawn_actor_from_class(unreal.StaticMeshActor, V(x, y, z), unreal.Rotator(roll=0, pitch=0, yaw=yaw))
    a.set_actor_label(name)
    a.set_folder_path("Subway/" + (folder or name.split("_")[0]))
    a.set_actor_scale3d(V(*scale))
    c = a.static_mesh_component
    c.set_static_mesh(mesh)
    if not solid:
        c.set_collision_profile_name("NoCollision")
    if not shadow:
        c.set_editor_property("cast_shadow", False)
    return a


def numbered(name):
    count[name] = count.get(name, 0) + 1
    return "%s_%02d" % (name, count[name])


def box(name, x0, y0, z0, x1, y1, z1, color, **kw):
    if x1 - x0 < 0.5 or y1 - y0 < 0.5 or z1 - z0 < 0.5:
        return None
    a = put(CUBE, name, (x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2, scale=((x1 - x0) / 100, (y1 - y0) / 100, (z1 - z0) / 100), **kw)
    a.static_mesh_component.set_material(0, MAT[color])
    return a


def trim(name, *args):
    """Decoration only: nobody can bump into it."""
    return box(name, *args, solid=False, shadow=False)


def slab(name, area, z0, z1, color, holes=()):
    """A floor with rectangular holes, cut into as few boxes as rows of holes need."""
    x0, y0, x1, y1 = area
    rows = sorted({y0, y1} | {v for h in holes for v in (h[1], h[3]) if y0 < v < y1})
    n = 0
    for a, b in zip(rows, rows[1:]):
        p = x0
        for h in sorted(h for h in holes if h[1] <= a and h[3] >= b) + [(x1, 0, x1, 0)]:
            box("%s_%02d" % (name, n), p, a, z0, h[0], b, z1, color)
            p, n = h[2], n + 1


YAW = {"N": 0, "W": 90, "S": 180, "E": -90}
SMALL = ("cone", "paint", "plant")       # looks only: characters walk through these


def prop(key, x, y, face, z=0):
    """Furniture at the bottom centre, front toward face (N/S = +Y/-Y, E/W = +X/-X)."""
    scale = {"vending": (1, 0.9, 1.9), "crate": (1.2, 1.2, 1.2)}.get(key, (1, 1, 1))
    mesh = PROPS.get(key) or unreal.load_asset("/Game/VendingTower/Maps/Art/Props/SM_VT_Prop_" + key.capitalize())
    put(mesh, numbered("Prop_" + key.capitalize()), x, y, z, YAW[face], scale, "Props", key not in SMALL)
    if key == "ticketmachine":      # a readable plate over the scribble on the model
        d = {"N": (0, 42), "S": (0, -42), "E": (42, 0), "W": (-42, 0)}[face]
        sign("Ticket", x + d[0], y + d[1], z + 172, 72, 18, face)


def sign(key, x, y, z, w, h, face, both=False):
    for f in (face, {"N": "S", "S": "N", "E": "W", "W": "E"}[face])[:2 if both else 1]:
        a = put(MESH["Sign"], numbered("Sign_" + key), x, y, z, YAW[f], (w / 100, 1, h / 100), "Signs", False, False)
        i = next(i for i, s in enumerate(MESH["Sign"].static_materials) if str(s.material_slot_name) == "Sign")
        a.static_mesh_component.set_material(i, SIGN[key])
        if both:      # two boards back to back
            d = {"N": (0, 3), "S": (0, -3), "E": (3, 0), "W": (-3, 0)}[f]
            a.set_actor_location(V(x + d[0], y + d[1], z), False, False)


def lamp(x, y, ceiling, power, radius, along="x", panel=True, color=(1.0, 0.95, 0.86)):
    if panel:
        w, d = (120, 14) if along == "x" else (14, 120)
        trim(numbered("Lamp_Panel"), x - w, y - d, ceiling - 5, x + w, y + d, ceiling - 0.5, "PLamp")
    a = actors.spawn_actor_from_class(unreal.PointLight, V(x, y, ceiling - (170 if ceiling in (TOP, 640) else 100)))
    a.set_actor_label(numbered("Lamp_Light"))
    a.set_folder_path("Subway/Lights")
    c = a.point_light_component
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
    c.set_editor_property("intensity", power)
    c.set_editor_property("attenuation_radius", radius)
    c.set_editor_property("source_radius", 20.0)
    c.set_editor_property("cast_shadows", False)
    c.set_light_color(unreal.LinearColor(*color, 1))


def room(name, x0, y0, x1, y1, doors, z=0, h=320, t=20, door_h=240, color="Building", roof="ShopCeiling", floor=None, frame="Trim", windows=""):
    """Walk-in room. doors: (side, centre, width); N/S = +Y/-Y, E/W = +X/-X. A lintel closes the wall over each door."""
    box(name + "_Roof", x0, y0, z + h, x1, y1, z + h + 20, roof)
    if floor:
        box(name + "_Floor", x0 + t, y0 + t, z, x1 - t, y1 - t, z + 3, floor)
    for side in "NSEW":
        cuts = sorted((c - w / 2, c + w / 2) for s, c, w in doors if s == side)
        lo, hi = (y0, y1) if side in "EW" else (x0, x1)

        def across(fn, tag, a, b, za, zb, col, out=0, extra=0):      # a piece of the wall, sticking out by `out`
            n = "%s_%s_%s" % (name, side, tag)
            if side == "W": fn(n, x0 - out - extra, a, za, x0 + t + out, b, zb, col)
            if side == "E": fn(n, x1 - t - out, a, za, x1 + out + extra, b, zb, col)
            if side == "S": fn(n, a, y0 - out - extra, za, b, y0 + t + out, zb, col)
            if side == "N": fn(n, a, y1 - t - out, za, b, y1 + out + extra, zb, col)
        p = lo
        for i, (a, b) in enumerate(cuts):
            across(box, i, p, a, z, z + h, color)
            across(box, "%d_Lintel" % i, a, b, z + door_h, z + h, color)
            across(trim, "FrameA%d" % i, a - 10, a, z, z + door_h + 10, frame, 2, 2)
            across(trim, "FrameB%d" % i, b, b + 10, z, z + door_h + 10, frame, 2, 2)
            across(trim, "FrameT%d" % i, a, b, z + door_h, z + door_h + 10, frame, 2, 2)
            p = b
        across(box, len(cuts), p, hi, z, z + h, color)
        if side in windows:
            edge = [lo] + [v for c in cuts for v in c] + [hi]
            for i in range(0, len(edge), 2):
                if edge[i + 1] - edge[i] >= 200:
                    c, w = (edge[i] + edge[i + 1]) / 2, min(110, (edge[i + 1] - edge[i]) / 2 - 40)
                    across(trim, "Sash%d" % i, c - w - 8, c + w + 8, z + 72, z + 228, frame, 2, 2)
                    across(trim, "Glass%d" % i, c - w, c + w, z + 80, z + 220, "Glass", 3, 3)


def rail(name, x0, y0, x1, y1, z):
    """Railing on the floor edge between two points."""
    x0, x1, y0, y1 = min(x0, x1), max(x0, x1), min(y0, y1), max(y0, y1)
    if x1 - x0 < y1 - y0:
        x0, x1 = x0 - 4, x1 + 4
    else:
        y0, y1 = y0 - 4, y1 + 4
    box(name + "_Glass", x0, y0, z, x1, y1, z + 92, "Glass", shadow=False)
    trim(name + "_Top", x0 - 3, y0 - 3, z + 92, x1 + 3, y1 + 3, z + 100, "PTrim")


# ------------------------------------------------------------------ holes in the upper floor
ATRIUM = (-500, -400, 500, 400)
# stairs: foot x, direction of climbing, y, width
STAIRS = {"HallW": (-1600, -1, 0, 300), "HallE": (1600, 1, 0, 300), "NorthW": (-2200, -1, 2255, 250), "NorthE": (800, 1, 2255, 250),
          "SouthW": (-800, -1, -2255, 250), "SouthE": (2200, 1, -2255, 250)}
WELL = {n: (min(x, x + d * 1400), y - w / 2, max(x, x + d * 1400), y + w / 2) for n, (x, d, y, w) in STAIRS.items()}
VENTS = [(-660, 2740, -490, 2910), (2700, -2910, 2870, -2740)]
HOLES = [ATRIUM] + list(WELL.values()) + VENTS

# ------------------------------------------------------------------ floors, ceilings, outer walls
box("Floor_Island", -X, -EDGE, -130, X, EDGE, 0, "StationFloor")
for s, n in ((1, "N"), (-1, "S")):
    lo, hi = sorted((s * BACK, s * Y))
    box("Floor_Side" + n, -X, lo, -130, X, hi, 0, "StationFloor")
    lo, hi = sorted((s * EDGE, s * BACK))
    box("Floor_Track" + n, -10400, lo, -150, 10400, hi, -110, "Ballast")
    for y in (s * (EDGE - 95), s * (BACK + 95)):
        trim("Floor_Guide", -X, y - 30, 0, X, y + 30, 1, "Guide")
    for y0, y1 in ((EDGE - 14, EDGE), (BACK, BACK + 14)):
        lo, hi = sorted((s * y0, s * y1))
        trim("Floor_Line", -X, lo, 0, X, hi, 1.2, "PNosing")
    # tunnels: the running train waits out of sight at the far end
    for e, m in ((1, "E"), (-1, "W")):
        a, b = sorted((e * X, e * 10400))
        lo, hi = sorted((s * EDGE, s * BACK))
        box("Tunnel_%s%s_A" % (n, m), a, lo - 20, -150, b, lo, 330, "Tunnel")
        box("Tunnel_%s%s_B" % (n, m), a, hi, -150, b, hi + 20, 330, "Tunnel")
        box("Tunnel_%s%s_Top" % (n, m), a, lo - 20, 330, b, hi + 20, 350, "Tunnel")
        box("Tunnel_%s%s_End" % (n, m), min(e * 10400, e * 10420), lo - 20, -150, max(e * 10400, e * 10420), hi + 20, 350, "Tunnel")
        for i in range(5):
            x = e * (X + 500 + 1000 * i)
            trim("Tunnel_%s%s_Lamp%d" % (n, m, i), x - 40, lo + 1, 200, x + 40, lo + 5, 212, "PLamp")
        # nobody walks into the tunnel
        a, b = sorted((e * X, e * (X + 40)))
        w = box("Tunnel_%s%s_Stop" % (n, m), a, lo, -110, b, hi, 330, "Glass")
        w.static_mesh_component.set_collision_profile_name("InvisibleWall")
        w.set_actor_hidden_in_game(True)
        w.static_mesh_component.set_visibility(False)
    for i in range(18):
        put(MESH["Track"], "Track_%s_%02d" % (n, i), -7650 + 900 * i, s * LANE, -110, folder="Track", solid=False, shadow=False)

slab("Slab_Ceiling", (-X, -Y, X, Y), 640, 690, "Ceiling", HOLES)
slab("Slab_Floor", (-X, -Y, X, Y), 690, UP, "StationFloor", HOLES)
box("Roof_Main", -X - 40, -Y - 40, TOP, X + 40, Y + 40, TOP + 40, "Ceiling")
for s, n in ((1, "N"), (-1, "S")):
    lo, hi = sorted((s * Y, s * (Y + 40)))
    box("Wall_" + n, -X - 40, lo, -150, X + 40, hi, TOP, "StationWall")
for e, m in ((1, "E"), (-1, "W")):
    a, b = sorted((e * X, e * (X + 40)))
    for i, (y0, y1, z0, z1) in enumerate(((-Y, -BACK, -150, 640), (-EDGE, EDGE, -150, 640), (BACK, Y, -150, 640), (-BACK, -EDGE, 330, 640), (EDGE, BACK, 330, 640), (-Y, Y, 640, TOP))):
        box("Wall_%s%d" % (m, i), a, y0, z0, b, y1, z1, "StationWall")

# ------------------------------------------------------------------ stairs, wells and the atrium
for n, (x, d, y, w) in STAIRS.items():
    put(MESH["Stairs"], "Stairs_" + n, x, y, 0, 0 if d > 0 else 180, (1, w / 250, 1))
    x0, y0, x1, y1 = WELL[n]
    foot = x      # the side over the foot is closed, the top end stays open
    rail("Rail_%s_End" % n, foot, y0, foot, y1, UP)
    for k, yy in (("S", y0), ("N", y1)):
        wall = abs(yy) > 2300
        if wall:      # fill the ledge between the well and the room behind it
            lo, hi = sorted((yy, 2400 if yy > 0 else -2400))
            box("Rail_%s_Ledge" % n, x0, lo, UP, x1, hi, UP + 100, "StationWall")
        else:
            rail("Rail_%s_%s" % (n, k), x0, yy, x1, yy, UP)
        trim("Rail_%s_%sEdge" % (n, k), x0, yy - 2, 640, x1, yy + 2, UP, "PTrim")
for k, (x0, y0, x1, y1) in {"S": (-500, -400, 500, -400), "N": (-500, 400, 500, 400), "W": (-500, -400, -500, 400), "E": (500, -400, 500, 400)}.items():
    if k in "SN":      # a gap in the middle: jump down to the platform
        rail("Rail_Atrium_%s0" % k, x0, y0, -120, y1, UP)
        rail("Rail_Atrium_%s1" % k, 120, y0, x1, y1, UP)
    else:
        rail("Rail_Atrium_" + k, x0, y0, x1, y1, UP)

# ------------------------------------------------------------------ upper hall: pillars, gates, closed exits
for i, x in enumerate((-3400, -2700, -1900, -850, 850, 1900, 2700, 3400)):
    for j, y in enumerate((-560, 560)):
        box("Pillar_Up_%d%d" % (i, j), x - 35, y - 35, UP, x + 35, y + 35, TOP, "Pillar")
        k = ("PosterCan", "PosterTower", "PosterFist", "PosterMachine", "PosterTrain")[(i + 3 * j) % 5]
        sign(k, x, y + (39 if j else -39), UP + 90, 66, 99, "N" if j else "S")
for i, x in enumerate((-1330, 1330)):
    for j in range(8):
        put(MESH["Gate"], "Gate_%d%d" % (i, j), x, -770 + 220 * j, UP)
for e, m, d in ((1, "E", "1"), (-1, "W", "2")):
    for i in range(20):      # stairs to the street, shut for the night
        a, b = sorted((e * (3700 + 40 * i), e * (3740 + 40 * i)))
        box("Exit_%s_%02d" % (m, i), a, -300, UP, b, 300, UP + 20 * (i + 1), "StationFloor")
    a, b = sorted((e * (X - 8), e * X))
    trim("Exit_%s_Shutter" % m, a, -290, UP + 400, b, 290, TOP - 20, "Shutter")
    sign("Closed", e * (X - 14), 0, UP + 440, 260, 65, "W" if e > 0 else "E")
    sign("Exit" + d, e * 3300, 0, TOP - 190, 400, 75, "W" if e > 0 else "E", True)
    trim("Exit_%s_RodA" % m, e * 3300 - 2, -150, TOP - 115, e * 3300 + 2, -146, TOP, "PDark")
    trim("Exit_%s_RodB" % m, e * 3300 - 2, 146, TOP - 115, e * 3300 + 2, 150, TOP, "PDark")
    sign("Down", e * 3060, 0, UP + 330, 300, 56, "E" if e > 0 else "W", True)
    sign("LineB" if e > 0 else "LineA", e * 700, 0, TOP - 180, 400, 75, "E" if e > 0 else "W", True)

# ------------------------------------------------------------------ upper shops: a row on each side of the hall
# local places: u along the hall from the left wall, v from the front, facing F(ront) B(ack) L(eft) R(ight)
SHELVES = lambda key, u, vs, f: [(key, u, v, f) for v in vs]
SHOPS = [
    ("N", -4500, "Mart", "ShopCream", SHELVES("snackshelf", 40, (290, 500, 710), "R") + SHELVES("snackshelf", 440, (520, 720), "L") + SHELVES("snackshelf", 478, (520, 720), "R")
     + [("fridge", u, 938, "F") for u in (90, 178, 266, 354)] + [("counter", 928, 230, "L"), ("boxes", 935, 480, "L"), ("snackshelf", 960, 640, "L")]),
    ("N", -3250, "Bunsik", "ShopCoral", [("foodcart", 178, 130, "F"), ("table", 90, 420, "F"), ("table", 90, 640, "F"), ("table", 890, 250, "F"), ("table", 890, 470, "F"), ("table", 890, 690, "F"),
     ("table", 480, 520, "F"), ("counter", 420, 925, "F"), ("fridge", 565, 938, "F"), ("boxes", 90, 910, "F")]),
    ("N", -2250, "Clothes", "ShopSky", SHELVES("clothes", 74, (260, 520, 780), "R") + SHELVES("clothes", 926, (260, 520), "L") + [("clothes", 480, 480, "F"), ("counter", 420, 925, "F"), ("plant", 300, 90, "F"), ("sofa", 480, 640, "F")]),
    ("N", -1000, "Arcade", "Night", SHELVES("arcade", 70, [140 + 82 * i for i in range(9)], "R") + SHELVES("arcade", 930, [140 + 82 * i for i in range(7)], "L")
     + SHELVES("arcade", 440, (420, 502, 584, 666), "L") + SHELVES("arcade", 533, (420, 502, 584, 666), "R") + [("claw", 220, 900, "F"), ("claw", 372, 900, "F"), ("claw", 524, 900, "F")]),
    ("N", 0, "Cafe", "ShopCream", [("cafe", 938, 260, "L"), ("bakery", 938, 510, "L"), ("table", 100, 220, "F"), ("table", 100, 450, "F"), ("table", 100, 680, "F"), ("table", 450, 480, "F"),
     ("table", 450, 700, "F"), ("sofa", 360, 928, "F"), ("sofa", 170, 928, "F"), ("vending", 580, 934, "F")]),
    ("N", 1250, "Beauty", "Pink", [("cosmetics", 35, 300, "R", 60), ("cosmetics", 35, 690, "R", 60), ("cosmetics", 965, 320, "L", 60), ("counter", 430, 925, "F"), ("desk", 440, 500, "F"), ("desk", 440, 572, "B"), ("plant", 900, 640, "F"), ("sofa", 200, 928, "F")]),
    ("N", 2250, "Bakery", "ShopCream", SHELVES("bakery", 62, (280, 540, 800), "R") + [("bakery", 470, 480, "F"), ("bakery", 470, 562, "B"), ("counter", 928, 240, "L"), ("rack", 934, 420, "L"), ("rack", 934, 540, "L"), ("fridge", 500, 938, "F"), ("table", 300, 920, "F")]),
    ("N", 3500, "Books", "ShopMint", SHELVES("bookshelf", 52, [110 + 106 * i for i in range(8)], "R") + SHELVES("bookshelf", 948, [110 + 106 * i for i in range(6)], "L")
     + SHELVES("bookshelf", 440, (430, 536, 642), "L") + SHELVES("bookshelf", 503, (430, 536, 642), "R") + [("desk", 420, 940, "F"), ("bookshelf", 240, 948, "F")]),
    ("S", -4500, "Office", "ShopSky", [("desk", 130, 200, "F"), ("lockers", 52, 480, "R"), ("lockers", 52, 715, "R"), ("desk", 940, 260, "L"), ("desk", 940, 460, "L"), ("sofa", 420, 928, "F"), ("table", 450, 560, "F"), ("fridge", 580, 938, "F"), ("plant", 90, 920, "F"), ("infokiosk", 250, 945, "F")]),
    ("S", -3250, "Flowers", "ShopMint", SHELVES("flowers", 80, (250, 470, 690), "R") + SHELVES("flowers", 920, (250, 470), "L") + [("flowers", 470, 480, "F"), ("flowers", 470, 595, "B"), ("counter", 430, 925, "F"), ("plant", 250, 910, "F"), ("plant", 130, 910, "F"), ("plant", 920, 650, "F")]),
    ("S", -2250, "Lockers", "ShopCream", SHELVES("lockers", 52, (160, 395, 630, 865), "R") + SHELVES("lockers", 948, (160, 395, 630), "L") + SHELVES("lockers", 450, (420, 655), "L") + SHELVES("lockers", 512, (420, 655), "R") + [("vending", 350, 934, "F")]),
    ("S", -1000, "Pcroom", "Night", SHELVES("desk", 57, (150, 340, 530, 720), "R") + SHELVES("desk", 943, (150, 340, 530), "L") + SHELVES("desk", 430, (420, 610), "L") + SHELVES("desk", 501, (420, 610), "R") + [("counter", 430, 925, "F"), ("fridge", 290, 938, "F"), ("vending", 200, 934, "F")]),
    ("S", 0, "Photo", "Pink", [("sofa", 130, 100, "B"), ("desk", 940, 220, "L"), ("bookshelf", 948, 400, "L"), ("bookshelf", 948, 510, "L"), ("plant", 80, 900, "F"), ("plant", 430, 900, "F"), ("table", 480, 560, "F")]),
    ("S", 1250, "Diner", "ShopCoral", SHELVES("table", 90, (200, 410, 620), "F") + SHELVES("table", 890, (200, 410, 620), "F") + [("table", 470, 420, "F"), ("table", 470, 640, "F"), ("counter", 420, 925, "F"), ("fridge", 565, 938, "F"), ("fridge", 280, 938, "F"), ("boxes", 90, 910, "F")]),
    ("S", 2250, "Pharmacy", "ShopWhite", SHELVES("snackshelf", 40, (260, 470), "R") + [("cosmetics", 35, 770, "R", 60), ("cosmetics", 965, 320, "L", 60), ("counter", 330, 925, "F"), ("counter", 500, 925, "F"), ("sofa", 480, 500, "F"), ("sofa", 480, 600, "B"), ("plant", 920, 610, "F")]),
    ("S", 3500, "Toilet", "WallBlue", [("toilet", 60, 175 + 160 * i, "R") for i in range(5)] + [("sink", 950, 150 + 100 * i, "L", 62) for i in range(5)] + [("trash", 420, 930, "F")]),
]


def local(row, x0, front, z):
    """Turns shop places into map places."""
    s = 1 if row == "N" else -1
    face = {"F": "S" if s > 0 else "N", "B": "N" if s > 0 else "S", "L": "W", "R": "E"}
    return lambda u, v: (x0 + u, s * (front + v)), face, s


for row, x0, key, color, items in SHOPS:
    at, face, s = local(row, x0, 900, UP)
    lo, hi = sorted((s * 900, s * 1900))
    name, (f, b) = "Shop" + key, (face["F"], face["B"])
    room(name, x0, lo, x0 + 1000, hi, [(f, x0 + 500, 360), (b, x0 + 800, 180)], UP, color=color, floor="WallBlue" if key == "Toilet" else "Wood" if key in ("Cafe", "Books", "Clothes") else "ShopFloor", windows=f)
    x, y = at(500, -7)
    sign(key, x, y, UP + 254, 340, 85, f)
    x, y = at(800, 1007)
    sign(key, x, y, UP + 254, 200, 50, b)
    lamp(x0 + 300, at(0, 500)[1], UP + 320, 9, 720, "y")
    lamp(x0 + 720, at(0, 500)[1], UP + 320, 9, 720, "y")
    for k, u, v, d, *z in items:
        x, y = at(u, v)
        prop(k, x, y, face[d], UP + 3 + (z[0] if z else 0))
        if k == "cosmetics":
            box(numbered("Shelf"), x - 14, y - 180, UP, x + 14, y + 180, UP + 63, "Pink")
        if k == "sink":
            box(numbered("Vanity"), x - 28, y - 50, UP, x + 28, y + 50, UP + 65, "Building")
    if key == "Toilet":
        for i in range(5):
            (xa, ya) = at(20, 95 + 160 * i)
            box("Stall_%d" % i, xa, ya - 2, UP, xa + 150, ya + 2, UP + 200, "WallGreen")
    if key == "Photo":      # photo booths and a backdrop
        for i, v in enumerate((330, 560)):
            for n, a, c, e, g in (("Back", 20, v - 100, 26, v + 100), ("SideA", 26, v - 100, 200, v - 94), ("SideB", 26, v + 94, 200, v + 100)):
                (xa, ya), (xb, yb) = at(a, c), at(e, g)
                box("Booth_%d%s" % (i, n), xa, min(ya, yb), UP, xb, max(ya, yb), UP + 210, "Pink")
            (xa, ya), (xb, yb) = at(20, v - 100), at(200, v + 100)
            box("Booth_%dTop" % i, xa, min(ya, yb), UP + 210, xb, max(ya, yb), UP + 220, "Pink")
            (xa, ya), (xb, yb) = at(196, v - 94), at(200, v - 20)
            trim("Booth_%dCurtain" % i, xa, min(ya, yb), UP + 60, xb, max(ya, yb), UP + 208, "PCurtain")
        (xa, ya), (xb, yb) = at(180, 960), at(400, 975)
        box("Photo_Backdrop", xa, min(ya, yb), UP, xb, max(ya, yb), UP + 230, "Sky")

# ------------------------------------------------------------------ back rooms, the same plan on both floors
BACK_ROOMS = {
    "N": [(-4500, -2900, (-4000,)), (-2900, -1100, (-1700,)), (-1100, 700, (-200,)), (700, 2500, (2350,)), (2500, 4500, (3000, 4000))],
    "S": [(-4500, -2400, (-3400,)), (-2400, -600, (-700,)), (-600, 1200, (300,)), (1200, 3700, (1700,)), (3700, 4500, (4100,))]}
KINDS = {("N", UP): "Storage Lounge Machine Electric Studio", ("S", UP): "Lounge Storage Electric Machine Storage",
         ("N", 0): "Machine Storage Lounge Electric Storage", ("S", 0): "Electric Machine Storage Lounge Studio"}


def furnish(kind, x0, x1, at, face, z, doors):
    """Back walls get the big things; everything keeps clear of the doors to the next rooms (v 260-440) and to the corridor."""
    def back(key, step, depth, first=0, last=99):
        a = x0 + 30 + step / 2
        for x in [a + step * i for i in range(int((x1 - x0 - 60) // step))][first:last]:
            prop(key, *at(x, 578 - depth / 2), face["F"], z)
    def front(key, half, depth, xs):
        for x in xs:
            if x0 + half + 25 < x < x1 - half - 25 and all(abs(x - d) > half + 110 for d in doors):
                prop(key, *at(x, 22 + depth / 2), face["B"], z)
    if kind == "Storage":
        back("rack", 118, 90, 0, 7)
        back("boxes", 118, 97, 8)
        front("crate", 70, 134, (x0 + 100, x1 - 100))
        front("drum", 34, 66, (x0 + 230, x0 + 300, x1 - 230))
    elif kind == "Lounge":
        back("lockers", 232, 60, 0, 3)
        back("sofa", 232, 92, 3, 6)
        back("fridge", 232, 82, 6)
        front("table", 57, 86, (x0 + 300, x0 + 560, x1 - 300))
        front("vending", 52, 92, (x0 + 100, x1 - 100))
    elif kind == "Machine":
        back("generator", 420, 112)
        front("drum", 34, 66, (x0 + 80, x0 + 150, x1 - 80))
        front("rack", 58, 90, (x0 + 300, x1 - 300, x1 - 420))
    elif kind == "Electric":
        for x in range(int(x0 + 150), int(x1) - 100, 260):
            xa, ya = at(x - 60, 530)
            xb, yb = at(x + 60, 580)
            box(numbered("Cabinet"), xa, min(ya, yb), z, xb, max(ya, yb), z + 210, "Metal")
            xa, ya = at(x - 14, 526)
            xb, yb = at(x + 14, 530)
            trim(numbered("Cabinet_Light"), xa, min(ya, yb), z + 160, xb, max(ya, yb), z + 170, "PSignal")
        front("generator", 177, 112, (x0 + 220,))
        front("boxes", 40, 97, (x1 - 90, x1 - 180))
    else:
        back("desk", 200, 69, 0, 3)
        back("bookshelf", 200, 62, 3)
        front("sofa", 89, 92, (x0 + 130, x1 - 130))
        front("plant", 45, 95, (x0 + 330,))


for (row, z), kinds in KINDS.items():
    rooms = BACK_ROOMS[row]
    for i, ((x0, x1, doors), kind) in enumerate(zip(rooms, kinds.split())):
        at, face, s = local(row, 0, 2400, z)
        lo, hi = sorted((s * 2400, s * Y))
        link = [("W", s * 2750, 180)] * (i > 0) + [("E", s * 2750, 180)] * (i < len(rooms) - 1)
        name = "Back%s%d%s" % (row, i, "Up" if z else "Low")
        room(name, x0, lo, x1, hi, [(face["F"], d, 180) for d in doors] + link, z, h=300, color="StationWall" if z else "WallGreen", roof="Concrete", floor="Concrete" if kind != "Lounge" else "Wood")
        for d in doors:
            sign(kind, *at(d, -7), z + 252, 180, 45, face["F"])
        furnish(kind, x0, x1, at, face, z + 3, doors)
        for x in ((x0 + x1) / 2 - (x1 - x0) / 4, (x0 + x1) / 2 + (x1 - x0) / 4):
            lamp(x, s * 2700, z + 300, 8, 760)

# ------------------------------------------------------------------ passages and hall furniture upstairs
for s in (1, -1):
    F, B = ("S", "N") if s > 0 else ("N", "S")
    for x in (-3950, -2700, -1750, 1700, 2750, 3950):
        prop("plant", x + 330, s * 850, F, UP)
    prop("vending", -4430, s * 700, "E", UP)
    prop("vending", -4430, s * 600, "E", UP)
    prop("vending", 4430, s * 700, "W", UP)
    prop("vending", 4430, s * 600, "W", UP)
    prop("metalbench", -3650, s * 400, B, UP)
    prop("metalbench", 3650, s * 400, B, UP)
    for x in (-720, 720):      # ticket machines behind the pillars, inside the gates
        prop("ticketmachine", x, s * 560, F, UP)
    prop("ticketmachine", -950, s * 560, B, UP)
    prop("ticketmachine", 950, s * 560, B, UP)
    prop("metalbench", 0, s * 640, F, UP)
    prop("trash", 230, s * 640, F, UP)
    prop("infokiosk", -230, s * 640, F, UP)
    prop("cone", 3640, s * 250, F, UP)
    prop("cone", -3640, s * 250, F, UP)
    for x in (-4200, -2000, -900, 2700, 3700) if s > 0 else (-4200, -3000, 400, 1700, 3900):      # crates in the back corridor: a step up to the shop roofs
        prop("crate", x, s * 1972, B, UP)
prop("flowers", -2050, -780, "N", UP)
prop("foodcart", 2330, 740, "S", UP)
prop("foodcart", -2130, 740, "S", UP)
prop("claw", 2220, -780, "N", UP)
prop("claw", 2370, -780, "N", UP)

# ------------------------------------------------------------------ lower floor: platforms
for i, x in enumerate((-3950, -3100, -2250, -1350, -900, 900, 1350, 2250, 3100, 3950)):
    for j, y in enumerate((-430, 430)):
        if abs(x) in (900, 2250, 3100):
            box("Pillar_Low_%d%d" % (i, j), x - 35, y - 35, 0, x + 35, y + 35, 640, "Pillar")
            sign(("PosterTrain", "PosterCan", "PosterMachine", "PosterTower", "PosterFist")[(i + j) % 5], x, y + (39 if j else -39), 90, 66, 99, "N" if j else "S")
for i in range(10):
    for j, y in enumerate((-1500, 1500)):
        x = -4050 + 900 * i
        box("Pillar_Side_%d%d" % (i, j), x - 35, y - 35, 0, x + 35, y + 35, 640, "Pillar")
        if i % 2 == j:
            prop("metalbench", x, y + (75 if j else -75), "N" if j else "S")
        sign(("PosterFist", "PosterTower", "PosterTrain", "PosterMachine", "PosterCan")[(i + 2 * j) % 5], x, y - (39 if j else -39), 90, 66, 99, "S" if j else "N")

# waiting rooms on the island, kiosks on the side platforms
for e, m in ((1, "E"), (-1, "W")):
    a, b = sorted((e * 3500, e * 4200))
    room("Wait" + m, a, -230, b, 230, [("N", e * 3700, 180), ("S", e * 4000, 180)], h=250, color="Trim", roof="Metal", windows="NSEW")
    for y in (-150, 150):
        prop("metalbench", e * 3850 if y > 0 else e * 3750, y * 1.13, "S" if y > 0 else "N")
    prop("vending", e * 4130, 0, "W" if e > 0 else "E")
    lamp(e * 3850, 0, 250, 7, 600)
    sign("Hazard", e * 4486, 0, 300, 480, 120, "W" if e > 0 else "E")
for s, xs in ((1, (-1800, 2500)), (-1, (1250, -3300))):
    F, B = ("S", "N") if s > 0 else ("N", "S")
    lo, hi = sorted((s * 1650, s * 2000))
    x = xs[0]      # newspaper and snack kiosk
    room("Kiosk%s" % B, x, lo, x + 600, hi, [("W", s * 1825, 180), ("E", s * 1825, 180)], h=250, color="ShopCoral", roof="AwningRed", floor="Wood", windows="NS")
    prop("snackshelf", x + 200, s * 1960, F, 3)
    prop("snackshelf", x + 400, s * 1960, F, 3)
    prop("counter", x + 300, s * 1720, B, 3)
    lamp(x + 300, s * 1825, 250, 7, 560)
    x = xs[1]      # glass waiting room
    room("Rest%s" % B, x, lo, x + 700, hi, [("W", s * 1825, 180), (F, x + 500, 180)], h=250, color="Trim", roof="Metal", windows="NSE")
    prop("metalbench", x + 250, s * 1945, F)
    prop("metalbench", x + 450, s * 1945, F)
    prop("vending", x + 628, s * 1922, "W")
    lamp(x + 350, s * 1825, 250, 7, 560)
    # along the back wall and between the pillars
    free = {1: ((-900, "vending"), (-1000, "vending"), (-1100, "vending"), (350, "lockers"), (590, "lockers"), (3400, "vending"), (3500, "vending"), (3600, "trash"), (-4300, "crate"), (4350, "crate")),
            -1: ((-3900, "vending"), (-3800, "vending"), (-2700, "lockers"), (-2460, "lockers"), (800, "vending"), (900, "vending"), (1000, "vending"), (1165, "trash"), (-4350, "crate"), (3850, "crate"))}[s]
    for x, key in free:
        prop(key, x, s * (2400 - {"vending": 45, "lockers": 33, "trash": 42, "crate": 75}[key]), F)
    # advertising walls break the long view along the platform
    for x in ((-3060, 340, 1740) if s > 0 else (-1740, -340, 3060)):
        lo2, hi2 = sorted((s * 1600, s * 1900))
        box(numbered("AdWall"), x - 15, lo2, 0, x + 15, hi2, 260, "WallGreen")
        for f, dx in (("W", -19), ("E", 19)):
            for k, yy in enumerate((1675, 1825)):
                sign(("PosterCan", "PosterTower", "PosterFist", "PosterMachine", "PosterTrain")[(count["AdWall"] + k + (f == "E") * 2) % 5], x + dx, s * yy, 60, 110, 165, f)
    for x in ((-1300, 0, 3500) if s > 0 else (-3000, 0, 1400)):
        sign("Station", x, s * 2393, 180, 360, 90, F)
    for x in (-3200, -400, 2400):
        sign("Hazard", x, s * (BACK + 4), -100, 380, 95, F)
        sign("Hazard", x + 700, s * (EDGE - 4), -100, 380, 95, B)
    for x in (-2000, 2000):
        sign("Up", x, s * 1300, 400, 340, 64, "E" if x < 0 else "W", True)
        for d in (-120, 120):
            trim(numbered("Rod"), x - 2, s * 1300 + d - 2, 464, x + 2, s * 1300 + d + 2, 640, "PDark")
# island furniture, clear of the middle where fighters come back
for x, y, key, f in ((-1300, 250, "metalbench", "N"), (-1300, -250, "metalbench", "S"), (1300, 250, "metalbench", "N"), (1300, -250, "metalbench", "S"),
                     (-1300, 0, "infokiosk", "E"), (1300, 0, "infokiosk", "W"), (-3180, 90, "vending", "W"), (-3180, -90, "vending", "W"), (3180, 90, "vending", "E"), (3180, -90, "vending", "E"),
                     (-2300, 215, "metalbench", "N"), (-2300, -215, "metalbench", "S"), (2300, 215, "metalbench", "N"), (2300, -215, "metalbench", "S"),
                     (-2650, 205, "trash", "N"), (2650, -205, "trash", "S"), (-4380, 350, "crate", "E"), (4380, -350, "crate", "W"), (-4390, -400, "drum", "E"), (4390, 400, "drum", "W")):
    prop(key, x, y, f)
for e in (1, -1):
    sign("Station", e * 1000, 0, 420, 360, 90, "E" if e > 0 else "W", True)
    for d in (-130, 130):
        trim(numbered("Rod"), e * 1000 - 2, d - 2, 510, e * 1000 + 2, d + 2, 640, "PDark")

# ------------------------------------------------------------------ trains
for i, (k, x, yaw) in enumerate((("CarOpenCab", 1720, 0), ("CarOpen", 0, 0), ("CarOpenCab", -1720, 180))):
    put(MESH[k], "Parked_%d" % i, x, -LANE, -110, yaw)
    lamp(x - 400, -LANE, 225, 5, 480, panel=False)
    lamp(x + 400, -LANE, 225, 5, 480, panel=False)
t = actors.spawn_actor_from_class(unreal.VTSubwayTrain, V(0, LANE, -110))
t.set_actor_label("Train_North")
t.set_folder_path("Subway/Track")
t.set_editor_property("cab_mesh", MESH["CarCab"])
t.set_editor_property("car_mesh", MESH["Car"])

# ------------------------------------------------------------------ light
for i in range(10):
    x = -4050 + 900 * i
    for y in (-300, 300) if abs(x) > 600 else (-650, 650):
        lamp(x, y, TOP, 30, 1250)
    for s in (1, -1):
        lamp(x, s * 1500, 640, 24, 1150)
        lamp(x + 450, s * 1130, 640, 14, 950, panel=False) if i < 9 else None
    if not 500 < abs(x) < 3100:
        lamp(x, 560, 640, 26, 1250) if abs(x) < 500 else lamp(x, 0, 640, 24, 1150)
        lamp(x, -560, 640, 26, 1250) if abs(x) < 500 else None
    else:
        lamp(x, 330, 640, 16, 950)
        lamp(x, -330, 640, 16, 950)
for i in range(7):
    x = -3900 + 1300 * i
    for s in (1, -1):
        lamp(x, s * 2020, TOP, 20, 1200)
        lamp(x + 300, s * 1400, TOP, 9, 900, panel=False) if i < 6 else None
        lamp(x, s * 2150, 640, 14, 950)

p = actors.spawn_actor_from_class(unreal.PostProcessVolume, V(0, 0, 0))
p.set_actor_label("Exposure")
p.set_editor_property("unbound", True)
s = p.get_editor_property("settings")
for k, v in (("auto_exposure_min_brightness", 0.5), ("auto_exposure_max_brightness", 1.5), ("auto_exposure_bias", 1.3), ("indirect_lighting_intensity", 2.2), ("ambient_occlusion_intensity", 0.6)):
    s.set_editor_property("override_" + k, True)
    s.set_editor_property(k, v)
p.set_editor_property("settings", s)

# ------------------------------------------------------------------ markers
for i, (x, y, yaw) in enumerate(((-1000, -700, 45), (1000, 700, -135), (1000, -700, 135)), 1):
    a = by.get("PlayerStart_%d" % i) or actors.spawn_actor_from_class(unreal.PlayerStart, V(0, 0, 0))
    a.set_actor_label("PlayerStart_%d" % i)
    a.set_actor_location_and_rotation(V(x, y, UP + 100), unreal.Rotator(roll=0, pitch=0, yaw=yaw), False, False)
b = by["ExploreBounds"]
_, e = b.get_actor_bounds(False)
c = b.get_actor_scale3d()
b.set_actor_scale3d(V(c.x * (X - 1) / e.x, c.y * (Y - 1) / e.y, c.z * 706 / e.z))
b.set_actor_location(V(0, 0, 592), False, False)      # from under the rails to just below the ceiling
b.tags = ["VTExploreBounds", "VTIndoorArena"]

if not levels.save_current_level():
    raise RuntimeError("could not save " + DST)
unreal.log("[VT] L_Arena_Subway: %d actors" % len(actors.get_all_level_actors()))
