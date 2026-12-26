# 第三方开源项目、资产与参考致谢（Third-Party Notices）

本项目（**KeMuSanTraining · 科目三路考模拟**）采用 **MIT 许可证**开源。在写实 3D 资产升级、摄影级 PBR 贴图替换、3A 骨骼动捕行人引入、动力总成与轮胎物理建模及碰撞形变重构过程中，引入或参考了以下开源项目、公共领域资产与引擎官方模板资源，特此规范致谢并保留相应许可证说明。

> **说明**：早期重构阶段曾使用的低模卡通资产（`kayquer/rally-cars-low-poly-3d-models`）已由下方高精写实成品 3D 模型全面替代，不再出现在当前资产管线与渲染场景中。

---

## 1. 直接引入 / 改编的写实 3D 模型

### 3D Car Viewing（`jiaxiantao/3d-car-viewing`）
- **仓库地址**：https://github.com/jiaxiantao/3d-car-viewing
- **许可证**：MIT License
- **选用资产与处理说明**（已通过 `tools/blender/build_kemusan_assets.py` 执行多用户数据解耦、不可见高模内饰剔除、分桶减面、车头对齐 `+X` 与三围归一化后导出为 FBX 并导入至 `Content/KeMuSan/Meshes/`）：
  - `public/models/market/sedan-mainstream.glb`（BMW M2 G87 2023）→ `SM_ExamCar_Body`、`SM_Traffic_Sedan_Body`
  - `public/models/market/suv-mainstream.glb`（Audi Q3）→ `SM_Traffic_SUV_Body`
  - `public/models/market/offroad-mainstream.glb`（Brabus G900 2020）→ `SM_Traffic_Van_Body`

### Khronos glTF Sample Assets（`KhronosGroup/glTF-Sample-Assets`）
- **仓库地址**：https://github.com/KhronosGroup/glTF-Sample-Assets
- **许可证**：CC-BY 4.0（Creative Commons Attribution 4.0）
- **选用资产与处理说明**：
  - `Models/CarConcept/glTF-Binary/CarConcept.glb` → `SM_Traffic_Coupe_Body`（流线型双门轿跑社会车；在 Blender 中清洗归一化并对齐 `+X` 车头方向）。

### three.js 示例资产（`mrdoob/three.js`）
- **仓库地址**：https://github.com/mrdoob/three.js
- **许可证**：MIT License
- **选用资产与处理说明**：
  - `examples/models/gltf/CarbonFrameBike.glb` → `SM_Bicycle_Frame`（碳纤维公路自行车，用于交通流骑行者）。

---

## 2. Poly Haven CC0 摄影级 PBR 贴图、树叶 Alpha 与扫描模型

- **站点地址**：https://polyhaven.com/
- **许可证**：CC0 1.0 Universal（公有领域，无署名强制要求，本项目主动致谢）
- **9 套 1K PBR 地表 / 建筑 / 树皮贴图**（含 Diffuse、Normal、Roughness）：
  - `asphalt_02`（城市柏油沥青与雨天水洼镜面混合材质）
  - `concrete_floor_worn_001`（现代斜拉桥主塔素白灰混凝土材质）
  - `hexagonal_concrete_paving`（六边形石砖人行道）
  - `leafy_grass`（郊区与河岸草地）
  - `rocky_terrain_02`（山体岩壁与河床卵石）
  - `snow_02`（高海拔雪峰与冬季全局覆雪混合）
  - `red_brick`、`beige_wall_001`（融合生成 4 套 1024×1024 现代建筑立面 `T_Facade_CBD / Office / ResWarm / Brick`）
  - `bark_brown_02`（行道树与山地松柏真实树皮）
- **3 套真实树叶 / 松针 Alpha 镂空贴图**（`Alpha` 通道独立导出为 8-bit 灰度 `_A.png` 驱动 `BLEND_Masked` + `MSM_TwoSidedFoliage`）：
  - `tree_small_02` → `M_KeMuSan_TreeLeaf_A`
  - `jacaranda_tree` → `M_KeMuSan_TreeLeaf_B`
  - `fir_tree_01` → `M_KeMuSan_TreeLeaf_Pine`
- **3 款轻量 3D 扫描模型**：
  - `street_lamp_01` → `SM_StreetLamp`（欧式景观路灯）
  - `rock_moss_set_02`、`boulder_01` → `SM_Rock_Boulder`（湿地公园与山林苔藓山石）

---

## 3. Unreal Engine 5.7 官方模板与内置资源

- **来源**：Epic Games / Unreal Engine 5.7（按 Unreal Engine EULA 在 UE 工程内合法引用与使用，仅用于本 UE 5.7 工程学习与模拟）
- **拷贝与引用子集**：
  - `/Game/Characters/Mannequins/`（`SKM_Manny_Simple`、`SKM_Quinn_Simple`、`MM_Idle`、`MF_Unarmed_Walk_Fwd`）：3A 骨骼动捕行人网格与步态动画；
  - `/Game/Mannequin/`（备份人形骨骼与动画）；
  - `/Game/Vehicles/`、`ConceptCar/Car/`（微粒金属车漆法线 `T_CarPaintFlakes_N` 等辅助资源）；
  - `/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst`（立体体积云天空材质）；
  - `/Engine/Functions/Engine_MaterialFunctions02/ExampleContent/Textures/water_n`（双层反向滚动江河与湖泊波纹法线）。

---

## 4. 算法设计与理论参考致谢

### KinetiForge Vehicle System
- **仓库地址**：https://github.com/myoozy/KinetiForge-Vehicle-System
- **作者**：Zhengyi Miao (`github.com/myoozy`)
- **许可证**：MIT License
- **借鉴部分**：
  - `Source/KeMuSanTraining/Vehicle/VehiclePowertrain.h/.cpp` 参考其发动机扭矩 LUT、内部摩擦与泵气损失（发动机制动）、飞轮角速度积分与怠速调速器设计；
  - `Source/KeMuSanTraining/Vehicle/VehicleTireModel.h/.cpp` 参考其载荷敏感抓地力与滑移限幅思路。
  - *说明*：本项目独立编写了适配科目三低速教学与 5MT/C2 考试规则的精简数值求解器，未直接复制该仓库代码或引入其插件。

### Bullet Physics (`btRaycastVehicle`)
- **仓库地址**：https://github.com/bulletphysics/bullet3/blob/master/src/BulletDynamics/Vehicle/btRaycastVehicle.cpp
- **许可证**：zlib License
- **借鉴部分**：`Source/KeMuSanTraining/Vehicle/VehicleDynamicsComponent.h/.cpp` 参考其轮点射线悬挂弹簧阻尼受力、轮载摩擦限幅与接触力臂产生俯仰/侧倾/翻覆的方法。

### Mesh Deformation Toolkit
- **仓库地址**：https://github.com/normalvector/ue4_mesh_deformation_toolkit
- **许可证**：MIT License
- **借鉴部分**：`Source/KeMuSanTraining/Vehicle/VehicleDamageComponent.h/.cpp` 参考其按碰撞距离权重变形网格顶点、上传 `UProceduralMeshComponent` 并重算法线的实现思路，独立扩展了多 Section 静态网格真曲面提取与面积加权线性时间法线计算。

### 经典理论与本机工具链
- **Pacejka '96 Magic Formula**：H. B. Pacejka 轮胎力学经验公式，用于纵向驱动/制动与横向侧偏联合滑移摩擦椭圆建模。
- **IDM（Intelligent Driver Model）**：M. Treiber, A. Hennecke, D. Helbing (2000) 智能跟驰模型，用于 `World/TrafficActors.cpp` 同向社会车辆平滑加减速跟驰。
- **Blender 5.3**：https://www.blender.org/（用于无头执行 `tools/blender/build_kemusan_assets.py` 清洗转换写实 GLB/glTF 资产、构建带真实 Alpha 枝叶树冠/16 瓣雨伞/现代建筑与 VFX 卡片，并生成 PBR 建筑立面与湍流软边火焰浓烟纹理）。
- **Unreal Engine 5.7**：Epic Games（Chaos 6-DOF 刚体物理、HISM 大批量实例化渲染、Python 编辑器无头导入、CSV Profiler 真实墙钟基准采样）。

---

## 附：MIT 许可证摘要（针对 3d-car-viewing / three.js / KinetiForge / Mesh Deformation Toolkit）

```text
Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```
