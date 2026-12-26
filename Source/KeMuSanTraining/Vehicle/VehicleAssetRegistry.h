// 科目三统一静态/骨骼网格、动画、Niagara 与 PBR 材质注册表
// 自动优先加载 /Game/KeMuSan/* 以及 /Game/Characters/Mannequins/*、/Game/Vehicles/*、/Game/ConceptCar/*；
// 若某项资产尚未导入，安全回退到引擎内置 BasicShapes，确保永不崩溃。
#pragma once

#include "CoreMinimal.h"

class UStaticMesh;
class USkeletalMesh;
class UAnimSequence;
class UNiagaraSystem;
class UMaterialInterface;

namespace KeMuSanAssets
{
	// 写实车辆静态网格
	UStaticMesh* ExamCarBody();
	UStaticMesh* ExamCarInterior();
	UStaticMesh* ExamCarSteeringWheel();
	UStaticMesh* WheelSedan();
	UStaticMesh* WheelTruck();
	UStaticMesh* TrafficSedanBody();
	UStaticMesh* TrafficSUVBody();
	UStaticMesh* TrafficVanBody();
	UStaticMesh* TrafficCoupeBody();
	UStaticMesh* HeavyTruckCab();
	UStaticMesh* HeavyTruckCargo();
	UStaticMesh* ExamBusBody();
	UStaticMesh* MilitaryTruckCargo();

	// Epic 官方模板备用/参考车辆资产
	UStaticMesh* EpicSportsCar();
	UStaticMesh* EpicOffroadCar();
	UStaticMesh* EpicConceptCar();

	// 3A 骨骼动捕行人（UE 5.7 官方 Mannequins: Manny / Quinn）与动画
	USkeletalMesh* PedestrianMeshMale();
	USkeletalMesh* PedestrianMeshFemale();
	UAnimSequence* PedestrianAnimIdle();
	UAnimSequence* PedestrianAnimWalk();

	// 分体回退路人与写实雨伞
	UStaticMesh* Pedestrian();
	UStaticMesh* PedTorso();
	UStaticMesh* PedHead();
	UStaticMesh* PedArm();
	UStaticMesh* PedLeg();
	UStaticMesh* PedUmbrella();

	// 写实自行车、Poly Haven 真实 3D 扫描植被/山石/路灯与 PBR 城市建筑
	UStaticMesh* BicycleFrame();
	UStaticMesh* TreeBroadleafA();
	UStaticMesh* TreeBroadleafB();
	UStaticMesh* TreeTrunk();
	UStaticMesh* TreeCanopy();
	UStaticMesh* TreePine();
	UStaticMesh* RockBoulder();
	UStaticMesh* StreetLamp();
	UStaticMesh* BuildingA();
	UStaticMesh* BuildingB();
	UStaticMesh* BuildingCBD();
	UStaticMesh* BuildingResidential();
	UStaticMesh* BridgeTower();

	// 天气粒子卡片、碰撞残片与软边 SubUV 广告牌粒子卡片
	UStaticMesh* ParticleRain();
	UStaticMesh* ParticleSnow();
	UStaticMesh* DebrisMetal();
	UStaticMesh* DebrisGlass();
	UStaticMesh* VfxCard();
	UStaticMesh* VfxBlob();

	// Niagara 特效系统
	UNiagaraSystem* NiagaraExplosion();

	// PBR 与动态特效材质
	UMaterialInterface* MatCarPaint();
	UMaterialInterface* MatMetal();
	UMaterialInterface* MatRubber();
	UMaterialInterface* MatGlass();
	UMaterialInterface* MatMirrorGlass();
	UMaterialInterface* MatEmissiveLamp();
	UMaterialInterface* MatTailLamp();
	UMaterialInterface* MatMatte();
	UMaterialInterface* MatAsphalt();
	UMaterialInterface* MatWalkway();
	UMaterialInterface* MatWater();
	UMaterialInterface* MatTerrain();
	UMaterialInterface* MatRock();
	UMaterialInterface* MatTreeBark();
	UMaterialInterface* MatTreeLeafA();
	UMaterialInterface* MatTreeLeafB();
	UMaterialInterface* MatTreeLeafPine();
	UMaterialInterface* MatBuildingCBD();
	UMaterialInterface* MatBuildingOffice();
	UMaterialInterface* MatBuildingRes();
	UMaterialInterface* MatBuildingBrick();
	UMaterialInterface* MatVfxFire();
	UMaterialInterface* MatVfxSmoke();
	UMaterialInterface* MatVfxSpark();
	UMaterialInterface* MatFire();
	UMaterialInterface* MatSmoke();
	UMaterialInterface* MatRain();
	UMaterialInterface* MatSnow();
	UMaterialInterface* MatVolumetricCloud();
}
