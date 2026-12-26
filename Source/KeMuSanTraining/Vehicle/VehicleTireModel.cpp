#include "VehicleTireModel.h"

float FVehicleTireSolver::EvalPacejka(float Slip, float B, float C, float E)
{
	const float Bx = B * Slip;
	return FMath::Sin(C * FMath::Atan(Bx - E * (Bx - FMath::Atan(Bx))));
}

FTireStepOutput FVehicleTireSolver::SolveWheel(
	const FTireModelConfig& Config,
	FTireWheelState& State,
	float NormalLoadN,
	float LocalVxMs,
	float LocalVyMs,
	float DriveTorqueNm,
	float BrakeTorqueNm,
	float DeltaTime)
{
	FTireStepOutput Out;
	const float Dt = FMath::Clamp(DeltaTime, 0.0005f, 0.05f);
	if (NormalLoadN <= 1.f)
	{
		State.LongitudinalSlip = 0.f;
		State.SlipAngleRad = 0.f;
		State.LastLongForceN = 0.f;
		State.LastLatForceN = 0.f;
		State.bIsSkidding = false;
		// 腾空轮自由旋转/制动
		const float NetTorque = DriveTorqueNm - FMath::Sign(State.AngularVelocity) * BrakeTorqueNm;
		State.AngularVelocity += (NetTorque / FMath::Max(0.2f, Config.WheelInertia)) * Dt;
		if (FMath::Abs(State.AngularVelocity) < 0.1f && FMath::Abs(DriveTorqueNm) < 1.f)
		{
			State.AngularVelocity = 0.f;
		}
		return Out;
	}

	// 1. 载荷敏感有效摩擦系数（Fz 越高 μ 略微下降，防止重卡/过载侧倾过度抓地）
	const float LoadRatio = FMath::Clamp(NormalLoadN / FMath::Max(100.f, Config.NominalLoadN), 0.25f, 2.5f);
	const float EffectiveMu = FMath::Clamp(Config.PeakFriction * (1.f - Config.LoadSensitivity * (LoadRatio - 1.f)), 0.45f, 1.45f);
	const float MaxGripN = NormalLoadN * EffectiveMu;
	Out.MaxAvailableGripN = MaxGripN;

	// 2. 低速正则化：避免在静止/蠕行阶段因除以零产生抖动
	const float Radius = FMath::Max(0.15f, Config.WheelRadiusM);
	const float RefVx = FMath::Max(FMath::Abs(LocalVxMs), Config.LowSpeedRefMs);

	// 期望纵向推力（由驱动力矩与制动力矩直接给出，用于精准控制教学车低速手感）
	const float RawDriveForceN = DriveTorqueNm / Radius;
	const float MaxBrakeForceN = BrakeTorqueNm / Radius;

	// 计算滑移率近似与角速度积分
	const float WheelLinSpeed = State.AngularVelocity * Radius;
	const float SlipLong = FMath::Clamp((WheelLinSpeed - LocalVxMs) / RefVx, -1.5f, 1.5f);
	const float SlipAngleRad = FMath::Atan2(LocalVyMs, RefVx);

	// 3. Pacejka 纵向力与横向侧偏力
	const float PacejkaLong = MaxGripN * EvalPacejka(SlipLong, Config.LongB, Config.LongC, Config.LongE);
	const float PacejkaLat = -MaxGripN * EvalPacejka(SlipAngleRad, Config.LatB, Config.LatC, Config.LatE);

	// 低速下直接传递驱动力矩 + 粘性制动阻尼，确保静止到起步、刹停丝滑精准无抽搐
	const float LowSpeedBlend = FMath::Clamp(FMath::Abs(LocalVxMs) / 2.2f, 0.f, 1.f);
	float DesiredLongN = FMath::Lerp(RawDriveForceN, 0.55f * RawDriveForceN + 0.45f * PacejkaLong, LowSpeedBlend);

	// 制动阻力：始终与当前纵向车速反向，低速时精确归零
	if (MaxBrakeForceN > 1.f)
	{
		const float BrakeDir = (FMath::Abs(LocalVxMs) > 0.08f) ? -FMath::Sign(LocalVxMs) : -FMath::Sign(RawDriveForceN);
		const float BrakeHoldN = FMath::Min(MaxBrakeForceN, FMath::Abs(LocalVxMs) * (NormalLoadN / 9.8f) / Dt + MaxBrakeForceN * 0.2f);
		if (FMath::Abs(LocalVxMs) > 0.05f)
		{
			DesiredLongN += BrakeDir * FMath::Min(MaxBrakeForceN, BrakeHoldN);
		}
		else
		{
			// 极低速时刹车优先抵消驱动力，保持车辆稳稳刹停不蠕行
			DesiredLongN = FMath::Abs(DesiredLongN) <= MaxBrakeForceN ? 0.f : (DesiredLongN - FMath::Sign(DesiredLongN) * MaxBrakeForceN);
		}
	}

	// 滚动阻力
	if (FMath::Abs(LocalVxMs) > 0.02f)
	{
		DesiredLongN -= FMath::Sign(LocalVxMs) * (Config.RollingResistCoeff * NormalLoadN);
	}

	// 横向侧偏力：低速采用线性阻尼抑制横移晃动，中高速完整过渡到 Pacejka 魔术公式
	const float LowSpeedLatDamp = -LocalVyMs * (NormalLoadN / 9.8f) * 6.5f;
	float DesiredLatN = FMath::Lerp(LowSpeedLatDamp, PacejkaLat, LowSpeedBlend);

	// 4. 联合滑移摩擦椭圆钳制（Combined Slip Friction Circle）
	const FVector2D Combined(DesiredLongN, DesiredLatN);
	const float CombinedMag = Combined.Size();
	if (CombinedMag > MaxGripN && CombinedMag > 1.f)
	{
		const float Scale = MaxGripN / CombinedMag;
		DesiredLongN *= Scale;
		DesiredLatN *= Scale;
	}

	// 一阶松弛滤波抑制高频数值震荡
	const float RelaxAlpha = FMath::Clamp(Config.ForceRelaxationRate * Dt, 0.f, 1.f);
	State.LastLongForceN = FMath::Lerp(State.LastLongForceN, DesiredLongN, RelaxAlpha);
	State.LastLatForceN = FMath::Lerp(State.LastLatForceN, DesiredLatN, RelaxAlpha);

	// 同步车轮角速度（以真实滚动线速度为主，加上滑移扰动）
	const float DrivenOmega = (LocalVxMs + FMath::Clamp((RawDriveForceN - FMath::Sign(LocalVxMs) * MaxBrakeForceN) * 0.00018f, -1.2f, 1.2f)) / Radius;
	State.AngularVelocity = (MaxBrakeForceN > FMath::Abs(RawDriveForceN) && FMath::Abs(LocalVxMs) < 0.2f)
		? 0.f
		: FMath::FInterpTo(State.AngularVelocity, DrivenOmega, Dt, 20.f);

	State.LongitudinalSlip = FMath::Clamp(SlipLong, -1.f, 1.f);
	State.SlipAngleRad = SlipAngleRad;
	State.bIsSkidding = (FMath::Abs(LocalVxMs) > 3.5f) &&
		(FMath::Abs(LocalVyMs) > 1.8f || FMath::Abs(FMath::RadiansToDegrees(SlipAngleRad)) > 14.f || CombinedMag > MaxGripN * 0.96f);

	Out.LongitudinalForceN = State.LastLongForceN;
	Out.LateralForceN = State.LastLatForceN;
	Out.LongitudinalSlip = State.LongitudinalSlip;
	Out.SlipAngleDeg = FMath::RadiansToDegrees(SlipAngleRad);
	Out.bIsSkidding = State.bIsSkidding;
	return Out;
}
