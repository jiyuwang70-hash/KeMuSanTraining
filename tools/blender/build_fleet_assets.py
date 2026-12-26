# -*- coding: utf-8 -*-
"""
A1 大型客车（SM_ExamBus_Body）与 6×6 军用战术卡车货厢（SM_Military_Truck_Cargo）
Blender 5.3 独立写实网格生成脚本（不修改原 build_kemusan_assets.py）。

坐标约定（与项目既有重卡一致）：
  +X 朝车头，+Y 朝右侧，+Z 朝上，单位米，Z=0 为轮胎接地平面。
关键设计要求：
  1. SM_ExamBus_Body 的前大风挡、主驾左侧窗、前门侧窗必须彻底实体镂空，确保第一人称座舱视野 100% 通透无遮挡。
  2. SM_Military_Truck_Cargo 严格对齐既有 SM_HeavyTruck_Cab 驾驶室后方（X ∈ [-4.35, +1.75]m, Y ∈ [-1.22, +1.22]m），
     槽 0 为 Mat_CarPaint（承接哑光军绿金属栏板），弧顶帆布蓬布为 Mat_Matte。
"""
import math
import os
import bpy
import bmesh
from mathutils import Vector, Matrix, Euler

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
PROJECT_ROOT = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
OUT_DIR = os.path.join(PROJECT_ROOT, "Intermediate", "GeneratedAssets")
os.makedirs(OUT_DIR, exist_ok=True)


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


def set_smooth(obj, smooth=True):
    if obj.type != 'MESH' or not obj.data.polygons:
        return
    obj.data.polygons.foreach_set("use_smooth", [smooth] * len(obj.data.polygons))
    obj.data.update()


def add_box_uv(bm, scale_u=0.5, scale_v=0.5):
    uv_layer = bm.loops.layers.uv.verify()
    for f in bm.faces:
        n = f.normal
        ax, ay, az = abs(n.x), abs(n.y), abs(n.z)
        for loop in f.loops:
            co = loop.vert.co
            if az >= ax and az >= ay:
                loop[uv_layer].uv = (co.x * scale_u, co.y * scale_u)
            elif ax >= ay:
                loop[uv_layer].uv = ((co.y + 0.5) * scale_u, co.z * scale_v)
            else:
                loop[uv_layer].uv = ((co.x + 0.5) * scale_u, co.z * scale_v)


def add_box(bm, center, size, mat_index=0, rot_euler=(0, 0, 0), bevel=0.0):
    geom = bmesh.ops.create_cube(bm, size=1.0)
    verts = geom["verts"]
    xf = (
        Matrix.Translation(center)
        @ Euler(rot_euler, 'XYZ').to_matrix().to_4x4()
        @ Matrix.Diagonal((size[0], size[1], size[2], 1.0))
    )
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


def add_cyl(bm, center, radius, depth, segments=18, axis='Z', mat_index=0, radius2=None):
    r2 = radius if radius2 is None else radius2
    geom = bmesh.ops.create_cone(
        bm, cap_ends=True, cap_tris=False, segments=segments,
        radius1=radius, radius2=r2, depth=depth
    )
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


def finalize_bmesh(name, bm, mats, smooth=True):
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    add_box_uv(bm, 0.5, 0.5)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    for m in mats:
        obj.data.materials.append(m)
    set_smooth(obj, smooth)
    return obj


def export_fbx(name, objs):
    bpy.ops.object.select_all(action='DESELECT')
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    fbx_path = os.path.join(OUT_DIR, f"{name}.fbx")
    bpy.ops.export_scene.fbx(
        filepath=fbx_path,
        use_selection=True,
        apply_unit_scale=True,
        apply_scale_options='FBX_SCALE_ALL',
        bake_space_transform=False,
        axis_forward='X',
        axis_up='Z',
        object_types={'MESH'},
        use_mesh_modifiers=True,
        mesh_smooth_type='FACE',
    )
    # 打印包围盒验证尺寸
    xs, ys, zs = [], [], []
    for o in objs:
        for corner in o.bound_box:
            w = o.matrix_world @ Vector(corner)
            xs.append(w.x)
            ys.append(w.y)
            zs.append(w.z)
    print(
        f"[FleetAsset] Exported {fbx_path} | "
        f"X=[{min(xs):.2f}, {max(xs):.2f}] Y=[{min(ys):.2f}, {max(ys):.2f}] Z=[{min(zs):.2f}, {max(zs):.2f}]"
    )


def build_exam_bus_body():
    """
    A1 宇通/金龙现代大型客车：长 9.5m、宽 2.46m、高 3.12m。
    前轴 X=+2.85m、后轴 X=-2.45m（轮径 0.88m，轮拱开口留足空间防穿插）。
    前大风挡（X≈4.60, Z∈[1.36, 2.74], Y∈[-1.08, 1.08]）及主驾左侧窗、右侧前门窗完全镂空！
    """
    reset_scene()
    m_paint = make_mat("Mat_CarPaint", (0.12, 0.42, 0.78, 1.0), metallic=0.35, roughness=0.20)
    m_rubber = make_mat("Mat_Rubber", (0.05, 0.055, 0.065, 1.0), metallic=0.0, roughness=0.82)
    m_matte = make_mat("Mat_Matte", (0.86, 0.88, 0.90, 1.0), metallic=0.10, roughness=0.42)
    m_metal = make_mat("Mat_Metal", (0.76, 0.79, 0.84, 1.0), metallic=0.88, roughness=0.22)
    m_glass = make_mat("Mat_Glass", (0.07, 0.13, 0.19, 1.0), metallic=0.12, roughness=0.06)
    m_head = make_mat("Mat_Headlight", (0.98, 0.96, 0.88, 1.0), metallic=0.05, roughness=0.12)
    m_tail = make_mat("Mat_Taillight", (0.92, 0.06, 0.04, 1.0), metallic=0.05, roughness=0.16)

    bm = bmesh.new()

    # 1. 下部底盘裙板与地板（避开前轴 X=2.85, 后轴 X=-2.45 轮拱开口）
    # 分 3 段布置左右下裙板：前悬 / 中段 / 后悬
    skirt_segs = [
        (4.06, 1.24, 0.84, 0.68),   # 前悬裙板 [3.44, 4.68]
        (0.20, 4.10, 0.92, 0.84),   # 中段车身 [−1.85, +2.25]
        (-3.90, 1.66, 0.92, 0.80),  # 后悬裙板 [−4.73, −3.07]
    ]
    for cx, lx, cz, hz in skirt_segs:
        for sy in (-1.18, 1.18):
            add_box(bm, (cx, sy, cz), (lx, 0.10, hz), mat_index=0, bevel=0.025)
        # 底部黑色防擦条裙边
        add_box(bm, (cx, -1.215, 0.56), (lx - 0.04, 0.05, 0.18), mat_index=1)
        add_box(bm, (cx, 1.215, 0.56), (lx - 0.04, 0.05, 0.18), mat_index=1)

    # 轮拱上方横梁封板（确保轮胎上方不空洞，Z ∈ [1.08, 1.46]）
    for ax in (2.85, -2.45):
        for sy in (-1.18, 1.18):
            add_box(bm, (ax, sy, 1.27), (1.28, 0.10, 0.38), mat_index=0, bevel=0.02)
            # 黑色弧顶轮眉
            add_box(bm, (ax, sy * 1.03, 1.06), (1.22, 0.06, 0.08), mat_index=1)

    # 中段底盘大梁与客舱地板（Z = 0.88m，高于轮胎顶部 0.88m，绝不挡前挡风视线）
    add_box(bm, (0.0, 0.0, 0.82), (8.90, 2.18, 0.16), mat_index=1)
    # 客运车身腰线银白装饰条（贯穿两侧）
    for sy in (-1.225, 1.225):
        add_box(bm, (-0.02, sy, 1.38), (9.32, 0.04, 0.12), mat_index=2)
        add_box(bm, (-0.02, sy, 1.46), (9.32, 0.03, 0.04), mat_index=3)

    # 2. 前脸围挡（Z ∈ [0.48, 1.36]，之上前风挡彻底镂空！）
    add_box(bm, (4.63, 0.0, 0.94), (0.20, 2.38, 0.86), mat_index=0, bevel=0.05)
    # 前黑色保险杠
    add_box(bm, (4.70, 0.0, 0.62), (0.16, 2.46, 0.30), mat_index=1, bevel=0.04)
    # 镀铬前格栅百叶
    for gz in (0.86, 0.98, 1.10):
        add_box(bm, (4.73, 0.0, gz), (0.04, 1.24, 0.05), mat_index=3)
    # 前大灯组与雾灯
    for sy in (-0.90, 0.90):
        add_box(bm, (4.72, sy, 0.92), (0.07, 0.42, 0.18), mat_index=5, bevel=0.015)
        add_box(bm, (4.74, sy * 1.04, 0.64), (0.05, 0.22, 0.10), mat_index=5)
    # 前雨刮底座黑色饰板
    add_box(bm, (4.64, 0.0, 1.36), (0.18, 2.28, 0.06), mat_index=1)

    # 3. 车顶与前额眉（前额眉高 Z=2.76..3.00m，前风挡 Z=1.39..2.74m 之间 100% 镂空！）
    add_box(bm, (-0.05, 0.0, 2.94), (9.28, 2.38, 0.20), mat_index=2, bevel=0.08)
    # 前额蓝漆额头板与电子线路牌凹槽
    add_box(bm, (4.56, 0.0, 2.86), (0.24, 2.36, 0.24), mat_index=0, bevel=0.05)
    add_box(bm, (4.68, 0.0, 2.85), (0.04, 1.30, 0.13), mat_index=1)
    # 车顶一体化空调舱与换气扇
    add_box(bm, (0.35, 0.0, 3.10), (3.40, 1.56, 0.22), mat_index=2, bevel=0.07)
    add_box(bm, (-2.60, 0.0, 3.07), (0.85, 0.85, 0.10), mat_index=2, bevel=0.03)
    add_box(bm, (3.10, 0.0, 3.07), (0.78, 0.78, 0.10), mat_index=2, bevel=0.03)

    # 4. 纤细 A 柱与全车窗立柱（前风挡 Y∈[-1.11, +1.11] 留空，主驾左窗 X∈[2.95, 4.48] 留空，右侧前门窗 X∈[2.95, 4.48] 留空！）
    for sy in (-1.16, 1.16):
        # 前 A 柱（细长黑胶边）
        add_box(bm, (4.58, sy, 2.10), (0.11, 0.09, 1.44), mat_index=1, rot_euler=(0, -0.06, 0))
        # 中段窗间细立柱（从 X=2.85 到 -4.55）
        for px in (2.78, 1.25, -0.35, -1.95, -3.45, -4.60):
            w = 0.14 if px < -4.0 else 0.09
            add_box(bm, (px, sy, 2.12), (w, 0.09, 1.46), mat_index=1)
        # 上下窗沿饰条
        add_box(bm, (-0.06, sy, 2.74), (9.32, 0.09, 0.09), mat_index=1)
        add_box(bm, (-0.06, sy, 1.43), (9.32, 0.10, 0.07), mat_index=1)

    # 后段乘客侧玻璃（仅覆盖 X ∈ [-4.55, 2.74]，前部驾驶区左右窗完全镂空不挡视线！）
    for sy in (-1.17, 1.17):
        add_box(bm, (-0.90, sy, 2.10), (7.22, 0.03, 1.22), mat_index=4)

    # 右侧前折叠客门下半门板（保留上半窗口镂空便于看右后视镜）
    add_box(bm, (3.65, 1.17, 0.96), (0.98, 0.06, 0.84), mat_index=4)
    add_box(bm, (3.65, 1.19, 0.56), (0.96, 0.04, 0.10), mat_index=1)

    # 5. 车尾墙与竖排客车尾灯
    add_box(bm, (-4.66, 0.0, 1.38), (0.18, 2.38, 1.62), mat_index=0, bevel=0.05)
    add_box(bm, (-4.66, 0.0, 2.50), (0.16, 2.34, 0.72), mat_index=4)  # 后风挡
    add_box(bm, (-4.66, 0.0, 2.86), (0.18, 2.38, 0.22), mat_index=0, bevel=0.04)
    add_box(bm, (-4.73, 0.0, 0.64), (0.14, 2.44, 0.28), mat_index=1, bevel=0.04)
    # 发动机散热百叶
    for vz in (0.94, 1.06, 1.18, 1.30):
        add_box(bm, (-4.75, 0.0, vz), (0.04, 1.12, 0.05), mat_index=1)
    # 竖排红色尾灯
    for sy in (-1.04, 1.04):
        add_box(bm, (-4.74, sy, 1.15), (0.06, 0.16, 0.68), mat_index=6, bevel=0.015)

    # 6. 乘客座椅排（仅布置在 X ∈ [-3.9, +2.0]，远离主驾第一人称镜头，透过侧窗增加写实度）
    for sx in (1.75, 0.75, -0.25, -1.25, -2.25, -3.25):
        for sy in (-0.72, 0.72):
            add_box(bm, (sx, sy, 1.18), (0.44, 0.76, 0.14), mat_index=1, bevel=0.02)
            add_box(bm, (sx - 0.18, sy, 1.54), (0.10, 0.74, 0.64), mat_index=2, bevel=0.02)

    # 7. 大客车标志性兔耳外伸镜支架（纯支架，实际 3D 实时镜片与外壳由 C++ 动态挂载定位避免遮挡重影）
    for sy in (-1.0, 1.0):
        add_cyl(bm, (4.68, sy * 1.26, 2.38), 0.022, 0.42, segments=10, axis='Y', mat_index=3)
        add_cyl(bm, (4.70, sy * 1.44, 2.16), 0.020, 0.44, segments=10, axis='Z', mat_index=3)

    obj = finalize_bmesh(
        "SM_ExamBus_Body",
        bm,
        [m_paint, m_rubber, m_matte, m_metal, m_glass, m_head, m_tail],
        smooth=True,
    )
    export_fbx("SM_ExamBus_Body", [obj])


def build_military_truck_cargo():
    """
    军用 6×6 战术运兵卡车弧顶帆布篷布货厢，精确对齐 SM_HeavyTruck_Cab 驾驶室后方。
    区间：X ∈ [-4.35, +1.75]m, Y ∈ [-1.22, +1.22]m, 钢栏板 Z∈[1.15, 1.98]m, 弧顶帆布蓬 Z∈[1.98, 3.26]m。
    槽 0 为 Mat_CarPaint（承接哑光军绿涂装），帆布篷布为 Mat_Matte。
    """
    reset_scene()
    m_paint = make_mat("Mat_CarPaint", (0.20, 0.27, 0.17, 1.0), metallic=0.10, roughness=0.72)
    m_canvas = make_mat("Mat_Matte", (0.24, 0.30, 0.19, 1.0), metallic=0.0, roughness=0.92)
    m_dark = make_mat("Mat_Rubber", (0.06, 0.065, 0.06, 1.0), metallic=0.0, roughness=0.86)
    m_metal = make_mat("Mat_Metal", (0.34, 0.36, 0.33, 1.0), metallic=0.65, roughness=0.45)
    m_tail = make_mat("Mat_Taillight", (0.90, 0.05, 0.04, 1.0), metallic=0.05, roughness=0.18)

    bm = bmesh.new()

    # 1. 货箱底板与副大梁
    add_box(bm, (-1.30, 0.0, 1.08), (6.10, 2.46, 0.18), mat_index=2, bevel=0.02)
    # 军绿低钢栏板（前/左/右/后）
    add_box(bm, (1.70, 0.0, 1.56), (0.10, 2.44, 0.82), mat_index=0, bevel=0.02)
    add_box(bm, (-4.30, 0.0, 1.56), (0.10, 2.44, 0.82), mat_index=0, bevel=0.02)
    for sy in (-1.18, 1.18):
        add_box(bm, (-1.30, sy, 1.56), (6.06, 0.10, 0.82), mat_index=0, bevel=0.02)
        # 钢栏板竖向加强筋
        for rx in (-3.8, -2.8, -1.8, -0.8, 0.2, 1.2):
            add_box(bm, (rx, sy * 1.045, 1.56), (0.08, 0.04, 0.78), mat_index=3)

    # 2. 弧顶帆布篷布主体（分段弧面挤出 + 6 道撑杆凸肋）
    x_min, x_max = -4.34, 1.74
    half_w = 1.22
    z_base = 1.96
    z_side = 2.72
    z_top = 3.28
    segs_arc = 10
    profile = [(-half_w, z_base)]
    for i in range(segs_arc + 1):
        t = i / float(segs_arc)
        ang = math.pi * (1.0 - t)  # π -> 0
        py = half_w * math.cos(ang)
        pz = z_side + (z_top - z_side) * math.sin(ang)
        profile.append((py, pz))
    profile.append((half_w, z_base))

    # 生成篷布外壳
    x_slices = 12
    rings = []
    for xi in range(x_slices + 1):
        u = xi / float(x_slices)
        x = x_min + (x_max - x_min) * u
        # 撑杆间微凹模拟帆布张紧质感
        sag = -0.022 * abs(math.sin(u * math.pi * 6.0))
        ring = []
        for py, pz in profile:
            z_off = sag if pz > z_base + 0.05 else 0.0
            y_off = (-sag * 0.6 * (1.0 if py > 0 else -1.0)) if abs(py) > 0.2 and pz < z_top - 0.1 else 0.0
            ring.append(bm.verts.new((x, py + y_off, pz + z_off)))
        rings.append(ring)

    n_p = len(profile)
    for xi in range(x_slices):
        for pi in range(n_p - 1):
            f = bm.faces.new((rings[xi][pi], rings[xi + 1][pi], rings[xi + 1][pi + 1], rings[xi][pi + 1]))
            f.material_index = 1
    # 封前后帆布帘面
    f_front = bm.faces.new(rings[-1])
    f_front.material_index = 1
    f_back = bm.faces.new(list(reversed(rings[0])))
    f_back.material_index = 1

    # 3. 两侧底部备用军用油桶与工具箱
    for sy in (-1.12, 1.12):
        add_box(bm, (0.55, sy, 0.78), (0.86, 0.42, 0.46), mat_index=0, bevel=0.02)
        add_cyl(bm, (-0.35, sy, 0.76), 0.21, 0.56, segments=14, axis='Z', mat_index=3)
    # 车尾防钻保险杠、登车踏梯与军用尾灯
    add_box(bm, (-4.38, 0.0, 0.78), (0.14, 2.36, 0.20), mat_index=2, bevel=0.02)
    for lz in (0.68, 0.94, 1.20):
        add_box(bm, (-4.42, 0.45, lz), (0.06, 0.42, 0.04), mat_index=3)
    for ly in (0.24, 0.66):
        add_box(bm, (-4.40, ly, 0.94), (0.05, 0.04, 0.64), mat_index=3)
    for sy in (-1.02, 1.02):
        add_box(bm, (-4.39, sy, 1.02), (0.08, 0.26, 0.14), mat_index=4)

    obj = finalize_bmesh(
        "SM_Military_Truck_Cargo",
        bm,
        [m_paint, m_canvas, m_dark, m_metal, m_tail],
        smooth=True,
    )
    export_fbx("SM_Military_Truck_Cargo", [obj])


def main():
    build_exam_bus_body()
    build_military_truck_cargo()
    print("[FleetAsset] Done.")


if __name__ == "__main__":
    main()
