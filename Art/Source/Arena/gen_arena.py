"""Generate arena_layout.json for L_Arena (docs/03-3D-아트.md section 5) and check it.

  python Art/Source/Arena/gen_arena.py

Map: 64m x 64m, two crossing roads split it into four zones around a central plaza:
  +X/-Y  Market        shop blocks and alleys, stalls with awnings, a terrace (3m) up stairs
  +X/+Y  Construction  two-level scaffold (1.5m, 3m), half-built walls, pipe stacks, sand piles
  -X/-Y  Yard          container maze, a container deck (2.6m) up stairs, pallets, forklifts
  -X/+Y  Park          hedge maze, trees, gazebo, a stepped hill (40 / 80 / 120cm)
  center Plaza         fountain, kiosk, benches, billboards

Units cm, origin = map center, +X forward. Each box: center x,y, bottom z, size x,y,z.
Buildable = towers may go on its top; only floors a character can walk to get it
(stairs rise 30cm per step: the default CharacterMovement step height is 45cm).
The check at the end walks a 20cm grid from both PlayerStarts and fails if a Buildable
top can't be reached or a PlayerStart can't reach the other.
"""
import json, math, os, sys
from collections import deque

HERE = os.path.dirname(os.path.abspath(__file__))
HALF = 3200            # playable half size (64m map)
RISE, RUN = 30, 40     # stair step
boxes = []


def B(name, zone, c, z, s, color, buildable=False, hidden=False):
    b = {"name": name, "zone": zone, "c": [round(c[0]), round(c[1])], "z": round(z),
         "s": [round(v) for v in s], "color": color}
    if buildable:
        b["tags"] = ["Buildable"]
    if hidden:
        b["hidden"] = True
        b.pop("color")
    boxes.append(b)
    return b


def stairs_to(name, zone, edge, d, width, base, top, color="stairs"):
    """Solid steps that end at `edge` (the platform's side) climbing along d=(dx,dy)."""
    n = math.ceil((top - base) / RISE)
    dx, dy = d
    for i in range(1, n + 1):
        h = min(i * RISE, top - base)
        along = (n - i + 0.5) * RUN                 # step n touches the edge
        cx, cy = edge[0] - dx * along, edge[1] - dy * along
        sx, sy = (RUN, width) if dx else (width, RUN)
        B("%s_%02d" % (name, i), zone, (cx, cy), base, (sx, sy, h), color, buildable=False)
    return n * RUN


def platform(name, zone, c, s, top, color, base=0):
    return B(name, zone, c, base, (s[0], s[1], top - base), color, buildable=True)


def deck(name, zone, c, s, top, color, thick=20, post=30):
    """Walkable deck on corner posts: the space under it is a hiding spot (top - thick high)."""
    d = B(name, zone, c, top - thick, (s[0], s[1], thick), color, buildable=True)
    d["deck"] = True
    for i, (fx, fy) in enumerate(((-1, -1), (1, -1), (-1, 1), (1, 1))):
        B("%s_Post_%d" % (name, i), zone, (c[0] + fx * (s[0] - post) / 2, c[1] + fy * (s[1] - post) / 2), 0,
          (post, post, top - thick), color)
    return d


def hollow(name, zone, c, s, open_side, color, doors=True, t=10, gap=140):   # gap: capsule radius 42 needs > 84
    """Box you can walk into: floor, roof and walls, one side open.
    doors=True: the open end has two door leaves swung back against the side walls (shipping container).
    doors=False: the open side is a wall with a door gap (site cabin)."""
    cx, cy = c
    sx, sy, sz = s
    B(name + "_Floor", zone, c, 0, (sx, sy, t), color)["interior"] = True
    B(name + "_Roof", zone, c, sz - t, (sx, sy, t), color)
    walls = {"+x": ((cx + sx / 2 - t / 2, cy), (t, sy)), "-x": ((cx - sx / 2 + t / 2, cy), (t, sy)),
             "+y": ((cx, cy + sy / 2 - t / 2), (sx, t)), "-y": ((cx, cy - sy / 2 + t / 2), (sx, t))}
    for side, (wc, ws) in walls.items():
        if side != open_side:
            B("%s_Wall%s" % (name, side), zone, wc, 0, (ws[0], ws[1], sz - t), color)
        elif not doors:                                  # wall with a centred door gap
            along = 0 if side[1] == "y" else 1
            full = ws[along]
            part = (full - gap) / 2
            for k, sgn in (("A", -1), ("B", 1)):
                off = sgn * (gap / 2 + part / 2)
                pc = (wc[0] + off, wc[1]) if along == 0 else (wc[0], wc[1] + off)
                psz = (part, ws[1]) if along == 0 else (ws[0], part)
                B("%s_Wall%s%s" % (name, side, k), zone, pc, 0, (psz[0], psz[1], sz - t), color)
    if doors:                                            # leaves folded back along the outside of the side walls
        leaf = (sy if open_side[1] == "x" else sx) / 2
        sgn = 1 if open_side[0] == "+" else -1
        for k, side in (("A", -1), ("B", 1)):
            if open_side[1] == "y":
                lc = (cx + side * (sx / 2 + t), cy + sgn * (sy / 2 - leaf / 2))
                ls = (t, leaf)
            else:
                lc = (cx + sgn * (sx / 2 - leaf / 2), cy + side * (sy / 2 + t))
                ls = (leaf, t)
            B("%s_Door%s" % (name, k), zone, lc, 0, (ls[0], ls[1], sz - 2 * t), color)


# ------------------------------------------------------------------ ground and bounds
B("Floor_Main", "Ground", (0, 0), -20, (2 * HALF + 400, 2 * HALF + 400, 20), "road", buildable=True)
for n, c, s in (("N", (HALF + 100, 0), (200, 2 * HALF + 400, 700)), ("S", (-HALF - 100, 0), (200, 2 * HALF + 400, 700)),
                ("E", (0, HALF + 100), (2 * HALF, 200, 700)), ("W", (0, -HALF - 100), (2 * HALF, 200, 700))):
    B("Wall_" + n, "Ground", c, 0, s, "wall")
    B("Bound_" + n, "Ground", c, 700, (s[0], s[1], 2500), None, hidden=True)
# zone ground pads (2cm): color the zones, all walkable
for name, c, col in (("Market", (1850, -1850), "tile"), ("Construction", (1850, 1850), "dirt"),
                     ("Yard", (-1850, -1850), "asphalt"), ("Park", (-1850, 1850), "grass")):
    B("Ground_" + name, name, c, 0, (2700, 2700, 2), col, buildable=True)
B("Ground_Plaza", "Plaza", (0, 0), 0, (1000, 1000, 2), "tile", buildable=True)

# ------------------------------------------------------------------ plaza (center)
for i, (cx, cy, sx, sy) in enumerate(((0, 230, 500, 40), (0, -230, 500, 40), (230, 0, 40, 420), (-230, 0, 40, 420))):
    B("Fountain_Rim_%d" % i, "Plaza", (cx, cy), 0, (sx, sy, 60), "stone")
B("Fountain_Pillar", "Plaza", (0, 0), 0, (120, 120, 260), "stone")
B("Kiosk", "Plaza", (380, 380), 0, (220, 220, 280), "prop")
B("Billboard_Plaza_A", "Plaza", (-420, 300), 0, (40, 400, 300), "prop")
B("Billboard_Plaza_B", "Plaza", (300, -420), 0, (400, 40, 300), "prop")
for i, (cx, cy) in enumerate(((-380, -380), (420, -150), (-150, 420))):
    B("Bench_%d" % i, "Plaza", (cx, cy), 0, (160, 50, 45), "wood")

# ------------------------------------------------------------------ market (+X, -Y)
Z = "Market"
for name, c, s in (("Shop_1", (1050, -1150), (700, 700, 450)), ("Shop_2", (1050, -2450), (700, 900, 500)),
                   ("Shop_3", (2550, -2450), (800, 900, 600)), ("Shop_4", (2700, -1000), (500, 600, 420))):
    B("Market_" + name, Z, c, 0, s, "building")
    # awning over the shop front facing the alley (overhead, walk under)
    B("Market_%s_Awning" % name, Z, (c[0], c[1] + s[1] / 2 + 100), 250, (s[0] - 100, 200, 20), "awning")
# terrace (3m) with stairs; open underneath? no: solid, the shade is the awning row beside it
t = deck("Market_Terrace", Z, (1950, -1700), (600, 500), 300, "terrace")   # shade underneath
stairs_to("Market_Terrace_Stairs", Z, (1950 - 300, -1720), (1, 0), 160, 0, 300)   # climbs +X onto the west edge
B("Market_Terrace_Rail_N", Z, (2240, -1700), 300, (20, 500, 100), "rail")
B("Market_Terrace_Crates", Z, (2100, -1850), 300, (120, 120, 120), "crate")           # cover on top
for i, (cx, cy) in enumerate(((700, -2000), (1500, -2850), (1650, -700), (2300, -650), (900, -650))):
    B("Market_Stall_%d" % i, Z, (cx, cy), 0, (220, 140, 110), "wood")
    B("Market_Stall_%d_Awning" % i, Z, (cx, cy), 220, (260, 180, 15), "awning")
for i, (cx, cy) in enumerate(((1450, -1150), (1450, -1260), (1450, -1370), (2150, -2950), (2260, -2950))):
    B("Vending_Market_%d" % i, Z, (cx, cy), 0, (90, 100, 190), "vending")
B("Market_Truck", Z, (2850, -1700), 0, (250, 600, 300), "truck")

# ------------------------------------------------------------------ construction (+X, +Y)
Z = "Construction"
platform("Constr_Scaffold_L1", Z, (1500, 2000), (800, 500), 150, "scaffold")
stairs_to("Constr_Scaffold_L1_Stairs", Z, (1500 - 400, 1850), (1, 0), 160, 0, 150)
deck("Constr_Scaffold_L2", Z, (1700, 2450), (400, 400), 300, "scaffold")
stairs_to("Constr_Scaffold_L2_Stairs", Z, (1600, 2250), (0, 1), 160, 150, 300)        # from L1 north side up to L2
B("Constr_Scaffold_L2_Rail", Z, (1900, 2450), 300, (20, 400, 100), "rail")
for i, (c, s) in enumerate((((2500, 900), (800, 40, 260)), ((2900, 1300), (40, 800, 260)), ((2500, 1700), (500, 40, 260)),
                            ((900, 2900), (600, 40, 260)), ((2700, 2700), (40, 600, 260)))):
    B("Constr_HalfWall_%d" % i, Z, c, 0, s, "concrete")
for i, c in enumerate(((800, 1200), (1200, 800), (2200, 2900))):
    B("Constr_Pipes_%d" % i, Z, c, 0, (400, 180, 120), "pipe")
    B("Constr_Pipes_%d_Top" % i, Z, c, 120, (400, 100, 60), "pipe")
for i, c in enumerate(((2400, 2100), (800, 2300))):
    B("Constr_Sand_%d" % i, Z, c, 0, (300, 300, 70), "sand")
hollow("Constr_OpenContainer", Z, (2500, 1300), (600, 250, 260), "-x", "container_open")
B("Constr_Mixer", Z, (1300, 2900), 0, (500, 220, 280), "truck")
hollow("Constr_Cabin", Z, (2850, 2850), (300, 300, 280), "-y", "building", doors=False)

# ------------------------------------------------------------------ yard (-X, -Y)
Z = "Yard"
OPEN = {(-900, -800): "+y", (-1600, -2700): "+y", (-2400, -1500): "+y"}   # walk-in containers, doors open
rows = [(-900, (-800, -1600, -2400)), (-1600, (-900, -1700, -2700)), (-2400, (-800, -1500)), (-2900, (-2200, -2900))]
k = 0
for x, ys in rows:
    for y in ys:
        if (x, y) in OPEN:
            hollow("Yard_OpenContainer_%02d" % k, Z, (x, y), (250, 600, 260), OPEN[(x, y)], "container_open")
        else:
            B("Yard_Container_%02d" % k, Z, (x, y), 0, (250, 600, 260), "container")
        k += 1
# stacked pair (high, not reachable: not Buildable)
B("Yard_Container_Stack", Z, (-1600, -1700), 260, (250, 600, 260), "container")
# container deck: two containers side by side with a walkable top, stairs from the south
platform("Yard_Deck", Z, (-2400, -2550), (600, 600), 260, "container")
stairs_to("Yard_Deck_Stairs", Z, (-2400, -2550 + 300), (0, -1), 160, 0, 260)   # climbs -Y onto the east edge
for i, c in enumerate(((-600, -1250), (-1250, -2100), (-2000, -1100), (-2800, -700), (-1250, -600))):
    B("Yard_Pallets_%d" % i, Z, c, 0, (240, 120, 100), "wood")
for i, c in enumerate(((-1250, -1250), (-2000, -2100))):
    B("Yard_Forklift_%d" % i, Z, c, 0, (250, 120, 220), "truck")

# ------------------------------------------------------------------ park (-X, +Y)
Z = "Park"
for lvl, (size, top) in enumerate(((1100, 40), (750, 80), (400, 120))):
    platform("Park_Hill_%d" % lvl, Z, (-2200, 2200), (size, size), top, "grass_hill")
B("Park_Hill_Tree_Trunk", Z, (-2200, 2200), 120, (50, 50, 320), "trunk")
B("Park_Hill_Tree_Canopy", Z, (-2200, 2200), 440, (380, 380, 200), "leaves")
# hedges: a small maze between the plaza road and the hill
hedges = [((-800, 900), (900, 100)), ((-1300, 1300), (100, 800)), ((-800, 1700), (600, 100)),
          ((-600, 2300), (100, 900)), ((-1000, 2750), (800, 100)), ((-1500, 600), (100, 400)),
          ((-2700, 900), (100, 800)), ((-2300, 600), (900, 100))]
for i, (c, s) in enumerate(hedges):
    B("Park_Hedge_%d" % i, Z, c, 0, (s[0], s[1], 150), "hedge")
for i, c in enumerate(((-900, 1250), (-1700, 900), (-2900, 1500), (-1600, 2900), (-600, 2900), (-2900, 2900))):
    B("Park_Tree_%d_Trunk" % i, Z, c, 0, (50, 50, 300), "trunk")
    B("Park_Tree_%d_Canopy" % i, Z, c, 300, (320, 320, 220), "leaves")
# gazebo: 4 posts and a roof; inside is a hiding spot
gx, gy = -1000, 2200
for i, (dx, dy) in enumerate(((-170, -170), (170, -170), (-170, 170), (170, 170))):
    B("Park_Gazebo_Post_%d" % i, Z, (gx + dx, gy + dy), 0, (30, 30, 260), "wood")
B("Park_Gazebo_Roof", Z, (gx, gy), 260, (460, 460, 40), "roof")
B("Park_Gazebo_Floor", Z, (gx, gy), 0, (400, 400, 20), "wood", buildable=True)
for i, c in enumerate(((-700, 1600), (-2000, 1300))):
    B("Park_Bench_%d" % i, Z, c, 0, (160, 50, 45), "wood")
B("Vending_Park_0", Z, (-700, 650), 0, (100, 90, 190), "vending")

starts = [{"name": "PlayerStart_1", "c": [0, -2900], "yaw": 90},
          {"name": "PlayerStart_2", "c": [0, 2900], "yaw": -90}]
colors = {
    "road": [0.30, 0.30, 0.32], "wall": [0.55, 0.50, 0.46], "tile": [0.72, 0.66, 0.56], "dirt": [0.55, 0.42, 0.28],
    "asphalt": [0.22, 0.22, 0.24], "grass": [0.30, 0.55, 0.25], "grass_hill": [0.36, 0.62, 0.30],
    "stone": [0.70, 0.70, 0.72], "prop": [0.85, 0.75, 0.30], "wood": [0.55, 0.38, 0.22], "vending": [0.85, 0.20, 0.18],
    "building": [0.62, 0.58, 0.52], "awning": [0.85, 0.35, 0.30], "terrace": [0.75, 0.65, 0.50],
    "stairs": [0.95, 0.85, 0.20], "rail": [0.35, 0.35, 0.38], "crate": [0.60, 0.42, 0.25], "truck": [0.25, 0.45, 0.75],
    "scaffold": [0.80, 0.55, 0.15], "concrete": [0.62, 0.62, 0.60], "pipe": [0.45, 0.50, 0.55], "sand": [0.85, 0.75, 0.50],
    "container": [0.20, 0.50, 0.60], "trunk": [0.40, 0.28, 0.18], "leaves": [0.18, 0.45, 0.20], "hedge": [0.15, 0.40, 0.18],
    "roof": [0.50, 0.25, 0.20], "container_open": [0.20, 0.50, 0.60],
}

# ------------------------------------------------------------------ dressing
# "mesh": the prop model that replaces this box's look (Art/Source/Arena/Props, SM_VT_Prop_<key>).
# "mesh_box": where the model goes when it should cover more than the box itself (c, z, s).
# "mesh": "-" means the box keeps only its collision: a neighbouring model already shows it.
# Boxes without "mesh" are drawn as textured surfaces (colour -> Poly Haven texture in build_arena_art.py).
# Collision always stays the box: the walk check above and in-game movement don't change.
import re
RULES = [(r"Market_Shop_[12]$", "shop"), (r"Market_Shop_[34]$", "store"), (r"Market_Stall_\d$", "stall"),
         (r"Market_Stall_\d_Awning$", "-"), (r"Vending_", "vending"), (r"Market_Truck$", "truck"),
         (r"Constr_Mixer$", "mixer"), (r"Yard_Forklift_", "forklift"), (r"Market_Terrace_Crates$", "crate"),
         (r"Yard_Pallets_", "pallets"), (r"Constr_Pipes_\d$", "pipes"), (r"Constr_Pipes_\d_Top$", "-"),
         (r"(Constr_Container|Yard_Container_)", "container"), (r"Constr_Cabin$", "cabin"), (r"Kiosk$", "kiosk"),
         (r"Billboard_", "billboard"), (r"(^Bench_|Park_Bench_)", "bench"), (r"Fountain_Rim_", "-"),
         (r"Fountain_Pillar$", "fountain"), (r"Tree_\d_Canopy$|Hill_Tree_Canopy$", "-"),
         (r"Tree_\d_Trunk$|Hill_Tree_Trunk$", "tree"), (r"Gazebo_Post_", "-"), (r"Gazebo_Roof$", "gazebo")]
by_name = {b["name"]: b for b in boxes}
for b in boxes:
    for pat, key in RULES:
        if re.search(pat, b["name"]):
            b["mesh"] = key
            break
    if b.get("mesh") == "stall":
        aw = by_name[b["name"] + "_Awning"]
        b["mesh_box"] = {"c": b["c"], "z": 0, "s": [aw["s"][0], aw["s"][1], aw["z"] + aw["s"][2]]}
    elif b.get("mesh") == "pipes":
        b["mesh_box"] = {"c": b["c"], "z": 0, "s": [b["s"][0], b["s"][1], 180]}
    elif b.get("mesh") == "fountain":
        b["mesh_box"] = {"c": b["c"], "z": 0, "s": [500, 500, 260]}
    elif b.get("mesh") == "tree":
        cn = by_name[b["name"].replace("Trunk", "Canopy")]
        b["mesh_box"] = {"c": b["c"], "z": b["z"], "s": [cn["s"][0], cn["s"][1], cn["z"] + cn["s"][2] - b["z"]]}
    elif b.get("mesh") == "gazebo":
        b["mesh_box"] = {"c": b["c"], "z": 0, "s": [460, 460, 300]}
    elif b.get("mesh") == "bench":
        b["mesh_box"] = {"c": b["c"], "z": 0, "s": [b["s"][0], b["s"][1] + 10, 85]}
# Props whose shape is open (legs, posts, gaps, canopies): collide with the model itself, not the box.
# Sloped roofs (shop, store) too. Box-shaped props (containers, vending, crate, cabin) keep the box: flat tops for towers.
MESH_COLLIDE = {"shop", "store", "stall", "truck", "mixer", "forklift", "pallets", "pipes", "kiosk", "billboard", "bench",
                "fountain", "tree", "gazebo"}
for b in boxes:
    if b.get("mesh") in MESH_COLLIDE or b.get("mesh") == "-":
        b["collide"] = "mesh"

# ------------------------------------------------------------------ walk check (20cm grid)
CELL, STEP, OVERHEAD, BODY = 20, 45, 200, 2   # 20cm grid (finer than a 40cm stair step); BODY: 40cm clearance
N = (2 * HALF) // CELL
solid = [b for b in boxes if not b.get("hidden") and b["name"] != "Floor_Main"]
height = [[0] * N for _ in range(N)]
def cell_xy(i, j):
    return -HALF + (i + 0.5) * CELL, -HALF + (j + 0.5) * CELL
for i in range(N):
    for j in range(N):
        x, y = cell_xy(i, j)
        h = 0
        for b in solid:
            if b["z"] >= OVERHEAD and not b.get("deck"):   # awnings, canopies, roofs: walk under them (decks count as solid: their top is checked)
                continue
            if abs(x - b["c"][0]) <= b["s"][0] / 2 and abs(y - b["c"][1]) <= b["s"][1] / 2:   # <=: step edges fall on cell centres
                h = max(h, b["z"] + b["s"][2])
        height[i][j] = h
def standable(i, j):
    h = height[i][j]
    for di in range(-BODY, BODY + 1):
        for dj in range(-BODY, BODY + 1):
            a, c = i + di, j + dj
            if not (0 <= a < N and 0 <= c < N) or height[a][c] > h + STEP:
                return False
    return True
def to_cell(x, y):
    return int((x + HALF) // CELL), int((y + HALF) // CELL)
seen = set()
q = deque([to_cell(*starts[0]["c"])])
seen.add(q[0])
while q:
    i, j = q.popleft()
    for di, dj in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        a, c = i + di, j + dj
        if 0 <= a < N and 0 <= c < N and (a, c) not in seen and standable(a, c) \
                and height[a][c] - height[i][j] <= STEP:
            seen.add((a, c)); q.append((a, c))
problems = []
if to_cell(*starts[1]["c"]) not in seen:
    problems.append("PlayerStart_2 not reachable from PlayerStart_1")
for b in boxes:
    if "Buildable" not in b.get("tags", []) or b["name"] == "Floor_Main":
        continue
    top = b["z"] + b["s"][2]
    ok = any(height[i][j] == top for (i, j) in seen
             if abs(cell_xy(i, j)[0] - b["c"][0]) < b["s"][0] / 2 and abs(cell_xy(i, j)[1] - b["c"][1]) < b["s"][1] / 2)
    if not ok:
        problems.append("Buildable not reachable: " + b["name"])
for b in boxes:
    if b.get("interior") and to_cell(*b["c"]) not in seen:
        problems.append("can not walk into " + b["name"][:-len("_Floor")])
inside = sum(1 for b in boxes if b.get("interior"))

# ---- high ground by double jump: JumpZVelocity 540 -> about 1.5m a jump, 2.9m with the double jump.
# Climbs up to JUMP2 count as reachable (stepping object to object), then every reachable flat top of
# at least 2m x 2m becomes Buildable. Boxes drawn with their own mesh collision ("collide": "mesh") are skipped.
JUMP2 = 290
jseen = set(seen)
q = deque(seen)
while q:
    i, j = q.popleft()
    for di, dj in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        a, c = i + di, j + dj
        if 0 <= a < N and 0 <= c < N and (a, c) not in jseen and standable(a, c) \
                and height[a][c] - height[i][j] <= JUMP2:
            jseen.add((a, c)); q.append((a, c))
jump_tops = 0
for b in boxes:
    if b.get("hidden") or b.get("collide") == "mesh" or b["name"] == "Floor_Main" or min(b["s"][0], b["s"][1]) < 200:
        continue
    top = b["z"] + b["s"][2]
    fx, fy = b["s"][0] / 2, b["s"][1] / 2
    on_top = any(height[i][j] == top for (i, j) in jseen
                 if abs(cell_xy(i, j)[0] - b["c"][0]) < fx and abs(cell_xy(i, j)[1] - b["c"][1]) < fy)
    # roofs skipped by the height map (walk-in boxes): reachable from a cell next to them
    beside = b["z"] >= OVERHEAD and any(top - height[i][j] <= JUMP2 for (i, j) in jseen
                 if fx <= abs(cell_xy(i, j)[0] - b["c"][0]) < fx + 60 and abs(cell_xy(i, j)[1] - b["c"][1]) < fy
                 or fy <= abs(cell_xy(i, j)[1] - b["c"][1]) < fy + 60 and abs(cell_xy(i, j)[0] - b["c"][0]) < fx)
    if (on_top or beside) and "Buildable" not in b.get("tags", []):
        b["tags"] = ["Buildable"]
        jump_tops += 1
# step from one reached top to a neighbouring higher one (awning -> shop roof, etc.)
def near(a, b, gap=60):
    return abs(a["c"][0] - b["c"][0]) <= (a["s"][0] + b["s"][0]) / 2 + gap and \
           abs(a["c"][1] - b["c"][1]) <= (a["s"][1] + b["s"][1]) / 2 + gap
changed = True
while changed:
    changed = False
    reached = [b for b in boxes if "Buildable" in b.get("tags", []) and b["name"] != "Floor_Main"]
    for b in boxes:
        if "Buildable" in b.get("tags", []) or b.get("hidden") or b.get("collide") == "mesh" \
                or min(b["s"][0], b["s"][1]) < 200 or b["zone"] == "Ground":
            continue
        top = b["z"] + b["s"][2]
        if any(near(r, b) and 0 < top - (r["z"] + r["s"][2]) <= JUMP2 for r in reached):
            b["tags"] = ["Buildable"]
            jump_tops += 1
            changed = True
print("[VT] high-ground Buildable added (double jump)", jump_tops)
reach_pct = 100 * len(seen) / (N * N)

L = {"_doc": __doc__.strip().splitlines()[0] + " Generated by gen_arena.py; edit that, not this file.",
     "size_cm": 2 * HALF, "explore_z_cm": [0, 1300],
     "boxes": boxes, "player_starts": starts, "colors": colors}
json.dump(L, open(os.path.join(HERE, "arena_layout.json"), "w", encoding="utf-8"), ensure_ascii=False, indent=1)
zones = {}
for b in boxes:
    zones[b["zone"]] = zones.get(b["zone"], 0) + 1
print("[VT] boxes", len(boxes), zones)
print("[VT] walkable area reached %.0f%%" % reach_pct)
print("[VT] walk-in spots", inside, "+ under decks", sum(1 for b in boxes if b.get("deck")))
print("[VT] buildable", sum(1 for b in boxes if "Buildable" in b.get("tags", [])))
for p in problems:
    print("[VT] PROBLEM", p)
sys.exit(1 if problems else 0)
