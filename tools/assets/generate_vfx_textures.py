# -*- coding: utf-8 -*-
"""
用 numpy 生成 512x512 RGBA 真实湍流软边火焰与滚滚浓烟贴图（零 Custom HLSL 隐患！）
边缘严格衰减至 Alpha=0，确保在 UE 5.7 广告牌粒子上绝无任何方形硬边。
"""
import os
import struct
import zlib
import numpy as np

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
PROJECT_ROOT = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
OUT_DIR = os.path.join(PROJECT_ROOT, "Intermediate", "ExternalAssets", "Textures", "VFX")
os.makedirs(OUT_DIR, exist_ok=True)


def write_png_l(path, gray_u8):
    h, w = gray_u8.shape
    raw = b"".join(b"\x00" + gray_u8[y].tobytes() for y in range(h))

    def chunk(tag, data):
        return struct.pack("!I", len(data)) + tag + data + struct.pack("!I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    ihdr = struct.pack("!IIBBBBB", w, h, 8, 0, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def write_png_rgba(path, rgba_u8):
    h, w, _ = rgba_u8.shape
    raw = b"".join(b"\x00" + rgba_u8[y].tobytes() for y in range(h))

    def chunk(tag, data):
        return struct.pack("!I", len(data)) + tag + data + struct.pack("!I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    ihdr = struct.pack("!IIBBBBB", w, h, 8, 6, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def value_noise_2d(h, w, grid_n, rng):
    g = rng.random((grid_n + 1, grid_n + 1), dtype=np.float32)
    g[-1, :] = g[0, :]
    g[:, -1] = g[:, 0]
    yy = np.linspace(0, grid_n, h, endpoint=False, dtype=np.float32)
    xx = np.linspace(0, grid_n, w, endpoint=False, dtype=np.float32)
    iy = yy.astype(np.int32)
    ix = xx.astype(np.int32)
    fy = yy - iy
    fx = xx - ix
    # smoothstep
    sy = fy * fy * (3.0 - 2.0 * fy)
    sx = fx * fx * (3.0 - 2.0 * fx)
    v00 = g[iy[:, None], ix[None, :]]
    v10 = g[iy[:, None], ix[None, :] + 1]
    v01 = g[iy[:, None] + 1, ix[None, :]]
    v11 = g[iy[:, None] + 1, ix[None, :] + 1]
    top = v00 * (1.0 - sx[None, :]) + v10 * sx[None, :]
    bot = v01 * (1.0 - sx[None, :]) + v11 * sx[None, :]
    return top * (1.0 - sy[:, None]) + bot * sy[:, None]


def fbm(size, rng):
    n = np.zeros((size, size), dtype=np.float32)
    amp = 0.5
    tot = 0.0
    for gn in (4, 8, 16, 32, 64):
        n += value_noise_2d(size, size, gn, rng) * amp
        tot += amp
        amp *= 0.5
    return n / tot


def generate_fireball(size=512):
    rng = np.random.default_rng(707)
    noise = fbm(size, rng)
    noise2 = fbm(size, rng)
    # 高频脉络纹理，呈现翻滚撕裂的烈焰舌而不是光滑橙球
    noise_hi = value_noise_2d(size, size, 24, rng) * 0.55 + value_noise_2d(size, size, 48, rng) * 0.45
    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)
    nx = (xx / (size - 1)) * 2.0 - 1.0
    ny = (yy / (size - 1)) * 2.0 - 1.0
    dist = np.sqrt(nx * nx + (ny * 0.92) ** 2)
    warp = (noise - 0.5) * 0.58 + (noise2 - 0.5) * 0.28 + (noise_hi - 0.5) * 0.16
    r = np.clip(dist + warp * np.clip(dist, 0.18, 1.0), 0.0, 1.25)
    alpha = np.clip((0.90 - r) / 0.46, 0.0, 1.0)
    alpha = alpha * alpha * (3.0 - 2.0 * alpha)
    # 硬归零外环边界杜绝方框
    circle_kill = np.clip((0.97 - dist) / 0.16, 0.0, 1.0)
    alpha *= circle_kill
    # 内部火舌空洞对比，凸显炽烈翻涌层次
    flicker = np.clip(0.55 + 0.95 * (noise * 0.55 + noise_hi * 0.45 - 0.22), 0.28, 1.35)
    alpha_shaped = np.clip(alpha * np.clip(0.70 + 0.55 * noise_hi, 0.45, 1.0), 0.0, 1.0)

    # 黑体辐射色带：中心炽白黄 -> 亮橘黄 -> 烈火深红 -> 暗炭焦边
    temp = np.clip(alpha * flicker * 1.08, 0.0, 1.0)
    temp = np.power(temp, 1.15)
    cr = np.clip(temp * 2.15, 0.0, 1.0)
    cg = np.clip(np.power(np.clip((temp - 0.20) / 0.80, 0.0, 1.0), 1.55) * 1.12, 0.0, 1.0)
    cb = np.clip(np.power(np.clip((temp - 0.58) / 0.42, 0.0, 1.0), 2.1) * 0.85, 0.0, 1.0)

    rgba = np.stack([cr, cg, cb, alpha_shaped], axis=-1)
    out = os.path.join(OUT_DIR, "T_Vfx_Fireball.png")
    out_a = os.path.join(OUT_DIR, "T_Vfx_Fireball_A.png")
    write_png_rgba(out, np.clip(rgba * 255.0, 0, 255).astype(np.uint8))
    write_png_l(out_a, np.clip(alpha_shaped * 255.0, 0, 255).astype(np.uint8))
    print(f"[OK] {out} + {out_a}")


def generate_smoke_puff(size=512):
    rng = np.random.default_rng(808)
    noise = fbm(size, rng)
    noise2 = fbm(size, rng)
    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)
    nx = (xx / (size - 1)) * 2.0 - 1.0
    ny = (yy / (size - 1)) * 2.0 - 1.0
    dist = np.sqrt(nx * nx + ny * ny)
    warp = (noise - 0.5) * 0.52 + (noise2 - 0.5) * 0.28
    r = np.clip(dist + warp * 0.88, 0.0, 1.3)
    alpha = np.clip((0.92 - r) / 0.54, 0.0, 1.0)
    alpha = alpha * alpha * (3.0 - 2.0 * alpha)
    alpha *= np.clip((0.97 - dist) / 0.18, 0.0, 1.0)
    # 增强浓烟内部卷云明暗对比度 (0.18~0.88)，更具立体体积感
    billow = noise * 0.65 + noise2 * 0.35
    shade = np.clip(0.18 + 0.78 * np.power(billow, 1.2) * (1.0 - np.clip(ny * 0.42 + 0.18, 0.0, 0.62)), 0.18, 0.88)
    rgba = np.stack([shade, shade * 1.01, shade * 1.03, alpha], axis=-1)
    out = os.path.join(OUT_DIR, "T_Vfx_SmokePuff.png")
    out_a = os.path.join(OUT_DIR, "T_Vfx_SmokePuff_A.png")
    write_png_rgba(out, np.clip(rgba * 255.0, 0, 255).astype(np.uint8))
    write_png_l(out_a, np.clip(alpha * 255.0, 0, 255).astype(np.uint8))
    print(f"[OK] {out} + {out_a}")


if __name__ == "__main__":
    generate_fireball()
    generate_smoke_puff()
