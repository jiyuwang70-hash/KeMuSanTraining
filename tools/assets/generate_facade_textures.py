# -*- coding: utf-8 -*-
"""
融合 Poly Haven 真实摄影肌理生成 4 套 1024x1024 现代建筑立面 PBR 纹理集（BaseColor/Normal/Roughness/Metallic）
完全使用 Blender 内置 numpy + struct/zlib（或 bpy.data.images 读取源 JPG），零第三方依赖。
在 Blender 无头模式或 Blender Python 中均可运行：
  blender.exe --background --python tools/assets/generate_facade_textures.py
"""
import os
import struct
import zlib
import numpy as np

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
PROJECT_ROOT = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
PH_DIR = os.path.join(PROJECT_ROOT, "Intermediate", "ExternalAssets", "Textures", "PolyHaven")
OUT_DIR = os.path.join(PROJECT_ROOT, "Intermediate", "ExternalAssets", "Textures", "Facades")
os.makedirs(OUT_DIR, exist_ok=True)


def write_png(path, arr_u8):
    """纯 Python+zlib 写入 RGB 或 L 8-bit PNG。"""
    if arr_u8.ndim == 2:
        h, w = arr_u8.shape
        color_type = 0
    else:
        h, w, c = arr_u8.shape
        color_type = 2 if c == 3 else 6
    raw = b"".join(b"\x00" + arr_u8[y].tobytes() for y in range(h))

    def chunk(tag, data):
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack("!I", len(data)) + tag + data + struct.pack("!I", crc)

    ihdr = struct.pack("!IIBBBBB", w, h, 8, color_type, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def load_texture_rgb(path, size=1024):
    """用 bpy.data.images 读取 JPG/PNG 并返回 [H,W,3] float32 (0..1)。"""
    import bpy
    if not path or not os.path.isfile(path):
        return None
    img = bpy.data.images.load(path, check_existing=False)
    img.scale(size, size)
    px = np.array(img.pixels[:], dtype=np.float32).reshape((size, size, 4))[:, :, :3]
    # Blender 图像原点在左下角，翻转至常规左上角
    px = np.flipud(px)
    bpy.data.images.remove(img)
    return np.clip(px, 0.0, 1.0)


def find_ph_diffuse(tid):
    d = os.path.join(PH_DIR, tid)
    for ext in ("jpg", "png"):
        p = os.path.join(d, f"T_{tid}_D.{ext}")
        if os.path.isfile(p):
            return p
    return None


def height_to_normal_dx(height, strength=3.0):
    """从高度场 [0..1] 生成 DirectX (-Y) 切线空间法线图 [H,W,3] uint8。"""
    dx = (np.roll(height, -1, axis=1) - np.roll(height, 1, axis=1)) * 0.5 * strength
    dy = (np.roll(height, -1, axis=0) - np.roll(height, 1, axis=0)) * 0.5 * strength
    nx = -dx
    ny = dy  # DirectX Y 向下为正
    nz = np.ones_like(height)
    norm = np.sqrt(nx * nx + ny * ny + nz * nz) + 1e-6
    n = np.stack([(nx / norm) * 0.5 + 0.5, (ny / norm) * 0.5 + 0.5, (nz / norm) * 0.5 + 0.5], axis=-1)
    return np.clip(n * 255.0, 0, 255).astype(np.uint8)


def save_pbr_set(name, albedo, height, rough, metal, normal_strength=4.0):
    write_png(os.path.join(OUT_DIR, f"T_{name}_D.png"), np.clip(albedo * 255.0, 0, 255).astype(np.uint8))
    write_png(os.path.join(OUT_DIR, f"T_{name}_N.png"), height_to_normal_dx(height, normal_strength))
    write_png(os.path.join(OUT_DIR, f"T_{name}_R.png"), np.clip(rough * 255.0, 0, 255).astype(np.uint8))
    write_png(os.path.join(OUT_DIR, f"T_{name}_M.png"), np.clip(metal * 255.0, 0, 255).astype(np.uint8))
    print(f"[OK] Facade PBR set: T_{name}_(D/N/R/M).png")


def build_cbd_facade(size=1024):
    """现代蓝银高反光玻璃幕墙 + 铝合金竖挺横梁 + 错落室内百叶与微光。"""
    rng = np.random.default_rng(101)
    cols, rows = 8, 12
    cw, rh = size / cols, size / rows
    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)

    u = (xx % cw) / cw
    v = (yy % rh) / rh
    ci = (xx // cw).astype(np.int32)
    ri = (yy // rh).astype(np.int32)

    # 窗格边框/铝合金龙骨（较宽楼层层间带 + 精细竖挺）
    is_mullion = (u < 0.055) | (u > 0.945) | (v < 0.06) | (v > 0.78)
    is_spandrel = v > 0.76

    # 每扇玻璃随机微色差与深浅百叶
    win_tint = rng.uniform(0.75, 1.20, (rows, cols))
    blind_ratio = rng.uniform(0.0, 0.55, (rows, cols))
    warm_lit = rng.random((rows, cols)) < 0.14

    cell_tint = win_tint[ri % rows, ci % cols]
    cell_blind = blind_ratio[ri % rows, ci % cols]
    cell_lit = warm_lit[ri % rows, ci % cols]

    # 垂直天空渐变倒影（每层顶部略亮、底部略深）+ 斜向微妙云影反光
    grad = np.clip(1.0 - v * 0.55, 0.45, 1.0)
    sky_refl = 0.5 + 0.5 * np.sin((xx * 0.0085 + yy * 0.0052) + 0.7 * np.cos(xx * 0.004 - yy * 0.007))
    refl_boost = 0.85 + 0.35 * sky_refl
    glass_r = (0.14 + 0.12 * grad) * cell_tint * refl_boost
    glass_g = (0.26 + 0.18 * grad) * cell_tint * refl_boost
    glass_b = (0.40 + 0.24 * grad) * cell_tint * refl_boost

    # 百叶窗内部层次
    in_blind = (v < cell_blind) & (~is_mullion) & (~is_spandrel)
    glass_r = np.where(in_blind, glass_r * 0.65 + 0.12, glass_r)
    glass_g = np.where(in_blind, glass_g * 0.65 + 0.14, glass_g)
    glass_b = np.where(in_blind, glass_b * 0.65 + 0.17, glass_b)

    # 少量暖白室内灯
    in_lit = cell_lit & (~is_mullion) & (~is_spandrel)
    glass_r = np.where(in_lit, glass_r * 0.5 + 0.34, glass_r)
    glass_g = np.where(in_lit, glass_g * 0.5 + 0.30, glass_g)
    glass_b = np.where(in_lit, glass_b * 0.5 + 0.22, glass_b)

    albedo = np.stack([glass_r, glass_g, glass_b], axis=-1)
    # 铝合金龙骨与深蓝灰层间玻璃带
    spandrel_col = np.array([0.11, 0.15, 0.21], dtype=np.float32)
    mullion_col = np.array([0.38, 0.42, 0.47], dtype=np.float32)
    albedo = np.where(is_spandrel[..., None], spandrel_col, albedo)
    albedo = np.where((is_mullion & ~is_spandrel)[..., None], mullion_col, albedo)

    # 层间横向凹凸铝板压条
    ledge = (v > 0.74) & (v < 0.79)
    albedo = np.where(ledge[..., None], np.array([0.52, 0.56, 0.62]), albedo)

    height = np.where(is_mullion, 0.88, np.where(is_spandrel, 0.58, 0.25)).astype(np.float32)
    height = np.where(ledge, 0.96, height)
    rough = np.where(is_mullion, 0.36, np.where(is_spandrel, 0.24, 0.08)).astype(np.float32)
    metal = np.where(is_mullion, 0.85, np.where(is_spandrel, 0.35, 0.18)).astype(np.float32)
    save_pbr_set("Facade_CBD", albedo, height, rough, metal, normal_strength=5.0)


def build_office_facade(conc_bg, size=1024):
    """现代浅灰石材/混凝土办公楼 + 通透条形窗 + 挑檐阴影线。"""
    rng = np.random.default_rng(202)
    bg = conc_bg if conc_bg is not None else np.full((size, size, 3), [0.68, 0.67, 0.64], dtype=np.float32)
    # 提亮石材肌理并降低饱和度，确保建筑干爽高级
    lum = bg.mean(axis=-1, keepdims=True)
    wall = np.clip((lum * 0.55 + bg * 0.45) * 1.18 + 0.18, 0.35, 0.88)

    cols, rows = 6, 8
    cw, rh = size / cols, size / rows
    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)
    u = (xx % cw) / cw
    v = (yy % rh) / rh
    ci = (xx // cw).astype(np.int32)
    ri = (yy // rh).astype(np.int32)

    # 石材分缝线条
    stone_seam = (u < 0.015) | (np.abs(v - 0.16) < 0.012) | (np.abs(v - 0.86) < 0.012)
    wall = np.where(stone_seam[..., None], wall * 0.72, wall)

    # 宽幅条形玻璃窗
    in_win = (v > 0.24) & (v < 0.74) & (u > 0.08) & (u < 0.92)
    is_frame = (v > 0.22) & (v < 0.76) & (u > 0.06) & (u < 0.94) & (~in_win)
    sub_bar = in_win & ((np.abs(u - 0.5) < 0.022) | (np.abs(v - 0.36) < 0.016))

    tint = rng.uniform(0.78, 1.18, (rows, cols))[ri % rows, ci % cols]
    grad = np.clip(1.0 - (v - 0.24) * 1.2, 0.35, 1.0)
    win_col = np.stack([
        (0.11 + 0.10 * grad) * tint,
        (0.18 + 0.14 * grad) * tint,
        (0.28 + 0.20 * grad) * tint,
    ], axis=-1)
    # 模拟窗内吊顶/窗帘阴影
    in_curtain = in_win & (u < 0.22)
    win_col = np.where(in_curtain[..., None], win_col * 0.75 + 0.14, win_col)

    albedo = wall.copy()
    albedo = np.where(in_win[..., None], win_col, albedo)
    albedo = np.where((is_frame | sub_bar)[..., None], np.array([0.16, 0.18, 0.21]), albedo)
    # 楼层挑檐下阴影 AO
    ao_band = (v > 0.16) & (v < 0.22)
    albedo = np.where(ao_band[..., None], albedo * 0.74, albedo)

    height = np.where(in_win, 0.22, np.where(is_frame | sub_bar, 0.62, 0.85)).astype(np.float32)
    height = np.where(stone_seam, 0.70, height)
    rough = np.where(in_win, 0.09, np.where(is_frame | sub_bar, 0.38, 0.78)).astype(np.float32)
    metal = np.where(in_win, 0.15, np.where(is_frame | sub_bar, 0.72, 0.0)).astype(np.float32)
    save_pbr_set("Facade_Office", albedo, height, rough, metal, normal_strength=5.5)


def build_residential_facade(plaster_bg, size=1024):
    """暖米灰现代住宅抹灰外墙 + 阳台栏杆 + 遮阳窗 + 空调百叶格栅。"""
    rng = np.random.default_rng(303)
    bg = plaster_bg if plaster_bg is not None else np.full((size, size, 3), [0.76, 0.72, 0.65], dtype=np.float32)
    wall = np.clip(bg * 1.05 + np.array([0.06, 0.04, 0.01]), 0.35, 0.90)

    cols, rows = 4, 8
    cw, rh = size / cols, size / rows
    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)
    u = (xx % cw) / cw
    v = (yy % rh) / rh
    ci = (xx // cw).astype(np.int32)
    ri = (yy // rh).astype(np.int32)

    # 下层深咖色腰线区分楼层
    waist = (v > 0.86)
    wall = np.where(waist[..., None], np.array([0.52, 0.46, 0.40]), wall)

    # 左侧大阳台（含玻璃护栏与浅灰底板）
    in_balc = (u > 0.10) & (u < 0.52) & (v > 0.22) & (v < 0.80)
    balc_rail = in_balc & (v > 0.52) & (v < 0.78)
    balc_bar = in_balc & ((np.abs(v - 0.52) < 0.022) | ((v > 0.52) & ((u * 20) % 1.0 < 0.12)))
    balc_door = in_balc & (v <= 0.52)

    # 右侧卧室飘窗与空调百叶
    in_win = (u > 0.62) & (u < 0.86) & (v > 0.28) & (v < 0.68)
    in_ac = (u > 0.88) & (u < 0.96) & (v > 0.42) & (v < 0.70)
    ac_slat = in_ac & (((v * 48) % 1.0) < 0.45)

    tint = rng.uniform(0.76, 1.18, (rows, cols))[ri % rows, ci % cols]
    glass = np.stack([0.14 * tint, 0.22 * tint, 0.30 * tint], axis=-1)
    # 阳台内部暗阴影
    balc_shadow = in_balc & (~balc_rail)
    albedo = wall.copy()
    albedo = np.where(balc_shadow[..., None], np.array([0.24, 0.23, 0.21]), albedo)
    albedo = np.where(balc_door[..., None], glass * 0.85, albedo)
    albedo = np.where(balc_rail[..., None], np.array([0.36, 0.44, 0.48]) * 0.75 + 0.08, albedo)
    albedo = np.where(balc_bar[..., None], np.array([0.22, 0.23, 0.25]), albedo)
    albedo = np.where(in_win[..., None], glass, albedo)
    # 窗框
    win_frame = ((u > 0.60) & (u < 0.88) & (v > 0.26) & (v < 0.70)) & (~in_win)
    albedo = np.where(win_frame[..., None], np.array([0.26, 0.24, 0.22]), albedo)
    albedo = np.where(in_ac[..., None], np.array([0.18, 0.19, 0.20]), albedo)
    albedo = np.where(ac_slat[..., None], np.array([0.48, 0.45, 0.40]), albedo)

    height = np.full((size, size), 0.78, dtype=np.float32)
    height = np.where(balc_shadow, 0.18, height)
    height = np.where(balc_rail, 0.92, height)
    height = np.where(in_win, 0.28, height)
    height = np.where(win_frame, 0.86, height)
    height = np.where(waist, 0.90, height)

    rough = np.full((size, size), 0.82, dtype=np.float32)
    rough = np.where(in_win | balc_door, 0.10, rough)
    rough = np.where(balc_rail, 0.28, rough)
    metal = np.where(balc_bar | win_frame | ac_slat, 0.65, np.where(in_win | balc_door, 0.15, 0.0)).astype(np.float32)
    save_pbr_set("Facade_ResWarm", albedo, height, rough, metal, normal_strength=6.0)


def build_brick_facade(brick_bg, size=1024):
    """真实 Poly Haven 红砖墙面（4x4 平铺还原真实砖块尺寸）+ 现代黑框窗 + 浅灰水泥窗台。"""
    rng = np.random.default_rng(404)
    if brick_bg is not None:
        # 4x4 缩小平铺，使单块红砖宽度约等于真实 24cm 比例
        small = brick_bg[::4, ::4, :]
        wall = np.tile(small, (4, 4, 1))
        wall = np.clip(wall, 0.08, 0.95)
    else:
        wall = np.full((size, size, 3), [0.52, 0.26, 0.19], dtype=np.float32)

    cols, rows = 6, 8
    cw, rh = size / cols, size / rows
    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)
    u = (xx % cw) / cw
    v = (yy % rh) / rh
    ci = (xx // cw).astype(np.int32)
    ri = (yy // rh).astype(np.int32)

    in_win = (u > 0.24) & (u < 0.76) & (v > 0.22) & (v < 0.74)
    frame = ((u > 0.21) & (u < 0.79) & (v > 0.19) & (v < 0.76)) & (~in_win)
    cross = in_win & ((np.abs(u - 0.5) < 0.025) | (np.abs(v - 0.45) < 0.020))
    sill = (u > 0.18) & (u < 0.82) & (v >= 0.75) & (v < 0.83)
    lintel = (u > 0.19) & (u < 0.81) & (v > 0.13) & (v <= 0.19)

    tint = rng.uniform(0.75, 1.15, (rows, cols))[ri % rows, ci % cols]
    glass = np.stack([0.12 * tint, 0.18 * tint, 0.25 * tint], axis=-1)

    albedo = wall.copy()
    albedo = np.where(in_win[..., None], glass, albedo)
    albedo = np.where((frame | cross)[..., None], np.array([0.10, 0.11, 0.13]), albedo)
    albedo = np.where((sill | lintel)[..., None], np.array([0.74, 0.72, 0.68]), albedo)

    height = np.full((size, size), 0.75, dtype=np.float32)
    height = np.where(in_win, 0.18, height)
    height = np.where(frame | cross, 0.56, height)
    height = np.where(sill | lintel, 0.96, height)

    rough = np.full((size, size), 0.86, dtype=np.float32)
    rough = np.where(in_win, 0.10, rough)
    rough = np.where(frame | cross, 0.40, rough)
    metal = np.where(frame | cross, 0.60, np.where(in_win, 0.18, 0.0)).astype(np.float32)
    save_pbr_set("Facade_Brick", albedo, height, rough, metal, normal_strength=6.5)


def main():
    conc_bg = load_texture_rgb(find_ph_diffuse("concrete_floor_worn_001"))
    plaster_bg = load_texture_rgb(find_ph_diffuse("beige_wall_001"))
    brick_bg = load_texture_rgb(find_ph_diffuse("red_brick"))

    build_cbd_facade()
    build_office_facade(conc_bg)
    build_residential_facade(plaster_bg)
    build_brick_facade(brick_bg)
    print(f"[DONE] Facade PBR textures generated in {OUT_DIR}")


if __name__ == "__main__":
    main()
