// 车辆碰撞碎裂残片、火星、Niagara 爆裂冲击与软边 SubUV 翻滚烈焰/浓烟特效组件
// 彻底废除低模二十面体球，改用面向相机广告牌软边序列帧粒子 + Niagara 系统 + 动态摇曳火光。
// 严格保护物理契约：所有物理碎片碰撞仅响应 ECC_WorldStatic，对 ECC_Vehicle / ECC_Pawn 设为 Ignore，
// 绝不干扰既有车辆碰撞测试位移/速度/接触断言。
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "VehicleVfxComponent.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UMaterialInstanceDynamic;

UENUM()
enum class EVfxCardKind : uint8
{
	Fire,
	Smoke,
	Spark
};

USTRUCT()
struct FVfxActiveCard
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Comp = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> Mat = nullptr;

	FVector Velocity = FVector::ZeroVector;
	float Age = 0.f;
	float Lifetime = 1.f;
	float StartScale = 1.f;
	float EndScale = 3.f;
	float RollDeg = 0.f;
	float RollSpeedDeg = 0.f;
	float SubFrameStart = 0.f;
	float SubFrameSpeed = 16.f;
	EVfxCardKind Kind = EVfxCardKind::Fire;
};

USTRUCT()
struct FVfxActiveDebris
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Comp = nullptr;

	float Age = 0.f;
	float Lifetime = 6.f;
};

UCLASS()
class KEMUSANTRAINING_API UVehicleVfxComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UVehicleVfxComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void TriggerImpactVfx(const FVector& WorldPoint, const FVector& WorldNormal, float DeltaVMs, const FLinearColor& PaintColor, bool bForceExplosion = false);
	void SpawnTurboFlame(const FVector& WorldPoint, const FVector& BackwardDir);
	void ClearAllVfx();

	int32 GetExplosionCount() const { return ExplosionCount; }
	int32 GetSpawnedDebrisCount() const { return SpawnedDebrisCount; }
	bool IsBurning() const { return bBurning; }

private:
	UPROPERTY()
	TArray<FVfxActiveCard> ActiveCards;

	UPROPERTY()
	TArray<FVfxActiveDebris> ActiveDebris;

	UPROPERTY()
	UPointLightComponent* FlashLight = nullptr;

	float FlashTimer = 0.f;
	float FlashBaseIntensity = 95000.f;
	float BurnLightClock = 0.f;
	bool bBurning = false;
	float BurnTimer = 0.f;
	float BurnEmitAccum = 0.f;
	float LastVfxTime = -100.f;
	float AccumulatedImpactDeltaV = 0.f;
	FVector LastImpactLocal = FVector(120.f, 0.f, 65.f);

	int32 ExplosionCount = 0;
	int32 SpawnedDebrisCount = 0;

	void SpawnDebrisBatch(const FVector& WorldPoint, const FVector& WorldNormal, int32 Count, float SpeedScale, const FLinearColor& PaintColor);
	void SpawnCard(const FVector& WorldPoint, const FVector& Velocity, float StartScale, float EndScale, float Lifetime, EVfxCardKind Kind);
	void TriggerCameraShake(float Intensity);
};
