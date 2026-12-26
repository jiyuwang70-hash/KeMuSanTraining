# -*- coding: utf-8 -*-
"""
科目三路考模拟（KeMuSanTraining）外源写实资产与 UE 5.7 官方模板资产拉取脚本

包含三部分：
1. 从本机 UE 5.7 官方模板拷贝最小必要资产（严格保持 manifest.json 相对路径，零断链）：
   - Content/Characters/Mannequins/ （SKM_Manny_Simple, SKM_Quinn_Simple, SK_Mannequin, Materials, Unarmed Idle/Walk 动画）
   - Content/Vehicles/SportsCar/ & OffroadCar/ （SM_SportsCar, SM_SportsCar_Glass, SM_Offroad_Body, Materials 等）
   - Content/ConceptCar/Car/ （SM_AutomotiveTP_Car, T_CarPaintFlakes_N, T_Smudges_R 等）
2. 从 Poly Haven 公开 CC0 API 下载 1K 摄影级 PBR 贴图与真实 3D 扫描自然/街景 GLTF 模型
   到 Intermediate/ExternalAssets/（带断点缓存，跳过已下载完整文件）
3. 从 GitHub 下载开源写实汽车 & 自行车成品 GLB 到 Intermediate/ExternalAssets/Vehicles/
   并输出资产来源与许可证清单 manifest.json 供 THIRD_PARTY_NOTICES.md 引用。
"""
import json
import os
import shutil
import sys
import urllib.parse
import requests

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
PROJECT_ROOT = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
EXT_DIR = os.path.join(PROJECT_ROOT, "Intermediate", "ExternalAssets")
TEX_DIR = os.path.join(EXT_DIR, "Textures", "PolyHaven")
MOD_DIR = os.path.join(EXT_DIR, "Models")
VEH_DIR = os.path.join(EXT_DIR, "Vehicles")
CONTENT_DIR = os.path.join(PROJECT_ROOT, "Content")

UE_TEMPLATE_ROOT = r"D:\UE_5.7\Templates\TemplateResources"
UA = {"User-Agent": "KeMuSanTraining-AssetBuilder/1.0"}

SESSION = requests.Session()
SESSION.headers.update(UA)


def download_file(url, dest_path, timeout=60, min_bytes=256):
    if os.path.isfile(dest_path) and os.path.getsize(dest_path) >= min_bytes:
        print(f"[SKIP] {os.path.relpath(dest_path, PROJECT_ROOT)} ({os.path.getsize(dest_path)} bytes)")
        return True
    os.makedirs(os.path.dirname(dest_path), exist_ok=True)
    tmp_path = dest_path + ".part"
    try:
        with SESSION.get(url, stream=True, timeout=timeout) as r:
            if r.status_code != 200:
                print(f"[FAIL] HTTP {r.status_code} for {url}")
                return False
            with open(tmp_path, "wb") as f:
                for chunk in r.iter_content(chunk_size=65536):
                    if chunk:
                        f.write(chunk)
        sz = os.path.getsize(tmp_path)
        if sz < min_bytes:
            os.remove(tmp_path)
            print(f"[FAIL] Too small ({sz}B): {url}")
            return False
        os.replace(tmp_path, dest_path)
        print(f"[OK]   {os.path.relpath(dest_path, PROJECT_ROOT)} ({sz/1024:.1f} KB)")
        return True
    except Exception as e:
        if os.path.isfile(tmp_path):
            try:
                os.remove(tmp_path)
            except OSError:
                pass
        print(f"[ERR]  {url}: {e}")
        return False


def fetch_json(url, timeout=25):
    r = SESSION.get(url, timeout=timeout)
    r.raise_for_status()
    return r.json()


def pick_format(res_dict, preferred=("jpg", "png")):
    for ext in preferred:
        if ext in res_dict and "url" in res_dict[ext]:
            return ext, res_dict[ext]
    return None, None


def fetch_polyhaven_textures():
    tex_ids = [
        "asphalt_02",
        "concrete_floor_worn_001",
        "hexagonal_concrete_paving",
        "leafy_grass",
        "rocky_terrain_02",
        "snow_02",
        "red_brick",
        "beige_wall_001",
        "bark_brown_02",
    ]
    results = {}
    print("\n=== 1. 下载 Poly Haven CC0 1K 摄影级 PBR 贴图 ===")
    for tid in tex_ids:
        try:
            files = fetch_json(f"https://api.polyhaven.com/files/{tid}")
        except Exception as e:
            print(f"[ERR]  PolyHaven files/{tid}: {e}")
            continue
        tdir = os.path.join(TEX_DIR, tid)
        os.makedirs(tdir, exist_ok=True)
        got = {}
        for channel, out_tag in [("Diffuse", "D"), ("nor_dx", "N"), ("Rough", "R")]:
            ch = files.get(channel, {}).get("1k", {})
            ext, info = pick_format(ch, ("jpg", "png"))
            if not info:
                continue
            dest = os.path.join(tdir, f"T_{tid}_{out_tag}.{ext}")
            if download_file(info["url"], dest):
                got[out_tag] = dest
        results[tid] = got
    return results


def download_gltf_bundle(model_id, gltf_info, out_dir):
    os.makedirs(out_dir, exist_ok=True)
    main_url = gltf_info["url"]
    main_name = os.path.basename(urllib.parse.urlparse(main_url).path)
    main_path = os.path.join(out_dir, main_name)
    ok = download_file(main_url, main_path, timeout=90)
    includes = gltf_info.get("include", {}) or {}
    inc_ok = 0
    for rel_path, inc_info in includes.items():
        safe_rel = rel_path.replace("/", os.sep).replace("\\", os.sep)
        dest = os.path.join(out_dir, safe_rel)
        if download_file(inc_info["url"], dest, timeout=90):
            inc_ok += 1
    print(f"  -> GLTF bundle {model_id}: main={ok}, includes={inc_ok}/{len(includes)}")
    return main_path if ok else None


def fetch_polyhaven_models():
    model_ids = [
        "rock_moss_set_02",
        "street_lamp_01",
        "boulder_01",
    ]
    results = {}
    print("\n=== 2. 下载 Poly Haven CC0 真实 3D 扫描模型（1K GLTF，轻量游戏级） ===")
    for mid in model_ids:
        try:
            files = fetch_json(f"https://api.polyhaven.com/files/{mid}")
        except Exception as e:
            print(f"[ERR]  PolyHaven files/{mid}: {e}")
            continue
        gltf_1k = files.get("gltf", {}).get("1k", {}).get("gltf")
        if not gltf_1k:
            print(f"[WARN] No 1k gltf for {mid}")
            continue
        mdir = os.path.join(MOD_DIR, mid)
        main_path = download_gltf_bundle(mid, gltf_1k, mdir)
        if main_path:
            results[mid] = main_path
    return results


def fetch_github_vehicles():
    items = [
        (
            "sedan-mainstream.glb",
            "https://raw.githubusercontent.com/jiaxiantao/3d-car-viewing/main/public/models/market/sedan-mainstream.glb",
            "jiaxiantao/3d-car-viewing",
        ),
        (
            "suv-mainstream.glb",
            "https://raw.githubusercontent.com/jiaxiantao/3d-car-viewing/main/public/models/market/suv-mainstream.glb",
            "jiaxiantao/3d-car-viewing",
        ),
        (
            "offroad-mainstream.glb",
            "https://raw.githubusercontent.com/jiaxiantao/3d-car-viewing/main/public/models/market/offroad-mainstream.glb",
            "jiaxiantao/3d-car-viewing",
        ),
        (
            "CarConcept.glb",
            "https://raw.githubusercontent.com/KhronosGroup/glTF-Sample-Assets/main/Models/CarConcept/glTF-Binary/CarConcept.glb",
            "KhronosGroup/glTF-Sample-Assets (CC-BY 4.0)",
        ),
        (
            "CarbonFrameBike.glb",
            "https://raw.githubusercontent.com/mrdoob/three.js/dev/examples/models/gltf/CarbonFrameBike.glb",
            "mrdoob/three.js (MIT)",
        ),
    ]
    results = {}
    print("\n=== 3. 下载 GitHub 开源写实汽车 & 自行车成品 GLB ===")
    for fname, url, src in items:
        dest = os.path.join(VEH_DIR, fname)
        if download_file(url, dest, timeout=180, min_bytes=10000):
            results[fname] = {"path": dest, "source": src, "url": url}
    return results


def copy_tree_subset(src_root, dst_root, rel_items):
    copied = 0
    for rel in rel_items:
        src = os.path.join(src_root, rel)
        dst = os.path.join(dst_root, rel)
        if os.path.isdir(src):
            for dirpath, _, filenames in os.walk(src):
                for fn in filenames:
                    s = os.path.join(dirpath, fn)
                    r = os.path.relpath(s, src_root)
                    d = os.path.join(dst_root, r)
                    os.makedirs(os.path.dirname(d), exist_ok=True)
                    if not os.path.isfile(d) or os.path.getsize(d) != os.path.getsize(s):
                        shutil.copy2(s, d)
                        copied += 1
        elif os.path.isfile(src):
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            if not os.path.isfile(dst) or os.path.getsize(dst) != os.path.getsize(src):
                shutil.copy2(src, dst)
                copied += 1
        else:
            print(f"[WARN] UE template missing: {src}")
    return copied


def copy_ue_official_templates():
    print("\n=== 4. 从本机 UE 5.7 官方模板拷贝最小必要子集 ===")
    # 1) High/Characters -> Content/Characters/ (manifest DestinationFilesFolder = "Characters")
    char_src = os.path.join(UE_TEMPLATE_ROOT, "High", "Characters", "Content")
    char_dst = os.path.join(CONTENT_DIR, "Characters")
    c1 = copy_tree_subset(
        char_src,
        char_dst,
        [
            os.path.join("Mannequins", "Meshes"),
            os.path.join("Mannequins", "Materials"),
            os.path.join("Mannequins", "Textures"),
            os.path.join("Mannequins", "Anims", "Unarmed", "MM_Idle.uasset"),
            os.path.join("Mannequins", "Anims", "Unarmed", "Walk", "MF_Unarmed_Walk_Fwd.uasset"),
            os.path.join("Mannequins", "Rigs", "PA_Mannequin.uasset"),
        ],
    )
    print(f"  [OK] Characters/Mannequins copied={c1} files")

    # 2) Standard/Mannequin 轻量备选 (manifest DestinationFilesFolder = "Mannequin")
    m_src = os.path.join(UE_TEMPLATE_ROOT, "Standard", "Mannequin", "Content")
    m_dst = os.path.join(CONTENT_DIR, "Mannequin")
    c2 = copy_tree_subset(
        m_src,
        m_dst,
        [
            os.path.join("Character"),
            os.path.join("Animations", "ThirdPersonIdle.uasset"),
            os.path.join("Animations", "ThirdPersonWalk.uasset"),
        ],
    )
    print(f"  [OK] Mannequin (backup) copied={c2} files")

    # 3) Standard/Vehicles -> Content/Vehicles/ (manifest DestinationFilesFolder = "Vehicles")
    veh_src = os.path.join(UE_TEMPLATE_ROOT, "Standard", "Vehicles", "Content")
    veh_dst = os.path.join(CONTENT_DIR, "Vehicles")
    c3 = copy_tree_subset(
        veh_src,
        veh_dst,
        [
            os.path.join("SportsCar", "SM_SportsCar.uasset"),
            os.path.join("SportsCar", "SM_SportsCar_Glass.uasset"),
            os.path.join("SportsCar", "SM_SportsCar.FBX"),
            os.path.join("SportsCar", "SM_SportsCar_Glass.FBX"),
            os.path.join("SportsCar", "Materials"),
            os.path.join("OffroadCar", "SM_Offroad_Body.uasset"),
            os.path.join("OffroadCar", "SM_Offroad_Tire.uasset"),
            os.path.join("OffroadCar", "Materials"),
        ],
    )
    print(f"  [OK] Vehicles (SportsCar/OffroadCar) copied={c3} files")

    # 4) Standard/ConceptCar -> Content/ConceptCar/ (manifest DestinationFilesFolder = "ConceptCar")
    cc_src = os.path.join(UE_TEMPLATE_ROOT, "Standard", "ConceptCar", "Content")
    cc_dst = os.path.join(CONTENT_DIR, "ConceptCar")
    c4 = copy_tree_subset(cc_src, cc_dst, ["Car"])
    print(f"  [OK] ConceptCar/Car copied={c4} files")

    return {"characters_files": c1, "mannequin_backup_files": c2, "vehicles_files": c3, "conceptcar_files": c4}


def main():
    os.makedirs(EXT_DIR, exist_ok=True)
    # 提前探查 jiaxiantao/3d-car-viewing 仓库许可
    repo_licenses = {}
    for repo in ["jiaxiantao/3d-car-viewing", "KhronosGroup/glTF-Sample-Assets", "mrdoob/three.js"]:
        try:
            info = fetch_json(f"https://api.github.com/repos/{repo}", timeout=15)
            repo_licenses[repo] = (info.get("license") or {}).get("spdx_id")
            print(f"[INFO] GitHub repo {repo}: license={repo_licenses[repo]}")
        except Exception as e:
            print(f"[WARN] GitHub license lookup {repo}: {e}")

    manifest = {
        "repo_licenses": repo_licenses,
        "polyhaven_textures": fetch_polyhaven_textures(),
        "polyhaven_models": fetch_polyhaven_models(),
        "github_vehicles": fetch_github_vehicles(),
        "ue_templates": copy_ue_official_templates(),
    }
    manifest_path = os.path.join(EXT_DIR, "manifest.json")
    with open(manifest_path, "w", encoding="utf-8") as f:
        json.dump(manifest, f, indent=2, ensure_ascii=False)
    print(f"\n=== 全部拉取完成，清单已写入 {manifest_path} ===")


if __name__ == "__main__":
    main()
