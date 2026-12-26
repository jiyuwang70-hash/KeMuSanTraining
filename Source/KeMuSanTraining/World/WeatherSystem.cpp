#include "WeatherSystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"

#include "BeepSynth.h"
#include "KeMuSanPawn.h"
#include "RoadBuilder.h"
#include "TrafficActors.h"
#include "VehicleAssetRegistry.h"
#include "VehicleDynamicsComponent.h"
#include "FunWorldManager.h"

namespace
{
	constexpr int32 NumRainDrops = 1500;
	constexpr int32 NumSnowFlakes = 950;
	constexpr float BoxHalfXYCm = 1900.f; // 环绕玩家/相机 38m × 38m
	constexpr float BoxHeightCm = 1600.f; // 高度 16m
}

AWeatherManager::AWeatherManager()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	RainPool = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RainPool"));
	RainPool->SetupAttachment(Root);
	RainPool->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RainPool->SetCastShadow(false);
	RainPool->SetVisibility(false);

	SnowPool = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SnowPool"));
	SnowPool->SetupAttachment(Root);
	SnowPool->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SnowPool->SetCastShadow(false);
	SnowPool->SetVisibility(false);
}

AWeatherManager* AWeatherManager::Get(UWorld* World)
{
	if (!World) { return nullptr; }
	for (TActorIterator<AWeatherManager> It(World); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

void AWeatherManager::BeginPlay()
{
	Super::BeginPlay();
	InitParticles();
	ResolveRefs();

	// 读取可选启动参数 -weather=sunny|rainy|snowy|foggy（默认 Sunny 不干扰原有测试）
	EWeatherType Initial = EWeatherType::Sunny;
	FString Arg;
	if (FParse::Value(FCommandLine::Get(), TEXT("weather="), Arg))
	{
		Arg = Arg.ToLower();
		if (Arg == TEXT("rainy") || Arg == TEXT("rain")) { Initial = EWeatherType::Rainy; }
		else if (Arg == TEXT("snowy") || Arg == TEXT("snow")) { Initial = EWeatherType::Snowy; }
		else if (Arg == TEXT("foggy") || Arg == TEXT("fog")) { Initial = EWeatherType::Foggy; }
	}
	SetWeather(Initial, true);
}

void AWeatherManager::ResolveRefs()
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
}

void AWeatherManager::InitParticles()
{
	if (bParticlesInitialized) { return; }
	bParticlesInitialized = true;

	FRandomStream Rng(20261225);
	UStaticMesh* RainMesh = KeMuSanAssets::ParticleRain();
	UStaticMesh* SnowMesh = KeMuSanAssets::ParticleSnow();
	UMaterialInterface* RainBase = KeMuSanAssets::MatRain();

	if (RainMesh && RainPool)
	{
		RainPool->SetStaticMesh(RainMesh);
		UMaterialInstanceDynamic* RainMat = UMaterialInstanceDynamic::Create(RainBase, this);
		RainMat->SetVectorParameterValue(FName("Color"), FLinearColor(0.84f, 0.91f, 1.0f));
		RainMat->SetScalarParameterValue(FName("EmissiveBoost"), 0.85f);
		RainPool->SetMaterial(0, RainMat);
		RainDrops.Reserve(NumRainDrops);
		for (int32 i = 0; i < NumRainDrops; ++i)
		{
			FPrecipDrop D;
			D.OffsetCm = FVector(Rng.FRandRange(-BoxHalfXYCm, BoxHalfXYCm), Rng.FRandRange(-BoxHalfXYCm, BoxHalfXYCm), Rng.FRandRange(0.f, BoxHeightCm));
			D.FallSpeedCmS = Rng.FRandRange(1550.f, 2250.f);
			D.Phase = Rng.FRandRange(0.f, 6.283f);
			D.Scale = Rng.FRandRange(0.75f, 1.25f);
			RainDrops.Add(D);
			RainPool->AddInstance(FTransform(FRotator::ZeroRotator, D.OffsetCm, FVector(D.Scale, D.Scale, D.Scale * 1.15f)));
		}
	}

	if (SnowMesh && SnowPool)
	{
		SnowPool->SetStaticMesh(SnowMesh);
		UMaterialInterface* SnowBase = KeMuSanAssets::MatSnow();
		UMaterialInstanceDynamic* SnowMat = UMaterialInstanceDynamic::Create(SnowBase, this);
		SnowMat->SetVectorParameterValue(FName("Color"), FLinearColor(0.96f, 0.98f, 1.0f));
		SnowMat->SetScalarParameterValue(FName("EmissiveBoost"), 1.2f);
		SnowPool->SetMaterial(0, SnowMat);
		SnowFlakes.Reserve(NumSnowFlakes);
		for (int32 i = 0; i < NumSnowFlakes; ++i)
		{
			FPrecipDrop S;
			S.OffsetCm = FVector(Rng.FRandRange(-BoxHalfXYCm, BoxHalfXYCm), Rng.FRandRange(-BoxHalfXYCm, BoxHalfXYCm), Rng.FRandRange(0.f, BoxHeightCm));
			S.FallSpeedCmS = Rng.FRandRange(110.f, 220.f);
			S.Phase = Rng.FRandRange(0.f, 6.283f);
			S.Scale = Rng.FRandRange(0.70f, 1.50f);
			SnowFlakes.Add(S);
			SnowPool->AddInstance(FTransform(FRotator::ZeroRotator, S.OffsetCm, FVector(S.Scale)));
		}
	}
}

FString AWeatherManager::GetRoadConditionHint() const
{
	switch (CurrentWeather)
	{
	case EWeatherType::Rainy: return TEXT("路面湿滑 · 抓地力72%");
	case EWeatherType::Snowy: return TEXT("积雪结冰 · 抓地力45%");
	case EWeatherType::Foggy: return TEXT("低能见度 · 建议开雾灯");
	default: return TEXT("干燥良好 · 抓地力100%");
	}
}

void AWeatherManager::SetWeather(EWeatherType NewWeather, bool bLog)
{
	CurrentWeather = NewWeather;
	switch (CurrentWeather)
	{
	case EWeatherType::Rainy: GripMultiplier = 0.72f; break;
	case EWeatherType::Snowy: GripMultiplier = 0.45f; break;
	case EWeatherType::Foggy: GripMultiplier = 0.88f; break;
	default:                  GripMultiplier = 1.00f; break;
	}

	ResolveRefs();
	if (CachedRoadBuilder)
	{
		CachedRoadBuilder->ApplyWeatherVisuals(CurrentWeather);
	}
	if (RainPool) { RainPool->SetVisibility(CurrentWeather == EWeatherType::Rainy); }
	if (SnowPool) { SnowPool->SetVisibility(CurrentWeather == EWeatherType::Snowy); }

	PushGripToAllVehicles();
	ApplyAmbientAudio();

	if (bLog)
	{
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanWeather] set=%s grip=%.2f"), GetWeatherName(), GripMultiplier);
	}
}

void AWeatherManager::CycleWeather()
{
	const int32 Next = (static_cast<int32>(CurrentWeather) + 1) % 4;
	SetWeather(static_cast<EWeatherType>(Next), true);
	if (AFunWorldManager* FM = AFunWorldManager::Get(GetWorld()))
	{
		FM->NotifyWeatherChanged(CurrentWeather);
	}
}

void AWeatherManager::PushGripToAllVehicles()
{
	UWorld* World = GetWorld();
	if (!World) { return; }
	for (TActorIterator<AKeMuSanPawn> It(World); It; ++It)
	{
		if (UVehicleDynamicsComponent* Dyn = It->GetDynamics())
		{
			Dyn->SetWeatherGripMultiplier(GripMultiplier);
		}
	}
	for (TActorIterator<AAICar> It(World); It; ++It)
	{
		if (UVehicleDynamicsComponent* Dyn = It->GetDynamics())
		{
			Dyn->SetWeatherGripMultiplier(GripMultiplier);
		}
	}
}

void AWeatherManager::ApplyAmbientAudio()
{
	if (!CachedBeeper) { ResolveRefs(); }
	if (!CachedBeeper) { return; }
	switch (CurrentWeather)
	{
	case EWeatherType::Rainy: CachedBeeper->SetWeatherAmbient(0.55f, 0.15f); break;
	case EWeatherType::Snowy: CachedBeeper->SetWeatherAmbient(0.0f, 0.50f); break;
	case EWeatherType::Foggy: CachedBeeper->SetWeatherAmbient(0.0f, 0.22f); break;
	default:                  CachedBeeper->SetWeatherAmbient(0.0f, 0.0f); break;
	}
}

void AWeatherManager::UpdateParticles(float DeltaSeconds)
{
	const bool bIsRain = (CurrentWeather == EWeatherType::Rainy);
	const bool bIsSnow = (CurrentWeather == EWeatherType::Snowy);
	if (!bIsRain && !bIsSnow) { return; }

	FVector Focus = FVector::ZeroVector;
	if (UWorld* World = GetWorld())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			FRotator IgnoredRot;
			PC->GetPlayerViewPoint(Focus, IgnoredRot);
		}
	}
	const FVector Origin(Focus.X, Focus.Y, FMath::Max(0.f, Focus.Z - 450.f));
	SetActorLocation(Origin);

	if (bIsRain && RainPool && RainDrops.Num() > 0)
	{
		for (int32 i = 0; i < RainDrops.Num(); ++i)
		{
			FPrecipDrop& D = RainDrops[i];
			D.OffsetCm.Z -= D.FallSpeedCmS * DeltaSeconds;
			D.OffsetCm.X -= 220.f * DeltaSeconds;
			if (D.OffsetCm.Z < -120.f) { D.OffsetCm.Z += BoxHeightCm; }
			if (D.OffsetCm.X < -BoxHalfXYCm) { D.OffsetCm.X += BoxHalfXYCm * 2.f; }
			const FTransform Xf(FRotator(0.f, 0.f, 0.f), D.OffsetCm, FVector(D.Scale, D.Scale, D.Scale));
			RainPool->UpdateInstanceTransform(i, Xf, false, i == RainDrops.Num() - 1, true);
		}
	}
	else if (bIsSnow && SnowPool && SnowFlakes.Num() > 0)
	{
		for (int32 i = 0; i < SnowFlakes.Num(); ++i)
		{
			FPrecipDrop& S = SnowFlakes[i];
			S.OffsetCm.Z -= S.FallSpeedCmS * DeltaSeconds;
			S.OffsetCm.X += FMath::Sin(AnimClock * 1.4f + S.Phase) * 95.f * DeltaSeconds;
			S.OffsetCm.Y += FMath::Cos(AnimClock * 1.1f + S.Phase * 1.3f) * 75.f * DeltaSeconds;
			if (S.OffsetCm.Z < -80.f) { S.OffsetCm.Z += BoxHeightCm; }
			if (S.OffsetCm.X < -BoxHalfXYCm) { S.OffsetCm.X += BoxHalfXYCm * 2.f; }
			if (S.OffsetCm.X > BoxHalfXYCm) { S.OffsetCm.X -= BoxHalfXYCm * 2.f; }
			if (S.OffsetCm.Y < -BoxHalfXYCm) { S.OffsetCm.Y += BoxHalfXYCm * 2.f; }
			if (S.OffsetCm.Y > BoxHalfXYCm) { S.OffsetCm.Y -= BoxHalfXYCm * 2.f; }
			const FRotator Rot(AnimClock * 65.f + S.Phase * 40.f, AnimClock * 42.f, S.Phase * 30.f);
			SnowPool->UpdateInstanceTransform(i, FTransform(Rot, S.OffsetCm, FVector(S.Scale)), false, i == SnowFlakes.Num() - 1, true);
		}
	}
}

void AWeatherManager::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AnimClock += DeltaSeconds;
	UpdateParticles(DeltaSeconds);

	// 周期性同步给新生成/回收复用的社会车辆抓地力系数
	GripSyncTimer += DeltaSeconds;
	if (GripSyncTimer >= 1.0f)
	{
		GripSyncTimer = 0.f;
		PushGripToAllVehicles();
		ApplyAmbientAudio();
	}
}
