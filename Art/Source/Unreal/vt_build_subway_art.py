"""Materials, meshes and signs for L_Arena_Subway. Run by vt_build_arena_subway.py; safe to run again (rebuilds in place)."""
import os
import unreal
import vt_build_room_art as room_art

EXP = os.path.join(os.path.dirname(room_art.EXP), "Subway")
ART, SUB = room_art.ART, room_art.ART + "/Subway"
eal, mel, tools = room_art.eal, room_art.mel, room_art.tools

# name: texture, metres per repeat, tint (see vt_build_room_art.py)
SURFACES = {
    "StationFloor": ("StationFloor", 2.4, (1, 1, 1)), "ShopFloor": ("StationFloor", 1.6, (1.5, 1.42, 1.25)), "Guide": ("GuideBlock", 1.2, (1, 1, 1)),
    "StationWall": ("SubwayTile", 2, (1, 1, 1)), "WallGreen": ("SubwayTile", 2, (0.45, 0.8, 0.62)), "WallBlue": ("SubwayTile", 2, (0.45, 0.66, 0.95)),
    "Ceiling": ("CeilingPanel", 1.2, (1, 1, 1)), "Pillar": ("SubwayTile", 1, (1.0, 0.52, 0.22)), "Shutter": ("CorrugatedIron02", 1, (0.75, 0.78, 0.8)),
    "Tunnel": ("ConcreteWall008", 3, (0.22, 0.22, 0.24)), "Ballast": ("Dirt", 2, (0.45, 0.43, 0.42)), "Pink": ("PlasteredWall03", 2, (2.3, 1.35, 1.65)),
    "Night": ("PlasteredWall03", 2, (0.42, 0.3, 0.95)), "ShopCream": ("PlasteredWall03", 2, (2.3, 2.0, 1.45)), "ShopCoral": ("PlasteredWall03", 2, (2.3, 1.25, 0.95)),
    "ShopSky": ("PlasteredWall03", 2, (1.2, 1.7, 2.2)), "ShopMint": ("PlasteredWall03", 2, (1.25, 2.1, 1.7)), "ShopWhite": ("PlasteredWall03", 2, (2.2, 2.2, 2.15)),
    "ShopCeiling": ("PlasteredWall03", 2, (2.0, 2.0, 1.95)),
}
# colour, roughness, metallic, glow. The train moves, so its paint must not be mapped by world position.
PAINT = {
    "Body": ((0.62, 0.65, 0.68), 0.35, 0.3, 0), "Band": ((0.85, 0.16, 0.03), 0.4, 0, 0), "Dark": ((0.03, 0.03, 0.035), 0.6, 0, 0),
    "TrainFloor": ((0.18, 0.19, 0.2), 0.7, 0, 0), "Glass": ((0.10, 0.14, 0.16), 0.1, 0, 0.25), "Lamp": ((1.0, 0.95, 0.85), 0.5, 0, 6),
    "Seat": ((0.02, 0.22, 0.27), 0.7, 0, 0), "Trim": ((0.45, 0.47, 0.5), 0.3, 0.6, 0), "Nosing": ((0.8, 0.5, 0.02), 0.7, 0, 0),
    "Frame": ((0.05, 0.055, 0.06), 0.5, 0, 0), "Signal": ((1.0, 0.03, 0.02), 0.5, 0, 8), "Rail": ((0.35, 0.33, 0.31), 0.35, 0.8, 0),
    "Sleeper": ((0.16, 0.13, 0.11), 0.9, 0, 0), "Curtain": ((0.14, 0.02, 0.2), 0.9, 0, 0),
}


def load(src, folder, name, options=None):
    t = unreal.AssetImportTask()
    t.filename, t.destination_path, t.destination_name = src, folder, name
    t.automated = t.replace_existing = True
    t.options = options
    tools.import_asset_tasks([t])
    a = unreal.load_asset(folder + "/" + name)
    if not a:
        raise RuntimeError("import failed: " + src)
    return a


def simple(path, build):
    m = room_art.asset(path, unreal.Material, unreal.MaterialFactoryNew())
    mel.delete_all_material_expressions(m)
    build(m)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def build():
    """Returns (materials, meshes, signs)."""
    MP, node = unreal.MaterialProperty, room_art.node
    for name in ("StationFloor", "GuideBlock", "SubwayTile", "CeilingPanel"):
        for k in "DNR":
            t = load(os.path.join(EXP, "T_VT_Arena_%s_%s.png" % (name, k)), ART + "/Textures", "T_VT_Arena_%s_%s" % (name, k))
            t.set_editor_property("srgb", k == "D")
            t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP if k == "N" else unreal.TextureCompressionSettings.TC_DEFAULT)
            eal.save_loaded_asset(t)
    room_art.SURFACES.update(SURFACES)
    mats = room_art.materials(rebuild=False)

    def paint(m):
        c = node(m, "VectorParameter", -600, 0, parameter_name="Color", default_value=unreal.LinearColor(1, 1, 1, 1))
        r = node(m, "ScalarParameter", -600, 200, parameter_name="Roughness", default_value=0.5)
        t = node(m, "ScalarParameter", -600, 300, parameter_name="Metallic", default_value=0.0)
        g = node(m, "ScalarParameter", -600, 400, parameter_name="Glow", default_value=0.0)
        e = node(m, "Multiply", -300, 400)
        mel.connect_material_expressions(c, "", e, "A")
        mel.connect_material_expressions(g, "", e, "B")
        for x, p in ((c, MP.MP_BASE_COLOR), (r, MP.MP_ROUGHNESS), (t, MP.MP_METALLIC), (e, MP.MP_EMISSIVE_COLOR)):
            mel.connect_material_property(x, "", p)

    def sign(m):
        t = node(m, "TextureSampleParameter2D", -600, 0, texture=unreal.load_asset(ART + "/Textures/T_VT_Arena_StationFloor_D"), parameter_name="BaseColor")
        g = node(m, "ScalarParameter", -600, 400, parameter_name="Glow", default_value=0.7)
        r = node(m, "Constant", -600, 500, r=0.55)
        e = node(m, "Multiply", -300, 300)
        mel.connect_material_expressions(t, "RGB", e, "A")
        mel.connect_material_expressions(g, "", e, "B")
        mel.connect_material_property(t, "RGB", MP.MP_BASE_COLOR)
        mel.connect_material_property(r, "", MP.MP_ROUGHNESS)
        mel.connect_material_property(e, "", MP.MP_EMISSIVE_COLOR)

    m_paint, m_sign = simple(SUB + "/M_VT_Paint", paint), simple(SUB + "/M_VT_Sign", sign)

    def instance(name, parent):
        mi = room_art.asset(SUB + "/" + name, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, parent)
        return mi

    for name, (rgb, rough, metal, glow) in PAINT.items():
        mi = instance("MI_VT_Paint_" + name, m_paint)
        mel.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(*rgb, 1))
        for p, v in (("Roughness", rough), ("Metallic", metal), ("Glow", glow)):
            mel.set_material_instance_scalar_parameter_value(mi, p, v)
        eal.save_loaded_asset(mi)
        mats["P" + name] = mi

    signs = {}
    for f in sorted(os.listdir(EXP)):
        if f.startswith("T_VT_Sign_"):
            key = f[10:-4]
            mi = instance("MI_VT_Sign_" + key, m_sign)
            mel.set_material_instance_texture_parameter_value(mi, "BaseColor", load(os.path.join(EXP, f), SUB, f[:-4]))
            eal.save_loaded_asset(unreal.load_asset(SUB + "/" + f[:-4]))
            eal.save_loaded_asset(mi)
            signs[key] = mi

    gate = instance("MI_VT_Sub_Gate", unreal.load_asset(ART + "/Props/M_VT_Prop"))
    mel.set_material_instance_texture_parameter_value(gate, "BaseColor", load(os.path.join(EXP, "T_VT_Sub_Gate_BaseColor.png"), SUB, "T_VT_Sub_Gate_BaseColor"))
    eal.save_loaded_asset(unreal.load_asset(SUB + "/T_VT_Sub_Gate_BaseColor"))
    eal.save_loaded_asset(gate)

    lit = room_art.screens()
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    sub, meshes = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem), {}
    for f in sorted(os.listdir(EXP)):
        if not f.endswith(".fbx"):
            continue
        key = f[len("SM_VT_Sub_"):-4]
        o = unreal.FbxImportUI()
        o.import_materials = o.import_textures = o.automated_import_should_detect_type = False
        o.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
        o.static_mesh_import_data.combine_meshes = True
        o.static_mesh_import_data.auto_generate_collision = False
        if key == "Gate":
            room_art.keep_normals(o)
        mesh = load(os.path.join(EXP, f), SUB, f[:-4], o)
        for i, slot in enumerate(mesh.static_materials):
            n = str(slot.material_slot_name)
            mesh.set_material(i, gate if n == "Gate" else lit if n == "Screen" else signs["Station"] if n == "Sign" else mats["StationFloor"] if n == "Stairs" else mats["P" + ("TrainFloor" if n == "Floor" else n)])
        if key != "Gate":      # the gate brings a box around its cabinet: the green flaps must not narrow the passage
            sub.remove_collisions(mesh)
        if key in ("CarOpen", "CarOpenCab", "Stairs"):      # you walk through these: collide with the real shape
            mesh.get_editor_property("body_setup").set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        eal.save_loaded_asset(mesh)
        meshes[key] = mesh
    return mats, meshes, signs
