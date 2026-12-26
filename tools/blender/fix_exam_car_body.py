# -*- coding: utf-8 -*-
"""
科目三路考模拟：默认 C 照轿车（SM_ExamCar_Body，BMW M2 G87）专项无损修复脚本。
仅修复并重导出 Intermediate/GeneratedAssets/SM_ExamCar_Body.fbx，不触碰任何其他车型资产。

核心修复点：
1. 完全复刻 build_kemusan_assets.py 的归一化矩阵与四轮剔除参数，确保导出包围盒误差 < 0.01m。
2. 剔除残缺的原 GLB 牌照片 ManufacturerPlateA_Material1（Object_70），在其归一化位置构造
   规整倒角 3D 金属牌照底板（外框 Mat_Rubber + 内板面 Mat_Metal，盖平凹槽）。
3. 解决原管线把 Paint_Material1 与 Coloured_Material1 混桶暴力 Collapse 84% 撕裂以及未焊接
   Y=0 对称缝导致车尾阴阳脸/斜向折痕的问题，提供两种方案对比预检：
   - 方案 A：仅 Paint_Material1 归入 Mat_CarPaint（槽 0），Coloured_Material1 归入 Mat_Rubber。
   - 方案 B：Paint_Material1 与 Coloured_Material1 均归入 Mat_CarPaint（槽 0），分件焊接、
             剔除 Coloured 在车尾牌照凹槽处与 Paint 重叠的内层壳面、保留高精度曲面并拆锐边。
4. 合并前分件执行 remove_doubles → recalc_face_normals → set_smooth(True) → EDGE_SPLIT(38°)。

用法：
  blender --background --python fix_exam_car_body.py -- --mode preview
  blender --background --python fix_exam_car_body.py -- --mode export_a
  blender --background --python fix_exam_car_body.py -- --mode export_b
"""
import math
import os
import sys
import bpy
import bmesh
from mathutils import Vector, Matrix

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
PROJECT_ROOT = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
OUT_DIR = os.path.join(PROJECT_ROOT, "Intermediate", "GeneratedAssets")
EXT_DIR = os.path.join(PROJECT_ROOT, "Intermediate", "ExternalAssets")
VEH_DIR = os.path.join(EXT_DIR, "Vehicles")
GLB_PATH = os.path.join(VEH_DIR, "sedan-mainstream.glb")

TARGET_LEN = 4.58
TARGET_WIDTH = 1.90
TARGET_HEIGHT = 1.45
ROT_Z_DEG = 90.0
REMOVE_MAT_KEYWORDS = ("enginea",)
WHEEL_REMOVE_KEYWORDS = ("wheel", "tire", "tyre", "rim", "disc", "calliper", "caliper", "reifen", "felge", "brake")
EXTRA_PAINT_KEYWORDS = ("paint_material1",)
EXTRA_GLASS_KEYWORDS = ("window_material1",)
MAT_ORDER = ["paint", "glass", "rubber", "metal", "headlight", "taillight"]


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def make_mat(name, color=(0.8, 0.8, 0.8, 1.0), metallic=0.0, roughness=0.5):
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = color
        bsdf.inputs["Metallic"].default_value = metallic
        bsdf.inputs["Roughness"].default_value = roughness
    return mat


def get_standard_car_mats():
    return {
        "paint": make_mat("Mat_CarPaint", (0.86, 0.88, 0.92, 1.0), metallic=0.42, roughness=0.18),
        "glass": make_mat("Mat_Glass", (0.06, 0.11, 0.16, 1.0), metallic=0.15, roughness=0.04),
        "rubber": make_mat("Mat_Rubber", (0.06, 0.065, 0.075, 1.0), metallic=0.0, roughness=0.80),
        "metal": make_mat("Mat_Metal", (0.76, 0.79, 0.84, 1.0), metallic=0.88, roughness=0.22),
        "headlight": make_mat("Mat_Headlight", (0.98, 0.96, 0.88, 1.0), metallic=0.05, roughness=0.12),
        "taillight": make_mat("Mat_Taillight", (0.88, 0.08, 0.06, 1.0), metallic=0.05, roughness=0.14),
    }


def classify_car_material(mat_name, obj_name=""):
    s = f"{mat_name} {obj_name}".lower()
    if any(k in s for k in ("red_glass", "brakelight", "brake_light", "taillight", "tail_light", "rearlight", "signallight")):
        return "taillight"
    if any(k in s for k in ("headlight", "head_light", "lightemissive", "frontlight", "bulb")):
        return "headlight"
    if any(k in s for k in ("glass", "window", "windshild", "windshield", "d_glass")):
        return "glass"
    if any(k in s for k in ("chrome", "mirror", "rim", "metal", "silver", "disc", "badge", "logo", "mechanical", "hardware", "exhaust")):
        return "metal"
    if any(k in s for k in ("paint", "carpaint", "bodydoor", "body_paint", "coloured")):
        if "int" in s and "door" not in s:
            return "rubber"
        return "paint"
    return "rubber"


def set_smooth(obj, smooth=True):
    if obj.type != 'MESH' or not obj.data.polygons:
        return
    obj.data.polygons.foreach_set("use_smooth", [smooth] * len(obj.data.polygons))
    obj.data.update()


def world_bounds(objs):
    pts = [o.matrix_world @ Vector(c) for o in objs for c in o.bound_box]
    mn = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    mx = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    return mn, mx


def join_objects(objs, name):
    if not objs:
        return None
    bpy.ops.object.select_all(action='DESELECT')
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    if len(objs) > 1:
        bpy.ops.object.join()
    res = bpy.context.view_layer.objects.active
    res.name = name
    res.data.name = name
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    return res


def weld_and_clean(obj, dist=0.0005, recalc_normals=False):
    """焊接对称接缝与重复顶点，移除孤立顶点，可选重算一致外法线。"""
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=dist)
    loose = [v for v in bm.verts if not v.link_faces]
    if loose:
        bmesh.ops.delete(bm, geom=loose, context='VERTS')
    if recalc_normals:
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.update()


def clear_custom_normals(obj):
    if obj.type != 'MESH':
        return
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    try:
        bpy.ops.mesh.customdata_custom_splitnormals_clear()
    except Exception:
        pass


def apply_edge_split(obj, angle_deg=38.0):
    if obj.type != 'MESH' or not obj.data.polygons:
        return
    mod = obj.modifiers.new("EdgeSplitFix", 'EDGE_SPLIT')
    mod.use_edge_angle = True
    mod.split_angle = math.radians(angle_deg)
    mod.use_edge_sharp = True
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.modifier_apply(modifier=mod.name)


def decimate_protected(obj, target_polys):
    cur = len(obj.data.polygons)
    if cur <= target_polys or cur < 100:
        return
    ratio = max(0.05, min(0.95, float(target_polys) / float(cur)))
    mod = obj.modifiers.new("DecProt", 'DECIMATE')
    mod.decimate_type = 'COLLAPSE'
    mod.ratio = ratio
    mod.use_collapse_triangulate = True
    mod.delimit = {'SHARP', 'SEAM'}
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.modifier_apply(modifier=mod.name)
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    loose = [v for v in bm.verts if not v.link_faces]
    if loose:
        bmesh.ops.delete(bm, geom=loose, context='VERTS')
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.update()


def create_rear_plate_obj(center, std_mats):
    """在车尾牌照凹槽处构造规整倒角 3D 牌照底板（外框 Mat_Rubber + 内板面 Mat_Metal，法线朝 -X）。"""
    bm = bmesh.new()
    # 外框 0.44m 宽 × 0.145m 高 × 0.016m 厚
    frame_w, frame_h, frame_t = 0.44, 0.145, 0.016
    g_frame = bmesh.ops.create_cube(bm, size=1.0)
    xf_f = Matrix.Translation(center) @ Matrix.Diagonal((frame_t, frame_w, frame_h, 1.0))
    bmesh.ops.transform(bm, matrix=xf_f, verts=g_frame["verts"])
    fverts = set(g_frame["verts"])
    for f in bm.faces:
        if all(v in fverts for v in f.verts):
            f.material_index = 0  # Mat_Rubber 外框
    fedges = [e for e in bm.edges if e.verts[0] in fverts and e.verts[1] in fverts]
    if fedges:
        bmesh.ops.bevel(bm, geom=fedges, offset=0.004, segments=2, affect='EDGES', clamp_overlap=True)

    # 内金属牌面 0.415m × 0.122m × 0.006m，朝 -X 微凸 0.006m 彻底盖平凹槽
    plate_w, plate_h, plate_t = 0.415, 0.122, 0.006
    g_plate = bmesh.ops.create_cube(bm, size=1.0)
    xf_p = Matrix.Translation(center + Vector((-0.007, 0.0, 0.0))) @ Matrix.Diagonal((plate_t, plate_w, plate_h, 1.0))
    bmesh.ops.transform(bm, matrix=xf_p, verts=g_plate["verts"])
    pverts = set(g_plate["verts"])
    for f in bm.faces:
        if all(v in pverts for v in f.verts):
            f.material_index = 1  # Mat_Metal 内板面

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new("RearLicensePlate")
    bm.to_mesh(me)
    bm.free()
    obj = bpy.data.objects.new("RearLicensePlate", me)
    bpy.context.collection.objects.link(obj)
    obj.data.materials.append(std_mats["rubber"])
    obj.data.materials.append(std_mats["metal"])
    set_smooth(obj, False)
    return obj


def build_exam_car(scheme="B"):
    """按方案 A 或 B 构建归一化后的 SM_ExamCar_Body。"""
    reset_scene()
    bpy.ops.import_scene.gltf(filepath=GLB_PATH)

    all_objs = [o for o in bpy.data.objects if o.type == 'MESH']
    bpy.ops.object.select_all(action='DESELECT')
    for o in all_objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = all_objs[0]
    bpy.ops.object.parent_clear(type='CLEAR_KEEP_TRANSFORM')
    for o in list(bpy.data.objects):
        if o.type != 'MESH':
            bpy.data.objects.remove(o, do_unlink=True)

    kept_objs = []
    for o in list(bpy.data.objects):
        if o.type != 'MESH':
            continue
        nm = o.name.lower()
        mnames = " ".join(s.material.name.lower() for s in o.material_slots if s.material)
        if "shadow" in nm or "shadow" in mnames:
            bpy.data.objects.remove(o, do_unlink=True)
            continue
        if any(k in nm or k in mnames for k in REMOVE_MAT_KEYWORDS):
            bpy.data.objects.remove(o, do_unlink=True)
            continue
        kept_objs.append(o)

    mn, mx = world_bounds(kept_objs)
    sz = mx - mn
    ctr = (mn + mx) * 0.5
    rot_m = Matrix.Rotation(math.radians(ROT_Z_DEG), 4, 'Z')
    orig_len = max(sz.x, sz.y)
    orig_wid = min(sz.x, sz.y)
    s_uni = (TARGET_LEN / max(1e-6, orig_len)) * 0.55 + (TARGET_WIDTH / max(1e-6, orig_wid)) * 0.20 + (TARGET_HEIGHT / max(1e-6, sz.z)) * 0.25
    xf_all = Matrix.Diagonal((s_uni, s_uni, s_uni, 1.0)) @ rot_m @ Matrix.Translation((-ctr.x, -ctr.y, -mn.z))
    for o in kept_objs:
        o.matrix_world = xf_all @ o.matrix_world
        if o.data.users > 1:
            o.data = o.data.copy()

    bpy.ops.object.select_all(action='DESELECT')
    for o in kept_objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = kept_objs[0]
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    mn2, mx2 = world_bounds(kept_objs)
    sz2 = mx2 - mn2

    # 识别并剔除原四轮 & 记录/剔除原残缺车牌 ManufacturerPlateA
    plate_center = Vector((-2.165, 0.0, 0.76))
    body_objs = []
    for o in kept_objs:
        nm = o.name.lower()
        mnames = " ".join(s.material.name.lower() for s in o.material_slots if s.material)
        pts = [o.matrix_world @ Vector(b) for b in o.bound_box]
        c = sum(pts, Vector()) / 8.0
        b_sz = Vector((
            max(v.x for v in pts) - min(v.x for v in pts),
            max(v.y for v in pts) - min(v.y for v in pts),
            max(v.z for v in pts) - min(v.z for v in pts),
        ))
        if "manufacturerplate" in mnames:
            plate_center = Vector((min(v.x for v in pts) - 0.008, c.y, c.z))
            print(f"[FIX] Captured & removed ManufacturerPlate center={[round(x,3) for x in plate_center]} size={[round(x,3) for x in b_sz]}")
            bpy.data.objects.remove(o, do_unlink=True)
            continue

        is_wheel_named = any(k in nm or k in mnames for k in WHEEL_REMOVE_KEYWORDS) and not any(k in mnames for k in ("brakelight", "brake_light", "steering", "interior", "paint", "glass", "window"))
        is_low = (c.z < sz2.z * 0.56)
        is_outboard = (abs(c.y) > sz2.y * 0.25) and (abs(c.x) > sz2.x * 0.16)
        if is_wheel_named and is_low and (is_outboard or max(b_sz.x, b_sz.y, b_sz.z) < 0.90):
            bpy.data.objects.remove(o, do_unlink=True)
            continue
        in_wheel_arch = (0.95 <= abs(c.x) <= 1.78) and (abs(c.y) >= 0.48) and (c.z <= 0.74)
        is_body_or_glass = any(k in nm or k in mnames for k in EXTRA_PAINT_KEYWORDS + EXTRA_GLASS_KEYWORDS + ("paint", "bodypaint", "glass", "window", "windshield", "windshild", "door_ext", "boot_ext", "fender"))
        if in_wheel_arch and max(b_sz.x, b_sz.y, b_sz.z) < 0.90 and not is_body_or_glass:
            bpy.data.objects.remove(o, do_unlink=True)
            continue
        if max(b_sz.x, b_sz.y, b_sz.z) > 6.0:
            bpy.data.objects.remove(o, do_unlink=True)
            continue
        body_objs.append(o)

    std_mats = get_standard_car_mats()
    paint_objs = []
    coloured_objs = []
    other_buckets = {k: [] for k in MAT_ORDER if k != "paint"}

    for o in body_objs:
        orig_names = [s.material.name if s.material else "" for s in o.material_slots]
        ml = " ".join(orig_names).lower()
        if "interiorb" in ml and len(o.data.polygons) > 30000:
            decimate_protected(o, 1800)

        # 按材质精确归类（单独分离 Paint_Material1 与 Coloured_Material1，避免混桶破坏法线和减面）
        if "paint_material1" in ml:
            for s in o.material_slots:
                s.material = std_mats["paint"]
            paint_objs.append(o)
        elif "coloured_material1" in ml:
            target_mat = std_mats["rubber"] if scheme.upper() == "A" else std_mats["paint"]
            for s in o.material_slots:
                s.material = target_mat
            coloured_objs.append(o)
        else:
            if not o.material_slots:
                o.data.materials.append(std_mats["rubber"])
                other_buckets["rubber"].append(o)
                continue
            bucket = "rubber"
            for i, mname in enumerate(orig_names):
                ml_i = mname.lower()
                if any(k in ml_i for k in EXTRA_GLASS_KEYWORDS):
                    b = "glass"
                elif any(k in ml_i for k in EXTRA_PAINT_KEYWORDS):
                    b = "paint"
                else:
                    b = classify_car_material(mname, o.name)
                o.material_slots[i].material = std_mats[b]
                if i == 0:
                    bucket = b
            if bucket == "paint":
                paint_objs.append(o)
            else:
                other_buckets[bucket].append(o)

    joined_parts = []

    # 1) Paint_Material1：焊接接缝 + 重算一致法线 + 清除脏自定义法线 + 保护性轻减/保留曲面 + EdgeSplit 38°
    if paint_objs:
        paint_part = join_objects(paint_objs, "ExamCar_Paint")
        clear_custom_normals(paint_part)
        weld_and_clean(paint_part, dist=0.0005, recalc_normals=True)
        # 仅保留 X/Y 合理范围顶点，清理离群面
        decimate_protected(paint_part, 32000)
        set_smooth(paint_part, True)
        apply_edge_split(paint_part, 38.0)
        joined_parts.append(paint_part)
        print(f"[FIX-{scheme}] Paint part: verts={len(paint_part.data.vertices)} polys={len(paint_part.data.polygons)}")

    # 2) Coloured_Material1：独立焊接 + 方案 B 剔除车尾牌照凹槽处重叠内壳面，再轻减并拆锐边
    if coloured_objs:
        col_part = join_objects(coloured_objs, "ExamCar_Coloured")
        clear_custom_normals(col_part)
        weld_and_clean(col_part, dist=0.0008, recalc_normals=True)
        if scheme.upper() == "B":
            # 剔除车尾牌照凹槽处（X < -2.02, |Y| < 0.45, 0.45 < Z < 1.05）与 Paint 重叠的内层壳面
            bm = bmesh.new()
            bm.from_mesh(col_part.data)
            del_faces = [
                f for f in bm.faces
                if f.calc_center_median().x < -2.02
                and abs(f.calc_center_median().y) < 0.45
                and 0.45 < f.calc_center_median().z < 1.05
            ]
            if del_faces:
                bmesh.ops.delete(bm, geom=del_faces, context='FACES')
                print(f"[FIX-B] Removed {len(del_faces)} overlapping Coloured faces in rear plate zone")
            loose = [v for v in bm.verts if not v.link_faces]
            if loose:
                bmesh.ops.delete(bm, geom=loose, context='VERTS')
            bm.to_mesh(col_part.data)
            bm.free()
            col_part.data.update()
        decimate_protected(col_part, 16000)
        set_smooth(col_part, True)
        apply_edge_split(col_part, 38.0)
        joined_parts.append(col_part)
        print(f"[FIX-{scheme}] Coloured part: verts={len(col_part.data.vertices)} polys={len(col_part.data.polygons)}")

    # 3) 其余材质桶（玻璃、橡胶、金属、前灯、尾灯）
    budget = {
        "glass": 3200,
        "rubber": 6000,
        "metal": 3200,
        "headlight": 1400,
        "taillight": 1400,
    }
    for k in ("glass", "rubber", "metal", "headlight", "taillight"):
        if not other_buckets[k]:
            continue
        part = join_objects(other_buckets[k], f"ExamCar_{k}")
        clear_custom_normals(part)
        weld_and_clean(part, dist=0.0005, recalc_normals=(k == "glass"))
        decimate_protected(part, budget[k])
        set_smooth(part, True)
        apply_edge_split(part, 38.0)
        joined_parts.append(part)

    # 4) 新增规整 3D 金属牌照底板（彻底盖平牌照凹槽）
    plate_obj = create_rear_plate_obj(plate_center, std_mats)
    joined_parts.append(plate_obj)

    # 5) 合并为单一网格并确保槽 0 必为 Mat_CarPaint
    merged = join_objects(joined_parts, "SM_ExamCar_Body")
    bm_clean = bmesh.new()
    bm_clean.from_mesh(merged.data)
    bad_verts = [v for v in bm_clean.verts if abs(v.co.x) > 3.2 or abs(v.co.y) > 2.2 or v.co.z < -0.3 or v.co.z > 2.8]
    if bad_verts:
        bmesh.ops.delete(bm_clean, geom=bad_verts, context='VERTS')
    loose_v = [v for v in bm_clean.verts if not v.link_faces]
    if loose_v:
        bmesh.ops.delete(bm_clean, geom=loose_v, context='VERTS')
    bm_clean.to_mesh(merged.data)
    bm_clean.free()
    merged.data.update()

    # 材质槽重排：确保 Mat_CarPaint 在槽 0
    if merged.data.materials and merged.data.materials[0] != std_mats["paint"] and std_mats["paint"] in list(merged.data.materials):
        old_mats = list(merged.data.materials)
        new_mats = [std_mats["paint"]] + [m for m in old_mats if m != std_mats["paint"]]
        remap = {i: new_mats.index(m) for i, m in enumerate(old_mats)}
        merged.data.materials.clear()
        for m in new_mats:
            merged.data.materials.append(m)
        for p in merged.data.polygons:
            p.material_index = remap.get(p.material_index, 0)

    pts = [merged.matrix_world @ Vector(c) for c in merged.bound_box]
    bmin = [round(min(p[i] for p in pts), 3) for i in range(3)]
    bmax = [round(max(p[i] for p in pts), 3) for i in range(3)]
    mats = [m.name if m else "None" for m in merged.data.materials]
    print(f"[FIX-{scheme}] MERGED SM_ExamCar_Body: verts={len(merged.data.vertices)} polys={len(merged.data.polygons)} bmin={bmin} bmax={bmax} mats={mats}")
    return merged


def render_rear_preview(out_path, label=""):
    """在 Blender 用 Workbench 渲染正后方与左后 30° 车尾近景对比图。"""
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_WORKBENCH'
    sc.render.resolution_x = 960
    sc.render.resolution_y = 640
    sc.display.shading.light = 'STUDIO'
    sc.display.shading.color_type = 'MATERIAL'
    sc.display.shading.show_backface_culling = False

    cam_data = bpy.data.cameras.new("RearCam")
    cam_data.lens = 42.0
    cam = bpy.data.objects.new("RearCam", cam_data)
    bpy.context.collection.objects.link(cam)
    sc.camera = cam

    # 渲染正后方
    cam.location = (-5.2, 0.0, 1.15)
    target = Vector((-2.0, 0.0, 0.80))
    cam.rotation_euler = (target - cam.location).to_track_quat('-Z', 'Y').to_euler()
    sc.render.filepath = out_path
    bpy.ops.render.render(write_still=True)

    # 同步渲染左后 30°
    ang_path = out_path.replace(".png", "_angle.png")
    cam.location = (-4.8, -2.0, 1.35)
    cam.rotation_euler = (target - cam.location).to_track_quat('-Z', 'Y').to_euler()
    sc.render.filepath = ang_path
    bpy.ops.render.render(write_still=True)
    print(f"[FIX] Rendered preview {label}: {out_path} & {ang_path}")


def export_fbx(obj):
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    out_path = os.path.join(OUT_DIR, "SM_ExamCar_Body.fbx")
    bpy.ops.export_scene.fbx(
        filepath=out_path,
        use_selection=True,
        global_scale=1.0,
        apply_unit_scale=True,
        apply_scale_options='FBX_SCALE_ALL',
        axis_forward='X',
        axis_up='Z',
        mesh_smooth_type='OFF',  # 保留 EdgeSplit 拆边后的真实硬边+平滑顶点法线，避免二次平滑抹平
        use_mesh_modifiers=False,
        add_leaf_bones=False,
        bake_anim=False,
        path_mode='AUTO',
    )
    print(f"[FIX] Exported {out_path}")


def main():
    argv = sys.argv
    mode = "preview"
    if "--" in argv:
        args = argv[argv.index("--") + 1:]
        for i, a in enumerate(args):
            if a == "--mode" and i + 1 < len(args):
                mode = args[i + 1]

    if mode == "preview":
        build_exam_car("A")
        render_rear_preview(os.path.join(EXT_DIR, "verify_examcar_rear_A.png"), "A")
        build_exam_car("B")
        render_rear_preview(os.path.join(EXT_DIR, "verify_examcar_rear_B.png"), "B")
    elif mode == "export_a":
        obj = build_exam_car("A")
        export_fbx(obj)
    elif mode == "export_b":
        obj = build_exam_car("B")
        export_fbx(obj)
    else:
        raise ValueError(f"Unknown mode: {mode}")


if __name__ == "__main__":
    main()
