# 科目三路考模拟（KeMuSan Road Test Simulator）

![8.6平方公里大世界与双塔斜拉跨江大桥](docs/screenshots/16_world_bridge_panorama.png)

基于 **Unreal Engine 5.7** 与 **Blender 5.3** 全面重构并升级写实成品资产的科目三（道路驾驶技能考试）模拟训练系统。项目在保留原约 1.15 公里（1151.681 米）核心城市考道、14 项训练评判状态机与正式/隔离存档契约的基础上，完成了 **7 模块代码架构拆分、动力总成与 Pacejka 联合滑移轮胎物理、写实成品 3D 车辆与 Poly Haven 摄影级 PBR 贴图、UE 5.7 官方 3A 骨骼动捕行人、真实 Alpha 镂空枝叶树木与立体体积云天空、44.1kHz 8 轨无锁并发音频、动态多天气环境（晴/雨/雪/浓雾黄昏）、碰撞碎裂与湍流烈焰爆炸特效、以及 8.6 km² 立体起伏地形与双塔斜拉跨江大桥扩展大世界**。

> 本系统为教学模拟练习项目，采用 100 分制自定义评判规则（90 分及格），不宣称任何公安部合规认证。第三方开源模型、CC0 贴图、引擎官方模板与理论致谢见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)，最新完整构建与实机验收报告见 [docs/verification.md](docs/verification.md)。

---

## 核心特性与写实升级亮点

### 0.1 车载假人 & 车外行人多通道生物力学传感器伤情仿真（`I` 键三态切换）
- **坐姿 Hybrid III 撞击假人 & 骨骼行人传感节点**：
  - 车内搭载黄黑经典涂装坐姿假人（`DriverDummyRoot`，仅第三人称/外部视角可见，第一人称自动隐藏零遮挡），配 6 枚发光传感节点（头/颈/胸/骨盆/左股骨/右股骨）与随 `bSeatbelt` 显隐的红色斜跨肩带；7 款车型自动对齐主驾眼位不穿顶，并随车体加速度实时俯仰/侧倾（**未系安全带惯性甩动放大 2.6 倍**）。
  - 车外 UE5 骨骼行人（`APedestrian`）绑定 5 枚传感球至真实骨骼插槽（`head` / `spine_03` / `pelvis` / `calf_l` / `calf_r`），开启 `I` 键或碰撞时高亮并触发倒地姿态反应；低杠轿车（先撞小腿后抛起撞头）与平头大车（直撞胸腹与头部）呈差异化伤情与生存率估算。
- **操作失误与真实碰撞 6 通道传感结算（`DummyInjurySensorComponent`）**：实时响应**未系安全带急刹、重刹安全带勒压、剧烈侧滑、车辆侧翻顶压、垂向重落地与真实碰撞**，输出头部 `HIC15 / g`、颈部 `Nij`、胸部压溃 `mm`、骨盆 `kN`、左/右偏置股骨 `kN`、胫骨/脊柱 `TI` 及 `AIS 0~5` 定级。同速撞击下系安全带（`85ms` 缓冲）与未系安全带（`20ms` 二次硬碰）`HIC15` 差距约 3.4~3.9 倍，面板自动显示“若系安全带/对比未系，HIC 可降低 XX%”。
- **三态全中文遥测面板（`I` 键：`0=关闭 / 1=紧凑遥测 / 2=三栏法医详单`）**：含 2D 矢量假人解剖热力图、6 通道进度条与医学评估、80 帧实时 `G-Force` 示波曲线、安全带对比卡、最近事件日志及车外行人伤情子卡。
  > 声明：本模块基于简化 C-NCAP / Hybrid III 生物力学模型作安全教学演示，不构成医疗诊断或真实碰撞认证。

### 0. 全驾照 7 车型阵营（C1/C2 · B2 大货 · A1 大客 · 军照）与灯光操控机构（`U` 键切换）
- **可见 A 柱、顶梁、门窗沿与 3D 实时后视镜 (`AKeMuSanPawn` + `M_KeMuSan_MirrorGlass`)**：第一人称下真实可见左右斜 A 柱、顶棚横梁、遮阳板、转向柱罩以及绑有实时 RenderTarget 的 **3D 实体后视镜**（大客车/重卡/军车高大外伸立式镜清晰反射修长车身侧面与后方车流）；
- **7 款驾照车型档案（`U` 键循环切换：`VehicleModelCatalog.h`）**：
  - **[C1/C2] 一汽-大众 捷达/宝来（德系）**：长直宽厚机盖、齐线基准距 `4.6m`、**仪表台左下方独立 3D 圆形灯光旋钮**（拔出开雾灯）+ 左拨杆；
  - **[C1/C2] 东风悦达起亚 福瑞迪/K2（韩系）**：短前倾机盖、低靠前开阔视野、齐线基准距 `3.9m`、**无仪表台旋钮**、左拨杆双旋环一体式；
  - **[C1/C2] 东风雪铁龙 爱丽舍（法系）**：高坐姿俯瞰短机盖、齐线基准距 `3.7m`、左拨杆双旋环且**不可前推**（轻拉 2 下闪灯，重拉过档切远近光常亮）；
  - **[B2大货] 解放/重汽 三轴重型货车**：`SM_HeavyTruck_Cab` + `SM_HeavyTruck_Cargo` + **6 轮后双桥驱动**、高座舱（眼位 `2.38m`）、柴油低转高扭（`920 Nm` / 红线 `2300 RPM`）、`9500 kg`、气刹气压仿真（`0.80 MPa`）、**3D 四联大号翘板总开关 + 组合大拨杆**；
  - **[A1大客] 宇通/金龙 大型客车**：Blender 5.3 新建 **`SM_ExamBus_Body`（前风挡与主驾左右窗真镂空）**、全景平头（眼位 `2.18m`，齐线距 `2.2m`）、柴油 `1050 Nm` / `11000 kg`、气刹气压表（`0.80 MPa`）、**兔耳双立镜 + 3D 四联大号翘板开关**；
  - **[军照] 东风猛士 军用战术指挥车**：哑光军绿硬派越野车身 + 防撞牛栏/通信长鞭天线/红色警示顶灯、`4×4` 全轮驱动、`3200 kg`、**3D 军用金属防误触拨片盒（带红护盖）+ 示廓档防空微光管制灯（暗绿低可见光束）**；
  - **[军照] 陕汽/解放 6×6 军用战术卡车**：哑光军绿驾驶室 + 新建 **`SM_Military_Truck_Cargo`（弧顶帆布篷布 + 6 道撑杆肋条 + 侧挂油桶）**、**`6×6` 全轮驱动**、`10500 kg`、气刹 + 军用防空拨片盒；
- **可逆底盘、柴油气笛音频与 5 套灯光操控图解**：保持 `RideHeightCm = 85cm` 恒定实现 7 车型双向无缝切换零跳车穿地；大车/军车自动切换浑厚柴油声纹与双音重型气笛（`185+232 Hz`）；`DrawLightControlSchematic` 与 3D 开关实时联动呈现德系旋钮 / 韩系双旋环 / 法系回拉 / 商用四联翘板 / 军用防空拨片 5 种控制机构。

### 1. 驾校实战看点辅助系统（`X` 键三态切换）与雨天实体双雨刮器
- **3D 实体双雨刮器与风挡贴标 (`KeMuSanPawn`)**：在 BMW M2 前风挡下沿加装仿真双雨刮器（**雨天自动以 `~54.7°` 幅度往复刮水摆动**）与左/中/右三枚实体固定小圆贴标；
- **实时 3D 透视投影“驾校黄金四看点” (`X` 键：`0=关闭 / 1=经典标点 / 2=标点+口诀详解`)**：使用 `ProjectWorldLocationToScreen` 实时投影地面真实几何基准点（随当前车型半宽与车头长度动态计算，自动化校验偏差 **`0.00 px`**）：
  - **红/绿 `30cm靠边点`**：默认大众车前 `12m` 右偏 `1.18m`（`EffectiveHalfWidthM + 0.20m`），边距落入 `0~30cm` 自动变绿并标注 `30cm到位(XXcm)`；
  - **翠绿 `居中右线点`**：默认大众车前 `14m` 右偏 `2.50m`，5m 单车道正中时严丝合缝压住右白实线；
  - **琥珀黄 `左轮安全点`**：默认大众车前 `10m` 左偏 `1.08m`，确保左轮不压中央黄虚线；
  - **冰蓝 `停止线齐沿基准`**：随车型切换（大众 `4.6m` / 起亚 `3.9m` / 爱丽舍 `3.7m`）；
- **后视镜看点辅助线与分考点口诀卡**：左后视镜叠加黄色 `1/4车身` 竖虚线，右后视镜叠加 `30cm线` 竖虚线与实时 `距线XXcm` 读数；模式 `2` 下在仪表盘与小地图之间动态切换分车型/分考点实战口诀（默认关闭以保持考试纯粹与原基线截图一致）。

### 1. 新增趣味互动与活态大世界（`AFunWorldManager`）
- **昼夜时段与霓虹夜景（按 `F5` 循环切换）**：午后暖阳（默认）→ 鎏金日落 → **霓虹深夜** → 上午晴空 → 动态昼夜流转，可与 `F4` 四天气自由正交组合；夜晚自动点亮跨江大桥青/粉/金霓虹轮廓灯带与护栏流光灯珠；教练车配备真实 `USpotLightComponent` 远/近光前照灯（`L` / `J`）与尾灯地面红光；
- **活态江城地标群**：东岸 **52m 观景摩天轮（“江城之眼”）**（16 个反旋水平彩色轿厢 + 霓虹轮缘流光）、天空 **5 只彩色热气球编队**（起伏自转 + 夜间暖橙炉火）、大江 **2 艘双层观光游轮**（分航道往返零穿模大桥）、**2 处高空龙门架电子眼超速抓拍**（`> 62 km/h` 爆闪白光 + 快门声 + 纪念横幅，不乱扣既有考试分）、东岸 **特技飞跃跳台**（实心斜坡，播报真实滞空时间与飞跃距离）；
- **毒舌/幽默老教练吐槽弹幕（`G` 键开关）**：覆盖手刹踩油门、熄火、漂移、天黑不开灯、上大桥、连续鸣笛、换漆、电台与抓拍等十余条场景金句（居中置于中央后视镜下方，零遮挡；传统测试自动静默）；
- **原厂换漆（`C` 键） / 复古车载电台（`P` 键） / 隐藏氮气涡轮（`Left Shift`）**：6 色金属漆实时切换并同步车损变形网格；新增第 9/10 轨 44.1kHz 实时合成电台（FM 98.5 Lo-Fi 爵士 / FM 103.9 Synthwave / FM 88.8 八音盒）、涡轮哨音与快门咔嚓声；`Left Shift` 涡轮氮气弹射（FOV `75°→84°` + 双出电光蓝紫尾焰）**严格仅限自由练习模式，模拟考试自动禁用**。

### 1. 写实成品 3D 资产与摄影级 PBR 贴图（告别低模积木感）
- **4 款真实成品车型 + 碳纤维公路车**（经 Blender 5.3 清洗减面与 `+X` 对齐）：BMW M2 G87 2023（教练车与社会轿车，含微粒金属漆法线与透光玻璃）、Audi Q3（SUV）、Brabus G900 2020（越野/MPV）、Khronos CarConcept（双门轿跑）、`CarbonFrameBike`（碳纤维公路车）；
- **UE 5.7 官方 3A 骨骼动捕行人**：Manny / Quinn 交替加载，驱动 `MM_Idle` 与 `MF_Unarmed_Walk_Fwd` 骨骼步态并同步步频，**雨天自动撑开 16 瓣弧面雨伞**；
- **9 套 Poly Haven CC0 1K PBR 贴图 + 4 套现代建筑立面**：真实柏油沥青（雨天低粗糙度水洼镜面反光 + 积雪混合）、六边形石砖人行道、素白灰斜拉桥混凝土（`concrete_floor_worn_001` 提亮混合）、草地/岩壁/雪峰三层 World-Aligned 地形混合、红砖/米白住宅/石材办公/蓝银玻璃幕墙 CBD 立面；
- **真实 Alpha 镂空树木、扫描道具与立体体积云**：独立 8-bit 灰度 `_A` 贴图驱动 `BLEND_Masked` + `MSM_TwoSidedFoliage` 双面透光枝叶与斑驳树影（阔叶树 A/B、山地松柏）；Poly Haven `street_lamp_01` 欧式路灯与 `boulder_01`/`rock_moss_set_02` 苔藓山石；接入 `UVolumetricCloudComponent` 立体体积云与双层反向滚动 `water_n` 江水波纹。

### 2. 7 模块工程架构与零警告编译
- 重组 `Source/KeMuSanTraining/` 为 `Core/`、`Vehicle/`、`Exam/`、`World/`、`UI/`、`Audio/`、`Testing/` 七个独立模块；
- 自动化测试驱动全面剥离至 `Testing/KeMuSanAutomationTests.*`，改用 UE 5.7 `FInputKeyEventArgs::CreateSimulated`，彻底消除旧 `InputKey` `C4996` 与 UHT 弃用提示（**0 Errors, 0 Warnings**）。

### 3. 动力总成、Pacejka 轮胎物理与 IDM 交通跟驰
- **动力总成 (`VehiclePowertrain`)**：1.6L 自然吸气 32 点扭矩查表、飞轮转动惯量、摩擦与泵气损失（发动机制动）、怠速调速器、红线断油、5MT 手动/带迟滞自动挡、智能半联动离合、风阻与简化 ABS；
- **轮胎与悬挂 (`VehicleTireModel` / `VehicleDynamicsComponent`)**：参考 Bullet3 `btRaycastVehicle` 与 KinetiForge 思路，采用载荷敏感摩擦、Pacejka '96 魔术公式联合滑移摩擦椭圆、阿克曼转向、轿车防倾杆及高重心重卡翻覆动力学；
- **多车种交通流 (`TrafficActors`)**：接入 IDM（Intelligent Driver Model）平滑跟驰，覆盖写实轿车/SUV/越野车/轿跑、三轴重型厢式货车、碳纤维自行车与骨骼动捕行人。

### 4. 动态多天气环境（按 `F4` 循环切换）
- 支持 **晴天 / 雨天 / 雪天 / 浓雾黄昏** 四种模式（亦支持命令行参数 `-weather=sunny|rainy|snowy|foggy`）；
- 实时联动日光色温/俯仰角、天光重捕捉、高度雾浓度、后期曝光、全城建筑/地形 `SnowTint` 覆雪、沥青 `Wetness` 湿滑水洼反光与 `SnowAmount` 积雪；
- 环绕相机 `HISM` 粒子池（1500 滴半透明羽化斜降雨丝 / 950 片柔和雪花）、座舱雨天水痕、44.1kHz 第 7 音轨雨风环境音，并实时缩放轮胎抓地力（晴 100% / 雾 88% / 雨 72% / 雪 45%）。

### 5. 真曲面撞击凹陷、碎裂残片与湍流烈焰爆炸特效
- **真曲面凹陷 (`VehicleDamageComponent`)**：基于 `AllowCPUAccess` 读取静态网格真实顶点，重算面积加权法线与绕序校准；
- **物理碎裂与冷启动预热爆炸 VFX (`VehicleVfxComponent`)**：采用 `USTRUCT` / `UPROPERTY` GC 安全管理与 `ARoadBuilder` 地下极小预热片（杜绝冷启动首次爆炸因异步 Shader 编译而隐身）；独立灰度 Alpha 驱动软边湍流烈焰火球、低空冲击火浪、立体滚滚黑烟柱、24 颗飞溅火星、28 块物理金属/玻璃残片（仅碰撞 `ECC_WorldStatic`，不干扰车辆物理断言）、摇曳火光、第 8 音轨爆炸音与衰减相机震动；`F1/F2` 重开修复时全部清零。

### 6. 8.6 km² 立体地形与双塔斜拉跨江大桥
- **连续高度场大地形 (`WorldTerrainBuilder`)**：覆盖 `X ∈ [-1200, 2000]m`、`Y ∈ [-1100, 1600]m`（约 8.64 km²），核心考道严格平坦（`Z = -0.24m`），外围隆起 90~235m 群山与雪峰（顶点色权重驱动草地/岩壁/雪顶）；
- **东侧大江与双塔斜拉跨江大桥**：南北反光大江、两座素白灰门型混凝土主塔、48 根对称斜拉钢索、护栏与完整 `RoadSupport` 桥面碰撞；
- **西侧湿地公园**（湖心亭、栈道、松柏与山石）、**北侧 CBD 玻璃幕墙摩天大楼群**（54~128m）、**南侧/东岸混搭住宅社区**与 **4km 环城外延快速路**。

---

## 快速上手与按键指引

### 编译与启动
1. 环境：**Unreal Engine 5.7**、**Visual Studio 2022**（C++ 游戏开发与 Windows SDK）；重新生成资产需本机 **Blender 5.3**。
2. 双击根目录 `一键编译与运行.bat` 或运行：
   ```cmd
   D:\UE_5.7\Engine\Build\BatchFiles\Build.bat KeMuSanTrainingEditor Win64 Development -Project="%CD%\KeMuSanTraining.uproject" -WaitMutex
   ```

### 主要操作键位

| 分类 | 按键 | 功能说明 |
| :--- | :--- | :--- |
| **模式入口** | `Enter` | 引导练习模式（手动挡，不计扣分失败） |
| | `F1` / `F2` | C1 手动挡 / C2 自动挡模拟考试（游戏中亦可随时重开修复） |
| | `F3` / `F4` | 打开学员档案与错题复盘 / **循环切换天气（晴/雨/雪/浓雾黄昏）** |
| | `Esc` | 暂停 / 恢复游戏 |
| **基础操纵** | `W` / `S` / `A` / `D` / `Space` | 油门 / 刹车 / 转向 / 机械手刹 |
| **挡位与动作** | `1`–`5`、`N`、`R`、`Tab` | 手动挡换挡；自动挡 `Tab` 循环 `N/R/D`（调镜模式下切换镜面） |
| | `F` / `M` / `B` | 安全带 / 观察后视镜 / 双音蜗牛喇叭 |
| **灯光与视角** | `Q` / `E` / `L` / `J` / `K` / `H` | 左/右转向灯 / 灯光旋钮或拨杆旋环（真实远近光聚光照明） / **远近交替播闪光灯（双脉冲）** / 雾灯 / 双闪 |
| | `V` / `T` / `X` / `U` / `I` / 方向键 / `R` | 切换座舱与追尾 / 后视镜微调 / **驾校看点三态** / **切换 7 款驾照车型** / **假人伤情遥测三态（关/紧凑/详单）** / 调镜复位 |
| **趣味与环境** | `F4` / `F5` | 循环切换天气（晴/雨/雪/浓雾黄昏） / 切换昼夜时段（午后/日落/深夜/清晨/流转） |
| | `C` / `P` / `G` | 一键 6 色原厂换漆 / 复古电台（3 频道+关） / 老教练吐槽弹幕开关 |
| | `Left Shift` | 隐藏涡轮氮气弹射（**仅限自由练习模式，模考自动禁用**） |

> 夜间灯光模拟阶段，数字键 `1`–`5` 对应：近光 / 远光 / 远近交替 / 示廓+双闪 / 雾灯+双闪。

---

## 目录结构

```text
KeMuSanTraining/
├── KeMuSanTraining.uproject      # UE 5.7 工程配置（已启用 PythonScriptPlugin / Niagara）
├── Config/                       # 输入映射（含 F4 CycleWeather）、引擎与游戏配置
├── Content/KeMuSan/              # 33 个写实 StaticMesh、53 张 PBR/Alpha/VFX 纹理与 26 套材质
├── Content/Characters/           # UE 5.7 官方 3A 骨骼动捕行人资产子集（Manny / Quinn）
├── Source/KeMuSanTraining/
│   ├── Core/                     # GameMode、PlayerController、ExamTypes、单位转换
│   ├── Vehicle/                  # 动力总成、Pacejka 轮胎、悬挂动力学、真曲面凹陷、碎裂爆炸 VFX、资产注册表
│   ├── Exam/                     # 14 项路考状态机、存档与 JSON 导出、错题规则分析
│   ├── World/                    # 路网几何、HISM 城市与体积云构建、8.6km² 地形与跨江大桥、动态天气、交通与骨骼行人
│   ├── UI/                       # 26pt 主菜单标题与中文 HUD（转速红区/三联踏板/ABS/侧滑/车损%/天气徽章/雨痕）
│   ├── Audio/                    # 44.1kHz 8 轨无锁实时合成音频（引擎/转向/侧滑/撞击/喇叭/提示/雨风/爆炸）
│   └── Testing/                  # 自动化测试驱动（UE 5.7 原生 FInputKeyEventArgs::CreateSimulated）
├── tools/
│   ├── assets/                   # 外部资产拉取、建筑 PBR 立面与 VFX 软边湍流贴图生成脚本
│   ├── blender/                  # Blender 5.3 写实资产管线（含 build_kemusan_assets.py / fix_exam_car_body.py）
│   └── ue/                       # UE 5.7 无头 Python 导入（含 import_assets.py / import_exam_car_fix.py）
├── scripts/                      # 12 套串行自动化验收与真实墙钟 FPS 基准脚本
├── docs/                         # 验收报告（verification.md）与最终实机截图（screenshots/）
└── THIRD_PARTY_NOTICES.md        # 第三方开源项目、CC0 贴图、UE 模板与理论致谢
```

---

- **最终构建与初始零瑕疵修复（延迟形变切换 + `SM_ExamCar_Body` 源网格修复 + 猛士机盖封口）**：
  - `VehicleDamageComponent` 改用延迟切换形变网格，未撞车时所有车辆直接渲染原装光滑 `StaticMeshComponent`，真实撞击瞬间切出凹陷 `ProceduralMeshComponent`，`F1` 修复无缝归零；
  - 新增 `tools/blender/fix_exam_car_body.py` 与 `tools/ue/import_exam_car_fix.py`，仅原地修复 `SM_ExamCar_Body`：分离车身漆面与 `Coloured_Material1`（恢复 BMW M2 原厂亮黑扩散器/窗框/鲨鱼鳍撞色）、焊接接缝并清除脏自定义法线、剔除残缺车牌片并重建规整 3D 牌照底板、UE 无头导入启用 `FBXNIM_IMPORT_NORMALS` 保留锐边平滑法线；
  - 第一人称座舱 A 柱/顶梁/遮阳板/门窗沿改为 `bOnlyInCockpit=true`，彻底消除第三人称车顶横穿灰横梁；微调猛士指挥车 `MilArmorHood` 装甲板严密覆盖引擎盖。

## 最终构建实测性能与自动化验收（同一 DLL）

- **DLL SHA-256**：`84975BC709F60202D7C5FB19884F7CAEF550844AE83A6284B3CCC4E3873E91B1`（`1,657,856` bytes，生成时间 `2026-12-25 18:20:30`）
- **构建结果**：UE 5.7 / Win64 Development Editor 编译成功，**0 Errors, 0 Warnings**（含 UHT `-WarningsAsErrors` 0 错误）。
- **12/12 自动化验收套件全部 PASS**：`run_dummy_injury_test.ps1`（`I` 键三态切换 / 未系带急刹 `Nij=0.54, 1.14g` / 同 1 挡撞墙系带 `HIC=247.7, AIS 2` vs 未系带 `HIC=831.7, AIS 4` / `F1` 归零 / 行人骨骼节点撞击 `HIC=1516.2, TI=2.09, AIS 5` / A1 大客假人端坐与第一人称隐藏）、`run_cockpit_models_test.ps1`（`U` 键 7 车型完整循环 / A1 行驶 `12.04m` + 刹停 `0.18km/h` + 13 张高清图）、`run_sight_points_test.ps1`（`X` 三态 / 靠边与居中误差 `0.00 px` / 雨天雨刮 `54.7°`）、`run_fun_elements_test.ps1`、`run_input_chain_test.ps1`（真实撞击 `44.293cm` 凹陷与 `F1` 修复归零）、`run_vehicle_physics_test.ps1`（重卡翻覆 `180.00°`）、`run_route_geometry_test.ps1`（`1151.681m`）、`run_traffic_regression.ps1`（4 场景）、`run_archive_and_analysis_test.ps1`、`run_showcase_capture.ps1`、`run_world_weather_vfx_test.ps1`、`run_fps_benchmark.ps1`。
- **真实墙钟 CSV FPS 基准**（`1280×720`、`full_mix`、种子 `20260823`、立体体积云、活态摩天轮/游轮/热气球、3D 座舱/3 面动态后视镜轮询、**无自动截图**）：丢弃初帧并预热 **20.023 秒**，随后 **39.926 秒**内采样 **1603 帧**，平均 **40.149 FPS**（平均帧时 `24.907 ms`，`p50 = 25.536 ms`，`p95 = 29.322 ms`）。此数据仅代表该采样条件下的实测结果，不代表最低帧率或全程路考表现。

---

## 实机画面展示（均采集自最终同一 DLL）

| 假人传感 · 未系安全带急刹（头颈前甩 / 紧凑遥测卡） | 假人传感 · 未系带撞墙三栏法医详单（2D热力图 / HIC降幅 / G波形） |
| :---: | :---: |
| ![未系安全带急刹假人传感](docs/screenshots/42_injury_unbelted_brake.png) | ![未系带撞墙三栏法医详单](docs/screenshots/43_injury_unbelted_crash_panel.png) |

| 假人传感 · 车外骨骼行人 5 传感球高亮与行人伤情横幅 | 假人传感 · A1 镂空大客车驾驶座黄黑假人端坐（零穿顶） |
| :---: | :---: |
| ![骨骼行人传感撞击](docs/screenshots/44_injury_pedestrian_hit.png) | ![A1大客驾驶座假人](docs/screenshots/45_injury_a1_bus_dummy.png) |

| B2 大货 · 三轴重型货车外景（6 轮接地 / 气刹 / 驾照徽章） | B2 大货 · 高座舱视野、3D 翘板开关与实时立镜 |
| :---: | :---: |
| ![B2重卡外景](docs/screenshots/34_exterior_b2_truck.png) | ![B2重卡座舱](docs/screenshots/33_cockpit_b2_truck.png) |

| A1 大客 · 宇通/金龙大型客车外景（镂空前挡 / 乘客座椅） | A1 大客 · 全景平头座舱、兔耳 3D 实时外镜与翘板开关 |
| :---: | :---: |
| ![A1大客外景](docs/screenshots/36_exterior_a1_bus.png) | ![A1大客座舱](docs/screenshots/35_cockpit_a1_bus.png) |

| 军照 · 东风猛士指挥车外景（哑光军绿 / 牛栏 / 长鞭天线） | 军照 · 猛士座舱与 3D 军用防空金属拨片盒 |
| :---: | :---: |
| ![军照猛士外景](docs/screenshots/38_exterior_mil_mengshi.png) | ![军照猛士座舱](docs/screenshots/37_cockpit_mil_mengshi.png) |

| 军照 · 6×6 军用战术运兵卡车（弧顶帆布篷布 / 6 轮全驱） | 夜间灯光模拟 · A1 大客商用车 4 联翘板开关图解 |
| :---: | :---: |
| ![军照6x6战术卡车](docs/screenshots/39_exterior_mil_tactruck.png) | ![A1大客夜间灯光图解](docs/screenshots/40_light_test_a1_rocker.png) |

| 夜间灯光模拟 · 军照防空微光管制拨片图解 | 一汽-大众 捷达/宝来 · 德系 3D 圆形旋钮、A 柱与图解 |
| :---: | :---: |
| ![军照防空灯光图解](docs/screenshots/41_light_test_mil_blackout.png) | ![一汽大众座舱旋钮](docs/screenshots/29_cockpit_vw_jetta.png) |

| 东风悦达起亚 福瑞迪/K2 · 无旋钮饰板、双旋环拨杆与 3D 中镜 | 夜间灯光模拟 · 德系旋钮 + 左拨杆播闪光灯双栏图解 |
| :---: | :---: |
| ![悦达起亚座舱拨杆](docs/screenshots/30_cockpit_kia_forte.png) | ![夜间灯光大众旋钮](docs/screenshots/31_light_test_vw_knob.png) |

| 夜间灯光模拟 · 韩系双旋环拨杆播闪光灯双栏图解 | 驾校看点 · 靠边停车 20cm 到位（红转绿严丝合缝压右白线） |
| :---: | :---: |
| ![夜间灯光起亚拨杆](docs/screenshots/32_light_test_kia_stalk.png) | ![驾校看点靠边30cm到位](docs/screenshots/26_sight_pullover_30cm.png) |

| 驾校看点 · 雨天实体双雨刮器动态摆动与湿滑反光 | 霓虹深夜 · 彩灯跨江大桥、亮灯摩天轮与远光大灯 |
| :---: | :---: |
| ![雨天实体雨刮器与驾校看点](docs/screenshots/28_sight_rain_wiper.png) | ![霓虹深夜跨江大桥与摩天轮](docs/screenshots/22_fun_night_bridge_ferris.png) |

| 清晨全景 · 52m 摩天轮、江面游轮与彩色热气球 | 鎏金日落 · 萨基尔烈焰红换漆与电子眼爆闪抓拍 |
| :---: | :---: |
| ![清晨摩天轮游轮与热气球](docs/screenshots/24_fun_sky_river_life.png) | ![烈焰红换漆与电子眼抓拍](docs/screenshots/23_fun_turbo_speedcam.png) |

| 实战 HUD · 赛道蓝换漆、电台、老教练气泡与氮气徽章 | 主菜单与模式指引 |
| :---: | :---: |
| ![老教练吐槽气泡与全新HUD](docs/screenshots/25_fun_coach_hud.png) | ![主菜单](docs/screenshots/01_main_menu.png) |

| 晴天 · 双塔斜拉跨江大桥与双向观光游轮 | 雨天 · 水洼镜面反光、细雨丝与撑伞骨骼行人 |
| :---: | :---: |
| ![跨江大桥全景](docs/screenshots/16_world_bridge_panorama.png) | ![雨天反光与撑伞行人](docs/screenshots/18_weather_rainy.png) |

| 雪天 · 覆雪山城与柔和雪花 | 浓雾黄昏 · 暖金暮色与远山薄雾 |
| :---: | :---: |
| ![雪天覆雪山城](docs/screenshots/19_weather_snowy.png) | ![浓雾黄昏](docs/screenshots/20_weather_foggy.png) |

| 碰撞爆炸 · 冷启动湍流烈焰、滚滚黑烟柱与火光 | 拟真车辆与 3A 骨骼动捕行人 |
| :---: | :---: |
| ![碰撞爆炸碎裂特效](docs/screenshots/21_explosion_impact.png) | ![拟真车辆与行人](docs/screenshots/17_realistic_actors.png) |

| 主菜单与模式指引 | 真实驾驶（BMW M2 教练车、26 km/h、真实树影） |
| :---: | :---: |
| ![主菜单](docs/screenshots/01_main_menu.png) | ![真实驾驶](docs/screenshots/02_real_driving.png) |

| 第一人称座舱（通透风挡、三面镜、远山大桥） | 90° 静态镜头测试（北向右车道与 CBD 天际线） |
| :---: | :---: |
| ![座舱视角](docs/screenshots/03_cockpit_view.png) | ![90度静态镜头测试](docs/screenshots/05_corner_90deg.png) |

| 后视镜微调 · 默认镜面角度（0 km/h 静止） | 后视镜微调 · 偏角对比（0 km/h 同位静止） |
| :---: | :---: |
| ![后视镜默认角度](docs/screenshots/04a_mirror_standard.png) | ![后视镜微调对比](docs/screenshots/04b_mirror_adjusted.png) |

| 撞击后曲面凹陷与起火烟柱俯视 | 三轴重卡高速急转侧翻 |
| :---: | :---: |
| ![真实撞击凹陷](docs/screenshots/14_collision_dent.png) | ![重卡急转侧翻](docs/screenshots/15_corner_rollover.png) |

| 城市干道与 CBD 玻璃幕墙天际线 | 180° 静态镜头测试（西向右车道） |
| :---: | :---: |
| ![城市干道与天际线](docs/screenshots/12_wide_road_heavy_truck.png) | ![180度静态镜头测试](docs/screenshots/06_uturn_180deg.png) |

| 学员档案与分开统计（隔离测试槽） | 单场复盘与操作建议（隔离测试槽） |
| :---: | :---: |
| ![学员档案](docs/screenshots/09_learner_archive.png) | ![单场复盘](docs/screenshots/10_session_review.png) |

---

## 开源致谢与许可证

- 本项目采用 [MIT 许可证](LICENSE) 开源。
- 写实 3D 资产（`jiaxiantao/3d-car-viewing` MIT、`KhronosGroup/glTF-Sample-Assets` CC-BY 4.0、`mrdoob/three.js` MIT）、Poly Haven CC0 PBR 贴图与扫描模型、Unreal Engine 5.7 官方模板资产及参考算法（`KinetiForge`、`Bullet3`、`Mesh Deformation Toolkit`、`Pacejka '96`、`IDM`）详见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
