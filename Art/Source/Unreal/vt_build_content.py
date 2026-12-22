"""Import the art into Content/VendingTower and build the L_Arena blockout.

Runs inside the Unreal editor. Headless, from the repo root (editor closed):
  & "C:\\Program Files\\Epic Games\\UE_5.8\\Engine\\Binaries\\Win64\\UnrealEditor-Cmd.exe" `
    "$PWD\\VendingTower.uproject" -ExecutePythonScript="$PWD\\Art\\Source\\Unreal\\vt_build_content.py" `
    -EnablePlugins=PythonScriptPlugin,EditorScriptingUtilities -unattended -nosplash -nullrhi -stdout
Or in an open editor with Python enabled: Tools > Execute Python Script.

Safe to run again: existing assets are reimported in place; the map is rebuilt.
Set VT_STEPS (env var) to a comma list to run only some steps: character,items,crane,arena
(also fx, ui: VT_STEPS=ui imports the fight HUD art from Art/Source/UI)
Use VT_STEPS=arena_art to refresh Arena assets in place without opening or saving a map.
"""
import os, json, runpy, sys
import unreal

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
ART = os.path.join(REPO, "Art", "Source")
STEPS = set((os.environ.get("VT_STEPS") or "character,items,crane,arena").split(","))

# UE 5.8 imports FBX through Interchange by default, which ignores FbxImportUI
# (target skeleton, physics asset, 30fps sampling, UCX collision). Use the classic
# FBX importer for this script so those options apply.
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")

tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary


def log(*a):
    msg = "[VT] " + " ".join(str(x) for x in a)
    unreal.log(msg)
    print(msg)


def import_file(src, dest, name=None, options=None):
    t = unreal.AssetImportTask()
    t.filename = src
    t.destination_path = dest
    if name:
        t.destination_name = name
    t.automated = True
    t.replace_existing = True
    t.save = True
    if options:
        t.options = options
    tools.import_asset_tasks([t])
    paths = list(t.imported_object_paths)
    log("import", os.path.basename(src), "->", paths)
    return [unreal.load_asset(p) for p in paths]


def texture(src, dest, name):
    import_file(src, dest, name)
    return unreal.load_asset(dest + "/" + name)


def asset(path, cls, factory):
    if eal.does_asset_exist(path):
        return unreal.load_asset(path)
    folder, name = path.rsplit("/", 1)
    return tools.create_asset(name, folder, cls, factory)


def master_material(path, damage=False):
    """BaseColor texture parameter (+ optional Damage 0..1 that darkens it)."""
    existed = eal.does_asset_exist(path)
    m = asset(path, unreal.Material, unreal.MaterialFactoryNew())
    if existed:
        return m
    tex = mel.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -700, 0)
    tex.set_editor_property("parameter_name", "BaseColor")
    rough = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -300, 250)
    rough.set_editor_property("r", 0.6)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    if damage:
        dmg = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -700, 300)
        dmg.set_editor_property("parameter_name", "Damage")
        dmg.set_editor_property("default_value", 0.0)
        dark = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -450, 120)
        dark.set_editor_property("const_b", 0.35)
        mel.connect_material_expressions(tex, "RGB", dark, "A")
        lerp = mel.create_material_expression(m, unreal.MaterialExpressionLinearInterpolate, -250, 0)
        mel.connect_material_expressions(tex, "RGB", lerp, "A")
        mel.connect_material_expressions(dark, "", lerp, "B")
        mel.connect_material_expressions(dmg, "", lerp, "Alpha")
        mel.connect_material_property(lerp, "", unreal.MaterialProperty.MP_BASE_COLOR)
    else:
        mel.connect_material_property(tex, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def instance(path, parent, tex):
    mi = asset(path, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    mel.set_material_instance_texture_parameter_value(mi, "BaseColor", tex)
    eal.save_loaded_asset(mi)
    return mi


def fbx_options(mesh_type, skeleton=None, anim_only=False, own_normals=False):
    o = unreal.FbxImportUI()
    o.import_materials = False
    o.import_textures = False
    o.automated_import_should_detect_type = False
    if mesh_type == "static":
        o.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
        o.import_mesh = True
        sd = o.static_mesh_import_data
        sd.combine_meshes = True
        sd.auto_generate_collision = False      # use the UCX_ hull/box from the FBX
        sd.generate_lightmap_u_vs = True
        if own_normals:
            sd.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    elif anim_only:
        o.mesh_type_to_import = unreal.FBXImportType.FBXIT_ANIMATION
        o.import_mesh = False
        o.import_animations = True
        o.skeleton = skeleton
        ad = o.anim_sequence_import_data
        ad.set_editor_property("animation_length", unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
        ad.set_editor_property("use_default_sample_rate", False)
        ad.set_editor_property("custom_sample_rate", 30)
        ad.set_editor_property("remove_redundant_keys", False)
    else:
        o.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
        o.import_mesh = True
        o.import_animations = False
        o.create_physics_asset = True
        if skeleton:
            o.skeleton = skeleton
    return o


# ------------------------------------------------------------------ character
if "character" in STEPS:
    SRC = os.path.join(ART, "Characters", "Vending", "Export")
    DEST = "/Game/VendingTower/Characters/Art"
    skel_path = DEST + "/SKEL_VT_Vending"
    skel = unreal.load_asset(skel_path) if eal.does_asset_exist(skel_path) else None
    import_file(os.path.join(SRC, "SK_VT_Vending.fbx"), DEST, "SK_VT_Vending", fbx_options("skeletal", skel))
    if skel is None:
        auto = DEST + "/SK_VT_Vending_Skeleton"
        if eal.does_asset_exist(auto):
            eal.rename_asset(auto, skel_path)
            red = unreal.find_object(None, auto + ".SK_VT_Vending_Skeleton")
            if red:
                tools.fixup_referencers([red])
            if eal.does_asset_exist(auto):
                eal.delete_asset(auto)
        skel = unreal.load_asset(skel_path)
    for auto, want in (("SK_VT_Vending_PhysicsAsset", "PHYS_VT_Vending"),):
        if eal.does_asset_exist(DEST + "/" + auto) and not eal.does_asset_exist(DEST + "/" + want):
            eal.rename_asset(DEST + "/" + auto, DEST + "/" + want)

    t_red = texture(os.path.join(SRC, "T_VT_Vending_Red_BaseColor.png"), DEST, "T_VT_Vending_Red_BaseColor")
    t_blue = texture(os.path.join(SRC, "T_VT_Vending_Blue_BaseColor.png"), DEST, "T_VT_Vending_Blue_BaseColor")
    m = master_material(DEST + "/M_VT_Vending")
    mi_red = instance(DEST + "/MI_VT_Vending_Red", m, t_red)
    instance(DEST + "/MI_VT_Vending_Blue", m, t_blue)
    # third colour for 1v1v1: the blue design with its blue panels turned green
    t_green = texture(os.path.join(SRC, "T_VT_Vending_Green_BaseColor.png"), DEST, "T_VT_Vending_Green_BaseColor")
    instance(DEST + "/MI_VT_Vending_Green", m, t_green)
    sk = unreal.load_asset(DEST + "/SK_VT_Vending")
    mats = sk.get_editor_property("materials")
    for sm in mats:
        sm.set_editor_property("material_interface", mi_red)
    sk.set_editor_property("materials", mats)
    eal.save_loaded_asset(sk)

    for f in sorted(os.listdir(SRC)):
        if f.startswith("A_VT_") and f.endswith(".fbx"):
            name = f[:-4]
            import_file(os.path.join(SRC, f), DEST, name, fbx_options("skeletal", skel, anim_only=True))

# ------------------------------------------------------------------ items
if "items" in STEPS:
    SRC = os.path.join(ART, "Items", "Export")
    DEST = "/Game/VendingTower/Items/Art"
    m = master_material(DEST + "/M_VT_Item", damage=True)
    for kind in ("Can", "Snack", "PetBottle", "GlassBottle"):
        import_file(os.path.join(SRC, "SM_VT_Item_%s.fbx" % kind), DEST, "SM_VT_Item_" + kind, fbx_options("static"))
        first = None
        for n in range(1, 10):
            png = os.path.join(SRC, "T_VT_Item_%s_%02d_BaseColor.png" % (kind, n))
            if not os.path.exists(png):
                break
            t = texture(png, DEST, "T_VT_Item_%s_%02d_BaseColor" % (kind, n))
            mi = instance(DEST + "/MI_VT_Item_%s_%02d" % (kind, n), m, t)
            first = first or mi
        sm = unreal.load_asset(DEST + "/SM_VT_Item_" + kind)
        sm.set_material(0, first)
        eal.save_loaded_asset(sm)

# ------------------------------------------------------------------ crane
if "crane" in STEPS:
    SRC = os.path.join(ART, "Crane", "Export")
    DEST = "/Game/VendingTower/Crane/Art"
    o = fbx_options("static")
    o.import_materials = True            # flat colors from the FBX: M_VT_Crane_*
    for name in ("SM_VT_Crane_Arm", "SM_VT_Crane_Hook", "SM_VT_Crane"):
        import_file(os.path.join(SRC, name + ".fbx"), DEST, name, o)

# ------------------------------------------------------------------ arena assets
if STEPS & {"arena", "arena_art"}:
    L = json.load(open(os.path.join(ART, "Arena", "arena_layout.json"), encoding="utf-8"))
    MAPS = "/Game/VendingTower/Maps"
    BLK = MAPS + "/Blockout"
    refresh_only = "arena" not in STEPS
    # blockout material with a Color parameter
    mpath = BLK + "/M_VT_Blockout"
    existed = eal.does_asset_exist(mpath)
    bm = asset(mpath, unreal.Material, unreal.MaterialFactoryNew())
    if not existed:
        col = mel.create_material_expression(bm, unreal.MaterialExpressionVectorParameter, -400, 0)
        col.set_editor_property("parameter_name", "Color")
        mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
        r = mel.create_material_expression(bm, unreal.MaterialExpressionConstant, -400, 200)
        r.set_editor_property("r", 0.8)
        mel.connect_material_property(r, "", unreal.MaterialProperty.MP_ROUGHNESS)
        mel.recompile_material(bm)
        eal.save_loaded_asset(bm)
    color_mi = {}
    for k, rgb in L["colors"].items():
        path = BLK + "/MI_VT_Blockout_" + k.capitalize()
        if refresh_only and eal.does_asset_exist(path):
            color_mi[k] = unreal.load_asset(path)
            continue
        mi = asset(path, unreal.MaterialInstanceConstant,
                   unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, bm)
        mel.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(*rgb, 1))
        eal.save_loaded_asset(mi)
        color_mi[k] = mi

    # ---- art (Art/Source/Arena/build_arena_art.py): textured surfaces and prop models.
    # The blockout cubes below stay as the collision (and carry the Buildable tags) but are not drawn.
    ASRC = os.path.join(ART, "Arena")
    AEXP = os.path.join(ASRC, "Export")
    ADST = MAPS + "/Art"
    have_art = os.path.isdir(AEXP)
    if refresh_only and not have_art:
        raise RuntimeError("Arena exports are required for the arena_art step")
    surf_mesh, prop_mesh = {}, {}
    surface_colors = set()
    if have_art:
        ent = json.load(open(os.path.join(ASRC, "Textures", "textures.json"), encoding="utf-8-sig"))
        tex_of = {e["color"]: e["id"] for e in ent}
        tex_of.setdefault("grass_hill", tex_of.get("grass"))
        tex_of.setdefault("container_open", tex_of.get("container"))
        tint = {"hedge": (0.25, 0.55, 0.18), "container": (0.35, 0.7, 0.8), "container_open": (0.35, 0.7, 0.8), "grass": (0.8, 1.0, 0.7), "grass_hill": (0.8, 1.0, 0.7)}
        loaded = {}

        def import_arena_asset(src, dest, name, cls, options=None, reuse=False):
            path = dest + "/" + name
            existing = unreal.load_asset(path) if eal.does_asset_exist(path) else None
            if reuse and isinstance(existing, cls):
                return existing
            if not os.path.isfile(src):
                raise FileNotFoundError(src)
            for imported in import_file(src, dest, name, options):
                if isinstance(imported, cls) and imported.get_path_name() == path + "." + name:
                    return imported
            raise RuntimeError("Arena import failed for " + path)

        def arena_tex(tid, suffix, kind):
            name = "T_VT_Arena_%s_%s" % ("".join(p.capitalize() for p in tid.split("_")), kind)
            if name not in loaded:
                src = os.path.join(ASRC, "Textures", tid, "%s_%s.jpg" % (tid, suffix))
                t = import_arena_asset(src, ADST + "/Textures", name, unreal.Texture2D, reuse=refresh_only)
                t.set_editor_property("srgb", kind == "D")
                t.set_editor_property("virtual_texture_streaming", False)
                if kind == "N":
                    t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
                    # Poly Haven exports OpenGL normals. Unreal uses the opposite Y convention.
                    t.set_editor_property("flip_green_channel", True)
                eal.save_loaded_asset(t, only_if_is_dirty=True)
                loaded[name] = t
            return loaded[name]

        spath = ADST + "/M_VT_ArenaSurface"
        default_color = arena_tex(ent[0]["id"], "diff", "D")
        default_roughness = arena_tex(ent[0]["id"], "rough", "R")
        default_normal = arena_tex(ent[0]["id"], "nor_gl", "N")
        sm = asset(spath, unreal.Material, unreal.MaterialFactoryNew())
        # This graph is generated here. Rebuild it so stale sampler defaults are repaired too.
        mel.delete_all_material_expressions(sm)
        d = mel.create_material_expression(sm, unreal.MaterialExpressionTextureSampleParameter2D, -800, -200)
        d.set_editor_property("texture", default_color)
        d.set_editor_property("parameter_name", "BaseColor")
        tn = mel.create_material_expression(sm, unreal.MaterialExpressionVectorParameter, -800, 50)
        tn.set_editor_property("parameter_name", "Tint")
        tn.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
        mul = mel.create_material_expression(sm, unreal.MaterialExpressionMultiply, -400, -150)
        mel.connect_material_expressions(d, "RGB", mul, "A")
        mel.connect_material_expressions(tn, "", mul, "B")
        mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
        r = mel.create_material_expression(sm, unreal.MaterialExpressionTextureSampleParameter2D, -800, 250)
        r.set_editor_property("texture", default_roughness)
        r.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        r.set_editor_property("parameter_name", "RoughnessMap")
        mel.connect_material_property(r, "R", unreal.MaterialProperty.MP_ROUGHNESS)
        n = mel.create_material_expression(sm, unreal.MaterialExpressionTextureSampleParameter2D, -800, 550)
        n.set_editor_property("texture", default_normal)
        n.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        n.set_editor_property("parameter_name", "Normal")
        mel.connect_material_property(n, "RGB", unreal.MaterialProperty.MP_NORMAL)
        mel.recompile_material(sm)
        eal.save_loaded_asset(sm)
        for f in sorted(os.listdir(AEXP)):
            if not (f.startswith("SM_VT_Arena_") and f.endswith(".fbx")):
                continue
            name = f[:-4]
            mesh = import_arena_asset(os.path.join(AEXP, f), ADST + "/Surfaces", name,
                                      unreal.StaticMesh, fbx_options("static"))
            color = next(k for k in L["colors"]
                         if "".join(p.capitalize() for p in k.split("_")) == name[len("SM_VT_Arena_"):])
            tid = tex_of.get(color)
            if tid:
                mi = asset(ADST + "/Surfaces/MI_VT_Arena_" + name[12:], unreal.MaterialInstanceConstant,
                           unreal.MaterialInstanceConstantFactoryNew())
                mel.set_material_instance_parent(mi, sm)
                mel.set_material_instance_texture_parameter_value(mi, "BaseColor", arena_tex(tid, "diff", "D"))
                mel.set_material_instance_texture_parameter_value(mi, "RoughnessMap", arena_tex(tid, "rough", "R"))
                mel.set_material_instance_texture_parameter_value(mi, "Normal", arena_tex(tid, "nor_gl", "N"))
                mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(*tint.get(color, (1, 1, 1)), 1))
                eal.save_loaded_asset(mi)
            else:
                mi = color_mi[color]
            mesh.set_material(0, mi)
            eal.save_loaded_asset(mesh)
            surf_mesh[name] = mesh
            surface_colors.add(color)
        prop_dir = ADST + "/Props"
        pm = master_material(prop_dir + "/M_VT_Prop")
        window = unreal.load_asset(prop_dir + "/M_VT_Windows")      # made by vt_build_room_art.windows()
        if not window:
            sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
            import vt_build_room_art
            window = vt_build_room_art.windows()
        for f in sorted(os.listdir(AEXP)):
            if not (f.startswith("SM_VT_Prop_") and f.endswith(".fbx")):
                continue
            name = f[:-4]
            key = name[len("SM_VT_Prop_"):]
            mesh = import_arena_asset(os.path.join(AEXP, f), prop_dir, name, unreal.StaticMesh,
                                      fbx_options("static", own_normals=True), reuse=refresh_only)
            texture_name = "T_VT_Prop_%s_BaseColor" % key
            t = import_arena_asset(os.path.join(AEXP, texture_name + ".png"), prop_dir,
                                   texture_name, unreal.Texture2D, reuse=refresh_only)
            mi = asset(prop_dir + "/MI_VT_Prop_" + key, unreal.MaterialInstanceConstant,
                       unreal.MaterialInstanceConstantFactoryNew())
            if mi.get_editor_property("parent") != pm:
                mel.set_material_instance_parent(mi, pm)
            if mel.get_material_instance_texture_parameter_value(mi, "BaseColor") != t:
                mel.set_material_instance_texture_parameter_value(mi, "BaseColor", t)
            if key == "Container":
                # The dent exposes the inside of the single-wall scan.
                overrides = mi.get_editor_property("base_property_overrides")
                overrides.set_editor_property("override_two_sided", True)
                overrides.set_editor_property("two_sided", True)
                mi.set_editor_property("base_property_overrides", overrides)
                mel.update_material_instance(mi)
            eal.save_loaded_asset(mi, only_if_is_dirty=True)
            for slot in range(len(mesh.get_editor_property("static_materials"))):
                want = window if str(mesh.static_materials[slot].material_slot_name) == "Window" else mi
                if mesh.get_material(slot) != want:
                    mesh.set_material(slot, want)
            eal.save_loaded_asset(mesh, only_if_is_dirty=True)
            # complex-as-simple: props with open shapes (legs, posts, canopies) collide with their real triangles
            bs = mesh.get_editor_property("body_setup")
            if bs:
                bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
                eal.save_loaded_asset(mesh)
            prop_mesh[key.lower()] = mesh

        missing_props = {b["mesh"] for b in L["boxes"] if b.get("mesh") not in (None, "-")} - prop_mesh.keys()
        if missing_props:
            raise RuntimeError("Missing Arena prop exports: " + ", ".join(sorted(missing_props)))

if "ui" in STEPS:
    # Fight HUD art (Art/Source/UI, drawn by build_ui_art.py): skill tiles, fighter portraits, hit vignette.
    # UVTHUDWidget loads /Game/VendingTower/UI/<name>; before this step it reads the PNGs from disk.
    UI = "/Game/VendingTower/UI"
    for n in ("T_VT_Skill_Dash", "T_VT_Skill_Throw", "T_VT_Skill_Hook",
              "T_VT_Portrait_Red", "T_VT_Portrait_Blue", "T_VT_Portrait_Green", "T_VT_HitVignette",
              "T_VT_Map_Arena", "T_VT_Map_Wide", "T_VT_Map_Subway"):   # map pictures for the create-room window
        t = texture(os.path.join(ART, "UI", n + ".png"), UI, n)
        t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        t.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        eal.save_loaded_asset(t)

if "fx" in STEPS:
    # Comic hit stickers (Art/Source/FX/HitPopups, used by AVTHitPopup): unlit translucent card, drawn over everything.
    FX = "/Game/VendingTower/FX"
    for n in ("Pow", "Bam", "Wham", "Kaboom", "Block"):
        t = texture(os.path.join(ART, "FX", "HitPopups", "T_VT_Hit_%s.png" % n), FX, "T_VT_Hit_" + n)
        t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        eal.save_loaded_asset(t)
    mpath = FX + "/M_VT_HitPopup"
    if eal.does_asset_exist(mpath):
        eal.delete_asset(mpath)
    m = asset(mpath, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("two_sided", True)
    m.set_editor_property("disable_depth_test", True)
    tx = mel.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -700, 0)
    tx.set_editor_property("parameter_name", "Tex")
    tx.set_editor_property("texture", unreal.load_asset(FX + "/T_VT_Hit_Pow"))
    fd = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -700, 300)
    fd.set_editor_property("parameter_name", "Fade")
    fd.set_editor_property("default_value", 1.0)
    mul = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -350, 200)
    mel.connect_material_expressions(tx, "A", mul, "A")
    mel.connect_material_expressions(fd, "", mul, "B")
    mel.connect_material_property(tx, "RGB", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_OPACITY)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    # which way the engine plane's texture reads: logged so AVTHitPopup faces it right
    plane = unreal.load_asset("/Engine/BasicShapes/Plane")
    sec = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(plane, 0, 0)
    log("fx plane verts/uvs", [(round(v.x), round(v.y), round(v.z)) for v in sec[0][:4]], [(round(u.x, 2), round(u.y, 2)) for u in sec[3][:4]])
    # skill energy (dash aura, afterimages, hook rope): additive glow, brighter at the edges
    epath = FX + "/M_VT_Energy"
    if eal.does_asset_exist(epath):
        eal.delete_asset(epath)
    e = asset(epath, unreal.Material, unreal.MaterialFactoryNew())
    e.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    e.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    e.set_editor_property("two_sided", True)
    col = mel.create_material_expression(e, unreal.MaterialExpressionVectorParameter, -900, 0)
    col.set_editor_property("parameter_name", "Color")
    col.set_editor_property("default_value", unreal.LinearColor(0.3, 0.9, 1.0, 1))
    fad = mel.create_material_expression(e, unreal.MaterialExpressionScalarParameter, -900, 250)
    fad.set_editor_property("parameter_name", "Fade")
    fad.set_editor_property("default_value", 1.0)
    fr = mel.create_material_expression(e, unreal.MaterialExpressionFresnel, -900, 450)
    fr.set_editor_property("exponent", 2.5)
    k = mel.create_material_expression(e, unreal.MaterialExpressionScalarParameter, -900, 650)
    k.set_editor_property("parameter_name", "Glow")
    k.set_editor_property("default_value", 4.0)
    rim = mel.create_material_expression(e, unreal.MaterialExpressionMultiply, -600, 500)
    mel.connect_material_expressions(fr, "", rim, "A")
    mel.connect_material_expressions(k, "", rim, "B")
    base = mel.create_material_expression(e, unreal.MaterialExpressionAdd, -450, 500)
    base.set_editor_property("const_b", 0.35)
    mel.connect_material_expressions(rim, "", base, "A")
    m1 = mel.create_material_expression(e, unreal.MaterialExpressionMultiply, -300, 100)
    mel.connect_material_expressions(col, "", m1, "A")
    mel.connect_material_expressions(base, "", m1, "B")
    m2 = mel.create_material_expression(e, unreal.MaterialExpressionMultiply, -150, 200)
    mel.connect_material_expressions(m1, "", m2, "A")
    mel.connect_material_expressions(fad, "", m2, "B")
    mel.connect_material_property(m2, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(e)
    eal.save_loaded_asset(e)
    # dash afterimage: translucent (not additive) so overlapping copies keep their own rainbow colour
    apath = FX + "/M_VT_Afterimage"
    if eal.does_asset_exist(apath):
        eal.delete_asset(apath)
    a = asset(apath, unreal.Material, unreal.MaterialFactoryNew())
    a.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    a.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    a.set_editor_property("used_with_skeletal_mesh", True)
    acol = mel.create_material_expression(a, unreal.MaterialExpressionVectorParameter, -900, 0)
    acol.set_editor_property("parameter_name", "Color")
    acol.set_editor_property("default_value", unreal.LinearColor(1, 0, 0, 1))
    afad = mel.create_material_expression(a, unreal.MaterialExpressionScalarParameter, -900, 300)
    afad.set_editor_property("parameter_name", "Fade")
    afad.set_editor_property("default_value", 1.0)
    afr = mel.create_material_expression(a, unreal.MaterialExpressionFresnel, -900, 450)
    afr.set_editor_property("exponent", 2.0)
    ae = mel.create_material_expression(a, unreal.MaterialExpressionMultiply, -500, 0)
    ae.set_editor_property("const_b", 1.6)
    mel.connect_material_expressions(acol, "", ae, "A")
    mel.connect_material_property(ae, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    aop0 = mel.create_material_expression(a, unreal.MaterialExpressionMultiply, -650, 450)
    aop0.set_editor_property("const_b", 0.5)
    mel.connect_material_expressions(afr, "", aop0, "A")
    aop1 = mel.create_material_expression(a, unreal.MaterialExpressionAdd, -500, 450)
    aop1.set_editor_property("const_b", 0.35)
    mel.connect_material_expressions(aop0, "", aop1, "A")
    aop = mel.create_material_expression(a, unreal.MaterialExpressionMultiply, -300, 350)
    mel.connect_material_expressions(aop1, "", aop, "A")
    mel.connect_material_expressions(afad, "", aop, "B")
    mel.connect_material_property(aop, "", unreal.MaterialProperty.MP_OPACITY)
    mel.recompile_material(a)
    eal.save_loaded_asset(a)
    # stacking-phase ghost: our character in see-through grey
    gpath = FX + "/M_VT_Ghost"
    if eal.does_asset_exist(gpath):
        eal.delete_asset(gpath)
    g = asset(gpath, unreal.Material, unreal.MaterialFactoryNew())
    g.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    g.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    g.set_editor_property("used_with_skeletal_mesh", True)
    gc = mel.create_material_expression(g, unreal.MaterialExpressionConstant3Vector, -600, 0)
    gc.set_editor_property("constant", unreal.LinearColor(0.55, 0.57, 0.6, 1))
    mel.connect_material_property(gc, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    gfr = mel.create_material_expression(g, unreal.MaterialExpressionFresnel, -800, 300)
    gfr.set_editor_property("exponent", 2.0)
    gm = mel.create_material_expression(g, unreal.MaterialExpressionMultiply, -600, 300)
    gm.set_editor_property("const_b", 0.45)
    mel.connect_material_expressions(gfr, "", gm, "A")
    ga = mel.create_material_expression(g, unreal.MaterialExpressionAdd, -400, 300)
    ga.set_editor_property("const_b", 0.3)
    mel.connect_material_expressions(gm, "", ga, "A")
    mel.connect_material_property(ga, "", unreal.MaterialProperty.MP_OPACITY)
    mel.recompile_material(g)
    eal.save_loaded_asset(g)
    log("fx done")

if "arena" in STEPS:
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    level_path = MAPS + "/L_Arena"
    if eal.does_asset_exist(level_path):
        les.load_level(level_path)
        for a in eas.get_all_level_actors():
            eas.destroy_actor(a)
    else:
        les.new_level(level_path)

    def visual(label, mesh, loc, rot, scale, folder, collide=False):
        a = eas.spawn_actor_from_class(unreal.StaticMeshActor, loc, rot)
        a.set_actor_label(label)
        a.set_actor_scale3d(scale)
        c = a.static_mesh_component
        c.set_static_mesh(mesh)
        c.set_collision_profile_name("BlockAll" if collide else "NoCollision")
        a.set_folder_path(folder)
        return a

    for name, mesh in sorted(surf_mesh.items()):
        visual(name, mesh, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0), unreal.Vector(1, 1, 1), "Art/Surfaces")
        if name == "SM_VT_Arena_Terrace":
            bb = mesh.get_bounding_box()
            log("terrace bounds", bb.min, bb.max)       # layout: x 1650..2250, y -1950..-1450

    cube = unreal.load_asset("/Engine/BasicShapes/Cube")
    for b in L["boxes"]:
        sx, sy, sz = b["s"]
        loc = unreal.Vector(b["c"][0], b["c"][1], b["z"] + sz / 2)
        a = eas.spawn_actor_from_class(unreal.StaticMeshActor, loc, unreal.Rotator(0, 0, 0))
        a.set_actor_label(b["name"])
        a.set_actor_scale3d(unreal.Vector(sx / 100, sy / 100, sz / 100))
        c = a.static_mesh_component
        c.set_static_mesh(cube)
        key = b.get("mesh")
        if b.get("hidden"):
            a.set_actor_hidden_in_game(True)
            c.set_collision_profile_name("InvisibleWall")
            a.set_folder_path("Bounds")
        else:
            c.set_material(0, color_mi[b["color"]])
            covered = key == "-" or key in prop_mesh if key else b["color"] in surface_colors
            if have_art and b.get("collide") == "mesh":   # the prop model collides instead (gen_arena.py)
                c.set_collision_profile_name("NoCollision")
            if have_art and covered:    # drawn by the art above; the cube is only collision
                c.set_visibility(False)
                c.set_editor_property("cast_shadow", False)
                a.set_folder_path("Collision/" + b.get("zone", "Misc"))
            else:
                a.set_folder_path("Blockout/" + b.get("zone", "Misc"))
        if b.get("tags"):
            a.set_editor_property("tags", [unreal.Name(t) for t in b["tags"]])
        if have_art and key and key != "-" and key in prop_mesh:
            mb = b.get("mesh_box", b)
            px, py, pz = mb["s"]
            yaw = 0
            if py > px:
                px, py, yaw = py, px, 90
            if b["name"] in ("Vending_Market_0", "Vending_Market_1", "Vending_Market_2"):      # backs to the shop, cans to the street
                yaw = -90
            elif b["name"] in ("Vending_Market_3", "Vending_Market_4"):      # side by side at the south wall
                px, py, yaw = 100, 90, 0
            visual(b["name"] + "_Art", prop_mesh[key], unreal.Vector(mb["c"][0], mb["c"][1], mb["z"]),
                   unreal.Rotator(0, 0, yaw), unreal.Vector(px / 100, py / 100, pz / 100), "Art/" + b.get("zone", "Misc"), collide=b.get("collide") == "mesh")

    for p in L["player_starts"]:
        a = eas.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(p["c"][0], p["c"][1], 100),
                                       unreal.Rotator(0, 0, p["yaw"]))
        a.set_actor_label(p["name"])
        a.set_folder_path("Gameplay")

    sun = eas.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 1000), unreal.Rotator(0, -50, 35))
    sun.set_actor_label("Sun")
    sun.light_component.set_editor_property("atmosphere_sun_light", True)
    sky = eas.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 1200), unreal.Rotator(0, 0, 0))
    sky.set_actor_label("SkyLight")
    sky.light_component.set_editor_property("real_time_capture", True)
    eas.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0)).set_actor_label("SkyAtmosphere")
    eas.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0, 0, -100), unreal.Rotator(0, 0, 0)).set_actor_label("HeightFog")
    for a in (sun, sky):
        a.set_folder_path("Lighting")
    ensure_bounds = runpy.run_path(os.path.join(os.path.dirname(__file__), "vt_fix_level_geometry.py"))
    ensure_bounds["ensure_arena_explore_bounds"](L, eas)
    if not les.save_current_level():
        raise RuntimeError("Could not save L_Arena")
    log("arena actors", len(eas.get_all_level_actors()))

if STEPS != {"arena_art"}:
    eal.save_directory("/Game/VendingTower", only_if_is_dirty=True, recursive=True)
log("DONE")
if os.environ.get("VT_QUIT", "1") == "1":
    unreal.SystemLibrary.quit_editor()
