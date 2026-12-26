// 科目三四/六轮射线悬挂、阿克曼转向与 Pacejka 联合滑移轮胎动力学组件
// 参考致谢：
//   - Bullet3 btRaycastVehicle (zlib License): 轮点射线悬挂、载荷转移与翻滚力臂
//   - KinetiForge Vehicle System (MIT License): 载荷敏感摩擦与联合滑移求解思路
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "VehicleTireModel.h"
#include "VehicleDynamicsComponent.generated.h"

class UBoxComponent;
class UPrimitiveComponent;
class UStaticMeshComponent;

struct FVehicleChassisProfile
{
	int32 AxleCount = 2;
	float AxleX[3] = { 134.f, -124.f, 0.f };
	float HalfTrackCm = 81.f;
	float WheelRadiusCm = 32.5f;
	float WheelbaseM = 2.70f;
	uint8 DriveMode = 0; // 0=FWD 前驱, 1=RWD 后驱, 2=AWD 全轮驱动
	float BaseTireFriction = 1.20f;
	float AntiRollFactor = 0.22f;
	float MassKg = 1400.f;
	FVector RoofHullExtent = FVector(115.f, 85.f, 55.f);
	FVector RoofHullRelLoc = FVector(-20.f, 0.f, 50.f);
	float CenterOfMassZ = -12.f;
};

UCLASS()
class KEMUSANTRAINING_API UVehicleDynamicsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UVehicleDynamicsComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	void SetHeavyTruck();
	// 供玩家车多车型无缝可逆切换（保持 RideHeightCm 恒定，不破坏默认 VW_Jetta）
	void ApplyChassisProfile(const FVehicleChassisProfile& InProfile);
	int32 GetActiveWheelCount() const { return ActiveWheelCount; }
	void SetCollisionActive(bool bActive);
	void SetWeatherGripMultiplier(float InMultiplier);
	float GetWeatherGripMultiplier() const { return WeatherGripMultiplier; }

	// 供玩家车调用：按阿克曼几何与 Pacejka 轮胎模型逐轮施加驱动/制动/侧偏力
	void DriveByWheelTorques(
		float TotalDriveTorqueNm,
		float TotalServiceBrakeTorqueNm,
		float RearHandbrakeTorqueNm,
		float SteerCenterAngleDeg,
		float AeroDragN,
		float DeltaTime,
		bool bAllowDriveControl = true);

	// 供 AI/物理测试夹具调用的合力接口
	void ApplyTireForce(const FVector& ForceKgCmS2);

	// 查询状态
	float LowestColliderZ() const;
	bool IsOverturned() const;
	bool IsSkidding() const;
	float GetWheelTravelRadians() const { return WheelTravelRadians; }
	float GetAverageWheelOmega() const { return AvgWheelOmega; }
	float GetAverageLongSlip() const { return AvgLongSlip; }
	float GetMaxSlipAngleDeg() const { return MaxSlipAngleDeg; }
	void InvalidateWheelCache() { bWheelCacheDirty = true; }

	float RideHeightCm = 85.f;
	float WheelRadiusCm = 32.5f;
	float NormalLoad = 0.f;          // UE 单位 kg·cm/s²
	int32 GroundedWheels = 0;
	FVector ContactCenter = FVector::ZeroVector;
	float TireFriction = 1.20f;
	float BaseTireFriction = 1.20f;
	float WeatherGripMultiplier = 1.0f;
	int32 RoofContacts = 0;

private:
	static constexpr int32 MaxWheels = 6;

	struct FWheelRuntime
	{
		bool bGrounded = false;
		float NormalLoadN = 0.f;     // 牛顿 (N)
		float CompressionCm = 0.f;
		FVector ContactPoint = FVector::ZeroVector;
		FVector ImpactNormal = FVector::UpVector;
		FVector AnchorWorld = FVector::ZeroVector;
		FVector LocalAnchorCm = FVector::ZeroVector;
		bool bIsFront = false;
		float SideSign = 1.f;
		FTireWheelState TireState;
	};

	struct FWheelVisual
	{
		UStaticMeshComponent* Mesh = nullptr;
		FVector Center = FVector::ZeroVector;
		FQuat BaseRotation = FQuat::Identity;
		float Angle = 0.f;
		bool bIsFront = false;
		float SideSign = 1.f;
	};

	UPROPERTY() UBoxComponent* Body = nullptr;
	UPROPERTY() UBoxComponent* RoofHull = nullptr;

	FWheelRuntime Wheels[MaxWheels];
	int32 ActiveWheelCount = 4;
	FTireModelConfig TireConfig;
	bool bHeavy = false;
	bool bUseCustomChassis = false;
	int32 CustomAxleCount = 2;
	float CustomAxleX[3] = { 134.f, -124.f, 0.f };
	float CustomHalfTrackCm = 81.f;
	float CustomWheelbaseM = 2.70f;
	uint8 CustomDriveMode = 0;
	float CustomAntiRollFactor = 0.22f;
	bool bWheelCacheDirty = true;
	float WheelTravelRadians = 0.f;
	float AvgWheelOmega = 0.f;
	float AvgLongSlip = 0.f;
	float MaxSlipAngleDeg = 0.f;
	bool bAnyTireSkidding = false;
	float LastSteerCenterDeg = 0.f;

	TArray<FWheelVisual> WheelVisuals;

	void EnsureRoofHull();
	void CacheWheelVisuals();
	void UpdateWheelVisuals(float DeltaTime);
	float ComputeAckermannAngleDeg(float CenterSteerDeg, float SideSign) const;

	UFUNCTION()
	void OnRoofHit(UPrimitiveComponent* Component, AActor* OtherActor, UPrimitiveComponent* OtherComponent, FVector Impulse, const FHitResult& Hit);
};
