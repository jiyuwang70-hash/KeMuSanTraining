# -*- coding: utf-8 -*-
"""
科目三路考模拟（KeMuSanTraining）Blender 5.3 写实成品级资产归一化与导出管线

全面告别积木手搓，改为：
1. 导入并归一化 GitHub 开源写实成品汽车（保留光滑曲面、独立玻璃/车漆/镀铬/轮胎/灯具材质槽、合理减面保平滑法线）：
   - SM_ExamCar_Body（教练车母模：BMW M2 G87, sedan-mainstream.glb，去除原四轮与发动机舱隐藏件）
   - SM_Traffic_Sedan_Body（主流轿车/轿跑：sedan-mainstream.glb）
   - SM_Traffic_SUV_Body（城市豪华 SUV：Audi Q3, suv-mainstream.glb）
   - SM_Traffic_Van_Body（硬派越野：Brabus G900, offroad-mainstream.glb）
   - SM_Traffic_Coupe_Body（Official Khronos CarConcept.glb, CC-BY 4.0）
   - SM_Wheel_Sedan（精雕 10 辐双叉运动轮毂+红色刹车卡钳+倒角胎肩，对齐轮心原点，半径 0.33m，轴沿 Y）
   - SM_Wheel_Truck（重卡六孔钢圈大轮胎，半径 0.44m，轴沿 Y）
2. 写实重型卡车（SM_HeavyTruck_Cab / SM_HeavyTruck_Cargo，流线倒角驾驶室 + 导流罩 + 格栅 + 瓦楞货箱）。
3. 写实碳纤维公路自行车（SM_Bicycle_Frame：Three.js MIT CarbonFrameBike.glb，过滤阴影面片）。
4. 工业级轻量 Alpha 镂空枝叶自然植被（告别西兰花与尖圆锥，配合 Poly Haven 1K 真实树叶/松针 Alpha+法线贴图）：
   - SM_Tree_Broadleaf_A（tree_small_02 贴图）
   - SM_Tree_Broadleaf_B（jacaranda_tree 贴图）
   - SM_Tree_Pine（fir_tree_01 贴图）
5. Poly Haven CC0 真实 3D 扫描巨石与欧式路灯（SM_Rock_Boulder, SM_StreetLamp，保留原 UV）。
6. 写实盒式 UV 建筑群（SM_Building_A/B, SM_Building_CBD, SM_Building_Residential, SM_Bridge_Tower），
   适配 4 套 1024x1024 真实 PBR 建筑幕墙/石材/住宅/红砖立面贴图（告别卡通小红尖顶与纯色方块）。
7. 写实雨伞（16瓣弧面穹顶）与软边广告牌粒子卡片（SM_Vfx_Card, SM_Particle_Rain, SM_Particle_Snow），彻底废除二十面体！
8. 输出 asset_bounds.json（记录每款车的实际包围盒、轮心坐标、车顶高度）并渲染 4 辆写实车核验预览图。
"""
import json
import math
import os
import random
import bpy
import bmesh
from mathutils import Vector, Matrix, Euler

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
PROJECT_ROOT = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
OUT_DIR = os.path.join(PROJECT_ROOT, "Intermediate", "GeneratedAssets")
EXT_DIR = os.path.join(PROJECT_ROOT, "Intermediate", "ExternalAssets")
VEH_DIR = os.path.join(EXT_DIR, "Vehicles")
MOD_DIR = os.path.join(EXT_DIR, "Models")

os.makedirs(OUT_DIR, exist_ok=True)
ASSET_META = {}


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
        "paint": make_mat("Mat_CarPaint", (0.85, 0.87, 0.90, 1.0), metallic=0.42, roughness=0.16),
        "glass": make_mat("Mat_Glass", (0.06, 0.11, 0.16, 1.0), metallic=0.15, roughness=0.04),
        "rubber": make_mat("Mat_Rubber", (0.04, 0.045, 0.05, 1.0), metallic=0.0, roughness=0.84),
        "metal": make_mat("Mat_Metal", (0.76, 0.79, 0.83, 1.0), metallic=0.90, roughness=0.22),
        "headlight": make_mat("Mat_Headlight", (0.98, 0.96, 0.88, 1.0), metallic=0.05, roughness=0.12),
        "taillight": make_mat("Mat_Taillight", (0.88, 0.05, 0.04, 1.0), metallic=0.05, roughness=0.14),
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
        # 避免把内部 coloured 误判，后面会区分 interior
        if "int" in s and "door" not in s:
            return "rubber"
        return "paint"
    if any(k in s for k in ("tire", "tyre", "rubber", "gummi", "reifen", "leather", "carpet", "interior", "dashboard", "seat", "plastic", "grille", "grill", "carbon", "chassis", "panel", "floormat", "sattel", "black")):
        return "rubber"
    return "rubber"


def set_smooth(obj, smooth=True):
    if obj.type != 'MESH' or not obj.data.polygons:
        return
    obj.data.polygons.foreach_set("use_smooth", [smooth] * len(obj.data.polygons))
    obj.data.update()


def add_box_uv(bm, scale_u=1.0, scale_v=1.0, offset_v=0.0):
    uv_layer = bm.loops.layers.uv.verify()
    for f in bm.faces:
        n = f.normal
        ax, ay, az = abs(n.x), abs(n.y), abs(n.z)
        for loop in f.loops:
            co = loop.vert.co
            if az >= ax and az >= ay:
                loop[uv_layer].uv = (co.x * scale_u, co.y * scale_u)
            elif ax >= ay:
                loop[uv_layer].uv = ((co.y + 0.5) * scale_u, co.z * scale_v + offset_v)
            else:
                loop[uv_layer].uv = ((co.x + 0.5) * scale_u, co.z * scale_v + offset_v)


def export_fbx(name, objs=None):
    bpy.ops.object.select_all(action='DESELECT')
    targets = objs if objs is not None else [o for o in bpy.data.objects if o.type == 'MESH']
    if not targets:
        print(f"[WARN] Nothing to export for {name}")
        return
    for o in targets:
        o.select_set(True)
    bpy.context.view_layer.objects.active = targets[0]
    path = os.path.join(OUT_DIR, f"{name}.fbx")
    bpy.ops.export_scene.fbx(
        filepath=path,
        use_selection=True,
        global_scale=1.0,
        apply_unit_scale=True,
        apply_scale_options='FBX_SCALE_ALL',
        axis_forward='X',
        axis_up='Z',
        mesh_smooth_type='FACE',
        use_mesh_modifiers=True,
        add_leaf_bones=False,
        bake_anim=False,
        path_mode='AUTO',
    )
    polys = sum(len(o.data.polygons) for o in targets if o.type == 'MESH')
    verts = sum(len(o.data.vertices) for o in targets if o.type == 'MESH')
    # 记录真实包围盒
    pts = [o.matrix_world @ Vector(c) for o in targets for c in o.bound_box]
    mn = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    mx = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    ASSET_META[name] = {
        "verts": verts,
        "polys": polys,
        "min": [round(mn.x, 3), round(mn.y, 3), round(mn.z, 3)],
        "max": [round(mx.x, 3), round(mx.y, 3), round(mx.z, 3)],
        "size": [round(mx.x - mn.x, 3), round(mx.y - mn.y, 3), round(mx.z - mn.z, 3)],
    }
    print(f"[KeMuSanAssets] Exported {name}.fbx (verts={verts}, polys={polys}, size=({mx.x-mn.x:.2f},{mx.y-mn.y:.2f},{mx.z-mn.z:.2f}), z=[{mn.z:.2f},{mx.z:.2f}])")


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


def decimate_to_target(obj, target_polys):
    cur = len(obj.data.polygons)
    if cur <= target_polys or cur < 100:
        return
    ratio = max(0.003, min(0.95, float(target_polys) / float(cur)))
    mod = obj.modifiers.new("Dec", 'DECIMATE')
    mod.decimate_type = 'COLLAPSE'
    mod.ratio = ratio
    mod.use_collapse_triangulate = True
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.modifier_apply(modifier=mod.name)
    # 清理未引用孤立顶点，避免虚高顶点计数
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    loose = [v for v in bm.verts if not v.link_faces]
    if loose:
        bmesh.ops.delete(bm, geom=loose, context='VERTS')
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.update()


def process_realistic_car(
    glb_name,
    out_name,
    target_len,
    target_width,
    target_height,
    rot_z_deg=90.0,
    keep_interior=False,
    max_body_polys=15000,
    remove_mat_keywords=("enginea",),
    wheel_remove_keywords=("wheel", "tire", "tyre", "rim", "disc", "calliper", "caliper", "reifen", "felge", "brake"),
    extra_paint_keywords=(),
    extra_glass_keywords=(),
    flip_front=False,
):
    reset_scene()
    fp = os.path.join(VEH_DIR, glb_name)
    bpy.ops.import_scene.gltf(filepath=fp)

    # 先清理父级变换，保留世界姿态
    all_objs = [o for o in bpy.data.objects if o.type == 'MESH']
    bpy.ops.object.select_all(action='DESELECT')
    for o in all_objs:
        o.select_set(True)
    if all_objs:
        bpy.context.view_layer.objects.active = all_objs[0]
        bpy.ops.object.parent_clear(type='CLEAR_KEEP_TRANSFORM')
    # 移除所有空对象
    for o in list(bpy.data.objects):
        if o.type != 'MESH':
            bpy.data.objects.remove(o, do_unlink=True)

    # 剔除阴影面片和明显不需要的发动机舱/底盘隐藏高模
    kept_objs = []
    for o in list(bpy.data.objects):
        if o.type != 'MESH':
            continue
        nm = o.name.lower()
        mnames = " ".join(s.material.name.lower() for s in o.material_slots if s.material)
        if "shadow" in nm or "shadow" in mnames:
            bpy.data.objects.remove(o, do_unlink=True)
            continue
        # 对每个单独部件先按材质分别精准剔除无用超高模（如座椅/门把手内部/螺丝），绝不让它们拖累外壳减面！
        if any(k in nm or k in mnames for k in remove_mat_keywords):
            bpy.data.objects.remove(o, do_unlink=True)
            continue
        kept_objs.append(o)

    if not kept_objs:
        raise RuntimeError(f"No meshes left after cleanup in {glb_name}")

    # 用包含四轮的完整包围盒计算缩放与落地基准，保证车轮不陷地、车身不压扁！
    mn, mx = world_bounds(kept_objs)
    sz = mx - mn
    ctr = (mn + mx) * 0.5

    # 先按 rot_z_deg 把长轴(-Y 或 +Y)转到 +X（flip_front 用于反转 180°）
    yaw_rad = math.radians(rot_z_deg + (180.0 if flip_front else 0.0))
    rot_m = Matrix.Rotation(yaw_rad, 4, 'Z')
    # 按等比例高度/长度缩放（避免把宝马/奥迪/大G拉成畸形面包）
    orig_len = max(sz.x, sz.y)
    orig_wid = min(sz.x, sz.y)
    scale_l = target_len / max(1e-6, orig_len)
    scale_w = target_width / max(1e-6, orig_wid)
    scale_h = target_height / max(1e-6, sz.z)
    # 轻微综合缩放保证比例自然（长/高允许 6% 以内弹性匹配轮距）
    s_uni = (scale_l * 0.55 + scale_w * 0.20 + scale_h * 0.25)
    t_to_origin = Matrix.Translation((-ctr.x, -ctr.y, -mn.z))
    s_mat = Matrix.Diagonal((s_uni, s_uni, s_uni, 1.0))
    xf_all = s_mat @ rot_m @ t_to_origin
    for o in kept_objs:
        o.matrix_world = xf_all @ o.matrix_world

    # 应用所有变换（先断开 multi-user mesh datablock 共享）并检查整体包围盒
    for o in kept_objs:
        if o.data.users > 1:
            o.data = o.data.copy()
    bpy.ops.object.select_all(action='DESELECT')
    for o in kept_objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = kept_objs[0]
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    mn2, mx2 = world_bounds(kept_objs)
    sz2 = mx2 - mn2
    print(f"[CAR] {out_name} pre-wheel-strip: size=({sz2.x:.2f},{sz2.y:.2f},{sz2.z:.2f}) z=[{mn2.z:.2f},{mx2.z:.2f}]")

    # 识别并剔除四个车轮（使用材质/名字关键字 + 位于轮拱低位，绝不误删车门与车顶！）
    wheel_centers = []
    body_objs = []
    for o in kept_objs:
        nm = o.name.lower()
        mnames = " ".join(s.material.name.lower() for s in o.material_slots if s.material)
        c = sum((o.matrix_world @ Vector(b) for b in o.bound_box), Vector()) / 8.0
        b_sz = Vector((
            max(v.x for v in (o.matrix_world @ Vector(b) for b in o.bound_box)) - min(v.x for v in (o.matrix_world @ Vector(b) for b in o.bound_box)),
            max(v.y for v in (o.matrix_world @ Vector(b) for b in o.bound_box)) - min(v.y for v in (o.matrix_world @ Vector(b) for b in o.bound_box)),
            max(v.z for v in (o.matrix_world @ Vector(b) for b in o.bound_box)) - min(v.z for v in (o.matrix_world @ Vector(b) for b in o.bound_box)),
        ))
        is_wheel_named = any(k in nm or k in mnames for k in wheel_remove_keywords) and not any(k in mnames for k in ("brakelight", "brake_light", "steering", "interior", "paint", "glass", "window"))
        is_low = (c.z < sz2.z * 0.56)
        is_outboard = (abs(c.y) > sz2.y * 0.25) and (abs(c.x) > sz2.x * 0.16)
        if is_wheel_named and is_low and (is_outboard or max(b_sz.x, b_sz.y, b_sz.z) < 0.90):
            wheel_centers.append(c)
            bpy.data.objects.remove(o, do_unlink=True)
            continue
        # 轮拱空间兜底剔除：清除 Q3/G900 轮拱内未命名/错标材质的旧轮圈与卡钳残片
        in_wheel_arch = (0.95 <= abs(c.x) <= 1.78) and (abs(c.y) >= 0.48) and (c.z <= 0.74)
        is_body_or_glass = any(k in nm or k in mnames for k in extra_paint_keywords + extra_glass_keywords + ("paint", "bodypaint", "glass", "window", "windshield", "windshild", "door_ext", "boot_ext", "fender"))
        if in_wheel_arch and max(b_sz.x, b_sz.y, b_sz.z) < 0.90 and not is_body_or_glass:
            wheel_centers.append(c)
            bpy.data.objects.remove(o, do_unlink=True)
            continue
        # 剔除尺寸异常的离群辅助几何（> 6m）
        if max(b_sz.x, b_sz.y, b_sz.z) > 6.0:
            bpy.data.objects.remove(o, do_unlink=True)
            continue
        # 剔除非主驾需要的内部地毯/极小杂件
        if not keep_interior and ("interiorb" in mnames and len(o.data.polygons) > 30000):
            decimate_to_target(o, 1800)
        body_objs.append(o)

    # 重映射至 6 个规范材质槽（保留独立玻璃、车漆、金属、轮胎黑饰条、前灯、尾灯）
    std_mats = get_standard_car_mats()
    mat_order = ["paint", "glass", "rubber", "metal", "headlight", "taillight"]
    mat_to_bucket = {}
    for o in body_objs:
        nm = o.name.lower()
        orig_names = [s.material.name if s.material else "" for s in o.material_slots]
        # 确保至少一个材质槽
        if not o.material_slots:
            o.data.materials.append(std_mats["rubber"])
            continue
        for i, mname in enumerate(orig_names):
            ml = mname.lower()
            bucket = None
            if any(k in ml or k in nm for k in extra_glass_keywords):
                bucket = "glass"
            elif any(k in ml or k in nm for k in extra_paint_keywords):
                bucket = "paint"
            else:
                bucket = classify_car_material(mname, o.name)
            mat_to_bucket[mname] = bucket
            o.material_slots[i].material = std_mats[bucket]

    # 按材质桶分组后合并并分别控制面数（重点保护玻璃与车漆曲面光滑！）
    buckets = {k: [] for k in mat_order}
    for o in body_objs:
        # 统计该对象主材质
        mats = [s.material.name for s in o.material_slots if s.material]
        if "Mat_Glass" in mats and len(mats) == 1:
            buckets["glass"].append(o)
        elif "Mat_CarPaint" in mats and len(mats) == 1:
            buckets["paint"].append(o)
        elif "Mat_Headlight" in mats and len(mats) == 1:
            buckets["headlight"].append(o)
        elif "Mat_Taillight" in mats and len(mats) == 1:
            buckets["taillight"].append(o)
        elif "Mat_Metal" in mats and len(mats) == 1:
            buckets["metal"].append(o)
        else:
            buckets["rubber"].append(o)

    joined_parts = []
    budget = {
        "paint": max(14000, int(max_body_polys * 0.50)),
        "glass": max(2000, int(max_body_polys * 0.12)),
        "rubber": max(6500, int(max_body_polys * 0.24)),
        "metal": max(3500, int(max_body_polys * 0.10)),
        "headlight": max(1200, int(max_body_polys * 0.05)),
        "taillight": max(1200, int(max_body_polys * 0.05)),
    }
    for k in mat_order:
        if not buckets[k]:
            continue
        part = join_objects(buckets[k], f"{out_name}_{k}")
        decimate_to_target(part, budget[k])
        set_smooth(part, True)
        joined_parts.append(part)

    # 合并成单一导出网格，确保材质槽顺序稳定且第 0 槽优先为 Mat_CarPaint
    merged = join_objects(joined_parts, out_name)
    # 剔除因父级残留产生的离群面（仅保留 X/Y 在 3.2m 内、Z 在 [-0.3, 2.8]m 内）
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
    # 注意：不再在 merged 总网格上二次暴力 Collapse，防止撕裂已经均衡好的光滑车漆外壳！
    # 若第 0 槽不是 Mat_CarPaint，重排多边形材质槽使 paint 在槽 0
    if merged.data.materials and merged.data.materials[0] != std_mats["paint"] and std_mats["paint"] in list(merged.data.materials):
        old_mats = list(merged.data.materials)
        new_mats = [std_mats["paint"]] + [m for m in old_mats if m != std_mats["paint"]]
        remap = {i: new_mats.index(m) for i, m in enumerate(old_mats)}
        merged.data.materials.clear()
        for m in new_mats:
            merged.data.materials.append(m)
        for p in merged.data.polygons:
            p.material_index = remap.get(p.material_index, 0)

    # 修正极小法线问题，并导出
    set_smooth(merged, True)
    export_fbx(out_name, [merged])

    # 估算前后轮轴中心位置（供 C++ 精确对齐轮子）
    if wheel_centers:
        fx = [c.x for c in wheel_centers if c.x > 0.2]
        rx = [c.x for c in wheel_centers if c.x < -0.2]
        ys = [abs(c.y) for c in wheel_centers]
        ASSET_META[out_name]["wheel_est"] = {
            "front_x": round(sum(fx) / len(fx), 3) if fx else 1.35,
            "rear_x": round(sum(rx) / len(rx), 3) if rx else -1.35,
            "half_track_y": round(sum(ys) / len(ys), 3) if ys else 0.82,
        }
    return merged


def add_box(bm, center, size, mat_index=0, rot_euler=(0, 0, 0), bevel=0.0):
    geom = bmesh.ops.create_cube(bm, size=1.0)
    verts = geom["verts"]
    xf = Matrix.Translation(center) @ Euler(rot_euler, 'XYZ').to_matrix().to_4x4() @ Matrix.Diagonal((size[0], size[1], size[2], 1.0))
    bmesh.ops.transform(bm, matrix=xf, verts=verts)
    vset = set(verts)
    for f in bm.faces:
        if all(v in vset for v in f.verts):
            f.material_index = mat_index
    if bevel > 0.0:
        edges = [e for e in bm.edges if e.verts[0] in vset and e.verts[1] in vset]
        if edges:
            bmesh.ops.bevel(bm, geom=edges, offset=bevel, segments=2, affect='EDGES', clamp_overlap=True)
    return verts


def add_cyl(bm, center, radius, depth, segments=20, axis='Z', mat_index=0, radius2=None):
    r2 = radius if radius2 is None else radius2
    geom = bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=segments, radius1=radius, radius2=r2, depth=depth)
    verts = geom["verts"]
    rot = Matrix.Identity(4)
    if axis == 'X':
        rot = Matrix.Rotation(math.pi / 2.0, 4, 'Y')
    elif axis == 'Y':
        rot = Matrix.Rotation(math.pi / 2.0, 4, 'X')
    bmesh.ops.transform(bm, matrix=Matrix.Translation(center) @ rot, verts=verts)
    vset = set(verts)
    for f in bm.faces:
        if all(v in vset for v in f.verts):
            f.material_index = mat_index
    return verts


def finalize_bmesh(name, bm, mats, smooth=True, box_uv=False, uv_scale=(1.0, 1.0)):
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    if box_uv:
        add_box_uv(bm, uv_scale[0], uv_scale[1])
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    for m in mats:
        obj.data.materials.append(m)
    set_smooth(obj, smooth)
    return obj


def build_wheel_asset(name, radius=0.33, width=0.22, spokes=10, with_caliper=True):
    """精雕运动多辐轮毂 + 倒角橡胶胎面 + 打孔刹车盘 + 红色卡钳（轴沿 Y，外侧朝 -Y）。"""
    reset_scene()
    m_tire = make_mat("Mat_Rubber", (0.04, 0.042, 0.048, 1.0), metallic=0.0, roughness=0.84)
    m_rim = make_mat("Mat_Metal", (0.76, 0.79, 0.84, 1.0), metallic=0.92, roughness=0.20)
    m_caliper = make_mat("Mat_Taillight", (0.86, 0.10, 0.08, 1.0), metallic=0.35, roughness=0.28)
    m_dark = make_mat("Mat_RubberDark", (0.08, 0.085, 0.095, 1.0), metallic=0.6, roughness=0.35)

    bm = bmesh.new()
    segs = 32
    rim_r = radius * 0.67
    half_w = width * 0.5
    # 轮胎外环（倒角截面）
    profile = [
        (rim_r, -half_w * 0.90),
        (radius * 0.93, -half_w),
        (radius, -half_w * 0.82),
        (radius, half_w * 0.82),
        (radius * 0.93, half_w),
        (rim_r, half_w * 0.90),
        (rim_r, -half_w * 0.90),
    ]
    rings = []
    for i in range(segs):
        a = (2.0 * math.pi * i) / segs
        ca, sa = math.cos(a), math.sin(a)
        rings.append([bm.verts.new((r * ca, y, r * sa)) for r, y in profile[:-1]])
    n_p = len(profile) - 1
    for i in range(segs):
        r0 = rings[i]
        r1 = rings[(i + 1) % segs]
        for j in range(n_p):
            f = bm.faces.new((r0[j], r1[j], r1[(j + 1) % n_p], r0[(j + 1) % n_p]))
            f.material_index = 0

    # 金属轮毂外圈与中心帽
    add_cyl(bm, (0, -half_w * 0.72, 0), rim_r * 0.98, 0.032, segments=28, axis='Y', mat_index=1)
    add_cyl(bm, (0, -half_w * 0.68, 0), radius * 0.22, 0.06, segments=18, axis='Y', mat_index=1)
    # 刹车盘（略内缩）
    add_cyl(bm, (0, -half_w * 0.10, 0), rim_r * 0.78, 0.03, segments=24, axis='Y', mat_index=3)
    # 多辐双叉轮辐
    for i in range(spokes):
        a = (2.0 * math.pi * i) / spokes
        r_mid = rim_r * 0.56
        cx, cz = math.cos(a) * r_mid, math.sin(a) * r_mid
        add_box(bm, (cx, -half_w * 0.68, cz), (rim_r * 0.78, 0.036, 0.034), mat_index=1, rot_euler=(0, -a, 0))
    if with_caliper:
        add_box(bm, (rim_r * 0.62, -half_w * 0.28, radius * 0.10), (0.11, 0.09, 0.18), mat_index=2, rot_euler=(0, -0.15, 0))

    obj = finalize_bmesh(name, bm, [m_tire, m_rim, m_caliper, m_dark], smooth=True)
    export_fbx(name, [obj])


def build_exam_cockpit_parts():
    """精细三辐真皮镂空方向盘（原点在转轴中心，沿 X 轴旋转）与座椅仪表台补充。"""
    reset_scene()
    m_leather = make_mat("Mat_Rubber", (0.06, 0.065, 0.075, 1.0), metallic=0.0, roughness=0.58)
    m_chrome = make_mat("Mat_Metal", (0.78, 0.80, 0.84, 1.0), metallic=0.90, roughness=0.22)
    bm = bmesh.new()
    segs = 28
    maj_r, min_r = 0.175, 0.017
    rings = []
    for i in range(segs):
        th = 2.0 * math.pi * i / segs
        ct, st = math.cos(th), math.sin(th)
        ring = []
        for j in range(10):
            ph = 2.0 * math.pi * j / 10
            cp, sp = math.cos(ph), math.sin(ph)
            x = min_r * sp
            y = (maj_r + min_r * cp) * ct
            z = (maj_r + min_r * cp) * st
            ring.append(bm.verts.new((x, y, z)))
        rings.append(ring)
    for i in range(segs):
        for j in range(10):
            f = bm.faces.new((rings[i][j], rings[(i + 1) % segs][j], rings[(i + 1) % segs][(j + 1) % 10], rings[i][(j + 1) % 10]))
            f.material_index = 0
    add_cyl(bm, (-0.01, 0, 0), 0.068, 0.048, segments=18, axis='X', mat_index=0)
    add_cyl(bm, (-0.036, 0, 0), 0.024, 0.008, segments=16, axis='X', mat_index=1)
    for ang in (0.0, math.pi, -math.pi * 0.5):
        cy, cz = math.cos(ang) * 0.095, math.sin(ang) * 0.095
        add_box(bm, (-0.008, cy, cz), (0.024, 0.11 if abs(math.cos(ang)) > 0.5 else 0.032, 0.032 if abs(math.cos(ang)) > 0.5 else 0.11), mat_index=1)
    export_fbx("SM_ExamCar_SteeringWheel", [finalize_bmesh("SM_ExamCar_SteeringWheel", bm, [m_leather, m_chrome], smooth=True)])

    # 简洁精雕仪表台与前排座椅头枕（Z 下移 0.18m 精准贴合 BMW M2 低矮运动座舱，不遮挡视野）
    reset_scene()
    m_dash = make_mat("Mat_Rubber", (0.06, 0.065, 0.072, 1.0), roughness=0.65)
    m_trim = make_mat("Mat_Metal", (0.62, 0.65, 0.70, 1.0), metallic=0.80, roughness=0.28)
    m_screen = make_mat("Mat_Headlight", (0.14, 0.38, 0.62, 1.0), roughness=0.12)
    bm = bmesh.new()
    # 主仪表台
    add_box(bm, (0.52, 0.0, 0.72), (0.38, 1.48, 0.18), mat_index=0, bevel=0.03)
    add_box(bm, (0.48, -0.38, 0.84), (0.24, 0.34, 0.09), mat_index=0, bevel=0.02)
    # 仪表双圆屏与中控屏
    add_box(bm, (0.37, -0.38, 0.83), (0.02, 0.28, 0.075), mat_index=2)
    add_box(bm, (0.38, 0.0, 0.82), (0.03, 0.24, 0.13), mat_index=2, rot_euler=(0, -0.22, 0))
    add_box(bm, (0.35, 0.0, 0.75), (0.02, 1.42, 0.018), mat_index=1)
    # 左右前排运动座椅
    for sy in (-0.38, 0.38):
        add_box(bm, (-0.18, sy, 0.38), (0.48, 0.44, 0.12), mat_index=0, bevel=0.025)
        add_box(bm, (-0.42, sy, 0.68), (0.12, 0.42, 0.54), mat_index=0, rot_euler=(0, -0.20, 0), bevel=0.025)
        add_box(bm, (-0.48, sy, 1.00), (0.10, 0.22, 0.15), mat_index=0, bevel=0.025)
    export_fbx("SM_ExamCar_Interior", [finalize_bmesh("SM_ExamCar_Interior", bm, [m_dash, m_trim, m_screen], smooth=True)])


def build_heavy_truck():
    """空气动力学现代三轴重型卡车（驾驶室 + 瓦楞集装箱货箱）。"""
    reset_scene()
    m_paint = make_mat("Mat_CarPaint", (0.10, 0.30, 0.62, 1.0), metallic=0.38, roughness=0.20)
    m_glass = make_mat("Mat_Glass", (0.06, 0.11, 0.16, 1.0), metallic=0.15, roughness=0.05)
    m_dark = make_mat("Mat_Rubber", (0.06, 0.065, 0.075, 1.0), roughness=0.82)
    m_metal = make_mat("Mat_Metal", (0.76, 0.78, 0.82, 1.0), metallic=0.88, roughness=0.26)
    m_lamp = make_mat("Mat_Headlight", (0.98, 0.96, 0.86, 1.0), roughness=0.14)
    bm = bmesh.new()
    # 主驾驶舱（圆角倒角）
    add_box(bm, (3.25, 0.0, 1.82), (2.28, 2.40, 2.02), mat_index=0, bevel=0.14)
    # 车顶流线导流罩
    add_box(bm, (2.78, 0.0, 3.06), (1.42, 2.26, 0.52), mat_index=0, rot_euler=(0, 0.26, 0), bevel=0.08)
    # 宽幅前挡风玻璃与侧窗
    add_box(bm, (4.36, 0.0, 2.22), (0.08, 2.08, 0.82), mat_index=1)
    for sy in (-1.19, 1.19):
        add_box(bm, (3.45, sy, 2.18), (1.15, 0.06, 0.68), mat_index=1)
        # 立式大后视镜
        add_box(bm, (4.10, sy * 1.16, 2.15), (0.14, 0.18, 0.48), mat_index=2, bevel=0.02)
        add_box(bm, (4.10, sy * 1.08, 2.28), (0.05, 0.24, 0.04), mat_index=2)
    # 前保险杠、进气格栅百叶与大灯
    add_box(bm, (4.42, 0.0, 0.78), (0.28, 2.44, 0.52), mat_index=2, bevel=0.05)
    for z in (1.18, 1.34, 1.50, 1.66):
        add_box(bm, (4.41, 0.0, z), (0.06, 1.48, 0.07), mat_index=3)
    for sy in (-0.90, 0.90):
        add_box(bm, (4.54, sy, 0.82), (0.08, 0.42, 0.22), mat_index=4)
    # 重型大梁底盘与防钻护栏
    add_box(bm, (-0.10, 0.0, 0.76), (8.60, 1.85, 0.28), mat_index=2)
    for sy in (-1.18, 1.18):
        add_box(bm, (0.70, sy, 0.68), (2.40, 0.08, 0.34), mat_index=3)
    export_fbx("SM_HeavyTruck_Cab", [finalize_bmesh("SM_HeavyTruck_Cab", bm, [m_paint, m_glass, m_dark, m_metal, m_lamp], smooth=True)])

    reset_scene()
    m_cargo = make_mat("Mat_Cargo", (0.78, 0.80, 0.82, 1.0), metallic=0.22, roughness=0.45)
    m_frame = make_mat("Mat_Metal", (0.45, 0.48, 0.52, 1.0), metallic=0.72, roughness=0.38)
    m_tail = make_mat("Mat_Taillight", (0.90, 0.05, 0.04, 1.0), roughness=0.18)
    bm = bmesh.new()
    add_box(bm, (-1.15, 0.0, 2.38), (6.30, 2.48, 2.86), mat_index=0, bevel=0.05)
    # 集装箱瓦楞加强筋
    for x in [i * 0.48 for i in range(-8, 4)]:
        for sy in (-1.245, 1.245):
            add_box(bm, (x, sy, 2.38), (0.08, 0.03, 2.66), mat_index=1)
    # 尾部防撞梁与尾灯
    add_box(bm, (-4.32, 0.0, 0.82), (0.14, 2.38, 0.22), mat_index=1)
    for sy in (-0.98, 0.98):
        add_box(bm, (-4.32, sy, 1.08), (0.08, 0.38, 0.16), mat_index=2)
    export_fbx("SM_HeavyTruck_Cargo", [finalize_bmesh("SM_HeavyTruck_Cargo", bm, [m_cargo, m_frame, m_tail], smooth=False)])


def build_realistic_bicycle():
    reset_scene()
    fp = os.path.join(VEH_DIR, "CarbonFrameBike.glb")
    bpy.ops.import_scene.gltf(filepath=fp)
    bpy.ops.object.select_all(action='DESELECT')
    all_objs = [o for o in bpy.data.objects if o.type == 'MESH']
    for o in all_objs:
        o.select_set(True)
    if all_objs:
        bpy.context.view_layer.objects.active = all_objs[0]
        bpy.ops.object.parent_clear(type='CLEAR_KEEP_TRANSFORM')
    for o in list(bpy.data.objects):
        if o.type != 'MESH':
            bpy.data.objects.remove(o, do_unlink=True)
    kept = []
    for o in list(bpy.data.objects):
        nm = o.name.lower()
        mnames = " ".join(s.material.name.lower() for s in o.material_slots if s.material)
        if "shadow" in nm or "shadow" in mnames or nm.startswith("icosphere"):
            bpy.data.objects.remove(o, do_unlink=True)
            continue
        kept.append(o)
    mn, mx = world_bounds(kept)
    sz = mx - mn
    ctr = (mn + mx) * 0.5
    s = 1.72 / max(sz.x, sz.y, 1e-4)
    rot_m = Matrix.Rotation(math.pi / 2.0, 4, 'Z') if sz.y > sz.x else Matrix.Identity(4)
    xf = Matrix.Diagonal((s, s, s, 1.0)) @ rot_m @ Matrix.Translation((-ctr.x, -ctr.y, -mn.z))
    for o in kept:
        if o.data.users > 1:
            o.data = o.data.copy()
        o.matrix_world = xf @ o.matrix_world
    bike = join_objects(kept, "SM_Bicycle_Frame")
    # 归并成金属+橡胶两槽避免材质爆炸
    m_metal = make_mat("Mat_Metal", (0.24, 0.28, 0.34, 1.0), metallic=0.80, roughness=0.28)
    m_rub = make_mat("Mat_Rubber", (0.05, 0.05, 0.06, 1.0), roughness=0.82)
    old_mats = [m.name.lower() if m else "" for m in bike.data.materials]
    bike.data.materials.clear()
    bike.data.materials.append(m_metal)
    bike.data.materials.append(m_rub)
    for p in bike.data.polygons:
        mnm = old_mats[p.material_index] if p.material_index < len(old_mats) else ""
        p.material_index = 1 if any(k in mnm for k in ("reifen", "gummi", "griffe", "sattel", "schlauch")) else 0
    decimate_to_target(bike, 9500)
    set_smooth(bike, True)
    export_fbx("SM_Bicycle_Frame", [bike])


def add_branch_segment(bm, p0, p1, r0, r1, segs=7, mat_index=0):
    diff = p1 - p0
    length = diff.length
    if length < 0.01:
        return
    z_axis = diff.normalized()
    up = Vector((1, 0, 0)) if abs(z_axis.z) > 0.9 else Vector((0, 0, 1))
    x_axis = up.cross(z_axis).normalized()
    y_axis = z_axis.cross(x_axis).normalized()
    ring0, ring1 = [], []
    for i in range(segs):
        a = 2.0 * math.pi * i / segs
        ca, sa = math.cos(a), math.sin(a)
        d = x_axis * ca + y_axis * sa
        ring0.append(bm.verts.new(p0 + d * r0))
        ring1.append(bm.verts.new(p1 + d * r1))
    uv_layer = bm.loops.layers.uv.verify()
    for i in range(segs):
        ni = (i + 1) % segs
        f = bm.faces.new((ring0[i], ring0[ni], ring1[ni], ring1[i]))
        f.material_index = mat_index
        u0, u1 = i / segs, (i + 1) / segs
        uvs = [(u0, 0.0), (u1, 0.0), (u1, length * 0.45), (u0, length * 0.45)]
        for loop, uv in zip(f.loops, uvs):
            loop[uv_layer].uv = uv


def add_curved_leaf_card(bm, center, rot_euler, w, h, bend=0.14, mat_index=1):
    """添加带完整 [0,1] UV 的微弯叶片/松针枝卡片（3x2 网格模拟自然垂坠弧度）。"""
    uv_layer = bm.loops.layers.uv.verify()
    rot_m = Euler(rot_euler, 'XYZ').to_matrix().to_4x4()
    trans_m = Matrix.Translation(center) @ rot_m
    grid = []
    for iy in range(3):
        v = iy / 2.0
        y_loc = (v - 0.5) * h
        z_bend = -bend * ((v - 0.5) * 2.0) ** 2
        row = []
        for ix in range(3):
            u = ix / 2.0
            x_loc = (u - 0.5) * w
            z_cup = -bend * 0.45 * ((u - 0.5) * 2.0) ** 2
            pt = trans_m @ Vector((x_loc, y_loc, z_bend + z_cup))
            row.append((bm.verts.new(pt), (u, v)))
        grid.append(row)
    for iy in range(2):
        for ix in range(2):
            v00, uv00 = grid[iy][ix]
            v10, uv10 = grid[iy][ix + 1]
            v11, uv11 = grid[iy + 1][ix + 1]
            v01, uv01 = grid[iy + 1][ix]
            f = bm.faces.new((v00, v10, v11, v01))
            f.material_index = mat_index
            for loop, uv in zip(f.loops, [uv00, uv10, uv11, uv01]):
                loop[uv_layer].uv = uv


def build_alpha_trees():
    """工业级轻量化真实枝干 + Poly Haven Alpha 镂空枝叶/松针卡片树（高颜值 + 极高 HISM 帧率）。"""
    # 1. SM_Tree_Broadleaf_A（行道乔木，适配 tree_small_02 贴图）
    for variant, leaf_mat_name, seed, height, spread, n_cards, card_sz in [
        ("SM_Tree_Broadleaf_A", "Mat_TreeLeaf_A", 11, 7.2, 2.35, 52, (2.25, 2.35)),
        ("SM_Tree_Broadleaf_B", "Mat_TreeLeaf_B", 29, 8.4, 3.05, 62, (2.65, 2.75)),
    ]:
        reset_scene()
        rng = random.Random(seed)
        m_bark = make_mat("Mat_TreeBark", (0.28, 0.21, 0.14, 1.0), roughness=0.92)
        m_leaf = make_mat(leaf_mat_name, (0.20, 0.36, 0.16, 1.0), roughness=0.68)
        bm = bmesh.new()
        # 自然微弯主干
        pts = [
            Vector((0, 0, -0.05)),
            Vector((rng.uniform(-0.12, 0.12), rng.uniform(-0.12, 0.12), height * 0.22)),
            Vector((rng.uniform(-0.18, 0.18), rng.uniform(-0.18, 0.18), height * 0.42)),
            Vector((rng.uniform(-0.10, 0.10), rng.uniform(-0.10, 0.10), height * 0.62)),
        ]
        radii = [0.24, 0.18, 0.13, 0.08]
        for i in range(len(pts) - 1):
            add_branch_segment(bm, pts[i], pts[i + 1], radii[i], radii[i + 1], segs=8, mat_index=0)
        # 5~6 根主分叉枝干，卡片环绕末端成自然疏密树冠
        branch_tips = [pts[-1] + Vector((0, 0, height * 0.14))]
        for b in range(6):
            ang = (2.0 * math.pi * b) / 6.0 + rng.uniform(-0.28, 0.28)
            base_pt = pts[2] if b % 2 == 0 else pts[1].lerp(pts[2], 0.55)
            tip = Vector((
                base_pt.x + math.cos(ang) * spread * rng.uniform(0.55, 0.90),
                base_pt.y + math.sin(ang) * spread * rng.uniform(0.55, 0.90),
                height * rng.uniform(0.52, 0.78),
            ))
            add_branch_segment(bm, base_pt, tip, 0.085, 0.032, segs=6, mat_index=0)
            branch_tips.append(tip)

        # 在每个枝梢周围交错布置多角度微弯叶片卡片，消除任何塑料球轮廓
        for i in range(n_cards):
            anchor = branch_tips[i % len(branch_tips)]
            off = Vector((
                rng.uniform(-spread * 0.42, spread * 0.42),
                rng.uniform(-spread * 0.42, spread * 0.42),
                rng.uniform(-0.55, 0.95),
            ))
            rot = (
                rng.uniform(-0.95, 0.95),
                rng.uniform(-0.95, 0.95),
                rng.uniform(0.0, 2.0 * math.pi),
            )
            sc = rng.uniform(0.76, 1.24)
            add_curved_leaf_card(bm, anchor + off, rot, card_sz[0] * sc, card_sz[1] * sc, bend=0.28, mat_index=1)

        obj = finalize_bmesh(variant, bm, [m_bark, m_leaf], smooth=True)
        export_fbx(variant, [obj])

    # 3. SM_Tree_Pine（高耸写实多层次松针卡片松树，适配 fir_tree_01_twig 贴图）
    reset_scene()
    rng = random.Random(73)
    m_bark = make_mat("Mat_TreeBark", (0.24, 0.17, 0.11, 1.0), roughness=0.92)
    m_pine = make_mat("Mat_TreeLeaf_Pine", (0.12, 0.28, 0.13, 1.0), roughness=0.72)
    bm = bmesh.new()
    h = 10.6
    add_branch_segment(bm, Vector((0, 0, -0.05)), Vector((0.05, -0.04, h * 0.48)), 0.22, 0.12, segs=8, mat_index=0)
    add_branch_segment(bm, Vector((0.05, -0.04, h * 0.48)), Vector((0, 0, h * 0.94)), 0.12, 0.03, segs=6, mat_index=0)
    layers = 8
    for li in range(layers):
        t = li / float(layers - 1)
        z = 2.0 + t * (h - 2.6)
        r_span = (1.0 - t * 0.72) * 2.55
        n_boughs = max(4, int(round(7 - t * 3)))
        for bi in range(n_boughs):
            ang = (2.0 * math.pi * bi) / n_boughs + li * 0.65 + rng.uniform(-0.18, 0.18)
            mid = Vector((math.cos(ang) * r_span * 0.55, math.sin(ang) * r_span * 0.55, z - 0.18 * (1.0 - t)))
            cw = r_span * 0.85 + 0.55
            cl = r_span * 1.12 + 0.65
            # 略微向外下垂的真实松枝层面
            add_curved_leaf_card(bm, mid, (0.35 + (1.0 - t) * 0.20, rng.uniform(-0.18, 0.18), ang - math.pi / 2.0), cw, cl, bend=0.22, mat_index=1)
            # 交叉立体副片保证仰视/侧视都饱满
            add_curved_leaf_card(bm, mid + Vector((0, 0, 0.14)), (0.15, 0.45, ang - math.pi / 2.0 + 0.3), cw * 0.78, cl * 0.82, bend=0.16, mat_index=1)
    # 树梢簇
    for ai in range(3):
        add_curved_leaf_card(bm, Vector((0, 0, h * 0.93)), (math.pi * 0.46, 0, ai * 2.09), 1.05, 1.35, bend=0.08, mat_index=1)
    export_fbx("SM_Tree_Pine", [finalize_bmesh("SM_Tree_Pine", bm, [m_bark, m_pine], smooth=True)])


def build_polyhaven_scans():
    # 1. Poly Haven CC0 真实扫描巨石 boulder_01
    reset_scene()
    bpy.ops.import_scene.gltf(filepath=os.path.join(MOD_DIR, "boulder_01", "boulder_01_1k.gltf"))
    objs = [o for o in bpy.data.objects if o.type == 'MESH']
    rock = join_objects(objs, "SM_Rock_Boulder")
    mn, mx = world_bounds([rock])
    s = 2.0 / max(mx.z - mn.z, 0.1)
    ctr = (mn + mx) * 0.5
    rock.matrix_world = Matrix.Diagonal((s, s, s, 1.0)) @ Matrix.Translation((-ctr.x, -ctr.y, -mn.z - 0.08)) @ rock.matrix_world
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    m_rock = make_mat("Mat_Rock", (0.50, 0.48, 0.45, 1.0), roughness=0.90)
    rock.data.materials.clear()
    rock.data.materials.append(m_rock)
    decimate_to_target(rock, 1800)
    set_smooth(rock, True)
    export_fbx("SM_Rock_Boulder", [rock])

    # 2. Poly Haven CC0 真实欧式街道路灯 street_lamp_01（拉高至 6.6m，保留灯罩细节）
    reset_scene()
    bpy.ops.import_scene.gltf(filepath=os.path.join(MOD_DIR, "street_lamp_01", "street_lamp_01_1k.gltf"))
    objs = [o for o in bpy.data.objects if o.type == 'MESH']
    lamp = join_objects(objs, "SM_StreetLamp")
    mn, mx = world_bounds([lamp])
    s = 6.6 / max(mx.z - mn.z, 0.1)
    ctr = (mn + mx) * 0.5
    lamp.matrix_world = Matrix.Diagonal((s * 0.85, s * 0.85, s, 1.0)) @ Matrix.Translation((-ctr.x, -ctr.y, -mn.z)) @ lamp.matrix_world
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    m_metal = make_mat("Mat_Metal", (0.18, 0.20, 0.24, 1.0), metallic=0.85, roughness=0.32)
    m_bulb = make_mat("Mat_Headlight", (1.0, 0.94, 0.78, 1.0), roughness=0.15)
    old_mats = [m.name.lower() if m else "" for m in lamp.data.materials]
    lamp.data.materials.clear()
    lamp.data.materials.append(m_metal)
    lamp.data.materials.append(m_bulb)
    for p in lamp.data.polygons:
        mnm = old_mats[p.material_index] if p.material_index < len(old_mats) else ""
        p.material_index = 1 if ("bulb" in mnm or "glass" in mnm) else 0
    decimate_to_target(lamp, 3200)
    set_smooth(lamp, True)
    export_fbx("SM_StreetLamp", [lamp])


def build_pbr_buildings_and_bridge():
    """带干净盒式世界比例 UV 的现代写实大楼与斜拉桥塔（告别无纹理积木与卡通红顶）。"""
    # 1. SM_Building_A（现代石材办公楼，适配 T_Facade_Office）
    reset_scene()
    m_roof = make_mat("Mat_BuildingRoof", (0.34, 0.36, 0.40, 1.0), metallic=0.25, roughness=0.72)
    m_off = make_mat("Mat_BuildingOffice", (0.78, 0.78, 0.76, 1.0), roughness=0.65)
    bm = bmesh.new()
    add_box(bm, (0, 0, 0.50), (1.0, 1.0, 1.0), mat_index=0)
    # 屋顶女儿墙边框与设备机房
    for s in (-0.48, 0.48):
        add_box(bm, (s, 0, 1.018), (0.04, 1.0, 0.036), mat_index=1)
        add_box(bm, (0, s, 1.018), (1.0, 0.04, 0.036), mat_index=1)
    add_box(bm, (0.14, -0.10, 1.045), (0.34, 0.30, 0.07), mat_index=1)
    obj = finalize_bmesh("SM_Building_A", bm, [m_off, m_roof], smooth=False, box_uv=True, uv_scale=(1.0, 1.0))
    export_fbx("SM_Building_A", [obj])

    # 2. SM_Building_B（红砖现代商办楼，适配 T_Facade_Brick）
    reset_scene()
    m_roof = make_mat("Mat_BuildingRoof", (0.34, 0.36, 0.40, 1.0), metallic=0.25, roughness=0.72)
    m_brk = make_mat("Mat_BuildingBrick", (0.72, 0.56, 0.50, 1.0), roughness=0.80)
    bm = bmesh.new()
    add_box(bm, (0, 0, 0.50), (1.0, 1.0, 1.0), mat_index=0)
    for s in (-0.48, 0.48):
        add_box(bm, (s, 0, 1.018), (0.04, 1.0, 0.036), mat_index=1)
        add_box(bm, (0, s, 1.018), (1.0, 0.04, 0.036), mat_index=1)
    add_box(bm, (-0.12, 0.14, 1.04), (0.30, 0.28, 0.06), mat_index=1)
    export_fbx("SM_Building_B", [finalize_bmesh("SM_Building_B", bm, [m_brk, m_roof], smooth=False, box_uv=True, uv_scale=(1.0, 1.0))])

    # 3. SM_Building_CBD（现代退台蓝银玻璃幕墙摩天大楼，适配 T_Facade_CBD）
    reset_scene()
    m_cbd = make_mat("Mat_BuildingCBD", (0.55, 0.68, 0.80, 1.0), metallic=0.45, roughness=0.18)
    m_trim = make_mat("Mat_Metal", (0.42, 0.46, 0.52, 1.0), metallic=0.82, roughness=0.30)
    bm = bmesh.new()
    add_box(bm, (0, 0, 0.09), (1.0, 1.0, 0.18), mat_index=1)
    add_box(bm, (0, 0, 0.47), (0.86, 0.86, 0.62), mat_index=0)
    add_box(bm, (0, 0, 0.86), (0.64, 0.64, 0.18), mat_index=0)
    add_box(bm, (0, 0, 0.96), (0.68, 0.68, 0.025), mat_index=1)
    add_cyl(bm, (0, 0, 1.06), 0.018, 0.19, segments=8, axis='Z', mat_index=1, radius2=0.006)
    export_fbx("SM_Building_CBD", [finalize_bmesh("SM_Building_CBD", bm, [m_cbd, m_trim], smooth=False, box_uv=True, uv_scale=(1.2, 2.0))])

    # 4. SM_Building_Residential（现代平顶挑檐阳台住宅楼，告别卡通小红尖顶！适配 T_Facade_ResWarm）
    reset_scene()
    m_roof = make_mat("Mat_BuildingRoof", (0.34, 0.36, 0.40, 1.0), metallic=0.25, roughness=0.72)
    m_res = make_mat("Mat_BuildingRes", (0.82, 0.78, 0.72, 1.0), roughness=0.76)
    bm = bmesh.new()
    add_box(bm, (0, 0, 0.50), (0.98, 0.94, 1.0), mat_index=0)
    # 现代高层平顶宽挑檐、电梯机房与深灰屋顶围墙
    add_box(bm, (0, 0, 1.015), (1.04, 1.00, 0.03), mat_index=1)
    add_box(bm, (-0.15, 0.0, 1.065), (0.38, 0.36, 0.08), mat_index=1)
    add_box(bm, (0.22, 0.16, 1.055), (0.20, 0.24, 0.06), mat_index=1)
    export_fbx("SM_Building_Residential", [finalize_bmesh("SM_Building_Residential", bm, [m_res, m_roof], smooth=False, box_uv=True, uv_scale=(1.0, 1.0))])

    # 5. 门型斜拉跨江大桥主塔（高 38m，桥面宽裕穿行）
    reset_scene()
    m_tw = make_mat("Mat_ConcreteBridge", (0.82, 0.84, 0.86, 1.0), roughness=0.72)
    m_td = make_mat("Mat_ConcreteDark", (0.42, 0.44, 0.48, 1.0), roughness=0.78)
    bm = bmesh.new()
    for side in (-1.0, 1.0):
        add_box(bm, (0, side * 7.8, 0.0), (4.6, 2.8, 12.0), mat_index=1)
        p0, p1 = Vector((0, side * 7.8, 0.0)), Vector((0, side * 5.2, 38.0))
        mid = (p0 + p1) * 0.5
        diff = p1 - p0
        rot = Vector((0, 0, 1)).rotation_difference(diff.normalized()).to_euler()
        add_box(bm, mid, (2.6, 2.2, diff.length), mat_index=0, rot_euler=rot)
    add_box(bm, (0, 0, -0.8), (3.4, 15.6, 1.6), mat_index=1)
    add_box(bm, (0, 0, 16.5), (2.2, 13.6, 1.8), mat_index=0)
    add_box(bm, (0, 0, 29.5), (2.0, 11.8, 1.6), mat_index=0)
    add_box(bm, (0, 0, 38.0), (2.6, 11.0, 1.8), mat_index=0)
    export_fbx("SM_Bridge_Tower", [finalize_bmesh("SM_Bridge_Tower", bm, [m_tw, m_td], smooth=False, box_uv=True, uv_scale=(0.12, 0.12))])


def build_umbrella_and_vfx_cards():
    # 1. 写实 16 瓣光滑弧面雨伞（原点在手握处 Z=0）
    reset_scene()
    m_canopy = make_mat("UmbrellaCloth", (0.14, 0.34, 0.56, 1.0), roughness=0.45)
    m_shaft = make_mat("Mat_Metal", (0.20, 0.22, 0.26, 1.0), metallic=0.88, roughness=0.30)
    bm = bmesh.new()
    add_cyl(bm, (0, 0, 0.38), 0.010, 0.80, segments=10, axis='Z', mat_index=1)
    # 弯柄 J 钩
    add_box(bm, (0, 0, -0.02), (0.026, 0.026, 0.11), mat_index=1, bevel=0.008)
    segs = 16
    rings = []
    for ri, (rad, zz) in enumerate([(0.015, 0.78), (0.20, 0.75), (0.40, 0.68), (0.58, 0.58)]):
        ring = []
        for i in range(segs):
            a = 2.0 * math.pi * i / segs
            # 轻微伞骨波浪起伏
            dz = -0.018 if (ri == 3 and i % 2 == 1) else 0.0
            ring.append(bm.verts.new((math.cos(a) * rad, math.sin(a) * rad, zz + dz)))
        rings.append(ring)
    for ri in range(len(rings) - 1):
        for i in range(segs):
            ni = (i + 1) % segs
            f = bm.faces.new((rings[ri][i], rings[ri][ni], rings[ri + 1][ni], rings[ri + 1][i]))
            f.material_index = 0
    export_fbx("SM_Ped_Umbrella", [finalize_bmesh("SM_Ped_Umbrella", bm, [m_canopy, m_shaft], smooth=True)])

    # 2. SM_Vfx_Card：居中双面广告牌平面卡片（在 YZ 平面，法线朝 +X，完整 [0,1] UV）
    reset_scene()
    m_card = make_mat("VfxCard", (1.0, 0.5, 0.1, 1.0), roughness=0.5)
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.verify()
    v0 = bm.verts.new((0.0, -0.5, -0.5))
    v1 = bm.verts.new((0.0, 0.5, -0.5))
    v2 = bm.verts.new((0.0, 0.5, 0.5))
    v3 = bm.verts.new((0.0, -0.5, 0.5))
    f = bm.faces.new((v0, v1, v2, v3))
    for loop, uv in zip(f.loops, [(0, 0), (1, 0), (1, 1), (0, 1)]):
        loop[uv_layer].uv = uv
    export_fbx("SM_Vfx_Card", [finalize_bmesh("SM_Vfx_Card", bm, [m_card], smooth=False)])

    # 3. SM_Particle_Rain：极细双十字交叉垂直雨丝卡片（宽 1.6cm，高 72cm，告别粗白棍！）
    reset_scene()
    m_rain = make_mat("RainMat", (0.85, 0.92, 1.0, 1.0), roughness=0.1)
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.verify()
    for rot_z in (0.0, math.pi / 2.0):
        m = Matrix.Rotation(rot_z, 4, 'Z') @ Matrix.Rotation(0.08, 4, 'Y')
        pts = [Vector((0, -0.008, -0.36)), Vector((0, 0.008, -0.36)), Vector((0, 0.008, 0.36)), Vector((0, -0.008, 0.36))]
        vs = [bm.verts.new(m @ p) for p in pts]
        f = bm.faces.new(vs)
        for loop, uv in zip(f.loops, [(0, 0), (1, 0), (1, 1), (0, 1)]):
            loop[uv_layer].uv = uv
    export_fbx("SM_Particle_Rain", [finalize_bmesh("SM_Particle_Rain", bm, [m_rain], smooth=False)])

    # 4. SM_Particle_Snow：软边羽化雪花卡片（5.5cm x 5.5cm，完整 [0,1] UV）
    reset_scene()
    m_snow = make_mat("SnowMat", (0.96, 0.98, 1.0, 1.0), roughness=0.5)
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.verify()
    for rot_z in (0.0, math.pi / 2.0):
        m = Matrix.Rotation(rot_z, 4, 'Z')
        pts = [Vector((0, -0.032, -0.032)), Vector((0, 0.032, -0.032)), Vector((0, 0.032, 0.032)), Vector((0, -0.032, 0.032))]
        vs = [bm.verts.new(m @ p) for p in pts]
        f = bm.faces.new(vs)
        for loop, uv in zip(f.loops, [(0, 0), (1, 0), (1, 1), (0, 1)]):
            loop[uv_layer].uv = uv
    export_fbx("SM_Particle_Snow", [finalize_bmesh("SM_Particle_Snow", bm, [m_snow], smooth=False)])

    # 5. 扭曲金属残片与锐利碎玻璃
    reset_scene()
    m_dm = make_mat("DebrisMetal", (0.55, 0.57, 0.60, 1.0), metallic=0.72, roughness=0.32)
    bm = bmesh.new()
    add_box(bm, (0, 0, 0), (0.38, 0.22, 0.028), mat_index=0, rot_euler=(0.15, 0.1, 0.05))
    for v in bm.verts:
        if v.co.x > 0.08:
            v.co.z += 0.05
        v.co.y *= (0.72 + 0.35 * (v.co.x + 0.19))
    export_fbx("SM_Debris_Metal", [finalize_bmesh("SM_Debris_Metal", bm, [m_dm], smooth=False)])

    reset_scene()
    m_dg = make_mat("DebrisGlass", (0.72, 0.88, 0.96, 1.0), metallic=0.35, roughness=0.06)
    bm = bmesh.new()
    pts = [bm.verts.new((0.09, 0.0, 0.008)), bm.verts.new((0.0, 0.055, -0.008)),
           bm.verts.new((-0.08, 0.015, 0.008)), bm.verts.new((-0.02, -0.065, -0.008))]
    bm.faces.new(pts).material_index = 0
    bmesh.ops.solidify(bm, geom=list(bm.faces), thickness=0.010)
    export_fbx("SM_Debris_Glass", [finalize_bmesh("SM_Debris_Glass", bm, [m_dg], smooth=False)])


def render_verification_sheet():
    """在 Blender 用 Workbench 极速渲染 4 款写实车辆并排预览图，肉眼确认车头朝向 +X、零翻车！"""
    reset_scene()
    models = [
        ("SM_ExamCar_Body", (0, -7.5, 0)),
        ("SM_Traffic_SUV_Body", (0, -2.5, 0)),
        ("SM_Traffic_Van_Body", (0, 2.5, 0)),
        ("SM_Traffic_Coupe_Body", (0, 7.5, 0)),
    ]
    for name, loc in models:
        fp = os.path.join(OUT_DIR, f"{name}.fbx")
        if not os.path.isfile(fp):
            continue
        bpy.ops.import_scene.fbx(filepath=fp)
        for o in bpy.context.selected_objects:
            o.location = loc
    # 在 +X 方向摆一个小红色参考箭头立方体，明确指出 UE 前进方向 +X
    bpy.ops.mesh.primitive_cone_add(location=(4.0, 0, 0.4), rotation=(0, math.pi / 2.0, 0), radius1=0.4, depth=1.2)
    arrow = bpy.context.active_object
    arrow.data.materials.append(make_mat("ArrowRed", (0.95, 0.1, 0.1, 1.0)))

    cam_data = bpy.data.cameras.new("Cam")
    cam = bpy.data.objects.new("Cam", cam_data)
    bpy.context.collection.objects.link(cam)
    bpy.context.scene.camera = cam
    cam.location = (13.5, -18.5, 6.2)
    direction = Vector((0.0, 0.0, 0.85)) - cam.location
    cam.rotation_euler = direction.to_track_quat('-Z', 'Y').to_euler()

    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_WORKBENCH'
    sc.render.resolution_x = 1280
    sc.render.resolution_y = 640
    sc.display.shading.light = 'STUDIO'
    sc.display.shading.color_type = 'MATERIAL'
    preview_path = os.path.join(EXT_DIR, "verify_vehicles_preview.png")
    sc.render.filepath = preview_path
    bpy.ops.render.render(write_still=True)
    print(f"[KeMuSanAssets] Preview sheet rendered: {preview_path}")


def main():
    print("[KeMuSanAssets] === Starting Realistic Finished-Asset Blender 5.3 Pipeline ===")
    # 删除过时的旧积木 FBX（避免误导入）
    for old_fbx in ("SM_Vfx_Blob.fbx", "SM_Tree_Trunk.fbx", "SM_Tree_Canopy.fbx"):
        op = os.path.join(OUT_DIR, old_fbx)
        if os.path.isfile(op):
            os.remove(op)

    build_wheel_asset("SM_Wheel_Sedan", radius=0.325, width=0.22, spokes=10, with_caliper=True)
    build_wheel_asset("SM_Wheel_Truck", radius=0.44, width=0.28, spokes=6, with_caliper=False)
    build_exam_cockpit_parts()
    build_heavy_truck()

    # 1. 主角教练车（BMW M2 G87, 保留轻量化内饰 + 独立半透明玻璃槽，rot_z=+90 -> -Y 车头转到 +X）
    process_realistic_car(
        "sedan-mainstream.glb", "SM_ExamCar_Body",
        target_len=4.58, target_width=1.90, target_height=1.45,
        rot_z_deg=90.0, keep_interior=True, max_body_polys=26000,
        remove_mat_keywords=("enginea",),
        extra_paint_keywords=("paint_material1",),
        extra_glass_keywords=("window_material1",),
    )
    # 2. 社会轿车（BMW M2 G87 轻量版）
    process_realistic_car(
        "sedan-mainstream.glb", "SM_Traffic_Sedan_Body",
        target_len=4.54, target_width=1.88, target_height=1.44,
        rot_z_deg=90.0, keep_interior=False, max_body_polys=20000,
        remove_mat_keywords=("enginea",),
        extra_paint_keywords=("paint_material1",),
        extra_glass_keywords=("window_material1",),
    )
    # 3. 社会 SUV（Audi Q3 豪华 SUV：彻底剔除 80 万面不可见座椅/仪表/灯珠内部，只保留丝滑外壳！）
    process_realistic_car(
        "suv-mainstream.glb", "SM_Traffic_SUV_Body",
        target_len=4.52, target_width=1.92, target_height=1.64,
        rot_z_deg=90.0, keep_interior=False, max_body_polys=28000,
        remove_mat_keywords=("shadow", "ao_plastic_seats", "ao_leather_seats", "ao_black_sh_seats",
                             "ao_carpet", "ao_plastic_dashboard", "ao_leather_dashboard",
                             "ao_black_s_dashboard", "ao_silver_dashboard", "ao_chassis_dashboard",
                             "ao_chassis_light", "ao_chrome_light", "ao_plastic_int", "ao_chorne_int",
                             "ao_carpaint_int", "ao_chrome_seats"),
        extra_paint_keywords=("ao_carpaint", "carpaint_door"),
        extra_glass_keywords=("d_glass", "windshild", "windshield"),
    )
    # 4. 社会硬派越野（Brabus G900 2020：仅剔除真正车轮与内部音箱铭牌，保留机盖/格栅完整件！）
    process_realistic_car(
        "offroad-mainstream.glb", "SM_Traffic_Van_Body",
        target_len=4.68, target_width=1.96, target_height=1.92,
        rot_z_deg=90.0, keep_interior=False, max_body_polys=30000,
        remove_mat_keywords=("shadow", "right_wheel", "left_wheel", "gt_34", "speakers", "int_belt", "int_badges", "interiordfs"),
        extra_paint_keywords=("bodypaint", "carpaint", "smallspecmap__pain", "paint"),
        extra_glass_keywords=("glass", "window", "windshield"),
    )
    # 5. 社会超跑（Khronos CarConcept.glb, CC-BY 4.0）
    process_realistic_car(
        "CarConcept.glb", "SM_Traffic_Coupe_Body",
        target_len=4.42, target_width=1.92, target_height=1.32,
        rot_z_deg=90.0, keep_interior=False, max_body_polys=22000,
        remove_mat_keywords=("shadow",),
        extra_paint_keywords=("paint 1", "paint 2"),
        extra_glass_keywords=("glass", "window"),
    )

    build_realistic_bicycle()
    build_alpha_trees()
    build_polyhaven_scans()
    build_pbr_buildings_and_bridge()
    build_umbrella_and_vfx_cards()
    render_verification_sheet()

    meta_path = os.path.join(OUT_DIR, "asset_bounds.json")
    with open(meta_path, "w", encoding="utf-8") as f:
        json.dump(ASSET_META, f, indent=2, ensure_ascii=False)
    print(f"[KeMuSanAssets] === Done! Metadata saved to {meta_path} ===")


if __name__ == "__main__":
    main()
