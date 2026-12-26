#include "VehiclePhysicsCore.h"

#include "Components/BoxComponent.h"
#include "GameFramework/Actor.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "VehicleDynamicsComponent.h"

void VehiclePhysics::Configure(UBoxComponent* Body, const FVector& HalfExtentCm, float MassKg)
{
	Body->SetBoxExtent(HalfExtentCm);
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetCollisionObjectType(ECC_Vehicle);
	Body->SetCollisionResponseToAllChannels(ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Block);
	Body->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Body->SetEnableGravity(true);
	Body->BodyInstance.bLockZTranslation = false;
	Body->BodyInstance.bLockXRotation = false;
	Body->BodyInstance.bLockYRotation = false;
	Body->BodyInstance.bUseCCD = true;
	Body->SetConstraintMode(EDOFMode::SixDOF);
	Body->SetLinearDamping(0.08f);
	Body->SetAngularDamping(0.50f);
	Body->SetNotifyRigidBodyCollision(true);

	if (Body->IsRegistered())
	{
		ApplyContactMaterial(Body);
		Body->SetMassOverrideInKg(NAME_None, MassKg, true);
	}
	else
	{
		Body->BodyInstance.SetMassOverride(MassKg, true);
	}
}

void VehiclePhysics::ApplyContactMaterial(UBoxComponent* Body)
{
	// 原生 CDO 构造函数阶段物理材质子系统尚未就绪，因此在 Register/BeginPlay 后设置
	if (!Body || !Body->IsRegistered())
	{
		return;
	}
	UPhysicalMaterial* Material = NewObject<UPhysicalMaterial>(Body);
	Material->Friction = 0.50f;
	Material->Restitution = 0.08f;
	Body->SetPhysMaterialOverride(Material);
}

void VehiclePhysics::Drive(UBoxComponent* Body, float AccelerationMs2, float DesiredYawRateRad, float Dt, bool bGrip, float SideAccelerationMs2)
{
	if (!Body || !Body->IsSimulatingPhysics() || Dt <= 0.f)
	{
		return;
	}

	UVehicleDynamicsComponent* Wheels = Body->GetOwner() ? Body->GetOwner()->FindComponentByClass<UVehicleDynamicsComponent>() : nullptr;
	if (!Wheels || Wheels->GroundedWheels <= 0 || Wheels->IsOverturned())
	{
		return;
	}

	const FVector Forward = Body->GetForwardVector();
	const FVector Right = Body->GetRightVector();
	const FVector Velocity = Body->GetPhysicsLinearVelocity();

	// UE 世界力单位为 kg·cm/s²
	FVector AccelerationCmS2 = Forward * (FMath::Clamp(AccelerationMs2, -12.f, 4.f) * 100.f);
	if (bGrip)
	{
		AccelerationCmS2 += Right * (FMath::Clamp(SideAccelerationMs2, -1.5f, 1.5f) * 100.f - FVector::DotProduct(Velocity, Right) * 7.f);
	}

	Wheels->ApplyTireForce(AccelerationCmS2 * Body->GetMass());
	if (bGrip)
	{
		const float Omega = FVector::DotProduct(Body->GetPhysicsAngularVelocityInRadians(), Body->GetUpVector());
		const float AngularAccel = FMath::Clamp((DesiredYawRateRad - Omega) * 3.f, -2.5f, 2.5f);
		Body->AddTorqueInRadians(Body->GetUpVector() * AngularAccel, NAME_None, true);
	}
}
