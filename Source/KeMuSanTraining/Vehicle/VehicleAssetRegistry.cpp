#include "VehicleAssetRegistry.h"

#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraSystem.h"

namespace
{
	UStaticMesh* LoadMeshOrNull(const TCHAR* Path)
	{
		return LoadObject<UStaticMesh>(nullptr, Path);
	}

	USkeletalMesh* LoadSkelOrNull(const TCHAR* Path)
	{
		return LoadObject<USkeletalMesh>(nullptr, Path);
	}

	UAnimSequence* LoadAnimOrNull(const TCHAR* Path)
	{
		return LoadObject<UAnimSequence>(nullptr, Path);
	}

	UMaterialInterface* LoadMatOrNull(const TCHAR* Path)
	{
		return LoadObject<UMaterialInterface>(nullptr, Path);
	}

	UMaterialInterface* LoadMatOrFallback(const TCHAR* Path)
	{
		if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, Path))
		{
			return Mat;
		}
		return LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
}

namespace KeMuSanAssets
{
	UStaticMesh* ExamCarBody()          { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_ExamCar_Body.SM_ExamCar_Body")); }
	UStaticMesh* ExamCarInterior()      { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_ExamCar_Interior.SM_ExamCar_Interior")); }
	UStaticMesh* ExamCarSteeringWheel() { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_ExamCar_SteeringWheel.SM_ExamCar_SteeringWheel")); }
	UStaticMesh* WheelSedan()           { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Wheel_Sedan.SM_Wheel_Sedan")); }
	UStaticMesh* WheelTruck()           { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Wheel_Truck.SM_Wheel_Truck")); }
	UStaticMesh* TrafficSedanBody()     { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Traffic_Sedan_Body.SM_Traffic_Sedan_Body")); }
	UStaticMesh* TrafficSUVBody()       { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Traffic_SUV_Body.SM_Traffic_SUV_Body")); }
	UStaticMesh* TrafficVanBody()       { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Traffic_Van_Body.SM_Traffic_Van_Body")); }
	UStaticMesh* TrafficCoupeBody()     { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Traffic_Coupe_Body.SM_Traffic_Coupe_Body")); }
	UStaticMesh* HeavyTruckCab()        { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_HeavyTruck_Cab.SM_HeavyTruck_Cab")); }
	UStaticMesh* HeavyTruckCargo()      { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_HeavyTruck_Cargo.SM_HeavyTruck_Cargo")); }
	UStaticMesh* ExamBusBody()          { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_ExamBus_Body.SM_ExamBus_Body")); }
	UStaticMesh* MilitaryTruckCargo()   { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Military_Truck_Cargo.SM_Military_Truck_Cargo")); }

	UStaticMesh* EpicSportsCar()        { return LoadMeshOrNull(TEXT("/Game/Vehicles/SportsCar/SM_SportsCar.SM_SportsCar")); }
	UStaticMesh* EpicOffroadCar()       { return LoadMeshOrNull(TEXT("/Game/Vehicles/OffroadCar/SM_Offroad_Body.SM_Offroad_Body")); }
	UStaticMesh* EpicConceptCar()       { return LoadMeshOrNull(TEXT("/Game/ConceptCar/Car/SM_AutomotiveTP_Car.SM_AutomotiveTP_Car")); }

	USkeletalMesh* PedestrianMeshMale()
	{
		if (USkeletalMesh* M = LoadSkelOrNull(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple")))
		{
			return M;
		}
		return LoadSkelOrNull(TEXT("/Game/Mannequin/Character/Mesh/SK_Mannequin.SK_Mannequin"));
	}

	USkeletalMesh* PedestrianMeshFemale()
	{
		if (USkeletalMesh* M = LoadSkelOrNull(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple.SKM_Quinn_Simple")))
		{
			return M;
		}
		return PedestrianMeshMale();
	}

	UAnimSequence* PedestrianAnimIdle()
	{
		if (UAnimSequence* A = LoadAnimOrNull(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle.MM_Idle")))
		{
			return A;
		}
		return LoadAnimOrNull(TEXT("/Game/Mannequin/Animations/ThirdPersonIdle.ThirdPersonIdle"));
	}

	UAnimSequence* PedestrianAnimWalk()
	{
		if (UAnimSequence* A = LoadAnimOrNull(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Walk/MF_Unarmed_Walk_Fwd.MF_Unarmed_Walk_Fwd")))
		{
			return A;
		}
		return LoadAnimOrNull(TEXT("/Game/Mannequin/Animations/ThirdPersonWalk.ThirdPersonWalk"));
	}

	UStaticMesh* Pedestrian()           { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Pedestrian.SM_Pedestrian")); }
	UStaticMesh* PedTorso()             { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Ped_Torso.SM_Ped_Torso")); }
	UStaticMesh* PedHead()              { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Ped_Head.SM_Ped_Head")); }
	UStaticMesh* PedArm()               { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Ped_Arm.SM_Ped_Arm")); }
	UStaticMesh* PedLeg()               { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Ped_Leg.SM_Ped_Leg")); }
	UStaticMesh* PedUmbrella()          { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Ped_Umbrella.SM_Ped_Umbrella")); }

	UStaticMesh* BicycleFrame()         { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Bicycle_Frame.SM_Bicycle_Frame")); }
	UStaticMesh* TreeBroadleafA()       { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Tree_Broadleaf_A.SM_Tree_Broadleaf_A")); }
	UStaticMesh* TreeBroadleafB()       { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Tree_Broadleaf_B.SM_Tree_Broadleaf_B")); }
	UStaticMesh* TreeTrunk()            { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Tree_Trunk.SM_Tree_Trunk")); }
	UStaticMesh* TreeCanopy()           { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Tree_Canopy.SM_Tree_Canopy")); }
	UStaticMesh* TreePine()             { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Tree_Pine.SM_Tree_Pine")); }
	UStaticMesh* RockBoulder()          { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Rock_Boulder.SM_Rock_Boulder")); }
	UStaticMesh* StreetLamp()           { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_StreetLamp.SM_StreetLamp")); }
	UStaticMesh* BuildingA()            { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Building_A.SM_Building_A")); }
	UStaticMesh* BuildingB()            { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Building_B.SM_Building_B")); }
	UStaticMesh* BuildingCBD()          { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Building_CBD.SM_Building_CBD")); }
	UStaticMesh* BuildingResidential()  { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Building_Residential.SM_Building_Residential")); }
	UStaticMesh* BridgeTower()          { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Bridge_Tower.SM_Bridge_Tower")); }

	UStaticMesh* ParticleRain()         { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Particle_Rain.SM_Particle_Rain")); }
	UStaticMesh* ParticleSnow()         { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Particle_Snow.SM_Particle_Snow")); }
	UStaticMesh* DebrisMetal()          { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Debris_Metal.SM_Debris_Metal")); }
	UStaticMesh* DebrisGlass()          { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Debris_Glass.SM_Debris_Glass")); }
	UStaticMesh* VfxCard()              { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Vfx_Card.SM_Vfx_Card")); }
	UStaticMesh* VfxBlob()              { return LoadMeshOrNull(TEXT("/Game/KeMuSan/Meshes/SM_Vfx_Card.SM_Vfx_Card")); }

	UNiagaraSystem* NiagaraExplosion()
	{
		if (UNiagaraSystem* NS = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/KeMuSan/VFX/NS_SimpleExplosion.NS_SimpleExplosion")))
		{
			return NS;
		}
		return LoadObject<UNiagaraSystem>(nullptr, TEXT("/Niagara/DefaultAssets/Templates/Systems/SimpleExplosion.SimpleExplosion"));
	}

	UMaterialInterface* MatCarPaint()       { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_CarPaint.M_KeMuSan_CarPaint")); }
	UMaterialInterface* MatMetal()          { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_Metal.M_KeMuSan_Metal")); }
	UMaterialInterface* MatRubber()         { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_Rubber.M_KeMuSan_Rubber")); }
	UMaterialInterface* MatGlass()          { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_Glass.M_KeMuSan_Glass")); }
	UMaterialInterface* MatMirrorGlass()    { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_MirrorGlass.M_KeMuSan_MirrorGlass")); }
	UMaterialInterface* MatEmissiveLamp()   { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_EmissiveLamp.M_KeMuSan_EmissiveLamp")); }
	UMaterialInterface* MatTailLamp()       { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_TailLamp.M_KeMuSan_TailLamp")); }
	UMaterialInterface* MatMatte()          { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_Matte.M_KeMuSan_Matte")); }
	UMaterialInterface* MatAsphalt()        { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_Asphalt.M_KeMuSan_Asphalt")); }
	UMaterialInterface* MatWalkway()        { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_Walkway.M_KeMuSan_Walkway")); }
	UMaterialInterface* MatWater()          { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_Water.M_KeMuSan_Water")); }
	UMaterialInterface* MatTerrain()        { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_Terrain.M_KeMuSan_Terrain")); }
	UMaterialInterface* MatRock()           { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_Rock.M_KeMuSan_Rock")); }
	UMaterialInterface* MatTreeBark()       { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_TreeBark.M_KeMuSan_TreeBark")); }
	UMaterialInterface* MatTreeLeafA()      { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_TreeLeaf_A.M_KeMuSan_TreeLeaf_A")); }
	UMaterialInterface* MatTreeLeafB()      { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_TreeLeaf_B.M_KeMuSan_TreeLeaf_B")); }
	UMaterialInterface* MatTreeLeafPine()   { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_TreeLeaf_Pine.M_KeMuSan_TreeLeaf_Pine")); }
	UMaterialInterface* MatBuildingCBD()    { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_Building_CBD.M_KeMuSan_Building_CBD")); }
	UMaterialInterface* MatBuildingOffice() { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_Building_Office.M_KeMuSan_Building_Office")); }
	UMaterialInterface* MatBuildingRes()    { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_Building_Res.M_KeMuSan_Building_Res")); }
	UMaterialInterface* MatBuildingBrick()  { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_Building_Brick.M_KeMuSan_Building_Brick")); }
	UMaterialInterface* MatVfxFire()        { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_VfxFire.M_KeMuSan_VfxFire")); }
	UMaterialInterface* MatVfxSmoke()       { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_VfxSmoke.M_KeMuSan_VfxSmoke")); }
	UMaterialInterface* MatVfxSpark()       { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_VfxSpark.M_KeMuSan_VfxSpark")); }
	UMaterialInterface* MatFire()           { return MatVfxFire(); }
	UMaterialInterface* MatSmoke()          { return MatVfxSmoke(); }
	UMaterialInterface* MatRain()           { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_Rain.M_KeMuSan_Rain")); }
	UMaterialInterface* MatSnow()           { return LoadMatOrFallback(TEXT("/Game/KeMuSan/Materials/M_KeMuSan_Snow.M_KeMuSan_Snow")); }
	UMaterialInterface* MatVolumetricCloud()
	{
		return LoadMatOrNull(TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst"));
	}
}
