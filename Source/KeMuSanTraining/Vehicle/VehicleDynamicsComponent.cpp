#include "VehicleDynamicsComponent.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"

#include "KeMuSanPawn.h"
#include "VehiclePhysicsCore.h"

UVehicleDynamicsComponent::UVehicleDynamicsComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UVehicleDynamicsComponent::BeginPlay()
{
	Super::BeginPlay();
	Body = Cast<UBoxComponent>(GetOwner()->GetRootComponent());
	if (!Body)
	{
		return;
	}

	VehiclePhysics::ApplyContactMaterial(Body);

	// 外部生成/复位位置为路面高度；动态刚体根组件提升到车身中心高度，子组件同步补偿以保持世界高度不变
	for (USceneComponent* Child : Body->GetAttachChildren())
	{
		Child->SetRelativeLocation(Child->GetRelativeLocation() - FVector(0.f, 0.f, RideHeightCm));
	}
	GetOwner()->AddActorWorldOffset(FVector(0.f, 0.f, RideHeightCm), false, nullptr, ETeleportType::TeleportPhysics);
	Body->SetCenterOfMass(FVector(0.f, 0.f, -12.f));

	BaseTireFriction = TireFriction;
	TireConfig.PeakFriction = TireFriction * WeatherGripMultiplier;
	TireConfig.WheelRadiusM = WheelRadiusCm * 0.01f;
	TireConfig.NominalLoadN = (Body->GetMass() / 4.f) * 9.8f;
}

void UVehicleDynamicsComponent::SetWeatherGripMultiplier(float InMultiplier)
{
	WeatherGripMultiplier = FMath::Clamp(InMultiplier, 0.25f, 1.5f);
	TireFriction = BaseTireFriction * WeatherGripMultiplier;
	TireConfig.PeakFriction = TireFriction;
}

void UVehicleDynamicsComponent::SetHeavyTruck()
{
	if (RoofHull)
	{
		RoofHull->UnWeldFromParent();
		RoofHull->DestroyComponent();
		RoofHull = nullptr;
	}
	bHeavy = true;
	bUseCustomChassis = false;
	RideHeightCm = 150.f;
	WheelRadiusCm = 44.f;
	BaseTireFriction = 0.95f;
	TireFriction = BaseTireFriction * WeatherGripMultiplier;
	ActiveWheelCount = 6;
	TireConfig.PeakFriction = TireFriction;
	TireConfig.WheelRadiusM = WheelRadiusCm * 0.01f;
	TireConfig.NominalLoadN = 14000.f / 6.f * 9.8f;
	WheelVisuals.Empty();
	bWheelCacheDirty = true;

	if (Body)
	{
		Body->SetCenterOfMass(FVector(0.f, 0.f, 30.f));
	}
}

void UVehicleDynamicsComponent::ApplyChassisProfile(const FVehicleChassisProfile& InProfile)
{
	// 保持 RideHeightCm 恒定，确保 C照/B2重卡/A1大客/军照 任意双向切换零跳车、零穿地
	bUseCustomChassis = true;
	bHeavy = (InProfile.AxleCount >= 3);
	CustomAxleCount = FMath::Clamp(InProfile.AxleCount, 2, 3);
	for (int32 i = 0; i < 3; ++i)
	{
		CustomAxleX[i] = InProfile.AxleX[i];
	}
	CustomHalfTrackCm = FMath::Max(50.f, InProfile.HalfTrackCm);
	CustomWheelbaseM = FMath::Max(1.8f, InProfile.WheelbaseM);
	CustomDriveMode = InProfile.DriveMode;
	CustomAntiRollFactor = FMath::Clamp(InProfile.AntiRollFactor, 0.f, 0.6f);
	WheelRadiusCm = FMath::Max(20.f, InProfile.WheelRadiusCm);
	BaseTireFriction = FMath::Max(0.4f, InProfile.BaseTireFriction);
	TireFriction = BaseTireFriction * WeatherGripMultiplier;
	ActiveWheelCount = CustomAxleCount * 2;
	TireConfig.PeakFriction = TireFriction;
	TireConfig.WheelRadiusM = WheelRadiusCm * 0.01f;
	TireConfig.NominalLoadN = (FMath::Max(500.f, InProfile.MassKg) / static_cast<float>(ActiveWheelCount)) * 9.8f;

	for (int32 i = 0; i < MaxWheels; ++i)
	{
		Wheels[i].bGrounded = false;
		Wheels[i].NormalLoadN = 0.f;
		Wheels[i].CompressionCm = 0.f;
	}

	if (Body && Body->IsSimulatingPhysics())
	{
		if (RoofHull)
		{
			RoofHull->UnWeldFromParent();
			RoofHull->DestroyComponent();
			RoofHull = nullptr;
		}
		const float SafeMass = FMath::Max(500.f, InProfile.MassKg);
		Body->SetMassOverrideInKg(NAME_None, SafeMass * 0.88f, true);

		RoofHull = NewObject<UBoxComponent>(GetOwner());
		RoofHull->SetupAttachment(Body);
		RoofHull->SetBoxExtent(InProfile.RoofHullExtent);
		RoofHull->SetRelativeLocation(InProfile.RoofHullRelLoc);
		RoofHull->SetCollisionObjectType(ECC_Vehicle);
		RoofHull->SetCollisionResponseToAllChannels(ECR_Ignore);
		RoofHull->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Block);
		RoofHull->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		RoofHull->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		RoofHull->SetNotifyRigidBodyCollision(true);
		RoofHull->OnComponentHit.AddDynamic(this, &UVehicleDynamicsComponent::OnRoofHit);
		RoofHull->BodyInstance.bAutoWeld = true;
		RoofHull->SetMassOverrideInKg(NAME_None, SafeMass * 0.12f, true);
		RoofHull->SetPhysMaterialOverride(Body->BodyInstance.GetSimplePhysicalMaterial());
		RoofHull->RegisterComponent();
		RoofHull->WeldTo(Body);
		Body->SetCenterOfMass(FVector(0.f, 0.f, InProfile.CenterOfMassZ));
	}

	WheelVisuals.Empty();
	bWheelCacheDirty = true;
}

bool UVehicleDynamicsComponent::IsOverturned() const
{
	return Body && Body->GetUpVector().Z < 0.35f;
}

bool UVehicleDynamicsComponent::IsSkidding() const
{
	if (!Body || GroundedWheels <= 0 || IsOverturned())
	{
		return false;
	}
	const float SpeedCmS = Body->GetPhysicsLinearVelocity().Size();
	const float LatSpeedCmS = FMath::Abs(FVector::DotProduct(Body->GetPhysicsLinearVelocity(), Body->GetRightVector()));
	return (SpeedCmS > 350.f && LatSpeedCmS > 200.f) || bAnyTireSkidding;
}

float UVehicleDynamicsComponent::ComputeAckermannAngleDeg(float CenterSteerDeg, float SideSign) const
{
	// 阿克曼几何：内侧前轮转角大于外侧前轮转角，减小转弯轮胎拖滑
	if (FMath::Abs(CenterSteerDeg) < 0.25f)
	{
		return 0.f;
	}
	const float WheelbaseM = bUseCustomChassis ? CustomWheelbaseM : (bHeavy ? 5.0f : 2.70f);
	const float TrackWidthM = bUseCustomChassis ? (CustomHalfTrackCm * 0.02f) : (bHeavy ? 2.36f : 1.68f);
	const float TurnRad = WheelbaseM / FMath::Tan(FMath::DegreesToRadians(CenterSteerDeg));
	const float WheelOffset = SideSign * TrackWidthM * 0.5f;
	const float AngleRad = FMath::Atan(WheelbaseM / (TurnRad - WheelOffset));
	return FMath::Clamp(FMath::RadiansToDegrees(AngleRad), -38.f, 38.f);
}

void UVehicleDynamicsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	EnsureRoofHull();
	if (bWheelCacheDirty)
	{
		CacheWheelVisuals();
	}
	UpdateWheelVisuals(DeltaTime);

	NormalLoad = 0.f;
	GroundedWheels = 0;
	ContactCenter = FVector::ZeroVector;
	bAnyTireSkidding = false;

	if (!Body || !Body->IsSimulatingPhysics() || Body->GetUpVector().Z < 0.10f)
	{
		for (int32 i = 0; i < MaxWheels; ++i)
		{
			Wheels[i].bGrounded = false;
			Wheels[i].NormalLoadN = 0.f;
			Wheels[i].CompressionCm = 0.f;
		}
		return;
	}

	const int32 Axles = bUseCustomChassis ? CustomAxleCount : (bHeavy ? 3 : 2);
	ActiveWheelCount = Axles * 2;
	const float HalfTrack = bUseCustomChassis ? CustomHalfTrackCm : (bHeavy ? 118.f : 84.f);
	const float AxleX[] = {
		bUseCustomChassis ? CustomAxleX[0] : (bHeavy ? 320.f : 135.f),
		bUseCustomChassis ? CustomAxleX[1] : (bHeavy ? -180.f : -135.f),
		bUseCustomChassis ? CustomAxleX[2] : -325.f
	};
	const float WheelMass = Body->GetMass() / static_cast<float>(ActiveWheelCount);
	const float Omega = 6.6f;
	const float Spring = WheelMass * Omega * Omega;
	const float Damping = 2.f * WheelMass * Omega * 0.82f;
	const float Rest = RideHeightCm - WheelRadiusCm + 980.f / (Omega * Omega);

	FCollisionQueryParams Query(SCENE_QUERY_STAT(VehicleSuspension), false, GetOwner());
	const FTransform BodyXf = Body->GetComponentTransform();
	const FVector UpVec = Body->GetUpVector();

	float LeftComp[3] = { 0.f, 0.f, 0.f };
	float RightComp[3] = { 0.f, 0.f, 0.f };

	int32 WheelIdx = 0;
	for (int32 Axle = 0; Axle < Axles; ++Axle)
	{
		for (float Side : { -1.f, 1.f })
		{
			FWheelRuntime& W = Wheels[WheelIdx++];
			W.bGrounded = false;
			W.NormalLoadN = 0.f;
			W.CompressionCm = 0.f;
			W.LocalAnchorCm = FVector(AxleX[Axle], Side * HalfTrack, 0.f);
			W.bIsFront = (Axle == 0);
			W.SideSign = Side;

			const FVector Anchor = BodyXf.TransformPosition(W.LocalAnchorCm);
			W.AnchorWorld = Anchor;

			FHitResult Hit;
			if (!GetWorld()->LineTraceSingleByChannel(Hit, Anchor, Anchor - UpVec * (Rest + WheelRadiusCm + 35.f), ECC_WorldStatic, Query))
			{
				continue;
			}
			const float Compression = Rest - (Hit.Distance - WheelRadiusCm);
			if (Compression <= 0.f)
			{
				continue;
			}

			W.CompressionCm = Compression;
			W.bGrounded = true;
			W.ContactPoint = Hit.ImpactPoint;
			W.ImpactNormal = Hit.ImpactNormal;
			if (Side < 0.f) { LeftComp[Axle] = Compression; }
			else { RightComp[Axle] = Compression; }
		}
	}

	// 防倾杆（Anti-Roll Bar）：重卡保持较低刚度以真实展现高重心急转翻覆特性，轿车/大客适度抑制多余侧倾
	const float AntiRollStiffness = bUseCustomChassis
		? (WheelMass * Omega * Omega * CustomAntiRollFactor)
		: (bHeavy ? 0.f : (WheelMass * Omega * Omega * 0.22f));

	WheelIdx = 0;
	for (int32 Axle = 0; Axle < Axles; ++Axle)
	{
		const float RollDiffCm = LeftComp[Axle] - RightComp[Axle];
		for (float Side : { -1.f, 1.f })
		{
			FWheelRuntime& W = Wheels[WheelIdx++];
			if (!W.bGrounded)
			{
				continue;
			}
			const float VerticalSpeed = FVector::DotProduct(Body->GetPhysicsLinearVelocityAtPoint(W.AnchorWorld), W.ImpactNormal);
			const float ArbForce = (Side < 0.f ? RollDiffCm : -RollDiffCm) * AntiRollStiffness;
			const float ForceKgCmS2 = FMath::Clamp(Spring * W.CompressionCm - Damping * VerticalSpeed + ArbForce, 0.f, WheelMass * 980.f * 3.f);

			// UE 力单位 kg·cm/s²（= 0.01 N）
			Body->AddForceAtLocation(W.ImpactNormal * ForceKgCmS2, W.AnchorWorld);
			W.NormalLoadN = ForceKgCmS2 * 0.01f;
			NormalLoad += ForceKgCmS2;
			ContactCenter += W.ContactPoint;
			++GroundedWheels;

			// 更新车轮与轮毂视觉高度以贴合真实悬挂行程
			const float WheelZ = BodyXf.InverseTransformPosition(W.ContactPoint + UpVec * WheelRadiusCm).Z;
			for (FWheelVisual& Vis : WheelVisuals)
			{
				if (!Vis.Mesh) { continue; }
				FVector Local = Vis.Mesh->GetRelativeLocation();
				if (FMath::Abs(Local.X - AxleX[Axle]) < 10.f && Local.Y * Side > 55.f)
				{
					Local.Z = FMath::Clamp(WheelZ, -RideHeightCm + WheelRadiusCm - 25.f, -RideHeightCm + WheelRadiusCm + 35.f);
					Vis.Mesh->SetRelativeLocation(Local);
				}
			}
		}
	}

	if (GroundedWheels > 0)
	{
		ContactCenter /= static_cast<float>(GroundedWheels);
	}

	// 未被主驱动控制器覆盖的车辆（如静止/滑行中的 AI 车）保留基础滚动阻力
	if (GroundedWheels > 0 && !IsOverturned())
	{
		const FVector Vel = Body->GetPhysicsLinearVelocity();
		ApplyTireForce(-Body->GetForwardVector() * FVector::DotProduct(Vel, Body->GetForwardVector()) * Body->GetMass() * 0.015f);
	}
}

void UVehicleDynamicsComponent::DriveByWheelTorques(
	float TotalDriveTorqueNm,
	float TotalServiceBrakeTorqueNm,
	float RearHandbrakeTorqueNm,
	float SteerCenterAngleDeg,
	float AeroDragN,
	float DeltaTime,
	bool bAllowDriveControl)
{
	if (!Body || !Body->IsSimulatingPhysics() || GroundedWheels <= 0 || IsOverturned() || DeltaTime <= 0.f)
	{
		return;
	}

	LastSteerCenterDeg = SteerCenterAngleDeg;
	TireConfig.PeakFriction = TireFriction;
	TireConfig.WheelRadiusM = WheelRadiusCm * 0.01f;
	TireConfig.NominalLoadN = (Body->GetMass() / static_cast<float>(ActiveWheelCount)) * 9.8f;

	const FVector BodyFwd = Body->GetForwardVector();
	const FVector BodyRight = Body->GetRightVector();
	const FVector BodyUp = Body->GetUpVector();
	const FVector BodyVelMs = Body->GetPhysicsLinearVelocity() * 0.01f;
	const float LongSpeedMs = FVector::DotProduct(BodyVelMs, BodyFwd);

	// 空气阻力作用于车身重心
	if (FMath::Abs(LongSpeedMs) > 0.05f && AeroDragN > 0.f)
	{
		Body->AddForce(-BodyFwd * (FMath::Sign(LongSpeedMs) * AeroDragN * 100.f));
	}

	if (!bAllowDriveControl)
	{
		return;
	}

	// 按车型驱动模式分配驱动/制动/手刹力矩（兼容 FWD / RWD / AWD 与 4/6 轮）
	const int32 RearWheelCount = FMath::Max(2, ActiveWheelCount - 2);
	const float FrontDriveShare = bUseCustomChassis
		? ((CustomDriveMode == 0) ? (TotalDriveTorqueNm * 0.5f) : ((CustomDriveMode == 2) ? (TotalDriveTorqueNm / static_cast<float>(ActiveWheelCount)) : 0.f))
		: (TotalDriveTorqueNm * 0.5f);
	const float RearDriveShare = bUseCustomChassis
		? ((CustomDriveMode == 1) ? (TotalDriveTorqueNm / static_cast<float>(RearWheelCount)) : ((CustomDriveMode == 2) ? (TotalDriveTorqueNm / static_cast<float>(ActiveWheelCount)) : 0.f))
		: 0.f;
	const float FrontBrakeShare = bUseCustomChassis
		? (TotalServiceBrakeTorqueNm * 0.20f) // 前2轮合计40%
		: (TotalServiceBrakeTorqueNm * 0.30f); // 默认轿车原参数 30%/轮
	const float RearBrakeShare = bUseCustomChassis
		? ((TotalServiceBrakeTorqueNm * 0.60f + RearHandbrakeTorqueNm) / static_cast<float>(RearWheelCount))
		: (TotalServiceBrakeTorqueNm * 0.20f + RearHandbrakeTorqueNm * 0.5f);

	float OmegaSum = 0.f;
	float SlipSum = 0.f;
	float MaxSlipDeg = 0.f;
	int32 Count = 0;

	for (int32 i = 0; i < ActiveWheelCount; ++i)
	{
		FWheelRuntime& W = Wheels[i];
		const float WheelSteerDeg = W.bIsFront ? ComputeAckermannAngleDeg(SteerCenterAngleDeg, W.SideSign) : 0.f;
		const FQuat SteerQuat(BodyUp, FMath::DegreesToRadians(WheelSteerDeg));
		const FVector WheelFwd = SteerQuat.RotateVector(BodyFwd).GetSafeNormal();
		const FVector WheelRight = SteerQuat.RotateVector(BodyRight).GetSafeNormal();

		const FVector PointVelMs = W.bGrounded
			? Body->GetPhysicsLinearVelocityAtPoint(W.ContactPoint) * 0.01f
			: BodyVelMs;
		const float LocalVx = FVector::DotProduct(PointVelMs, WheelFwd);
		const float LocalVy = FVector::DotProduct(PointVelMs, WheelRight);

		const float WheelDriveNm = W.bIsFront ? FrontDriveShare : RearDriveShare;
		const float WheelBrakeNm = W.bIsFront ? FrontBrakeShare : RearBrakeShare;

		const FTireStepOutput Out = FVehicleTireSolver::SolveWheel(
			TireConfig, W.TireState, W.NormalLoadN, LocalVx, LocalVy, WheelDriveNm, WheelBrakeNm, DeltaTime);

		if (W.bGrounded)
		{
			// 轮胎力按牛顿转 kg·cm/s² (×100) 施加于各轮真实地面接触点，自然产生俯仰/侧倾载荷转移
			const FVector ForceKgCmS2 = (WheelFwd * Out.LongitudinalForceN + WheelRight * Out.LateralForceN) * 100.f;
			Body->AddForceAtLocation(ForceKgCmS2, W.ContactPoint);

			// 若侧向速度极低，添加轻量转向横摆阻尼，避免键盘转向回正后车头轻微摆尾
			OmegaSum += W.TireState.AngularVelocity;
			SlipSum += FMath::Abs(Out.LongitudinalSlip);
			MaxSlipDeg = FMath::Max(MaxSlipDeg, FMath::Abs(Out.SlipAngleDeg));
			bAnyTireSkidding |= Out.bIsSkidding;
			++Count;
		}
	}

	if (Count > 0)
	{
		AvgWheelOmega = OmegaSum / static_cast<float>(Count);
		AvgLongSlip = SlipSum / static_cast<float>(Count);
		MaxSlipAngleDeg = MaxSlipDeg;

		// 低速精准转向辅助阻尼：在极低速（< 18km/h）消除阿克曼转向微抖，中高速交由 Pacejka 轮胎力自然决定
		const float AbsSpeedMs = FMath::Abs(LongSpeedMs);
		if (AbsSpeedMs > 0.15f)
		{
			const float WheelbaseM = bUseCustomChassis ? CustomWheelbaseM : (bHeavy ? 5.0f : 2.70f);
			const float IdealYawRate = (LongSpeedMs / WheelbaseM) * FMath::Tan(FMath::DegreesToRadians(SteerCenterAngleDeg));
			const float CurYawRate = FVector::DotProduct(Body->GetPhysicsAngularVelocityInRadians(), BodyUp);
			const float LowSpeedAssistWeight = FMath::Clamp(1.f - AbsSpeedMs / 10.f, 0.2f, 0.85f);
			const float YawAccel = FMath::Clamp((IdealYawRate - CurYawRate) * 3.2f * LowSpeedAssistWeight, -2.5f, 2.5f);
			Body->AddTorqueInRadians(BodyUp * YawAccel, NAME_None, true);
		}
	}
}

void UVehicleDynamicsComponent::CacheWheelVisuals()
{
	bWheelCacheDirty = false;
	WheelVisuals.Empty();
	if (!Body)
	{
		return;
	}

	for (USceneComponent* Child : Body->GetAttachChildren())
	{
		UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Child);
		if (!Mesh || !Mesh->IsVisible() || !Mesh->GetStaticMesh())
		{
			continue;
		}

		// 优先使用显式标签 WheelVisual 识别车轮，向下兼容旧 Cylinder 轮体命名
		const bool bTaggedWheel = Mesh->ComponentHasTag(TEXT("WheelVisual"));
		const bool bLegacyCyl = (Mesh->GetStaticMesh()->GetName() == TEXT("Cylinder")) &&
			(Mesh->GetName().StartsWith(TEXT("Wheel")) || Mesh->GetName().StartsWith(TEXT("Rim")));
		const FVector Center = Mesh->GetRelativeLocation();
		if ((!bTaggedWheel && !bLegacyCyl) || FMath::Abs(Center.Y) < 55.f)
		{
			continue;
		}

		FWheelVisual Wheel;
		Wheel.Mesh = Mesh;
		Wheel.Center = Center;
		Wheel.BaseRotation = Mesh->GetRelativeRotation().Quaternion();
		Wheel.bIsFront = (Center.X > 0.f);
		Wheel.SideSign = (Center.Y >= 0.f) ? 1.f : -1.f;
		WheelVisuals.Add(Wheel);

		// 仅对旧版纯圆柱轮毂添加辐条条纹，精雕 3D 轮毂本身已具备立体五辐
		if (bLegacyCyl && Mesh->GetName().StartsWith(TEXT("Rim")))
		{
			UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
			UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
			if (Cube && Parent)
			{
				UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Parent, GetOwner());
				Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.12f, 0.14f, 0.16f));
				for (int32 i = 0; i < 3; ++i)
				{
					UStaticMeshComponent* Spoke = NewObject<UStaticMeshComponent>(GetOwner());
					Spoke->SetupAttachment(Mesh);
					Spoke->SetStaticMesh(Cube);
					Spoke->SetMaterial(0, Material);
					Spoke->SetRelativeLocation(FVector(0.f, 0.f, Center.Y < 0.f ? 60.f : -60.f));
					Spoke->SetRelativeRotation(FRotator(0.f, i * 60.f, 0.f));
					Spoke->SetRelativeScale3D(FVector(0.90f, 0.065f, 0.35f));
					Spoke->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					Spoke->RegisterComponent();
				}
			}
		}
	}
}

void UVehicleDynamicsComponent::UpdateWheelVisuals(float DeltaTime)
{
	if (!Body || !Body->IsSimulatingPhysics())
	{
		return;
	}

	float CenterSteerDeg = LastSteerCenterDeg;
	if (AKeMuSanPawn* Player = Cast<AKeMuSanPawn>(GetOwner()))
	{
		CenterSteerDeg = Player->GetSteeringAngleDeg();
	}
	else
	{
		const float Speed = FVector::DotProduct(Body->GetPhysicsLinearVelocity(), Body->GetForwardVector());
		if (FMath::Abs(Speed) > 100.f)
		{
			CenterSteerDeg = FMath::Clamp(
				FMath::RadiansToDegrees(FMath::Atan(Body->GetPhysicsAngularVelocityInRadians().Z * (bHeavy ? 570.f : 270.f) / Speed)),
				-32.f, 32.f);
		}
	}

	const float Travel = FVector::DotProduct(Body->GetPhysicsLinearVelocity(), Body->GetForwardVector()) / FMath::Max(10.f, WheelRadiusCm) * DeltaTime;
	WheelTravelRadians += FMath::Abs(Travel);

	const FTransform BodyXf = Body->GetComponentTransform();
	for (FWheelVisual& Wheel : WheelVisuals)
	{
		if (!Wheel.Mesh) { continue; }
		const FVector Point = BodyXf.TransformPosition(Wheel.Center);
		const float Speed = FVector::DotProduct(Body->GetPhysicsLinearVelocityAtPoint(Point), Body->GetForwardVector());
		Wheel.Angle = FMath::Fmod(Wheel.Angle + Speed / FMath::Max(10.f, WheelRadiusCm) * DeltaTime, 2.f * PI);
		const float SteerAngle = Wheel.bIsFront ? ComputeAckermannAngleDeg(CenterSteerDeg, Wheel.SideSign) : 0.f;
		// 注意：UE 静态网格导入的车轮若绕 Z 轴转向、绕 Y 轴滚动，则用 BaseRotation 叠加
		Wheel.Mesh->SetRelativeRotation(
			FQuat(FVector::UpVector, FMath::DegreesToRadians(SteerAngle)) *
			FQuat(FVector::RightVector, Wheel.Angle) *
			Wheel.BaseRotation);
	}
}

void UVehicleDynamicsComponent::ApplyTireForce(const FVector& ForceKgCmS2)
{
	if (!Body || GroundedWheels <= 0 || IsOverturned())
	{
		return;
	}
	Body->AddForceAtLocation(ForceKgCmS2.GetClampedToMaxSize(NormalLoad * TireFriction), ContactCenter);
}

void UVehicleDynamicsComponent::EnsureRoofHull()
{
	if (RoofHull || !Body || !Body->IsSimulatingPhysics())
	{
		return;
	}
	const float TotalMass = Body->GetMass();
	Body->SetMassOverrideInKg(NAME_None, TotalMass * 0.88f, true);

	RoofHull = NewObject<UBoxComponent>(GetOwner());
	RoofHull->SetupAttachment(Body);
	RoofHull->SetBoxExtent(bHeavy ? FVector(315.f, 122.f, 105.f) : FVector(115.f, 85.f, 55.f));
	RoofHull->SetRelativeLocation(bHeavy ? FVector(-115.f, 0.f, 35.f) : FVector(-20.f, 0.f, 50.f));
	RoofHull->SetCollisionObjectType(ECC_Vehicle);
	RoofHull->SetCollisionResponseToAllChannels(ECR_Ignore);
	RoofHull->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Block);
	RoofHull->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	RoofHull->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	RoofHull->SetNotifyRigidBodyCollision(true);
	RoofHull->OnComponentHit.AddDynamic(this, &UVehicleDynamicsComponent::OnRoofHit);
	RoofHull->BodyInstance.bAutoWeld = true;
	RoofHull->SetMassOverrideInKg(NAME_None, TotalMass * 0.12f, true);
	RoofHull->SetPhysMaterialOverride(Body->BodyInstance.GetSimplePhysicalMaterial());
	RoofHull->RegisterComponent();
	RoofHull->WeldTo(Body);

	Body->SetCenterOfMass(FVector::ZeroVector);
	const FVector GeometricCenter = Body->GetComponentTransform().InverseTransformPosition(Body->GetCenterOfMass());
	Body->SetCenterOfMass(((bHeavy ? FVector(0.f, 0.f, 30.f) : FVector(0.f, 0.f, -12.f)) - GeometricCenter) / 0.88f);
}

void UVehicleDynamicsComponent::SetCollisionActive(bool bActive)
{
	if (RoofHull)
	{
		RoofHull->SetCollisionEnabled(bActive ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	}
}

void UVehicleDynamicsComponent::OnRoofHit(UPrimitiveComponent*, AActor* Other, UPrimitiveComponent* OtherComponent, FVector Impulse, const FHitResult& Hit)
{
	++RoofContacts;
	if (Body)
	{
		Body->OnComponentHit.Broadcast(Body, Other, OtherComponent, Impulse, Hit);
	}
}

float UVehicleDynamicsComponent::LowestColliderZ() const
{
	float Lowest = FLT_MAX;
	for (UBoxComponent* Hull : { Body, RoofHull })
	{
		if (!Hull) { continue; }
		const FVector E = Hull->GetUnscaledBoxExtent();
		const FTransform Xf = Hull->GetComponentTransform();
		for (float X : { -1.f, 1.f })
		{
			for (float Y : { -1.f, 1.f })
			{
				for (float Z : { -1.f, 1.f })
				{
					Lowest = FMath::Min(Lowest, static_cast<float>(Xf.TransformPosition(FVector(E.X * X, E.Y * Y, E.Z * Z)).Z));
				}
			}
		}
	}
	return Lowest;
}
