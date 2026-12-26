#include "FunWorldManager.h"

#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"

#include "BeepSynth.h"
#include "ExamController.h"
#include "KeMuSanGameMode.h"
#include "KeMuSanPawn.h"
#include "RoadBuilder.h"
#include "VehicleAssetRegistry.h"
#include "WeatherSystem.h"

namespace
{
	const TCHAR* RadioChannelNames[4] = {
		TEXT("关闭"),
		TEXT("FM 98.5 轻爵士 Lo-Fi"),
		TEXT("FM 103.9 霓虹 Synthwave"),
		TEXT("FM 88.8 驾校解压八音盒")
	};
}

AFunWorldManager::AFunWorldManager()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

AFunWorldManager* AFunWorldManager::Get(UWorld* World)
{
	if (!World) { return nullptr; }
	for (TActorIterator<AFunWorldManager> It(World); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

void AFunWorldManager::BeginPlay()
{
	Super::BeginPlay();

	CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	CylMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	ConeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));

	// 原有传统自动化测试自动静默老教练弹幕与闪屏，绝不污染既有截图基线
	const TCHAR* Cmd = FCommandLine::Get();
	const bool bFunTest = FParse::Param(Cmd, TEXT("verify-fun-elements"));
	if (!bFunTest && (
		FParse::Param(Cmd, TEXT("test-input-chain")) ||
		FParse::Param(Cmd, TEXT("test-vehicle-physics")) ||
		FParse::Param(Cmd, TEXT("test-route-geometry")) ||
		FParse::Param(Cmd, TEXT("capture-showcase")) ||
		FParse::Param(Cmd, TEXT("test-archive-analysis")) ||
		FParse::Param(Cmd, TEXT("verify-world-weather-vfx")) ||
		FParse::Param(Cmd, TEXT("autotest"))))
	{
		bSuppressVisualPopups = true;
	}

	BuildFerrisWheel();
	BuildHotAirBalloons();
	BuildCruiseShips();
	BuildSpeedCamGates();
	BuildStuntRamp();

	// 读取可选启动参数 -time=afternoon|sunset|night|morning|cycle（默认 Afternoon 保持原有光照不变）
	ETimeOfDay InitTime = ETimeOfDay::Afternoon;
	FString TimeArg;
	if (FParse::Value(Cmd, TEXT("time="), TimeArg))
	{
		TimeArg = TimeArg.ToLower();
		if (TimeArg == TEXT("sunset") || TimeArg == TEXT("dusk")) { InitTime = ETimeOfDay::Sunset; }
		else if (TimeArg == TEXT("night")) { InitTime = ETimeOfDay::Night; }
		else if (TimeArg == TEXT("morning")) { InitTime = ETimeOfDay::Morning; }
		else if (TimeArg == TEXT("cycle") || TimeArg == TEXT("auto")) { InitTime = ETimeOfDay::AutoCycle; }
	}
	SetTimeOfDay(InitTime, true);
}

void AFunWorldManager::ResolveRefs()
{
	UWorld* World = GetWorld();
	if (!World) { return; }
	if (!CachedRoadBuilder)
	{
		for (TActorIterator<ARoadBuilder> It(World); It; ++It) { CachedRoadBuilder = *It; break; }
	}
	if (!CachedBeeper)
	{
		for (TActorIterator<ABeeper> It(World); It; ++It) { CachedBeeper = *It; break; }
	}
	if (!CachedWeather)
	{
		CachedWeather = AWeatherManager::Get(World);
	}
}

UStaticMeshComponent* AFunWorldManager::AddMeshChild(USceneComponent* Parent, UStaticMesh* Mesh,
	const FVector& RelLocCm, const FVector& Scale, const FRotator& RelRot,
	const FLinearColor& Color, bool bEmissive, float EmissiveBoost, bool bTrackNightGlow)
{
	if (!Parent || !Mesh) { return nullptr; }
	UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this);
	Comp->SetStaticMesh(Mesh);
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Comp->SetCastShadow(!bEmissive);
	Comp->SetupAttachment(Parent);
	Comp->SetRelativeLocation(RelLocCm);
	Comp->SetRelativeRotation(RelRot);
	Comp->SetRelativeScale3D(Scale);

	UMaterialInterface* BaseMat = bEmissive ? KeMuSanAssets::MatEmissiveLamp() : KeMuSanAssets::MatCarPaint();
	if (UMaterialInstanceDynamic* Mat = UMaterialInstanceDynamic::Create(BaseMat, this))
	{
		Mat->SetVectorParameterValue(FName("Color"), Color);
		if (bEmissive)
		{
			Mat->SetScalarParameterValue(FName("EmissiveBoost"), EmissiveBoost);
		}
		else
		{
			Mat->SetScalarParameterValue(FName("Metallic"), 0.25f);
			Mat->SetScalarParameterValue(FName("Roughness"), 0.42f);
		}
		Comp->SetMaterial(0, Mat);
		if (bTrackNightGlow)
		{
			NightGlowMats.Add(Mat);
		}
	}
	Comp->RegisterComponent();
	return Comp;
}

void AFunWorldManager::BuildFerrisWheel()
{
	// 52m 江畔观景摩天轮“江城之眼”：坐落于东岸滨江绿地 (940m, 135m)，避开住宅(X>=965m)且倒映大江！
	USceneComponent* Base = NewObject<USceneComponent>(this);
	Base->SetupAttachment(Root);
	Base->SetRelativeLocation(FVector(94000.f, 13500.f, 0.f));
	Base->RegisterComponent();

	const float HubZ = 3000.f;  // 30m 中心高度
	const float Rad = 2400.f;   // 24m 半径 -> 顶高 54m，底缘离地 6m
	const FLinearColor SteelWhite(0.90f, 0.93f, 0.97f);
	const FLinearColor SteelDark(0.28f, 0.34f, 0.42f);

	// 两侧 A 字形钢架底座（沿 Y 方向跨开）
	for (float SideX : { -320.f, 320.f })
	{
		for (float DirY : { -1.f, 1.f })
		{
			const FVector PTop(SideX, 0.f, HubZ);
			const FVector PBot(SideX, DirY * 1450.f, 0.f);
			const FVector Mid = (PTop + PBot) * 0.5f;
			const FVector Diff = PTop - PBot;
			AddMeshChild(Base, CubeMesh, Mid, FVector(Diff.Size() * 0.01f, 0.95f, 0.95f), Diff.Rotation(), SteelWhite);
		}
	}
	// 底部混凝土观景台基座
	AddMeshChild(Base, CubeMesh, FVector(0.f, 0.f, 80.f), FVector(10.f, 34.f, 1.6f), FRotator::ZeroRotator, SteelDark);

	// 旋转主轮枢轴（绕 X 轴旋转，轮面展布在 Y-Z 平面，正对跨江大桥与西岸城区！）
	FerrisHub = NewObject<USceneComponent>(this);
	FerrisHub->SetupAttachment(Base);
	FerrisHub->SetRelativeLocation(FVector(0.f, 0.f, HubZ));
	FerrisHub->RegisterComponent();

	// 中心转轴鼓
	AddMeshChild(FerrisHub, CylMesh, FVector::ZeroVector, FVector(1.8f, 1.8f, 8.6f), FRotator(90.f, 0.f, 0.f), FLinearColor(0.98f, 0.78f, 0.25f), true, 1.5f, true);

	const int32 NumSpokes = 16;
	const FLinearColor CabinPalette[4] = {
		FLinearColor(0.96f, 0.30f, 0.36f),
		FLinearColor(0.22f, 0.72f, 0.98f),
		FLinearColor(0.98f, 0.78f, 0.18f),
		FLinearColor(0.26f, 0.88f, 0.58f)
	};
	const FLinearColor NeonPalette[4] = {
		FLinearColor(0.25f, 0.88f, 1.0f),
		FLinearColor(1.0f, 0.35f, 0.78f),
		FLinearColor(1.0f, 0.86f, 0.25f),
		FLinearColor(0.38f, 1.0f, 0.68f)
	};

	for (int32 i = 0; i < NumSpokes; ++i)
	{
		const float A = (2.f * PI * i) / NumSpokes;
		const float ANext = (2.f * PI * (i + 1)) / NumSpokes;
		const float Y = FMath::Cos(A) * Rad;
		const float Z = FMath::Sin(A) * Rad;
		const float Y2 = FMath::Cos(ANext) * Rad;
		const float Z2 = FMath::Sin(ANext) * Rad;

		// 双排辐射辐条 + 圆环外圈横段
		for (float SideX : { -220.f, 220.f })
		{
			const FVector SpokeMid(SideX, Y * 0.5f, Z * 0.5f);
			const FRotator SpokeRot = FVector(0.f, Y, Z).Rotation();
			AddMeshChild(FerrisHub, CubeMesh, SpokeMid, FVector(Rad * 0.01f, 0.24f, 0.24f), SpokeRot, SteelWhite);

			const FVector RimP1(SideX, Y, Z);
			const FVector RimP2(SideX, Y2, Z2);
			const FVector RimDiff = RimP2 - RimP1;
			AddMeshChild(FerrisHub, CubeMesh, (RimP1 + RimP2) * 0.5f, FVector(RimDiff.Size() * 0.01f, 0.38f, 0.38f), RimDiff.Rotation(), SteelWhite);
		}

		// 霓虹轮缘彩灯珠
		UStaticMeshComponent* Bulb = AddMeshChild(FerrisHub, SphereMesh, FVector(-250.f, Y, Z), FVector(1.05f), FRotator::ZeroRotator, NeonPalette[i % 4], true, 1.2f);
		if (Bulb)
		{
			if (UMaterialInstanceDynamic* NM = Cast<UMaterialInstanceDynamic>(Bulb->GetMaterial(0)))
			{
				FerrisNeonMats.Add(NM);
			}
		}

		// 反旋保持水平的彩色观景轿厢
		USceneComponent* GondolaPivot = NewObject<USceneComponent>(this);
		GondolaPivot->SetupAttachment(FerrisHub);
		GondolaPivot->SetRelativeLocation(FVector(0.f, Y, Z));
		GondolaPivot->RegisterComponent();

		AddMeshChild(GondolaPivot, CubeMesh, FVector(0.f, 0.f, -195.f), FVector(3.4f, 2.5f, 2.5f), FRotator::ZeroRotator, CabinPalette[i % 4]);
		AddMeshChild(GondolaPivot, CubeMesh, FVector(0.f, 0.f, -65.f), FVector(0.28f, 0.28f, 1.3f), FRotator::ZeroRotator, SteelDark);
		AddMeshChild(GondolaPivot, CubeMesh, FVector(0.f, 0.f, -175.f), FVector(3.52f, 2.62f, 0.85f), FRotator::ZeroRotator, FLinearColor(0.88f, 0.94f, 1.0f), true, 0.6f, true);

		FFunFerrisGondola G;
		G.Pivot = GondolaPivot;
		G.BaseAngleRad = A;
		FerrisGondolas.Add(G);
	}
}

void AFunWorldManager::BuildHotAirBalloons()
{
	struct FBalloonCfg
	{
		FVector LocM;
		FLinearColor ColA;
		FLinearColor ColB;
		float Scale;
		float Phase;
	};
	const FBalloonCfg Configs[5] = {
		{ FVector(-140.f, 210.f, 56.f), FLinearColor(0.96f, 0.30f, 0.24f), FLinearColor(1.0f, 0.88f, 0.28f), 1.05f, 0.0f },
		{ FVector(765.f, 265.f, 64.f),  FLinearColor(0.22f, 0.68f, 0.98f), FLinearColor(0.96f, 0.96f, 0.98f), 1.25f, 1.4f },
		{ FVector(915.f, 260.f, 70.f),  FLinearColor(0.98f, 0.56f, 0.14f), FLinearColor(0.92f, 0.24f, 0.56f), 1.15f, 2.7f },
		{ FVector(850.f, 395.f, 78.f),  FLinearColor(0.28f, 0.86f, 0.54f), FLinearColor(0.98f, 0.82f, 0.22f), 1.10f, 4.1f },
		{ FVector(690.f, 320.f, 62.f),  FLinearColor(0.66f, 0.38f, 0.96f), FLinearColor(0.28f, 0.86f, 1.0f),  1.10f, 5.2f }
	};

	for (const FBalloonCfg& Cfg : Configs)
	{
		USceneComponent* BR = NewObject<USceneComponent>(this);
		BR->SetupAttachment(Root);
		BR->SetRelativeLocation(Cfg.LocM * 100.f);
		BR->RegisterComponent();

		const float S = Cfg.Scale;
		// 彩色条纹热气球球囊（多段平滑椭球组合 + 收口裙边 + 藤编吊篮 + 燃烧器暖橙微光）
		AddMeshChild(BR, SphereMesh, FVector(0.f, 0.f, 950.f * S), FVector(10.5f * S, 10.5f * S, 12.2f * S), FRotator::ZeroRotator, Cfg.ColA);
		AddMeshChild(BR, SphereMesh, FVector(0.f, 0.f, 1010.f * S), FVector(10.7f * S, 10.7f * S, 4.0f * S), FRotator::ZeroRotator, Cfg.ColB);
		AddMeshChild(BR, ConeMesh, FVector(0.f, 0.f, 230.f * S), FVector(5.4f * S, 5.4f * S, 6.4f * S), FRotator(180.f, 0.f, 0.f), Cfg.ColB);
		AddMeshChild(BR, CubeMesh, FVector(0.f, 0.f, -260.f * S), FVector(2.2f * S, 2.2f * S, 1.8f * S), FRotator::ZeroRotator, FLinearColor(0.46f, 0.30f, 0.16f));
		for (float rx : { -85.f, 85.f })
		{
			for (float ry : { -85.f, 85.f })
			{
				AddMeshChild(BR, CubeMesh, FVector(rx * S, ry * S, -40.f * S), FVector(0.08f, 0.08f, 3.2f * S), FRotator::ZeroRotator, FLinearColor(0.28f, 0.24f, 0.20f));
			}
		}
		UStaticMeshComponent* FlameCore = AddMeshChild(BR, SphereMesh, FVector(0.f, 0.f, 95.f * S), FVector(1.3f * S), FRotator::ZeroRotator, FLinearColor(1.0f, 0.62f, 0.18f), true, 1.0f);

		FFunBalloon B;
		B.Root = BR;
		B.BaseLocCm = Cfg.LocM * 100.f;
		B.Phase = Cfg.Phase;
		B.HoverAmpCm = 240.f + Cfg.Phase * 25.f;
		B.SpinSpeedDegS = 5.5f + Cfg.Phase;
		if (FlameCore)
		{
			B.GlowMat = Cast<UMaterialInstanceDynamic>(FlameCore->GetMaterial(0));
		}
		Balloons.Add(B);
	}
}

void AFunWorldManager::BuildCruiseShips()
{
	// 严格分航道：桥北 Y ∈ [55m, 540m]，桥南 Y ∈ [-460m, -55m]，100% 零穿模 Y=0 跨江大桥！
	auto MakeShip = [&](float Xm, float MinYm, float MaxYm, float StartYm, float Dir, float SpeedCmS, const FLinearColor& Accent)
	{
		USceneComponent* SR = NewObject<USceneComponent>(this);
		SR->SetupAttachment(Root);
		SR->SetRelativeLocation(FVector(Xm * 100.f, StartYm * 100.f, -118.f));
		SR->SetRelativeRotation(FRotator(0.f, Dir > 0.f ? 90.f : -90.f, 0.f));
		SR->RegisterComponent();

		// 船体沿本地 +X 前进：流线白蓝双层观光船身 + 玻璃观景舱 + 船尾白色波纹尾流
		AddMeshChild(SR, CubeMesh, FVector(0.f, 0.f, 120.f), FVector(28.f, 8.2f, 2.2f), FRotator::ZeroRotator, FLinearColor(0.95f, 0.96f, 0.98f));
		AddMeshChild(SR, ConeMesh, FVector(1650.f, 0.f, 125.f), FVector(8.2f, 8.2f, 6.2f), FRotator(-90.f, 0.f, 0.f), Accent);
		AddMeshChild(SR, CubeMesh, FVector(-100.f, 0.f, 340.f), FVector(18.5f, 6.6f, 2.2f), FRotator::ZeroRotator, Accent);
		AddMeshChild(SR, CubeMesh, FVector(-100.f, 0.f, 520.f), FVector(11.0f, 5.4f, 1.5f), FRotator::ZeroRotator, FLinearColor(0.96f, 0.97f, 0.99f));
		// 观景舷窗暖光带（夜间极美！）
		AddMeshChild(SR, CubeMesh, FVector(-100.f, 0.f, 345.f), FVector(18.7f, 6.8f, 0.72f), FRotator::ZeroRotator, FLinearColor(1.0f, 0.84f, 0.45f), true, 0.8f, true);
		// 船尾白色波纹尾流片
		AddMeshChild(SR, CubeMesh, FVector(-2050.f, 0.f, 12.f), FVector(16.f, 6.8f, 0.08f), FRotator::ZeroRotator, FLinearColor(0.92f, 0.96f, 1.0f));

		FFunCruiseShip S;
		S.Root = SR;
		S.LaneXCm = Xm * 100.f;
		S.MinYCm = MinYm * 100.f;
		S.MaxYCm = MaxYm * 100.f;
		S.CurYCm = StartYm * 100.f;
		S.Dir = Dir;
		S.SpeedCmS = SpeedCmS;
		CruiseShips.Add(S);
	};

	MakeShip(832.f, 55.f, 540.f, 195.f, 1.f, 720.f, FLinearColor(0.10f, 0.34f, 0.72f));
	MakeShip(862.f, -460.f, -55.f, -120.f, -1.f, 640.f, FLinearColor(0.82f, 0.24f, 0.18f));
}

void AFunWorldManager::BuildSpeedCamGates()
{
	// 2 处高空龙门架电子眼：X=240m（东段直道），X=650m（跨江大桥）。支柱立于护栏/路缘外，净空 Z=6.2m，NoCollision。
	struct FGateCfg { float Xm; float HalfSpanM; };
	const FGateCfg Cfgs[2] = { { 240.f, 7.8f }, { 650.f, 6.9f } };

	for (const FGateCfg& Cfg : Cfgs)
	{
		USceneComponent* GR = NewObject<USceneComponent>(this);
		GR->SetupAttachment(Root);
		GR->SetRelativeLocation(FVector(Cfg.Xm * 100.f, 0.f, 0.f));
		GR->RegisterComponent();

		const float Span = Cfg.HalfSpanM * 100.f;
		AddMeshChild(GR, CubeMesh, FVector(0.f, -Span, 310.f), FVector(0.45f, 0.45f, 6.2f), FRotator::ZeroRotator, FLinearColor(0.76f, 0.79f, 0.84f));
		AddMeshChild(GR, CubeMesh, FVector(0.f, Span, 310.f), FVector(0.45f, 0.45f, 6.2f), FRotator::ZeroRotator, FLinearColor(0.76f, 0.79f, 0.84f));
		AddMeshChild(GR, CubeMesh, FVector(0.f, 0.f, 620.f), FVector(0.55f, Cfg.HalfSpanM * 2.f + 0.8f, 0.48f), FRotator::ZeroRotator, FLinearColor(0.82f, 0.85f, 0.89f));
		// 醒目蓝白“电子监控 限速60”牌与双摄像机箱 + 补光灯
		AddMeshChild(GR, CubeMesh, FVector(-30.f, 0.f, 625.f), FVector(0.18f, 4.6f, 1.05f), FRotator::ZeroRotator, FLinearColor(0.12f, 0.42f, 0.88f));
		for (float cy : { -220.f, 220.f })
		{
			AddMeshChild(GR, CubeMesh, FVector(-55.f, cy, 585.f), FVector(0.55f, 0.35f, 0.28f), FRotator(12.f, 0.f, 0.f), FLinearColor(0.18f, 0.20f, 0.24f));
			AddMeshChild(GR, CubeMesh, FVector(-55.f, cy + 50.f, 585.f), FVector(0.28f, 0.30f, 0.30f), FRotator::ZeroRotator, FLinearColor(0.95f, 0.98f, 1.0f), true, 1.4f, true);
		}

		UPointLightComponent* Flash = NewObject<UPointLightComponent>(this);
		Flash->SetupAttachment(GR);
		Flash->SetRelativeLocation(FVector(-120.f, 0.f, 540.f));
		Flash->SetIntensityUnits(ELightUnits::Lumens);
		Flash->SetAttenuationRadius(3600.f);
		Flash->SetLightColor(FLinearColor(0.96f, 0.98f, 1.0f));
		Flash->SetIntensity(0.f);
		Flash->SetCastShadows(false);
		Flash->SetVisibility(false);
		Flash->RegisterComponent();

		FFunSpeedGate G;
		G.GateXCm = Cfg.Xm * 100.f;
		G.HalfSpanYCm = Span + 200.f;
		G.FlashLight = Flash;
		SpeedGates.Add(G);
	}
}

void AFunWorldManager::BuildStuntRamp()
{
	// 东岸滨江开阔空地特技飞跃跳台：(1060m, -28m, 0m)，远离主桥面(Y=0)和外环路(X=1174m)
	const FVector RampCenterCm(106000.f, -2800.f, 108.f);
	const FRotator RampRot(11.f, 0.f, 0.f); // 沿 +X 方向爬升，末端高约 2.8m

	USceneComponent* RR = NewObject<USceneComponent>(this);
	RR->SetupAttachment(Root);
	RR->SetRelativeLocation(RampCenterCm);
	RR->SetRelativeRotation(RampRot);
	RR->RegisterComponent();

	// 实心可驾车飞跃碰撞体
	UBoxComponent* Col = NewObject<UBoxComponent>(this);
	Col->SetupAttachment(RR);
	Col->SetBoxExtent(FVector(900.f, 375.f, 22.f));
	Col->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Col->SetCollisionObjectType(ECC_WorldStatic);
	Col->SetCollisionResponseToAllChannels(ECR_Ignore);
	Col->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Block);
	Col->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Col->ComponentTags.Add(TEXT("RoadSupport"));
	Col->RegisterComponent();

	// 坡道深灰板 + 醒目黄黑警示边条
	AddMeshChild(RR, CubeMesh, FVector::ZeroVector, FVector(18.f, 7.5f, 0.44f), FRotator::ZeroRotator, FLinearColor(0.24f, 0.26f, 0.30f));
	for (float Sy : { -355.f, 355.f })
	{
		AddMeshChild(RR, CubeMesh, FVector(0.f, Sy, 24.f), FVector(18.f, 0.35f, 0.14f), FRotator::ZeroRotator, FLinearColor(0.98f, 0.78f, 0.10f), true, 1.4f, true);
	}
	// 末端引导箭头灯
	AddMeshChild(RR, CubeMesh, FVector(840.f, 0.f, 26.f), FVector(0.8f, 6.2f, 0.18f), FRotator::ZeroRotator, FLinearColor(0.22f, 0.90f, 1.0f), true, 3.0f, true);
}

bool AFunWorldManager::IsNightVisual() const
{
	if (CurrentTimeOfDay == ETimeOfDay::Night || CurrentTimeOfDay == ETimeOfDay::Sunset) { return true; }
	if (CurrentTimeOfDay == ETimeOfDay::AutoCycle)
	{
		const float ElevDeg = FMath::Sin((DynamicHour - 6.f) / 24.f * 2.f * PI) * 52.f;
		return ElevDeg < 8.f;
	}
	return false;
}

void AFunWorldManager::SetTimeOfDay(ETimeOfDay NewTime, bool bLog)
{
	CurrentTimeOfDay = NewTime;
	if (CurrentTimeOfDay == ETimeOfDay::Afternoon) { DynamicHour = 14.5f; }
	else if (CurrentTimeOfDay == ETimeOfDay::Sunset) { DynamicHour = 18.2f; }
	else if (CurrentTimeOfDay == ETimeOfDay::Night) { DynamicHour = 22.5f; }
	else if (CurrentTimeOfDay == ETimeOfDay::Morning) { DynamicHour = 8.5f; }

	ResolveRefs();
	const EWeatherType W = CachedWeather ? CachedWeather->GetWeather() : EWeatherType::Sunny;
	if (CachedRoadBuilder)
	{
		CachedRoadBuilder->ApplyEnvironmentVisuals(W, CurrentTimeOfDay, DynamicHour);
	}
	UpdateNightGlows();

	if (bLog)
	{
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanFun] time_of_day=%s hour=%.1f"), GetTimeOfDayName(), DynamicHour);
	}
}

void AFunWorldManager::CycleTimeOfDay()
{
	const int32 Next = (static_cast<int32>(CurrentTimeOfDay) + 1) % 5;
	SetTimeOfDay(static_cast<ETimeOfDay>(Next), true);
	if (CurrentTimeOfDay == ETimeOfDay::Night)
	{
		PushCoachTip(TEXT("天黑啦！还不按 L 开近光灯？摸黑飙车我心脏可受不了！"), true);
	}
	else if (CurrentTimeOfDay == ETimeOfDay::Sunset)
	{
		PushCoachTip(TEXT("夕阳配晚霞，跨江大桥彩灯点亮了，看路别光看风景！"), true);
	}
	else if (CurrentTimeOfDay == ETimeOfDay::AutoCycle)
	{
		PushCoachTip(TEXT("已开启昼夜流转模式，一分钟体验日出到午夜霓虹。"), true);
	}
	else
	{
		PushCoachTip(FString::Printf(TEXT("已切换时段：%s。"), GetTimeOfDayName()), true);
	}
}

void AFunWorldManager::SetRadioChannel(int32 Channel)
{
	RadioChannel = FMath::Clamp(Channel, 0, 3);
	ResolveRefs();
	if (CachedBeeper)
	{
		CachedBeeper->SetRadioChannel(RadioChannel);
	}
	UE_LOG(LogTemp, Log, TEXT("[KeMuSanFun] radio=%d (%s)"), RadioChannel, GetRadioChannelName());
}

void AFunWorldManager::CycleRadioChannel()
{
	SetRadioChannel((RadioChannel + 1) % 4);
	if (RadioChannel == 0)
	{
		PushCoachTip(TEXT("电台关了，耳根子清净，专注听发动机换挡声！"), true);
	}
	else
	{
		PushCoachTip(FString::Printf(TEXT("车载电台调至：%s"), GetRadioChannelName()), true);
	}
}

const TCHAR* AFunWorldManager::GetRadioChannelName() const
{
	return RadioChannelNames[FMath::Clamp(RadioChannel, 0, 3)];
}

void AFunWorldManager::ToggleCoachTips()
{
	bCoachEnabled = !bCoachEnabled;
	if (!bCoachEnabled)
	{
		CoachMessageTimer = 0.f;
		ActiveCoachMessage.Empty();
	}
	else
	{
		PushCoachTip(TEXT("老教练重新上副驾啦，系好安全带准备听训！"), true);
	}
	UE_LOG(LogTemp, Log, TEXT("[KeMuSanFun] coach_enabled=%d"), bCoachEnabled ? 1 : 0);
}

void AFunWorldManager::PushCoachTip(const FString& Message, bool bBypassCooldown)
{
	if (!bCoachEnabled || bSuppressVisualPopups || Message.IsEmpty()) { return; }
	if (!bBypassCooldown && CoachGlobalCooldown > 0.f) { return; }
	ActiveCoachMessage = Message;
	CoachMessageDuration = 4.4f;
	CoachMessageTimer = CoachMessageDuration;
	CoachGlobalCooldown = bBypassCooldown ? 1.0f : 4.2f;
	++CoachMessageCount;
}

bool AFunWorldManager::TryPushCategoryTip(FName Key, const FString& Msg, float CooldownS)
{
	if (!bCoachEnabled || bSuppressVisualPopups) { return false; }
	if (const float* Last = EventCooldowns.Find(Key))
	{
		if (WorldClock - *Last < CooldownS) { return false; }
	}
	if (CoachGlobalCooldown > 0.f) { return false; }
	EventCooldowns.Add(Key, WorldClock);
	PushCoachTip(Msg, false);
	return true;
}

float AFunWorldManager::GetCoachMessageAlpha() const
{
	if (bSuppressVisualPopups || !bCoachEnabled || CoachMessageTimer <= 0.f) { return 0.f; }
	const float Elapsed = CoachMessageDuration - CoachMessageTimer;
	const float FadeIn = FMath::Clamp(Elapsed / 0.25f, 0.f, 1.f);
	const float FadeOut = FMath::Clamp(CoachMessageTimer / 0.55f, 0.f, 1.f);
	return FadeIn * FadeOut;
}

float AFunWorldManager::GetSpeedCamBannerAlpha() const
{
	if (bSuppressVisualPopups || SpeedCamBannerTimer <= 0.f) { return 0.f; }
	return FMath::Clamp(SpeedCamBannerTimer / 0.6f, 0.f, 1.f);
}

void AFunWorldManager::NotifyPaintChanged(const TCHAR* PaintName)
{
	PushCoachTip(FString::Printf(TEXT("刚提的【%s】新漆，开出去可得小心点别蹭着！"), PaintName), true);
}

void AFunWorldManager::NotifyWeatherChanged(EWeatherType Weather)
{
	if (Weather == EWeatherType::Rainy) { PushCoachTip(TEXT("下雨路面滑，抓地力掉到72%！别学赛车手猛打方向！"), true); }
	else if (Weather == EWeatherType::Snowy) { PushCoachTip(TEXT("下雪结冰抓地力只剩45%，刹车提前三倍距离！"), true); }
	else if (Weather == EWeatherType::Foggy) { PushCoachTip(TEXT("雾这么大，赶紧按 K 开雾灯，不然前方啥也看不见！"), true); }
}

void AFunWorldManager::NotifySightPointModeChanged(int32 Mode)
{
	if (Mode == 1)
	{
		PushCoachTip(TEXT("驾校看点已开启！切 [V] 座舱视角：红点压右白线就是 30cm 满分！"), true);
	}
	else if (Mode == 2)
	{
		PushCoachTip(TEXT("已打开【看点+口诀详解】，按口诀微调方向稳过科目三！"), true);
	}
	else
	{
		PushCoachTip(TEXT("驾校看点已关闭，全凭真车感独立盲操！"), true);
	}
}

void AFunWorldManager::NotifyVehicleModelChanged(const FVehicleModelProfile& Profile)
{
	if (Profile.LicenseClass == ELicenseClass::B2_Truck)
	{
		PushCoachTip(FString::Printf(TEXT("已切到【B2大货·%s】三轴6轮气刹！注意内轮差和0.80MPa气压表。"), Profile.DisplayName), true);
	}
	else if (Profile.LicenseClass == ELicenseClass::A1_Bus)
	{
		PushCoachTip(FString::Printf(TEXT("已切到【A1大客·%s】全景平头！过弯晚打慢转，气刹柔和稳停。"), Profile.DisplayName), true);
	}
	else if (Profile.LicenseClass == ELicenseClass::Military)
	{
		PushCoachTip(FString::Printf(TEXT("已切到【军照·%s】全轮驱动！示廓档支持防空微光管制灯。"), Profile.DisplayName), true);
	}
	else
	{
		PushCoachTip(FString::Printf(TEXT("已换【%s】(%s)，齐线距 %.1fm！"),
			Profile.DisplayName, Profile.ShortTag, Profile.StopLineRefDistM), true);
	}
}

void AFunWorldManager::NotifyExplosion()
{
	PushCoachTip(TEXT("好家伙，练个科目三你把车开炸了？按 F1 换辆新车吧！"), true);
}

void AFunWorldManager::ForceSpeedCamDemo(AKeMuSanPawn* Car, float DemoSpeedKmh)
{
	if (SpeedGates.Num() == 0) { return; }
	FFunSpeedGate& G = SpeedGates[0];
	G.FlashTimer = 0.22f;
	if (G.FlashLight)
	{
		G.FlashLight->SetIntensity(185000.f);
		G.FlashLight->SetVisibility(true);
	}
	ScreenFlashTimer = 0.22f;
	++SpeedCamTriggerCount;
	LastSpeedCamBanner = FString::Printf(TEXT("[抓拍] 电子眼超速纪念 · %.0f km/h（限速60）"), DemoSpeedKmh);
	SpeedCamBannerTimer = 4.2f;
	ResolveRefs();
	if (CachedBeeper) { CachedBeeper->PlayCameraShutter(); }
	PushCoachTip(FString::Printf(TEXT("咔嚓！%.0f km/h 喜提电子眼高清靓照一张（练习不扣分）！"), DemoSpeedKmh), true);
	UE_LOG(LogTemp, Log, TEXT("[KeMuSanFun] speedcam_triggered count=%d speed_kmh=%.1f"), SpeedCamTriggerCount, DemoSpeedKmh);
}

void AFunWorldManager::UpdateNightGlows()
{
	const bool bNight = IsNightVisual();
	const float BaseBoost = bNight ? 6.5f : 0.65f;
	for (UMaterialInstanceDynamic* Mat : NightGlowMats)
	{
		if (Mat) { Mat->SetScalarParameterValue(FName("EmissiveBoost"), BaseBoost); }
	}
	for (const FFunBalloon& B : Balloons)
	{
		if (B.GlowMat) { B.GlowMat->SetScalarParameterValue(FName("EmissiveBoost"), bNight ? 8.5f : 0.8f); }
	}
}

void AFunWorldManager::UpdateLandmarks(float Dt)
{
	const bool bNight = IsNightVisual();

	// 1. 摩天轮平稳旋转 + 轿厢反向旋转保持水平 + 霓虹灯珠流光
	if (FerrisHub)
	{
		FerrisAngleDeg = FMath::Fmod(FerrisAngleDeg + Dt * 8.0f, 360.f);
		FerrisHub->SetRelativeRotation(FRotator(0.f, 0.f, FerrisAngleDeg));
		for (const FFunFerrisGondola& G : FerrisGondolas)
		{
			if (G.Pivot)
			{
				G.Pivot->SetRelativeRotation(FRotator(0.f, 0.f, -FerrisAngleDeg));
			}
		}
		for (int32 i = 0; i < FerrisNeonMats.Num(); ++i)
		{
			if (!FerrisNeonMats[i]) { continue; }
			const float Pulse = 0.65f + 0.35f * FMath::Sin(WorldClock * 3.8f + i * 0.7f);
			FerrisNeonMats[i]->SetScalarParameterValue(FName("EmissiveBoost"), (bNight ? 11.5f : 1.0f) * Pulse);
		}
	}

	// 2. 热气球柔和起伏与慢速自转
	for (const FFunBalloon& B : Balloons)
	{
		if (!B.Root) { continue; }
		const float DZ = FMath::Sin(WorldClock * 0.55f + B.Phase) * B.HoverAmpCm;
		const float DY = FMath::Cos(WorldClock * 0.32f + B.Phase * 1.3f) * 320.f;
		B.Root->SetRelativeLocation(B.BaseLocCm + FVector(0.f, DY, DZ));
		B.Root->SetRelativeRotation(FRotator(0.f, WorldClock * B.SpinSpeedDegS, 0.f));
		if (B.GlowMat && bNight)
		{
			const float Burn = 7.0f + 3.5f * FMath::Sin(WorldClock * 6.0f + B.Phase * 2.1f);
			B.GlowMat->SetScalarParameterValue(FName("EmissiveBoost"), Burn);
		}
	}

	// 3. 大江双层观光游轮分航道往返巡航
	for (FFunCruiseShip& S : CruiseShips)
	{
		if (!S.Root) { continue; }
		const float DeltaY = S.Dir * S.SpeedCmS * Dt;
		S.CurYCm += DeltaY;
		CruiseTotalDistanceM += FMath::Abs(DeltaY) * 0.01f;
		if (S.CurYCm > S.MaxYCm) { S.CurYCm = S.MaxYCm; S.Dir = -1.f; }
		if (S.CurYCm < S.MinYCm) { S.CurYCm = S.MinYCm; S.Dir = 1.f; }
		S.Root->SetRelativeLocation(FVector(S.LaneXCm, S.CurYCm, -118.f));
		S.Root->SetRelativeRotation(FRotator(0.f, S.Dir > 0.f ? 90.f : -90.f, FMath::Sin(WorldClock * 1.8f) * 1.2f));
	}
}

void AFunWorldManager::UpdateSpeedCams(float Dt, AKeMuSanPawn* Car)
{
	for (FFunSpeedGate& G : SpeedGates)
	{
		if (G.Cooldown > 0.f) { G.Cooldown -= Dt; }
		if (G.FlashTimer > 0.f)
		{
			G.FlashTimer -= Dt;
			if (G.FlashLight)
			{
				const float Alpha = FMath::Clamp(G.FlashTimer / 0.18f, 0.f, 1.f);
				G.FlashLight->SetIntensity(185000.f * Alpha);
				G.FlashLight->SetVisibility(G.FlashTimer > 0.f);
			}
		}
		if (!Car) { continue; }
		const FVector Loc = Car->GetActorLocation();
		const bool bCrossed = G.bHasPrev &&
			((G.PrevCarXCm < G.GateXCm && Loc.X >= G.GateXCm) || (G.PrevCarXCm > G.GateXCm && Loc.X <= G.GateXCm));
		if (bCrossed && FMath::Abs(Loc.Y) <= G.HalfSpanYCm && G.Cooldown <= 0.f)
		{
			const float Spd = FMath::Abs(Car->GetSpeedKmh());
			if (Spd > 62.f)
			{
				G.Cooldown = 6.0f;
				G.FlashTimer = 0.20f;
				ScreenFlashTimer = 0.22f;
				++SpeedCamTriggerCount;
				LastSpeedCamBanner = FString::Printf(TEXT("[抓拍] 电子眼超速纪念 · %.0f km/h（限速60）"), Spd);
				SpeedCamBannerTimer = 4.2f;
				if (G.FlashLight) { G.FlashLight->SetIntensity(185000.f); G.FlashLight->SetVisibility(true); }
				if (CachedBeeper) { CachedBeeper->PlayCameraShutter(); }
				PushCoachTip(FString::Printf(TEXT("咔嚓！%.0f km/h 喜提电子眼高清靓照一张！"), Spd), true);
				UE_LOG(LogTemp, Log, TEXT("[KeMuSanFun] speedcam_triggered count=%d speed_kmh=%.1f"), SpeedCamTriggerCount, Spd);
			}
		}
		G.PrevCarXCm = Loc.X;
		G.bHasPrev = true;
	}
}

void AFunWorldManager::UpdateJumpTracker(float Dt, AKeMuSanPawn* Car)
{
	if (!Car) { return; }
	const float Z = Car->GetActorLocation().Z;
	if (Z > 155.f) // 高于正常路面 0.7m 以上计为腾空
	{
		if (!bAirborne)
		{
			bAirborne = true;
			AirborneTime = 0.f;
			JumpStartLocCm = Car->GetActorLocation();
		}
		AirborneTime += Dt;
	}
	else if (bAirborne)
	{
		if (AirborneTime >= 0.55f)
		{
			LastJumpAirTimeS = AirborneTime;
			LastJumpDistanceM = FVector::Dist2D(JumpStartLocCm, Car->GetActorLocation()) * 0.01f;
			BestJumpDistanceM = FMath::Max(BestJumpDistanceM, LastJumpDistanceM);
			if (CachedBeeper) { CachedBeeper->PlayDoubleDing(); }
			PushCoachTip(FString::Printf(TEXT("起飞啦！滞空 %.2f 秒，飞跃 %.1f 米（最佳 %.1f 米）！"), LastJumpAirTimeS, LastJumpDistanceM, BestJumpDistanceM), true);
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanFun] stunt_jump air=%.2fs dist=%.1fm"), LastJumpAirTimeS, LastJumpDistanceM);
		}
		bAirborne = false;
		AirborneTime = 0.f;
	}
}

void AFunWorldManager::UpdateCoachMonitor(float Dt, AKeMuSanPawn* Car)
{
	if (!Car || bSuppressVisualPopups || !bCoachEnabled) { return; }
	const float Spd = FMath::Abs(Car->GetSpeedKmh());
	if (Car->IsHandbrakeOn() && Car->GetThrottleInput() > 0.35f && Spd < 3.f)
	{
		TryPushCategoryTip(TEXT("handbrake_gas"), TEXT("手刹拉着死踩油门，你是要把后轮烧烤了吗？快按空格！"), 8.f);
	}
	else if (Car->IsStalled())
	{
		TryPushCategoryTip(TEXT("stall"), TEXT("熄火啦！离合抬太猛，稳住心态挂空挡重新起步！"), 8.f);
	}
	else if (Car->IsSkidding() && Spd > 22.f)
	{
		TryPushCategoryTip(TEXT("skid"), TEXT("哇哦秋名山飘起来了！别炫技，松油门稳住方向！"), 7.f);
	}
	else if (IsNightVisual() && !Car->IsLowBeamOn() && !Car->IsHighBeamOn() && Spd > 10.f)
	{
		TryPushCategoryTip(TEXT("night_nolight"), TEXT("天都黑透了还不按 L 开大灯？省电费呢？"), 12.f);
	}
	else if (Car->GetActorLocation().X > 60000.f && Car->GetActorLocation().X < 105000.f)
	{
		TryPushCategoryTip(TEXT("bridge"), TEXT("上跨江大桥了，右边江畔就是摩天轮，抓紧方向盘别光看景！"), 30.f);
	}
	else if (Car->IsHornHeld())
	{
		TryPushCategoryTip(TEXT("horn"), TEXT("按喇叭有用但别按住不放，整条街都以为结婚接亲呢！"), 9.f);
	}
}

void AFunWorldManager::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	WorldClock += DeltaSeconds;
	if (CoachGlobalCooldown > 0.f) { CoachGlobalCooldown -= DeltaSeconds; }
	if (CoachMessageTimer > 0.f) { CoachMessageTimer -= DeltaSeconds; }
	if (ScreenFlashTimer > 0.f) { ScreenFlashTimer -= DeltaSeconds; }
	if (SpeedCamBannerTimer > 0.f) { SpeedCamBannerTimer -= DeltaSeconds; }

	// 自动昼夜流转（~120 秒完成一天循环，每秒更新一次光照避免频繁天光重捕捉影响帧率）
	if (CurrentTimeOfDay == ETimeOfDay::AutoCycle)
	{
		DynamicHour = FMath::Fmod(DynamicHour + DeltaSeconds * 0.20f, 24.f);
		AutoCycleSyncAccum += DeltaSeconds;
		if (AutoCycleSyncAccum >= 1.2f)
		{
			AutoCycleSyncAccum = 0.f;
			ResolveRefs();
			if (CachedRoadBuilder)
			{
				const EWeatherType W = CachedWeather ? CachedWeather->GetWeather() : EWeatherType::Sunny;
				CachedRoadBuilder->ApplyEnvironmentVisuals(W, CurrentTimeOfDay, DynamicHour);
			}
			UpdateNightGlows();
		}
	}

	UpdateLandmarks(DeltaSeconds);

	AKeMuSanPawn* Car = nullptr;
	if (UWorld* World = GetWorld())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			Car = Cast<AKeMuSanPawn>(PC->GetPawn());
		}
	}
	UpdateSpeedCams(DeltaSeconds, Car);
	UpdateJumpTracker(DeltaSeconds, Car);
	UpdateCoachMonitor(DeltaSeconds, Car);
}
