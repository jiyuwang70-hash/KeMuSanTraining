# -*- coding: utf-8 -*-
"""
UE 5.7 无头 Python 写实 PBR 纹理、材质库、Niagara 粒子与静态网格全自动导入脚本

升级特性：
1. 重建 /Game/KeMuSan/Materials 目录（避免 UE 5.7 Python delete_all_material_expressions !IsRooted() 崩溃）。
2. 批量导入 Poly Haven 1K 摄影级 PBR 贴图、真实树叶/松针 Alpha+法线、以及 4 套 1024x1024 现代建筑立面 PBR 贴图到 /Game/KeMuSan/Textures/，
   严格匹配 TextureCompressionSettings 与 SamplerType（Diffuse=sRGB, Normal=TC_NORMALMAP, Rough/Alpha/Metal=TC_GRAYSCALE）。
3. 构建完整纹理驱动 PBR 材质库（全部对 HISM 使用者启用 used_with_instanced_static_meshes=True）：
   - M_KeMuSan_Asphalt: World-Aligned asphalt_02 + 雨天水洼噪声低粗糙度镜面反射 + 雪天积雪混合
   - M_KeMuSan_Walkway: World-Aligned hexagonal_concrete_paving + Wetness + SnowTint
   - M_KeMuSan_Terrain: 顶点色权重(R=岩/砂,G=草,B=雪)驱动三层 World-Aligned 真实摄影贴图混合 + SnowTint
   - M_KeMuSan_Water: 双层反向滚动 UE 内置 water_n 波纹法线 + Fresnel 深青水色与天空反射
   - M_KeMuSan_CarPaint: 金属清漆车漆（融合 Epic T_CarPaintFlakes_N 微粒法线若可用）
   - M_KeMuSan_Glass: 真正半透明高光汽车玻璃（BLEND_Translucent, TLM_Surface, 单面朝外保证座舱与三面镜全透）
   - M_KeMuSan_TreeBark / M_KeMuSan_TreeLeaf_A / B / Pine（BLEND_Masked + MSM_TwoSidedFoliage 真实透绿镂空）
   - M_KeMuSan_Rock（boulder_01 苔藓山岩贴图 + SnowTint）
   - M_KeMuSan_Building_CBD / Office / Res / Brick（4 套完整 D/N/R/M 现代建筑 PBR 立面）
   - M_KeMuSan_VfxFire / VfxSmoke / VfxSpark（T_SmokeSubUV_8X8 软边翻滚序列帧 + DepthFade 告别二十面体与硬边）
   - M_KeMuSan_Rain / Snow（UV 柔和渐变透明雨丝与羽化雪花，告别粗白灯管）
4. 导入 Intermediate/GeneratedAssets/*.fbx 至 /Game/KeMuSan/Meshes/，自动绑定精确材质槽，
   对可变形车身启用 AllowCPUAccess；并验证 /Game/Characters/Mannequins/ 骨骼行人资产可正常加载。
"""
import os
import unreal

PROJECT_ROOT = os.path.abspath(unreal.Paths.project_dir())
EXT_TEX_ROOT = os.path.join(PROJECT_ROOT, "Intermediate", "ExternalAssets", "Textures")
FBX_DIR = os.path.join(PROJECT_ROOT, "Intermediate", "GeneratedAssets")
TEX_DEST = "/Game/KeMuSan/Textures"
MAT_DEST = "/Game/KeMuSan/Materials"
MESH_DEST = "/Game/KeMuSan/Meshes"
VFX_DEST = "/Game/KeMuSan/VFX"

DEFORMABLE_MESHES = {
    "SM_ExamCar_Body",
    "SM_HeavyTruck_Cab",
    "SM_HeavyTruck_Cargo",
    "SM_Traffic_Sedan_Body",
    "SM_Traffic_SUV_Body",
    "SM_Traffic_Van_Body",
    "SM_Traffic_Coupe_Body",
}


def ensure_dir(content_path):
    if not unreal.EditorAssetLibrary.does_directory_exist(content_path):
        unreal.EditorAssetLibrary.make_directory(content_path)


def safe_load_tex(path):
    return unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None


def import_texture(disk_path, asset_name, kind="color"):
    """kind: 'color' (sRGB), 'normal' (TC_NORMALMAP), 'linear' (TC_GRAYSCALE, sRGB=False)"""
    dest_path = f"{TEX_DEST}/{asset_name}"
    task = unreal.AssetImportTask()
    task.filename = disk_path
    task.destination_path = TEX_DEST
    task.destination_name = asset_name
    task.replace_existing = True
    task.automated = True
    task.save = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    tex = unreal.load_asset(dest_path)
    if not tex:
        unreal.log_warning(f"[KeMuSanImport] Texture import failed: {disk_path}")
        return None
    if kind == "normal":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
    elif kind == "linear":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_GRAYSCALE)
        tex.set_editor_property("srgb", False)
    else:
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
        tex.set_editor_property("srgb", True)
    unreal.EditorAssetLibrary.save_asset(dest_path)
    return tex


def import_all_textures():
    ensure_dir(TEX_DEST)
    tex_map = {}

    def try_ph(tid, tag, kind):
        for ext in ("jpg", "png"):
            p = os.path.join(EXT_TEX_ROOT, "PolyHaven", tid, f"T_{tid}_{tag}.{ext}")
            if os.path.isfile(p):
                tex_map[f"{tid}_{tag}"] = import_texture(p, f"T_{tid}_{tag}", kind)
                return

    for tid in [
        "asphalt_02", "concrete_floor_worn_001", "hexagonal_concrete_paving",
        "leafy_grass", "rocky_terrain_02", "snow_02", "bark_brown_02",
    ]:
        try_ph(tid, "D", "color")
        try_ph(tid, "N", "normal")
        try_ph(tid, "R", "linear")

    # Foliage (with Alpha png!)
    for mid in ["tree_small_02", "jacaranda_tree", "fir_tree_01"]:
        for tag, kind in [("D", "color"), ("A", "linear"), ("N", "normal"), ("R", "linear")]:
            for ext in ("jpg", "png"):
                p = os.path.join(EXT_TEX_ROOT, "Foliage", f"T_{mid}_{tag}.{ext}")
                if os.path.isfile(p):
                    tex_map[f"{mid}_{tag}"] = import_texture(p, f"T_{mid}_{tag}", kind)
                    break

    # Facades
    for fid in ["Facade_CBD", "Facade_Office", "Facade_ResWarm", "Facade_Brick"]:
        for tag, kind in [("D", "color"), ("N", "normal"), ("R", "linear"), ("M", "linear")]:
            p = os.path.join(EXT_TEX_ROOT, "Facades", f"T_{fid}_{tag}.png")
            if os.path.isfile(p):
                tex_map[f"{fid}_{tag}"] = import_texture(p, f"T_{fid}_{tag}", kind)

    # VFX soft fireball & smoke puff RGB + 独立灰度 Alpha（规避 UE 5.7 Python "A" 引脚连接不稳定问题）
    for vname in ["T_Vfx_Fireball", "T_Vfx_SmokePuff"]:
        p = os.path.join(EXT_TEX_ROOT, "VFX", f"{vname}.png")
        if os.path.isfile(p):
            tex_map[vname] = import_texture(p, vname, "color")
        pa = os.path.join(EXT_TEX_ROOT, "VFX", f"{vname}_A.png")
        if os.path.isfile(pa):
            tex_map[f"{vname}_A"] = import_texture(pa, f"{vname}_A", "linear")

    unreal.log(f"[KeMuSanImport] Imported {len(tex_map)} PBR textures into {TEX_DEST}")
    return tex_map


def new_mat(name, two_sided=False, blend=unreal.BlendMode.BLEND_OPAQUE, shading=unreal.MaterialShadingModel.MSM_DEFAULT_LIT, hism=True):
    factory = unreal.MaterialFactoryNew()
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, MAT_DEST, unreal.Material, factory)
    if not mat:
        return None
    mat.set_editor_property("used_with_instanced_static_meshes", bool(hism))
    mat.set_editor_property("two_sided", bool(two_sided))
    mat.set_editor_property("blend_mode", blend)
    mat.set_editor_property("shading_model", shading)
    return mat


def save_mat(mat, name):
    mel = unreal.MaterialEditingLibrary
    mel.layout_material_expressions(mat)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(f"{MAT_DEST}/{name}")
    unreal.log(f"[KeMuSanImport] Material built: {MAT_DEST}/{name}")
    return mat


def add_tex_sample(mat, tex, x, y, kind="color", uv_node=None):
    mel = unreal.MaterialEditingLibrary
    ts = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, x, y)
    ts.set_editor_property("texture", tex)
    if kind == "normal":
        ts.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    elif kind == "linear":
        ts.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
    else:
        ts.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    if uv_node is not None:
        mel.connect_material_expressions(uv_node, "", ts, "UVs")
    return ts


def add_world_xy_uv(mat, scale_val, x, y):
    mel = unreal.MaterialEditingLibrary
    wp = mel.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, x, y)
    mask = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, x + 200, y)
    mask.set_editor_property("r", True)
    mask.set_editor_property("g", True)
    mask.set_editor_property("b", False)
    mask.set_editor_property("a", False)
    mel.connect_material_expressions(wp, "", mask, "")
    mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, x + 380, y)
    sc = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, x + 200, y + 90)
    sc.set_editor_property("r", float(scale_val))
    mel.connect_material_expressions(mask, "", mul, "A")
    mel.connect_material_expressions(sc, "", mul, "B")
    return mul


def add_snow_lerp(mat, base_node, base_pin, x, y):
    mel = unreal.MaterialEditingLibrary
    snow_col = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, x - 180, y + 60)
    snow_col.set_editor_property("constant", unreal.LinearColor(0.88, 0.91, 0.96, 1.0))
    snow_amt = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x - 180, y + 160)
    snow_amt.set_editor_property("parameter_name", "SnowTint")
    snow_amt.set_editor_property("default_value", 0.0)
    lerp = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, x, y)
    mel.connect_material_expressions(base_node, base_pin, lerp, "A")
    mel.connect_material_expressions(snow_col, "", lerp, "B")
    mel.connect_material_expressions(snow_amt, "", lerp, "Alpha")
    return lerp


def build_simple_pbr(name, color, metallic=0.0, roughness=0.5, emissive_boost=0.0, two_sided=False, snow_tint=False, flake_normal=None):
    mat = new_mat(name, two_sided=two_sided)
    mel = unreal.MaterialEditingLibrary
    cp = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -600, -180)
    cp.set_editor_property("parameter_name", "Color")
    cp.set_editor_property("default_value", unreal.LinearColor(*color))
    if snow_tint:
        bc = add_snow_lerp(mat, cp, "", -300, -140)
        mel.connect_material_property(bc, "", unreal.MaterialProperty.MP_BASE_COLOR)
    else:
        mel.connect_material_property(cp, "", unreal.MaterialProperty.MP_BASE_COLOR)

    mp = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -450, 120)
    mp.set_editor_property("parameter_name", "Metallic")
    mp.set_editor_property("default_value", float(metallic))
    mel.connect_material_property(mp, "", unreal.MaterialProperty.MP_METALLIC)

    rp = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -450, 220)
    rp.set_editor_property("parameter_name", "Roughness")
    rp.set_editor_property("default_value", float(roughness))
    mel.connect_material_property(rp, "", unreal.MaterialProperty.MP_ROUGHNESS)

    if flake_normal is not None:
        tc = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -820, 320)
        tc.set_editor_property("u_tiling", 24.0)
        tc.set_editor_property("v_tiling", 24.0)
        ns = add_tex_sample(mat, flake_normal, -600, 320, kind="normal", uv_node=tc)
        flat = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -600, 480)
        flat.set_editor_property("constant", unreal.LinearColor(0.5, 0.5, 1.0, 1.0))
        lerp_n = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -320, 360)
        alpha = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -500, 560)
        alpha.set_editor_property("r", 0.22)
        mel.connect_material_expressions(flat, "", lerp_n, "A")
        mel.connect_material_expressions(ns, "", lerp_n, "B")
        mel.connect_material_expressions(alpha, "", lerp_n, "Alpha")
        mel.connect_material_property(lerp_n, "", unreal.MaterialProperty.MP_NORMAL)

    if emissive_boost > 0.0:
        ep = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -450, 320)
        ep.set_editor_property("parameter_name", "EmissiveBoost")
        ep.set_editor_property("default_value", float(emissive_boost))
        mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -200, 260)
        mel.connect_material_expressions(cp, "", mul, "A")
        mel.connect_material_expressions(ep, "", mul, "B")
        mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    return save_mat(mat, name)


def build_glass_material():
    """真正半透明高光汽车玻璃：单面朝外（车外反光深色高级感，车内座舱与三面镜全透！）。"""
    mat = new_mat("M_KeMuSan_Glass", two_sided=False, blend=unreal.BlendMode.BLEND_TRANSLUCENT, shading=unreal.MaterialShadingModel.MSM_DEFAULT_LIT, hism=True)
    mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE)
    mel = unreal.MaterialEditingLibrary
    col = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -420, -140)
    col.set_editor_property("constant", unreal.LinearColor(0.03, 0.06, 0.10, 1.0))
    mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    met = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -420, -20)
    met.set_editor_property("r", 0.20)
    mel.connect_material_property(met, "", unreal.MaterialProperty.MP_METALLIC)
    rgh = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -420, 60)
    rgh.set_editor_property("r", 0.04)
    mel.connect_material_property(rgh, "", unreal.MaterialProperty.MP_ROUGHNESS)
    opa = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -420, 150)
    opa.set_editor_property("parameter_name", "Opacity")
    opa.set_editor_property("default_value", 0.24)
    mel.connect_material_property(opa, "", unreal.MaterialProperty.MP_OPACITY)
    return save_mat(mat, "M_KeMuSan_Glass")


def build_asphalt_material(t):
    mat = new_mat("M_KeMuSan_Asphalt", two_sided=False, hism=True)
    mel = unreal.MaterialEditingLibrary
    uv = add_world_xy_uv(mat, 0.0022, -1600, -100)
    d_tex = t.get("asphalt_02_D")
    n_tex = t.get("asphalt_02_N")
    r_tex = t.get("asphalt_02_R")
    sd_tex = t.get("snow_02_D")
    sn_tex = t.get("snow_02_N")

    if d_tex:
        ds = add_tex_sample(mat, d_tex, -1040, -320, "color", uv)
        tint = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -1040, -120)
        tint.set_editor_property("constant", unreal.LinearColor(0.62, 0.63, 0.66, 1.0))
        base_mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -780, -260)
        mel.connect_material_expressions(ds, "RGB", base_mul, "A")
        mel.connect_material_expressions(tint, "", base_mul, "B")
        base_out = base_mul
    else:
        base_out = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -780, -260)
        base_out.set_editor_property("constant", unreal.LinearColor(0.11, 0.12, 0.13, 1.0))

    # 水洼掩膜（WorldPosition 低频噪声）
    wp = mel.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1400, 260)
    puddle_n = mel.create_material_expression(mat, unreal.MaterialExpressionNoise, -1140, 260)
    puddle_n.set_editor_property("scale", 0.0038)
    puddle_n.set_editor_property("levels", 3)
    puddle_n.set_editor_property("output_min", 0.0)
    puddle_n.set_editor_property("output_max", 1.0)
    mel.connect_material_expressions(wp, "", puddle_n, "Position")

    wet_param = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -960, 120)
    wet_param.set_editor_property("parameter_name", "Wetness")
    wet_param.set_editor_property("default_value", 0.0)

    # 干->湿颜色变暗
    wet_col = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -780, -100)
    wet_col.set_editor_property("constant", unreal.LinearColor(0.032, 0.038, 0.048, 1.0))
    lerp_wet = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -520, -200)
    mel.connect_material_expressions(base_out, "", lerp_wet, "A")
    mel.connect_material_expressions(wet_col, "", lerp_wet, "B")
    mel.connect_material_expressions(wet_param, "", lerp_wet, "Alpha")

    # SnowAmount 混合真实积雪纹理
    snow_param = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -560, 40)
    snow_param.set_editor_property("parameter_name", "SnowAmount")
    snow_param.set_editor_property("default_value", 0.0)
    snow_mask_mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -380, 110)
    mel.connect_material_expressions(snow_param, "", snow_mask_mul, "A")
    mel.connect_material_expressions(puddle_n, "", snow_mask_mul, "B")
    if sd_tex:
        sd_s = add_tex_sample(mat, sd_tex, -580, -60, "color", uv)
        snow_src = sd_s
        snow_pin = "RGB"
    else:
        snow_src = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -580, -60)
        snow_src.set_editor_property("constant", unreal.LinearColor(0.88, 0.91, 0.96, 1.0))
        snow_pin = ""
    lerp_snow = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -200, -180)
    mel.connect_material_expressions(lerp_wet, "", lerp_snow, "A")
    mel.connect_material_expressions(snow_src, snow_pin, lerp_snow, "B")
    mel.connect_material_expressions(snow_mask_mul, "", lerp_snow, "Alpha")
    mel.connect_material_property(lerp_snow, "", unreal.MaterialProperty.MP_BASE_COLOR)

    # Roughness: 真实沥青粗糙度 -> 雨天水洼 0.05 倒映城市与车灯
    if r_tex:
        rs = add_tex_sample(mat, r_tex, -880, 320, "linear", uv)
        r_dry_src = rs
        r_dry_pin = "R"
    else:
        r_dry_src = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -880, 320)
        r_dry_src.set_editor_property("r", 0.84)
        r_dry_pin = ""
    r_puddle = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -740, 420)
    r_puddle.set_editor_property("r", 0.05)
    lerp_wet_r = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -520, 300)
    mel.connect_material_expressions(r_dry_src, r_dry_pin, lerp_wet_r, "A")
    mel.connect_material_expressions(r_puddle, "", lerp_wet_r, "B")
    wet_puddle_mask = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -720, 220)
    mel.connect_material_expressions(wet_param, "", wet_puddle_mask, "A")
    mel.connect_material_expressions(puddle_n, "", wet_puddle_mask, "B")
    mel.connect_material_expressions(wet_puddle_mask, "", lerp_wet_r, "Alpha")
    mel.connect_material_property(lerp_wet_r, "", unreal.MaterialProperty.MP_ROUGHNESS)

    # Normal: 雨天水洼部分自动展平以形成镜面反射
    if n_tex:
        ns = add_tex_sample(mat, n_tex, -780, 560, "normal", uv)
        flat_n = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -780, 740)
        flat_n.set_editor_property("constant", unreal.LinearColor(0.5, 0.5, 1.0, 1.0))
        lerp_n = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -420, 580)
        mel.connect_material_expressions(ns, "RGB", lerp_n, "A")
        mel.connect_material_expressions(flat_n, "", lerp_n, "B")
        mel.connect_material_expressions(wet_puddle_mask, "", lerp_n, "Alpha")
        mel.connect_material_property(lerp_n, "", unreal.MaterialProperty.MP_NORMAL)
    return save_mat(mat, "M_KeMuSan_Asphalt")


def build_world_tiled_pbr(name, d_tex, n_tex, r_tex, uv_scale=0.0028, tint=(1.0, 1.0, 1.0), rgh_fallback=0.80, snow_tint=True, two_sided=False):
    mat = new_mat(name, two_sided=two_sided, hism=True)
    mel = unreal.MaterialEditingLibrary
    uv = add_world_xy_uv(mat, uv_scale, -1200, -100)
    if d_tex:
        ds = add_tex_sample(mat, d_tex, -780, -240, "color", uv)
        tc = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -780, -60)
        tc.set_editor_property("constant", unreal.LinearColor(tint[0], tint[1], tint[2], 1.0))
        mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -520, -200)
        mel.connect_material_expressions(ds, "RGB", mul, "A")
        mel.connect_material_expressions(tc, "", mul, "B")
        bc_node = mul
    else:
        bc_node = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -520, -200)
        bc_node.set_editor_property("constant", unreal.LinearColor(tint[0] * 0.5, tint[1] * 0.5, tint[2] * 0.5, 1.0))
    if snow_tint:
        bc_node = add_snow_lerp(mat, bc_node, "", -220, -180)
    mel.connect_material_property(bc_node, "", unreal.MaterialProperty.MP_BASE_COLOR)

    if r_tex:
        rs = add_tex_sample(mat, r_tex, -520, 160, "linear", uv)
        mel.connect_material_property(rs, "R", unreal.MaterialProperty.MP_ROUGHNESS)
    else:
        rc = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -520, 160)
        rc.set_editor_property("r", float(rgh_fallback))
        mel.connect_material_property(rc, "", unreal.MaterialProperty.MP_ROUGHNESS)

    if n_tex:
        ns = add_tex_sample(mat, n_tex, -520, 360, "normal", uv)
        mel.connect_material_property(ns, "RGB", unreal.MaterialProperty.MP_NORMAL)
    return save_mat(mat, name)


def build_terrain_material(t):
    """三层真实摄影贴图 World-Aligned 混合：VertexColor G=草地, R=岩石/砂土, B=雪峰 + 全局 SnowTint。"""
    mat = new_mat("M_KeMuSan_Terrain", two_sided=False, hism=True)
    mel = unreal.MaterialEditingLibrary
    uv_g = add_world_xy_uv(mat, 0.0014, -1500, -220)
    uv_r = add_world_xy_uv(mat, 0.0008, -1500, 180)
    vc = mel.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -920, 420)

    gd_raw = add_tex_sample(mat, t["leafy_grass_D"], -1260, -340, "color", uv_g)
    # 轻微调绿提升生机感，避免秋黄偏灰
    grass_tint = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -1260, -160)
    grass_tint.set_editor_property("constant", unreal.LinearColor(0.62, 0.96, 0.56, 1.0))
    gd = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -1040, -340)
    mel.connect_material_expressions(gd_raw, "RGB", gd, "A")
    mel.connect_material_expressions(grass_tint, "", gd, "B")
    rd = add_tex_sample(mat, t["rocky_terrain_02_D"], -1040, -100, "color", uv_r)
    sd = add_tex_sample(mat, t["snow_02_D"], -1040, 140, "color", uv_g)

    gn = add_tex_sample(mat, t["leafy_grass_N"], -1040, 560, "normal", uv_g)
    rn = add_tex_sample(mat, t["rocky_terrain_02_N"], -1040, 760, "normal", uv_r)

    # 先按 R 混入草地与岩石
    lerp_gr = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -620, -220)
    mel.connect_material_expressions(gd, "", lerp_gr, "A")
    mel.connect_material_expressions(rd, "RGB", lerp_gr, "B")
    mel.connect_material_expressions(vc, "R", lerp_gr, "Alpha")

    # 再按 B 混入高山积雪
    lerp_snow_alt = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -380, -140)
    mel.connect_material_expressions(lerp_gr, "", lerp_snow_alt, "A")
    mel.connect_material_expressions(sd, "RGB", lerp_snow_alt, "B")
    mel.connect_material_expressions(vc, "B", lerp_snow_alt, "Alpha")

    # 最后叠加冬季全局 SnowTint
    bc_final = add_snow_lerp(mat, lerp_snow_alt, "", -120, -120)
    mel.connect_material_property(bc_final, "", unreal.MaterialProperty.MP_BASE_COLOR)

    lerp_n = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -380, 600)
    mel.connect_material_expressions(gn, "RGB", lerp_n, "A")
    mel.connect_material_expressions(rn, "RGB", lerp_n, "B")
    mel.connect_material_expressions(vc, "R", lerp_n, "Alpha")
    mel.connect_material_property(lerp_n, "", unreal.MaterialProperty.MP_NORMAL)

    rgh = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -380, 260)
    rgh.set_editor_property("r", 0.88)
    mel.connect_material_property(rgh, "", unreal.MaterialProperty.MP_ROUGHNESS)
    return save_mat(mat, "M_KeMuSan_Terrain")


def build_water_material():
    """双层反向滚动波纹法线 + 菲涅尔深青江水色与天空反射。"""
    mat = new_mat("M_KeMuSan_Water", two_sided=True, hism=True)
    mel = unreal.MaterialEditingLibrary
    water_n = safe_load_tex("/Engine/Functions/Engine_MaterialFunctions02/ExampleContent/Textures/water_n.water_n")

    fres = mel.create_material_expression(mat, unreal.MaterialExpressionFresnel, -780, -60)
    col_deep = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -780, -280)
    col_deep.set_editor_property("constant", unreal.LinearColor(0.03, 0.14, 0.24, 1.0))
    col_refl = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -780, -170)
    col_refl.set_editor_property("constant", unreal.LinearColor(0.18, 0.36, 0.48, 1.0))
    lerp_c = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -420, -200)
    mel.connect_material_expressions(col_deep, "", lerp_c, "A")
    mel.connect_material_expressions(col_refl, "", lerp_c, "B")
    mel.connect_material_expressions(fres, "", lerp_c, "Alpha")
    mel.connect_material_property(lerp_c, "", unreal.MaterialProperty.MP_BASE_COLOR)

    met = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -420, 40)
    met.set_editor_property("r", 0.28)
    mel.connect_material_property(met, "", unreal.MaterialProperty.MP_METALLIC)
    rgh = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -420, 120)
    rgh.set_editor_property("r", 0.05)
    mel.connect_material_property(rgh, "", unreal.MaterialProperty.MP_ROUGHNESS)

    if water_n:
        uv1 = add_world_xy_uv(mat, 0.0012, -1600, 260)
        uv2 = add_world_xy_uv(mat, 0.00045, -1600, 500)
        pan1 = mel.create_material_expression(mat, unreal.MaterialExpressionPanner, -1040, 260)
        pan1.set_editor_property("speed_x", 0.035)
        pan1.set_editor_property("speed_y", 0.022)
        mel.connect_material_expressions(uv1, "", pan1, "Coordinate")
        pan2 = mel.create_material_expression(mat, unreal.MaterialExpressionPanner, -1040, 500)
        pan2.set_editor_property("speed_x", -0.018)
        pan2.set_editor_property("speed_y", 0.028)
        mel.connect_material_expressions(uv2, "", pan2, "Coordinate")

        ns1 = add_tex_sample(mat, water_n, -780, 260, "normal", pan1)
        ns2 = add_tex_sample(mat, water_n, -780, 500, "normal", pan2)
        blend = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -460, 380)
        a05 = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -640, 660)
        a05.set_editor_property("r", 0.5)
        mel.connect_material_expressions(ns1, "RGB", blend, "A")
        mel.connect_material_expressions(ns2, "RGB", blend, "B")
        mel.connect_material_expressions(a05, "", blend, "Alpha")
        mel.connect_material_property(blend, "", unreal.MaterialProperty.MP_NORMAL)
    return save_mat(mat, "M_KeMuSan_Water")


def build_uv_pbr_material(name, d_tex, n_tex, r_tex, m_tex=None, snow_tint=True, two_sided=False, alpha_tex=None, foliage=False, bright_blend=0.0):
    blend = unreal.BlendMode.BLEND_MASKED if alpha_tex else unreal.BlendMode.BLEND_OPAQUE
    shading = unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE if foliage else unreal.MaterialShadingModel.MSM_DEFAULT_LIT
    mat = new_mat(name, two_sided=(two_sided or foliage), blend=blend, shading=shading, hism=True)
    if alpha_tex:
        mat.set_editor_property("opacity_mask_clip_value", 0.35)
    mel = unreal.MaterialEditingLibrary

    cp = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -780, -340)
    cp.set_editor_property("parameter_name", "Color")
    cp.set_editor_property("default_value", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))

    if d_tex:
        ds = add_tex_sample(mat, d_tex, -780, -140, "color")
        mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -480, -220)
        mel.connect_material_expressions(ds, "RGB", mul, "A")
        mel.connect_material_expressions(cp, "", mul, "B")
        bc_node = mul
    else:
        bc_node = cp

    if bright_blend > 0.0:
        b_col = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -480, -40)
        b_col.set_editor_property("constant", unreal.LinearColor(0.84, 0.86, 0.89, 1.0))
        b_amt = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -480, 40)
        b_amt.set_editor_property("r", float(bright_blend))
        b_lerp = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -330, -180)
        mel.connect_material_expressions(bc_node, "", b_lerp, "A")
        mel.connect_material_expressions(b_col, "", b_lerp, "B")
        mel.connect_material_expressions(b_amt, "", b_lerp, "Alpha")
        bc_node = b_lerp

    if snow_tint:
        bc_node = add_snow_lerp(mat, bc_node, "", -200, -180)
    mel.connect_material_property(bc_node, "", unreal.MaterialProperty.MP_BASE_COLOR)

    if foliage:
        ss_mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -200, 10)
        ss_k = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 60)
        ss_k.set_editor_property("r", 0.45)
        mel.connect_material_expressions(bc_node, "", ss_mul, "A")
        mel.connect_material_expressions(ss_k, "", ss_mul, "B")
        mel.connect_material_property(ss_mul, "", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)

    if alpha_tex:
        al = add_tex_sample(mat, alpha_tex, -540, 120, "linear")
        mel.connect_material_property(al, "R", unreal.MaterialProperty.MP_OPACITY_MASK)

    if r_tex:
        rs = add_tex_sample(mat, r_tex, -540, 320, "linear")
        mel.connect_material_property(rs, "R", unreal.MaterialProperty.MP_ROUGHNESS)
    if m_tex:
        ms = add_tex_sample(mat, m_tex, -540, 500, "linear")
        mel.connect_material_property(ms, "R", unreal.MaterialProperty.MP_METALLIC)
    if n_tex:
        ns = add_tex_sample(mat, n_tex, -540, 680, "normal")
        mel.connect_material_property(ns, "RGB", unreal.MaterialProperty.MP_NORMAL)
    return save_mat(mat, name)


def build_vfx_card_material(name, rgb_tex=None, alpha_tex=None, is_fire=True):
    """100% UE 原生节点驱动的软边湍流火焰/浓烟材质：独立灰度 Alpha "R" 引脚确保 100% 连通、零硬边。"""
    blend = unreal.BlendMode.BLEND_TRANSLUCENT
    shading = unreal.MaterialShadingModel.MSM_UNLIT if is_fire else unreal.MaterialShadingModel.MSM_DEFAULT_LIT
    mat = new_mat(name, two_sided=True, blend=blend, shading=shading, hism=False)
    mel = unreal.MaterialEditingLibrary

    col = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -760, -240)
    col.set_editor_property("parameter_name", "Color")
    col.set_editor_property("default_value", unreal.LinearColor(1.0, 0.78, 0.48, 1.0) if is_fire else unreal.LinearColor(0.14, 0.14, 0.15, 1.0))

    boost = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -760, -60)
    boost.set_editor_property("parameter_name", "EmissiveBoost")
    boost.set_editor_property("default_value", 3.8 if is_fire else 0.0)

    opa_p = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -760, 40)
    opa_p.set_editor_property("parameter_name", "Opacity")
    opa_p.set_editor_property("default_value", 0.92 if is_fire else 0.74)

    if alpha_tex:
        as_node = add_tex_sample(mat, alpha_tex, -760, 260, "linear")
        mul_opa = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -340, 200)
        mel.connect_material_expressions(as_node, "R", mul_opa, "A")
        mel.connect_material_expressions(opa_p, "", mul_opa, "B")
        mel.connect_material_property(mul_opa, "", unreal.MaterialProperty.MP_OPACITY)
    else:
        mel.connect_material_property(opa_p, "", unreal.MaterialProperty.MP_OPACITY)

    if rgb_tex:
        ts = add_tex_sample(mat, rgb_tex, -760, 480, "color")
        mul_col = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -340, -180)
        mel.connect_material_expressions(ts, "RGB", mul_col, "A")
        mel.connect_material_expressions(col, "", mul_col, "B")

        if not is_fire:
            mel.connect_material_property(mul_col, "", unreal.MaterialProperty.MP_BASE_COLOR)
            rgh = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -340, -20)
            rgh.set_editor_property("r", 0.96)
            mel.connect_material_property(rgh, "", unreal.MaterialProperty.MP_ROUGHNESS)
        else:
            em_mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -140, -120)
            mel.connect_material_expressions(mul_col, "", em_mul, "A")
            mel.connect_material_expressions(boost, "", em_mul, "B")
            mel.connect_material_property(em_mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    else:
        mel.connect_material_property(col, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR if is_fire else unreal.MaterialProperty.MP_BASE_COLOR)

    return save_mat(mat, name)


def build_precip_material(name, is_rain=True):
    """细腻半透明羽化雨丝 / 柔和雪花（HISM 可用！）。"""
    mat = new_mat(name, two_sided=True, blend=unreal.BlendMode.BLEND_TRANSLUCENT, shading=unreal.MaterialShadingModel.MSM_UNLIT, hism=True)
    mel = unreal.MaterialEditingLibrary
    col = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -520, -140)
    col.set_editor_property("parameter_name", "Color")
    col.set_editor_property("default_value", unreal.LinearColor(0.84, 0.91, 1.0, 1.0) if is_rain else unreal.LinearColor(0.95, 0.98, 1.0, 1.0))
    boost = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -520, -20)
    boost.set_editor_property("parameter_name", "EmissiveBoost")
    boost.set_editor_property("default_value", 0.95 if is_rain else 1.25)
    em_mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -260, -100)
    mel.connect_material_expressions(col, "", em_mul, "A")
    mel.connect_material_expressions(boost, "", em_mul, "B")
    mel.connect_material_property(em_mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -740, 140)
    mask = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -460, 140)
    mask.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    if is_rain:
        mask.set_editor_property("code", "float sx = sin(saturate(UV.x) * 3.14159); float sy = sin(saturate(UV.y) * 3.14159); return sx * sx * pow(sy, 1.5) * 0.30;")
    else:
        mask.set_editor_property("code", "float d = length(UV - 0.5) * 2.0; float a = saturate(1.0 - d); return a * a * 0.72;")
    iu = unreal.CustomInput()
    iu.set_editor_property("input_name", "UV")
    mask.set_editor_property("inputs", [iu])
    mel.connect_material_expressions(uv, "", mask, "UV")
    mel.connect_material_property(mask, "", unreal.MaterialProperty.MP_OPACITY)
    return save_mat(mat, name)


def build_spark_material():
    mat = new_mat("M_KeMuSan_VfxSpark", two_sided=True, blend=unreal.BlendMode.BLEND_ADDITIVE, shading=unreal.MaterialShadingModel.MSM_UNLIT, hism=False)
    mel = unreal.MaterialEditingLibrary
    col = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -560, -120)
    col.set_editor_property("parameter_name", "Color")
    col.set_editor_property("default_value", unreal.LinearColor(1.0, 0.72, 0.25, 1.0))
    boost = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -560, 0)
    boost.set_editor_property("parameter_name", "EmissiveBoost")
    boost.set_editor_property("default_value", 12.0)
    uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -740, 140)
    glow = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -460, 140)
    glow.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    glow.set_editor_property("code", "float2 d = UV - 0.5; float r = saturate(1.0 - length(d) * 2.2); return r * r * r;")
    iu = unreal.CustomInput()
    iu.set_editor_property("input_name", "UV")
    glow.set_editor_property("inputs", [iu])
    mel.connect_material_expressions(uv, "", glow, "UV")
    em = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -220, -60)
    mel.connect_material_expressions(col, "", em, "A")
    mel.connect_material_expressions(boost, "", em, "B")
    em2 = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -40, 20)
    mel.connect_material_expressions(em, "", em2, "A")
    mel.connect_material_expressions(glow, "", em2, "B")
    mel.connect_material_property(em2, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(glow, "", unreal.MaterialProperty.MP_OPACITY)
    return save_mat(mat, "M_KeMuSan_VfxSpark")


def build_mirror_glass_material():
    """构建 3D 实体后视镜专用实时 RenderTarget 材质 M_KeMuSan_MirrorGlass。"""
    mat = new_mat("M_KeMuSan_MirrorGlass", two_sided=True, blend=unreal.BlendMode.BLEND_OPAQUE, shading=unreal.MaterialShadingModel.MSM_UNLIT, hism=False)
    mel = unreal.MaterialEditingLibrary
    tc = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1100, -100)

    mask_u = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -880, -240)
    mask_u.set_editor_property("r", True)
    mask_u.set_editor_property("g", False)
    mask_u.set_editor_property("b", False)
    mask_u.set_editor_property("a", False)
    mel.connect_material_expressions(tc, "", mask_u, "")

    mask_v = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -880, 60)
    mask_v.set_editor_property("r", False)
    mask_v.set_editor_property("g", True)
    mask_v.set_editor_property("b", False)
    mask_v.set_editor_property("a", False)
    mel.connect_material_expressions(tc, "", mask_v, "")

    one_minus_u = mel.create_material_expression(mat, unreal.MaterialExpressionOneMinus, -680, -160)
    mel.connect_material_expressions(mask_u, "", one_minus_u, "")
    one_minus_v = mel.create_material_expression(mat, unreal.MaterialExpressionOneMinus, -680, 140)
    mel.connect_material_expressions(mask_v, "", one_minus_v, "")

    flip_u = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -680, -60)
    flip_u.set_editor_property("parameter_name", "FlipU")
    flip_u.set_editor_property("default_value", 1.0)
    flip_v = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -680, 240)
    flip_v.set_editor_property("parameter_name", "FlipV")
    flip_v.set_editor_property("default_value", 0.0)

    lerp_u = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -460, -180)
    mel.connect_material_expressions(mask_u, "", lerp_u, "A")
    mel.connect_material_expressions(one_minus_u, "", lerp_u, "B")
    mel.connect_material_expressions(flip_u, "", lerp_u, "Alpha")

    lerp_v = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -460, 120)
    mel.connect_material_expressions(mask_v, "", lerp_v, "A")
    mel.connect_material_expressions(one_minus_v, "", lerp_v, "B")
    mel.connect_material_expressions(flip_v, "", lerp_v, "Alpha")

    append_uv = mel.create_material_expression(mat, unreal.MaterialExpressionAppendVector, -240, -40)
    mel.connect_material_expressions(lerp_u, "", append_uv, "A")
    mel.connect_material_expressions(lerp_v, "", append_uv, "B")

    tex_param = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, 0, -40)
    tex_param.set_editor_property("parameter_name", "MirrorTex")
    tex_param.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    default_tex = unreal.load_asset("/Engine/EngineResources/Black") or unreal.load_asset("/Engine/EngineResources/DefaultTexture")
    if default_tex:
        tex_param.set_editor_property("texture", default_tex)
    mel.connect_material_expressions(append_uv, "", tex_param, "UVs")

    tint = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, 40, 220)
    tint.set_editor_property("constant", unreal.LinearColor(0.96, 0.98, 1.0, 1.0))
    mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, 280, -20)
    mel.connect_material_expressions(tex_param, "RGB", mul, "A")
    mel.connect_material_expressions(tint, "", mul, "B")
    mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    return save_mat(mat, "M_KeMuSan_MirrorGlass")


def import_fbx_file(fbx_path, mats):
    asset_name = os.path.splitext(os.path.basename(fbx_path))[0]
    task = unreal.AssetImportTask()
    task.filename = fbx_path
    task.destination_path = MESH_DEST
    task.destination_name = asset_name
    task.replace_existing = True
    task.automated = True
    task.save = True

    options = unreal.FbxImportUI()
    options.import_mesh = True
    options.import_textures = False
    options.import_materials = False
    options.import_as_skeletal = False
    options.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH

    sm_opts = options.static_mesh_import_data
    sm_opts.combine_meshes = True
    sm_opts.generate_lightmap_u_vs = False
    sm_opts.auto_generate_collision = False
    sm_opts.import_uniform_scale = 1.0
    sm_opts.convert_scene = True
    sm_opts.convert_scene_unit = True
    sm_opts.build_nanite = False
    sm_opts.reorder_material_to_fbx_order = True
    task.options = options

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    asset_path = f"{MESH_DEST}/{asset_name}"
    sm = unreal.load_asset(asset_path)
    if not sm:
        unreal.log_error(f"[KeMuSanImport] Failed to load imported mesh: {asset_path}")
        return False

    if asset_name in DEFORMABLE_MESHES:
        sm.set_editor_property("allow_cpu_access", True)
        unreal.log(f"[KeMuSanImport] Enabled AllowCPUAccess on {asset_name}")

    static_mats = sm.get_editor_property("static_materials")
    for i, slot in enumerate(static_mats):
        sname = str(slot.material_slot_name).lower()
        target = mats["paint"]
        if "treebark" in sname or "trunk" in sname:
            target = mats["bark"]
        elif "treeleaf_pine" in sname or "pine" in sname:
            target = mats["leaf_pine"]
        elif "treeleaf_b" in sname:
            target = mats["leaf_b"]
        elif "treeleaf_a" in sname or "treeleaf" in sname:
            target = mats["leaf_a"]
        elif "mat_rock" in sname or "rock" in sname:
            target = mats["rock"]
        elif "buildingcbd" in sname:
            target = mats["bld_cbd"]
        elif "buildingoffice" in sname:
            target = mats["bld_office"]
        elif "buildingres" in sname:
            target = mats["bld_res"]
        elif "buildingbrick" in sname:
            target = mats["bld_brick"]
        elif "concretebridge" in sname or "concretedark" in sname or "buildingroof" in sname:
            target = mats["concrete"]
        elif any(k in sname for k in ("taillight", "brake")):
            # 防止超跑车轮刹车卡钳误用自发光尾灯材质导致轮拱泛红光
            target = mats["metal"] if asset_name == "SM_Wheel_Sedan" else mats["taillamp"]
        elif any(k in sname for k in ("headlight", "lamp", "bulb")):
            target = mats["lamp"]
        elif any(k in sname for k in ("rubber", "tire", "trim", "dark", "black", "dash", "seat", "hair", "wheel", "liner", "shoe")):
            target = mats["rubber"]
        elif any(k in sname for k in ("metal", "chrome", "silver", "rim", "disc", "accent", "pole", "frame", "shaft")):
            target = mats["metal"]
        elif any(k in sname for k in ("glass", "win", "screen")):
            target = mats["glass"]
        elif "rain" in sname:
            target = mats["rain"]
        elif "snow" in sname:
            target = mats["snow"]
        elif "vfxcard" in sname:
            target = mats["vfx_fire"]
        elif any(k in sname for k in ("cargo", "umbrella", "cloth", "shirt", "skin", "pants", "matte")):
            target = mats["matte"]
        if target:
            # 关键修复：UE 5.7 Python 中必须调用 sm.set_material(i, target) 才能真正写回 C++ 材质槽！
            sm.set_material(i, target)

    sm.modify()
    unreal.EditorAssetLibrary.save_asset(asset_path)
    bbox = sm.get_bounding_box()
    unreal.log(
        f"[KeMuSanImport] Saved {asset_name} (slots={len(static_mats)}) "
        f"min=({bbox.min.x:.1f},{bbox.min.y:.1f},{bbox.min.z:.1f}) max=({bbox.max.x:.1f},{bbox.max.y:.1f},{bbox.max.z:.1f})"
    )
    return True


def verify_copied_ue_assets():
    unreal.log("[KeMuSanImport] === Verifying UE 5.7 official copied assets ===")
    check_paths = [
        "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple",
        "/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple",
        "/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle",
        "/Game/Characters/Mannequins/Anims/Unarmed/Walk/MF_Unarmed_Walk_Fwd",
        "/Game/Mannequin/Character/Mesh/SK_Mannequin",
        "/Game/Mannequin/Animations/ThirdPersonWalk",
        "/Game/Vehicles/SportsCar/SM_SportsCar",
        "/Game/Vehicles/OffroadCar/SM_Offroad_Body",
        "/Game/ConceptCar/Car/SM_AutomotiveTP_Car",
        "/Game/ConceptCar/Car/Assets/T_CarPaintFlakes_N",
    ]
    for p in check_paths:
        obj = unreal.load_asset(p)
        unreal.log(f"[KeMuSanImport] Check {p}: {'OK' if obj else 'MISSING'}")


def main():
    unreal.log("[KeMuSanImport] === Starting Realistic PBR Asset & Material Import ===")
    # 彻底清空旧材质目录避免 UE 5.7 delete_all_material_expressions !IsRooted() 断言
    if unreal.EditorAssetLibrary.does_directory_exist(MAT_DEST):
        unreal.EditorAssetLibrary.delete_directory(MAT_DEST)
    ensure_dir(MESH_DEST)
    ensure_dir(MAT_DEST)
    ensure_dir(VFX_DEST)

    t = import_all_textures()
    flake_n = safe_load_tex("/Game/ConceptCar/Car/Assets/T_CarPaintFlakes_N")

    mats = {
        "paint": build_simple_pbr("M_KeMuSan_CarPaint", (0.86, 0.88, 0.92, 1.0), metallic=0.42, roughness=0.14, two_sided=True, flake_normal=flake_n),
        "metal": build_simple_pbr("M_KeMuSan_Metal", (0.76, 0.79, 0.84, 1.0), metallic=0.90, roughness=0.22, two_sided=True),
        "rubber": build_simple_pbr("M_KeMuSan_Rubber", (0.045, 0.048, 0.055, 1.0), metallic=0.0, roughness=0.84, two_sided=True),
        "glass": build_glass_material(),
        "lamp": build_simple_pbr("M_KeMuSan_EmissiveLamp", (0.98, 0.96, 0.86, 1.0), metallic=0.05, roughness=0.15, emissive_boost=3.2, two_sided=False),
        "taillamp": build_simple_pbr("M_KeMuSan_TailLamp", (0.96, 0.06, 0.04, 1.0), metallic=0.05, roughness=0.18, emissive_boost=3.0, two_sided=False),
        "matte": build_simple_pbr("M_KeMuSan_Matte", (0.74, 0.76, 0.78, 1.0), metallic=0.0, roughness=0.78, two_sided=True, snow_tint=True),
        "asphalt": build_asphalt_material(t),
        "walkway": build_world_tiled_pbr("M_KeMuSan_Walkway", t.get("hexagonal_concrete_paving_D"), t.get("hexagonal_concrete_paving_N"), t.get("hexagonal_concrete_paving_R"), uv_scale=0.0040, tint=(0.92, 0.91, 0.88), snow_tint=True),
        "concrete": build_uv_pbr_material("M_KeMuSan_Concrete", t.get("concrete_floor_worn_001_D"), t.get("concrete_floor_worn_001_N"), t.get("concrete_floor_worn_001_R"), snow_tint=True, bright_blend=0.62),
        "terrain": build_terrain_material(t),
        "water": build_water_material(),
        "rock": build_uv_pbr_material("M_KeMuSan_Rock", t.get("rocky_terrain_02_D"), t.get("rocky_terrain_02_N"), t.get("rocky_terrain_02_R"), snow_tint=True),
        "bark": build_uv_pbr_material("M_KeMuSan_TreeBark", t.get("bark_brown_02_D"), t.get("bark_brown_02_N"), t.get("bark_brown_02_R"), snow_tint=True),
        "leaf_a": build_uv_pbr_material("M_KeMuSan_TreeLeaf_A", t.get("tree_small_02_D"), t.get("tree_small_02_N"), t.get("tree_small_02_R"), alpha_tex=t.get("tree_small_02_A"), foliage=True, snow_tint=True),
        "leaf_b": build_uv_pbr_material("M_KeMuSan_TreeLeaf_B", t.get("jacaranda_tree_D"), t.get("jacaranda_tree_N"), t.get("jacaranda_tree_R"), alpha_tex=t.get("jacaranda_tree_A"), foliage=True, snow_tint=True),
        "leaf_pine": build_uv_pbr_material("M_KeMuSan_TreeLeaf_Pine", t.get("fir_tree_01_D"), t.get("fir_tree_01_N"), t.get("fir_tree_01_R"), alpha_tex=t.get("fir_tree_01_A"), foliage=True, snow_tint=True),
        "bld_cbd": build_uv_pbr_material("M_KeMuSan_Building_CBD", t.get("Facade_CBD_D"), t.get("Facade_CBD_N"), t.get("Facade_CBD_R"), t.get("Facade_CBD_M"), snow_tint=True),
        "bld_office": build_uv_pbr_material("M_KeMuSan_Building_Office", t.get("Facade_Office_D"), t.get("Facade_Office_N"), t.get("Facade_Office_R"), t.get("Facade_Office_M"), snow_tint=True),
        "bld_res": build_uv_pbr_material("M_KeMuSan_Building_Res", t.get("Facade_ResWarm_D"), t.get("Facade_ResWarm_N"), t.get("Facade_ResWarm_R"), t.get("Facade_ResWarm_M"), snow_tint=True),
        "bld_brick": build_uv_pbr_material("M_KeMuSan_Building_Brick", t.get("Facade_Brick_D"), t.get("Facade_Brick_N"), t.get("Facade_Brick_R"), t.get("Facade_Brick_M"), snow_tint=True),
        "vfx_fire": build_vfx_card_material("M_KeMuSan_VfxFire", rgb_tex=t.get("T_Vfx_Fireball"), alpha_tex=t.get("T_Vfx_Fireball_A"), is_fire=True),
        "vfx_smoke": build_vfx_card_material("M_KeMuSan_VfxSmoke", rgb_tex=t.get("T_Vfx_SmokePuff"), alpha_tex=t.get("T_Vfx_SmokePuff_A"), is_fire=False),
        "vfx_spark": build_spark_material(),
        "rain": build_precip_material("M_KeMuSan_Rain", is_rain=True),
        "snow": build_precip_material("M_KeMuSan_Snow", is_rain=False),
        "mirror_glass": build_mirror_glass_material(),
    }

    if not os.path.isdir(FBX_DIR):
        unreal.log_error(f"[KeMuSanImport] FBX directory missing: {FBX_DIR}")
        return

    fbx_files = sorted(f for f in os.listdir(FBX_DIR) if f.lower().endswith(".fbx"))
    ok_count = 0
    for f in fbx_files:
        if import_fbx_file(os.path.join(FBX_DIR, f), mats):
            ok_count += 1

    # 复制一份引擎 Niagara SimpleExplosion 到本地以便运行时安全调用
    niagara_src = "/Niagara/DefaultAssets/Templates/Systems/SimpleExplosion"
    niagara_dst = f"{VFX_DEST}/NS_SimpleExplosion"
    if unreal.EditorAssetLibrary.does_asset_exist(niagara_src) and not unreal.EditorAssetLibrary.does_asset_exist(niagara_dst):
        unreal.EditorAssetLibrary.duplicate_asset(niagara_src, niagara_dst)
        unreal.log(f"[KeMuSanImport] Duplicated Niagara system: {niagara_dst}")

    verify_copied_ue_assets()
    unreal.log(f"[KeMuSanImport] === Import done: {ok_count}/{len(fbx_files)} meshes imported ===")


if __name__ == "__main__":
    main()
