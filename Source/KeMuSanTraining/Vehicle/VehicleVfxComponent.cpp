#include "VehicleVfxComponent.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

#include "BeepSynth.h"
#include "FunWorldManager.h"
#include "KeMuSanPawn.h"
#include "VehicleAssetRegistry.h"

UVehicleVfxComponent::UVehicleVfxComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UVehicleVfxComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearAllVfx();
	Super::EndPlay(EndPlayReason);
}

void UVehicleVfxComponent::SpawnDebrisBatch(const FVector& WorldPoint, const FVector& WorldNormal, int32 Count, float SpeedScale, const FLinearColor& PaintColor)
{
	UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	if (!World || !Owner) { return; }

	UStaticMesh* MetalMesh = KeMuSanAssets::DebrisMetal();
	UStaticMesh* GlassMesh = KeMuSanAssets::DebrisGlass();
	UMaterialInterface* PaintMat = KeMuSanAssets::MatCarPaint();
	UMaterialInterface* GlassMat = KeMuSanAssets::MatGlass();
	if (!MetalMesh && !GlassMesh) { return; }

	const FVector UpBias(0.f, 0.f, 0.72f);
	const FVector BaseDir = (WorldNormal.GetSafeNormal() + UpBias).GetSafeNormal();

	for (int32 i = 0; i < Count; ++i)
	{
		const bool bIsGlass = (i % 3 == 0) && (GlassMesh != nullptr);
		UStaticMesh* UseMesh = bIsGlass ? GlassMesh : (MetalMesh ? MetalMesh : GlassMesh);
		if (!UseMesh) { continue; }

		UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(Owner);
		Comp->SetStaticMesh(UseMesh);
		Comp->SetWorldLocation(WorldPoint + FMath::VRand() * 38.f + FVector(0.f, 0.f, 22.f));
		Comp->SetWorldRotation(FRotator(FMath::FRandRange(-180.f, 180.f), FMath::FRandRange(-180.f, 180.f), FMath::FRandRange(-180.f, 180.f)));
		const float Sc = bIsGlass ? FMath::FRandRange(1.2f, 2.1f) : FMath::FRandRange(1.35f, 2.45f);
		Comp->SetWorldScale3D(FVector(Sc));

		// 碎片仅与地面/建筑碰撞弹跳，严格忽略车辆与行人以防干扰既有物理测试断言
		Comp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Comp->SetCollisionObjectType(ECC_PhysicsBody);
		Comp->SetCollisionResponseToAllChannels(ECR_Ignore);
		Comp->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		Comp->SetSimulatePhysics(true);
		Comp->SetEnableGravity(true);

		if (bIsGlass)
		{
			Comp->SetMaterial(0, GlassMat);
		}
		else if (UMaterialInstanceDynamic* DM = UMaterialInstanceDynamic::Create(PaintMat, Owner))
		{
			DM->SetVectorParameterValue(FName("Color"), i % 2 == 0 ? PaintColor : FLinearColor(0.22f, 0.22f, 0.24f));
			Comp->SetMaterial(0, DM);
		}
		Comp->RegisterComponent();
		Comp->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);

		const FVector LaunchDir = (BaseDir + FMath::VRand() * 0.95f).GetSafeNormal();
		Comp->SetPhysicsLinearVelocity(LaunchDir * FMath::FRandRange(200.f, 520.f) * SpeedScale + FVector(0.f, 0.f, FMath::FRandRange(140.f, 340.f)));
		Comp->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * 540.f);

		FVfxActiveDebris Entry;
		Entry.Comp = Comp;
		Entry.Age = 0.f;
		Entry.Lifetime = FMath::FRandRange(5.0f, 8.5f);
		ActiveDebris.Add(Entry);
		++SpawnedDebrisCount;
	}
}

void UVehicleVfxComponent::SpawnCard(const FVector& WorldPoint, const FVector& Velocity, float StartScale, float EndScale, float Lifetime, EVfxCardKind Kind)
{
	AActor* Owner = GetOwner();
	if (!Owner) { return; }
	UStaticMesh* CardMesh = KeMuSanAssets::VfxCard();
	if (!CardMesh) { return; }

	UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(Owner);
	Comp->SetStaticMesh(CardMesh);
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Comp->SetCastShadow(false);
	Comp->SetWorldLocation(WorldPoint);
	Comp->SetWorldScale3D(FVector(StartScale));
	// 透明粒子排序略微抬高火焰优于浓烟，避免闪烁遮挡
	Comp->SetTranslucentSortPriority(Kind == EVfxCardKind::Spark ? 3 : (Kind == EVfxCardKind::Fire ? 2 : 1));

	UMaterialInterface* BaseMat = KeMuSanAssets::MatVfxFire();
	if (Kind == EVfxCardKind::Smoke) { BaseMat = KeMuSanAssets::MatVfxSmoke(); }
	else if (Kind == EVfxCardKind::Spark) { BaseMat = KeMuSanAssets::MatVfxSpark(); }

	UMaterialInstanceDynamic* Mat = UMaterialInstanceDynamic::Create(BaseMat, Owner);
	const float SubStart = FMath::FRandRange(0.f, 48.f);
	if (Kind == EVfxCardKind::Fire)
	{
		Mat->SetVectorParameterValue(FName("Color"), FLinearColor(1.0f, 0.72f, 0.28f));
		Mat->SetScalarParameterValue(FName("EmissiveBoost"), 4.2f);
		Mat->SetScalarParameterValue(FName("Opacity"), 0.92f);
		Mat->SetScalarParameterValue(FName("SubFrame"), SubStart);
	}
	else if (Kind == EVfxCardKind::Smoke)
	{
		const float Gray = FMath::FRandRange(0.05f, 0.13f);
		Mat->SetVectorParameterValue(FName("Color"), FLinearColor(Gray, Gray, Gray * 1.04f));
		Mat->SetScalarParameterValue(FName("Opacity"), 0.78f);
		Mat->SetScalarParameterValue(FName("SubFrame"), SubStart);
	}
	else
	{
		Mat->SetVectorParameterValue(FName("Color"), FLinearColor(1.0f, 0.78f, 0.30f));
		Mat->SetScalarParameterValue(FName("EmissiveBoost"), 14.0f);
	}
	Comp->SetMaterial(0, Mat);

	if (UWorld* World = GetWorld())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			FVector CamLoc;
			FRotator CamRot;
			PC->GetPlayerViewPoint(CamLoc, CamRot);
			const FVector ToCam = (CamLoc - WorldPoint).GetSafeNormal();
			Comp->SetWorldRotation(ToCam.Rotation());
		}
	}

	Comp->RegisterComponent();
	Comp->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);

	FVfxActiveCard Card;
	Card.Comp = Comp;
	Card.Mat = Mat;
	Card.Velocity = Velocity;
	Card.Age = 0.f;
	Card.Lifetime = Lifetime;
	Card.StartScale = StartScale;
	Card.EndScale = EndScale;
	Card.RollDeg = FMath::FRandRange(0.f, 360.f);
	Card.RollSpeedDeg = FMath::FRandRange(-42.f, 42.f);
	Card.SubFrameStart = SubStart;
	Card.SubFrameSpeed = (Kind == EVfxCardKind::Fire) ? 24.f : 11.f;
	Card.Kind = Kind;
	ActiveCards.Add(Card);
}

void UVehicleVfxComponent::TriggerCameraShake(float Intensity)
{
	UWorld* World = GetWorld();
	if (!World) { return; }
	for (TActorIterator<AKeMuSanPawn> It(World); It; ++It)
	{
		if (FVector::Dist(It->GetActorLocation(), GetOwner()->GetActorLocation()) < 8000.f)
		{
			It->AddCameraShake(Intensity);
		}
	}
}

void UVehicleVfxComponent::TriggerImpactVfx(const FVector& WorldPoint, const FVector& WorldNormal, float DeltaVMs, const FLinearColor& PaintColor, bool bForceExplosion)
{
	UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	if (!World || !Owner) { return; }

	const float Now = World->GetTimeSeconds();
	if (!bForceExplosion && (DeltaVMs < 1.6f || Now - LastVfxTime < 0.16f))
	{
		return;
	}
	LastVfxTime = Now;
	AccumulatedImpactDeltaV += DeltaVMs;
	LastImpactLocal = Owner->GetActorTransform().InverseTransformPosition(WorldPoint);

	const bool bExplode = bForceExplosion || DeltaVMs >= 7.0f || (AccumulatedImpactDeltaV >= 15.0f && DeltaVMs >= 3.2f);
	if (bExplode)
	{
		++ExplosionCount;
		bBurning = true;
		BurnTimer = 14.f;
		BurnEmitAccum = 0.f;

		SpawnDebrisBatch(WorldPoint, WorldNormal, 28, 1.35f, PaintColor);

		// 强光闪爆点光源（适中亮度避免地面过曝死白，凸显炽烈火球与黑烟层次）
		if (!FlashLight)
		{
			FlashLight = NewObject<UPointLightComponent>(Owner);
			FlashLight->SetIntensityUnits(ELightUnits::Lumens);
			FlashLight->SetAttenuationRadius(2800.f);
			FlashLight->SetLightColor(FLinearColor(1.0f, 0.46f, 0.10f));
			FlashLight->SetCastShadows(false);
			FlashLight->RegisterComponent();
			FlashLight->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		}
		FlashLight->SetWorldLocation(WorldPoint + FVector(0.f, 0.f, 120.f));
		FlashBaseIntensity = 48000.f;
		FlashLight->SetIntensity(FlashBaseIntensity);
		FlashLight->SetVisibility(true);
		FlashTimer = 0.65f;

		// 1) 核心炽烈翻滚火球群（聚焦车头引擎舱，留出清晰车体与黑烟层次）
		for (int32 i = 0; i < 14; ++i)
		{
			const FVector Offset = FVector(FMath::FRandRange(-75.f, 75.f), FMath::FRandRange(-75.f, 75.f), FMath::FRandRange(25.f, 115.f));
			const FVector Vel = FVector(FMath::FRandRange(-110.f, 110.f), FMath::FRandRange(-110.f, 110.f), FMath::FRandRange(110.f, 260.f));
			SpawnCard(WorldPoint + Offset, Vel, FMath::FRandRange(1.35f, 2.05f), FMath::FRandRange(2.5f, 3.8f), FMath::FRandRange(0.85f, 1.55f), EVfxCardKind::Fire);
		}
		// 2) 低空径向冲击火浪
		for (int32 i = 0; i < 8; ++i)
		{
			const float Ang = (2.f * PI * i) / 8.f + FMath::FRandRange(-0.18f, 0.18f);
			const FVector Radial(FMath::Cos(Ang), FMath::Sin(Ang), FMath::FRandRange(0.06f, 0.22f));
			SpawnCard(WorldPoint + Radial * 55.f + FVector(0.f, 0.f, 28.f), Radial.GetSafeNormal() * FMath::FRandRange(220.f, 440.f), 1.2f, 2.4f, FMath::FRandRange(0.65f, 1.0f), EVfxCardKind::Fire);
		}
		// 3) 高耸层叠受光体积黑烟柱
		for (int32 i = 0; i < 24; ++i)
		{
			const FVector Offset = FVector(FMath::FRandRange(-110.f, 110.f), FMath::FRandRange(-110.f, 110.f), FMath::FRandRange(115.f, 320.f));
			const FVector Vel = FVector(FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(150.f, 320.f));
			SpawnCard(WorldPoint + Offset, Vel, FMath::FRandRange(2.2f, 3.4f), FMath::FRandRange(4.8f, 7.2f), FMath::FRandRange(2.6f, 4.8f), EVfxCardKind::Smoke);
		}
		// 4) 高速飞溅炽热火星
		for (int32 i = 0; i < 24; ++i)
		{
			const FVector Vel = (FMath::VRand() + FVector(0.f, 0.f, 0.65f)).GetSafeNormal() * FMath::FRandRange(580.f, 1380.f);
			SpawnCard(WorldPoint + FVector(0.f, 0.f, 65.f), Vel, FMath::FRandRange(0.24f, 0.42f), 0.08f, FMath::FRandRange(0.45f, 0.95f), EVfxCardKind::Spark);
		}

		for (TActorIterator<ABeeper> It(World); It; ++It)
		{
			It->PlayExplosion(1.0f);
			break;
		}
		TriggerCameraShake(1.0f);
		if (AFunWorldManager* FM = AFunWorldManager::Get(World))
		{
			FM->NotifyExplosion();
		}
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanVfx] EXPLOSION count=%d delta_v_ms=%.2f debris_total=%d cards=%d"), ExplosionCount, DeltaVMs, SpawnedDebrisCount, ActiveCards.Num());
	}
	else
	{
		// 中轻度碰撞：飞溅金属/玻璃残片 + 炽热火星 + 柔和灰烟
		const int32 DebrisNum = FMath::Clamp(FMath::RoundToInt(DeltaVMs * 2.5f) + 6, 8, 14);
		SpawnDebrisBatch(WorldPoint, WorldNormal, DebrisNum, 0.85f, PaintColor);
		for (int32 i = 0; i < 8; ++i)
		{
			SpawnCard(WorldPoint + FMath::VRand() * 22.f, (WorldNormal + FMath::VRand() * 0.7f + FVector(0.f, 0.f, 0.6f)).GetSafeNormal() * FMath::FRandRange(240.f, 560.f), 0.25f, 0.06f, 0.38f, EVfxCardKind::Spark);
		}
		for (int32 i = 0; i < 4; ++i)
		{
			SpawnCard(WorldPoint + FMath::VRand() * 30.f, FVector(FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(120.f, 220.f)), 1.0f, 2.8f, 1.2f, EVfxCardKind::Smoke);
		}
		TriggerCameraShake(FMath::Clamp(DeltaVMs / 9.f, 0.15f, 0.6f));
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanVfx] impact_debris delta_v_ms=%.2f spawned=%d debris_total=%d"), DeltaVMs, DebrisNum, SpawnedDebrisCount);
	}
}

void UVehicleVfxComponent::SpawnTurboFlame(const FVector& WorldPoint, const FVector& BackwardDir)
{
	AActor* Owner = GetOwner();
	if (!Owner) { return; }
	UStaticMesh* CardMesh = KeMuSanAssets::VfxCard();
	UMaterialInterface* BaseMat = KeMuSanAssets::MatVfxFire();
	if (!CardMesh || !BaseMat) { return; }

	UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(Owner);
	Comp->SetStaticMesh(CardMesh);
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Comp->SetCastShadow(false);
	Comp->SetWorldLocation(WorldPoint);
	Comp->SetWorldScale3D(FVector(FMath::FRandRange(0.28f, 0.44f)));
	Comp->SetTranslucentSortPriority(3);

	UMaterialInstanceDynamic* Mat = UMaterialInstanceDynamic::Create(BaseMat, Owner);
	// 电光蓝紫氮气尾焰
	Mat->SetVectorParameterValue(FName("Color"), FLinearColor(0.28f, 0.62f, 1.0f));
	Mat->SetScalarParameterValue(FName("EmissiveBoost"), 6.5f);
	Mat->SetScalarParameterValue(FName("Opacity"), 0.88f);
	Comp->SetMaterial(0, Mat);
	Comp->RegisterComponent();
	Comp->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);

	FVfxActiveCard Card;
	Card.Comp = Comp;
	Card.Mat = Mat;
	Card.Velocity = BackwardDir.GetSafeNormal() * FMath::FRandRange(220.f, 420.f) + FMath::VRand() * 35.f;
	Card.Age = 0.f;
	Card.Lifetime = 0.14f;
	Card.StartScale = FMath::FRandRange(0.28f, 0.44f);
	Card.EndScale = 0.08f;
	Card.RollDeg = FMath::FRandRange(0.f, 360.f);
	Card.RollSpeedDeg = FMath::FRandRange(-180.f, 180.f);
	Card.Kind = EVfxCardKind::Spark; // 复用 Spark 衰减曲线，保留蓝紫色不覆写为橙红
	ActiveCards.Add(Card);
}

void UVehicleVfxComponent::ClearAllVfx()
{
	for (FVfxActiveCard& C : ActiveCards)
	{
		if (IsValid(C.Comp)) { C.Comp->DestroyComponent(); }
	}
	ActiveCards.Empty();
	for (FVfxActiveDebris& D : ActiveDebris)
	{
		if (IsValid(D.Comp)) { D.Comp->DestroyComponent(); }
	}
	ActiveDebris.Empty();
	if (IsValid(FlashLight)) { FlashLight->DestroyComponent(); FlashLight = nullptr; }
	bBurning = false;
	BurnTimer = 0.f;
	FlashTimer = 0.f;
	AccumulatedImpactDeltaV = 0.f;
}

void UVehicleVfxComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	BurnLightClock += DeltaTime;
	if (FlashLight)
	{
		if (FlashTimer > 0.f)
		{
			FlashTimer -= DeltaTime;
			const float T = FMath::Clamp(FlashTimer / 0.65f, 0.f, 1.f);
			FlashLight->SetIntensity(FlashBaseIntensity * T * T + (bBurning ? 18000.f : 0.f));
			FlashLight->SetVisibility(true);
		}
		else if (bBurning && GetOwner())
		{
			const float Flicker = 1.0f + 0.28f * FMath::Sin(BurnLightClock * 19.f) + 0.18f * FMath::Sin(BurnLightClock * 31.f);
			FlashLight->SetWorldLocation(GetOwner()->GetActorTransform().TransformPosition(LastImpactLocal) + FVector(0.f, 0.f, 95.f));
			FlashLight->SetIntensity(16000.f * Flicker);
			FlashLight->SetVisibility(true);
		}
		else
		{
			FlashLight->SetVisibility(false);
		}
	}

	// 爆炸后持续引擎舱残火与黑烟柱
	if (bBurning && GetOwner())
	{
		BurnTimer -= DeltaTime;
		BurnEmitAccum += DeltaTime;
		if (BurnTimer <= 0.f)
		{
			bBurning = false;
		}
		else if (BurnEmitAccum >= 0.12f)
		{
			BurnEmitAccum = 0.f;
			const FVector FireOrigin = GetOwner()->GetActorTransform().TransformPosition(LastImpactLocal) + FVector(0.f, 0.f, 40.f);
			SpawnCard(FireOrigin + FMath::VRand() * 28.f, FVector(FMath::FRandRange(-35.f, 35.f), FMath::FRandRange(-35.f, 35.f), FMath::FRandRange(150.f, 280.f)), 1.0f, 2.4f, 0.72f, EVfxCardKind::Fire);
			SpawnCard(FireOrigin + FVector(0.f, 0.f, 100.f) + FMath::VRand() * 35.f, FVector(FMath::FRandRange(-45.f, 45.f), FMath::FRandRange(-45.f, 45.f), FMath::FRandRange(220.f, 380.f)), 1.4f, 4.4f, 2.6f, EVfxCardKind::Smoke);
		}
	}

	// 获取当前相机位置用于全广告牌朝向
	FVector CamLoc = FVector::ZeroVector;
	bool bHasCam = false;
	if (UWorld* World = GetWorld())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			FRotator CamRot;
			PC->GetPlayerViewPoint(CamLoc, CamRot);
			bHasCam = true;
		}
	}

	for (int32 i = ActiveCards.Num() - 1; i >= 0; --i)
	{
		FVfxActiveCard& C = ActiveCards[i];
		C.Age += DeltaTime;
		if (!IsValid(C.Comp) || C.Age >= C.Lifetime)
		{
			if (IsValid(C.Comp)) { C.Comp->DestroyComponent(); }
			ActiveCards.RemoveAtSwap(i);
			continue;
		}
		const float T = C.Age / C.Lifetime;
		if (C.Kind == EVfxCardKind::Spark)
		{
			C.Velocity.Z -= 980.f * DeltaTime;
		}
		C.Comp->AddWorldOffset(C.Velocity * DeltaTime);
		C.Velocity *= (1.f - FMath::Clamp(DeltaTime * (C.Kind == EVfxCardKind::Fire ? 2.1f : (C.Kind == EVfxCardKind::Smoke ? 0.9f : 0.4f)), 0.f, 0.5f));
		const float Sc = FMath::Lerp(C.StartScale, C.EndScale, FMath::Sqrt(T));
		C.Comp->SetWorldScale3D(FVector(Sc));

		C.RollDeg += C.RollSpeedDeg * DeltaTime;
		if (bHasCam)
		{
			const FVector Dir = (CamLoc - C.Comp->GetComponentLocation()).GetSafeNormal();
			const FQuat BillboardQ = Dir.Rotation().Quaternion() * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(C.RollDeg));
			C.Comp->SetWorldRotation(BillboardQ);
		}

		if (C.Mat)
		{
			if (C.Kind == EVfxCardKind::Fire)
			{
				FLinearColor Col;
				if (T < 0.30f) { Col = FMath::Lerp(FLinearColor(1.0f, 0.92f, 0.72f), FLinearColor(1.0f, 0.52f, 0.16f), T / 0.30f); }
				else if (T < 0.72f) { Col = FMath::Lerp(FLinearColor(1.0f, 0.52f, 0.16f), FLinearColor(0.85f, 0.22f, 0.06f), (T - 0.30f) / 0.42f); }
				else { Col = FMath::Lerp(FLinearColor(0.85f, 0.22f, 0.06f), FLinearColor(0.24f, 0.06f, 0.03f), (T - 0.72f) / 0.28f); }
				C.Mat->SetVectorParameterValue(FName("Color"), Col);
				C.Mat->SetScalarParameterValue(FName("EmissiveBoost"), FMath::Lerp(4.2f, 0.5f, T));
				C.Mat->SetScalarParameterValue(FName("Opacity"), FMath::Clamp(FMath::Sin(T * PI) * 1.15f, 0.f, 0.92f));
			}
			else if (C.Kind == EVfxCardKind::Smoke)
			{
				const float Alpha = FMath::Clamp(FMath::Sin(T * PI) * 1.35f, 0.f, 0.85f);
				C.Mat->SetScalarParameterValue(FName("Opacity"), Alpha);
			}
			else
			{
				C.Mat->SetScalarParameterValue(FName("EmissiveBoost"), FMath::Lerp(14.0f, 0.0f, T));
			}
		}
	}

	for (int32 i = ActiveDebris.Num() - 1; i >= 0; --i)
	{
		FVfxActiveDebris& D = ActiveDebris[i];
		D.Age += DeltaTime;
		if (!IsValid(D.Comp) || D.Age >= D.Lifetime)
		{
			if (IsValid(D.Comp)) { D.Comp->DestroyComponent(); }
			ActiveDebris.RemoveAtSwap(i);
		}
	}
}
