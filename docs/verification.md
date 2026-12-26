# KeMuSanTraining 最终构建与实机验收报告（2026-12-25）

本页汇总完成 **车载假人 & 车外行人多通道生物力学传感器伤情仿真系统（`I` 键三态切换：关 / 紧凑遥测 / 三栏法医详单）** 以及既有 **初始零瑕疵修复（延迟形变切换、`SM_ExamCar_Body` 源网格修复与亮黑运动套件分离、座舱骨架隔离、猛士机盖封口）、全驾照 7 车型阵营、3D 实时后视镜与 5 套灯光操控机构、驾校看点、趣味元素、动态天气与冷启动爆炸 VFX** 后的最终构建实测证据。原始日志、CSV 与隔离测试存档保留在 `Saved/` 目录。

---

## 1. 本轮新增与构建信息

- **引擎与工具链**：Unreal Engine 5.7 / Visual Studio 2022 (14.44.35228) / Blender 5.3.1
- **配置**：`KeMuSanTrainingEditor Win64 Development`
- **构建结果**：`Result: Succeeded`（6.06s 增量编译），**0 Errors, 0 Warnings**（含 UHT `-WarningsAsErrors` 0 错误）
- **新增假人传感器模块**：
  1. [DummyInjurySensorComponent.h](file:///C:/Users/honor/Projects/KeMuSanTraining/Source/KeMuSanTraining/Vehicle/DummyInjurySensorComponent.h) / [DummyInjurySensorComponent.cpp](file:///C:/Users/honor/Projects/KeMuSanTraining/Source/KeMuSanTraining/Vehicle/DummyInjurySensorComponent.cpp)：6 通道车内假人生物力学建模（头部 `HIC15/g`、颈部 `Nij`、胸部压溃 `mm`、骨盆 `kN`、左/右股骨 `kN`、胫骨/脊柱 `TI`），响应未系安全带急刹、重刹、侧滑、侧翻顶压、垂向重落地与真实撞车，并计算系安全带/未系安全带假设 `HIC15` 降幅对比及低杠轿车 vs 平头大车 4 通道行人伤情。
  2. [KeMuSanPawn.h/.cpp](file:///C:/Users/honor/Projects/KeMuSanTraining/Source/KeMuSanTraining/Vehicle/KeMuSanPawn.cpp)：挂载经典黄黑坐姿 Hybrid III 假人（`DriverDummyRoot`，全部 `NoCollision` + `NonDeformable`）、6 枚 AIS 脉冲发光传感节点与动态斜跨安全带 `DummySeatbeltStrap`；7 车型自适应眼位对齐零穿顶，第一人称彻底隐藏；`Tick` 驱动惯性甩动角（未系带放大 2.6×）；`OnVehicleHit` 加 `0.55s` 切车微擦宽限期（仅对 `ΔV < 1.8 m/s` 生效）；`ResetVehicle` 调用 `ResetAll()`。
  3. [TrafficActors.h/.cpp](file:///C:/Users/honor/Projects/KeMuSanTraining/Source/KeMuSanTraining/World/TrafficActors.cpp) & [ExamController.cpp](file:///C:/Users/honor/Projects/KeMuSanTraining/Source/KeMuSanTraining/Exam/ExamController.cpp)：`APedestrian` 绑定 5 枚发光传感球至真实骨骼插槽（`head` / `spine_03` / `pelvis` / `calf_l` / `calf_r`），碰撞触发倒地反应与红闪。
  4. [KeMuSanHUD.h/.cpp](file:///C:/Users/honor/Projects/KeMuSanTraining/Source/KeMuSanTraining/UI/KeMuSanHUD.cpp)：`I` 键三态全中文 HUD（模式 0 严重撞击告警条 / 模式 1 左侧紧凑遥测卡 + 右侧行人伤情横幅 / 模式 2 三栏法医详单：2D 矢量热力轮廓、安全带对比、6 通道进度条与医学评估、80 帧实时 `G-Force` 波形、事件日志与行人子卡），并在 `DrawKeyHelp` 与 `DrawResultPanel` 同步显示。
  5. 独立验收脚本：[run_dummy_injury_test.ps1](file:///C:/Users/honor/Projects/KeMuSanTraining/scripts/run_dummy_injury_test.ps1)。
- **最终 DLL SHA-256**：`84975BC709F60202D7C5FB19884F7CAEF550844AE83A6284B3CCC4E3873E91B1`（`1,657,856` bytes，`2026-12-25 18:20:30`，全部 12/12 套件及 FPS 基准同一 DLL）

---

## 2. 同一 DLL 全套 12 项自动化验收结果

所有套件均在同一份最终 DLL 上**串行单进程**执行通过：

| # | 验收套件 | 关键实测指标 | 结果 |
| :---: | :--- | :--- | :---: |
| 1 | `scripts/run_dummy_injury_test.ps1` | `I` 键三态 `0->1->2` PASS；未系带急刹 `nij=0.54 peak_long_g=1.14 events=1`；同 1 挡撞墙系安全带基准 `hic=247.7 chest=21.0mm ais=2`（`ΔV=6.77 m/s`，假设未系带 `hypo_hic=904.0`）；`F1` 重开全归零 `max_ais=0 peak_g=0.139`；未系安全带同条件撞墙 **`unb_hic=831.7 chest=49.3mm unb_ais=4`**（`ΔV=6.50 m/s`，假设系带 `hypo_hic=227.9`）；骨骼行人撞击 `nodes=1 hic=1516.2 ti=2.09 ais=5 survival=67.2%`；A1 大客假人端坐与第一人称隐藏 `cockpit=1 dummy_vis=0`（目录：`Saved/Automation/DummyInjury-b8da6ae28d6e4d71bdcab307b35d3e79`） | **PASS** |
| 2 | `scripts/run_showcase_capture.ps1` | 7 张 1280×720 展示图（`ScreenShot00410..00416.png`；日志：`Saved/Logs/showcase-capture-20261225-182158-331dbe2e84b148ada5cb973373cd1c1b.log`） | **PASS** |
| 3 | `scripts/run_cockpit_models_test.ps1` | `U` 键 7 车型完整循环 PASS；大众 `PL=1(420,310) PR=1(1255,310) ML=1(70,408) MI=1(992,210)`；起亚视角差 `proj_diff=8.3px`；爱丽舍远光回拉 `-14.0°`；B2 重卡 `wheels=6 eye_z=238.0 rocker=1 air=0.80`；A1 大客 `PL=1 PR=1` + 真实 `W` 行驶 **`12.04m / 25.0km/h`** + `S` 刹停 **`0.18km/h / overturned=0`**；猛士 `wheels=4 panel=1 blackout=1`；6×6 军卡 `wheels=6 panel=1 air=0.80`（目录：`Saved/Automation/CockpitModels-21b6d27812404a779197ae1a0e65d811`） | **PASS** |
| 4 | `scripts/run_input_chain_test.ps1` | 全链路 30 步原生按键、驾驶 `14.8m` / 刹停 `-0.00km/h`、真实撞击凹陷 `dent_cm=44.293`（`vertices=15295 wheel_rad=35.691`）、`F1` 修复归零 `dent_cm=0.000`、独立 `manual`/`auto` 启动全 PASS（日志：`Saved/Logs/input-chain-journey-20261225-182302-b8b4b4a5b54b4244a0c8b8b80bbbb74a.log`） | **PASS** |
| 5 | `scripts/run_vehicle_physics_test.ps1` | 重卡翻覆 `case=7 min_up=-1.000 max_roll_deg=180.00`、车顶接触 `count=22 dent_cm=36.056 lowest_z_cm=-0.002`、玩家撞击 `dent_cm=29.853 vertices=20467`（目录：`Saved/Automation/Physics-9544100bdbbb4c82b6790393909f0309`） | **PASS** |
| 6 | `scripts/run_route_geometry_test.ps1` | 连续 `1151.681m` 路线几何、掉头与实体碰撞 `failures=0`（目录：`Saved/Automation/Route-80ddcc09456d4159b593e8e63ab887ca`） | **PASS** |
| 7 | `scripts/run_traffic_regression.ps1` | `empty`（4 图）、`crosswalk_yield`（13 图）、`follow_and_meet`（7 图）、`full_mix`（8 图）全 PASS | **PASS** |
| 8 | `scripts/run_archive_and_analysis_test.ps1` | 双进程隔离测试槽持久化与 `F3` 交互全 PASS（报告：`Saved/Automation/ArchiveAnalysis/20261225-182833-a5dc542b509b42b991a8f6738d9eb976/verification.json`） | **PASS** |
| 9 | `scripts/run_world_weather_vfx_test.ps1` | 冷启动首次爆炸完整渲染（`explosions=1 debris=28`），桥面支撑 `z_cm=6.0`，4 天气抓地力递减 `1.00 > 0.88 > 0.72 > 0.45`（目录：`Saved/Automation/WorldWeatherVfx-a4ed9d22c17740d4aaec99d5a5333971`） | **PASS** |
| 10 | `scripts/run_fun_elements_test.ps1` | 昼夜 5 档切换、`C` 换漆、`P` 电台、`G` 老教练弹幕（`count=7`）、夜间大灯 `16500.0 lm`、活态地标运行（`ferris_deg=35.2 cruise_m=59.9 balloon_s=4.40`）、电子眼抓拍（`count=1`）、练习涡轮可用与模考禁用全 PASS（目录：`Saved/Automation/FunElements-10166c5dcc7c4c0796c71bd0fea21614`） | **PASS** |
| 11 | `scripts/run_sight_points_test.ps1` | 正式 `PlayerInput` 注入 `X` 键三态切换 PASS；靠边位投影误差 **`err_px=0.00`**；东段居中位误差 **`err_px=0.00`**；雨天雨刮摆动 **`range_deg=54.7°`**（目录：`Saved/Automation/SightPoints-32fecc0fcbc94cc5a3ae93aaa1a7a59e`） | **PASS** |
| 12 | `scripts/run_fps_benchmark.ps1` | 见下节真实墙钟 CSV 基准 | **PASS** |

---

## 3. 预热后真实墙钟 CSV 帧率基准

- **测量条件**：`1280×720`、Lit 光照、`full_mix`（种子 `20260823`）、HISM 实例化、立体体积云、活态摩天轮/游轮/热气球/电子眼/跳台、3D 座舱/3 面动态后视镜轮询、3D 坐姿假人及 6 枚传感节点、**无自动截图**。
- **原始 CSV**：`Saved/Profiling/CSV/KeMuSanFps_f5717c5398c34868bfe49d3e41878732.csv`
- **结果 JSON**：`Saved/Automation/FpsBenchmark-f5717c5398c34868bfe49d3e41878732/fps_result.json`
- **实测数据**：
  - 丢弃初帧后预热时长：**20.023 秒**
  - 有效采样帧数 / 墙钟时长：**1603 帧 / 39.926 秒**
  - 平均帧率：**40.149 FPS**
  - 平均帧时：**24.907 ms**
  - `p50` 帧时：**25.536 ms**
  - `p95` 帧时：**29.322 ms**

> 注：以上数据仅代表该采样窗口与配置下的实测结果，不包含整段人工路考、大车/军车行驶或极端天气叠加夜景压测下的最低帧率保证。

---

## 4. 关键视觉验证画面（44 张最新同一 DLL 截图已同步至 `docs/screenshots/`）

- **假人 & 行人生物力学传感器伤情仿真（本轮新增，经 `read_file(high)` 核验）**：
  [未系带急刹紧凑卡](screenshots/42_injury_unbelted_brake.png)、[未系带撞墙三栏法医详单](screenshots/43_injury_unbelted_crash_panel.png)、[骨骼行人 5 传感球高亮与行人报告](screenshots/44_injury_pedestrian_hit.png)、[A1 大客驾驶座假人](screenshots/45_injury_a1_bus_dummy.png)
- **默认轿车车尾零瑕疵、7 车型阵营与核心场景**：见 `docs/screenshots/01_*.png` ～ `41_*.png`（注：`11_continuous_uturn.png` 为早期路线回归保留的静态图，`README.md` 未引用）。

---

## 5. 已知边界与诚实说明

- **简化教学模型声明**：假人及行人生物力学传感器伤情数值、AIS 定级与生存率估算基于简化 C-NCAP / Euro-NCAP / Hybrid III 工程公式，**仅用于安全驾驶教学演示，不构成医疗诊断、法医鉴定或真实车辆碰撞认证**。
- `3D` 商用车四联翘板面板在极低角度下最右侧一格会在弹出式 HUD 矢量图解卡片显示期间短暂被边缘遮挡（卡片 3.8 秒自动消退后完整可见）；3D 左侧车外后视镜在轿车母模下以顶部无遮挡三面光学后视镜 HUD 与 3D 中央镜为准。
- 提示音、电台、涡轮哨音、快门声、重型气笛与引擎/雨风/爆炸声均为纯程序化 44.1kHz PCM 实时合成，未集成外部真人中文 TTS 或 MP3 音乐。
- 自动化套件仅验证各项单元与场景断言，不代表人工完整跑完 14 项全流程路考。