"""Materials and furniture for L_Arena_Wide. Run by vt_build_arena_wide.py; safe to run again (rebuilds in place).

M_VT_World maps a texture by world position, so one plain cube of any size gets even tiles without a mesh of its own.
"""
import os
import unreal

EXP = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "Arena", "Export", "Room"))
ART = "/Game/VendingTower/Maps/Art"
TEX = ART + "/Textures/T_VT_Arena_"
eal, mel = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()

# name: texture, metres per repeat, tint. The ground ones repeat like the merged ground of L_Arena, so no seam shows.
SURFACES = {
    "Asphalt": ("WornAsphalt", 4, (1, 1, 1)), "Dirt": ("Dirt", 4, (1, 1, 1)), "Grass": ("LeafyGrass", 4, (0.8, 1, 0.7)),
    "Road": ("Asphalt02", 4, (1, 1, 1)), "Tile": ("PatternedPaving", 3, (1, 1, 1)), "Wall": ("ConcreteBlockWall", 2, (1, 1, 1)),
    "Building": ("PlasteredWall03", 2, (1, 1, 1)), "Cream": ("PlasteredWall03", 2, (1.0, 0.86, 0.6)), "Mint": ("PlasteredWall03", 2, (0.55, 0.9, 0.75)),
    "Coral": ("PlasteredWall03", 2, (1.0, 0.5, 0.38)), "Sky": ("PlasteredWall03", 2, (0.5, 0.75, 1.0)), "Block": ("ConcreteBlockWall", 2, (0.85, 0.8, 0.72)),
    "Concrete": ("ConcreteWall008", 2, (0.75, 0.75, 0.75)), "Stairs": ("ConcreteFloor02", 2, (1, 1, 1)), "Roof": ("ConcreteFloor02", 2, (0.5, 0.5, 0.55)),
    "Pavers": ("ConcretePavers", 2, (1, 1, 1)), "Wood": ("WoodPlanks", 2, (1, 1, 1)), "Trunk": ("WoodPlanks", 1, (0.45, 0.35, 0.3)),
    "Scaffold": ("WeatheredPlanks", 2, (1, 1, 1)), "Hedge": ("ForestLeaves02", 2, (0.25, 0.55, 0.18)), "Rail": ("MetalPlate", 1, (0.7, 0.7, 0.72)),
    "Container_open": ("CorrugatedIron02", 2, (0.35, 0.7, 0.8)), "ContainerRed": ("CorrugatedIron02", 2, (1.0, 0.35, 0.25)),
    "Metal": ("CorrugatedIron02", 2, (0.8, 0.82, 0.85)), "Truck": ("PlasteredWall03", 4, (1.0, 0.5, 0.05)),
    "Trim": ("MetalPlate", 2, (0.12, 0.13, 0.15)), "TrimWood": ("WoodPlanks", 1, (0.5, 0.33, 0.22)),
    "AwningRed": ("CorrugatedIron02", 1, (0.9, 0.1, 0.07)), "AwningGreen": ("CorrugatedIron02", 1, (0.1, 0.55, 0.2)),
    "AwningBlue": ("CorrugatedIron02", 1, (0.1, 0.3, 0.85)), "AwningYellow": ("CorrugatedIron02", 1, (1.0, 0.65, 0.05)),
}
UV = """float3 a = abs(N);
float2 uv = a.z > 0.5 ? P.xy : (a.x > 0.5 ? float2(P.y, -P.z) : float2(P.x, -P.z));
return uv / (100 * Size);"""
NORMAL = """float3 a = abs(N);
if (a.z > 0.5) return float3(T.x, T.y, T.z * sign(N.z));
if (a.x > 0.5) return float3(T.z * sign(N.x), T.x, -T.y);
return float3(T.x, T.z * sign(N.y), -T.y);"""


def asset(path, cls, factory):
    if eal.does_asset_exist(path):
        return unreal.load_asset(path)
    folder, name = path.rsplit("/", 1)
    return tools.create_asset(name, folder, cls, factory)


def node(m, cls, x, y, **props):
    e = mel.create_material_expression(m, getattr(unreal, "MaterialExpression" + cls), x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def custom(m, x, y, code, out, inputs):
    e = node(m, "Custom", x, y, code=code, output_type=out)
    pins = []
    for n in inputs:
        i = unreal.CustomInput()
        i.set_editor_property("input_name", n)
        pins.append(i)
    e.set_editor_property("inputs", pins)
    for n, src in inputs.items():
        mel.connect_material_expressions(src, "RGB" if n == "T" else "", e, n)
    return e


def world_instance(name):
    return ART + "/Surfaces/MI_VT_World_" + name.replace("_", "").replace("Containeropen", "ContainerOpen")


def materials(rebuild=True):
    """rebuild=False only makes what is missing and leaves shared assets alone."""
    if not rebuild and eal.does_asset_exist(ART + "/M_VT_World"):
        return instances(unreal.load_asset(ART + "/M_VT_World"), unreal.load_asset(ART + "/M_VT_Glass"), False)
    MP = unreal.MaterialProperty
    m = asset(ART + "/M_VT_World", unreal.Material, unreal.MaterialFactoryNew())
    mel.delete_all_material_expressions(m)
    m.set_editor_property("tangent_space_normal", False)
    pos = node(m, "WorldPosition", -1500, 0)
    nrm = node(m, "VertexNormalWS", -1500, 150)
    size = node(m, "ScalarParameter", -1500, 300, parameter_name="Size", default_value=2.0)
    uv = custom(m, -1200, 0, UV, unreal.CustomMaterialOutputType.CMOT_FLOAT2, {"P": pos, "N": nrm, "Size": size})
    tex = {}
    for i, (p, k, st) in enumerate((("BaseColor", "D", "COLOR"), ("RoughnessMap", "R", "LINEAR_COLOR"), ("Normal", "N", "NORMAL"))):
        t = node(m, "TextureSampleParameter2D", -850, 300 * i, texture=unreal.load_asset(TEX + "WoodPlanks_" + k), parameter_name=p,
                 sampler_type=getattr(unreal.MaterialSamplerType, "SAMPLERTYPE_" + st))
        mel.connect_material_expressions(uv, "", t, "UVs")
        tex[k] = t
    tint = node(m, "VectorParameter", -850, -250, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1))
    mul = node(m, "Multiply", -450, -100)
    mel.connect_material_expressions(tex["D"], "RGB", mul, "A")
    mel.connect_material_expressions(tint, "", mul, "B")
    mel.connect_material_property(mul, "", MP.MP_BASE_COLOR)
    mel.connect_material_property(tex["R"], "R", MP.MP_ROUGHNESS)
    n = custom(m, -450, 600, NORMAL, unreal.CustomMaterialOutputType.CMOT_FLOAT3, {"T": tex["N"], "N": nrm})
    mel.connect_material_property(n, "", MP.MP_NORMAL)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)

    return instances(m, glass(), True)


def picture(name, folder):
    t = unreal.AssetImportTask()
    t.filename, t.destination_path, t.destination_name = os.path.join(os.path.dirname(EXP), name + ".png"), folder, name
    t.automated = t.replace_existing = True
    tools.import_asset_tasks([t])
    a = unreal.load_asset(folder + "/" + name)
    if not a:
        raise RuntimeError("import failed: " + name)
    eal.save_loaded_asset(a)
    return a


def shiny(path, tex, uv=None):
    """Colour from the picture; its alpha runs from dull (0) to glass (1)."""
    MP = unreal.MaterialProperty
    m = asset(path, unreal.Material, unreal.MaterialFactoryNew())
    mel.delete_all_material_expressions(m)
    t = node(m, "TextureSample", -700, 0, texture=tex)
    if uv:
        pos, nrm = node(m, "WorldPosition", -1500, 0), node(m, "VertexNormalWS", -1500, 150)
        size = node(m, "Constant", -1500, 300, r=uv)
        mel.connect_material_expressions(custom(m, -1100, 0, UV, unreal.CustomMaterialOutputType.CMOT_FLOAT2, {"P": pos, "N": nrm, "Size": size}), "", t, "UVs")
    r = node(m, "LinearInterpolate", -300, 200, const_a=0.75, const_b=0.1)
    mel.connect_material_expressions(t, "A", r, "Alpha")
    mel.connect_material_property(t, "RGB", MP.MP_BASE_COLOR)
    mel.connect_material_property(r, "", MP.MP_ROUGHNESS)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def glass():
    """The panes of the box-built walls: reflections and dust, mapped by world position."""
    return shiny(ART + "/M_VT_Glass", picture("T_VT_Glass", ART + "/Textures"), 1.8)


def windows():
    """The windows of the shop and store models (slot "Window")."""
    return shiny(ART + "/Props/M_VT_Windows", picture("T_VT_Windows", ART + "/Props"))


def instances(m, g, rebuild):
    out = {"Glass": g}
    for name, (t, metres, rgb) in SURFACES.items():
        if not rebuild and eal.does_asset_exist(world_instance(name)):
            out[name] = unreal.load_asset(world_instance(name))
            continue
        mi = asset(world_instance(name), unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, m)
        for p, k in (("BaseColor", "D"), ("RoughnessMap", "R"), ("Normal", "N")):
            mel.set_material_instance_texture_parameter_value(mi, p, unreal.load_asset(TEX + t + "_" + k))
        mel.set_material_instance_scalar_parameter_value(mi, "Size", metres)
        mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(*rgb, 1))
        eal.save_loaded_asset(mi)
        out[name] = mi
    return out


def keep_normals(options):
    """The models bring their own corner normals (prop_mesh.crisp). Unreal would smooth over flat panels again."""
    options.static_mesh_import_data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)


def screens(rebuild=True):
    """One glowing picture for every lit screen: ticket gates, kiosks, arcade machines, monitors."""
    path = ART + "/Props/MI_VT_Screens"
    if not rebuild and eal.does_asset_exist(path):
        return unreal.load_asset(path)
    t = unreal.AssetImportTask()
    t.filename, t.destination_path, t.destination_name = os.path.join(os.path.dirname(EXP), "Subway", "T_VT_Screens.png"), ART + "/Props", "T_VT_Screens"
    t.automated = t.replace_existing = True
    tools.import_asset_tasks([t])
    tex, sign = unreal.load_asset(ART + "/Props/T_VT_Screens"), unreal.load_asset(ART + "/Subway/M_VT_Sign")
    if not tex or not sign:
        raise RuntimeError("screens need T_VT_Screens.png and Subway/M_VT_Sign (vt_build_subway_art.py)")
    mi = asset(path, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, sign)
    mel.set_material_instance_texture_parameter_value(mi, "BaseColor", tex)
    mel.set_material_instance_scalar_parameter_value(mi, "Glow", 0.55)
    eal.save_loaded_asset(tex)
    eal.save_loaded_asset(mi)
    return mi


def furniture(rebuild=True):
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)

    def load(src, name, options=None):
        t = unreal.AssetImportTask()
        t.filename, t.destination_path, t.destination_name = src, ART + "/Props", name
        t.automated = t.replace_existing = True
        t.options = options
        tools.import_asset_tasks([t])
        a = unreal.load_asset(ART + "/Props/" + name)
        if not a:
            raise RuntimeError("import failed: " + src)
        return a

    out, lit = {}, screens(rebuild)
    for f in sorted(os.listdir(EXP)):
        if not f.endswith(".fbx"):
            continue
        key = f[len("SM_VT_Prop_"):-4]
        if not rebuild and eal.does_asset_exist(ART + "/Props/" + f[:-4]):
            out[key.lower()] = unreal.load_asset(ART + "/Props/" + f[:-4])
            continue
        o = unreal.FbxImportUI()
        o.import_materials = o.import_textures = o.automated_import_should_detect_type = False
        o.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
        o.static_mesh_import_data.combine_meshes = True
        o.static_mesh_import_data.auto_generate_collision = False
        keep_normals(o)
        mesh = load(os.path.join(EXP, f), f[:-4], o)
        tex = load(os.path.join(EXP, "T_VT_Prop_%s_BaseColor.png" % key), "T_VT_Prop_%s_BaseColor" % key)
        mi = asset(ART + "/Props/MI_VT_Prop_" + key, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, unreal.load_asset(ART + "/Props/M_VT_Prop"))
        mel.set_material_instance_texture_parameter_value(mi, "BaseColor", tex)
        for i, slot in enumerate(mesh.static_materials):
            mesh.set_material(i, lit if str(slot.material_slot_name) == "Screen" else mi)
        sub.remove_collisions(mesh)
        sub.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.BOX)      # a plain box: nobody gets caught on table legs
        for a in (tex, mi, mesh):
            eal.save_loaded_asset(a)
        out[key.lower()] = mesh
    return out
