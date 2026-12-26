#include "VehiclePowertrain.h"

FVehicleEngineConfig::FVehicleEngineConfig()
{
	// 典型 1.6L 自然吸气发动机宽扭矩平台曲线（对应 850 ~ 6200 RPM）
	static const float DefaultCurve[32] = {
		0.52f, 0.58f, 0.65f, 0.72f, 0.78f, 0.83f, 0.87f, 0.90f,
		0.92f, 0.94f, 0.96f, 0.97f, 0.98f, 0.99f, 1.00f, 1.00f,
		0.99f, 0.98f, 0.97f, 0.95f, 0.93f, 0.91f, 0.88f, 0.85f,
		0.81f, 0.77f, 0.72f, 0.67f, 0.61f, 0.54f, 0.45f, 0.30f
	};
	for (int32 i = 0; i < 32; ++i)
	{
		TorqueLUT[i] = DefaultCurve[i];
	}
}

float FVehicleEngineConfig::EvalTorqueCurve(float Rpm) const
{
	const float Span = FMath::Max(1.f, MaxRpm - IdleRpm);
	const float Norm = FMath::Clamp((Rpm - IdleRpm) / Span, 0.f, 1.f);
	const float Pos = Norm * 31.f;
	const int32 Idx0 = FMath::FloorToInt(Pos);
	const int32 Idx1 = FMath::Min(31, Idx0 + 1);
	const float Alpha = Pos - static_cast<float>(Idx0);
	return FMath::Lerp(TorqueLUT[Idx0], TorqueLUT[Idx1], Alpha);
}

float FVehicleGearboxConfig::GetTotalRatio(EGear Gear) const
{
	const int32 Idx = FMath::Clamp(static_cast<int32>(Gear), 0, 6);
	return Ratios[Idx] * FinalDriveRatio;
}

void FVehiclePowertrainState::Reset(float IdleRpm)
{
	EngineRpm = IdleRpm;
	EngineOmega = IdleRpm * (PI / 30.f);
	SmoothedThrottle = 0.f;
	EffectiveThrottle = 0.f;
	EffectiveTorqueNm = 0.f;
	ClutchEngagement = 0.f;
	WheelDriveTorqueNm = 0.f;
	ServiceBrakeTorqueNm = 0.f;
	HandbrakeTorqueNm = 0.f;
	AeroDragForceN = 0.f;
	RollingDragForceN = 0.f;
	RevLimitTimer = 0.f;
	StallCooldown = 0.f;
	LowSpeedLugTimer = 0.f;
	bStalled = false;
	bAbsActive = false;
	Gear = EGear::N;
}

void FVehiclePowertrainSolver::Step(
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
	float DeltaTime)
{
	constexpr float RpmToRadS = PI / 30.f;
	constexpr float RadSToRpm = 30.f / PI;

	const float Dt = FMath::Clamp(DeltaTime, 0.0005f, 0.05f);
	const float ClampedThrottle = FMath::Clamp(RawThrottle, 0.f, 1.f);
	const float ClampedBrake = FMath::Clamp(RawBrake, 0.f, 1.f);
	const float AbsSpeedMs = FMath::Abs(LongitudinalSpeedMs);
	const float SpeedKmh = AbsSpeedMs * 3.6f;

	State.StallCooldown = FMath::Max(0.f, State.StallCooldown - Dt);
	State.RevLimitTimer = FMath::Max(0.f, State.RevLimitTimer - Dt);

	// 1. 踏板平滑（模拟人脚踩油门与电子节气门响应）
	if (ClampedThrottle > State.SmoothedThrottle)
	{
		State.SmoothedThrottle = FMath::Min(ClampedThrottle, State.SmoothedThrottle + EngineCfg.ThrottleRiseRate * Dt);
	}
	else
	{
		State.SmoothedThrottle = FMath::Max(ClampedThrottle, State.SmoothedThrottle - EngineCfg.ThrottleFallRate * Dt);
	}

	// 2. 自动挡（C2）带迟滞升降挡策略
	if (bAutoTransmission)
	{
		State.bStalled = false;
		const int32 GearIdx = static_cast<int32>(State.Gear);
		if (GearIdx >= static_cast<int32>(EGear::G1) && GearIdx <= static_cast<int32>(EGear::G5))
		{
			if (State.SmoothedThrottle > 0.25f)
			{
				if (State.Gear == EGear::G1 && SpeedKmh > BoxCfg.AutoUpshiftKmh[0]) { State.Gear = EGear::G2; }
				else if (State.Gear == EGear::G2 && SpeedKmh > BoxCfg.AutoUpshiftKmh[1]) { State.Gear = EGear::G3; }
				else if (State.Gear == EGear::G3 && SpeedKmh > BoxCfg.AutoUpshiftKmh[2]) { State.Gear = EGear::G4; }
				else if (State.Gear == EGear::G4 && SpeedKmh > BoxCfg.AutoUpshiftKmh[3]) { State.Gear = EGear::G5; }
			}
			if (State.Gear == EGear::G5 && SpeedKmh < BoxCfg.AutoDownshiftKmh[3]) { State.Gear = EGear::G4; }
			else if (State.Gear == EGear::G4 && SpeedKmh < BoxCfg.AutoDownshiftKmh[2]) { State.Gear = EGear::G3; }
			else if (State.Gear == EGear::G3 && SpeedKmh < BoxCfg.AutoDownshiftKmh[1]) { State.Gear = EGear::G2; }
			else if (State.Gear == EGear::G2 && SpeedKmh < BoxCfg.AutoDownshiftKmh[0]) { State.Gear = EGear::G1; }
		}
	}

	// 3. 空气阻力与基础滚动阻力
	State.AeroDragForceN = 0.5f * BoxCfg.AirDensityKgM3 * BoxCfg.AeroDragCoeff * BoxCfg.FrontalAreaM2 * AbsSpeedMs * AbsSpeedMs;
	State.RollingDragForceN = BoxCfg.RollingResistCoeff * BoxCfg.VehicleMassKg * 9.8f;

	// 4. 液压脚刹与简化 ABS 调制（避免高速急刹抱死失去转向能力）
	const bool bAbsTrigger = BoxCfg.bEnableABS && ClampedBrake > 0.55f && AbsSpeedMs > 2.2f && FMath::Abs(AvgLongSlip) > 0.22f;
	State.bAbsActive = bAbsTrigger;
	const float AbsMod = bAbsTrigger ? 0.78f : 1.0f;
	State.ServiceBrakeTorqueNm = ClampedBrake * BoxCfg.MaxBrakeTorqueTotalNm * AbsMod;
	State.HandbrakeTorqueNm = bHandbrake ? BoxCfg.HandbrakeTorqueRearNm : 0.f;

	// 5. 熄火判定（手动挡：2挡及以上静止大油门起步，符合科三考规；1挡键盘W平稳不熄火）
	const int32 GearIdx = static_cast<int32>(State.Gear);
	if (!bAutoTransmission && !State.bStalled && State.StallCooldown <= 0.f && bDrivable && State.Gear != EGear::N)
	{
		const bool bHighGearLaunch = (GearIdx >= static_cast<int32>(EGear::G2)) && AbsSpeedMs < 0.7f && State.SmoothedThrottle > 0.40f;
		const bool bSevereLug = (GearIdx >= static_cast<int32>(EGear::G4)) && AbsSpeedMs < 1.2f && State.SmoothedThrottle > 0.25f;
		if (bHighGearLaunch)
		{
			State.bStalled = true;
			State.EngineRpm = 0.f;
			State.EngineOmega = 0.f;
			State.Gear = EGear::N;
			State.StallCooldown = 2.0f;
			State.LowSpeedLugTimer = 0.f;
		}
		else if (bSevereLug)
		{
			State.LowSpeedLugTimer += Dt;
			if (State.LowSpeedLugTimer > 1.2f)
			{
				State.bStalled = true;
				State.EngineRpm = 0.f;
				State.EngineOmega = 0.f;
				State.Gear = EGear::N;
				State.StallCooldown = 2.0f;
				State.LowSpeedLugTimer = 0.f;
			}
		}
		else
		{
			State.LowSpeedLugTimer = FMath::Max(0.f, State.LowSpeedLugTimer - Dt);
		}
	}

	// 不可驾驶或熄火或空挡时，仅保留怠速/空转引擎状态与制动
	const bool bHasDrivePath = bDrivable && !State.bStalled && State.Gear != EGear::N;
	const float TotalRatio = BoxCfg.GetTotalRatio(State.Gear);
	const float GearSign = (State.Gear == EGear::R) ? -1.f : 1.f;

	if (State.bStalled)
	{
		State.EffectiveThrottle = 0.f;
		State.EffectiveTorqueNm = 0.f;
		State.ClutchEngagement = 0.f;
		State.WheelDriveTorqueNm = 0.f;
		State.EngineOmega = 0.f;
		State.EngineRpm = 0.f;
		return;
	}

	// 6. 引擎内部摩擦 + 泵气损失（参考 KinetiForge FVehicleEngineSolver）
	const float AbsRpm = FMath::Abs(State.EngineRpm);
	const float IdleError = FMath::Max(0.f, (EngineCfg.IdleRpm - AbsRpm) / FMath::Max(1.f, EngineCfg.IdleRpm));
	const float IdleThrottle = bDrivable ? FMath::Clamp(IdleError * EngineCfg.IdleGovernorStrength + 0.06f, 0.f, 0.35f) : 0.04f;
	State.EffectiveThrottle = FMath::Max(State.SmoothedThrottle, IdleThrottle);

	const float MechFrictionNm = EngineCfg.BaseFrictionNm + EngineCfg.FrictionCoeff * AbsRpm;
	const float PumpingLossNm = EngineCfg.PumpingLossCoeff * AbsRpm * FMath::Clamp(1.f - State.EffectiveThrottle, 0.f, 1.f);
	const float FrictionTotalNm = MechFrictionNm + PumpingLossNm;

	// 红线断油保护
	if (AbsRpm >= EngineCfg.MaxRpm)
	{
		State.RevLimitTimer = EngineCfg.RevLimitCutDuration;
	}
	const bool bCombustion = (State.RevLimitTimer <= 0.f);
	const float CurveFactor = EngineCfg.EvalTorqueCurve(AbsRpm);
	const float IndicatedTorqueNm = bCombustion
		? State.EffectiveThrottle * (FrictionTotalNm + EngineCfg.MaxTorqueNm * CurveFactor)
		: 0.f;

	// 7. 智能半联动离合器与驱动轴耦合（保证键盘 W 起步丝滑、停车不熄火）
	float LoadTorqueOnEngineNm = 0.f;
	float WheelTorqueOutNm = 0.f;
	if (bHasDrivePath && FMath::Abs(TotalRatio) > 0.1f)
	{
		// 踩刹车低速时自动踩下离合（防止学员驻车制动时熄火）
		const float BrakeDisengage = (ClampedBrake > 0.15f && AbsSpeedMs < 1.8f) ? 0.f : 1.f;
		const float HandbrakeDisengage = bHandbrake ? 0.12f : 1.f;
		const float SpeedBlend = FMath::Clamp((AbsSpeedMs - 0.15f) / 1.8f, 0.25f, 1.0f);
		const float ThrottleBlend = FMath::Clamp(State.SmoothedThrottle * 1.4f + 0.18f, 0.18f, 1.0f);
		const float TargetClutch = BrakeDisengage * HandbrakeDisengage * FMath::Max(SpeedBlend, ThrottleBlend);
		State.ClutchEngagement = FMath::FInterpTo(State.ClutchEngagement, TargetClutch, Dt, 6.0f);

		// 按 1/2/3/4/5 挡位自然衰减油门响应：教学车 1 挡低速平顺，高挡巡航柔和
		const float GearboxWheelOmega = FMath::Abs(AvgWheelOmega) > 0.1f ? (AvgWheelOmega * TotalRatio) : (LongitudinalSpeedMs / BoxCfg.WheelRadiusM * TotalRatio);
		const float TargetEngineOmega = FMath::Max(EngineCfg.IdleRpm * RpmToRadS, FMath::Abs(GearboxWheelOmega));
		const float OmegaDiff = State.EngineOmega - TargetEngineOmega;

		const float EffectiveEngineTorque = IndicatedTorqueNm - FrictionTotalNm;
		// 怠速蠕行 + 加速扭矩传递
		const float CreepThrottle = (State.SmoothedThrottle < 0.05f && !bHandbrake && ClampedBrake < 0.05f && AbsSpeedMs < 1.6f) ? 1.0f : 0.f;
		const float SlipCouplingTorque = FMath::Clamp(OmegaDiff * 2.2f, -45.f, 75.f) * State.ClutchEngagement;
		float ClutchTorqueNm = (EffectiveEngineTorque + SlipCouplingTorque + CreepThrottle * 24.f) * State.ClutchEngagement;

		// 限制倒挡与各挡位车速上限（防止教学车 1 挡无上限狂飙）
		const float GearSpeedLimitMs = (State.Gear == EGear::R) ? 4.2f :
			(State.Gear == EGear::G1 ? 6.2f :
			(State.Gear == EGear::G2 ? 10.5f :
			(State.Gear == EGear::G3 ? 15.0f :
			(State.Gear == EGear::G4 ? 21.0f : 29.0f))));
		if (AbsSpeedMs > GearSpeedLimitMs && State.SmoothedThrottle > 0.01f && ClutchTorqueNm > 0.f)
		{
			const float SoftCut = FMath::Clamp(1.f - (AbsSpeedMs - GearSpeedLimitMs) / 1.5f, 0.f, 1.f);
			ClutchTorqueNm *= SoftCut;
		}
		// 收油门时保留适度发动机制动，但低速不反向拖动
		if (State.SmoothedThrottle < 0.02f && AbsSpeedMs < 0.35f)
		{
			ClutchTorqueNm = FMath::Max(0.f, ClutchTorqueNm);
		}

		// 若尚未到起步速度目标，确保怠速蠕行扭矩方向与挡位一致
		LoadTorqueOnEngineNm = ClutchTorqueNm;
		WheelTorqueOutNm = ClutchTorqueNm * FMath::Abs(TotalRatio) * BoxCfg.DrivetrainEfficiency * GearSign;
	}
	else
	{
		State.ClutchEngagement = FMath::FInterpTo(State.ClutchEngagement, 0.f, Dt, 10.0f);
		LoadTorqueOnEngineNm = 0.f;
		WheelTorqueOutNm = 0.f;
	}

	// 8. 积分引擎角速度（飞轮方程 J*dω/dt = T_ind - T_fric - T_load）
	State.EffectiveTorqueNm = IndicatedTorqueNm - FrictionTotalNm;
	const float NetEngineTorque = IndicatedTorqueNm - FrictionTotalNm - LoadTorqueOnEngineNm;
	State.EngineOmega += (NetEngineTorque / FMath::Max(0.05f, EngineCfg.FlywheelInertia)) * Dt;

	// 与已结合的传动系转速柔和同步，避免飞轮单独剧烈震荡
	if (bHasDrivePath && State.ClutchEngagement > 0.55f && FMath::Abs(TotalRatio) > 0.1f)
	{
		const float CoupledOmega = FMath::Max(EngineCfg.IdleRpm * RpmToRadS, FMath::Abs((LongitudinalSpeedMs / BoxCfg.WheelRadiusM) * TotalRatio));
		State.EngineOmega = FMath::FInterpTo(State.EngineOmega, CoupledOmega, Dt, 7.5f * State.ClutchEngagement);
	}
	State.EngineOmega = FMath::Clamp(State.EngineOmega, EngineCfg.IdleRpm * 0.85f * RpmToRadS, EngineCfg.MaxRpm * 1.03f * RpmToRadS);
	State.EngineRpm = State.EngineOmega * RadSToRpm;
	State.WheelDriveTorqueNm = WheelTorqueOutNm;
}
