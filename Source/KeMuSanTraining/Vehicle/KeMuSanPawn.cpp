#include "KeMuSanPawn.h"
#include "Components/BoxComponent.h"
#include "KeMuSanUnits.h"
#include "VehiclePhysicsCore.h"
#include "VehicleDynamicsComponent.h"
#include "VehicleDamageComponent.h"
#include "VehicleVfxComponent.h"
#include "DummyInjurySensorComponent.h"
#include "VehicleAssetRegistry.h"
#include "BeepSynth.h"
#include "ExamController.h"
#include "KeMuSanGameMode.h"
#include "RoadLayout.h"
#include "WeatherSystem.h"
#include "FunWorldManager.h"

#include "Camera/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/SpringArmComponent.h"
#include "Components/WidgetComponent.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Styling/CoreStyle.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// 挡位表：N, R, 1, 2, 3, 4, 5
	const float GearMaxSpeed[] = { 0.f, 3.33f, 5.56f, 9.72f, 13.89f, 19.44f, 27.78f }; // m/s
	const float GearAccel[] = { 0.f, 1.5f, 2.0f, 1.7f, 1.4f, 1.1f, 0.9f };              // m/s^2

	const FLinearColor ColorBody(0.82f, 0.85f, 0.9f);
	const FLinearColor ColorCabin(0.13f, 0.16f, 0.2f);
	const FLinearColor ColorWheel(0.08f, 0.08f, 0.09f);

	struct FPaintPreset
	{
		const TCHAR* Name;
		FLinearColor Color;
	};
	const FPaintPreset PaintPresets[6] = {
		{ TEXT("驾校珠光白"), FLinearColor(0.82f, 0.85f, 0.90f) },
		{ TEXT("萨基尔烈焰红"), FLinearColor(0.76f, 0.08f, 0.07f) },
		{ TEXT("圣马力诺赛道蓝"), FLinearColor(0.08f, 0.24f, 0.72f) },
		{ TEXT("曼岛翡翠绿"), FLinearColor(0.05f, 0.36f, 0.20f) },
		{ TEXT("午夜曜石黑"), FLinearColor(0.045f, 0.050f, 0.062f) },
		{ TEXT("夕阳熔岩橙"), FLinearColor(0.92f, 0.32f, 0.05f) }
	};
}

AKeMuSanPawn::AKeMuSanPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	SetActorEnableCollision(true);

	Root = CreateDefaultSubobject<UBoxComponent>(TEXT("Root"));
 VehiclePhysics::Configure(Root,FVector(215,98,55),1400.f);
 Dynamics=CreateDefaultSubobject<UVehicleDynamicsComponent>(TEXT("Dynamics"));
 Damage=CreateDefaultSubobject<UVehicleDamageComponent>(TEXT("Damage"));
 Vfx=CreateDefaultSubobject<UVehicleVfxComponent>(TEXT("Vfx"));
 InjurySensor=CreateDefaultSubobject<UDummyInjurySensorComponent>(TEXT("InjurySensor"));
 Root->OnComponentHit.AddDynamic(this,&AKeMuSanPawn::OnVehicleHit);
	SetRootComponent(Root);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylAsset(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterial> MatAsset(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	UStaticMesh* CubeMesh = CubeAsset.Object;
	UStaticMesh* CylMesh = CylAsset.Object;
	UMaterial* BaseMat = MatAsset.Object;

	auto MakeMesh = [&](const TCHAR* Name, UStaticMesh* Mesh, const FVector& Loc, const FVector& Scale, const FLinearColor& Color, UStaticMeshComponent*& OutComp) -> UMaterialInstanceDynamic*
	{
		OutComp = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		OutComp->SetStaticMesh(Mesh);
		OutComp->SetRelativeLocation(Loc);
		OutComp->SetRelativeScale3D(Scale);
		OutComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		OutComp->SetupAttachment(Root);
		UMaterialInstanceDynamic* DynMat = UMaterialInstanceDynamic::Create(BaseMat, this);
		DynMat->SetVectorParameterValue(FName("Color"), Color);
		OutComp->SetMaterial(0, DynMat);
		return DynMat;
	};

	auto MakePart = [&](const TCHAR* Name, UStaticMesh* Mesh, const FVector& Loc, const FVector& Scale, const FRotator& Rot, const FLinearColor& Color) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Comp = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetStaticMesh(Mesh);
		Comp->SetRelativeLocation(Loc);
		Comp->SetRelativeRotation(Rot);
		Comp->SetRelativeScale3D(Scale);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetupAttachment(Root);
		UMaterialInstanceDynamic* DynMat = UMaterialInstanceDynamic::Create(BaseMat, this);
		DynMat->SetVectorParameterValue(FName("Color"), Color);
		Comp->SetMaterial(0, DynMat);
		return Comp;
	};

	// 检查新 3D 静态网格资产是否就绪（均优先使用 /Game/KeMuSan/Meshes/*，缺失则回退 BasicShapes）
	UStaticMesh* ExamBodyMesh = KeMuSanAssets::ExamCarBody();
	UStaticMesh* ExamIntMesh = KeMuSanAssets::ExamCarInterior();
	UStaticMesh* ExamSteerMesh = KeMuSanAssets::ExamCarSteeringWheel();
	UStaticMesh* SedanWheelMesh = KeMuSanAssets::WheelSedan();
	UMaterialInterface* LampBaseMat = KeMuSanAssets::MatEmissiveLamp();
	UMaterialInterface* PaintBaseMat = KeMuSanAssets::MatCarPaint();

	auto MakeLamp = [&](const TCHAR* Name, const FVector& Loc, const FVector& Scale, const FLinearColor& Color, UStaticMeshComponent*& OutComp) -> UMaterialInstanceDynamic*
	{
		OutComp = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		OutComp->SetStaticMesh(CubeMesh);
		OutComp->SetRelativeLocation(Loc);
		OutComp->SetRelativeScale3D(Scale);
		OutComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		OutComp->ComponentTags.Add(TEXT("NonDeformable"));
		OutComp->SetupAttachment(Root);
		UMaterialInstanceDynamic* DynMat = UMaterialInstanceDynamic::Create(LampBaseMat, this);
		DynMat->SetVectorParameterValue(FName("Color"), Color);
		DynMat->SetScalarParameterValue(FName("EmissiveBoost"), 0.0f);
		OutComp->SetMaterial(0, DynMat);
		return DynMat;
	};

	const FLinearColor ColorTrim(0.06f, 0.07f, 0.08f);

	if (ExamBodyMesh)
	{
		// 精雕三厢教练车外壳（车窗镂空，保证座舱视野与三面光学后视镜 100% 通透）
		Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
		Body->SetStaticMesh(ExamBodyMesh);
		Body->SetRelativeLocation(FVector::ZeroVector);
		Body->SetRelativeScale3D(FVector::OneVector);
		Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Body->ComponentTags.Add(TEXT("DeformableBody"));
		Body->SetupAttachment(Root);
		// 按材质槽名覆盖珍珠白金属漆，保留玻璃/黑饰条/镀铬/灯具各自真实 PBR 材质
		const int32 NumSlots = ExamBodyMesh->GetStaticMaterials().Num();
		for (int32 SlotIdx = 0; SlotIdx < NumSlots; ++SlotIdx)
		{
			const FString Lower = ExamBodyMesh->GetStaticMaterials()[SlotIdx].MaterialSlotName.ToString().ToLower();
			if (SlotIdx == 0 || Lower.Contains(TEXT("carpaint")) || Lower.Contains(TEXT("paint")) || Lower.Contains(TEXT("body")))
			{
				UMaterialInstanceDynamic* BodyDyn = UMaterialInstanceDynamic::Create(PaintBaseMat, this);
				BodyDyn->SetVectorParameterValue(FName("Color"), ColorBody);
				Body->SetMaterial(SlotIdx, BodyDyn);
				BodyPaintMats.Add(BodyDyn);
			}
		}

		// 保留 Cabin 引用指向内饰或透明占位（避免空指针）
		Cabin = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Cabin"));
		if (ExamIntMesh)
		{
			Cabin->SetStaticMesh(ExamIntMesh);
			// 将中控/仪表屏自发光槽替换为低调幽蓝夜间背光，消除夜晚惨白发光砖刺眼穿帮
			const int32 IntSlots = ExamIntMesh->GetStaticMaterials().Num();
			for (int32 SlotIdx = 0; SlotIdx < IntSlots; ++SlotIdx)
			{
				const FString Lower = ExamIntMesh->GetStaticMaterials()[SlotIdx].MaterialSlotName.ToString().ToLower();
				if (Lower.Contains(TEXT("headlight")) || Lower.Contains(TEXT("lamp")) || Lower.Contains(TEXT("screen")))
				{
					UMaterialInstanceDynamic* ScreenDyn = UMaterialInstanceDynamic::Create(LampBaseMat ? LampBaseMat : BaseMat, this);
					ScreenDyn->SetVectorParameterValue(FName("Color"), FLinearColor(0.03f, 0.12f, 0.24f));
					if (LampBaseMat)
					{
						ScreenDyn->SetScalarParameterValue(FName("EmissiveBoost"), 0.22f);
					}
					Cabin->SetMaterial(SlotIdx, ScreenDyn);
				}
			}
		}
		Cabin->SetRelativeLocation(FVector::ZeroVector);
		Cabin->SetRelativeScale3D(FVector::OneVector);
		Cabin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Cabin->ComponentTags.Add(TEXT("NonDeformable"));
		Cabin->SetupAttachment(Root);

		Dashboard = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Dashboard"));
		Dashboard->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Dashboard->ComponentTags.Add(TEXT("NonDeformable"));
		Dashboard->SetVisibility(false);
		Dashboard->SetupAttachment(Root);
	}
	else
	{
		// 回退路径：原有程序化立方体拼装车身
		const FLinearColor ColorGlass(0.05f, 0.07f, 0.10f);
		Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
		Body->SetStaticMesh(CubeMesh);
		Body->SetRelativeLocation(FVector(0.f, 0.f, 54.f));
		Body->SetRelativeScale3D(FVector(4.2f, 1.8f, 0.72f));
		Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Body->SetupAttachment(Root);
		UMaterialInstanceDynamic* BodyDyn = UMaterialInstanceDynamic::Create(BaseMat, this);
		BodyDyn->SetVectorParameterValue(FName("Color"), ColorBody);
		Body->SetMaterial(0, BodyDyn);
		BodyPaintMats.Add(BodyDyn);

		MakePart(TEXT("Hood"), CubeMesh, FVector(140.f, 0.f, 88.f), FVector(1.36f, 1.76f, 0.08f), FRotator::ZeroRotator, ColorBody);
		MakePart(TEXT("TrunkLid"), CubeMesh, FVector(-165.f, 0.f, 96.f), FVector(0.88f, 1.76f, 0.14f), FRotator::ZeroRotator, ColorBody);
		MakePart(TEXT("BeltlineL"), CubeMesh, FVector(-25.f, -87.f, 95.f), FVector(2.05f, 0.06f, 0.10f), FRotator::ZeroRotator, ColorTrim);
		MakePart(TEXT("BeltlineR"), CubeMesh, FVector(-25.f, 87.f, 95.f), FVector(2.05f, 0.06f, 0.10f), FRotator::ZeroRotator, ColorTrim);

		Cabin = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Cabin"));
		Cabin->SetStaticMesh(CubeMesh);
		Cabin->SetRelativeLocation(FVector(-20.f, 0.f, 183.f));
		Cabin->SetRelativeScale3D(FVector(2.15f, 1.70f, 0.12f));
		Cabin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Cabin->SetupAttachment(Root);
		UMaterialInstanceDynamic* CabinDyn = UMaterialInstanceDynamic::Create(BaseMat, this);
		CabinDyn->SetVectorParameterValue(FName("Color"), ColorBody);
		Cabin->SetMaterial(0, CabinDyn);

		MakePart(TEXT("RoofRailL"), CubeMesh, FVector(-20.f, -85.f, 183.f), FVector(2.15f, 0.08f, 0.12f), FRotator::ZeroRotator, ColorBody);
		MakePart(TEXT("RoofRailR"), CubeMesh, FVector(-20.f, 85.f, 183.f), FVector(2.15f, 0.08f, 0.12f), FRotator::ZeroRotator, ColorBody);
		MakePart(TEXT("FrontHeader"), CubeMesh, FVector(84.f, 0.f, 182.f), FVector(0.14f, 1.66f, 0.10f), FRotator::ZeroRotator, ColorBody);
		MakePart(TEXT("RearHeader"), CubeMesh, FVector(-124.f, 0.f, 182.f), FVector(0.16f, 1.66f, 0.10f), FRotator::ZeroRotator, ColorBody);
		MakePart(TEXT("PillarFL"), CubeMesh, FVector(68.f, -88.f, 138.f), FVector(0.14f, 0.06f, 0.86f), FRotator(-18.f, 0.f, 0.f), ColorBody);
		MakePart(TEXT("PillarFR"), CubeMesh, FVector(68.f, 88.f, 138.f), FVector(0.14f, 0.06f, 0.86f), FRotator(-18.f, 0.f, 0.f), ColorBody);
		MakePart(TEXT("PillarML"), CubeMesh, FVector(-25.f, -87.f, 138.f), FVector(0.12f, 0.05f, 0.86f), FRotator::ZeroRotator, ColorTrim);
		MakePart(TEXT("PillarMR"), CubeMesh, FVector(-25.f, 87.f, 138.f), FVector(0.12f, 0.05f, 0.86f), FRotator::ZeroRotator, ColorTrim);
		MakePart(TEXT("PillarRL"), CubeMesh, FVector(-120.f, -84.f, 138.f), FVector(0.38f, 0.10f, 0.86f), FRotator(18.f, 0.f, 0.f), ColorBody);
		MakePart(TEXT("PillarRR"), CubeMesh, FVector(-120.f, 84.f, 138.f), FVector(0.38f, 0.10f, 0.86f), FRotator(18.f, 0.f, 0.f), ColorBody);
		MakePart(TEXT("RearGlassL"), CubeMesh, FVector(-121.f, -55.f, 138.f), FVector(0.08f, 0.35f, 0.84f), FRotator(18.f, 0.f, 0.f), ColorGlass);
		MakePart(TEXT("RearGlassR"), CubeMesh, FVector(-121.f, 55.f, 138.f), FVector(0.08f, 0.35f, 0.84f), FRotator(18.f, 0.f, 0.f), ColorGlass);
		MakePart(TEXT("FrontBumper"), CubeMesh, FVector(212.f, 0.f, 44.f), FVector(0.16f, 1.84f, 0.28f), FRotator::ZeroRotator, ColorTrim);
		MakePart(TEXT("RearBumper"), CubeMesh, FVector(-212.f, 0.f, 44.f), FVector(0.16f, 1.84f, 0.28f), FRotator::ZeroRotator, ColorTrim);
		MakePart(TEXT("SideSkirtL"), CubeMesh, FVector(0.f, -89.f, 26.f), FVector(3.2f, 0.06f, 0.14f), FRotator::ZeroRotator, ColorTrim);
		MakePart(TEXT("SideSkirtR"), CubeMesh, FVector(0.f, 89.f, 26.f), FVector(3.2f, 0.06f, 0.14f), FRotator::ZeroRotator, ColorTrim);

		const FLinearColor ColorSeat(0.10f, 0.11f, 0.14f);
		MakePart(TEXT("SeatBaseL"), CubeMesh, FVector(-15.f, -42.f, 66.f), FVector(0.48f, 0.44f, 0.16f), FRotator::ZeroRotator, ColorSeat);
		MakePart(TEXT("SeatBackL"), CubeMesh, FVector(-38.f, -42.f, 102.f), FVector(0.12f, 0.42f, 0.60f), FRotator(12.f, 0.f, 0.f), ColorSeat);
		MakePart(TEXT("SeatHeadL"), CubeMesh, FVector(-45.f, -42.f, 136.f), FVector(0.10f, 0.22f, 0.16f), FRotator(12.f, 0.f, 0.f), ColorSeat);
		MakePart(TEXT("SeatBaseR"), CubeMesh, FVector(-15.f, 42.f, 66.f), FVector(0.48f, 0.44f, 0.16f), FRotator::ZeroRotator, ColorSeat);
		MakePart(TEXT("SeatBackR"), CubeMesh, FVector(-38.f, 42.f, 102.f), FVector(0.12f, 0.42f, 0.60f), FRotator(12.f, 0.f, 0.f), ColorSeat);
		MakePart(TEXT("SeatHeadR"), CubeMesh, FVector(-45.f, 42.f, 136.f), FVector(0.10f, 0.22f, 0.16f), FRotator(12.f, 0.f, 0.f), ColorSeat);

		Dashboard = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Dashboard"));
		Dashboard->SetStaticMesh(CubeMesh);
		Dashboard->SetRelativeLocation(FVector(45.f, 0.f, 98.f));
		Dashboard->SetRelativeScale3D(FVector(0.40f, 1.62f, 0.22f));
		Dashboard->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Dashboard->SetupAttachment(Root);
		UMaterialInstanceDynamic* DashDyn = UMaterialInstanceDynamic::Create(BaseMat, this);
		DashDyn->SetVectorParameterValue(FName("Color"), FLinearColor(0.06f, 0.07f, 0.08f));
		Dashboard->SetMaterial(0, DashDyn);
	}

	// 车顶驾校标配“教练车”顶灯（保存成员引用，切换 A1/B2/军车时同步移至车顶高度）
	RoofSignBase = MakePart(TEXT("RoofSignBase"), CubeMesh, FVector(-18.f, 0.f, 142.5f), FVector(0.44f, 0.90f, 0.04f), FRotator::ZeroRotator, ColorTrim);
	RoofSignBox = MakePart(TEXT("RoofSign"), CubeMesh, FVector(-18.f, 0.f, 146.5f), FVector(0.40f, 0.85f, 0.08f), FRotator::ZeroRotator, FLinearColor(0.96f, 0.82f, 0.18f));
	RoofSignBase->ComponentTags.Add(TEXT("NonDeformable"));
	RoofSignBox->ComponentTags.Add(TEXT("NonDeformable"));

	auto CreateSignWidget = [&](const TCHAR* CompName, const FVector& Loc, const FRotator& Rot) -> UWidgetComponent*
	{
		UWidgetComponent* WC = CreateDefaultSubobject<UWidgetComponent>(CompName);
		WC->SetupAttachment(Root);
		WC->SetRelativeLocation(Loc);
		WC->SetRelativeRotation(Rot);
		WC->SetDrawSize(FVector2D(640.f, 64.f));
		WC->SetRelativeScale3D(FVector(0.125f, 0.125f, 0.125f));
		WC->SetWidgetSpace(EWidgetSpace::World);
		WC->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		return WC;
	};
	RoofSignWidgetF = CreateSignWidget(TEXT("RoofSignWidgetF"), FVector(2.5f, 0.f, 146.5f), FRotator(0.f, 0.f, 0.f));
	RoofSignWidgetR = CreateSignWidget(TEXT("RoofSignWidgetR"), FVector(-38.5f, 0.f, 146.5f), FRotator(0.f, 180.f, 0.f));

	// 方向盘（适配 BMW M2 低矮运动座舱，Pitch=-35° 面向主驾眼睛，局部 X 轴自转）
	SteeringWheel = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SteeringWheel"));
	SteeringWheel->SetRelativeLocation(FVector(24.f, -38.f, 97.f));
	SteeringWheel->SetRelativeRotation(FRotator(-35.f, 0.f, 0.f));
	SteeringWheel->SetRelativeScale3D(FVector::OneVector);
	SteeringWheel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SteeringWheel->ComponentTags.Add(TEXT("NonDeformable"));
	SteeringWheel->SetupAttachment(Root);
	if (ExamSteerMesh)
	{
		SteeringWheel->SetStaticMesh(ExamSteerMesh);
	}
	else
	{
		const float RimRadius = 18.f;
		const float SegLen = 2.f * PI * RimRadius / 16.f * 1.06f;
		const FLinearColor ColorSteerRim(0.06f, 0.06f, 0.07f);
		for (int32 i = 0; i < 16; ++i)
		{
			const float AngleDeg = i * (360.f / 16.f);
			const float AngleRad = FMath::DegreesToRadians(AngleDeg);
			UStaticMeshComponent* Seg = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("SteerRim_%d"), i));
			Seg->SetStaticMesh(CubeMesh);
			Seg->SetRelativeLocation(FVector(0.f, RimRadius * FMath::Cos(AngleRad), RimRadius * FMath::Sin(AngleRad)));
			Seg->SetRelativeRotation(FRotator(0.f, 0.f, -(AngleDeg + 90.f)));
			Seg->SetRelativeScale3D(FVector(0.035f, SegLen * 0.01f, 0.035f));
			Seg->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Seg->SetupAttachment(SteeringWheel);
			UMaterialInstanceDynamic* SegDyn = UMaterialInstanceDynamic::Create(BaseMat, this);
			SegDyn->SetVectorParameterValue(FName("Color"), ColorSteerRim);
			Seg->SetMaterial(0, SegDyn);
		}
		UStaticMeshComponent* SteerHub = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SteerHub"));
		SteerHub->SetStaticMesh(CylMesh);
		SteerHub->SetRelativeRotation(FRotator(90.f, 0.f, 0.f));
		SteerHub->SetRelativeScale3D(FVector(0.12f, 0.12f, 0.03f));
		SteerHub->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SteerHub->SetupAttachment(SteeringWheel);
		UMaterialInstanceDynamic* HubDyn = UMaterialInstanceDynamic::Create(BaseMat, this);
		HubDyn->SetVectorParameterValue(FName("Color"), FLinearColor(0.08f, 0.09f, 0.11f));
		SteerHub->SetMaterial(0, HubDyn);
		auto MakeSpoke = [&](const TCHAR* SpokeName, const FVector& Loc, const FVector& Scale)
		{
			UStaticMeshComponent* Sp = CreateDefaultSubobject<UStaticMeshComponent>(SpokeName);
			Sp->SetStaticMesh(CubeMesh);
			Sp->SetRelativeLocation(Loc);
			Sp->SetRelativeScale3D(Scale);
			Sp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Sp->SetupAttachment(SteeringWheel);
			UMaterialInstanceDynamic* SpDyn = UMaterialInstanceDynamic::Create(BaseMat, this);
			SpDyn->SetVectorParameterValue(FName("Color"), FLinearColor(0.16f, 0.18f, 0.22f));
			Sp->SetMaterial(0, SpDyn);
		};
		MakeSpoke(TEXT("SpokeL"), FVector(0.f, -9.5f, 0.f), FVector(0.025f, 0.12f, 0.03f));
		MakeSpoke(TEXT("SpokeR"), FVector(0.f, 9.5f, 0.f), FVector(0.025f, 0.12f, 0.03f));
		MakeSpoke(TEXT("SpokeB"), FVector(0.f, 0.f, -9.5f), FVector(0.025f, 0.03f, 0.12f));
	}

	// 四轮：新 SM_Wheel_Sedan 自身轮轴已沿 Y 轴，绝不叠加旧版圆柱 Roll=90°！
	auto MakeWheel = [&](const TCHAR* Name, const FVector& Loc, bool bRightSide) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* W = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		if (SedanWheelMesh)
		{
			W->SetStaticMesh(SedanWheelMesh);
			W->SetRelativeLocation(Loc);
			W->SetRelativeRotation(FRotator(0.f, bRightSide ? 180.f : 0.f, 0.f));
			W->SetRelativeScale3D(FVector::OneVector);
		}
		else
		{
			W->SetStaticMesh(CylMesh);
			W->SetRelativeLocation(Loc);
			W->SetRelativeRotation(FRotator(0.f, 0.f, 90.f));
			W->SetRelativeScale3D(FVector(0.68f, 0.68f, 0.24f));
			UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(BaseMat, this);
			D->SetVectorParameterValue(FName("Color"), ColorWheel);
			W->SetMaterial(0, D);
		}
		W->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		W->ComponentTags.Add(TEXT("WheelVisual"));
		W->SetupAttachment(Root);
		return W;
	};
	WheelFL = MakeWheel(TEXT("WheelFL"), FVector(134.f, -81.f, 32.5f), false);
	WheelFR = MakeWheel(TEXT("WheelFR"), FVector(134.f, 81.f, 32.5f), true);
	WheelRL = MakeWheel(TEXT("WheelRL"), FVector(-124.f, -81.f, 32.5f), false);
	WheelRR = MakeWheel(TEXT("WheelRR"), FVector(-124.f, 81.f, 32.5f), true);

	if (!SedanWheelMesh)
	{
		const FLinearColor ColorRim(0.72f, 0.74f, 0.78f);
		auto MakeRim = [&](const TCHAR* Name, const FVector& Loc) -> UStaticMeshComponent*
		{
			UStaticMeshComponent* Rim = CreateDefaultSubobject<UStaticMeshComponent>(Name);
			Rim->SetStaticMesh(CylMesh);
			Rim->SetRelativeLocation(Loc);
			Rim->SetRelativeRotation(FRotator(0.f, 0.f, 90.f));
			Rim->SetRelativeScale3D(FVector(0.46f, 0.46f, 0.04f));
			Rim->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Rim->SetupAttachment(Root);
			UMaterialInstanceDynamic* RimDyn = UMaterialInstanceDynamic::Create(BaseMat, this);
			RimDyn->SetVectorParameterValue(FName("Color"), ColorRim);
			Rim->SetMaterial(0, RimDyn);
			return Rim;
		};
		RimFL = MakeRim(TEXT("RimFL"), FVector(135.f, -94.3f, 34.f));
		RimFR = MakeRim(TEXT("RimFR"), FVector(135.f, 94.3f, 34.f));
		RimRL = MakeRim(TEXT("RimRL"), FVector(-135.f, -94.3f, 34.f));
		RimRR = MakeRim(TEXT("RimRR"), FVector(-135.f, 94.3f, 34.f));
	}

	// 前照灯 / 尾灯 / 转向灯（使用真实 BMW M2 自带灯组时隐藏外挂方块灯，避免凸出车尾）
	LightMatL = MakeLamp(TEXT("LightFL"), FVector(223.f, -66.f, 66.f), FVector(0.10f, 0.28f, 0.12f), FLinearColor(0.12f, 0.12f, 0.10f), LightFL);
	LightMatR = MakeLamp(TEXT("LightFR"), FVector(223.f, 66.f, 66.f), FVector(0.10f, 0.28f, 0.12f), FLinearColor(0.12f, 0.12f, 0.10f), LightFR);

	TailMatL = MakeLamp(TEXT("TailL"), FVector(-223.f, -66.f, 78.f), FVector(0.10f, 0.28f, 0.12f), FLinearColor(0.26f, 0.02f, 0.02f), TailL);
	TailMatR = MakeLamp(TEXT("TailR"), FVector(-223.f, 66.f, 78.f), FVector(0.10f, 0.28f, 0.12f), FLinearColor(0.26f, 0.02f, 0.02f), TailR);

	SigMatL = MakeLamp(TEXT("SigL"), FVector(-223.f, -84.f, 78.f), FVector(0.10f, 0.12f, 0.10f), FLinearColor(0.20f, 0.14f, 0.03f), SigL);
	SigMatR = MakeLamp(TEXT("SigR"), FVector(-223.f, 84.f, 78.f), FVector(0.10f, 0.12f, 0.10f), FLinearColor(0.20f, 0.14f, 0.03f), SigR);
	if (ExamBodyMesh)
	{
		LightFL->SetVisibility(false); LightFR->SetVisibility(false);
		TailL->SetVisibility(false); TailR->SetVisibility(false);
		SigL->SetVisibility(false); SigR->SetVisibility(false);
	}

	// 追尾摄像机（bInheritYaw 设为 true，转弯时严密跟车追尾，杜绝90°/180°弯道视角失跟）
	SpringArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("SpringArm"));
	SpringArm->SetupAttachment(Root);
	SpringArm->TargetArmLength = 680.f;
	SpringArm->SetRelativeLocation(FVector(-40.f, 0.f, 120.f));
	SpringArm->SetRelativeRotation(FRotator(-11.f, 0.f, 0.f));
	SpringArm->bDoCollisionTest = false;
	SpringArm->bInheritPitch = false;
	SpringArm->bInheritYaw = true;
	SpringArm->bInheritRoll = false;
	SpringArm->bEnableCameraLag = true;
	SpringArm->CameraLagSpeed = 8.f;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(SpringArm);
	Camera->FieldOfView = 95.f;

	// 第一人称座舱摄像机（适配 BMW M2 主驾视点，移至风挡后方清晰开阔位置）
	CockpitCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("CockpitCamera"));
	CockpitCamera->SetupAttachment(Root);
	CockpitCamera->SetRelativeLocation(FVector(4.f, -38.f, 118.f));
	CockpitCamera->SetRelativeRotation(FRotator(-7.f, 0.f, 0.f));
	CockpitCamera->FieldOfView = 85.f;
	CockpitCamera->bAutoActivate = false;

	// 真实光学后视镜捕获组件（左镜外展 Yaw 196°，右镜外展 Yaw 164°，中央镜居中透过后风挡 FOV 35°）
	LeftMirrorCapture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("LeftMirrorCapture"));
	LeftMirrorCapture->SetupAttachment(Root);
	LeftMirrorCapture->SetRelativeLocation(FVector(64.f, -108.f, 96.f));
	LeftMirrorCapture->SetRelativeRotation(FRotator(-2.f, 196.f, 0.f));
	LeftMirrorCapture->FOVAngle = 55.f;
	LeftMirrorCapture->CaptureSource = SCS_FinalColorLDR;
	LeftMirrorCapture->bCaptureEveryFrame = false;
	LeftMirrorCapture->bCaptureOnMovement = false;
	LeftMirrorCapture->bOverride_CustomNearClippingPlane = true;
	LeftMirrorCapture->CustomNearClippingPlane = 10.0f;

	RightMirrorCapture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("RightMirrorCapture"));
	RightMirrorCapture->SetupAttachment(Root);
	RightMirrorCapture->SetRelativeLocation(FVector(64.f, 108.f, 96.f));
	RightMirrorCapture->SetRelativeRotation(FRotator(-3.f, 164.f, 0.f));
	RightMirrorCapture->FOVAngle = 55.f;
	RightMirrorCapture->CaptureSource = SCS_FinalColorLDR;
	RightMirrorCapture->bCaptureEveryFrame = false;
	RightMirrorCapture->bCaptureOnMovement = false;
	RightMirrorCapture->bOverride_CustomNearClippingPlane = true;
	RightMirrorCapture->CustomNearClippingPlane = 10.0f;

	InteriorMirrorCapture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("InteriorMirrorCapture"));
	InteriorMirrorCapture->SetupAttachment(Root);
	InteriorMirrorCapture->SetRelativeLocation(FVector(-210.f, 0.0f, 134.f));
	InteriorMirrorCapture->SetRelativeRotation(FRotator(-1.f, 180.f, 0.f));
	InteriorMirrorCapture->FOVAngle = 35.f;
	InteriorMirrorCapture->CaptureSource = SCS_FinalColorLDR;
	InteriorMirrorCapture->bCaptureEveryFrame = false;
	InteriorMirrorCapture->bCaptureOnMovement = false;
	InteriorMirrorCapture->bOverride_CustomNearClippingPlane = true;
	InteriorMirrorCapture->CustomNearClippingPlane = 10.0f;

	// 真实前照远/近光聚光灯与尾灯地面红光（默认关闭零白天性能损耗，开灯 L / 闪灯 J 或夜晚自动照亮路面）
	auto InitHeadlight = [this](const TCHAR* Name, float OffsetY) -> USpotLightComponent*
	{
		USpotLightComponent* Spot = CreateDefaultSubobject<USpotLightComponent>(Name);
		Spot->SetupAttachment(Root);
		Spot->SetRelativeLocation(FVector(215.f, OffsetY, 66.f));
		Spot->SetRelativeRotation(FRotator(-7.f, 0.f, 0.f));
		Spot->SetIntensityUnits(ELightUnits::Lumens);
		Spot->SetIntensity(0.f);
		Spot->SetAttenuationRadius(4500.f);
		Spot->SetInnerConeAngle(18.f);
		Spot->SetOuterConeAngle(42.f);
		Spot->SetLightColor(FLinearColor(1.0f, 0.96f, 0.86f));
		Spot->SetCastShadows(false);
		Spot->SetVisibility(false);
		return Spot;
	};
	HeadlightSpotL = InitHeadlight(TEXT("HeadlightSpotL"), -68.f);
	HeadlightSpotR = InitHeadlight(TEXT("HeadlightSpotR"), 68.f);

	TaillightGlow = CreateDefaultSubobject<UPointLightComponent>(TEXT("TaillightGlow"));
	TaillightGlow->SetupAttachment(Root);
	// 严格限制衰减半径 210cm，仅照亮车尾后方路面，杜绝红光穿透车身倒灌污染座舱与后视镜
	TaillightGlow->SetRelativeLocation(FVector(-242.f, 0.f, 54.f));
	TaillightGlow->SetIntensityUnits(ELightUnits::Lumens);
	TaillightGlow->SetIntensity(0.f);
	TaillightGlow->SetAttenuationRadius(210.f);
	TaillightGlow->SetLightColor(FLinearColor(1.0f, 0.08f, 0.06f));
	TaillightGlow->SetCastShadows(false);
	TaillightGlow->SetVisibility(false);

	// 3D 实体仿真双雨刮器（装于前风挡玻璃底部，雨天自动左右摆动刮水）
	auto BuildWiper = [&](const TCHAR* PivotName, const TCHAR* ArmName, const TCHAR* BladeName, const FVector& PivotLoc) -> USceneComponent*
	{
		USceneComponent* Pivot = CreateDefaultSubobject<USceneComponent>(PivotName);
		Pivot->SetupAttachment(Root);
		Pivot->SetRelativeLocation(PivotLoc);
		UStaticMeshComponent* Arm = CreateDefaultSubobject<UStaticMeshComponent>(ArmName);
		Arm->SetStaticMesh(CubeMesh);
		Arm->SetupAttachment(Pivot);
		Arm->SetRelativeLocation(FVector(-6.f, 22.f, 1.5f));
		Arm->SetRelativeRotation(FRotator(0.f, -14.f, 0.f));
		Arm->SetRelativeScale3D(FVector(0.03f, 0.44f, 0.025f));
		Arm->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Arm->SetCastShadow(false);
		Arm->ComponentTags.Add(TEXT("NonDeformable"));
		UMaterialInstanceDynamic* DarkMat = UMaterialInstanceDynamic::Create(BaseMat, this);
		DarkMat->SetVectorParameterValue(FName("Color"), FLinearColor(0.035f, 0.038f, 0.045f));
		Arm->SetMaterial(0, DarkMat);

		UStaticMeshComponent* Blade = CreateDefaultSubobject<UStaticMeshComponent>(BladeName);
		Blade->SetStaticMesh(CubeMesh);
		Blade->SetupAttachment(Pivot);
		Blade->SetRelativeLocation(FVector(-11.5f, 32.f, 2.2f));
		Blade->SetRelativeRotation(FRotator(0.f, -8.f, 0.f));
		Blade->SetRelativeScale3D(FVector(0.022f, 0.46f, 0.032f));
		Blade->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Blade->SetCastShadow(false);
		Blade->ComponentTags.Add(TEXT("NonDeformable"));
		Blade->SetMaterial(0, DarkMat);
		return Pivot;
	};
	WiperPivotL = BuildWiper(TEXT("WiperPivotL"), TEXT("WiperArmL"), TEXT("WiperBladeL"), FVector(98.f, -44.f, 94.f));
	WiperPivotR = BuildWiper(TEXT("WiperPivotR"), TEXT("WiperArmR"), TEXT("WiperBladeR"), FVector(101.f, 6.f, 94.f));

	// 驾校教练车风挡下沿实体小圆贴标（仅开启看点模式 X 时显露，保持原基线纯净）
	auto MakeDashMarker = [&](const TCHAR* Name, const FVector& Loc, const FLinearColor& Col) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* M = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		M->SetStaticMesh(CylMesh);
		M->SetupAttachment(Root);
		M->SetRelativeLocation(Loc);
		M->SetRelativeRotation(FRotator(68.f, 0.f, 0.f));
		M->SetRelativeScale3D(FVector(0.036f, 0.036f, 0.008f));
		M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		M->SetCastShadow(false);
		M->SetVisibility(false);
		M->ComponentTags.Add(TEXT("NonDeformable"));
		UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(LampBaseMat ? LampBaseMat : BaseMat, this);
		D->SetVectorParameterValue(FName("Color"), Col);
		if (LampBaseMat) { D->SetScalarParameterValue(FName("EmissiveBoost"), 2.2f); }
		M->SetMaterial(0, D);
		return M;
	};
	DashMarkerLeft = MakeDashMarker(TEXT("DashMarkerLeft"), FVector(86.f, -56.f, 95.f), FLinearColor(1.0f, 0.78f, 0.12f));
	DashMarker30cm = MakeDashMarker(TEXT("DashMarker30cm"), FVector(92.f, -20.f, 95.f), FLinearColor(1.0f, 0.18f, 0.16f));
	DashMarkerCenter = MakeDashMarker(TEXT("DashMarkerCenter"), FVector(92.f, 4.f, 95.f), FLinearColor(0.20f, 0.95f, 0.42f));

	// ---- 3D 实体座舱骨架（A 柱、顶梁、遮阳板、门窗沿、转向柱罩、三面实时后视镜、车型机盖、可动灯光旋钮/拨杆） ----
	UStaticMesh* VfxCardMesh = KeMuSanAssets::VfxCard();
	auto RegCockpitComp = [&](UPrimitiveComponent* Comp, bool bOnlyInCockpit)
	{
		if (!Comp) { return; }
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->ComponentTags.Add(TEXT("NonDeformable"));
		CockpitHiddenFromMirrors.Add(Comp);
		if (bOnlyInCockpit)
		{
			CockpitOnlyComps.Add(Comp);
			Comp->SetVisibility(false);
		}
	};
	auto MakeCockpitPart = [&](const TCHAR* Name, UStaticMesh* Mesh, const FLinearColor& Col, bool bOnlyInCockpit, UMaterialInterface* OverrideMat = nullptr, float EmissiveBoost = 0.f) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetStaticMesh(Mesh);
		C->SetupAttachment(Root);
		UMaterialInterface* MBase = OverrideMat ? OverrideMat : BaseMat;
		UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(MBase, this);
		D->SetVectorParameterValue(FName("Color"), Col);
		if (OverrideMat == LampBaseMat && EmissiveBoost >= 0.f)
		{
			D->SetScalarParameterValue(FName("EmissiveBoost"), EmissiveBoost);
		}
		C->SetMaterial(0, D);
		RegCockpitComp(C, bOnlyInCockpit);
		return C;
	};

	const FLinearColor ColorDarkTrim(0.055f, 0.060f, 0.070f);
	const FLinearColor ColorRoofLiner(0.26f, 0.27f, 0.29f);
	const FLinearColor ColorPillarInit(0.09f, 0.10f, 0.12f);

	// 1. 仅第一人称座舱可见的 A 柱、顶梁、遮阳板与门窗沿（避免第三人称追尾/俯视戳出车顶穿帮横梁）
	CockpitPillarL = MakeCockpitPart(TEXT("CockpitPillarL"), CubeMesh, ColorPillarInit, true);
	PillarMatInst = Cast<UMaterialInstanceDynamic>(CockpitPillarL->GetMaterial(0));
	CockpitPillarR = MakeCockpitPart(TEXT("CockpitPillarR"), CubeMesh, ColorPillarInit, true);
	if (PillarMatInst) { CockpitPillarR->SetMaterial(0, PillarMatInst); }

	CockpitRoofHeader = MakeCockpitPart(TEXT("CockpitRoofHeader"), CubeMesh, ColorRoofLiner, true);
	CockpitSunVisorL = MakeCockpitPart(TEXT("CockpitSunVisorL"), CubeMesh, FLinearColor(0.20f, 0.21f, 0.23f), true);
	CockpitSunVisorR = MakeCockpitPart(TEXT("CockpitSunVisorR"), CubeMesh, FLinearColor(0.20f, 0.21f, 0.23f), true);
	CockpitDoorSillL = MakeCockpitPart(TEXT("CockpitDoorSillL"), CubeMesh, ColorDarkTrim, true);
	CockpitDoorSillR = MakeCockpitPart(TEXT("CockpitDoorSillR"), CubeMesh, ColorDarkTrim, true);

	SteeringColumnShroud = MakeCockpitPart(TEXT("SteeringColumnShroud"), CylMesh, ColorDarkTrim, false);
	SteeringColumnShroud->SetRelativeLocation(FVector(36.f, -38.f, 94.5f));
	SteeringColumnShroud->SetRelativeRotation(FRotator(55.f, 0.f, 0.f));
	SteeringColumnShroud->SetRelativeScale3D(FVector(0.11f, 0.11f, 0.26f));

	// 2. 车内中央实体后视镜（常显，镜面实时贴 RenderTarget）
	CockpitInteriorMirrorArm = MakeCockpitPart(TEXT("CockpitInteriorMirrorArm"), CubeMesh, ColorDarkTrim, false);
	CockpitInteriorMirrorHousing = MakeCockpitPart(TEXT("CockpitInteriorMirrorHousing"), CubeMesh, FLinearColor(0.04f, 0.045f, 0.055f), false);
	CockpitInteriorMirrorGlass = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CockpitInteriorMirrorGlass"));
	CockpitInteriorMirrorGlass->SetStaticMesh(VfxCardMesh ? VfxCardMesh : CubeMesh);
	CockpitInteriorMirrorGlass->SetupAttachment(CockpitInteriorMirrorHousing);
	RegCockpitComp(CockpitInteriorMirrorGlass, false);

	// 3. 左/右车外 3D 实体后视镜（仅第一人称显示，避免与第三人称外部外壳重影，镜壳同步原厂换漆）
	auto BuildOuterMirror = [&](const TCHAR* PivotName, const TCHAR* MountName, const TCHAR* HousingName, const TCHAR* GlassName,
		USceneComponent*& OutPivot, UStaticMeshComponent*& OutMount, UStaticMeshComponent*& OutHousing, UStaticMeshComponent*& OutGlass)
	{
		OutPivot = CreateDefaultSubobject<USceneComponent>(PivotName);
		OutPivot->SetupAttachment(Root);
		OutMount = MakeCockpitPart(MountName, CubeMesh, ColorDarkTrim, true);
		OutMount->SetupAttachment(OutPivot);
		OutHousing = CreateDefaultSubobject<UStaticMeshComponent>(HousingName);
		OutHousing->SetStaticMesh(CubeMesh);
		OutHousing->SetupAttachment(OutPivot);
		UMaterialInstanceDynamic* HousingPaint = UMaterialInstanceDynamic::Create(PaintBaseMat, this);
		HousingPaint->SetVectorParameterValue(FName("Color"), ColorBody);
		OutHousing->SetMaterial(0, HousingPaint);
		BodyPaintMats.Add(HousingPaint);
		RegCockpitComp(OutHousing, true);

		OutGlass = CreateDefaultSubobject<UStaticMeshComponent>(GlassName);
		OutGlass->SetStaticMesh(VfxCardMesh ? VfxCardMesh : CubeMesh);
		OutGlass->SetupAttachment(OutPivot);
		RegCockpitComp(OutGlass, true);
	};
	BuildOuterMirror(TEXT("CockpitMirrorPivotL"), TEXT("CockpitMirrorMountL"), TEXT("CockpitMirrorHousingL"), TEXT("CockpitMirrorGlassL"),
		CockpitMirrorPivotL, CockpitMirrorMountL, CockpitMirrorHousingL, CockpitMirrorGlassL);
	BuildOuterMirror(TEXT("CockpitMirrorPivotR"), TEXT("CockpitMirrorMountR"), TEXT("CockpitMirrorHousingR"), TEXT("CockpitMirrorGlassR"),
		CockpitMirrorPivotR, CockpitMirrorMountR, CockpitMirrorHousingR, CockpitMirrorGlassR);

	// 4. 车型专属前机盖与立体双棱筋（仅第一人称显示；单独存材质以便军车猛士切哑光军绿而不污染轿车漆色）
	auto MakeHoodPart = [&](const TCHAR* Name, bool bAccent) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* H = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		H->SetStaticMesh(CubeMesh);
		H->SetupAttachment(Root);
		UMaterialInstanceDynamic* HPaint = UMaterialInstanceDynamic::Create(PaintBaseMat, this);
		HPaint->SetVectorParameterValue(FName("Color"), bAccent ? ColorBody * 0.92f : ColorBody);
		H->SetMaterial(0, HPaint);
		if (bAccent) { CockpitHoodRidgeMat = HPaint; }
		else { CockpitHoodMat = HPaint; }
		RegCockpitComp(H, true);
		return H;
	};
	CockpitHoodPanel = MakeHoodPart(TEXT("CockpitHoodPanel"), false);
	CockpitHoodRidgeL = MakeHoodPart(TEXT("CockpitHoodRidgeL"), true);
	CockpitHoodRidgeR = MakeHoodPart(TEXT("CockpitHoodRidgeR"), true);

	// 5. 方向盘左侧灯光/转向拨杆（常显，清晰露在方向盘左缘外侧）
	LightStalkPivot = CreateDefaultSubobject<USceneComponent>(TEXT("LightStalkPivot"));
	LightStalkPivot->SetupAttachment(Root);
	LightStalkPivot->SetRelativeLocation(FVector(27.f, -45.f, 99.f));

	LightStalkShaft = MakeCockpitPart(TEXT("LightStalkShaft"), CylMesh, ColorDarkTrim, false);
	LightStalkShaft->SetupAttachment(LightStalkPivot);
	LightStalkShaft->SetRelativeLocation(FVector(0.f, -10.5f, 0.f));
	LightStalkShaft->SetRelativeRotation(FRotator(0.f, 0.f, 90.f));
	LightStalkShaft->SetRelativeScale3D(FVector(0.026f, 0.026f, 0.21f));

	LightStalkTwistRing = MakeCockpitPart(TEXT("LightStalkTwistRing"), CylMesh, FLinearColor(0.11f, 0.12f, 0.14f), false);
	LightStalkTwistRing->SetupAttachment(LightStalkPivot);
	LightStalkTwistRing->SetRelativeLocation(FVector(0.f, -19.5f, 0.f));
	LightStalkTwistRing->SetRelativeRotation(FRotator(0.f, 0.f, 90.f));
	LightStalkTwistRing->SetRelativeScale3D(FVector(0.042f, 0.042f, 0.055f));

	LightStalkTwistDot = MakeCockpitPart(TEXT("LightStalkTwistDot"), CubeMesh, FLinearColor(0.25f, 0.98f, 0.48f), false, LampBaseMat, 0.2f);
	LightStalkTwistDot->SetupAttachment(LightStalkTwistRing);
	LightStalkTwistDot->SetRelativeLocation(FVector(-52.f, 0.f, 0.f));
	LightStalkTwistDot->SetRelativeScale3D(FVector(0.22f, 0.28f, 0.28f));
	StalkTwistDotMat = Cast<UMaterialInstanceDynamic>(LightStalkTwistDot->GetMaterial(0));

	LightStalkFogRing = MakeCockpitPart(TEXT("LightStalkFogRing"), CylMesh, FLinearColor(0.14f, 0.15f, 0.17f), false);
	LightStalkFogRing->SetupAttachment(LightStalkPivot);
	LightStalkFogRing->SetRelativeLocation(FVector(0.f, -12.8f, 0.f));
	LightStalkFogRing->SetRelativeRotation(FRotator(0.f, 0.f, 90.f));
	LightStalkFogRing->SetRelativeScale3D(FVector(0.036f, 0.036f, 0.036f));

	LightStalkFogDot = MakeCockpitPart(TEXT("LightStalkFogDot"), CubeMesh, FLinearColor(1.0f, 0.62f, 0.10f), false, LampBaseMat, 0.2f);
	LightStalkFogDot->SetupAttachment(LightStalkFogRing);
	LightStalkFogDot->SetRelativeLocation(FVector(-52.f, 0.f, 0.f));
	LightStalkFogDot->SetRelativeScale3D(FVector(0.24f, 0.30f, 0.30f));
	StalkFogDotMat = Cast<UMaterialInstanceDynamic>(LightStalkFogDot->GetMaterial(0));

	// 6. 方向盘右侧雨刮拨杆（雨天自动抬升）
	WiperStalkPivot = CreateDefaultSubobject<USceneComponent>(TEXT("WiperStalkPivot"));
	WiperStalkPivot->SetupAttachment(Root);
	WiperStalkPivot->SetRelativeLocation(FVector(29.f, -33.f, 95.5f));
	WiperStalkShaft = MakeCockpitPart(TEXT("WiperStalkShaft"), CylMesh, ColorDarkTrim, false);
	WiperStalkShaft->SetupAttachment(WiperStalkPivot);
	WiperStalkShaft->SetRelativeLocation(FVector(0.f, 9.5f, 0.f));
	WiperStalkShaft->SetRelativeRotation(FRotator(0.f, 0.f, 90.f));
	WiperStalkShaft->SetRelativeScale3D(FVector(0.025f, 0.025f, 0.19f));

	// 7. 德系大众专属：方向盘左下方独立圆形灯光旋钮（韩系/法系自动隐藏，改显饰板）
	DashLightKnobBase = MakeCockpitPart(TEXT("DashLightKnobBase"), CylMesh, FLinearColor(0.07f, 0.08f, 0.095f), false);
	DashLightKnobBase->SetRelativeLocation(FVector(23.f, -66.f, 98.f));
	DashLightKnobBase->SetRelativeRotation(FRotator(68.f, 150.f, 0.f)); // +Z 指向主驾眼睛方向
	DashLightKnobBase->SetRelativeScale3D(FVector(0.115f, 0.115f, 0.022f));

	DashLightKnobDialPivot = CreateDefaultSubobject<USceneComponent>(TEXT("DashLightKnobDialPivot"));
	DashLightKnobDialPivot->SetupAttachment(DashLightKnobBase);
	DashLightKnobDialPivot->SetRelativeLocation(FVector(0.f, 0.f, 55.f)); // 沿基座 +Z 面向主驾

	DashLightKnobDial = MakeCockpitPart(TEXT("DashLightKnobDial"), CylMesh, FLinearColor(0.16f, 0.17f, 0.20f), false);
	DashLightKnobDial->SetupAttachment(DashLightKnobDialPivot);
	DashLightKnobDial->SetRelativeScale3D(FVector(0.62f, 0.62f, 1.35f));

	DashLightKnobPointer = MakeCockpitPart(TEXT("DashLightKnobPointer"), CubeMesh, FLinearColor(0.95f, 0.96f, 0.98f), false, LampBaseMat, 1.6f);
	DashLightKnobPointer->SetupAttachment(DashLightKnobDialPivot);
	DashLightKnobPointer->SetRelativeLocation(FVector(0.f, 0.f, 75.f));
	DashLightKnobPointer->SetRelativeScale3D(FVector(0.14f, 0.78f, 0.45f));
	DashKnobPointerMat = Cast<UMaterialInstanceDynamic>(DashLightKnobPointer->GetMaterial(0));

	// 旋钮外圈三枚刻度指示点（0=关 / 示廓 / 近光）
	auto MakeKnobDot = [&](const TCHAR* Name, float AngDeg, const FLinearColor& Col, float Boost) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* D = MakeCockpitPart(Name, CubeMesh, Col, false, LampBaseMat, Boost);
		D->SetupAttachment(DashLightKnobBase);
		const float Rad = FMath::DegreesToRadians(AngDeg);
		D->SetRelativeLocation(FVector(FMath::Cos(Rad) * 44.f, FMath::Sin(Rad) * 44.f, 56.f));
		D->SetRelativeScale3D(FVector(0.13f, 0.13f, 0.25f));
		return D;
	};
	DashLightKnobDotOff = MakeKnobDot(TEXT("DashLightKnobDotOff"), -50.f, FLinearColor(0.85f, 0.85f, 0.88f), 0.8f);
	DashLightKnobDotOutline = MakeKnobDot(TEXT("DashLightKnobDotOutline"), 0.f, FLinearColor(0.18f, 0.96f, 0.44f), 0.4f);
	DashKnobDotOutlineMat = Cast<UMaterialInstanceDynamic>(DashLightKnobDotOutline->GetMaterial(0));
	DashLightKnobDotLow = MakeKnobDot(TEXT("DashLightKnobDotLow"), 50.f, FLinearColor(0.18f, 0.96f, 0.44f), 0.4f);
	DashKnobDotLowMat = Cast<UMaterialInstanceDynamic>(DashLightKnobDotLow->GetMaterial(0));

	// 韩系/法系无旋钮处的平齐仪表台空白饰板
	DashBlankPlate = MakeCockpitPart(TEXT("DashBlankPlate"), CubeMesh, FLinearColor(0.065f, 0.072f, 0.085f), false);
	DashBlankPlate->SetRelativeLocation(FVector(23.f, -66.f, 98.f));
	DashBlankPlate->SetRelativeRotation(FRotator(0.f, -20.f, 0.f));
	DashBlankPlate->SetRelativeScale3D(FVector(0.015f, 0.12f, 0.10f));
	DashBlankPlate->SetVisibility(false);

	// ---- 缓存默认 1.6L 汽油机扭矩曲线，供切回 C 照轿车时精确还原 ----
	for (int32 i = 0; i < 32; ++i)
	{
		GasolineTorqueLUT[i] = EngineConfig.TorqueLUT[i];
	}

	// ---- A1 大客 / B2 重卡 / 军照猛士与 6×6 战术卡车 外部静态网格群（默认全隐藏、NoCollision、NonDeformable） ----
	auto MakeFleetMesh = [&](const TCHAR* Name, UStaticMesh* Mesh, UMaterialInterface* Slot0Override, const FLinearColor& Slot0Color, TObjectPtr<UMaterialInstanceDynamic>& OutMat) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(Root);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->ComponentTags.Add(TEXT("NonDeformable"));
		C->SetVisibility(false);
		if (Mesh)
		{
			C->SetStaticMesh(Mesh);
			if (Slot0Override)
			{
				UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Slot0Override, this);
				D->SetVectorParameterValue(FName("Color"), Slot0Color);
				C->SetMaterial(0, D);
				OutMat = D;
			}
		}
		return C;
	};
	UMaterialInterface* MatteBaseMat = KeMuSanAssets::MatMatte();
	const FLinearColor MilGreen(0.20f, 0.27f, 0.16f);
	HeavyCabMesh = MakeFleetMesh(TEXT("HeavyCabMesh"), KeMuSanAssets::HeavyTruckCab(), PaintBaseMat, FLinearColor(0.10f, 0.30f, 0.62f), HeavyCabPaintMat);
	TObjectPtr<UMaterialInstanceDynamic> DummyCargoMat = nullptr;
	HeavyCargoMesh = MakeFleetMesh(TEXT("HeavyCargoMesh"), KeMuSanAssets::HeavyTruckCargo(), MatteBaseMat ? MatteBaseMat : BaseMat, FLinearColor(0.72f, 0.34f, 0.12f), DummyCargoMat);
	TObjectPtr<UMaterialInstanceDynamic> DummyBusMat = nullptr;
	BusBodyMesh = MakeFleetMesh(TEXT("BusBodyMesh"), KeMuSanAssets::ExamBusBody(), PaintBaseMat, FLinearColor(0.12f, 0.42f, 0.78f), DummyBusMat);
	MilitaryVanMesh = MakeFleetMesh(TEXT("MilitaryVanMesh"), KeMuSanAssets::TrafficVanBody(), MatteBaseMat ? MatteBaseMat : BaseMat, MilGreen, MilitaryVanPaintMat);
	MilitaryCargoMesh = MakeFleetMesh(TEXT("MilitaryCargoMesh"), KeMuSanAssets::MilitaryTruckCargo(), MatteBaseMat ? MatteBaseMat : BaseMat, MilGreen, MilitaryCargoPaintMat);
	if (MilitaryCargoMesh && MatteBaseMat && KeMuSanAssets::MilitaryTruckCargo() && KeMuSanAssets::MilitaryTruckCargo()->GetStaticMaterials().Num() > 1)
	{
		UMaterialInstanceDynamic* CanvasMat = UMaterialInstanceDynamic::Create(MatteBaseMat, this);
		CanvasMat->SetVectorParameterValue(FName("Color"), FLinearColor(0.24f, 0.30f, 0.19f));
		MilitaryCargoMesh->SetMaterial(1, CanvasMat);
	}

	// 6 颗重型车轮（大客/猛士启用前 4 颗，重卡/军卡启用全部 6 颗）
	UStaticMesh* TruckWheelMesh = KeMuSanAssets::WheelTruck();
	for (int32 i = 0; i < 6; ++i)
	{
		UStaticMeshComponent* W = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("HeavyWheel_%d"), i));
		W->SetupAttachment(Root);
		W->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		W->ComponentTags.Add(TEXT("WheelVisual"));
		W->ComponentTags.Add(TEXT("NonDeformable"));
		W->SetVisibility(false);
		W->SetStaticMesh(TruckWheelMesh ? TruckWheelMesh : CylMesh);
		HeavyWheels[i] = W;
	}

	// 军用战术外挂件（防撞牛栏、长鞭通信天线、防空遮光灯罩、红白警示顶灯）
	MilitaryGearRoot = CreateDefaultSubobject<USceneComponent>(TEXT("MilitaryGearRoot"));
	MilitaryGearRoot->SetupAttachment(Root);
	MilitaryGearRoot->SetVisibility(false, true);

	auto MakeMilGear = [&](const TCHAR* Name, UStaticMesh* Mesh, const FVector& Loc, const FVector& Scale, const FLinearColor& Col, UMaterialInterface* OverrideMat = nullptr) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* G = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		G->SetupAttachment(MilitaryGearRoot);
		G->SetStaticMesh(Mesh);
		G->SetRelativeLocation(Loc);
		G->SetRelativeScale3D(Scale);
		G->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		G->ComponentTags.Add(TEXT("NonDeformable"));
		G->SetVisibility(false);
		UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(OverrideMat ? OverrideMat : BaseMat, this);
		D->SetVectorParameterValue(FName("Color"), Col);
		if (OverrideMat == LampBaseMat) { D->SetScalarParameterValue(FName("EmissiveBoost"), 2.2f); }
		G->SetMaterial(0, D);
		return G;
	};
	const FLinearColor BullDark(0.05f, 0.06f, 0.05f);
	MilBullbarL = MakeMilGear(TEXT("MilBullbarL"), CubeMesh, FVector(0.f, -52.f, 0.f), FVector(0.08f, 0.08f, 0.62f), BullDark);
	MilBullbarR = MakeMilGear(TEXT("MilBullbarR"), CubeMesh, FVector(0.f, 52.f, 0.f), FVector(0.08f, 0.08f, 0.62f), BullDark);
	MilBullbarTop = MakeMilGear(TEXT("MilBullbarTop"), CubeMesh, FVector(0.f, 0.f, 24.f), FVector(0.08f, 1.32f, 0.08f), BullDark);
	MilAntenna = MakeMilGear(TEXT("MilAntenna"), CylMesh, FVector(-220.f, 92.f, 155.f), FVector(0.022f, 0.022f, 2.2f), BullDark);
	MilBlackoutHoodL = MakeMilGear(TEXT("MilBlackoutHoodL"), CubeMesh, FVector(2.f, -66.f, 8.f), FVector(0.14f, 0.24f, 0.12f), MilGreen);
	MilBlackoutHoodR = MakeMilGear(TEXT("MilBlackoutHoodR"), CubeMesh, FVector(2.f, 66.f, 8.f), FVector(0.14f, 0.24f, 0.12f), MilGreen);
	MilRoofBeacon = MakeMilGear(TEXT("MilRoofBeacon"), CylMesh, FVector(-18.f, 0.f, 198.f), FVector(0.16f, 0.16f, 0.14f), FLinearColor(0.95f, 0.20f, 0.14f), LampBaseMat);
	MilArmorHood = MakeMilGear(TEXT("MilArmorHood"), CubeMesh, FVector(-86.f, 0.f, 52.f), FVector(1.18f, 1.26f, 0.09f), MilGreen, MatteBaseMat ? MatteBaseMat : BaseMat);
	MilArmorHood->SetRelativeRotation(FRotator(-3.5f, 0.f, 0.f));
	MilArmorHoodRib = MakeMilGear(TEXT("MilArmorHoodRib"), CubeMesh, FVector(-88.f, 0.f, 57.f), FVector(1.00f, 0.46f, 0.05f), MilGreen, MatteBaseMat ? MatteBaseMat : BaseMat);
	MilArmorHoodRib->SetRelativeRotation(FRotator(-3.5f, 0.f, 0.f));

	// 重型/大客/军用第一人称专属仪表台托板（仅在非轿车且第一人称下显示）
	HeavyCockpitDash = MakeCockpitPart(TEXT("HeavyCockpitDash"), CubeMesh, FLinearColor(0.065f, 0.070f, 0.078f), false);
	HeavyCockpitDash->SetVisibility(false);

	// 商用车（B2 重卡 / A1 大客）3D 四联翘板开关排：[示廓 / 近光 / 雾灯 / 双闪]
	CommercialRockerRoot = CreateDefaultSubobject<USceneComponent>(TEXT("CommercialRockerRoot"));
	CommercialRockerRoot->SetupAttachment(Root);
	CommercialRockerRoot->SetVisibility(false, true);

	RockerPanelBase = MakeCockpitPart(TEXT("RockerPanelBase"), CubeMesh, FLinearColor(0.04f, 0.045f, 0.055f), false);
	RockerPanelBase->SetupAttachment(CommercialRockerRoot);
	RockerPanelBase->SetRelativeScale3D(FVector(0.05f, 0.28f, 0.11f));
	RockerPanelBase->SetVisibility(false);

	const FLinearColor RockerCols[4] = {
		FLinearColor(0.20f, 0.95f, 0.45f),
		FLinearColor(0.25f, 0.72f, 1.00f),
		FLinearColor(1.00f, 0.65f, 0.10f),
		FLinearColor(1.00f, 0.18f, 0.14f),
	};
	for (int32 i = 0; i < 4; ++i)
	{
		const float RY = -9.5f + i * 6.3f;
		UStaticMeshComponent* Sw = MakeCockpitPart(*FString::Printf(TEXT("RockerSwitch_%d"), i), CubeMesh, FLinearColor(0.14f, 0.15f, 0.17f), false);
		Sw->SetupAttachment(CommercialRockerRoot);
		Sw->SetRelativeLocation(FVector(-3.0f, RY, 0.f));
		Sw->SetRelativeScale3D(FVector(0.028f, 0.048f, 0.078f));
		Sw->SetVisibility(false);
		RockerSwitches[i] = Sw;

		UStaticMeshComponent* Led = MakeCockpitPart(*FString::Printf(TEXT("RockerLed_%d"), i), CubeMesh, RockerCols[i], false, LampBaseMat, 0.25f);
		Led->SetupAttachment(Sw);
		Led->SetRelativeLocation(FVector(-52.f, 0.f, 24.f));
		Led->SetRelativeScale3D(FVector(0.22f, 0.70f, 0.18f));
		Led->SetVisibility(false);
		RockerLedStrips[i] = Led;
		RockerLedMats[i] = Cast<UMaterialInstanceDynamic>(Led->GetMaterial(0));
	}

	// 军照（猛士 / 6×6 军卡）3D 军用防空金属拨片开关盒：[防空管制 / 常态大灯 / 雾灯 / 双闪]
	MilitarySwitchRoot = CreateDefaultSubobject<USceneComponent>(TEXT("MilitarySwitchRoot"));
	MilitarySwitchRoot->SetupAttachment(Root);
	MilitarySwitchRoot->SetVisibility(false, true);

	MilSwitchBox = MakeCockpitPart(TEXT("MilSwitchBox"), CubeMesh, FLinearColor(0.14f, 0.19f, 0.11f), false);
	MilSwitchBox->SetupAttachment(MilitarySwitchRoot);
	MilSwitchBox->SetRelativeScale3D(FVector(0.06f, 0.30f, 0.12f));
	MilSwitchBox->SetVisibility(false);

	MilSwitchGuard = MakeCockpitPart(TEXT("MilSwitchGuard"), CubeMesh, FLinearColor(0.76f, 0.14f, 0.10f), false);
	MilSwitchGuard->SetupAttachment(MilitarySwitchRoot);
	MilSwitchGuard->SetRelativeLocation(FVector(-2.5f, -10.5f, 4.8f));
	MilSwitchGuard->SetRelativeScale3D(FVector(0.04f, 0.055f, 0.015f));
	MilSwitchGuard->SetVisibility(false);

	const FLinearColor MilCols[4] = {
		FLinearColor(0.24f, 0.96f, 0.44f),
		FLinearColor(0.88f, 0.94f, 1.00f),
		FLinearColor(1.00f, 0.64f, 0.12f),
		FLinearColor(1.00f, 0.22f, 0.18f),
	};
	for (int32 i = 0; i < 4; ++i)
	{
		const float MY = -10.2f + i * 6.8f;
		UStaticMeshComponent* Tg = MakeCockpitPart(*FString::Printf(TEXT("MilToggle_%d"), i), CylMesh, FLinearColor(0.72f, 0.74f, 0.72f), false);
		Tg->SetupAttachment(MilitarySwitchRoot);
		Tg->SetRelativeLocation(FVector(-3.8f, MY, 0.f));
		Tg->SetRelativeRotation(FRotator(90.f, 0.f, 0.f));
		Tg->SetRelativeScale3D(FVector(0.016f, 0.016f, 0.068f));
		Tg->SetVisibility(false);
		MilToggleSwitches[i] = Tg;

		UStaticMeshComponent* Led = MakeCockpitPart(*FString::Printf(TEXT("MilToggleLed_%d"), i), CubeMesh, MilCols[i], false, LampBaseMat, 0.25f);
		Led->SetupAttachment(MilitarySwitchRoot);
		Led->SetRelativeLocation(FVector(-3.3f, MY, 3.8f));
		Led->SetRelativeScale3D(FVector(0.012f, 0.026f, 0.014f));
		Led->SetVisibility(false);
		MilToggleLeds[i] = Led;
		MilToggleLedMats[i] = Cast<UMaterialInstanceDynamic>(Led->GetMaterial(0));
	}

	// ---- 车内 Hybrid III 撞击测试假人坐姿（黄黑经典涂装 + 6 枚实时发光生物力学传感节点，全部 NoCollision/NonDeformable） ----
	static ConstructorHelpers::FObjectFinder<UStaticMesh> DummySphereAsset(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UStaticMesh* SphereMesh = DummySphereAsset.Succeeded() ? DummySphereAsset.Object.Get() : CubeMesh;
	const FLinearColor DummyYellow(0.95f, 0.72f, 0.10f);
	const FLinearColor DummyDark(0.08f, 0.09f, 0.11f);
	const FLinearColor DummyBelt(0.92f, 0.18f, 0.12f);

	DriverDummyRoot = CreateDefaultSubobject<USceneComponent>(TEXT("DriverDummyRoot"));
	DriverDummyRoot->SetupAttachment(Root);
	DriverDummyRoot->SetRelativeLocation(FVector(-28.f, -35.f, 55.f));

	auto MakeDummyPart = [&](const TCHAR* Name, USceneComponent* Parent, UStaticMesh* Mesh, const FVector& Loc, const FVector& Scale, const FRotator& Rot, const FLinearColor& Col, UMaterialInterface* OverrideMat = nullptr, float Emissive = 0.f) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(Parent);
		C->SetStaticMesh(Mesh);
		C->SetRelativeLocation(Loc);
		C->SetRelativeRotation(Rot);
		C->SetRelativeScale3D(Scale);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->ComponentTags.Add(TEXT("NonDeformable"));
		UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(OverrideMat ? OverrideMat : static_cast<UMaterialInterface*>(BaseMat), this);
		D->SetVectorParameterValue(FName("Color"), Col);
		if (OverrideMat == LampBaseMat) { D->SetScalarParameterValue(FName("EmissiveBoost"), Emissive); }
		C->SetMaterial(0, D);
		return C;
	};

	// 骨盆基座与双大腿/小腿（保持坐在主驾椅面上不穿底）
	MakeDummyPart(TEXT("DummyPelvis"), DriverDummyRoot, CubeMesh, FVector(0.f, 0.f, 6.f), FVector(0.24f, 0.30f, 0.15f), FRotator::ZeroRotator, DummyDark);
	MakeDummyPart(TEXT("DummyThighL"), DriverDummyRoot, CylMesh, FVector(22.f, -10.f, 8.f), FVector(0.11f, 0.11f, 0.38f), FRotator(90.f, 0.f, 0.f), DummyYellow);
	MakeDummyPart(TEXT("DummyThighR"), DriverDummyRoot, CylMesh, FVector(22.f, 10.f, 8.f), FVector(0.11f, 0.11f, 0.38f), FRotator(90.f, 0.f, 0.f), DummyYellow);
	MakeDummyPart(TEXT("DummyShinL"), DriverDummyRoot, CylMesh, FVector(41.f, -10.f, -12.f), FVector(0.09f, 0.09f, 0.36f), FRotator(-18.f, 0.f, 0.f), DummyDark);
	MakeDummyPart(TEXT("DummyShinR"), DriverDummyRoot, CylMesh, FVector(41.f, 10.f, -12.f), FVector(0.09f, 0.09f, 0.36f), FRotator(-18.f, 0.f, 0.f), DummyDark);

	// 躯干枢轴（急刹前甩、过弯侧倾均围绕腰椎枢轴旋转）
	DummyTorsoPivot = CreateDefaultSubobject<USceneComponent>(TEXT("DummyTorsoPivot"));
	DummyTorsoPivot->SetupAttachment(DriverDummyRoot);
	DummyTorsoPivot->SetRelativeLocation(FVector(-4.f, 0.f, 14.f));

	MakeDummyPart(TEXT("DummyChest"), DummyTorsoPivot, CubeMesh, FVector(0.f, 0.f, 20.f), FVector(0.21f, 0.34f, 0.38f), FRotator::ZeroRotator, DummyYellow);
	MakeDummyPart(TEXT("DummyChestTape"), DummyTorsoPivot, CubeMesh, FVector(10.8f, 0.f, 21.f), FVector(0.01f, 0.24f, 0.04f), FRotator::ZeroRotator, DummyDark);
	MakeDummyPart(TEXT("DummyShoulderL"), DummyTorsoPivot, SphereMesh, FVector(0.f, -19.f, 34.f), FVector(0.12f), FRotator::ZeroRotator, DummyDark);
	MakeDummyPart(TEXT("DummyShoulderR"), DummyTorsoPivot, SphereMesh, FVector(0.f, 19.f, 34.f), FVector(0.12f), FRotator::ZeroRotator, DummyDark);
	MakeDummyPart(TEXT("DummyArmL"), DummyTorsoPivot, CylMesh, FVector(19.f, -17.f, 24.f), FVector(0.075f, 0.075f, 0.36f), FRotator(65.f, 0.f, 12.f), DummyYellow);
	MakeDummyPart(TEXT("DummyArmR"), DummyTorsoPivot, CylMesh, FVector(19.f, 17.f, 24.f), FVector(0.075f, 0.075f, 0.36f), FRotator(65.f, 0.f, -12.f), DummyYellow);

	// 红色斜跨安全带肩带（随 bSeatbelt 动态显隐，追尾可见）
	DummySeatbeltStrap = MakeDummyPart(TEXT("DummySeatbeltStrap"), DummyTorsoPivot, CubeMesh, FVector(11.4f, 0.f, 20.f), FVector(0.018f, 0.058f, 0.44f), FRotator(0.f, 0.f, 36.f), DummyBelt);
	DummySeatbeltStrap->SetVisibility(false);

	// 颈部与头部枢轴（独立挥鞭甩动幅度更大）
	DummyHeadPivot = CreateDefaultSubobject<USceneComponent>(TEXT("DummyHeadPivot"));
	DummyHeadPivot->SetupAttachment(DummyTorsoPivot);
	DummyHeadPivot->SetRelativeLocation(FVector(0.f, 0.f, 41.f));

	MakeDummyPart(TEXT("DummyNeck"), DummyHeadPivot, CylMesh, FVector(0.f, 0.f, 3.5f), FVector(0.09f, 0.09f, 0.08f), FRotator::ZeroRotator, DummyDark);
	MakeDummyPart(TEXT("DummyHead"), DummyHeadPivot, SphereMesh, FVector(1.f, 0.f, 15.f), FVector(0.18f, 0.16f, 0.21f), FRotator::ZeroRotator, DummyYellow);
	MakeDummyPart(TEXT("DummyHeadBand"), DummyHeadPivot, CubeMesh, FVector(1.f, 0.f, 15.f), FVector(0.19f, 0.17f, 0.025f), FRotator::ZeroRotator, DummyDark);

	// 6 枚发光生物力学传感器贴片：0=头顶额部 1=颈环 2=胸口 3=骨盆 4=左股骨膝 5=右股骨膝
	const FLinearColor SafeCol(0.22f, 0.90f, 0.42f);
	USceneComponent* SensorParents[6] = { DummyHeadPivot, DummyHeadPivot, DummyTorsoPivot, DriverDummyRoot, DriverDummyRoot, DriverDummyRoot };
	const FVector SensorLocs[6] = {
		FVector(2.f, 0.f, 26.f),     // 头
		FVector(0.f, 0.f, 4.f),      // 颈
		FVector(12.f, 0.f, 22.f),    // 胸
		FVector(12.f, 0.f, 7.f),     // 骨盆
		FVector(38.f, -10.f, 10.f),  // 左股骨/膝
		FVector(38.f, 10.f, 10.f)    // 右股骨/膝
	};
	for (int32 i = 0; i < 6; ++i)
	{
		UStaticMeshComponent* SN = MakeDummyPart(
			*FString::Printf(TEXT("DummySensorNode_%d"), i),
			SensorParents[i], SphereMesh, SensorLocs[i], FVector(0.068f),
			FRotator::ZeroRotator, SafeCol, LampBaseMat, 2.2f);
		DummySensorNodes[i] = SN;
		DummySensorMats[i] = Cast<UMaterialInstanceDynamic>(SN->GetMaterial(0));
	}
}

void AKeMuSanPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	if (!PlayerInputComponent)
	{
		return;
	}

	PlayerInputComponent->BindAxis(TEXT("Throttle"), this, &AKeMuSanPawn::AxisThrottle);
	PlayerInputComponent->BindAxis(TEXT("Brake"), this, &AKeMuSanPawn::AxisBrake);
	PlayerInputComponent->BindAxis(TEXT("Steer"), this, &AKeMuSanPawn::AxisSteer);

	PlayerInputComponent->BindAction(TEXT("Handbrake"), IE_Pressed, this, &AKeMuSanPawn::ToggleHandbrake);
	PlayerInputComponent->BindAction(TEXT("Seatbelt"), IE_Pressed, this, &AKeMuSanPawn::ToggleSeatbelt);
	PlayerInputComponent->BindAction(TEXT("Hazard"), IE_Pressed, this, &AKeMuSanPawn::ToggleHazard);
	PlayerInputComponent->BindAction(TEXT("FogLamp"), IE_Pressed, this, &AKeMuSanPawn::ToggleFogLamp);
	PlayerInputComponent->BindAction(TEXT("Lights"), IE_Pressed, this, &AKeMuSanPawn::CycleLights);
	PlayerInputComponent->BindAction(TEXT("FlashBeam"), IE_Pressed, this, &AKeMuSanPawn::FlashHighBeam);
	PlayerInputComponent->BindAction(TEXT("LeftSignal"), IE_Pressed, this, &AKeMuSanPawn::ToggleLeftSignal);
	PlayerInputComponent->BindAction(TEXT("RightSignal"), IE_Pressed, this, &AKeMuSanPawn::ToggleRightSignal);
	PlayerInputComponent->BindAction(TEXT("Horn"), IE_Pressed, this, &AKeMuSanPawn::PressHorn);
	PlayerInputComponent->BindAction(TEXT("Horn"), IE_Released, this, &AKeMuSanPawn::ReleaseHorn);
	PlayerInputComponent->BindAction(TEXT("Observe"), IE_Pressed, this, &AKeMuSanPawn::NotifyHeadCheck);
}

void AKeMuSanPawn::CyclePaintColor()
{
	CurrentPaintIndex = (CurrentPaintIndex + 1) % 6;
	const FLinearColor NewCol = PaintPresets[CurrentPaintIndex].Color;
	for (UMaterialInstanceDynamic* Mat : BodyPaintMats)
	{
		if (Mat)
		{
			Mat->SetVectorParameterValue(FName("Color"), NewCol);
		}
	}
	const FVehicleModelProfile& P = GetVehicleModelProfile();
	if (!P.bMatteMilitaryPaint)
	{
		if (CockpitHoodMat) { CockpitHoodMat->SetVectorParameterValue(FName("Color"), NewCol); }
		if (CockpitHoodRidgeMat) { CockpitHoodRidgeMat->SetVectorParameterValue(FName("Color"), NewCol * 0.92f); }
	}
	// 同步车损变形网格上的漆面槽（若存在）
	TInlineComponentArray<UMeshComponent*> Meshes(this);
	for (UMeshComponent* MC : Meshes)
	{
		if (!MC || MC == Body || !MC->ComponentHasTag(TEXT("DeformedSurface"))) { continue; }
		for (int32 i = 0; i < MC->GetNumMaterials(); ++i)
		{
			if (UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(MC->GetMaterial(i)))
			{
				MID->SetVectorParameterValue(FName("Color"), NewCol);
			}
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[KeMuSanFun] paint=%s idx=%d"), PaintPresets[CurrentPaintIndex].Name, CurrentPaintIndex);
}

const TCHAR* AKeMuSanPawn::GetCurrentPaintName() const
{
	return PaintPresets[FMath::Clamp(CurrentPaintIndex, 0, 5)].Name;
}

FLinearColor AKeMuSanPawn::GetCurrentPaintColor() const
{
	return PaintPresets[FMath::Clamp(CurrentPaintIndex, 0, 5)].Color;
}

void AKeMuSanPawn::SetTurboBoostHeld(bool bHeld)
{
	bTurboHeld = bHeld;
}

float AKeMuSanPawn::GetHeadlightSpotIntensity() const
{
	return (HeadlightSpotL && HeadlightSpotL->IsVisible()) ? HeadlightSpotL->Intensity : 0.f;
}

void AKeMuSanPawn::SetSightPointMode(int32 Mode)
{
	SightPointMode = FMath::Clamp(Mode, 0, 2);
	const bool bShowMarkers = (SightPointMode > 0);
	if (DashMarkerLeft) { DashMarkerLeft->SetVisibility(bShowMarkers); }
	if (DashMarker30cm) { DashMarker30cm->SetVisibility(bShowMarkers); }
	if (DashMarkerCenter) { DashMarkerCenter->SetVisibility(bShowMarkers); }
	UE_LOG(LogTemp, Log, TEXT("[KeMuSanSight] mode=%d"), SightPointMode);
}

void AKeMuSanPawn::CycleSightPointMode()
{
	SetSightPointMode((SightPointMode + 1) % 3);
}

const FVehicleModelProfile& AKeMuSanPawn::GetVehicleModelProfile() const
{
	return ::GetVehicleModelProfile(CurrentVehicleModel);
}

ELightControlScheme AKeMuSanPawn::GetLightControlScheme() const
{
	return GetVehicleModelProfile().LightScheme;
}

void AKeMuSanPawn::SetVehicleModel(EExamVehicleModel InModel, bool bLog)
{
	CurrentVehicleModel = InModel;
	if (GetWorld())
	{
		LastModelSwitchTime = GetWorld()->GetTimeSeconds();
	}
	ApplyVehicleModelProfile();
	const FVehicleModelProfile& P = GetVehicleModelProfile();
	NotifyLightControlAction(FString::Printf(TEXT("已切换 [%s] · %s"), P.DisplayName, P.LightSchemeTitle));
	if (bLog)
	{
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanModel] model=%d name=%s scheme=%d stop_dist=%.2f half_w=%.2f"),
			static_cast<int32>(InModel), P.DisplayName, static_cast<int32>(P.LightScheme), P.StopLineRefDistM, P.EffectiveHalfWidthM);
	}
}

void AKeMuSanPawn::CycleVehicleModel()
{
	const int32 Next = (static_cast<int32>(CurrentVehicleModel) + 1) % ExamVehicleModelCount;
	SetVehicleModel(static_cast<EExamVehicleModel>(Next), true);
}

void AKeMuSanPawn::NotifyLightControlAction(const FString& Text)
{
	LastLightActionText = Text;
	LightActionHudTimer = 3.8f;
}

void AKeMuSanPawn::ApplyLightExamAction(int32 Answer)
{
	const FVehicleModelProfile& P = GetVehicleModelProfile();
	const bool bKnob = (P.LightScheme == ELightControlScheme::GermanKnobAndStalk);
	const bool bFrench = (P.LightScheme == ELightControlScheme::FrenchPullToggleStalk);
	const bool bRocker = (P.LightScheme == ELightControlScheme::CommercialRockerAndStalk);
	const bool bMil = (P.LightScheme == ELightControlScheme::MilitaryBlackoutPanel);
	switch (Answer)
	{
	case 1: // 近光
		bOutline = true; bLowBeam = true; bHighBeam = false; bFogLamp = false; bHazard = false;
		NotifyLightControlAction(bRocker ? TEXT("按下商用车[近光]大号翘板：近光灯已开启")
			: (bMil ? TEXT("拨上军用[常态大灯]金属拨片：近光灯已开启")
			: (bKnob ? TEXT("左下旋钮右拧2格：近光灯已开启") : TEXT("左拨杆外端旋环拧2格：近光灯已开启"))));
		break;
	case 2: // 远光
		bOutline = true; bLowBeam = true; bHighBeam = true; bFogLamp = false; bHazard = false;
		NotifyLightControlAction(bFrench ? TEXT("法系拨杆向怀里重拉过档：远光常亮(不可前推)")
			: (bRocker ? TEXT("近光翘板开启 + 组合大拨杆前推：远光常亮")
			: (bMil ? TEXT("常态大灯拨片 + 左拨杆前推：远光常亮") : TEXT("左拨杆向前推到底：远光常亮"))));
		break;
	case 3: // 远近光交替
		bOutline = true; bLowBeam = true; bHighBeam = false; bFogLamp = false; bHazard = false;
		FlashHighBeam();
		break;
	case 4: // 示廓 + 双闪
		bOutline = true; bLowBeam = false; bHighBeam = false; bFogLamp = false; bHazard = true;
		NotifyLightControlAction(bRocker ? TEXT("按下[示廓]与[双闪]大号翘板开关")
			: (bMil ? TEXT("开启[防空微光管制]与[战术双闪]拨片")
			: (bKnob ? TEXT("旋钮拧1格开示廓 + 中控三角双闪") : TEXT("外端旋环拧1格示廓 + 三角双闪"))));
		break;
	case 5: // 雾灯 + 双闪
		bOutline = true; bLowBeam = true; bHighBeam = false; bFogLamp = true; bHazard = true;
		NotifyLightControlAction(bRocker ? TEXT("按下[雾灯]与[双闪]大号翘板开关")
			: (bMil ? TEXT("拨上[防雾灯]与[战术双闪]金属拨片")
			: (bKnob ? TEXT("旋钮向外拔出开雾灯 + 中控三角双闪") : TEXT("旋转内侧雾灯环开雾灯 + 三角双闪"))));
		break;
	default:
		break;
	}
}

bool AKeMuSanPawn::IsDashLightKnobVisible() const
{
	return DashLightKnobBase && DashLightKnobBase->IsVisible();
}

bool AKeMuSanPawn::IsCommercialRockerVisible() const
{
	return RockerPanelBase && RockerPanelBase->IsVisible();
}

bool AKeMuSanPawn::IsMilitarySwitchPanelVisible() const
{
	return MilSwitchBox && MilSwitchBox->IsVisible();
}

bool AKeMuSanPawn::IsMilitaryBlackoutActive() const
{
	return GetVehicleModelProfile().bMilitaryBlackoutCapable && bOutline && !bLowBeam && !bHighBeam;
}

int32 AKeMuSanPawn::GetActiveWheelCount() const
{
	return Dynamics ? Dynamics->GetActiveWheelCount() : 4;
}

float AKeMuSanPawn::GetCurrentChaseArmLengthCm() const
{
	return SpringArm ? SpringArm->TargetArmLength : 680.f;
}
FVector AKeMuSanPawn::GetCockpitPillarLWorldCenter() const
{
	return CockpitPillarL ? CockpitPillarL->GetComponentLocation() : GetActorLocation();
}

FVector AKeMuSanPawn::GetCockpitPillarRWorldCenter() const
{
	return CockpitPillarR ? CockpitPillarR->GetComponentLocation() : GetActorLocation();
}

FVector AKeMuSanPawn::GetCockpitMirrorLWorldCenter() const
{
	return CockpitMirrorHousingL ? CockpitMirrorHousingL->GetComponentLocation() : GetActorLocation();
}

FVector AKeMuSanPawn::GetCockpitMirrorRWorldCenter() const
{
	return CockpitMirrorHousingR ? CockpitMirrorHousingR->GetComponentLocation() : GetActorLocation();
}

FVector AKeMuSanPawn::GetCockpitInteriorMirrorWorldCenter() const
{
	return CockpitInteriorMirrorHousing ? CockpitInteriorMirrorHousing->GetComponentLocation() : GetActorLocation();
}

FVector AKeMuSanPawn::GetSightWorldTarget_PullOver30cm() const
{
	const FVehicleModelProfile& P = GetVehicleModelProfile();
	const FVector Fwd = GetActorForwardVector().GetSafeNormal2D();
	const FVector Right(-Fwd.Y, Fwd.X, 0.f);
	const FVector Base = GetActorLocation();
	return FVector(Base.X + Fwd.X * (P.SightPullOverDistM * 100.f) + Right.X * ((P.EffectiveHalfWidthM + 0.20f) * 100.f),
		Base.Y + Fwd.Y * (P.SightPullOverDistM * 100.f) + Right.Y * ((P.EffectiveHalfWidthM + 0.20f) * 100.f),
		RoadLayout::RoadSurfaceZ * 100.f);
}

FVector AKeMuSanPawn::GetSightWorldTarget_LaneCenterRight() const
{
	const FVehicleModelProfile& P = GetVehicleModelProfile();
	const FVector Fwd = GetActorForwardVector().GetSafeNormal2D();
	const FVector Right(-Fwd.Y, Fwd.X, 0.f);
	const FVector Base = GetActorLocation();
	return FVector(Base.X + Fwd.X * (P.SightLaneCenterDistM * 100.f) + Right.X * ((RoadLayout::LaneWidth * 0.5f) * 100.f),
		Base.Y + Fwd.Y * (P.SightLaneCenterDistM * 100.f) + Right.Y * ((RoadLayout::LaneWidth * 0.5f) * 100.f),
		RoadLayout::RoadSurfaceZ * 100.f);
}

FVector AKeMuSanPawn::GetSightWorldTarget_LeftWheelSafe() const
{
	const FVehicleModelProfile& P = GetVehicleModelProfile();
	const FVector Fwd = GetActorForwardVector().GetSafeNormal2D();
	const FVector Right(-Fwd.Y, Fwd.X, 0.f);
	const FVector Base = GetActorLocation();
	return FVector(Base.X + Fwd.X * (P.SightLeftWheelDistM * 100.f) - Right.X * ((P.EffectiveHalfWidthM + 0.10f) * 100.f),
		Base.Y + Fwd.Y * (P.SightLeftWheelDistM * 100.f) - Right.Y * ((P.EffectiveHalfWidthM + 0.10f) * 100.f),
		RoadLayout::RoadSurfaceZ * 100.f);
}

FVector AKeMuSanPawn::GetSightWorldTarget_StopLine() const
{
	const FVehicleModelProfile& P = GetVehicleModelProfile();
	const FVector Fwd = GetActorForwardVector().GetSafeNormal2D();
	const FVector Base = GetActorLocation();
	return FVector(Base.X + Fwd.X * (P.StopLineRefDistM * 100.f), Base.Y + Fwd.Y * (P.StopLineRefDistM * 100.f), RoadLayout::RoadSurfaceZ * 100.f);
}

void AKeMuSanPawn::CycleGearAuto()
{
	// P -> R -> N -> D -> P
	if (Gear == EGear::G1)     { Gear = EGear::N; }         // D->N
	else if (Gear == EGear::G2) { Gear = EGear::G1; }       // (D alias) stay D
	else if (Gear == EGear::R)  { Gear = EGear::G1; }       // R->D
	else if (Gear == EGear::N)  { Gear = EGear::R; }        // N->R
	else                        { Gear = EGear::N; }
	bStalled = false;
}

void AKeMuSanPawn::BeginPlay()
{
	Root->SetSimulatePhysics(true);
	Super::BeginPlay();
	bDynamicsOffsetApplied = true;

	// 创建后视镜 RenderTarget
	LeftMirrorTarget = NewObject<UTextureRenderTarget2D>(this, TEXT("LeftMirrorTarget"));
	LeftMirrorTarget->InitCustomFormat(256, 128, PF_B8G8R8A8, false);
	LeftMirrorTarget->UpdateResourceImmediate(true);
	if (LeftMirrorCapture)
	{
		LeftMirrorCapture->TextureTarget = LeftMirrorTarget;
	}

	RightMirrorTarget = NewObject<UTextureRenderTarget2D>(this, TEXT("RightMirrorTarget"));
	RightMirrorTarget->InitCustomFormat(256, 128, PF_B8G8R8A8, false);
	RightMirrorTarget->UpdateResourceImmediate(true);
	if (RightMirrorCapture)
	{
		RightMirrorCapture->TextureTarget = RightMirrorTarget;
	}

	InteriorMirrorTarget = NewObject<UTextureRenderTarget2D>(this, TEXT("InteriorMirrorTarget"));
	InteriorMirrorTarget->InitCustomFormat(384, 128, PF_B8G8R8A8, false);
	InteriorMirrorTarget->UpdateResourceImmediate(true);
	if (InteriorMirrorCapture)
	{
		InteriorMirrorCapture->TextureTarget = InteriorMirrorTarget;
	}

	// 初始化车顶教练车标牌实际文字（随车型切换更新：大众教练 / 起亚教练 / 法系教练）
	UpdateRoofSignText(GetVehicleModelProfile().RoofSignText);

	// 防止新增 3D 实体后视镜壳/A柱/内饰遮挡三面光学后视镜 SceneCaptureComponent2D
	for (USceneCaptureComponent2D* Cap : { LeftMirrorCapture, RightMirrorCapture, InteriorMirrorCapture })
	{
		if (!Cap) { continue; }
		for (UPrimitiveComponent* Comp : CockpitHiddenFromMirrors)
		{
			if (Comp) { Cap->HiddenComponents.AddUnique(Comp); }
		}
	}

	InitMirrorGlassBindings();
	ApplyVehicleModelProfile();
	UpdateCockpitVisibility();

	ResetAllMirrorsToStandard();
	UpdateMirrorOptics();
	CaptureAllMirrorsImmediate();
}

void AKeMuSanPawn::UpdateRoofSignText(const FString& Label)
{
	auto ApplySlate = [&Label](UWidgetComponent* WC)
	{
		if (!WC) { return; }
		FSlateFontInfo FontInfo = FCoreStyle::Get().GetFontStyle("NormalFont");
		FontInfo.Size = 44;

		TSharedRef<SWidget> SignWidget = SNew(SBox)
			.WidthOverride(640.f)
			.HeightOverride(64.f)
			[
				SNew(SBorder)
				.BorderBackgroundColor(FLinearColor(0.96f, 0.82f, 0.18f, 0.0f))
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Label))
					.Font(FontInfo)
					.ColorAndOpacity(FSlateColor(FLinearColor(0.85f, 0.08f, 0.08f, 1.0f)))
				]
			];
		WC->SetSlateWidget(SignWidget);
	};
	ApplySlate(RoofSignWidgetF);
	ApplySlate(RoofSignWidgetR);
}

void AKeMuSanPawn::InitMirrorGlassBindings()
{
	UMaterialInterface* MirrorMatBase = KeMuSanAssets::MatMirrorGlass();
	auto BindOne = [&](UStaticMeshComponent* GlassComp, UTextureRenderTarget2D* RT, TObjectPtr<UMaterialInstanceDynamic>& OutMID)
	{
		if (!GlassComp || !RT || !MirrorMatBase) { return; }
		OutMID = UMaterialInstanceDynamic::Create(MirrorMatBase, this);
		OutMID->SetTextureParameterValue(FName("MirrorTex"), RT);
		OutMID->SetScalarParameterValue(FName("FlipU"), 1.0f);
		OutMID->SetScalarParameterValue(FName("FlipV"), 0.0f);
		GlassComp->SetMaterial(0, OutMID);
	};
	BindOne(CockpitMirrorGlassL, LeftMirrorTarget, MirrorGlassMatL);
	BindOne(CockpitMirrorGlassR, RightMirrorTarget, MirrorGlassMatR);
	BindOne(CockpitInteriorMirrorGlass, InteriorMirrorTarget, MirrorGlassMatI);
}

void AKeMuSanPawn::UpdateCockpitVisibility()
{
	const FVehicleModelProfile& P = GetVehicleModelProfile();
	for (USceneComponent* Comp : CockpitOnlyComps)
	{
		if (Comp)
		{
			Comp->SetVisibility(bCockpitView);
		}
	}
	// 平头重卡/大客车无前机盖：即使第一人称也强制隐藏机盖与棱筋
	const bool bShowHood = bCockpitView && P.bShowHoodInCockpit;
	if (CockpitHoodPanel) { CockpitHoodPanel->SetVisibility(bShowHood); }
	if (CockpitHoodRidgeL) { CockpitHoodRidgeL->SetVisibility(bShowHood); }
	if (CockpitHoodRidgeR) { CockpitHoodRidgeR->SetVisibility(bShowHood); }

	// 第一人称下隐藏实心封闭的 HeavyCabMesh / MilitaryVanMesh 防止遮挡视线；切回追尾立即显示完整车身
	if (HeavyCabMesh)
	{
		const bool bIsTruckCab = (P.BodyGroup == EVehicleBodyGroup::HeavyTruck || P.BodyGroup == EVehicleBodyGroup::MilitaryTruck);
		HeavyCabMesh->SetVisibility(bIsTruckCab && !bCockpitView);
	}
	if (MilitaryVanMesh)
	{
		MilitaryVanMesh->SetVisibility(P.BodyGroup == EVehicleBodyGroup::MilitaryOffroad && !bCockpitView);
	}
	if (MilArmorHood)
	{
		MilArmorHood->SetVisibility(P.BodyGroup == EVehicleBodyGroup::MilitaryOffroad && !bCockpitView);
	}
	if (MilArmorHoodRib)
	{
		MilArmorHoodRib->SetVisibility(P.BodyGroup == EVehicleBodyGroup::MilitaryOffroad && !bCockpitView);
	}
	if (HeavyCockpitDash)
	{
		HeavyCockpitDash->SetVisibility(P.bShowHeavyDashBoard && bCockpitView);
	}
	// 3D 假人仅第三人称/外部视角可见，第一人称彻底隐藏避免遮挡镜头与后视镜
	if (DriverDummyRoot)
	{
		DriverDummyRoot->SetVisibility(!bCockpitView, true);
	}
	if (DummySeatbeltStrap)
	{
		DummySeatbeltStrap->SetVisibility(!bCockpitView && bSeatbelt);
	}
}

void AKeMuSanPawn::ApplyVehicleModelProfile()
{
	const FVehicleModelProfile& P = GetVehicleModelProfile();
	// 关键坐标补偿：VehicleDynamicsComponent::BeginPlay() 已将所有 Root 子节点统一减去了 RideHeightCm (85cm)
	const FVector RideOff(0.f, 0.f, (bDynamicsOffsetApplied && Dynamics) ? Dynamics->RideHeightCm : 0.f);
	const bool bIsSedan = (P.BodyGroup == EVehicleBodyGroup::Sedan);

	// 1. 外部车体群切换（轿车 vs 三轴重卡 vs A1大客 vs 军用越野猛士 vs 6×6军卡）
	if (Damage) { Damage->SetPanelsVisible(bIsSedan); }
	if (Cabin) { Cabin->SetVisibility(bIsSedan); }
	if (bIsSedan && Body)
	{
		Body->SetRelativeScale3D(P.BodyVisualScale);
		TInlineComponentArray<UMeshComponent*> Meshes(this);
		for (UMeshComponent* MC : Meshes)
		{
			if (MC && MC != Body && MC->ComponentHasTag(TEXT("DeformedSurface")))
			{
				MC->SetRelativeScale3D(P.BodyVisualScale);
			}
		}
	}
	const bool bIsTruckCab = (P.BodyGroup == EVehicleBodyGroup::HeavyTruck || P.BodyGroup == EVehicleBodyGroup::MilitaryTruck);
	if (HeavyCabMesh)
	{
		HeavyCabMesh->SetRelativeLocation(-RideOff);
		HeavyCabMesh->SetVisibility(bIsTruckCab && !bCockpitView);
	}
	if (HeavyCabPaintMat)
	{
		HeavyCabPaintMat->SetVectorParameterValue(FName("Color"),
			P.BodyGroup == EVehicleBodyGroup::MilitaryTruck ? FLinearColor(0.20f, 0.27f, 0.16f) : FLinearColor(0.10f, 0.30f, 0.62f));
	}
	if (HeavyCargoMesh)
	{
		HeavyCargoMesh->SetRelativeLocation(-RideOff);
		HeavyCargoMesh->SetVisibility(P.BodyGroup == EVehicleBodyGroup::HeavyTruck);
	}
	if (BusBodyMesh)
	{
		BusBodyMesh->SetRelativeLocation(-RideOff);
		BusBodyMesh->SetVisibility(P.BodyGroup == EVehicleBodyGroup::LargeBus);
	}
	if (MilitaryVanMesh)
	{
		// Brabus G900 越野车体自带轮拱略低，抬高 14cm 精准匹配 0.385m 越野胎不陷地
		MilitaryVanMesh->SetRelativeLocation(FVector(0.f, 0.f, 14.f) - RideOff);
		MilitaryVanMesh->SetRelativeScale3D(FVector(1.04f, 1.04f, 1.02f));
		MilitaryVanMesh->SetVisibility(P.BodyGroup == EVehicleBodyGroup::MilitaryOffroad && !bCockpitView);
	}
	if (MilitaryCargoMesh)
	{
		MilitaryCargoMesh->SetRelativeLocation(-RideOff);
		MilitaryCargoMesh->SetVisibility(P.BodyGroup == EVehicleBodyGroup::MilitaryTruck);
	}

	// 军用战术外挂件（防撞牛栏/通信长鞭天线/防空灯罩/红白警示顶灯）
	const bool bIsMil = (P.BodyGroup == EVehicleBodyGroup::MilitaryOffroad || P.BodyGroup == EVehicleBodyGroup::MilitaryTruck);
	if (MilitaryGearRoot)
	{
		MilitaryGearRoot->SetVisibility(bIsMil, true);
		if (bIsMil)
		{
			const bool bMilOff = (P.BodyGroup == EVehicleBodyGroup::MilitaryOffroad);
			MilitaryGearRoot->SetRelativeLocation((bMilOff ? FVector(236.f, 0.f, 82.f) : FVector(456.f, 0.f, 92.f)) - RideOff);
			if (MilAntenna) { MilAntenna->SetRelativeLocation(bMilOff ? FVector(-440.f, 92.f, 155.f) : FVector(-860.f, 108.f, 240.f)); }
			if (MilRoofBeacon) { MilRoofBeacon->SetRelativeLocation(bMilOff ? FVector(-285.f, 0.f, 126.f) : FVector(-140.f, 0.f, 240.f)); }
			if (MilBullbarTop) { MilBullbarTop->SetRelativeScale3D(bMilOff ? FVector(0.08f, 1.32f, 0.08f) : FVector(0.10f, 1.72f, 0.10f)); }
			if (MilBullbarL) { MilBullbarL->SetRelativeLocation(FVector(0.f, bMilOff ? -52.f : -72.f, 0.f)); }
			if (MilBullbarR) { MilBullbarR->SetRelativeLocation(FVector(0.f, bMilOff ? 52.f : 72.f, 0.f)); }
			if (MilArmorHood) { MilArmorHood->SetVisibility(bMilOff && !bCockpitView); }
			if (MilArmorHoodRib) { MilArmorHoodRib->SetVisibility(bMilOff && !bCockpitView); }
		}
	}

	// 车轮切换：轿车用 4 颗原轿车轮；大客/重卡/猛士/军卡用 HeavyWheels[0..3/5]
	for (UStaticMeshComponent* W : { WheelFL, WheelFR, WheelRL, WheelRR })
	{
		if (W) { W->SetVisibility(bIsSedan); }
	}
	for (UStaticMeshComponent* Rm : { RimFL, RimFR, RimRL, RimRR })
	{
		if (Rm) { Rm->SetVisibility(bIsSedan && !KeMuSanAssets::WheelSedan()); }
	}
	int32 WIdx = 0;
	for (int32 Axle = 0; Axle < 3; ++Axle)
	{
		for (float Side : { -1.f, 1.f })
		{
			if (UStaticMeshComponent* HW = HeavyWheels[WIdx++])
			{
				const bool bShow = !bIsSedan && (Axle < P.AxleCount);
				HW->SetVisibility(bShow);
				if (bShow)
				{
					HW->SetRelativeLocation(FVector(P.AxleX[Axle], Side * P.HalfTrackCm, P.WheelRadiusCm) - RideOff);
					HW->SetRelativeRotation(FRotator(0.f, Side > 0.f ? 180.f : 0.f, 0.f));
					HW->SetRelativeScale3D(FVector(P.WheelMeshScale));
				}
			}
		}
	}

	// 1b. 可逆底盘动力学与动力总成参数切换（开局默认 VW_Jetta 不触发重建 RoofHull，保持 100% 原始基线）
	const bool bNeedChassisSync = (!bIsSedan) || bChassisModifiedFromDefault;
	if (bNeedChassisSync && Dynamics)
	{
		bChassisModifiedFromDefault = !bIsSedan;
		if (Root)
		{
			Root->SetBoxExtent(P.RootBoxExtent, true);
		}
		FVehicleChassisProfile CP;
		CP.AxleCount = P.AxleCount;
		CP.AxleX[0] = P.AxleX[0]; CP.AxleX[1] = P.AxleX[1]; CP.AxleX[2] = P.AxleX[2];
		CP.HalfTrackCm = P.HalfTrackCm;
		CP.WheelRadiusCm = P.WheelRadiusCm;
		CP.WheelbaseM = P.WheelbaseM;
		CP.DriveMode = P.DriveMode;
		CP.BaseTireFriction = P.BaseTireFriction;
		CP.AntiRollFactor = P.AntiRollFactor;
		CP.MassKg = P.MassKg;
		CP.RoofHullExtent = P.RoofHullExtent;
		CP.RoofHullRelLoc = P.RoofHullRelLoc;
		CP.CenterOfMassZ = bIsSedan ? -12.f : (P.AxleCount >= 3 ? 26.f : 12.f);
		Dynamics->ApplyChassisProfile(CP);
	}
	else if (Dynamics)
	{
		Dynamics->InvalidateWheelCache();
	}

	// 同步发动机扭矩曲线与变速箱参数
	EngineConfig.MaxTorqueNm = P.MaxTorqueNm;
	EngineConfig.IdleRpm = P.IdleRpm;
	EngineConfig.MaxRpm = P.MaxRpm;
	if (P.bDieselTorqueCurve)
	{
		static const float DieselCurve[32] = {
			0.58f, 0.72f, 0.84f, 0.92f, 0.96f, 0.99f, 1.00f, 1.00f,
			1.00f, 0.99f, 0.98f, 0.97f, 0.95f, 0.93f, 0.91f, 0.89f,
			0.87f, 0.84f, 0.81f, 0.78f, 0.74f, 0.70f, 0.66f, 0.61f,
			0.56f, 0.50f, 0.44f, 0.38f, 0.32f, 0.26f, 0.20f, 0.14f
		};
		for (int32 i = 0; i < 32; ++i) { EngineConfig.TorqueLUT[i] = DieselCurve[i]; }
	}
	else
	{
		for (int32 i = 0; i < 32; ++i) { EngineConfig.TorqueLUT[i] = GasolineTorqueLUT[i]; }
	}
	GearboxConfig.FinalDriveRatio = P.FinalDriveRatio;
	GearboxConfig.FrontalAreaM2 = P.FrontalAreaM2;
	GearboxConfig.AeroDragCoeff = P.AeroDragCoeff;
	GearboxConfig.MaxBrakeTorqueTotalNm = P.MaxBrakeTorqueNm;
	GearboxConfig.HandbrakeTorqueRearNm = P.HandbrakeTorqueNm;
	GearboxConfig.WheelRadiusM = P.WheelRadiusCm * 0.01f;
	GearboxConfig.VehicleMassKg = P.MassKg;
	EngineRpm = FMath::Clamp(EngineRpm, P.IdleRpm, P.MaxRpm);
	PowertrainState.EngineRpm = EngineRpm;
	if (P.bAirBrake) { AirBrakePressureMPa = 0.80f; }

	// 2. 第一人称主驾座舱视角、追尾 SpringArm 与三面光学捕获机位
	if (CockpitCamera)
	{
		CockpitCamera->SetRelativeLocation(P.CockpitCamLoc - RideOff);
		CockpitCamera->SetRelativeRotation(FRotator(P.CockpitCamPitch, 0.f, 0.f));
		CockpitCamera->FieldOfView = P.CockpitCamFov;
	}
	if (SpringArm)
	{
		SpringArm->TargetArmLength = P.ChaseArmLengthCm;
		SpringArm->SetRelativeLocation(P.ChaseArmOffset - RideOff);
		SpringArm->SetRelativeRotation(FRotator(P.ChaseArmPitchDeg, 0.f, 0.f));
	}
	if (LeftMirrorCapture) { LeftMirrorCapture->SetRelativeLocation(P.MirrorCaptureLocL - RideOff); }
	if (RightMirrorCapture) { RightMirrorCapture->SetRelativeLocation(P.MirrorCaptureLocR - RideOff); }
	if (InteriorMirrorCapture) { InteriorMirrorCapture->SetRelativeLocation(P.MirrorCaptureLocI - RideOff); }
	if (HeadlightSpotL) { HeadlightSpotL->SetRelativeLocation(P.HeadlightLocL - RideOff); }
	if (HeadlightSpotR) { HeadlightSpotR->SetRelativeLocation(P.HeadlightLocR - RideOff); }
	if (TaillightGlow) { TaillightGlow->SetRelativeLocation(P.TaillightGlowLoc - RideOff); }

	// 2a. 3D 撞击测试假人精准对齐主驾眼位（保证 7 车型均端坐座椅、零穿顶）
	if (DriverDummyRoot)
	{
		DriverDummyRoot->SetRelativeLocation(P.CockpitCamLoc - RideOff - FVector(8.f, 0.f, 62.f));
		DriverDummyRoot->SetVisibility(!bCockpitView, true);
	}
	if (DummySeatbeltStrap)
	{
		DummySeatbeltStrap->SetVisibility(!bCockpitView && bSeatbelt);
	}

	// 2b. 同步方向盘、转向柱、左右拨杆及重型第一人称仪表台托板
	const FVector WheelBaseLoc = P.SteeringWheelLoc - RideOff;
	if (SteeringWheel)
	{
		SteeringWheel->SetRelativeLocation(WheelBaseLoc);
		SteeringWheel->SetRelativeScale3D(FVector(P.SteeringWheelScale));
	}
	if (SteeringColumnShroud)
	{
		SteeringColumnShroud->SetRelativeLocation(WheelBaseLoc + FVector(12.f, 0.f, -2.5f));
	}
	if (LightStalkPivot)
	{
		LightStalkPivot->SetRelativeLocation(WheelBaseLoc + FVector(3.f, -7.f * P.SteeringWheelScale, 2.f));
	}
	if (WiperStalkPivot)
	{
		WiperStalkPivot->SetRelativeLocation(WheelBaseLoc + FVector(5.f, 5.f * P.SteeringWheelScale, -1.5f));
	}
	if (HeavyCockpitDash)
	{
		HeavyCockpitDash->SetRelativeLocation(P.HeavyDashLoc - RideOff);
		HeavyCockpitDash->SetRelativeScale3D(P.HeavyDashScale);
		HeavyCockpitDash->SetVisibility(P.bShowHeavyDashBoard && bCockpitView);
	}

	// 3. 左右 A 柱几何与内饰色
	if (PillarMatInst)
	{
		PillarMatInst->SetVectorParameterValue(FName("Color"), P.PillarTrimColor);
	}
	auto PlacePillar = [&](UStaticMeshComponent* Comp, float Side)
	{
		if (!Comp) { return; }
		const FVector Start = FVector(P.PillarBaseX, Side * P.PillarBaseY, P.PillarBaseZ) - RideOff;
		const FVector End = FVector(P.PillarTopX, Side * P.PillarTopY, P.PillarTopZ) - RideOff;
		const FVector Mid = (Start + End) * 0.5f;
		const FVector Diff = End - Start;
		Comp->SetRelativeLocation(Mid);
		Comp->SetRelativeRotation(Diff.GetSafeNormal().ToOrientationRotator());
		Comp->SetRelativeScale3D(FVector(Diff.Size() * 0.01f, P.PillarThicknessCm * 0.01f, P.PillarThicknessCm * 0.85f * 0.01f));
	};
	PlacePillar(CockpitPillarL, -1.f);
	PlacePillar(CockpitPillarR, 1.f);

	// 4. 顶棚前横梁、左右遮阳板与左右车门窗沿
	if (CockpitRoofHeader)
	{
		CockpitRoofHeader->SetRelativeLocation(FVector(P.PillarTopX, 0.f, P.PillarTopZ + 2.8f) - RideOff);
		CockpitRoofHeader->SetRelativeScale3D(FVector(0.12f, (P.PillarTopY * 2.0f + 10.f) * 0.01f, 0.045f));
	}
	if (CockpitSunVisorL)
	{
		CockpitSunVisorL->SetRelativeLocation(FVector(P.PillarTopX - 2.f, -P.PillarTopY * 0.52f, P.PillarTopZ - 1.0f) - RideOff);
		CockpitSunVisorL->SetRelativeScale3D(FVector(0.12f, 0.36f, 0.024f));
	}
	if (CockpitSunVisorR)
	{
		CockpitSunVisorR->SetRelativeLocation(FVector(P.PillarTopX - 2.f, P.PillarTopY * 0.52f, P.PillarTopZ - 1.0f) - RideOff);
		CockpitSunVisorR->SetRelativeScale3D(FVector(0.12f, 0.36f, 0.024f));
	}
	auto PlaceSill = [&](UStaticMeshComponent* Comp, float Side)
	{
		if (!Comp) { return; }
		const float SillX = bIsSedan ? 28.f : ((P.PillarBaseX + P.CockpitCamLoc.X) * 0.5f - 18.f);
		Comp->SetRelativeLocation(FVector(SillX, Side * (P.PillarBaseY + 2.f), P.PillarBaseZ - 1.5f) - RideOff);
		Comp->SetRelativeScale3D(FVector(1.38f, 0.075f, 0.055f));
	};
	PlaceSill(CockpitDoorSillL, -1.f);
	PlaceSill(CockpitDoorSillR, 1.f);

	// 5. 车内中央实体后视镜
	if (CockpitInteriorMirrorArm)
	{
		const FVector Anchor = FVector(P.PillarTopX + 2.f, 0.f, P.PillarTopZ + 1.f) - RideOff;
		const FVector MirrorPos = P.InteriorMirrorLoc - RideOff;
		const FVector Diff = MirrorPos - Anchor;
		CockpitInteriorMirrorArm->SetRelativeLocation((Anchor + MirrorPos) * 0.5f);
		CockpitInteriorMirrorArm->SetRelativeRotation(Diff.GetSafeNormal().ToOrientationRotator());
		CockpitInteriorMirrorArm->SetRelativeScale3D(FVector(FMath::Max(0.06f, Diff.Size() * 0.01f), 0.024f, 0.024f));
	}
	if (CockpitInteriorMirrorHousing)
	{
		CockpitInteriorMirrorHousing->SetRelativeLocation(P.InteriorMirrorLoc - RideOff);
		const FVector ToEye = (P.CockpitCamLoc - P.InteriorMirrorLoc).GetSafeNormal2D();
		const float EyeYaw = FMath::RadiansToDegrees(FMath::Atan2(ToEye.Y, ToEye.X));
		CockpitInteriorMirrorHousing->SetRelativeRotation(FRotator(-4.f, EyeYaw + 180.f, 0.f));
		CockpitInteriorMirrorHousing->SetRelativeScale3D(FVector(0.036f, 0.23f, 0.068f));
	}
	if (CockpitInteriorMirrorGlass && CockpitInteriorMirrorHousing)
	{
		CockpitInteriorMirrorGlass->SetRelativeLocation(FVector(-62.f, 0.f, 0.f));
		CockpitInteriorMirrorGlass->SetRelativeRotation(FRotator(0.f, 180.f, 0.f));
		CockpitInteriorMirrorGlass->SetRelativeScale3D(FVector(1.f / 0.036f, 0.90f, 0.84f));
	}

	// 6. 左/右车外 3D 实体后视镜
	auto PlaceOuterMirror = [&](USceneComponent* Pivot, UStaticMeshComponent* Mount, UStaticMeshComponent* Housing, UStaticMeshComponent* Glass, const FVector& Loc, float Side)
	{
		if (!Pivot || !Mount || !Housing || !Glass) { return; }
		Pivot->SetRelativeLocation(Loc - RideOff);
		const float BaseYaw = (Side < 0.f) ? -22.f : 28.f;
		Pivot->SetRelativeRotation(FRotator(0.f, BaseYaw, 0.f));
		const FVector S = P.OuterMirrorSizeCm;
		Housing->SetRelativeLocation(FVector::ZeroVector);
		Housing->SetRelativeScale3D(S * 0.01f);
		Mount->SetRelativeLocation(FVector(0.f, -Side * (S.Y * 0.52f + 4.f), -2.f));
		Mount->SetRelativeScale3D(FVector(0.065f, 0.14f, 0.042f));
		Glass->SetRelativeLocation(FVector(-(S.X * 0.5f + 0.45f), 0.f, 0.f));
		Glass->SetRelativeRotation(FRotator(0.f, 180.f, 0.f));
		Glass->SetRelativeScale3D(FVector(1.f, (S.Y * 0.88f) * 0.01f, (S.Z * 0.82f) * 0.01f));
	};
	PlaceOuterMirror(CockpitMirrorPivotL, CockpitMirrorMountL, CockpitMirrorHousingL, CockpitMirrorGlassL, P.OuterMirrorLocL, -1.f);
	PlaceOuterMirror(CockpitMirrorPivotR, CockpitMirrorMountR, CockpitMirrorHousingR, CockpitMirrorGlassR, P.OuterMirrorLocR, 1.f);

	// 7. 车型专属前机盖与双棱筋（平头大客/重卡隐藏；猛士切哑光军绿）
	const float HoodLenCm = FMath::Max(76.f, P.HoodFrontX - P.HoodBackX);
	const float HoodMidX = (P.HoodFrontX + P.HoodBackX) * 0.5f;
	const float SlopeRad = FMath::DegreesToRadians(-P.HoodSlopePitch);
	const float HoodCenterZ = P.HoodHeightZ - (HoodLenCm * 0.5f) * FMath::Sin(SlopeRad);
	const FLinearColor HoodCol = P.bMatteMilitaryPaint ? P.DefaultPaintColor : GetCurrentPaintColor();
	if (CockpitHoodMat) { CockpitHoodMat->SetVectorParameterValue(FName("Color"), HoodCol); }
	if (CockpitHoodRidgeMat) { CockpitHoodRidgeMat->SetVectorParameterValue(FName("Color"), HoodCol * 0.90f); }
	const bool bShowHood = bCockpitView && P.bShowHoodInCockpit;
	if (CockpitHoodPanel)
	{
		CockpitHoodPanel->SetRelativeLocation(FVector(HoodMidX, 0.f, HoodCenterZ) - RideOff);
		CockpitHoodPanel->SetRelativeRotation(FRotator(P.HoodSlopePitch, 0.f, 0.f));
		CockpitHoodPanel->SetRelativeScale3D(FVector(HoodLenCm * 0.01f, (P.HoodHalfWidthY * 2.0f) * 0.01f, 0.022f));
		CockpitHoodPanel->SetVisibility(bShowHood);
	}
	auto PlaceRidge = [&](UStaticMeshComponent* Ridge, float Side)
	{
		if (!Ridge) { return; }
		Ridge->SetRelativeLocation(FVector(HoodMidX, Side * (P.HoodHalfWidthY * 0.62f), HoodCenterZ + 1.4f) - RideOff);
		Ridge->SetRelativeRotation(FRotator(P.HoodSlopePitch, 0.f, 0.f));
		Ridge->SetRelativeScale3D(FVector(HoodLenCm * 0.88f * 0.01f, 0.045f, 0.015f));
		Ridge->SetVisibility(bShowHood);
	};
	PlaceRidge(CockpitHoodRidgeL, -1.f);
	PlaceRidge(CockpitHoodRidgeR, 1.f);

	// 8. 灯光操控机构 3D 面板切换：德系旋钮 / 韩法空白饰板 / 商用 4 联翘板 / 军用防空拨片盒
	const bool bShowKnob = (P.LightScheme == ELightControlScheme::GermanKnobAndStalk);
	const bool bShowBlank = (P.LightScheme == ELightControlScheme::KoreanIntegratedStalk || P.LightScheme == ELightControlScheme::FrenchPullToggleStalk);
	const bool bShowRocker = (P.LightScheme == ELightControlScheme::CommercialRockerAndStalk);
	const bool bShowMilPanel = (P.LightScheme == ELightControlScheme::MilitaryBlackoutPanel);
	if (DashLightKnobBase)
	{
		DashLightKnobBase->SetRelativeLocation(FVector(23.f, -66.f, 98.f) - RideOff);
		DashLightKnobBase->SetVisibility(bShowKnob, true);
	}
	if (DashBlankPlate)
	{
		DashBlankPlate->SetRelativeLocation(FVector(23.f, -66.f, 98.f) - RideOff);
		DashBlankPlate->SetVisibility(bShowBlank);
	}
	if (CommercialRockerRoot)
	{
		CommercialRockerRoot->SetRelativeLocation(WheelBaseLoc + FVector(12.f, -14.f, 14.f));
		CommercialRockerRoot->SetRelativeRotation(FRotator(22.f, -10.f, 0.f));
		CommercialRockerRoot->SetVisibility(bShowRocker, true);
	}
	if (MilitarySwitchRoot)
	{
		MilitarySwitchRoot->SetRelativeLocation(WheelBaseLoc + FVector(12.f, -14.f, 14.f));
		MilitarySwitchRoot->SetRelativeRotation(FRotator(22.f, -10.f, 0.f));
		MilitarySwitchRoot->SetVisibility(bShowMilPanel, true);
	}

	// 9. 车顶教练牌随车型高度移动并更新文字
	if (RoofSignBase) { RoofSignBase->SetRelativeLocation(P.RoofSignLoc - FVector(0.f, 0.f, 4.f) - RideOff); }
	if (RoofSignBox) { RoofSignBox->SetRelativeLocation(P.RoofSignLoc - RideOff); }
	if (RoofSignWidgetF) { RoofSignWidgetF->SetRelativeLocation(P.RoofSignLoc + FVector(20.5f, 0.f, 0.f) - RideOff); }
	if (RoofSignWidgetR) { RoofSignWidgetR->SetRelativeLocation(P.RoofSignLoc + FVector(-20.5f, 0.f, 0.f) - RideOff); }
	UpdateRoofSignText(P.RoofSignText);

	// 10. 立即刷新三面光学后视镜捕获
	CaptureAllMirrorsImmediate();
}

void AKeMuSanPawn::CaptureAllMirrorsImmediate()
{
	if (LeftMirrorCapture) LeftMirrorCapture->CaptureScene();
	if (InteriorMirrorCapture) InteriorMirrorCapture->CaptureScene();
	if (RightMirrorCapture) RightMirrorCapture->CaptureScene();
}

void AKeMuSanPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	SpeedMs = KeMuSanUnits::WorldToMeters(FVector::DotProduct(Root->GetPhysicsLinearVelocity(), GetActorForwardVector()));
	UpdatePhysics(DeltaSeconds);
	if (InjurySensor && Root)
	{
		const FVector WorldVelMs = Root->GetPhysicsLinearVelocity() * 0.01f;
		InjurySensor->SampleKinematics(DeltaSeconds, WorldVelMs, GetActorTransform(), bSeatbelt, IsSkidding(), IsOverturned(), BrakeInput);
	}
	UpdateVisuals(DeltaSeconds);

	// 观察计时与镜面光学视线刷新
	HeadCheckTimer = FMath::Max(0.f, HeadCheckTimer - DeltaSeconds);
	UpdateMirrorOptics();

	// 时间片轮流捕获三面光学后视镜：总刷新 30Hz（每 0.033s 捕获一面），单面镜 ~10Hz，杜绝每帧全城重画3次
	MirrorCaptureTimer += DeltaSeconds;
	if (MirrorCaptureTimer >= 0.033f)
	{
		MirrorCaptureTimer = 0.f;
		if (NextMirrorToCapture == 0 && LeftMirrorCapture)
		{
			LeftMirrorCapture->CaptureScene();
		}
		else if (NextMirrorToCapture == 1 && InteriorMirrorCapture)
		{
			InteriorMirrorCapture->CaptureScene();
		}
		else if (NextMirrorToCapture == 2 && RightMirrorCapture)
		{
			RightMirrorCapture->CaptureScene();
		}
		NextMirrorToCapture = (NextMirrorToCapture + 1) % 3;
	}
}

void AKeMuSanPawn::AxisThrottle(float V)
{
	ThrottleInput = FMath::Clamp(V, 0.f, 1.f);
}

void AKeMuSanPawn::AxisBrake(float V)
{
	BrakeInput = FMath::Clamp(V, 0.f, 1.f);
}

void AKeMuSanPawn::AxisSteer(float V)
{
	SteeringInput = FMath::Clamp(V, -1.f, 1.f);
}

void AKeMuSanPawn::ToggleHandbrake() { bHandbrake = !bHandbrake; }
void AKeMuSanPawn::ToggleSeatbelt() { bSeatbelt = !bSeatbelt; }
void AKeMuSanPawn::ToggleHazard()
{
	bHazard = !bHazard;
	NotifyLightControlAction(bHazard ? TEXT("中控三角双闪按钮：已开启危险报警闪光灯") : TEXT("中控三角双闪按钮：已关闭双闪"));
}

void AKeMuSanPawn::ToggleFogLamp()
{
	bFogLamp = !bFogLamp;
	const ELightControlScheme Scheme = GetLightControlScheme();
	if (Scheme == ELightControlScheme::GermanKnobAndStalk)
	{
		NotifyLightControlAction(bFogLamp ? TEXT("德系旋钮向外拔出1格：已开雾灯") : TEXT("德系旋钮推回：已关雾灯"));
	}
	else if (Scheme == ELightControlScheme::CommercialRockerAndStalk)
	{
		NotifyLightControlAction(bFogLamp ? TEXT("按下商用车[雾灯]翘板：已开雾灯") : TEXT("复位商用车[雾灯]翘板：已关雾灯"));
	}
	else if (Scheme == ELightControlScheme::MilitaryBlackoutPanel)
	{
		NotifyLightControlAction(bFogLamp ? TEXT("拨上军用[防雾灯]拨片：已开雾灯") : TEXT("拨下军用[防雾灯]拨片：已关雾灯"));
	}
	else
	{
		NotifyLightControlAction(bFogLamp ? TEXT("左拨杆内侧雾灯环转开：已开雾灯") : TEXT("左拨杆内侧雾灯环归位：已关雾灯"));
	}
}

void AKeMuSanPawn::CycleLights()
{
	const ELightControlScheme Scheme = GetLightControlScheme();
	const bool bKnob = (Scheme == ELightControlScheme::GermanKnobAndStalk);
	const bool bFrench = (Scheme == ELightControlScheme::FrenchPullToggleStalk);
	const bool bRocker = (Scheme == ELightControlScheme::CommercialRockerAndStalk);
	const bool bMil = (Scheme == ELightControlScheme::MilitaryBlackoutPanel);
	if (!bOutline && !bLowBeam)
	{
		bOutline = true;
		bLowBeam = false;
		bHighBeam = false;
		NotifyLightControlAction(bRocker ? TEXT("按下[示廓]大号翘板：示廓灯开启")
			: (bMil ? TEXT("拨上[防空微光管制]拨片：防空微光灯开启")
			: (bKnob ? TEXT("左下旋钮右拧1格：示廓灯开启") : TEXT("左拨杆外端旋环拧1格：示廓灯开启"))));
	}
	else if (bOutline && !bLowBeam)
	{
		bOutline = true;
		bLowBeam = true;
		bHighBeam = false;
		NotifyLightControlAction(bRocker ? TEXT("按下[近光]大号翘板：近光灯开启")
			: (bMil ? TEXT("拨上[常态大灯]拨片：近光灯开启")
			: (bKnob ? TEXT("左下旋钮右拧2格：近光灯开启") : TEXT("左拨杆外端旋环拧2格：近光灯开启"))));
	}
	else if (bLowBeam && !bHighBeam)
	{
		bHighBeam = true;
		NotifyLightControlAction(bFrench ? TEXT("法系拨杆向怀里重拉过档：远光常亮(不可前推)")
			: (bRocker ? TEXT("组合大拨杆前推到底：远光常亮")
			: (bMil ? TEXT("常态大灯 + 左拨杆前推：远光常亮") : TEXT("左拨杆向前推到底：远光常亮"))));
	}
	else
	{
		bOutline = false;
		bLowBeam = false;
		bHighBeam = false;
		NotifyLightControlAction(bRocker ? TEXT("翘板全部复位：前照灯已关")
			: (bMil ? TEXT("军用拨片全部复位：战术灯光已关")
			: (bKnob ? TEXT("左下旋钮拧回 0 位：前照灯已关") : TEXT("左拨杆外端旋环拧回 OFF：前照灯已关"))));
	}
}
void AKeMuSanPawn::FlashHighBeam()
{
	// 真实播闪光灯双脉冲（0.58s 内连抬 2 下：亮->暗->亮->回弹）
	bFlashHigh = true;
	bFlashPulseLit = true;
	FlashHighTimer = 0.58f;
	const bool bFrench = (GetLightControlScheme() == ELightControlScheme::FrenchPullToggleStalk);
	NotifyLightControlAction(bFrench ? TEXT("法系左拨杆向怀里轻拉2下：播闪光灯") : TEXT("左拨杆向怀里连抬2下：播闪光灯(远近交替)"));
}

void AKeMuSanPawn::ToggleLeftSignal()
{
	bLeftSignal = !bLeftSignal;
	bRightSignal = false;
	SignalYawAccum = 0.f;
	NotifyLightControlAction(bLeftSignal ? TEXT("左拨杆向下轻拨：开启左转向灯") : TEXT("左转向灯已回正关闭"));
}

void AKeMuSanPawn::ToggleRightSignal()
{
	bRightSignal = !bRightSignal;
	bLeftSignal = false;
	SignalYawAccum = 0.f;
	NotifyLightControlAction(bRightSignal ? TEXT("左拨杆向上轻拨：开启右转向灯") : TEXT("右转向灯已回正关闭"));
}

void AKeMuSanPawn::PressHorn() { bHornHeld = true; }
void AKeMuSanPawn::ReleaseHorn() { bHornHeld = false; }

void AKeMuSanPawn::NotifyHeadCheck()
{
	LastHeadCheckTime = GetWorld()->GetTimeSeconds();
	HeadCheckTimer = 2.5f;
}

void AKeMuSanPawn::SelectGear(int32 GearIndex)
{
	EGear NewGear = static_cast<EGear>(FMath::Clamp(GearIndex, 0, 6));
	if (NewGear == Gear)
	{
		return;
	}
	Gear = NewGear;
	if (bStalled)
	{
		// 重新挂挡 = 重新点火
		bStalled = false;
		EngineRpm = 900.f;
	}
}

void AKeMuSanPawn::ResetVehicle(const FVector& Loc, const FRotator& Rot)
{
	if (Damage) { Damage->Repair(); }
	if (InjurySensor) { InjurySensor->ResetAll(); }
	const float RideH = Dynamics ? Dynamics->RideHeightCm : 85.f;
	SetActorLocationAndRotation(KeMuSanUnits::MetersToWorld(Loc) + FVector(0.f, 0.f, RideH), Rot, false, nullptr, ETeleportType::TeleportPhysics);
	Root->SetPhysicsLinearVelocity(FVector::ZeroVector);
	Root->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
	LastVehicleHitTime = -1000.f;
	LastObstacleHitTime = -1000.f;
	PowertrainState.Reset(EngineConfig.IdleRpm);
	SpeedMs = 0.f;
	YawDeg = Rot.Yaw;
	SteeringAngleDeg = 0.f;
	EngineRpm = EngineConfig.IdleRpm;
	Gear = EGear::N;
	ThrottleInput = 0.f;
	SmoothedThrottle = 0.f;
	BrakeInput = 0.f;
	SteeringInput = 0.f;
	bStalled = false;
	StallCooldown = 0.f;
	SignalYawAccum = 0.f;
	bHandbrake = true;
	bSeatbelt = false;
	bDrivable = false;
	bLowBeam = false;
	bHighBeam = false;
	bFogLamp = false;
	bOutline = false;
	bHazard = false;
	bLeftSignal = false;
	bRightSignal = false;
	bHornHeld = false;
	bFlashHigh = false;
	bFlashPulseLit = false;
	FlashHighTimer = 0.f;
	LastHeadCheckTime = -9999.f;
	HeadCheckTimer = 0.f;
	bMirrorAdjustMode = false;
	ResetAllMirrorsToStandard();
}

void AKeMuSanPawn::SetTestPose(const FVector& LocCm, const FRotator& Rot)
{
	const float RideH = Dynamics ? Dynamics->RideHeightCm : 85.f;
	const FVehicleModelProfile& P = GetVehicleModelProfile();
	SetActorLocationAndRotation(LocCm + FVector(0.f, 0.f, RideH), Rot, false, nullptr, ETeleportType::TeleportPhysics);
	ForceStop();
	if (SpringArm)
	{
		SpringArm->bEnableCameraLag = false;
		SpringArm->bEnableCameraRotationLag = false;
		SpringArm->TargetArmLength = P.ChaseArmLengthCm;
		SpringArm->SetRelativeLocation(P.ChaseArmOffset - FVector(0.f, 0.f, RideH));
		SpringArm->SetRelativeRotation(FRotator(P.ChaseArmPitchDeg, 0.f, 0.f));
		SpringArm->UpdateComponentToWorld();
	}
	YawDeg = Rot.Yaw;
	SpeedMs = 0.f;
	ThrottleInput = 0.f;
	SmoothedThrottle = 0.f;
	BrakeInput = 0.f;
	SteeringInput = 0.f;
	bDrivable = false;
}

float AKeMuSanPawn::GetMaxSlipAngleDeg() const
{
	return Dynamics ? Dynamics->GetMaxSlipAngleDeg() : 0.f;
}

float AKeMuSanPawn::GetDamagePercent() const
{
	return Damage ? FMath::Clamp(Damage->MaxDentCm() / 60.f * 100.f, 0.f, 100.f) : 0.f;
}

void AKeMuSanPawn::ForceStop()
{
 Root->SetPhysicsLinearVelocity(FVector::ZeroVector);
 Root->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
	SpeedMs = 0.f;
	ThrottleInput = 0.f;
}

void AKeMuSanPawn::ToggleCameraView()
{
	bCockpitView = !bCockpitView;
	if (Camera && CockpitCamera)
	{
		Camera->SetActive(!bCockpitView);
		CockpitCamera->SetActive(bCockpitView);
	}
	UpdateCockpitVisibility();
}

void AKeMuSanPawn::ToggleMirrorAdjustMode()
{
	bMirrorAdjustMode = !bMirrorAdjustMode;
}

void AKeMuSanPawn::CycleActiveMirror()
{
	if (ActiveMirror == EMirrorType::Left)
	{
		ActiveMirror = EMirrorType::Interior;
	}
	else if (ActiveMirror == EMirrorType::Interior)
	{
		ActiveMirror = EMirrorType::Right;
	}
	else
	{
		ActiveMirror = EMirrorType::Left;
	}
}

void AKeMuSanPawn::AdjustActiveMirror(float DeltaPitch, float DeltaYaw)
{
	FMirrorOpticalState* TargetState = nullptr;
	if (ActiveMirror == EMirrorType::Left)
	{
		TargetState = &LeftMirrorState;
	}
	else if (ActiveMirror == EMirrorType::Right)
	{
		TargetState = &RightMirrorState;
	}
	else
	{
		TargetState = &InteriorMirrorState;
	}

	if (!TargetState) return;

	TargetState->Pitch = FMath::Clamp(TargetState->Pitch + DeltaPitch, -15.f, 15.f);
	TargetState->Yaw = FMath::Clamp(TargetState->Yaw + DeltaYaw, -20.f, 20.f);

	if (ActiveMirror == EMirrorType::Left)
	{
		// 正 Pitch 为抬头(天空增加)，负 Pitch 为低头(地面增加)
		TargetState->HorizonRatio = FMath::Clamp(0.50f + TargetState->Pitch * 0.025f, 0.1f, 0.9f);
		TargetState->VisibleBodyRatio = FMath::Clamp(0.25f + TargetState->Yaw * 0.02f, 0.05f, 0.6f);
		TargetState->bStandardAdjusted = (FMath::Abs(TargetState->Pitch) <= 2.5f && FMath::Abs(TargetState->Yaw) <= 3.0f);
		if (TargetState->bStandardAdjusted)
		{
			TargetState->Tip = TEXT("标准到位：地平线居中(1/2)，车身占右侧1/4");
		}
		else if (TargetState->Pitch > 2.5f)
		{
			TargetState->Tip = TEXT("上仰过多(天空过多)，请按[↓]压低");
		}
		else if (TargetState->Pitch < -2.5f)
		{
			TargetState->Tip = TEXT("下俯过多(地面过多)，请按[↑]抬高");
		}
		else if (TargetState->Yaw > 3.0f)
		{
			TargetState->Tip = TEXT("内折过多(车身过多)，请按[←]向外展");
		}
		else
		{
			TargetState->Tip = TEXT("外展过多(看不到车身)，请按[→]向内收");
		}
	}
	else if (ActiveMirror == EMirrorType::Right)
	{
		TargetState->HorizonRatio = FMath::Clamp(0.33f + TargetState->Pitch * 0.025f, 0.1f, 0.9f);
		TargetState->VisibleBodyRatio = FMath::Clamp(0.25f - TargetState->Yaw * 0.02f, 0.05f, 0.6f);
		TargetState->bStandardAdjusted = (FMath::Abs(TargetState->Pitch) <= 2.5f && FMath::Abs(TargetState->Yaw) <= 3.0f);
		if (TargetState->bStandardAdjusted)
		{
			TargetState->Tip = TEXT("标准到位：天空占1/3地面占2/3，车身占左侧1/4");
		}
		else if (TargetState->Pitch > 2.5f)
		{
			TargetState->Tip = TEXT("上仰过多(天空过多)，请按[↓]压低");
		}
		else if (TargetState->Pitch < -2.5f)
		{
			TargetState->Tip = TEXT("下俯过多(地面过多)，请按[↑]抬高");
		}
		else if (TargetState->Yaw > 3.0f)
		{
			TargetState->Tip = TEXT("外展过多(车身太少)，请按[←]向内收");
		}
		else
		{
			TargetState->Tip = TEXT("内折过多(车身太多)，请按[→]向外展");
		}
	}
	else
	{
		TargetState->HorizonRatio = FMath::Clamp(0.50f + TargetState->Pitch * 0.03f, 0.1f, 0.9f);
		TargetState->VisibleBodyRatio = 0.50f;
		TargetState->bStandardAdjusted = (FMath::Abs(TargetState->Pitch) <= 2.0f && FMath::Abs(TargetState->Yaw) <= 2.0f);
		if (TargetState->bStandardAdjusted)
		{
			TargetState->Tip = TEXT("标准到位：后挡风玻璃完整居中");
		}
		else if (TargetState->Pitch > 2.0f)
		{
			TargetState->Tip = TEXT("上仰过多，请按[↓]压低使后窗居中");
		}
		else if (TargetState->Pitch < -2.0f)
		{
			TargetState->Tip = TEXT("下俯过多，请按[↑]抬高使后窗居中");
		}
		else
		{
			TargetState->Tip = TEXT("请调整偏航使后窗完整居中");
		}
	}

	UpdateMirrorOptics();
	CaptureAllMirrorsImmediate();
}

void AKeMuSanPawn::ResetActiveMirrorToStandard()
{
	FMirrorOpticalState* TargetState = (ActiveMirror == EMirrorType::Left) ? &LeftMirrorState : ((ActiveMirror == EMirrorType::Right) ? &RightMirrorState : &InteriorMirrorState);
	if (!TargetState) return;

	TargetState->Pitch = 0.f;
	TargetState->Yaw = 0.f;
	TargetState->bStandardAdjusted = true;
	if (ActiveMirror == EMirrorType::Left)
	{
		TargetState->HorizonRatio = 0.50f;
		TargetState->VisibleBodyRatio = 0.25f;
		TargetState->Tip = TEXT("标准到位：地平线居中(1/2)，车身占右侧1/4");
	}
	else if (ActiveMirror == EMirrorType::Right)
	{
		TargetState->HorizonRatio = 0.33f;
		TargetState->VisibleBodyRatio = 0.25f;
		TargetState->Tip = TEXT("标准到位：天空占1/3地面占2/3，车身占左侧1/4");
	}
	else
	{
		TargetState->HorizonRatio = 0.50f;
		TargetState->VisibleBodyRatio = 0.50f;
		TargetState->Tip = TEXT("标准到位：后挡风玻璃完整居中");
	}

	UpdateMirrorOptics();
	CaptureAllMirrorsImmediate();
}

void AKeMuSanPawn::ResetAllMirrorsToStandard()
{
	LeftMirrorState.Pitch = 0.f;
	LeftMirrorState.Yaw = 0.f;
	LeftMirrorState.HorizonRatio = 0.50f;
	LeftMirrorState.VisibleBodyRatio = 0.25f;
	LeftMirrorState.bStandardAdjusted = true;
	LeftMirrorState.Tip = TEXT("标准到位：地平线居中(1/2)，车身占右侧1/4");

	RightMirrorState.Pitch = 0.f;
	RightMirrorState.Yaw = 0.f;
	RightMirrorState.HorizonRatio = 0.33f;
	RightMirrorState.VisibleBodyRatio = 0.25f;
	RightMirrorState.bStandardAdjusted = true;
	RightMirrorState.Tip = TEXT("标准到位：天空占1/3地面占2/3，车身占左侧1/4");

	InteriorMirrorState.Pitch = 0.f;
	InteriorMirrorState.Yaw = 0.f;
	InteriorMirrorState.HorizonRatio = 0.50f;
	InteriorMirrorState.VisibleBodyRatio = 0.50f;
	InteriorMirrorState.bStandardAdjusted = true;
	InteriorMirrorState.Tip = TEXT("标准到位：后挡风玻璃完整居中");

	UpdateMirrorOptics();
	CaptureAllMirrorsImmediate();
}

const FMirrorOpticalState& AKeMuSanPawn::GetMirrorState(EMirrorType Type) const
{
	if (Type == EMirrorType::Left) return LeftMirrorState;
	if (Type == EMirrorType::Right) return RightMirrorState;
	return InteriorMirrorState;
}

UTextureRenderTarget2D* AKeMuSanPawn::GetMirrorRenderTarget(EMirrorType Type) const
{
	if (Type == EMirrorType::Left) return LeftMirrorTarget;
	if (Type == EMirrorType::Right) return RightMirrorTarget;
	return InteriorMirrorTarget;
}

void AKeMuSanPawn::UpdateMirrorOptics()
{
	if (LeftMirrorCapture)
	{
		LeftMirrorCapture->SetRelativeRotation(FRotator(-2.f + LeftMirrorState.Pitch, 196.f + LeftMirrorState.Yaw, 0.f));
	}
	if (RightMirrorCapture)
	{
		RightMirrorCapture->SetRelativeRotation(FRotator(-3.f + RightMirrorState.Pitch, 164.f + RightMirrorState.Yaw, 0.f));
	}
	if (InteriorMirrorCapture)
	{
		InteriorMirrorCapture->SetRelativeRotation(FRotator(-1.f + InteriorMirrorState.Pitch, 180.f + InteriorMirrorState.Yaw, 0.f));
	}
	// 同步 3D 实体后视镜壳的微调偏转角度（调镜 T 时肉眼可见镜体跟随转动）
	if (CockpitMirrorPivotL)
	{
		CockpitMirrorPivotL->SetRelativeRotation(FRotator(LeftMirrorState.Pitch * 0.4f, -22.f + LeftMirrorState.Yaw * 0.4f, 0.f));
	}
	if (CockpitMirrorPivotR)
	{
		CockpitMirrorPivotR->SetRelativeRotation(FRotator(RightMirrorState.Pitch * 0.4f, 28.f + RightMirrorState.Yaw * 0.4f, 0.f));
	}
}

void AKeMuSanPawn::ApplyDebugCamera()
{
	SpringArm->TargetArmLength = 5000.f;
	SpringArm->SetRelativeLocation(FVector(-1000.f, 0.f, 4000.f));
	SpringArm->SetRelativeRotation(FRotator(-65.f, 0.f, 0.f));
	Camera->FieldOfView = 75.f;
}

void AKeMuSanPawn::UpdatePhysics(float DT)
{
	if (bFlashHigh)
	{
		FlashHighTimer -= DT;
		if (FlashHighTimer <= 0.f)
		{
			bFlashHigh = false;
			bFlashPulseLit = false;
			FlashHighTimer = 0.f;
		}
		else
		{
			const float Elapsed = 0.58f - FlashHighTimer;
			bFlashPulseLit = (Elapsed <= 0.18f) || (Elapsed >= 0.32f && Elapsed <= 0.50f);
		}
	}
	else
	{
		bFlashPulseLit = false;
	}

	const bool bAuto = (Transmission == ETransmissionType::Auto);
	PowertrainState.Gear = Gear;
	PowertrainState.bStalled = bStalled;
	GearboxConfig.VehicleMassKg = Root ? Root->GetMass() : 1400.f;
	GearboxConfig.WheelRadiusM = Dynamics ? Dynamics->WheelRadiusCm * 0.01f : 0.325f;

	const float AvgOmega = Dynamics ? Dynamics->GetAverageWheelOmega() : 0.f;
	const float AvgSlip = Dynamics ? Dynamics->GetAverageLongSlip() : 0.f;

	// 内部支持 2 次子步提升飞轮/离合积分稳定性
	const int32 Substeps = 2;
	const float SubDt = FMath::Max(0.0005f, DT / static_cast<float>(Substeps));
	for (int32 s = 0; s < Substeps; ++s)
	{
		FVehiclePowertrainSolver::Step(
			EngineConfig,
			GearboxConfig,
			PowertrainState,
			ThrottleInput,
			BrakeInput,
			bHandbrake,
			bDrivable,
			bAuto,
			SpeedMs,
			AvgOmega,
			AvgSlip,
			SubDt);
	}

	// 回写动力总成状态供 HUD、考试逻辑与音频合成读取
	Gear = PowertrainState.Gear;
	bStalled = PowertrainState.bStalled;
	SmoothedThrottle = PowertrainState.SmoothedThrottle;
	EngineRpm = PowertrainState.EngineRpm;
	StallCooldown = PowertrainState.StallCooldown;
	PrevThrottle = ThrottleInput;

	// 车速敏感转向角（最大 32°，高速稳定不漂）
	const float SpeedKmh = FMath::Abs(SpeedMs) * 3.6f;
	const float MaxSteer = 32.f;
	const float SpeedFactor = FMath::Clamp(1.f - SpeedKmh / 45.f, 0.22f, 1.f);
	const float TargetSteer = SteeringInput * MaxSteer * SpeedFactor;
	const float SteerStep = 135.f * DT;
	SteeringAngleDeg = FMath::Clamp(TargetSteer, SteeringAngleDeg - SteerStep, SteeringAngleDeg + SteerStep);

	// 碰撞后短暂让位 Chaos 自然撞击响应，其余时间由阿克曼 + Pacejka 逐轮驱动
	const bool bRecovering = (GetWorld()->GetTimeSeconds() - LastVehicleHitTime < 0.45f);
	const float PrevYaw = YawDeg;
	if (Dynamics)
	{
		Dynamics->DriveByWheelTorques(
			bRecovering ? 0.f : PowertrainState.WheelDriveTorqueNm,
			PowertrainState.ServiceBrakeTorqueNm,
			PowertrainState.HandbrakeTorqueNm,
			SteeringAngleDeg,
			PowertrainState.AeroDragForceN,
			DT,
			!bRecovering);
	}

	// 自由练习专属“隐藏涡轮氮气弹射”（模拟考试模式严格禁用！）
	bool bPracticeMode = false;
	ABeeper* ActiveBeeper = nullptr;
	if (AKeMuSanGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AKeMuSanGameMode>() : nullptr)
	{
		if (AExamController* EC = GM->GetExamController())
		{
			bPracticeMode = EC->IsPractice();
			ActiveBeeper = EC->GetBeeper();
		}
	}
	bTurboActive = bTurboHeld && bPracticeMode && bDrivable && !bHandbrake && !bStalled && (Gear >= EGear::G1) && !bRecovering && !IsOverturned();
	if (bTurboActive && Root)
	{
		if (SpeedMs < 37.5f) // 安全极速上限 135 km/h
		{
			Root->AddForce(GetActorForwardVector() * (Root->GetMass() * 1150.f)); // +11.5 m/s² 强劲推背感
		}
		TurboFlameTimer += DT;
		if (TurboFlameTimer >= 0.032f && Vfx)
		{
			TurboFlameTimer = 0.f;
			const FVector BackDir = -GetActorForwardVector();
			const FVector ExhL = GetActorTransform().TransformPosition(FVector(-226.f, -52.f, 26.f));
			const FVector ExhR = GetActorTransform().TransformPosition(FVector(-226.f, 52.f, 26.f));
			Vfx->SpawnTurboFlame(ExhL, BackDir);
			Vfx->SpawnTurboFlame(ExhR, BackDir);
		}
	}
	else
	{
		TurboFlameTimer = 0.f;
	}
	if (ActiveBeeper)
	{
		ActiveBeeper->SetTurboBoostLevel(bTurboActive ? 0.85f : 0.f);
	}

	YawDeg = GetActorRotation().Yaw;
	const float YawDeltaDeg = FMath::FindDeltaAngleDegrees(PrevYaw, YawDeg);

	// 转向灯回正自动取消
	if (bLeftSignal || bRightSignal)
	{
		SignalYawAccum += FMath::Abs(YawDeltaDeg);
		if (SignalYawAccum > 55.f && FMath::Abs(SteeringAngleDeg) < 10.f)
		{
			bLeftSignal = false;
			bRightSignal = false;
			SignalYawAccum = 0.f;
		}
	}
	else
	{
		SignalYawAccum = 0.f;
	}
}

void AKeMuSanPawn::UpdateVisuals(float DT)
{
	const float T = GetWorld()->GetTimeSeconds();
	const bool BlinkOn = (FMath::Fmod(T, 0.7f) < 0.35f);

	// 尾灯：刹车亮起 / 双闪（带真实自发光 EmissiveBoost）
	FLinearColor TailColor(0.26f, 0.02f, 0.02f);
	float TailBoost = 0.0f;
	if (BrakeInput > 0.05f)
	{
		TailColor = FLinearColor(1.f, 0.04f, 0.03f);
		TailBoost = 4.0f;
	}
	if (bHazard && BlinkOn)
	{
		TailColor = FLinearColor(1.f, 0.25f, 0.02f);
		TailBoost = 3.5f;
	}
	TailMatL->SetVectorParameterValue(FName("Color"), TailColor);
	TailMatR->SetVectorParameterValue(FName("Color"), TailColor);
	TailMatL->SetScalarParameterValue(FName("EmissiveBoost"), TailBoost);
	TailMatR->SetScalarParameterValue(FName("EmissiveBoost"), TailBoost);

	// 转向灯
	const FLinearColor SigOff(0.20f, 0.14f, 0.03f);
	const FLinearColor SigOn(1.f, 0.68f, 0.05f);
	const bool LeftBlink = (bLeftSignal || bHazard) && BlinkOn;
	const bool RightBlink = (bRightSignal || bHazard) && BlinkOn;
	SigMatL->SetVectorParameterValue(FName("Color"), LeftBlink ? SigOn : SigOff);
	SigMatR->SetVectorParameterValue(FName("Color"), RightBlink ? SigOn : SigOff);
	SigMatL->SetScalarParameterValue(FName("EmissiveBoost"), LeftBlink ? 4.5f : 0.0f);
	SigMatR->SetScalarParameterValue(FName("EmissiveBoost"), RightBlink ? 4.5f : 0.0f);

	// 前照灯（支持远近光双脉冲闪烁）
	const bool bFlashLit = bFlashHigh && bFlashPulseLit;
	FLinearColor HeadColor(0.10f, 0.10f, 0.09f);
	float HeadBoost = 0.0f;
	if (bLowBeam || bOutline)
	{
		HeadColor = FLinearColor(0.95f, 0.94f, 0.78f);
		HeadBoost = bLowBeam ? 3.0f : 1.2f;
	}
	if (bHighBeam || bFlashLit)
	{
		HeadColor = FLinearColor(0.85f, 0.92f, 1.3f);
		HeadBoost = 6.0f;
	}
	if (bFogLamp)
	{
		HeadColor = FLinearColor(1.f, 0.92f, 0.35f);
		HeadBoost = 3.5f;
	}
	LightMatL->SetVectorParameterValue(FName("Color"), HeadColor);
	LightMatR->SetVectorParameterValue(FName("Color"), HeadColor);
	LightMatL->SetScalarParameterValue(FName("EmissiveBoost"), HeadBoost);
	LightMatR->SetScalarParameterValue(FName("EmissiveBoost"), HeadBoost);

	// 真实前照远/近光照明与尾灯地面红光（军用车型仅开示廓档时切换防空微光幽绿窄光束）
	const FVehicleModelProfile& CurP = GetVehicleModelProfile();
	const bool bMilBlackout = CurP.bMilitaryBlackoutCapable && bOutline && !bLowBeam && !bHighBeam && !bFlashLit;
	const bool bHighOn = bHighBeam || bFlashLit;
	const bool bLowOn = bLowBeam && !bHighOn;
	const bool bAnyHead = bHighOn || bLowOn || bMilBlackout;
	const float SpotInt = bHighOn ? 16500.f : (bLowOn ? 8500.f : (bMilBlackout ? 3200.f : 0.f));
	const float SpotRad = bHighOn ? 9500.f : (bLowOn ? 4200.f : (bMilBlackout ? 3000.f : 4200.f));
	const float SpotPitch = bHighOn ? -2.5f : (bMilBlackout ? -8.5f : -7.5f);
	const float SpotCone = bHighOn ? 28.f : (bMilBlackout ? 22.f : 40.f);
	const FLinearColor SpotCol = bMilBlackout ? FLinearColor(0.26f, 0.88f, 0.42f) : FLinearColor(1.0f, 0.96f, 0.86f);
	for (USpotLightComponent* Spot : { HeadlightSpotL, HeadlightSpotR })
	{
		if (!Spot) { continue; }
		Spot->SetVisibility(bAnyHead);
		if (bAnyHead)
		{
			Spot->SetIntensity(SpotInt);
			Spot->SetAttenuationRadius(SpotRad);
			Spot->SetOuterConeAngle(SpotCone);
			Spot->SetLightColor(SpotCol);
			Spot->SetRelativeRotation(FRotator(SpotPitch, 0.f, 0.f));
		}
	}
	// 气刹气压仿真：常规 0.80MPa，重刹轻微掉压并自动快速打气回充
	if (CurP.bAirBrake)
	{
		if (BrakeInput > 0.35f)
		{
			AirBrakePressureMPa = FMath::Max(0.71f, AirBrakePressureMPa - DT * 0.035f);
		}
		else
		{
			AirBrakePressureMPa = FMath::Min(0.80f, AirBrakePressureMPa + DT * 0.045f);
		}
	}
	if (TaillightGlow)
	{
		const bool bTailOn = (BrakeInput > 0.05f) || bOutline || bLowBeam || (bHazard && BlinkOn);
		TaillightGlow->SetVisibility(bTailOn);
		if (bTailOn)
		{
			TaillightGlow->SetIntensity(BrakeInput > 0.05f ? 420.f : 160.f);
		}
	}

	// 追尾视野 FOV 随氮气加速丝滑拉伸 (75° -> 84°)
	if (Camera && !bCockpitView)
	{
		const float TargetFov = bTurboActive ? 84.f : 75.f;
		CurrentChaseFov = FMath::FInterpTo(CurrentChaseFov, TargetFov, DT, 6.5f);
		Camera->FieldOfView = CurrentChaseFov;
	}

	// 雨天自动往复刮水摆动（非雨天平滑归位 0°）
	bool bIsRainyNow = false;
	if (AWeatherManager* WM = AWeatherManager::Get(GetWorld()))
	{
		bIsRainyNow = (WM->GetWeather() == EWeatherType::Rainy);
	}
	if (bIsRainyNow)
	{
		const float TargetSwing = (0.5f - 0.5f * FMath::Cos(T * 3.8f)) * 56.f;
		WiperSwingDeg = FMath::FInterpTo(WiperSwingDeg, TargetSwing, DT, 14.f);
	}
	else
	{
		WiperSwingDeg = FMath::FInterpTo(WiperSwingDeg, 0.f, DT, 8.f);
	}
	if (WiperPivotL) { WiperPivotL->SetRelativeRotation(FRotator(0.f, -WiperSwingDeg, 0.f)); }
	if (WiperPivotR) { WiperPivotR->SetRelativeRotation(FRotator(0.f, -WiperSwingDeg, 0.f)); }

	// 右雨刮拨杆随雨天自动向上抬起
	const float TargetWiperStalk = bIsRainyNow ? 10.f : 0.f;
	WiperStalkAngleDeg = FMath::FInterpTo(WiperStalkAngleDeg, TargetWiperStalk, DT, 12.f);
	if (WiperStalkPivot)
	{
		WiperStalkPivot->SetRelativeRotation(FRotator(0.f, 0.f, WiperStalkAngleDeg));
	}

	// ---- 3D 灯光控制旋钮与左拨杆实时物理动画（体现大众旋钮 vs 起亚旋环 vs 爱丽舍仅向怀里拉） ----
	if (LightActionHudTimer > 0.f)
	{
		LightActionHudTimer = FMath::Max(0.f, LightActionHudTimer - DT);
	}
	const ELightControlScheme Scheme = GetLightControlScheme();
	const bool bGerman = (Scheme == ELightControlScheme::GermanKnobAndStalk);
	const bool bFrench = (Scheme == ELightControlScheme::FrenchPullToggleStalk);

	const float TargetStalkYaw = bLeftSignal ? -14.f : (bRightSignal ? 14.f : 0.f);
	// 向怀里拉抬(播闪光灯)=负角度；前推远光常亮=正角度(但法系爱丽舍远光也向怀里重拉!)
	const float TargetStalkPitch = bFlashLit ? -18.f : (bHighBeam ? (bFrench ? -14.f : 15.f) : 0.f);
	const float TargetTwist = bLowBeam ? 76.f : (bOutline ? 38.f : 0.f);
	const float TargetFog = bFogLamp ? 45.f : 0.f;
	const float TargetKnobAngle = bGerman ? (bLowBeam ? 76.f : (bOutline ? 38.f : 0.f)) : 0.f;
	const float TargetKnobPull = (bGerman && bFogLamp) ? 2.4f : 0.f;

	LightStalkYawDeg = FMath::FInterpTo(LightStalkYawDeg, TargetStalkYaw, DT, 16.f);
	LightStalkPitchDeg = FMath::FInterpTo(LightStalkPitchDeg, TargetStalkPitch, DT, bFlashLit ? 26.f : 16.f);
	LightStalkTwistDeg = FMath::FInterpTo(LightStalkTwistDeg, TargetTwist, DT, 16.f);
	LightStalkFogDeg = FMath::FInterpTo(LightStalkFogDeg, TargetFog, DT, 16.f);
	DashKnobAngleDeg = FMath::FInterpTo(DashKnobAngleDeg, TargetKnobAngle, DT, 16.f);
	DashKnobPullCm = FMath::FInterpTo(DashKnobPullCm, TargetKnobPull, DT, 16.f);

	if (LightStalkPivot)
	{
		LightStalkPivot->SetRelativeRotation(FRotator(0.f, LightStalkPitchDeg, LightStalkYawDeg));
	}
	if (LightStalkTwistRing)
	{
		LightStalkTwistRing->SetRelativeRotation(FRotator(0.f, LightStalkTwistDeg, 90.f));
	}
	if (LightStalkFogRing)
	{
		LightStalkFogRing->SetRelativeRotation(FRotator(0.f, LightStalkFogDeg, 90.f));
	}
	if (StalkTwistDotMat)
	{
		StalkTwistDotMat->SetScalarParameterValue(FName("EmissiveBoost"), (!bGerman && (bOutline || bLowBeam)) ? 5.0f : 0.2f);
	}
	if (StalkFogDotMat)
	{
		StalkFogDotMat->SetScalarParameterValue(FName("EmissiveBoost"), (!bGerman && bFogLamp) ? 5.0f : 0.2f);
	}
	if (DashLightKnobDialPivot && bGerman)
	{
		// 基座 +Z 指向主驾眼睛：拔出雾灯沿 +Z 位移（UE Cube/Cylinder 缩放 0.022，所以局部 +Z 位移需换算或乘 1/0.022）
		DashLightKnobDialPivot->SetRelativeLocation(FVector(0.f, 0.f, 55.f + DashKnobPullCm / 0.022f));
		DashLightKnobDialPivot->SetRelativeRotation(FRotator(0.f, DashKnobAngleDeg - 50.f, 0.f));
	}
	if (DashKnobDotOutlineMat)
	{
		DashKnobDotOutlineMat->SetScalarParameterValue(FName("EmissiveBoost"), bOutline ? 5.0f : 0.4f);
	}
	if (DashKnobDotLowMat)
	{
		DashKnobDotLowMat->SetScalarParameterValue(FName("EmissiveBoost"), bLowBeam ? 5.5f : 0.4f);
	}
	if (DashKnobPointerMat)
	{
		DashKnobPointerMat->SetVectorParameterValue(FName("Color"), bFogLamp ? FLinearColor(1.0f, 0.65f, 0.12f) : FLinearColor(0.95f, 0.96f, 0.98f));
		DashKnobPointerMat->SetScalarParameterValue(FName("EmissiveBoost"), (bLowBeam || bOutline || bFogLamp) ? 4.0f : 1.4f);
	}

	// 商用车 3D 四联翘板开关排实时动画：[示廓 / 近光 / 雾灯 / 双闪]
	const bool RockerStates[4] = { bOutline, bLowBeam, bFogLamp, bHazard };
	for (int32 i = 0; i < 4; ++i)
	{
		if (RockerSwitches[i])
		{
			RockerSwitches[i]->SetRelativeRotation(FRotator(RockerStates[i] ? 16.f : -12.f, 0.f, 0.f));
		}
		if (RockerLedMats[i])
		{
			RockerLedMats[i]->SetScalarParameterValue(FName("EmissiveBoost"), RockerStates[i] ? 5.2f : 0.25f);
		}
	}
	// 军照 3D 金属防空拨片开关盒实时动画：[防空管制 / 常态大灯 / 雾灯 / 战术双闪]
	const bool MilStates[4] = { bMilBlackout, bLowBeam, bFogLamp, bHazard };
	for (int32 i = 0; i < 4; ++i)
	{
		if (MilToggleSwitches[i])
		{
			MilToggleSwitches[i]->SetRelativeRotation(FRotator(MilStates[i] ? 64.f : 116.f, 0.f, 0.f));
		}
		if (MilToggleLedMats[i])
		{
			MilToggleLedMats[i]->SetScalarParameterValue(FName("EmissiveBoost"), MilStates[i] ? 5.5f : 0.25f);
		}
	}

	// Wheel rolling and steering share one transform in the dynamics component.
	if (SteeringWheel) SteeringWheel->SetRelativeRotation(FRotator(CurP.SteeringWheelPitchDeg, 0.f, 0.f).Quaternion()*
		FQuat(FVector::ForwardVector, FMath::DegreesToRadians(SteeringAngleDeg * 7.5f)));

	// 3D 假人躯干/头部实时惯性甩动、安全带显隐及 6 枚传感节点 AIS 颜色脉冲
	if (InjurySensor && DriverDummyRoot && !bCockpitView)
	{
		const float LeanP = InjurySensor->GetDummyLeanPitchDeg();
		const float LeanR = InjurySensor->GetDummyLeanRollDeg();
		if (DummyTorsoPivot)
		{
			DummyTorsoPivot->SetRelativeRotation(FRotator(LeanP * 0.65f, 0.f, LeanR * 0.65f));
		}
		if (DummyHeadPivot)
		{
			DummyHeadPivot->SetRelativeRotation(FRotator(LeanP * 0.55f, 0.f, LeanR * 0.45f));
		}
		if (DummySeatbeltStrap)
		{
			DummySeatbeltStrap->SetVisibility(bSeatbelt);
		}
		const float Pulse = 0.5f + 0.5f * FMath::Sin(T * 14.f);
		const int32 AisMap[6] = {
			InjurySensor->GetChannel(EDummySensorRegion::Head).AISLevel,
			InjurySensor->GetChannel(EDummySensorRegion::Neck).AISLevel,
			InjurySensor->GetChannel(EDummySensorRegion::Chest).AISLevel,
			InjurySensor->GetChannel(EDummySensorRegion::Pelvis).AISLevel,
			InjurySensor->GetChannel(EDummySensorRegion::Femur).AISLevel,
			InjurySensor->GetChannel(EDummySensorRegion::Femur).AISLevel
		};
		for (int32 i = 0; i < 6; ++i)
		{
			if (!DummySensorNodes[i] || !DummySensorMats[i]) { continue; }
			const int32 A = AisMap[i];
			DummySensorMats[i]->SetVectorParameterValue(FName("Color"), UDummyInjurySensorComponent::GetAISColor(A));
			const float Boost = (A >= 3) ? (3.6f + 6.0f * Pulse) : (A >= 1 ? 4.4f : 2.0f);
			DummySensorMats[i]->SetScalarParameterValue(FName("EmissiveBoost"), Boost);
			DummySensorNodes[i]->SetRelativeScale3D(FVector(A >= 3 ? 0.095f : 0.068f));
		}
	}

	// 剧烈碰撞 / 爆炸衰减相机震动（动态跟随当前车型 CockpitCamLoc 与 ChaseArmOffset 并严格扣除 RideHeightCm 偏移）
	const FVector RideOffShake(0.f, 0.f, (bDynamicsOffsetApplied && Dynamics) ? Dynamics->RideHeightCm : 0.f);
	const FVector BaseCockpitLoc = CurP.CockpitCamLoc - RideOffShake;
	const FVector BaseChaseOff = CurP.ChaseArmOffset - RideOffShake;
	if (CameraShakeIntensity > 0.01f)
	{
		CameraShakeIntensity = FMath::Max(0.f, CameraShakeIntensity - DT * 2.4f);
		const float Amp = CameraShakeIntensity * CameraShakeIntensity * 14.f;
		const FVector ShakeOff(
			FMath::Sin(T * 58.f) * Amp * 0.4f,
			FMath::Cos(T * 73.f) * Amp,
			FMath::Sin(T * 89.f) * Amp * 0.7f);
		if (CockpitCamera && bCockpitView)
		{
			CockpitCamera->SetRelativeLocation(BaseCockpitLoc + ShakeOff * 0.55f);
		}
		else if (SpringArm)
		{
			SpringArm->SetRelativeLocation(BaseChaseOff + ShakeOff);
		}
	}
	else if (bDrivable)
	{
		if (CockpitCamera && bCockpitView) { CockpitCamera->SetRelativeLocation(BaseCockpitLoc); }
		if (SpringArm) { SpringArm->SetRelativeLocation(BaseChaseOff); }
	}
}

void AKeMuSanPawn::CycleInjuryHudMode()
{
	InjuryHudMode = (InjuryHudMode + 1) % 3;
	UE_LOG(LogTemp, Log, TEXT("[KeMuSanInjury] hud_mode=%d"), InjuryHudMode);
}

void AKeMuSanPawn::SetInjuryHudMode(int32 Mode)
{
	InjuryHudMode = FMath::Clamp(Mode, 0, 2);
}

bool AKeMuSanPawn::IsDriverDummyVisible() const
{
	return DriverDummyRoot ? DriverDummyRoot->IsVisible() : false;
}

void AKeMuSanPawn::TriggerPedestrianInjury(float InSpeedKmh)
{
	if (!InjurySensor) { return; }
	const FVehicleModelProfile& P = GetVehicleModelProfile();
	InjurySensor->RecordPedestrianImpact(InSpeedKmh, P.BodyGroup, P.DisplayName);
	if (AFunWorldManager* FM = AFunWorldManager::Get(GetWorld()))
	{
		FM->PushCoachTip(TEXT("模拟警示：斑马线碰撞行人！按 [I] 键查看假人与行人传感器伤情报告。"), true);
	}
}

void AKeMuSanPawn::AddCameraShake(float Intensity)
{
	CameraShakeIntensity = FMath::Clamp(FMath::Max(CameraShakeIntensity, Intensity), 0.f, 1.2f);
}

void AKeMuSanPawn::ApplyPhysicalDrive(float Dt,float Before,float YawRate)
{
 const float Acceleration=(SpeedMs-Before)/FMath::Max(.001f,Dt);
 const bool Recovering=GetWorld()->GetTimeSeconds()-LastVehicleHitTime<.45f;
 VehiclePhysics::Drive(Root,Recovering?0.f:Acceleration,Recovering?Root->GetPhysicsAngularVelocityInRadians().Z:YawRate,Dt,!Recovering);
 SpeedMs=Before;
 YawDeg=GetActorRotation().Yaw;
}
bool AKeMuSanPawn::IsOverturned() const { return Dynamics && Dynamics->IsOverturned(); }
bool AKeMuSanPawn::IsSkidding() const { return Dynamics && Dynamics->IsSkidding(); }
float AKeMuSanPawn::GetWheelTravelRadians() const { return Dynamics?Dynamics->GetWheelTravelRadians():0.f; }
void AKeMuSanPawn::OnVehicleHit(UPrimitiveComponent*,AActor* Other,UPrimitiveComponent* OtherComponent,FVector Impulse,const FHitResult& Hit)
{
 if(!Other || Other==this || Impulse.Size()<100.f)return;
 // 切换车型重设碰撞盒后的短暂宽限期，避免静置微擦产生假车损或假伤情
 if (GetWorld() && (GetWorld()->GetTimeSeconds() - LastModelSwitchTime < 0.55f) && Impulse.Size() / FMath::Max(1.f, Root->GetMass()) * 0.01f < 1.8f)
 {
  return;
 }
 Damage->Impact(Hit,Impulse,Root->GetMass());
 const float DeltaV=Impulse.Size()/FMath::Max(1.f,Root->GetMass())*.01f;
 if (InjurySensor && DeltaV > 0.45f)
 {
  const FVector LocalHit = GetActorTransform().InverseTransformPosition(Hit.ImpactPoint);
  const FVector LocalDir = GetActorTransform().InverseTransformVectorNoScale(Impulse.GetSafeNormal());
  const bool bIsHeavy = (GetVehicleModelProfile().BodyGroup != EVehicleBodyGroup::Sedan);
  InjurySensor->RecordCollisionImpact(LocalHit, LocalDir, DeltaV, bSeatbelt, bIsHeavy);
  if (InjurySensor->GetMaxAIS() >= 2 && GetWorld())
  {
   if (AFunWorldManager* FM = AFunWorldManager::Get(GetWorld()))
   {
    FM->PushCoachTip(bSeatbelt ? TEXT("碰撞传感触发：按 [I] 键查看假人各部位伤情评估！") : TEXT("高危！未系安全带发生碰撞，按 [I] 键查看伤情对比！"), true);
   }
  }
 }
 if (DeltaV > 0.55f && GetWorld())
 {
  if (AKeMuSanGameMode* GM = GetWorld()->GetAuthGameMode<AKeMuSanGameMode>())
  {
   if (AExamController* EC = GM->GetExamController())
   {
    if (ABeeper* B = EC->GetBeeper()) { B->PlayImpact(DeltaV); }
   }
  }
 }
 if(OtherComponent && OtherComponent->GetCollisionObjectType()==ECC_WorldStatic && DeltaV>.65f &&
  (OtherComponent->ComponentHasTag(TEXT("CollisionObstacle")) ||
   (OtherComponent->ComponentHasTag(TEXT("RoadEdge"))&&FMath::Abs(Hit.ImpactNormal.Z)<.5f)))
 {
  LastObstacleHitTime=GetWorld()->GetTimeSeconds();
  UE_LOG(LogTemp,Log,TEXT("[KeMuSanPhysics] obstacle_hit other=%s delta_v_ms=%.3f"),*Other->GetName(),DeltaV);
 }
 if(!OtherComponent||OtherComponent->GetCollisionObjectType()!=ECC_Vehicle)return;
 LastVehicleHitTime=GetWorld()->GetTimeSeconds();
 UE_LOG(LogTemp,Log,TEXT("[KeMuSanPhysics] vehicle_hit other=%s impulse=%.1f speed=%.2f yaw_rate=%.3f"),*Other->GetName(),Impulse.Size(),Root->GetPhysicsLinearVelocity().Size()*.01f,Root->GetPhysicsAngularVelocityInRadians().Z);
}
