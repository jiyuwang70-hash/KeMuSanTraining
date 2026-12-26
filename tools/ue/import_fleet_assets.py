# -*- coding: utf-8 -*-
"""
单资产无头导入 A1 大型客车（SM_ExamBus_Body）与 6×6 军用战术卡车货厢（SM_Military_Truck_Cargo）。
严格不清空 /Game/KeMuSan/Meshes 或 /Game/KeMuSan/Materials 既有目录，仅导入/更新这两个网格。
"""
import os
import unreal

PROJECT_ROOT = os.path.abspath(unreal.Paths.project_dir())
FBX_DIR = os.path.join(PROJECT_ROOT, "Intermediate", "GeneratedAssets")
MESH_DEST = "/Game/KeMuSan/Meshes"
MAT_DEST = "/Game/KeMuSan/Materials"

TARGETS = ["SM_ExamBus_Body", "SM_Military_Truck_Cargo"]


def load_mat(name):
    return unreal.load_asset(f"{MAT_DEST}/{name}")


def import_one(asset_name, mats):
    fbx_path = os.path.join(FBX_DIR, f"{asset_name}.fbx")
    if not os.path.isfile(fbx_path):
        raise RuntimeError(f"找不到 FBX 文件: {fbx_path}")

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
        raise RuntimeError(f"导入失败: {asset_path}")

    sm.set_editor_property("allow_cpu_access", True)
    static_mats = sm.get_editor_property("static_materials")
    for i, slot in enumerate(static_mats):
        sname = str(slot.material_slot_name).lower()
        target = mats["paint"]
        if any(k in sname for k in ("taillight", "brake")):
            target = mats["taillamp"]
        elif any(k in sname for k in ("headlight", "lamp", "bulb")):
            target = mats["lamp"]
        elif any(k in sname for k in ("glass", "win", "screen")):
            target = mats["glass"]
        elif any(k in sname for k in ("rubber", "tire", "dark", "black")):
            target = mats["rubber"]
        elif any(k in sname for k in ("metal", "chrome", "silver")):
            target = mats["metal"]
        elif any(k in sname for k in ("matte", "canvas", "cargo")):
            target = mats["matte"]
        elif "paint" in sname or "carpaint" in sname:
            target = mats["paint"]
        if target:
            sm.set_material(i, target)
            unreal.log(f"[KeMuSanFleetImport] {asset_name} slot[{i}] '{slot.material_slot_name}' -> {target.get_name()}")

    sm.modify()
    ok = unreal.EditorAssetLibrary.save_asset(asset_path)
    bbox = sm.get_bounding_box()
    unreal.log(
        f"[KeMuSanFleetImport] Saved {asset_path} ok={ok} slots={len(static_mats)} "
        f"min=({bbox.min.x:.1f},{bbox.min.y:.1f},{bbox.min.z:.1f}) "
        f"max=({bbox.max.x:.1f},{bbox.max.y:.1f},{bbox.max.z:.1f})"
    )


def main():
    mats = {
        "paint": load_mat("M_KeMuSan_CarPaint"),
        "metal": load_mat("M_KeMuSan_Metal"),
        "rubber": load_mat("M_KeMuSan_Rubber"),
        "glass": load_mat("M_KeMuSan_Glass"),
        "lamp": load_mat("M_KeMuSan_EmissiveLamp"),
        "taillamp": load_mat("M_KeMuSan_TailLamp"),
        "matte": load_mat("M_KeMuSan_Matte"),
    }
    for k, v in mats.items():
        if not v:
            unreal.log_warning(f"[KeMuSanFleetImport] Missing material: {k}")

    for name in TARGETS:
        import_one(name, mats)
    unreal.log("[KeMuSanFleetImport] === Complete ===")


if __name__ == "__main__":
    main()
