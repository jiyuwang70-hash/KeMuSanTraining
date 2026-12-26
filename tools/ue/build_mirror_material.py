# -*- coding: utf-8 -*-
"""
单独生成 3D 实体后视镜专用实时材质资产 M_KeMuSan_MirrorGlass。
切勿清空 /Game/KeMuSan/Materials 整个目录，仅原地重建此单一材质资产。
"""
import unreal

MAT_DEST = "/Game/KeMuSan/Materials"
MAT_NAME = "M_KeMuSan_MirrorGlass"
ASSET_PATH = f"{MAT_DEST}/{MAT_NAME}"


def build_mirror_glass_material():
    eal = unreal.EditorAssetLibrary
    mel = unreal.MaterialEditingLibrary

    if not eal.does_directory_exist(MAT_DEST):
        eal.make_directory(MAT_DEST)

    if eal.does_asset_exist(ASSET_PATH):
        eal.delete_asset(ASSET_PATH)

    factory = unreal.MaterialFactoryNew()
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(MAT_NAME, MAT_DEST, unreal.Material, factory)
    if not mat:
        raise RuntimeError(f"无法创建材质资产: {ASSET_PATH}")

    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_instanced_static_meshes", False)

    # TextureCoordinate -> U / V 拆解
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

    # 1 - U, 1 - V
    one_minus_u = mel.create_material_expression(mat, unreal.MaterialExpressionOneMinus, -680, -160)
    mel.connect_material_expressions(mask_u, "", one_minus_u, "")

    one_minus_v = mel.create_material_expression(mat, unreal.MaterialExpressionOneMinus, -680, 140)
    mel.connect_material_expressions(mask_v, "", one_minus_v, "")

    # FlipU / FlipV 参数（方便目视检查后在 C++ 动态调整镜像与正倒方向）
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

    # 轻微冷蓝玻璃反射 tint (0.96, 0.98, 1.0)
    tint = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, 40, 220)
    tint.set_editor_property("constant", unreal.LinearColor(0.96, 0.98, 1.0, 1.0))

    mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, 280, -20)
    mel.connect_material_expressions(tex_param, "RGB", mul, "A")
    mel.connect_material_expressions(tint, "", mul, "B")

    mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    mel.layout_material_expressions(mat)
    mel.recompile_material(mat)
    ok = eal.save_asset(ASSET_PATH)
    unreal.log(f"[KeMuSanMirrorMat] Saved {ASSET_PATH}: ok={ok}")
    if not ok:
        raise RuntimeError(f"保存材质资产失败: {ASSET_PATH}")
    return mat


def main():
    build_mirror_glass_material()


if __name__ == "__main__":
    main()
