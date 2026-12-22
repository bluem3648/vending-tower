"""Turn the L_Arena blockout into real-looking art (Blender 5.3, headless).

  & "C:\\Program Files\\Blender Foundation\\Blender 5.3\\blender.exe" --background --factory-startup `
      --python Art/Source/Arena/build_arena_art.py

Reads arena_layout.json (made by gen_arena.py) and writes Art/Source/Arena/Export/:
  SM_VT_Prop_<Key>.fbx + T_VT_Prop_<Key>_BaseColor.png
      one per prop model (Props/meshy/<key>.glb, made with Meshy). The mesh is normalised to a
      1m cube, long side on X, pivot at the bottom centre, so in Unreal scale = box size / 100
      and yaw 90 when the box is longer on Y.
  SM_VT_Arena_<Color>.fbx
      every box without a prop model, merged per colour, UVs in world metres so the
      Poly Haven texture (Textures/, get_textures.ps1) tiles evenly. Placed at the world origin.
  preview_arena_art_*.png
Set VT_ARENA_SURFACES_ONLY=1 to rebuild the surface FBXs from the layout without the prop GLBs,
VT_ARENA_PROPS_ONLY=1 for the props alone, VT_ARENA_PROPS_ONLY=shop,store for just these.
Collision is not in these meshes: in Unreal the blockout cubes stay as invisible collision.
Coordinates: layout (Unreal) y = -Blender y, the FBX export flips it back.
"""
import bpy, json, math, os, sys
from mathutils import Vector, Matrix

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True
import prop_mesh
OUT = os.path.join(HERE, "Export")
os.makedirs(OUT, exist_ok=True)
L = json.load(open(os.path.join(HERE, "arena_layout.json"), encoding="utf-8"))
TEX = {e["color"]: e["id"] for e in json.load(open(os.path.join(HERE, "Textures", "textures.json"), encoding="utf-8-sig"))}
TEX.setdefault("grass_hill", TEX.get("grass"))
TEX.setdefault("container_open", TEX.get("container"))
TINT = {"hedge": (0.25, 0.55, 0.18), "container": (0.35, 0.7, 0.8), "container_open": (0.35, 0.7, 0.8), "grass": (0.8, 1.0, 0.7), "grass_hill": (0.8, 1.0, 0.7)}  # multiplies the texture
TILE = {"road": 4, "tile": 3, "dirt": 4, "asphalt": 4, "grass": 4, "grass_hill": 4}   # metres per texture repeat; else 2
SURFACES_ONLY = os.environ.get("VT_ARENA_SURFACES_ONLY") == "1"
VIDEO = not SURFACES_ONLY and os.environ.get("VT_PREVIEW", "1") == "1"

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene


def log(*a):
    print("[VT]", *a)


def pascal(s):
    return "".join(p.capitalize() for p in s.split("_"))


# ------------------------------------------------------------------ props
props = {}
tris = {}
prop_keys = {b["mesh"] for b in L["boxes"] if b.get("mesh") not in (None, "-")}
PROPS_ONLY = os.environ.get("VT_ARENA_PROPS_ONLY", "")
if PROPS_ONLY not in ("", "1"):
    prop_keys &= set(PROPS_ONLY.split(","))
for key in sorted(prop_keys if not SURFACES_ONLY else ()):
    src = os.path.join(HERE, "Props", "meshy", key + ".glb")
    before = set(bpy.data.objects)
    if key == "pipes":                                       # drawn, not generated
        me, pipe_picture = prop_mesh.pipe_bundle()
        me.materials.append(bpy.data.materials.new("pipes"))
        scene.collection.objects.link(bpy.data.objects.new("pipes", me))
    else:
        bpy.ops.import_scene.gltf(filepath=src)
    new = [o for o in bpy.data.objects if o not in before]
    meshes = [o for o in new if o.type == "MESH"]
    bpy.ops.object.select_all(action="DESELECT")
    for o in meshes:
        o.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    if len(meshes) > 1:
        bpy.ops.object.join()
    ob = bpy.context.view_layer.objects.active
    bpy.ops.object.parent_clear(type="CLEAR_KEEP_TRANSFORM")
    for o in new:
        if o != ob:
            bpy.data.objects.remove(o)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    vs = [v.co for v in ob.data.vertices]
    mn = Vector([min(v[i] for v in vs) for i in range(3)])
    mx = Vector([max(v[i] for v in vs) for i in range(3)])
    size = mx - mn
    m = Matrix.Translation(-Vector(((mn.x + mx.x) / 2, (mn.y + mx.y) / 2, mn.z)))
    mat = ob.active_material
    img = pipe_picture if key == "pipes" else next((n.image for n in mat.node_tree.nodes if n.type == "TEX_IMAGE" and n.image), None) if mat else None
    prop_mesh.repair(ob.data, key, img)
    if size.y > size.x:                # long side on X
        m = Matrix.Rotation(math.radians(90), 4, "Z") @ m
        size = Vector((size.y, size.x, size.z))
    m = Matrix.Diagonal((1 / size.x, 1 / size.y, 1 / size.z, 1)) @ m
    ob.data.transform(m)
    ob.data.update()
    prop_mesh.windows(ob.data, key)
    name = "SM_VT_Prop_" + pascal(key)
    ob.name = ob.data.name = name
    # base colour texture -> png next to the fbx
    if img:
        if max(img.size) > 1024:
            img.scale(1024, 1024)
        img.filepath_raw = os.path.join(OUT, "T_VT_Prop_%s_BaseColor.png" % pascal(key))
        img.file_format = "PNG"
        img.save()
    mat.name = "M_" + name
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, name + ".fbx"), use_selection=True, object_types={"MESH"},
                             apply_scale_options="FBX_SCALE_NONE", mesh_smooth_type="FACE", path_mode="STRIP")
    tris[key] = sum(len(p.vertices) - 2 for p in ob.data.polygons)
    ob.hide_render = ob.hide_viewport = True
    props[key] = ob
log("props", {k: tris[k] for k in sorted(tris)})
if PROPS_ONLY:
    sys.exit(0)

# ------------------------------------------------------------------ surfaces
def surface_material(color):
    mat = bpy.data.materials.new("M_VT_Arena_" + pascal(color))
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    tid = TEX.get(color)
    if not tid:
        rgb = L["colors"].get(color, [0.5, 0.5, 0.5])
        bsdf.inputs["Base Color"].default_value = (*rgb, 1)
        bsdf.inputs["Roughness"].default_value = 0.7
        return mat
    d = os.path.join(HERE, "Textures", tid)
    def tex(suffix, non_color=False):
        n = nt.nodes.new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(os.path.join(d, "%s_%s.jpg" % (tid, suffix)), check_existing=True)
        if non_color:
            n.image.colorspace_settings.name = "Non-Color"
        return n
    diff = tex("diff").outputs["Color"]
    if color in TINT:
        mul = nt.nodes.new("ShaderNodeMix")
        mul.data_type = "RGBA"
        mul.blend_type = "MULTIPLY"
        mul.inputs["Factor"].default_value = 1.0
        nt.links.new(diff, mul.inputs["A"])
        mul.inputs["B"].default_value = (*TINT[color], 1)
        diff = mul.outputs["Result"]
    nt.links.new(diff, bsdf.inputs["Base Color"])
    nt.links.new(tex("rough", True).outputs["Color"], bsdf.inputs["Roughness"])
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nt.links.new(tex("nor_gl", True).outputs["Color"], nm.inputs["Color"])
    nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    return mat


def subtract(rect, cover):
    """Keep the portions of a face rectangle outside a covering rectangle."""
    u0, u1, v0, v1 = rect
    a, b, c, d = cover
    a, b, c, d = max(a, u0), min(b, u1), max(c, v0), min(d, v1)
    if a >= b or c >= d:
        return [rect]
    return [
        (x0, x1, y0, y1)
        for x0, x1, y0, y1 in ((u0, a, v0, v1), (b, u1, v0, v1),
                               (a, b, v0, c), (a, b, d, v1))
        if x0 < x1 and y0 < y1
    ]


def exposed_quads(bounds, index):
    """Generate visible faces of the box, removing shared and overlapping area."""
    lo, hi = bounds[index]
    for axis in range(3):
        u, v = (axis + 1) % 3, (axis + 2) % 3
        for side, plane in ((-1, lo[axis]), (1, hi[axis])):
            visible = [(lo[u], hi[u], lo[v], hi[v])]
            for other_index, (other_lo, other_hi) in enumerate(bounds):
                if other_index == index or not other_lo[axis] <= plane <= other_hi[axis]:
                    continue
                extends_out = other_hi[axis] > plane if side == 1 else other_lo[axis] < plane
                if extends_out or other_index > index:
                    cover = (other_lo[u], other_hi[u], other_lo[v], other_hi[v])
                    visible = [part for rect in visible for part in subtract(rect, cover)]
                    if not visible:
                        break

            for a, b, c, d in visible:
                quad = []
                for s, t in ((a, c), (b, c), (b, d), (a, d)):
                    p = [0, 0, 0]
                    p[axis], p[u], p[v] = plane, s, t
                    quad.append(tuple(coord / 100 for coord in p))
                yield axis, quad if side == 1 else list(reversed(quad))


groups = {}
bounds = []
for b in L["boxes"]:
    if b.get("hidden") or b.get("mesh"):
        continue
    sx, sy, sz = b["s"]
    cx, cy, z = b["c"][0], -b["c"][1], b["z"]
    groups.setdefault(b["color"], []).append(len(bounds))
    bounds.append(((cx - sx / 2, cy - sy / 2, z), (cx + sx / 2, cy + sy / 2, z + sz)))
surface_count = {}
for color, indices in sorted(groups.items()):
    t = TILE.get(color, 2)
    vertices, faces, face_uvs = [], [], []
    for index in indices:
        for axis, quad in exposed_quads(bounds, index):
            faces.append(tuple(range(len(vertices), len(vertices) + 4)))
            vertices.extend(quad)
            u, v = [(1, 2), (0, 2), (0, 1)][axis]
            face_uvs.append([(p[u] / t, p[v] / t) for p in quad])
    if not faces:
        continue
    name = "SM_VT_Arena_" + pascal(color)
    me = bpy.data.meshes.new(name)
    me.from_pydata(vertices, [], faces)
    uv = me.uv_layers.new(name="UVMap")
    for face, coords in zip(me.polygons, face_uvs):
        for i, coord in zip(face.loop_indices, coords):
            uv.data[i].uv = coord
    ob = bpy.data.objects.new(name, me)
    scene.collection.objects.link(ob)
    me.materials.append(surface_material(color))
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, name + ".fbx"), use_selection=True, object_types={"MESH"},
                             apply_scale_options="FBX_SCALE_NONE", mesh_smooth_type="FACE", path_mode="STRIP")
    surface_count[color] = len(faces)
log("surfaces", surface_count)

# ------------------------------------------------------------------ preview
if VIDEO:
    for b in L["boxes"]:
        key = b.get("mesh")
        if key in (None, "-"):
            continue
        mb = b.get("mesh_box", b)
        sx, sy, sz = mb["s"]
        yaw = 0
        if sy > sx:
            sx, sy, yaw = sy, sx, 90
        o = props[key].copy()
        o.name = b["name"] + "_Art"
        o.hide_render = o.hide_viewport = False
        o.location = (mb["c"][0] / 100, -mb["c"][1] / 100, mb["z"] / 100)
        o.rotation_euler = (0, 0, math.radians(yaw))
        o.scale = (sx / 100, sy / 100, sz / 100)
        scene.collection.objects.link(o)
    world = bpy.data.worlds.new("World")
    scene.world = world
    sky = world.node_tree.nodes.new("ShaderNodeTexSky")
    try:
        sky.sky_type = "NISHITA"
    except TypeError:
        pass
    world.node_tree.links.new(sky.outputs["Color"], world.node_tree.nodes["Background"].inputs["Color"])
    world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.2
    sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
    sun.data.energy = 3
    sun.data.angle = math.radians(2)
    sun.rotation_euler = (math.radians(45), 0, math.radians(35))
    scene.collection.objects.link(sun)
    for eng in ("BLENDER_EEVEE_NEXT", "BLENDER_EEVEE"):
        try:
            scene.render.engine = eng
            break
        except TypeError:
            continue
    scene.view_settings.view_transform = "Standard"
    scene.render.resolution_x, scene.render.resolution_y = 1600, 1000
    cam = bpy.data.objects.new("Cam", bpy.data.cameras.new("Cam"))
    scene.collection.objects.link(cam)
    scene.camera = cam
    shots = {"top": ((0, 0, 90), (0, 0, 0), 70), "persp": ((-46, 40, 34), (2, -2, 0), None),
             "market": ((4, 4, 9), (20, 18, 1.5), None), "yard": ((-6, 6, 4), (-16, 16, 1.5), None),
             "park": ((-6, -6, 3), (-18, -20, 2), None), "walkin": ((-9.3, 2.5, 1.6), (-9, 9, 1.1), None),
             "under": ((25.5, 15.5, 1.6), (19, 17.5, 1.2), None), "cabin": ((28.5, -24.5, 1.7), (28.5, -28.5, 1.2), None), "constr": ((6, -6, 5), (17, -20, 2), None)}
    for nm, (pos, tgt, ortho) in shots.items():
        cam.location = pos
        d = Vector(tgt) - Vector(pos)
        cam.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
        cam.data.type = "ORTHO" if ortho else "PERSP"
        cam.data.lens = 24
        cam.data.clip_end = 500
        if ortho:
            cam.data.ortho_scale = ortho
            scene.render.resolution_x = 1100
            scene.render.resolution_y = 1100
        else:
            scene.render.resolution_x, scene.render.resolution_y = 1600, 1000
        scene.render.filepath = os.path.join(HERE, "preview_arena_art_%s.png" % nm)
        bpy.ops.render.render(write_still=True)
    log("previews", list(shots))
log("DONE")
