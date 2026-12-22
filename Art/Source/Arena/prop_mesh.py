"""Repairs shared by build_room_props.py and build_arena_art.py (runs inside Blender).

Meshy's low-poly models come with two faults: normals averaged across hard edges (flat walls get dark smears)
and, on some, a stray triangle over an open window.
"""
import math
from collections import defaultdict
import bmesh

SOFT = {"sofa", "plant", "tree", "trash", "toilet", "clothes", "flowers", "claw"}      # round things keep a wider smoothing angle


def crisp(me, key=""):
    """New corner normals: faces that meet at less than the limit angle share them, sharper ones do not."""
    limit = math.cos(math.radians(62 if key in SOFT else 38))
    size = max(max(v.co[i] for v in me.vertices) - min(v.co[i] for v in me.vertices) for i in range(3)) or 1
    at = defaultdict(list)
    where = [tuple(round(c / size * 4000) for c in v.co) for v in me.vertices]
    for p in me.polygons:
        for v in p.vertices:
            at[where[v]].append(p.index)
    normal, area = [p.normal.copy() for p in me.polygons], [p.area for p in me.polygons]
    out = [None] * len(me.loops)
    for p in me.polygons:
        p.use_smooth = True
        n = normal[p.index]
        for li in p.loop_indices:
            total = n * max(area[p.index], 1e-12)
            for q in set(at[where[me.loops[li].vertex_index]]):
                if q != p.index and n.dot(normal[q]) > limit:
                    total = total + normal[q] * area[q]
            out[li] = total.normalized() if total.length else n
    me.normals_split_custom_set(out)


def drop_faces(me, test):
    """Delete the faces for which test(normal, corners) is true, as fractions of the bounding box (0..1)."""
    lo = [min(v.co[i] for v in me.vertices) for i in range(3)]
    hi = [max(v.co[i] for v in me.vertices) for i in range(3)]
    bm = bmesh.new()
    bm.from_mesh(me)
    bad = [f for f in bm.faces if test(f.normal, [[(v.co[i] - lo[i]) / (hi[i] - lo[i]) for i in range(3)] for v in f.verts])]
    bmesh.ops.delete(bm, geom=bad, context="FACES")
    bm.to_mesh(me)
    bm.free()
    return len(bad)


def _pixels(img):
    import numpy as np
    return np.array(img.pixels[:], np.float32).reshape(img.size[1], img.size[0], 4)


def paint_faces(me, img, faces, rgb):
    """Fill the texture area of these faces with one colour (0..1, as stored in the picture)."""
    import numpy as np
    a, uv = _pixels(img), me.uv_layers.active.data
    h, w = a.shape[:2]
    for p in faces:
        t = np.array([uv[i].uv[:] for i in p.loop_indices][:3]) * (w, h)
        x0, y0 = np.floor(t.min(0)).astype(int) - 2
        x1, y1 = np.ceil(t.max(0)).astype(int) + 2
        x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(x1, w), min(y1, h)
        y, x = np.mgrid[y0:y1, x0:x1] + 0.5
        d = (t[1, 1] - t[2, 1]) * (t[0, 0] - t[2, 0]) + (t[2, 0] - t[1, 0]) * (t[0, 1] - t[2, 1])
        if abs(d) < 1e-9:
            continue
        b0 = ((t[1, 1] - t[2, 1]) * (x - t[2, 0]) + (t[2, 0] - t[1, 0]) * (y - t[2, 1])) / d
        b1 = ((t[2, 1] - t[0, 1]) * (x - t[2, 0]) + (t[0, 0] - t[2, 0]) * (y - t[2, 1])) / d
        soft = 2.5 / max(abs(d) ** 0.5, 1)                  # a little past the edge, so no old colour bleeds in
        a[y0:y1, x0:x1][(b0 > -soft) & (b1 > -soft) & (1 - b0 - b1 > -soft), :3] = rgb
    img.pixels = a.ravel()


def islands(me):
    """Face groups that touch each other (by position, not by vertex)."""
    size = max(max(v.co[i] for v in me.vertices) - min(v.co[i] for v in me.vertices) for i in range(3)) or 1
    root = {}

    def find(k):
        while root.setdefault(k, k) != k:
            root[k] = root[root[k]]
            k = root[k]
        return k
    where = [tuple(round(c / size * 3000) for c in v.co) for v in me.vertices]
    for p in me.polygons:
        ks = [find(where[v]) for v in p.vertices]
        for k in ks[1:]:
            root[find(k)] = find(ks[0])
    out = defaultdict(list)
    for p in me.polygons:
        out[find(where[p.vertices[0]])].append(p)
    return list(out.values())


def add_quads(me, quads, uv_at):
    """Append faces (lists of corners, counter-clockwise from outside), all textured from one spot of the picture."""
    bm = bmesh.new()
    bm.from_mesh(me)
    uv = bm.loops.layers.uv.active
    for q in quads:
        f = bm.faces.new([bm.verts.new(c) for c in q])
        for l in f.loops:
            l[uv].uv = uv_at
    bm.to_mesh(me)
    bm.free()


def box_quads(a, b):
    (x, y, z), (X, Y, Z) = a, b
    return [[(x, y, z), (X, y, z), (X, y, Z), (x, y, Z)], [(X, Y, z), (x, Y, z), (x, Y, Z), (X, Y, Z)],
            [(X, y, z), (X, Y, z), (X, Y, Z), (X, y, Z)], [(x, Y, z), (x, y, z), (x, y, Z), (x, Y, Z)],
            [(x, y, Z), (X, y, Z), (X, Y, Z), (x, Y, Z)]]


def repair(me, key, img=None):
    """Everything a Meshy model needs before export. Call it on the mesh with its real proportions, front toward -Y."""
    if key == "fridge":          # half of the glass was closed by a triangle
        lo, hi = min(v.co.y for v in me.vertices), max(v.co.y for v in me.vertices)
        front = lambda n, c: abs(n.y) > 0.9 and max(p[1] for p in c) < 0.12 and max(p[0] for p in c) - min(p[0] for p in c) > 0.6 \
            and max(p[2] for p in c) - min(p[2] for p in c) > 0.5
        print("[VT]", key, "stray faces removed:", drop_faces(me, front))
    if key == "table" and img:                 # the stools came out half red, half blue
        top = max(v.co.z for v in me.vertices)
        paint_faces(me, img, [p for g in islands(me) if max(me.vertices[v].co.z for p in g for v in p.vertices) < 0.8 * top for p in g], (0.10, 0.36, 0.72))
    if key == "store":                         # a gap between two windows: close it from the inside
        c = [(min(v.co[i] for v in me.vertices), max(v.co[i] for v in me.vertices)) for i in range(3)]
        at = lambda i, f: c[i][0] + (c[i][1] - c[i][0]) * f
        white = max((p for p in me.polygons if abs(p.normal.z) > 0.9 and p.center.z > at(2, 0.9)), key=lambda p: p.area)
        uv = [me.uv_layers.active.data[i].uv for i in white.loop_indices]
        spot = [sum(u[i] for u in uv) / len(uv) for i in (0, 1)]
        add_quads(me, box_quads((at(0, 0.07), at(1, 0.07), at(2, 0)), (at(0, 0.93), at(1, 0.93), at(2, 0.8))), spot)
    if key == "shop":
        back_windows(me)
    crisp(me, key)


def back_windows(me):
    """The five windows on the back of the building came out crooked: straight ones, coloured like the front ones, take their place."""
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    from mathutils.interpolate import poly_3d_calc
    c = [(min(v.co[i] for v in me.vertices), max(v.co[i] for v in me.vertices)) for i in range(3)]
    at = lambda *f: tuple(c[i][0] + (c[i][1] - c[i][0]) * f[i] for i in range(3))
    tree = BVHTree.FromPolygons([v.co for v in me.vertices], [p.vertices[:] for p in me.polygons])

    def spot(x, z):                            # the picture's colour at a point of the front wall
        hit, _, face, _ = tree.ray_cast(Vector(at(x, -1, z)), Vector((0, 1, 0)))
        p = me.polygons[face]
        w = poly_3d_calc([me.vertices[v].co for v in p.vertices], hit)
        uv = [me.uv_layers.active.data[i].uv for i in p.loop_indices]
        return [sum(k * u[i] for k, u in zip(w, uv)) for i in (0, 1)]
    frame = spot(0.5, 0.66)
    middles = (0.149, 0.329, 0.501, 0.671, 0.851)
    drop_faces(me, lambda n, q: all(p[1] > 0.9785 and 0.55 < p[2] < 0.88 for p in q) and any(all(abs(p[0] - m) < 0.075 for p in q) for m in middles))
    for m in middles:
        box = lambda x0, x1, y, z0, z1, uv: add_quads(me, box_quads(at(m + x0, 0.965, z0), at(m + x1, y, z1)), uv)
        box(-0.067, 0.067, 0.9885, 0.583, 0.864, frame)          # windows() puts the picture on it
        box(-0.074, 0.074, 0.9955, 0.565, 0.583, frame)


# T_VT_Windows.png (build_window_pictures.py): left, top, width, height in pixels
SHEET = (1536, 1024)
PANES = {"wood": (0, 0, 768, 1024), "store": (768, 0, 768, 1024),
         "transom": (788, 20, 728, 330), "door": (1130, 330, 200, 690)}
# prop: picture, thick (a box that covers the old frame) or just the pane, then side, left, right, bottom, top as fractions of the view from that side
WINDOWS = {
    "shop": [("wood", True, side, a, b, 0.585, 0.863) for side, spans in (
        ("front", ((0.082, 0.215), (0.260, 0.392), (0.434, 0.568), (0.608, 0.740), (0.785, 0.918))),
        ("+x", ((0.236, 0.374), (0.467, 0.608), (0.744, 0.882))),
        ("-x", ((0.117, 0.261), (0.390, 0.533), (0.627, 0.763))),
        ("back", ((0.082, 0.216), (0.262, 0.396), (0.432, 0.566), (0.604, 0.738), (0.784, 0.918)))) for a, b in spans],
    "store": [("store", False, side, a, b, 0.155, 0.640) for side, spans in (
        ("front", ((0.092, 0.363), (0.636, 0.908))), ("+x", ((0.100, 0.419), (0.584, 0.900))),
        ("-x", ((0.098, 0.415), (0.580, 0.900))), ("back", ((0.091, 0.362), (0.638, 0.908)))) for a, b in spans]
    + [(k, False, side, a, b, z0, z1) for side in ("front", "back") for k, a, b, z0, z1 in (
        ("transom", 0.387, 0.611, 0.540, 0.640), ("door", 0.401, 0.486, 0.027, 0.495), ("door", 0.514, 0.600, 0.027, 0.495))]
    + [("wall", False, "+x", 0.465, 0.540, 0.115, 0.450), ("wall", False, "-x", 0.050, 0.078, 0.360, 0.610)],     # two open slits
}


def windows(me, key):
    """Lay the window pictures over the flat, bent windows of the model (slot "Window"). Call it on the finished 1 m cube, front toward -Y."""
    import bpy
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    if key not in WINDOWS:
        return
    tree = BVHTree.FromPolygons([v.co for v in me.vertices], [p.vertices[:] for p in me.polygons])
    lo = [min(v.co[i] for v in me.vertices) for i in range(3)]
    hi = [max(v.co[i] for v in me.vertices) for i in range(3)]
    white = max((p for p in me.polygons if p.normal.z > 0.9), key=lambda p: p.area)
    white = [sum(me.uv_layers.active.data[i].uv[k] for i in white.loop_indices) / len(white.loop_indices) for k in (0, 1)]
    me.materials.append(bpy.data.materials.get("Window") or bpy.data.materials.new("Window"))
    bm = bmesh.new()
    bm.from_mesh(me)
    layer = bm.loops.layers.uv.active
    for cell, thick, side, u0, u1, z0, z1 in WINDOWS[key]:
        out = Vector({"front": (0, -1, 0), "back": (0, 1, 0), "+x": (1, 0, 0), "-x": (-1, 0, 0)}[side])
        right = Vector((0, 0, 1)).cross(out)
        ends = sorted((Vector(lo).dot(right), Vector(hi).dot(right)))
        across = lambda u: right * (ends[0] + (ends[1] - ends[0]) * u)
        up = lambda z: Vector((0, 0, lo[2] + (hi[2] - lo[2]) * z))
        hits = []
        for i in range(15):
            for j in range(15):
                f, g = 0.04 + 0.92 * i / 14, 0.04 + 0.92 * j / 14
                h = tree.ray_cast(across(u0 + (u1 - u0) * f) + up(z0 + (z1 - z0) * g) + out * 3, -out)[0]
                if h:
                    hits.append(h.dot(out))
        d, back = max(hits) + 0.002, min(hits) - 0.004
        x, y, w, h = PANES.get(cell, (0, 0, 9, 9))
        s0, s1, t0, t1 = (x + 3) / SHEET[0], (x + w - 3) / SHEET[0], 1 - (y + h - 3) / SHEET[1], 1 - (y + 3) / SHEET[1]
        corner = lambda u, z, deep: across(u) + up(z) + out * deep
        quads = [([(u0, z0, d), (u1, z0, d), (u1, z1, d), (u0, z1, d)], [(s0, t0), (s1, t0), (s1, t1), (s0, t1)])]
        if thick:                              # the sides show a strip of the frame
            e, g = (s1 - s0) * 0.03, (t1 - t0) * 0.03
            quads += [([(u0, z0, back), (u0, z0, d), (u0, z1, d), (u0, z1, back)], [(s0, t0), (s0 + e, t0), (s0 + e, t1), (s0, t1)]),
                      ([(u1, z0, d), (u1, z0, back), (u1, z1, back), (u1, z1, d)], [(s1 - e, t0), (s1, t0), (s1, t1), (s1 - e, t1)]),
                      ([(u0, z1, d), (u1, z1, d), (u1, z1, back), (u0, z1, back)], [(s0, t1 - g), (s1, t1 - g), (s1, t1), (s0, t1)]),
                      ([(u0, z0, back), (u1, z0, back), (u1, z0, d), (u0, z0, d)], [(s0, t0), (s1, t0), (s1, t0 + g), (s0, t0 + g)])]
        for co, uv in quads:
            f = bm.faces.new([bm.verts.new(corner(*c)) for c in co])
            f.material_index = 0 if cell == "wall" else len(me.materials) - 1
            for l, t in zip(f.loops, uv):
                l[layer].uv = white if cell == "wall" else t
        print("[VT] window", key, cell, side, "depth spread", round(max(hits) - min(hits), 4))
    bm.to_mesh(me)
    bm.free()


def pipe_bundle():
    """Steel pipes on timbers, 400 x 180 x 180 cm. Returns (mesh, picture)."""
    import bpy, numpy as np
    n, r, inner, L = 5, 0.18, 0.15, 2.0
    verts, faces, uvs = [], [], []
    seg = 16

    def quad(c, u0, v0, u1, v1):
        faces.append(tuple(range(len(verts), len(verts) + 4)))
        verts.extend(c)
        uvs.extend([(u0, v0), (u1, v0), (u1, v1), (u0, v1)])

    def pipe(c, *uv):
        quad(c[::-1], *uv)

    def ring(y, z, i, rad, x):
        a = 2 * math.pi * i / seg
        return (x, y + rad * math.cos(a), z + rad * math.sin(a))
    for row in range(5):
        for col in range(n - row % 2):
            y, z = -0.9 + r + 2 * r * col + r * (row % 2), 0.10 + r + row * r * 1.70
            tint = ((row * 3 + col * 2) % 4) / 4 * 0.5
            for i in range(seg):
                u = tint + (i % 4) / 40
                pipe([ring(y, z, i, r, -L), ring(y, z, i, r, L), ring(y, z, i + 1, r, L), ring(y, z, i + 1, r, -L)], 0.01, u + 0.01, 0.99, u + 0.03)
                pipe([ring(y, z, i + 1, inner, -L), ring(y, z, i + 1, inner, L), ring(y, z, i, inner, L), ring(y, z, i, inner, -L)], 0.02, 0.77, 0.45, 0.83)
                for x, a, b in ((-L, inner, r), (L, r, inner)):
                    pipe([ring(y, z, i, a, x), ring(y, z, i, b, x), ring(y, z, i + 1, b, x), ring(y, z, i + 1, a, x)], 0.02, 0.63, 0.2, 0.70)
    top = 0.10 + 2 * r + 4 * r * 1.70
    for x in (-1.4, 0, 1.4):
        for q in box_quads((x - 0.07, -0.9, 0), (x + 0.07, 0.9, 0.10)):
            quad(q, 0.52, 0.77, 0.98, 0.98)
    for x in (-0.8, 0.8):                      # steel straps
        for q in box_quads((x - 0.03, -0.905, 0.05), (x + 0.03, -0.893, top)) + box_quads((x - 0.03, 0.893, 0.05), (x + 0.03, 0.905, top)) \
                + box_quads((x - 0.03, -0.9, top - 0.002), (x + 0.03, 0.9, top + 0.01)):
            quad(q, 0.3, 0.63, 0.45, 0.70)
    me = bpy.data.meshes.new("pipes")
    me.from_pydata(verts, [], faces)
    layer = me.uv_layers.new(name="UVMap").data
    for i, uv in enumerate(uvs):
        layer[i].uv = uv
    rng, s = np.random.default_rng(4), 512
    a = np.ones((s, s, 4), np.float32)
    grain = np.repeat(rng.normal(0, 0.018, (s, 32)), 16, axis=1) + rng.normal(0, 0.012, (s, s))
    a[..., :3] = (np.array([0.50, 0.55, 0.60]) + grain[..., None])
    for k in range(4):                         # four shades of steel
        a[int(s * k / 8):int(s * (k + 1) / 8), :, :3] *= (1.0, 0.9, 1.1, 0.82)[k]
    rust = rng.random((s, s)) < 0.004
    a[rust, :3] = (0.45, 0.27, 0.16)
    a[int(s * 0.6):int(s * 0.74), :, :3] = np.array([0.66, 0.70, 0.74])
    a[int(s * 0.75):, :s // 2, :3] = np.array([0.10, 0.11, 0.13])
    a[int(s * 0.75):, s // 2:, :3] = np.array([0.60, 0.43, 0.26]) + grain[int(s * 0.75):, s // 2:, None] * 2
    img = bpy.data.images.new("pipes", s, s)
    img.pixels = np.clip(a, 0, 1).ravel()
    return me, img


def add_screen(me, cell, x0, x1, z0, z1, side="front", gap=0.004):
    """Lay a lit screen over the model. x0..z1 are fractions of the view from that side; it follows a tilted panel."""
    import bpy, screens
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    out = {"front": Vector((0, -1, 0)), "+x": Vector((1, 0, 0)), "-x": Vector((-1, 0, 0))}[side]
    right = Vector((0, 0, 1)).cross(out)
    co = [v.co for v in me.vertices]
    a, b = min(c.dot(right) for c in co), max(c.dot(right) for c in co)
    lo, hi = min(c.z for c in co), max(c.z for c in co)
    far = max(c.dot(out) for c in co) + 1
    tree = BVHTree.FromPolygons(co, [p.vertices[:] for p in me.polygons])
    n, depth = 9, []
    for i in range(n):
        for j in range(n):
            u, w = a + (b - a) * (x0 + (x1 - x0) * i / (n - 1)), lo + (hi - lo) * (z0 + (z1 - z0) * j / (n - 1))
            hit = tree.ray_cast(right * u + Vector((0, 0, w)) + out * far, -out)[0]
            if hit:
                depth.append((j / (n - 1), hit.dot(out)))
    rows = {}
    for j, d in depth:
        rows.setdefault(j, []).append(d)
    mid = sorted((j, sorted(d)[len(d) // 2]) for j, d in rows.items())      # median per row: a joystick in front does not count
    low, high = mid[1], mid[-2]
    slope = (high[1] - low[1]) / (high[0] - low[0])
    base = max(d - slope * j for j, d in mid)
    base = max(d - slope * j for j, d in depth if d - slope * j < base + 0.03) + gap        # stay clear of a bulging tube too
    bm = bmesh.new()
    bm.from_mesh(me)
    if "Screen" not in [m.name for m in me.materials]:
        me.materials.append(bpy.data.materials.new("Screen"))
    slot = [m.name for m in me.materials].index("Screen")
    uv, (s0, t0, s1, t1) = bm.loops.layers.uv.active, screens.uv(cell)
    corner = lambda x, j: right * (a + (b - a) * x) + Vector((0, 0, lo + (hi - lo) * (z0 + (z1 - z0) * j))) + out * (base + slope * j)
    f = bm.faces.new([bm.verts.new(corner(x, j)) for x, j in ((x0, 0), (x1, 0), (x1, 1), (x0, 1))])
    f.material_index = slot
    for l, t in zip(f.loops, ((s0, t0), (s1, t0), (s1, t1), (s0, t1))):
        l[uv].uv = t
    bm.to_mesh(me)
    bm.free()
    print("[VT] screen", cell, side, "tilt", round(slope, 3))
