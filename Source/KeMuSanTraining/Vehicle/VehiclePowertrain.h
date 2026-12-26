// 科目三模块化动力总成与速度引擎（Engine + Clutch + Gearbox + Aero + ABS）
//
// 算法设计参考与致谢：
//   KinetiForge Vehicle System (MIT License)
//   https://github.com/myoozy/KinetiForge-Vehicle-System
//   Copyright (c) 2025-2026 Zhengyi Miao (github.com/myoozy)
//
// 依据科三教学场景独立编写的纯数值求解器：
// - 1.6L 自然吸气教练车 32 点归一化扭矩曲线 LUT（2000~4500 RPM 宽平台输出，峰值 155 N·m）
// - 飞轮转动惯量、机械摩擦 + 泵气损失（收油门产生真实发动机制动）、怠速调速器
// - 5MT 齿比与自动挡带迟滞升降挡策略
// - 半联动平滑离合：1 挡按 W 平稳起步不误熄火；2 挡及以上静止大油门或严重拖挡真实熄火
// - 空气阻力、滚动阻力、液压脚刹（含简化 ABS 防抱死脉冲调制）与机械手刹
#pragma once

#include "CoreMinimal.h"
#include "ExamTypes.h"

struct FVehicleEngineConfig
{
	// 1.6L 家用/驾校教练车参考参数
	float MaxTorqueNm = 155.f;
	float IdleRpm = 850.f;
	float MaxRpm = 6200.f;
	float FlywheelInertia = 0.22f;       // kg·m^2
	float BaseFrictionNm = 14.f;         // 静态/基础机械摩擦
	float FrictionCoeff = 0.0042f;       // 随转速增长的摩擦系数
	float PumpingLossCoeff = 0.0068f;    // 收油门泵气损失（发动机制动）
	float IdleGovernorStrength = 0.45f;  // 闭环怠速补油强度
	float ThrottleRiseRate = 2.8f;       // 踏板下踩速率 (1/s)
	float ThrottleFallRate = 5.0f;       // 踏板回弹速率 (1/s)
	float RevLimitCutDuration = 0.06f;   // 红线断油持续时间

	// 32 点归一化扭矩曲线 LUT（对应 [IdleRpm, MaxRpm] 均匀区间）
	float TorqueLUT[32] = {};

	FVehicleEngineConfig();
	float EvalTorqueCurve(float Rpm) const;
};

struct FVehicleGearboxConfig
{
	// 索引对应 EGear: 0=N, 1=R, 2=G1, 3=G2, 4=G3, 5=G4, 6=G5
	float Ratios[7] = { 0.f, -3.50f, 3.45f, 1.94f, 1.28f, 0.94f, 0.75f };
	float FinalDriveRatio = 4.10f;
	float DrivetrainEfficiency = 0.90f;
	float WheelRadiusM = 0.325f;
	float VehicleMassKg = 1400.f;

	// 空气动力与阻力
	float AeroDragCoeff = 0.31f;
	float FrontalAreaM2 = 2.15f;
	float AirDensityKgM3 = 1.225f;
	float RollingResistCoeff = 0.015f;

	// 制动系统
	float MaxBrakeTorqueTotalNm = 4200.f;   // 四轮液压制动总力矩
	float HandbrakeTorqueRearNm = 2600.f;   // 后轮机械手刹力矩
	bool bEnableABS = true;

	// 自动挡（C2）升降挡迟滞阈值（km/h）
	float AutoUpshiftKmh[4] = { 13.f, 24.f, 36.f, 50.f };
	float AutoDownshiftKmh[4] = { 9.f, 19.f, 30.f, 43.f };

	float GetTotalRatio(EGear Gear) const;
};

struct FVehiclePowertrainState
{
	float EngineRpm = 850.f;
	float EngineOmega = 89.01f;          // rad/s
	float SmoothedThrottle = 0.f;
	float EffectiveThrottle = 0.f;       // 含怠速调速器补油
	float EffectiveTorqueNm = 0.f;       // 引擎净输出扭矩
	float ClutchEngagement = 0.f;        // 0..1 离合器结合度
	float WheelDriveTorqueNm = 0.f;      // 传至驱动轴的总驱动力矩
	float ServiceBrakeTorqueNm = 0.f;    // 四轮总脚刹力矩（含 ABS 调制）
	float HandbrakeTorqueNm = 0.f;       // 后轴手刹力矩
	float AeroDragForceN = 0.f;          // 空气阻力（标量，与车速反向）
	float RollingDragForceN = 0.f;       // 滚动阻力
	float RevLimitTimer = 0.f;
	float StallCooldown = 0.f;
	float LowSpeedLugTimer = 0.f;
	bool bStalled = false;
	bool bAbsActive = false;
	EGear Gear = EGear::N;

	void Reset(float IdleRpm = 850.f);
};

class KEMUSANTRAINING_API FVehiclePowertrainSolver
{
public:
	static void Step(
		const FVehicleEngineConfig& EngineCfg,
		const FVehicleGearboxConfig& BoxCfg,
		FVehiclePowertrainState& State,
		float RawThrottle,
		float RawBrake,
		bool bHandbrake,
		bool bDrivable,
		bool bAutoTransmission,
		float LongitudinalSpeedMs,
		float AvgWheelOmega,
		float AvgLongSlip,
		float DeltaTime);
};
