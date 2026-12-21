"""Build Cartoon Post-Process Master Material and 2 Material Instances.

Creates under /Game/VendingTower/FX/:
  - M_VT_CartoonPost      (Post-Process master material, After Tonemapping)
  - MI_VT_Cartoon_Anime   (Light anime style: clean navy outlines + smooth cel ramp)
  - MI_VT_Cartoon_Comic   (Heavy comic-book style: thick ink outlines + posterized ramp + halftone dots)
"""
import unreal

DEST = "/Game/VendingTower/FX"
tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary


def log(*args):
    msg = "[VT-Cartoon] " + " ".join(str(a) for a in args)
    unreal.log(msg)
    print(msg)


def get_or_create_asset(path, cls, factory):
    if eal.does_asset_exist(path):
        return unreal.load_asset(path)
    folder, name = path.rsplit("/", 1)
    return tools.create_asset(name, folder, cls, factory)


HLSL_CODE = r"""
float2 BaseColorUV = GetDefaultSceneTextureUV(Parameters, 14);
float2 BaseDepthUV = GetDefaultSceneTextureUV(Parameters, 1);
float2 BaseNormUV  = GetDefaultSceneTextureUV(Parameters, 8);

float2 DepthTexel = GetSceneTextureBufferSize(1).zw;
float2 NormTexel  = GetSceneTextureBufferSize(8).zw;

float3 SrcColor = SceneTextureLookup(BaseColorUV, 14, false).rgb;
float CenterDepth = SceneTextureLookup(BaseDepthUV, 1, false).r;
float3 CenterNorm = normalize(SceneTextureLookup(BaseNormUV, 8, false).xyz + float3(0.0, 0.0, 1e-5));

float Thickness   = max(0.5, LineThickness);
float DepthThresh = max(0.01, DepthThreshold);
float NormThresh  = max(0.05, NormalThreshold);
float FadeEndCm   = max(500.0, FadeEnd);

// Fade outlines and halftone smoothly into the far sky/horizon
float DistFade = 1.0 - smoothstep(FadeEndCm * 0.25, FadeEndCm, CenterDepth);
float IsSky = step(FadeEndCm * 1.8, CenterDepth);
float SkyMask = 1.0 - IsSky;

// 8-direction ring sampling for rounder, cleaner ink outlines
float2 Dirs[8];
Dirs[0] = float2( 1.0,  0.0);
Dirs[1] = float2(-1.0,  0.0);
Dirs[2] = float2( 0.0,  1.0);
Dirs[3] = float2( 0.0, -1.0);
Dirs[4] = float2( 0.7071,  0.7071);
Dirs[5] = float2(-0.7071,  0.7071);
Dirs[6] = float2( 0.7071, -0.7071);
Dirs[7] = float2(-0.7071, -0.7071);

float DepthEdge = 0.0;
float NormEdge = 0.0;
float LocalThick = Thickness * lerp(1.0, 0.65, saturate(CenterDepth / FadeEndCm));

[unroll]
for (int i = 0; i < 8; i++)
{
    float2 OffD = Dirs[i] * DepthTexel * LocalThick;
    float2 OffN = Dirs[i] * NormTexel * LocalThick;

    float SampleDepth = SceneTextureLookup(ClampSceneTextureUV(BaseDepthUV + OffD, 1), 1, false).r;
    float3 SampleNorm = normalize(SceneTextureLookup(ClampSceneTextureUV(BaseNormUV + OffN, 8), 8, false).xyz + float3(0.0, 0.0, 1e-5));

    float MinD = max(50.0, min(CenterDepth, SampleDepth));
    float RelDiff = abs(SampleDepth - CenterDepth) / MinD;
    DepthEdge = max(DepthEdge, RelDiff);

    float SameSurface = 1.0 - smoothstep(0.04, 0.20, RelDiff);
    float NDot = 1.0 - saturate(dot(CenterNorm, SampleNorm));
    NormEdge = max(NormEdge, NDot * SameSurface);
}

float DEdge = smoothstep(DepthThresh, DepthThresh * 1.85, DepthEdge);
float NEdge = smoothstep(NormThresh, NormThresh * 1.75, NormEdge) * SkyMask;
float Edge = saturate(max(DEdge, NEdge * 0.90)) * DistFade * saturate(InkStrength);

// Cel shading via softly averaged luminance (keeps textures crisp, prevents grass speckle)
float3 Col = max(SrcColor, float3(0.0, 0.0, 0.0));
float2 ColorTexel = GetSceneTextureBufferSize(14).zw;
float3 BlurCol = Col * 0.40;
BlurCol += SceneTextureLookup(ClampSceneTextureUV(BaseColorUV + float2( 1.5,  0.0) * ColorTexel, 14), 14, false).rgb * 0.15;
BlurCol += SceneTextureLookup(ClampSceneTextureUV(BaseColorUV + float2(-1.5,  0.0) * ColorTexel, 14), 14, false).rgb * 0.15;
BlurCol += SceneTextureLookup(ClampSceneTextureUV(BaseColorUV + float2( 0.0,  1.5) * ColorTexel, 14), 14, false).rgb * 0.15;
BlurCol += SceneTextureLookup(ClampSceneTextureUV(BaseColorUV + float2( 0.0, -1.5) * ColorTexel, 14), 14, false).rgb * 0.15;

float Lum = dot(Col, float3(0.2126, 0.7152, 0.0722));
float ShadeLum = dot(max(BlurCol, float3(0.0, 0.0, 0.0)), float3(0.2126, 0.7152, 0.0722));

float Steps = max(2.0, ShadeSteps);
float Str = saturate(ShadeStrength);
float Soft = clamp(ShadeSoftness, 0.01, 0.45);

float GammaLum = pow(max(ShadeLum, 0.0), 0.78);
float Scaled = GammaLum * Steps;
float BaseBand = floor(Scaled);
float FracBand = frac(Scaled);
float SmoothFrac = smoothstep(0.5 - Soft, 0.5 + Soft, FracBand);
float QuantGammaLum = (BaseBand + SmoothFrac) / Steps;
float QuantLum = pow(max(QuantGammaLum, 0.0), 1.0 / 0.78);

float Ratio = (ShadeLum > 1e-4) ? (QuantLum / ShadeLum) : 1.0;
Ratio = clamp(Ratio, 0.48, 1.38);
float3 CelCol = lerp(Col, Col * Ratio, Str * SkyMask);

// Vibrant pop saturation + contrast around midtone
float CelLum = dot(CelCol, float3(0.2126, 0.7152, 0.0722));
CelCol = lerp(float3(CelLum, CelLum, CelLum), CelCol, max(0.0, Saturation));
CelCol = saturate((CelCol - 0.5) * max(0.1, Contrast) + 0.5);

// 45-degree Ben-Day halftone dots strictly inside real shadow regions (comic-book style)
float HalftoneStr = saturate(HalftoneStrength);
if (HalftoneStr > 0.001 && SkyMask > 0.5)
{
    float Period = max(3.0, HalftonePeriod);
    float2 PixPos = GetViewportUV(Parameters) * View.ViewSizeAndInvSize.xy;
    float2 RotPos = float2(
        0.70710678 * PixPos.x - 0.70710678 * PixPos.y,
        0.70710678 * PixPos.x + 0.70710678 * PixPos.y
    );
    float2 Cell = frac(RotPos / Period) - 0.5;
    float Dist = length(Cell);

    float ShadowMask = 1.0 - smoothstep(0.08, 0.36, ShadeLum);
    float DotRadius = lerp(0.0, 0.43, ShadowMask);
    float Dot = 1.0 - smoothstep(DotRadius - 0.07, DotRadius + 0.04, Dist);
    float DotFade = lerp(0.60, 1.0, DistFade);
    CelCol = lerp(CelCol, OutlineColor, Dot * ShadowMask * HalftoneStr * DotFade);
}

// Final ink outline composite (suppress noisy micro-grass edges slightly using depth fade)
return saturate(lerp(CelCol, OutlineColor, Edge));
"""


def add_scalar(mat, name, default, x, y):
    p = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    p.set_editor_property("parameter_name", name)
    p.set_editor_property("default_value", float(default))
    return p


def add_vector(mat, name, default_rgba, x, y):
    p = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, x, y)
    p.set_editor_property("parameter_name", name)
    p.set_editor_property("default_value", unreal.LinearColor(*default_rgba))
    return p


def add_scene_tex(mat, tex_id, x, y):
    st = mel.create_material_expression(mat, unreal.MaterialExpressionSceneTexture, x, y)
    st.set_editor_property("scene_texture_id", tex_id)
    return st


def build_master():
    path = f"{DEST}/M_VT_CartoonPost"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mat = get_or_create_asset(path, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    mat.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
    mat.set_editor_property("blendable_priority", 10)

    wires = [
        ("BaseColorIn",      add_scene_tex(mat, unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0, -820, -480), "Color"),
        ("DepthIn",          add_scene_tex(mat, unreal.SceneTextureId.PPI_SCENE_DEPTH,         -820, -360), "Color"),
        ("NormalIn",         add_scene_tex(mat, unreal.SceneTextureId.PPI_WORLD_NORMAL,        -820, -240), "Color"),
        ("OutlineColor",     add_vector(mat, "OutlineColor", (0.05, 0.07, 0.16, 1.0),          -820, -100), ""),
        ("LineThickness",    add_scalar(mat, "LineThickness", 1.2,    -820,  60), ""),
        ("DepthThreshold",   add_scalar(mat, "DepthThreshold", 0.10,  -820, 140), ""),
        ("NormalThreshold",  add_scalar(mat, "NormalThreshold", 0.26, -820, 220), ""),
        ("FadeEnd",          add_scalar(mat, "FadeEnd", 9000.0,       -820, 300), ""),
        ("ShadeSteps",       add_scalar(mat, "ShadeSteps", 5.0,       -820, 380), ""),
        ("ShadeStrength",    add_scalar(mat, "ShadeStrength", 0.50,   -820, 460), ""),
        ("ShadeSoftness",    add_scalar(mat, "ShadeSoftness", 0.14,   -820, 540), ""),
        ("InkStrength",      add_scalar(mat, "InkStrength", 0.90,     -820, 620), ""),
        ("Saturation",       add_scalar(mat, "Saturation", 1.20,      -820, 700), ""),
        ("Contrast",         add_scalar(mat, "Contrast", 1.08,        -820, 780), ""),
        ("HalftoneStrength", add_scalar(mat, "HalftoneStrength", 0.0, -820, 860), ""),
        ("HalftonePeriod",   add_scalar(mat, "HalftonePeriod", 6.5,   -820, 940), ""),
    ]

    custom = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -180, 180)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    custom.set_editor_property("description", "VT_CartoonPost")
    custom.set_editor_property("code", HLSL_CODE)

    custom_inputs = []
    for name, _, _ in wires:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        custom_inputs.append(ci)
    custom.set_editor_property("inputs", custom_inputs)

    for name, node, out_pin in wires:
        mel.connect_material_expressions(node, out_pin, custom, name)

    mel.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    log("Built master material:", path)
    return mat


def build_instance(name, parent, outline_color, scalars):
    path = f"{DEST}/{name}"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mi = get_or_create_asset(path, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    mel.set_material_instance_vector_parameter_value(mi, "OutlineColor", unreal.LinearColor(*outline_color))
    for k, v in scalars.items():
        mel.set_material_instance_scalar_parameter_value(mi, k, float(v))
    eal.save_loaded_asset(mi)
    log("Built material instance:", path)
    return mi


def main():
    master = build_master()

    # 1. Light anime style: clean dark-navy outlines, smooth 4-band cel shading, vivid pop colors, no halftone
    build_instance(
        "MI_VT_Cartoon_Anime",
        master,
        outline_color=(0.05, 0.08, 0.20, 1.0),
        scalars={
            "LineThickness": 1.25,
            "DepthThreshold": 0.11,
            "NormalThreshold": 0.30,
            "FadeEnd": 10000.0,
            "ShadeSteps": 4.0,
            "ShadeStrength": 0.58,
            "ShadeSoftness": 0.10,
            "InkStrength": 0.90,
            "Saturation": 1.22,
            "Contrast": 1.06,
            "HalftoneStrength": 0.0,
            "HalftonePeriod": 6.5,
        },
    )

    # 2. Heavy comic-book style: thick black ink, crisp 4-band ramp, punchy color + Ben-Day halftone shadow dots
    build_instance(
        "MI_VT_Cartoon_Comic",
        master,
        outline_color=(0.012, 0.016, 0.035, 1.0),
        scalars={
            "LineThickness": 2.35,
            "DepthThreshold": 0.075,
            "NormalThreshold": 0.24,
            "FadeEnd": 13000.0,
            "ShadeSteps": 4.0,
            "ShadeStrength": 0.85,
            "ShadeSoftness": 0.035,
            "InkStrength": 0.98,
            "Saturation": 1.38,
            "Contrast": 1.18,
            "HalftoneStrength": 0.65,
            "HalftonePeriod": 6.0,
        },
    )

    log("Done!")


if __name__ == "__main__":
    main()
