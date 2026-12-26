// 科目三 Pacejka 魔术公式联合滑移轮胎模型
//
// 算法设计参考与致谢：
//   1. KinetiForge Vehicle System (MIT License) - 载荷敏感抓地力与滑移限幅思路
//      https://github.com/myoozy/KinetiForge-Vehicle-System
//   2. Pacejka '96 Magic Formula 经典经验公式：
//      F(s) = D * sin(C * atan(B*s - E*(B*s - atan(B*s))))
//
// 提供低速正则化与联合滑移摩擦椭圆钳制，消除静止抖动，真实展现加速/刹车俯仰与高速侧倾侧滑。
#pragma once

#include "CoreMinimal.h"

struct FTireModelConfig
{
	// 纵向 Pacejka 参数（干燥城市沥青路面）
	float LongB = 9.5f;
	float LongC = 1.65f;
	float LongE = 0.60f;

	// 横向 Pacejka 参数
	float LatB = 8.2f;
	float LatC = 1.45f;
	float LatE = 0.45f;

	// 摩擦与载荷敏感性
	float PeakFriction = 1.15f;
	float NominalLoadN = 3500.f;      // 单轮标称静载荷（轿车约 3430N）
	float LoadSensitivity = 0.08f;    // 载荷升高时摩擦系数略微下降

	// 车轮转动参数
	float WheelRadiusM = 0.325f;
	float WheelInertia = 1.1f;        // kg·m^2
	float RollingResistCoeff = 0.015f;

	// 低速正则化与松弛
	float LowSpeedRefMs = 1.2f;
	float ForceRelaxationRate = 18.f;
};

struct FTireWheelState
{
	float AngularVelocity = 0.f;      // rad/s
	float LongitudinalSlip = 0.f;     // -1..1
	float SlipAngleRad = 0.f;         // rad
	float LastLongForceN = 0.f;
	float LastLatForceN = 0.f;
	bool bIsSkidding = false;
};

struct FTireStepOutput
{
	float LongitudinalForceN = 0.f;   // 沿车轮前进方向受力（N）
	float LateralForceN = 0.f;        // 沿车轮右向受力（N）
	float MaxAvailableGripN = 0.f;
	float LongitudinalSlip = 0.f;
	float SlipAngleDeg = 0.f;
	bool bIsSkidding = false;
};

class KEMUSANTRAINING_API FVehicleTireSolver
{
public:
	static float EvalPacejka(float Slip, float B, float C, float E);

	static FTireStepOutput SolveWheel(
		const FTireModelConfig& Config,
		FTireWheelState& State,
		float NormalLoadN,
		float LocalVxMs,
		float LocalVyMs,
		float DriveTorqueNm,
		float BrakeTorqueNm,
		float DeltaTime);
};
