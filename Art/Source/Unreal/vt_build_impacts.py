"""Run with Unreal -ExecutePythonScript after gen_audio.make_impacts()."""
import os
import unreal

tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
raw = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "Audio", "Raw"))

for kind in ("Light", "Heavy", "Kick", "Guard"):
    name = "SFX_VT_Impact_" + kind
    path = "/Game/VendingTower/Audio/" + name
    task = unreal.AssetImportTask()
    task.filename = os.path.join(raw, name + ".wav")
    task.destination_path = "/Game/VendingTower/Audio"
    task.destination_name = name
    task.automated = task.replace_existing = task.save = True
    tools.import_asset_tasks([task])
    if not task.imported_object_paths or not unreal.load_asset(path):
        raise RuntimeError("Failed to import " + name)

# Independent translucent overlay preserves the team material and its texture.
path = "/Game/VendingTower/FX/M_VT_Impact"
if eal.does_asset_exist(path):
    m = unreal.load_asset(path)
    mel.delete_all_material_expressions(m)
else:
    m = tools.create_asset("M_VT_Impact", "/Game/VendingTower/FX", unreal.Material, unreal.MaterialFactoryNew())
m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
m.set_editor_property("used_with_skeletal_mesh", True)


def node(cls, x, y, **props):
    expr = mel.create_material_expression(m, cls, x, y)
    for key, value in props.items():
        expr.set_editor_property(key, value)
    return expr


color = node(unreal.MaterialExpressionVectorParameter, -400, -300, parameter_name="Tint",
             default_value=unreal.LinearColor(2.4, 2.1, 1.7, 1))
strength = node(unreal.MaterialExpressionScalarParameter, -450, 350, parameter_name="Strength")
rim = node(unreal.MaterialExpressionFresnel, -950, 100, exponent=1.4, base_reflect_fraction=0.0)
guard = node(unreal.MaterialExpressionScalarParameter, -950, 310, parameter_name="Guard")
mask = node(unreal.MaterialExpressionLinearInterpolate, -620, 100, const_a=1.0)
opacity = node(unreal.MaterialExpressionMultiply, -240, 150)
for source, dest, pin in [(rim, mask, "B"), (guard, mask, "Alpha"),
                          (mask, opacity, "A"), (strength, opacity, "B")]:
    if not mel.connect_material_expressions(source, "", dest, pin):
        raise RuntimeError("Failed to connect " + pin)
if not (mel.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        and mel.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)):
    raise RuntimeError("Missing impact material output")
mel.recompile_material(m)
if not eal.save_loaded_asset(m, only_if_is_dirty=False):
    raise RuntimeError("Failed to save impact overlay")
unreal.log("VT impact assets ready")
