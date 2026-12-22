"""Build the subway station meshes of L_Arena_Subway (Blender 5.3, headless).

  & "C:\\Program Files\\Blender Foundation\\Blender 5.3\\blender.exe" --background --factory-startup --python Art/Source/Arena/build_subway_kit.py

Writes Export/Subway/SM_VT_Sub_*.fbx: four train cars (closed ones run, open ones are parked), stairs, track, ticket gate
and a sign board. Material slot names say which material vt_build_subway_art.py puts there.
Train: pivot at the car centre on top of the rails, floor 110 cm up, so it is level with a platform 110 cm above the track.
The ticket gate is cut out of "Train Ticket Gate" by nheitzman (CC BY 4.0), see CREDITS.md next to this file.
"""
import os
import sys
import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True
import prop_mesh
OUT = os.path.join(HERE, "Export", "Subway")
os.makedirs(OUT, exist_ok=True)


class Kit:
    """Boxes in cm collected into one mesh, one material slot per name."""
    def __init__(self):
        self.bm, self.slots = bmesh.new(), []

    def slot(self, name):
        if name not in self.slots:
            self.slots.append(name)
        return self.slots.index(name)

    def box(self, mat, x0, y0, z0, x1, y1, z1, bevel=0):
        r = bmesh.ops.create_cube(self.bm, size=1, matrix=Matrix.Translation(((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2)) @ Matrix.Diagonal((x1 - x0, y1 - y0, z1 - z0, 1)))
        faces = {f for v in r["verts"] for f in v.link_faces}
        i = self.slot(mat)
        for f in faces:
            f.material_index = i
        if bevel:      # the new faces take over the slot
            bmesh.ops.bevel(self.bm, geom=list({e for f in faces for e in f.edges}), offset=bevel, segments=2, affect="EDGES", material=i)

    def prism(self, mat, outline, x0, x1):
        """A Y/Z outline pulled along X."""
        a, b = ([self.bm.verts.new((x, y, z)) for y, z in outline] for x in (x0, x1))
        n, i = len(outline), self.slot(mat)
        faces = [self.bm.faces.new(a), self.bm.faces.new(b[::-1])]
        faces += [self.bm.faces.new((a[k], b[k], b[(k + 1) % n], a[(k + 1) % n])) for k in range(n)]
        for f in faces:
            f.material_index = i

    def cylinder(self, mat, c, r, depth, axis="Y", n=16):
        rot = {"Y": Matrix.Rotation(1.5707963, 4, "X"), "X": Matrix.Rotation(1.5707963, 4, "Y"), "Z": Matrix()}[axis]
        res = bmesh.ops.create_cone(self.bm, cap_ends=True, segments=n, radius1=r, radius2=r, depth=depth, matrix=Matrix.Translation(c) @ rot)
        i = self.slot(mat)
        for f in {f for v in res["verts"] for f in v.link_faces}:
            f.material_index = i

    def save(self, name):
        bmesh.ops.recalc_face_normals(self.bm, faces=self.bm.faces)
        me = bpy.data.meshes.new(name)
        self.bm.transform(Matrix.Diagonal((0.01, 0.01, 0.01, 1)))
        self.bm.to_mesh(me)
        for s in self.slots:
            me.materials.append(bpy.data.materials.get(s) or bpy.data.materials.new(s))
        me.uv_layers.new(name="UVMap")
        export(bpy.data.objects.new(name, me), name)


def export(ob, name, hull=None):
    if ob.name not in bpy.context.scene.collection.objects:
        bpy.context.scene.collection.objects.link(ob)
    for o in bpy.data.objects:
        o.select_set(o in (ob, hull))
    bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, name + ".fbx"), use_selection=True, object_types={"MESH"},
                             apply_scale_options="FBX_SCALE_NONE", mesh_smooth_type="FACE", path_mode="STRIP")
    print("[VT]", name, len(ob.data.polygons), [round(d * 100) for d in ob.dimensions])


HALF, W, DOORS, DW = 850, 150, (-560, 0, 560), 85      # half length, half width, door centres, half door width


def car(name, opened, cab):
    k = Kit()
    # underframe and wheels
    k.box("Dark", -HALF + 20, -110, 62, HALF - 20, 110, 96)
    for x in (-560, 560):
        k.box("Dark", x - 130, -95, 30, x + 130, 95, 62, 4)
        for dx in (-80, 80):
            k.cylinder("Dark", (x + dx, 0, 38), 38, 190)
    k.box("Dark", -250, -120, 40, 250, 120, 62, 4)
    k.box("Floor", -HALF, -W, 96, HALF, W, 110)
    k.box("Band", -HALF, -W - 3, 88, HALF, W + 3, 104)
    # roof, a shallow curve
    k.prism("Body", [(-W, 330), (-W, 345), (-W + 14, 360), (-W + 45, 370), (W - 45, 370), (W - 14, 360), (W, 345), (W, 330)], -HALF, HALF)
    for x in (-420, 420):
        k.box("Dark", x - 130, -80, 370, x + 130, 80, 392, 6)
    k.box("Lamp", -HALF + 60, -40, 326, HALF - 60, -20, 330)
    k.box("Lamp", -HALF + 60, 20, 326, HALF - 60, 40, 330)
    edges = [-HALF] + [e for d in DOORS for e in (d - DW, d + DW)] + [HALF]
    for s in (-1, 1):
        def side(mat, x0, z0, x1, z1, a=0.0, b=10.0, bevel=0):      # a..b: how deep the piece goes, from the outer skin inward
            ys = sorted((s * (W - a), s * (W - b)))
            k.box(mat, x0, ys[0], z0, x1, ys[1], z1, bevel)
        side("Body", -HALF, 325, HALF, 332)
        for i in range(0, len(edges), 2):
            x0, x1 = edges[i], edges[i + 1]
            side("Body", x0, 110, x1, 190)
            side("Body", x0, 290, x1, 326)
            side("Band", x0, 168, x1, 186, -1.5, 0)
            side("Band", x0, 300, x1, 306, -1.5, 0)
            n = 2 if x1 - x0 > 300 else 1
            step = (x1 - x0) / n
            for j in range(n):      # windows between posts
                a, b = x0 + step * j, x0 + step * (j + 1)
                side("Body", a, 190, a + 18, 290)
                side("Body", b - 18, 190, b, 290)
                side("Glass", a + 18, 190, b - 18, 290, 3, 7)
            if opened:      # seats leave the aisle and both ends of the bench free
                side("Seat", x0 + 14, 148, x1 - 14, 158, 10, 52, 3)
                side("Seat", x0 + 14, 158, x1 - 14, 200, 10, 18, 3)
                side("Dark", x0 + 24, 110, x1 - 24, 148, 10, 40)
        for d in DOORS:
            if opened:
                side("Trim", d - DW - 4, 110, d - DW, 326, -2, 12)
                side("Trim", d + DW, 110, d + DW + 4, 326, -2, 12)
            else:
                for h in (-1, 1):
                    a, b = sorted((d + h * 2, d + h * DW))
                    side("Trim", a, 110, b, 326, 3, 9)
                    side("Glass", a + 16, 190, b - 16, 300, 1.5, 3)
                side("Dark", d - 2, 110, d + 2, 326, 4, 9)
    if opened:      # grab poles by the seats
        for x in (-280, 280):
            k.cylinder("Trim", (x, 0, 219), 2.2, 218, "Z", 10)
    for e in (-1, 1):
        def end(mat, y0, z0, y1, z1, a=0.0, b=10.0, bevel=0):
            xs = sorted((e * (HALF - a), e * (HALF - b)))
            k.box(mat, xs[0], y0, z0, xs[1], y1, z1, bevel)
        if cab and e == 1:
            end("Body", -W, 110, W, 200)
            end("Body", -W, 296, W, 332)
            end("Body", -W, 200, -W + 14, 296)
            end("Body", W - 14, 200, W, 296)
            end("Glass", -W + 14, 200, W - 14, 296, 2, 8)
            end("Dark", -4, 200, 4, 296, 0, 8)
            end("Band", -W, 150, W, 178, -3, 0)
            end("Dark", -70, 304, 70, 326, -3, 0)
            end("Lamp", -58, 308, 58, 322, -4, -3)
            for y in (-105, 105):
                end("Lamp", y - 22, 120, y + 22, 140, -5, 0, 3)
            end("Dark", -110, 60, 110, 96, -30, 40, 6)
        elif opened:      # walk through to the next car
            for s in (-1, 1):
                end("Body", min(s * 65, s * W), 110, max(s * 65, s * W), 332)
            end("Body", -65, 322, 65, 332)
        else:
            end("Dark", -W + 6, 110, W - 6, 332, 0, 10)
    k.save(name)


bpy.ops.wm.read_factory_settings(use_empty=True)
car("SM_VT_Sub_Car", False, False)
car("SM_VT_Sub_CarCab", False, True)
car("SM_VT_Sub_CarOpen", True, False)
car("SM_VT_Sub_CarOpenCab", True, True)

# stairs: 35 solid steps, 1400 long, 700 up toward +X, 250 wide, pivot at the foot
k = Kit()
outline = [(0, 0)]
for i in range(35):
    outline += [(40 * i, 20 * (i + 1)), (40 * (i + 1), 20 * (i + 1))]
outline.append((1400, 0))
a, b = ([k.bm.verts.new((x, y, z)) for x, z in outline] for y in (-125, 125))
n, m = len(outline), k.slot("Stairs")
for f in [k.bm.faces.new(a), k.bm.faces.new(b[::-1])] + [k.bm.faces.new((a[j], b[j], b[(j + 1) % n], a[(j + 1) % n])) for j in range(n)]:
    f.material_index = m
for i in range(35):
    k.box("Nosing", 40 * i - 1, -125, 20 * i + 15, 40 * i + 6, 125, 20 * i + 20.6)
k.save("SM_VT_Sub_Stairs")

# track: 900 long, top of the ballast at 0
k = Kit()
for x in range(-420, 450, 60):
    k.box("Sleeper", x - 12, -120, -6, x + 12, 120, 6, 1)
for y in (-75, 75):
    k.box("Rail", -450, y - 7, 6, 450, y + 7, 9)
    k.box("Rail", -450, y - 2, 9, 450, y + 2, 17)
    k.box("Rail", -450, y - 4, 17, 450, y + 4, 21)
k.save("SM_VT_Sub_Track")

# sign board: 100 x 6 x 100, the picture is on the +Y side of the game (-Y here), the rest takes the frame colour
k = Kit()
k.box("Frame", -50, -3, 0, 50, 3, 100)
me = bpy.data.meshes.new("Board")
k.bm.transform(Matrix.Diagonal((0.01, 0.01, 0.01, 1)))
k.slot("Sign")
uv = k.bm.loops.layers.uv.new("UVMap")
bmesh.ops.recalc_face_normals(k.bm, faces=k.bm.faces)
for f in k.bm.faces:
    front = f.normal.y < -0.5
    f.material_index = 1 if front else 0
    for l in f.loops:
        l[uv].uv = (l.vert.co.x + 0.5, l.vert.co.z) if front else (0, 0)
k.bm.to_mesh(me)
for s in k.slots:
    me.materials.append(bpy.data.materials.get(s) or bpy.data.materials.new(s))
export(bpy.data.objects.new("SM_VT_Sub_Sign", me), "SM_VT_Sub_Sign")

# ticket gate: one cabinet of the CC BY model with a green flap on each side, its three textures side by side in one picture
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=os.path.join(HERE, "Props", "meshy", "ticketgate_scene.glb"))
bpy.context.view_layer.update()
parts = [next(o for o in bpy.data.objects if o.name.startswith(n)) for n in ("polySurface6_", "polySurface5_", "pCube18_")]
bm, pics = bmesh.new(), []
for i, o in enumerate(parts):
    me = o.data.copy()
    me.transform(o.matrix_world)
    for l in me.uv_layers.active.data:
        l.uv.x = (l.uv.x % 1.0 + i) / len(parts)
    if i == 2:                                 # a second flap on the other side, turned half way round the cabinet
        body = [Vector([f(v.co[i] for v in bm.verts) for i in range(3)]) for f in (min, max)]
        c = (body[0] + body[1]) / 2
        for turn in (0, 1):
            copy = me.copy()
            copy.transform(Matrix.Translation(c) @ Matrix.Rotation(3.14159265 * turn, 4, "Z") @ Matrix.Translation(-c))
            bm.from_mesh(copy)
    else:
        bm.from_mesh(me)
    link = next(n for n in o.data.materials[0].node_tree.nodes if n.type == "BSDF_PRINCIPLED").inputs["Base Color"].links[0]
    node = link.from_node
    while node.type != "TEX_IMAGE":
        node = next(s for s in node.inputs if s.links).links[0].from_node
    im = node.image
    pics.append(np.array(im.pixels[:], np.float32).reshape(im.size[1], im.size[0], 4))
lo, hi = (Vector([f(v.co[i] for v in bm.verts) for i in range(3)]) for f in (min, max))
f = 1.10 / (hi.z - lo.z)
fit = Matrix.Diagonal((f, f, f, 1)) @ Matrix.Translation(-Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, lo.z)))
bm.transform(fit)
a, b = fit @ body[0], fit @ body[1]            # collision: the cabinet only, the flaps do not narrow the passage
box = bmesh.new()
bmesh.ops.create_cube(box, size=1, matrix=Matrix.Translation((a + b) / 2) @ Matrix.Diagonal((*(b - a), 1)))
hull = bpy.data.objects.new("UCX_SM_VT_Sub_Gate_00", bpy.data.meshes.new("hull"))
box.to_mesh(hull.data)
bpy.context.scene.collection.objects.link(hull)
print("[VT] gate body", [round(v * 100) for v in b - a])
me = bpy.data.meshes.new("Gate")
bm.to_mesh(me)
me.materials.append(bpy.data.materials.new("Gate"))
for p in me.polygons:
    p.material_index = 0
prop_mesh.add_screen(me, "arrow", 0.40, 0.60, 0.44, 0.78, "+x")
prop_mesh.add_screen(me, "stop", 0.40, 0.60, 0.44, 0.78, "-x")
prop_mesh.crisp(me)
export(bpy.data.objects.new("SM_VT_Sub_Gate", me), "SM_VT_Sub_Gate", hull)
both = np.concatenate(pics, axis=1)
im = bpy.data.images.new("gate", both.shape[1], both.shape[0])
im.pixels = both.ravel()
im.filepath_raw, im.file_format = os.path.join(OUT, "T_VT_Sub_Gate_BaseColor.png"), "PNG"
im.save()
