// 科目三车辆物理配置与通用驱动接口（Chaos 6-DOF 刚体底盘 + 射线悬挂 + 联合滑移轮胎）
// 参考致谢：Bullet3 btRaycastVehicle (zlib License) 与 KinetiForge (MIT License)
#pragma once

#include "CoreMinimal.h"

class UBoxComponent;

namespace VehiclePhysics
{
	void ApplyContactMaterial(UBoxComponent* Body);
	void Configure(UBoxComponent* Body, const FVector& HalfExtentCm, float MassKg);

	// 供 AI 车辆及物理夹具调用的通用力/力矩驱动接口（通过底盘接地轮施加受限于摩擦椭圆的合力）
	void Drive(UBoxComponent* Body, float AccelerationMs2, float DesiredYawRateRad, float Dt, bool bGrip = true, float SideAccelerationMs2 = 0.f);
}
