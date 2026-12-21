"""Build the crane meshes (docs/03-3D-아트.md section 3).

Run (from the repo root):
  blender --background --factory-startup --python Art/Source/Crane/build_crane.py

Outputs (Export/):
  SM_VT_Crane_Arm.fbx   rail beam along Y (3m) with motor box; does not move
  SM_VT_Crane_Hook.fbx  trolley + cable + claw; slides along Y (+-60cm swing)
  SM_VT_Crane.fbx       both in one mesh, for a single-mesh setup
  preview_crane.png
Every mesh has its pivot at the claw tip (where the item hangs), so Arm and Hook
placed at the same actor origin line up; moving Hook along Y swings the item.
Front is +X, Y is the swing axis, Z up. Units: meters here, centimeters in Unreal.
"""
import bpy, bmesh, os, math
from mathutils import Vector, Matrix

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "Export")
os.makedirs(OUT, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene

ARM_LEN = 3.0          # along Y
RAIL_Z = 1.85          # bottom of the rail beam
CABLE_TOP = RAIL_Z - 0.07   # trolley hangs right under the rail, wheels on the track
CLAW_TOP = 0.42        # top of the claw hub


def mat(name, rgb, metal=0.0, rough=0.5):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    bsdf = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    bsdf.inputs["Base Color"].default_value = (*rgb, 1)
    bsdf.inputs["Metallic"].default_value = metal
    bsdf.inputs["Roughness"].default_value = rough
    m.diffuse_color = (*rgb, 1)
    return m


YELLOW = mat("M_VT_Crane_Yellow", (0.95, 0.62, 0.04), 0.1, 0.45)
DARK = mat("M_VT_Crane_Dark", (0.05, 0.05, 0.06), 0.3, 0.6)
METAL = mat("M_VT_Crane_Metal", (0.62, 0.63, 0.66), 0.9, 0.3)
RED = mat("M_VT_Crane_Red", (0.8, 0.06, 0.05), 0.1, 0.4)
MATS = [YELLOW, DARK, METAL, RED]


class Builder:
    def __init__(self, name):
        self.bm = bmesh.new()
        self.name = name

    def _tag(self, geom_faces, m):
        idx = MATS.index(m)
        for f in geom_faces:
            f.material_index = idx

    def box(self, center, size, m, rot=None):
        r = bmesh.ops.create_cube(self.bm, size=1.0)
        vs = r["verts"]
        S = Matrix.Diagonal((*size, 1.0))
        M = Matrix.Translation(center) @ (rot.to_4x4() if rot else Matrix.Identity(4)) @ S
        bmesh.ops.transform(self.bm, matrix=M, verts=vs)
        self._tag({f for v in vs for f in v.link_faces}, m)

    def cyl(self, center, radius, depth, m, segs=12, rot=None):
        r = bmesh.ops.create_cone(self.bm, cap_ends=True, segments=segs,
                                  radius1=radius, radius2=radius, depth=depth)
        vs = r["verts"]
        M = Matrix.Translation(center) @ (rot.to_4x4() if rot else Matrix.Identity(4))
        bmesh.ops.transform(self.bm, matrix=M, verts=vs)
        self._tag({f for v in vs for f in v.link_faces}, m)

    def build(self):
        me = bpy.data.meshes.new(self.name)
        bmesh.ops.triangulate(self.bm, faces=self.bm.faces)
        self.bm.to_mesh(me)
        self.bm.free()
        for m in MATS:
            me.materials.append(m)
        ob = bpy.data.objects.new(self.name, me)
        scene.collection.objects.link(ob)
        # drop unused material slots so Unreal gets only what is used
        used = {p.material_index for p in me.polygons}
        for i in reversed(range(len(me.materials))):
            if i not in used:
                bpy.context.view_layer.objects.active = ob
                ob.active_material_index = i
                with bpy.context.temp_override(object=ob):
                    bpy.ops.object.material_slot_remove()
        return ob


def arm_parts(b):
    half = ARM_LEN / 2
    # main beam
    b.box((0, 0, RAIL_Z + 0.16), (0.34, ARM_LEN, 0.26), YELLOW)
    # rail track under the beam (trolley runs here)
    b.box((0, 0, RAIL_Z + 0.015), (0.16, ARM_LEN - 0.1, 0.05), DARK)
    # end caps with red bumpers
    for s in (-1, 1):
        b.box((0, s * (half + 0.04), RAIL_Z + 0.16), (0.40, 0.08, 0.34), DARK)
        b.box((0, s * (half + 0.10), RAIL_Z + 0.16), (0.22, 0.05, 0.18), RED)
    # dark stripes on the beam (hazard look without a texture)
    for i in range(-5, 6):
        b.box((0.172, i * 0.26, RAIL_Z + 0.16), (0.01, 0.09, 0.26), DARK,
              rot=Matrix.Rotation(math.radians(30), 3, "X"))
        b.box((-0.172, i * 0.26, RAIL_Z + 0.16), (0.01, 0.09, 0.26), DARK,
              rot=Matrix.Rotation(math.radians(30), 3, "X"))
    # motor box on top with a warning light
    b.box((0, 0, RAIL_Z + 0.40), (0.42, 0.55, 0.22), DARK)
    b.box((0, 0, RAIL_Z + 0.52), (0.36, 0.48, 0.03), YELLOW)
    b.cyl((0, 0.15, RAIL_Z + 0.58), 0.05, 0.08, RED, segs=10)
    b.cyl((0, -0.15, RAIL_Z + 0.55), 0.07, 0.04, METAL, segs=10)


def hook_parts(b):
    # trolley riding the rail, with 4 wheels
    b.box((0, 0, CABLE_TOP - 0.05), (0.30, 0.34, 0.14), YELLOW)
    for sx in (-1, 1):
        for sy in (-1, 1):
            b.cyl((sx * 0.12, sy * 0.11, RAIL_Z - 0.02), 0.045, 0.04, DARK, segs=10,
                  rot=Matrix.Rotation(math.radians(90), 3, "Y"))
    b.box((0, 0, CABLE_TOP - 0.15), (0.14, 0.14, 0.08), DARK)   # winch
    # cable
    cable_len = (CABLE_TOP - 0.19) - (CLAW_TOP + 0.06)
    b.cyl((0, 0, CLAW_TOP + 0.06 + cable_len / 2), 0.018, cable_len, METAL, segs=8)
    # claw hub
    b.cyl((0, 0, CLAW_TOP - 0.02), 0.14, 0.12, YELLOW, segs=14)
    b.cyl((0, 0, CLAW_TOP + 0.06), 0.06, 0.05, DARK, segs=10)
    b.cyl((0, 0, CLAW_TOP - 0.10), 0.10, 0.04, DARK, segs=14)
    # three prongs: out-and-down, then in-and-down to the tip ring
    for k in range(3):
        a = math.radians(90 + k * 120)
        d = Vector((math.cos(a), math.sin(a), 0))
        yaw = Matrix.Rotation(a, 3, "Z")
        p1 = Vector((0, 0, CLAW_TOP - 0.11)) + d * 0.10
        p2 = Vector((0, 0, 0.17)) + d * 0.24
        p3 = Vector((0, 0, 0.0)) + d * 0.15
        for pa, pb, th in ((p1, p2, 0.05), (p2, p3, 0.045)):
            mid = (pa + pb) / 2
            v = pb - pa
            tilt = math.atan2(v.dot(d), -v.z)          # lean out (+) or in (-)
            rot = yaw @ Matrix.Rotation(-tilt, 3, "Y")
            b.box(mid, (th, th, v.length + 0.03), METAL, rot=rot)
        b.cyl(p2, 0.035, 0.07, DARK, segs=8, rot=yaw @ Matrix.Rotation(math.radians(90), 3, "X"))
        tip_rot = yaw @ Matrix.Rotation(math.radians(35), 3, "Y")
        b.box(p3 - d * 0.03, (0.06, 0.05, 0.02), RED, rot=tip_rot)


arm_b = Builder("SM_VT_Crane_Arm"); arm_parts(arm_b); arm = arm_b.build()
hook_b = Builder("SM_VT_Crane_Hook"); hook_parts(hook_b); hook = hook_b.build()
both_b = Builder("SM_VT_Crane"); arm_parts(both_b); hook_parts(both_b); both = both_b.build()
both.hide_render = True


def tris(ob):
    return sum(len(p.vertices) - 2 for p in ob.data.polygons)


def export(ob):
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    path = os.path.join(OUT, ob.name + ".fbx")
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"MESH"},
                             apply_scale_options="FBX_SCALE_NONE", mesh_smooth_type="FACE",
                             path_mode="STRIP")
    ws = [ob.matrix_world @ Vector(c) for c in ob.bound_box]
    size = [round((max(v[i] for v in ws) - min(v[i] for v in ws)) * 100) for i in range(3)]
    print("[VT] export", ob.name, "tris", tris(ob), "size cm (X,Y,Z)", size)


for ob in (arm, hook, both):
    export(ob)

# preview: hook slid 0.6m to one side, with a placeholder can under it
hook.location.y = 0.6
can = bpy.data.objects.new("can", bpy.data.meshes.new("can"))
bmc = bmesh.new()
bmesh.ops.create_cone(bmc, cap_ends=True, segments=16, radius1=0.2, radius2=0.2, depth=0.5)
bmesh.ops.translate(bmc, vec=(0, 0.6, -0.27), verts=bmc.verts)
bmc.to_mesh(can.data); bmc.free(); can.data.materials.append(RED)
scene.collection.objects.link(can)
scene.render.engine = "BLENDER_WORKBENCH"
scene.display.shading.light = "STUDIO"
scene.display.shading.color_type = "MATERIAL"
scene.render.resolution_x, scene.render.resolution_y = 800, 600
scene.render.film_transparent = True
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
scene.collection.objects.link(cam); scene.camera = cam
cam.location = (6.2, -2.4, 2.2)
cam.rotation_euler = (Vector((0, 0, 1.1)) - cam.location).to_track_quat("-Z", "Y").to_euler()
scene.render.filepath = os.path.join(OUT, "preview_crane.png")
bpy.ops.render.render(write_still=True)
bpy.data.objects.remove(can, do_unlink=True)
bpy.data.objects.remove(cam, do_unlink=True)
hook.location.y = 0
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(HERE, "SM_VT_Crane.blend"))
print("[VT] DONE")
