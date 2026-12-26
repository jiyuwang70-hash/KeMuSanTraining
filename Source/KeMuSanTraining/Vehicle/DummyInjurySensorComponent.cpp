#include "DummyInjurySensorComponent.h"

#include "Engine/World.h"

UDummyInjurySensorComponent::UDummyInjurySensorComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	InitChannels();
	AccelHistoryG.Init(0.f, HistoryMaxCount);
}

void UDummyInjurySensorComponent::InitChannels()
{
	Channels.SetNum(6);

	auto Setup = [this](int32 Idx, EDummySensorRegion Reg, const TCHAR* Name, const TCHAR* Metric, const TCHAR* Unit, float Warn, float Crit)
	{
		FDummySensorChannel& Ch = Channels[Idx];
		Ch.Region = Reg;
		Ch.DisplayName = Name;
		Ch.MetricName = Metric;
		Ch.Unit = Unit;
		Ch.CurrentValue = 0.f;
		Ch.PeakValue = 0.f;
		Ch.WarningThreshold = Warn;
		Ch.CriticalThreshold = Crit;
		Ch.AISLevel = 0;
		Ch.Diagnosis = TEXT("正常");
	};

	Setup(0, EDummySensorRegion::Head,       TEXT("头部"),      TEXT("HIC15"), TEXT(""),    500.f, 700.f);
	Setup(1, EDummySensorRegion::Neck,       TEXT("颈部"),      TEXT("Nij"),   TEXT(""),    0.50f, 1.00f);
	Setup(2, EDummySensorRegion::Chest,      TEXT("胸部"),      TEXT("压溃"),  TEXT("mm"),  30.f,  50.f);
	Setup(3, EDummySensorRegion::Pelvis,     TEXT("骨盆"),      TEXT("载荷"),  TEXT("kN"),  4.0f,  6.0f);
	Setup(4, EDummySensorRegion::Femur,      TEXT("股骨"),      TEXT("轴力"),  TEXT("kN"),  6.0f,  10.0f);
	Setup(5, EDummySensorRegion::TibiaSpine, TEXT("胫骨/脊柱"), TEXT("TI"),    TEXT(""),    0.70f, 1.30f);
}

void UDummyInjurySensorComponent::ResetAll()
{
	InitChannels();
	EventLogs.Reset();
	PedestrianReport = FPedestrianInjuryReport();
	AccelHistoryG.Init(0.f, HistoryMaxCount);

	bHasPrevVel = false;
	PrevWorldVelMs = FVector::ZeroVector;
	FilteredAccelG = FVector::ZeroVector;

	CurrentLongG = 0.f;
	CurrentLatG = 0.f;
	CurrentVertG = 0.f;
	CurrentTotalG = 0.f;
	PeakTotalG = 0.f;
	PeakLongG = 0.f;
	HeadPeakG = 0.f;
	PeakNeckMomentNm = 0.f;
	PeakLeftFemurKN = 0.f;
	PeakRightFemurKN = 0.f;
	MaxAIS = 0;

	DummyLeanPitchDeg = 0.f;
	DummyLeanRollDeg = 0.f;

	bHasRecordedImpact = false;
	bLastImpactBelted = false;
	LastImpactHIC15 = 0.f;
	LastHypotheticalHIC15 = 0.f;
	LastImpactTimeSec = -999.f;
	LastSevereTimeSec = -999.f;
	LastImpactSide.Reset();

	LastHardBrakeEventSec = -999.f;
	LastSkidEventSec = -999.f;
	LastRollEventSec = -999.f;
	LastVertEventSec = -999.f;
	LastCollisionEventSec = -999.f;
	LastCollisionDeltaV = 0.f;
	LastPedEventSec = -999.f;
}

float UDummyInjurySensorComponent::GetNowSec() const
{
	return GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
}

const FDummySensorChannel& UDummyInjurySensorComponent::GetChannel(EDummySensorRegion Region) const
{
	const int32 Idx = FMath::Clamp(static_cast<int32>(Region), 0, Channels.Num() - 1);
	return Channels[Idx];
}

int32 UDummyInjurySensorComponent::EvalHeadAIS(float HIC15)
{
	if (HIC15 < 150.f) return 0;
	if (HIC15 < 400.f) return 1;
	if (HIC15 < 700.f) return 2;
	if (HIC15 < 1000.f) return 3;
	if (HIC15 < 1500.f) return 4;
	return 5;
}

int32 UDummyInjurySensorComponent::EvalNeckAIS(float Nij)
{
	if (Nij < 0.25f) return 0;
	if (Nij < 0.50f) return 1;
	if (Nij < 0.80f) return 2;
	if (Nij < 1.15f) return 3;
	if (Nij < 1.55f) return 4;
	return 5;
}

int32 UDummyInjurySensorComponent::EvalChestAIS(float DeflMm)
{
	if (DeflMm < 12.f) return 0;
	if (DeflMm < 24.f) return 1;
	if (DeflMm < 36.f) return 2;
	if (DeflMm < 50.f) return 3;
	if (DeflMm < 66.f) return 4;
	return 5;
}

int32 UDummyInjurySensorComponent::EvalPelvisAIS(float ForceKN)
{
	if (ForceKN < 1.5f) return 0;
	if (ForceKN < 2.8f) return 1;
	if (ForceKN < 4.5f) return 2;
	if (ForceKN < 6.0f) return 3;
	if (ForceKN < 8.0f) return 4;
	return 5;
}

int32 UDummyInjurySensorComponent::EvalFemurAIS(float ForceKN)
{
	if (ForceKN < 2.0f) return 0;
	if (ForceKN < 4.2f) return 1;
	if (ForceKN < 7.0f) return 2;
	if (ForceKN < 10.0f) return 3;
	if (ForceKN < 13.0f) return 4;
	return 5;
}

int32 UDummyInjurySensorComponent::EvalTibiaAIS(float TibiaIndex)
{
	if (TibiaIndex < 0.30f) return 0;
	if (TibiaIndex < 0.55f) return 1;
	if (TibiaIndex < 0.90f) return 2;
	if (TibiaIndex < 1.30f) return 3;
	if (TibiaIndex < 1.75f) return 4;
	return 5;
}

FString UDummyInjurySensorComponent::DiagnoseRegion(EDummySensorRegion Region, int32 AIS, bool bSeatbeltHint)
{
	if (AIS <= 0) return TEXT("正常");
	switch (Region)
	{
	case EDummySensorRegion::Head:
		if (AIS == 1) return TEXT("轻微眩晕/额头磕碰");
		if (AIS == 2) return TEXT("轻度脑震荡风险");
		if (AIS == 3) return TEXT("中重度颅脑损伤");
		if (AIS == 4) return TEXT("颅骨骨折/严重脑挫伤");
		return bSeatbeltHint ? TEXT("危及生命(未系带撞击)") : TEXT("极重度颅脑创伤");
	case EDummySensorRegion::Neck:
		if (AIS == 1) return TEXT("颈肌轻微前屈牵拉");
		if (AIS == 2) return TEXT("颈部挥鞭样拉伤");
		if (AIS == 3) return TEXT("颈椎韧带撕裂风险");
		if (AIS == 4) return TEXT("颈椎脱位/神经压迫");
		return TEXT("高位颈椎严重受损");
	case EDummySensorRegion::Chest:
		if (AIS == 1) return TEXT("安全带压痕/轻挫伤");
		if (AIS == 2) return TEXT("胸骨压痛/骨裂风险");
		if (AIS == 3) return TEXT("多发肋骨骨折风险");
		if (AIS == 4) return TEXT("气胸/内脏挤压风险");
		return TEXT("严重胸腔塌陷伤");
	case EDummySensorRegion::Pelvis:
		if (AIS == 1) return TEXT("骨盆轻度受压");
		if (AIS == 2) return TEXT("髋部软组织挫伤");
		if (AIS == 3) return TEXT("骨盆环骨折风险");
		if (AIS == 4) return TEXT("复杂骨盆骨折");
		return TEXT("极危重骨盆粉碎伤");
	case EDummySensorRegion::Femur:
		if (AIS == 1) return TEXT("膝部轻碰仪表台");
		if (AIS == 2) return TEXT("膝关节挫伤/压痛");
		if (AIS == 3) return TEXT("股骨压缩骨折风险");
		if (AIS == 4) return TEXT("双侧股骨重度骨折");
		return TEXT("下肢严重挤压骨折");
	case EDummySensorRegion::TibiaSpine:
		if (AIS == 1) return TEXT("踝部/腰背轻微冲击");
		if (AIS == 2) return TEXT("胫骨或腰椎轻伤");
		if (AIS == 3) return TEXT("小腿骨折/腰椎压缩");
		if (AIS == 4) return TEXT("胫骨开放性骨折风险");
		return TEXT("脊柱与下肢极重创");
	default:
		return TEXT("异常");
	}
}

void UDummyInjurySensorComponent::RecomputeChannelStatus(FDummySensorChannel& Ch)
{
	switch (Ch.Region)
	{
	case EDummySensorRegion::Head:       Ch.AISLevel = EvalHeadAIS(Ch.PeakValue); break;
	case EDummySensorRegion::Neck:       Ch.AISLevel = EvalNeckAIS(Ch.PeakValue); break;
	case EDummySensorRegion::Chest:      Ch.AISLevel = EvalChestAIS(Ch.PeakValue); break;
	case EDummySensorRegion::Pelvis:     Ch.AISLevel = EvalPelvisAIS(Ch.PeakValue); break;
	case EDummySensorRegion::Femur:      Ch.AISLevel = EvalFemurAIS(Ch.PeakValue); break;
	case EDummySensorRegion::TibiaSpine: Ch.AISLevel = EvalTibiaAIS(Ch.PeakValue); break;
	default: Ch.AISLevel = 0; break;
	}
	Ch.Diagnosis = DiagnoseRegion(Ch.Region, Ch.AISLevel, !bLastImpactBelted && bHasRecordedImpact);
}

void UDummyInjurySensorComponent::RefreshMaxAIS()
{
	MaxAIS = 0;
	for (const FDummySensorChannel& Ch : Channels)
	{
		MaxAIS = FMath::Max(MaxAIS, Ch.AISLevel);
	}
}

void UDummyInjurySensorComponent::PushEvent(const FString& Title, const FString& Detail, int32 SeverityAIS)
{
	FInjuryEventEntry Entry;
	Entry.TimeSeconds = GetNowSec();
	Entry.Title = Title;
	Entry.Detail = Detail;
	Entry.SeverityAIS = SeverityAIS;
	EventLogs.Insert(Entry, 0);
	if (EventLogs.Num() > 5)
	{
		EventLogs.SetNum(5);
	}
	if (SeverityAIS >= 2)
	{
		LastSevereTimeSec = Entry.TimeSeconds;
	}
}

void UDummyInjurySensorComponent::SampleKinematics(
	float DT,
	const FVector& WorldVelMs,
	const FTransform& CarTransform,
	bool bSeatbelt,
	bool bSkidding,
	bool bOverturned,
	float BrakeInput)
{
	if (DT <= 0.0005f || DT > 0.25f)
	{
		PrevWorldVelMs = WorldVelMs;
		bHasPrevVel = true;
		return;
	}

	if (!bHasPrevVel)
	{
		PrevWorldVelMs = WorldVelMs;
		bHasPrevVel = true;
		return;
	}

	const FVector RawWorldAccelMs2 = (WorldVelMs - PrevWorldVelMs) / DT;
	PrevWorldVelMs = WorldVelMs;

	// 瞬移复位等极端跳变过滤掉（真实物理撞击由 RecordCollisionImpact 精准处理）
	const float RawWorldG = RawWorldAccelMs2.Size() / 9.81f;
	if (RawWorldG > 35.f)
	{
		return;
	}

	const FVector LocalAccelG = CarTransform.InverseTransformVectorNoScale(RawWorldAccelMs2) / 9.81f;
	FilteredAccelG = FMath::VInterpTo(FilteredAccelG, LocalAccelG, DT, 16.f);

	CurrentLongG = FilteredAccelG.X;
	CurrentLatG = FilteredAccelG.Y;
	CurrentVertG = FilteredAccelG.Z;
	CurrentTotalG = FilteredAccelG.Size();
	PeakTotalG = FMath::Max(PeakTotalG, CurrentTotalG);
	PeakLongG = FMath::Max(PeakLongG, FMath::Abs(CurrentLongG));

	// 更新 80 帧滚动波形缓冲
	if (AccelHistoryG.Num() != HistoryMaxCount)
	{
		AccelHistoryG.Init(0.f, HistoryMaxCount);
	}
	AccelHistoryG.RemoveAt(0, 1, EAllowShrinking::No);
	AccelHistoryG.Add(CurrentTotalG);

	// 实时驱动 3D 假人惯性甩动角（未系安全带时前倾/侧倾放大 2.6 倍！）
	const float BeltFactor = bSeatbelt ? 1.0f : 2.6f;
	const float TargetPitch = FMath::Clamp(-CurrentLongG * 14.f * BeltFactor, -34.f, 22.f);
	const float TargetRoll = FMath::Clamp(-CurrentLatG * 12.f * BeltFactor, -28.f, 28.f);
	DummyLeanPitchDeg = FMath::FInterpTo(DummyLeanPitchDeg, TargetPitch, DT, 11.f);
	DummyLeanRollDeg = FMath::FInterpTo(DummyLeanRollDeg, TargetRoll, DT, 11.f);

	// 各通道实时瞬态回落（峰值保留，供 HUD 对比“当前 vs 峰值”）
	for (FDummySensorChannel& Ch : Channels)
	{
		Ch.CurrentValue = FMath::FInterpTo(Ch.CurrentValue, 0.f, DT, 3.8f);
	}

	const float Now = GetNowSec();

	// 1. 操作失误：未系安全带急刹
	if (!bSeatbelt && CurrentLongG < -0.52f && BrakeInput > 0.2f)
	{
		const float Sev = FMath::Clamp((-CurrentLongG - 0.30f) / 0.85f, 0.2f, 1.8f);
		const float InstHIC = 65.f + 185.f * Sev * Sev;
		const float InstNij = 0.22f + 0.32f * Sev;
		const float InstChest = 8.f + 14.f * Sev;
		const float InstFemur = 1.6f + 2.8f * Sev;
		HeadPeakG = FMath::Max(HeadPeakG, 14.f + 18.f * Sev);
		PeakNeckMomentNm = FMath::Max(PeakNeckMomentNm, 18.f + 24.f * Sev);
		PeakLeftFemurKN = FMath::Max(PeakLeftFemurKN, InstFemur);
		PeakRightFemurKN = FMath::Max(PeakRightFemurKN, InstFemur * 0.94f);

		Channels[0].CurrentValue = FMath::Max(Channels[0].CurrentValue, InstHIC);
		Channels[0].PeakValue = FMath::Max(Channels[0].PeakValue, InstHIC);
		Channels[1].CurrentValue = FMath::Max(Channels[1].CurrentValue, InstNij);
		Channels[1].PeakValue = FMath::Max(Channels[1].PeakValue, InstNij);
		Channels[2].CurrentValue = FMath::Max(Channels[2].CurrentValue, InstChest);
		Channels[2].PeakValue = FMath::Max(Channels[2].PeakValue, InstChest);
		Channels[4].CurrentValue = FMath::Max(Channels[4].CurrentValue, InstFemur);
		Channels[4].PeakValue = FMath::Max(Channels[4].PeakValue, InstFemur);
		for (FDummySensorChannel& Ch : Channels) { RecomputeChannelStatus(Ch); }
		RefreshMaxAIS();

		if (Now - LastHardBrakeEventSec > 1.2f)
		{
			LastHardBrakeEventSec = Now;
			PushEvent(TEXT("未系安全带紧急制动"),
				FString::Printf(TEXT("减速度 %.2fg，头颈前甩 Nij=%.2f，HIC15=%.0f"), -CurrentLongG, InstNij, InstHIC),
				FMath::Max(1, Channels[1].AISLevel));
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInjury] unbelted_hard_brake long_g=%.2f nij=%.2f hic=%.0f chest=%.1f"),
				-CurrentLongG, InstNij, InstHIC, InstChest);
		}
	}
	// 2. 系安全带重刹（轻度勒压预警）
	else if (bSeatbelt && CurrentLongG < -0.72f && BrakeInput > 0.35f)
	{
		const float Sev = FMath::Clamp((-CurrentLongG - 0.50f) / 0.8f, 0.1f, 1.2f);
		const float InstNij = 0.16f + 0.14f * Sev;
		const float InstChest = 6.f + 9.f * Sev;
		PeakNeckMomentNm = FMath::Max(PeakNeckMomentNm, 10.f + 12.f * Sev);
		Channels[1].CurrentValue = FMath::Max(Channels[1].CurrentValue, InstNij);
		Channels[1].PeakValue = FMath::Max(Channels[1].PeakValue, InstNij);
		Channels[2].CurrentValue = FMath::Max(Channels[2].CurrentValue, InstChest);
		Channels[2].PeakValue = FMath::Max(Channels[2].PeakValue, InstChest);
		RecomputeChannelStatus(Channels[1]);
		RecomputeChannelStatus(Channels[2]);
		RefreshMaxAIS();

		if (Now - LastHardBrakeEventSec > 1.6f)
		{
			LastHardBrakeEventSec = Now;
			PushEvent(TEXT("重刹安全带预紧勒压"),
				FString::Printf(TEXT("减速度 %.2fg，安全带保护有效限制前倾"), -CurrentLongG),
				1);
		}
	}

	// 3. 高速猛打方向 / 侧滑横向负荷
	const float AbsLatG = FMath::Abs(CurrentLatG);
	if (AbsLatG > 0.58f || (bSkidding && AbsLatG > 0.35f))
	{
		const float Sev = FMath::Clamp((AbsLatG - 0.30f) / 0.85f, 0.15f, 1.8f) * (bSeatbelt ? 1.0f : 1.55f);
		const float InstNij = 0.18f + 0.25f * Sev;
		const float InstPelvis = 1.2f + 1.9f * Sev;
		Channels[1].CurrentValue = FMath::Max(Channels[1].CurrentValue, InstNij);
		Channels[1].PeakValue = FMath::Max(Channels[1].PeakValue, InstNij);
		Channels[3].CurrentValue = FMath::Max(Channels[3].CurrentValue, InstPelvis);
		Channels[3].PeakValue = FMath::Max(Channels[3].PeakValue, InstPelvis);
		RecomputeChannelStatus(Channels[1]);
		RecomputeChannelStatus(Channels[3]);
		RefreshMaxAIS();

		if (Now - LastSkidEventSec > 1.5f)
		{
			LastSkidEventSec = Now;
			PushEvent(TEXT("剧烈侧滑横向甩载"),
				FString::Printf(TEXT("侧向 %.2fg，骨盆载荷 %.1fkN / 颈部侧弯 Nij=%.2f"), AbsLatG, InstPelvis, InstNij),
				FMath::Max(1, Channels[3].AISLevel));
		}
	}

	// 4. 车辆侧翻 / 车顶压迫
	if (bOverturned)
	{
		const float Mult = bSeatbelt ? 1.0f : 1.45f;
		const float RollHIC = 620.f * Mult;
		const float RollNij = 1.08f * Mult;
		const float RollChest = 34.f * Mult;
		const float RollPelvis = 4.6f * Mult;
		const float RollTibia = 0.85f * Mult;
		HeadPeakG = FMath::Max(HeadPeakG, 56.f * Mult);
		PeakNeckMomentNm = FMath::Max(PeakNeckMomentNm, 72.f * Mult);

		Channels[0].CurrentValue = FMath::Max(Channels[0].CurrentValue, RollHIC * 0.6f);
		Channels[0].PeakValue = FMath::Max(Channels[0].PeakValue, RollHIC);
		Channels[1].CurrentValue = FMath::Max(Channels[1].CurrentValue, RollNij * 0.7f);
		Channels[1].PeakValue = FMath::Max(Channels[1].PeakValue, RollNij);
		Channels[2].CurrentValue = FMath::Max(Channels[2].CurrentValue, RollChest * 0.6f);
		Channels[2].PeakValue = FMath::Max(Channels[2].PeakValue, RollChest);
		Channels[3].CurrentValue = FMath::Max(Channels[3].CurrentValue, RollPelvis * 0.6f);
		Channels[3].PeakValue = FMath::Max(Channels[3].PeakValue, RollPelvis);
		Channels[5].CurrentValue = FMath::Max(Channels[5].CurrentValue, RollTibia * 0.6f);
		Channels[5].PeakValue = FMath::Max(Channels[5].PeakValue, RollTibia);
		for (FDummySensorChannel& Ch : Channels) { RecomputeChannelStatus(Ch); }
		RefreshMaxAIS();

		if (Now - LastRollEventSec > 2.0f)
		{
			LastRollEventSec = Now;
			PushEvent(TEXT("车辆侧翻顶压风险"),
				FString::Printf(TEXT("车顶倒扣承压，颈部压缩 Nij=%.2f / 头部 HIC15=%.0f"), RollNij, RollHIC),
				MaxAIS);
		}
	}

	// 5. 垂向重落地 / 托底冲击
	const float AbsVertG = FMath::Abs(CurrentVertG);
	if (AbsVertG > 2.2f)
	{
		const float InstTI = FMath::Clamp((AbsVertG - 1.5f) * 0.24f, 0.2f, 1.5f);
		Channels[5].CurrentValue = FMath::Max(Channels[5].CurrentValue, InstTI);
		Channels[5].PeakValue = FMath::Max(Channels[5].PeakValue, InstTI);
		RecomputeChannelStatus(Channels[5]);
		RefreshMaxAIS();

		if (Now - LastVertEventSec > 1.5f)
		{
			LastVertEventSec = Now;
			PushEvent(TEXT("垂向重落地冲击"),
				FString::Printf(TEXT("垂向 %.1fg，脊柱/胫骨指数 TI=%.2f"), AbsVertG, InstTI),
				FMath::Max(1, Channels[5].AISLevel));
		}
	}
}

void UDummyInjurySensorComponent::RecordCollisionImpact(
	const FVector& LocalHitPosCm,
	const FVector& LocalImpulseDir,
	float DeltaVMs,
	bool bSeatbelt,
	bool bIsHeavyVehicle)
{
	if (DeltaVMs < 0.45f)
	{
		return;
	}

	const float Now = GetNowSec();
	// 同一碰撞的多物理帧合并：仅在间隔 >0.25s 或出现更大速度变化量时更新峰值
	if (Now - LastCollisionEventSec < 0.25f && DeltaVMs <= LastCollisionDeltaV * 1.05f)
	{
		return;
	}
	const bool bNewEvent = (Now - LastCollisionEventSec >= 0.35f);
	LastCollisionEventSec = Now;
	LastCollisionDeltaV = DeltaVMs;
	LastImpactTimeSec = Now;

	// 判定撞击方位
	FString Side = TEXT("正面碰撞");
	const float Ax = FMath::Abs(LocalImpulseDir.X);
	const float Ay = FMath::Abs(LocalImpulseDir.Y);
	if (Ay > Ax * 1.15f)
	{
		Side = (LocalHitPosCm.Y < 0.f) ? TEXT("左侧撞击") : TEXT("右侧撞击");
	}
	else if (LocalHitPosCm.X < -60.f)
	{
		Side = TEXT("后方追尾");
	}
	else if (LocalHitPosCm.Y < -28.f)
	{
		Side = TEXT("左前偏置");
	}
	else if (LocalHitPosCm.Y > 28.f)
	{
		Side = TEXT("右前偏置");
	}
	LastImpactSide = Side;

	// 计算给定安全带条件下的核心生物力学响应（用于真实结算与假设对比）
	auto ComputeBiomech = [&](bool bBelted, float& OutHIC, float& OutHeadG, float& OutNij, float& OutNeckNm,
		float& OutChestMm, float& OutPelvisKN, float& OutFemurL, float& OutFemurR, float& OutTibiaTI)
	{
		// 乘员相对舱体二次撞击脉宽差异：系带 85ms 缓冲 vs 未系带 20ms 硬碰方向盘/风挡
		const float MassScale = bIsHeavyVehicle ? 0.82f : 1.0f;
		const float EffectiveDV = FMath::Clamp(DeltaVMs * MassScale, 0.5f, 38.f);
		const float BeltHicFactor = bBelted ? 1.0f : 3.65f;
		const float BeltHeadGFactor = bBelted ? 1.0f : 2.35f;
		const float BeltNeckFactor = bBelted ? 1.0f : 2.15f;
		const float BeltChestFactor = bBelted ? 1.0f : 2.45f;
		const float BeltPelvisFactor = bBelted ? 1.0f : 1.75f;
		const float BeltFemurFactor = bBelted ? 1.0f : 2.20f;
		const float BeltTibiaFactor = bBelted ? 1.0f : 1.55f;

		const bool bSideHit = Side.Contains(TEXT("左侧")) || Side.Contains(TEXT("右侧"));
		const float SidePelvisBoost = bSideHit ? 1.45f : 1.0f;
		const float SideChestBoost = bSideHit ? 1.25f : 1.0f;
		const float RearNeckBoost = Side.Contains(TEXT("追尾")) ? 1.38f : 1.0f;

		// 典型 25km/h(~7m/s) 碰撞：系带 HIC≈210~280, AIS1~2；未系带 HIC≈800~1020, AIS3~4
		OutHIC = FMath::Clamp(5.2f * FMath::Pow(EffectiveDV, 2.02f) * BeltHicFactor, 15.f, 4500.f);
		OutHeadG = FMath::Clamp(6.5f * EffectiveDV * BeltHeadGFactor, 4.f, 220.f);
		OutNij = FMath::Clamp(0.052f * EffectiveDV * BeltNeckFactor * RearNeckBoost, 0.05f, 2.8f);
		OutNeckNm = OutNij * 68.f;
		OutChestMm = FMath::Clamp(3.1f * EffectiveDV * BeltChestFactor * SideChestBoost, 2.f, 92.f);
		OutPelvisKN = FMath::Clamp(0.42f * EffectiveDV * BeltPelvisFactor * SidePelvisBoost, 0.3f, 14.f);

		const float BiasL = (LocalHitPosCm.Y < -18.f) ? 1.24f : (LocalHitPosCm.Y > 18.f ? 0.80f : 1.0f);
		const float BiasR = (LocalHitPosCm.Y > 18.f) ? 1.24f : (LocalHitPosCm.Y < -18.f ? 0.80f : 1.0f);
		const float BaseFemur = FMath::Clamp(0.62f * EffectiveDV * BeltFemurFactor, 0.4f, 18.f);
		OutFemurL = BaseFemur * BiasL;
		OutFemurR = BaseFemur * BiasR;
		OutTibiaTI = FMath::Clamp(0.088f * EffectiveDV * BeltTibiaFactor, 0.08f, 2.6f);
	};

	float HIC = 0.f, HeadG = 0.f, Nij = 0.f, NeckNm = 0.f;
	float ChestMm = 0.f, PelvisKN = 0.f, FemurL = 0.f, FemurR = 0.f, TibiaTI = 0.f;
	ComputeBiomech(bSeatbelt, HIC, HeadG, Nij, NeckNm, ChestMm, PelvisKN, FemurL, FemurR, TibiaTI);

	float HypoHIC = 0.f, Tmp1 = 0.f, Tmp2 = 0.f, Tmp3 = 0.f, Tmp4 = 0.f, Tmp5 = 0.f, Tmp6 = 0.f, Tmp7 = 0.f, Tmp8 = 0.f;
	ComputeBiomech(!bSeatbelt, HypoHIC, Tmp1, Tmp2, Tmp3, Tmp4, Tmp5, Tmp6, Tmp7, Tmp8);

	bHasRecordedImpact = true;
	bLastImpactBelted = bSeatbelt;
	LastImpactHIC15 = HIC;
	LastHypotheticalHIC15 = HypoHIC;

	// 更新瞬时波形尖峰
	const float SpikeG = FMath::Clamp(HeadG * 0.45f, CurrentTotalG, 65.f);
	PeakTotalG = FMath::Max(PeakTotalG, SpikeG);
	HeadPeakG = FMath::Max(HeadPeakG, HeadG);
	PeakNeckMomentNm = FMath::Max(PeakNeckMomentNm, NeckNm);
	PeakLeftFemurKN = FMath::Max(PeakLeftFemurKN, FemurL);
	PeakRightFemurKN = FMath::Max(PeakRightFemurKN, FemurR);
	if (AccelHistoryG.Num() == HistoryMaxCount)
	{
		AccelHistoryG.RemoveAt(0, 1, EAllowShrinking::No);
		AccelHistoryG.Add(SpikeG);
	}

	const float FemurMax = FMath::Max(FemurL, FemurR);
	const float Vals[6] = { HIC, Nij, ChestMm, PelvisKN, FemurMax, TibiaTI };
	for (int32 i = 0; i < 6; ++i)
	{
		Channels[i].CurrentValue = FMath::Max(Channels[i].CurrentValue, Vals[i]);
		Channels[i].PeakValue = FMath::Max(Channels[i].PeakValue, Vals[i]);
		RecomputeChannelStatus(Channels[i]);
	}
	RefreshMaxAIS();

	// 瞬态假人剧烈甩动
	const float LeanSign = (Side.Contains(TEXT("追尾"))) ? 1.0f : -1.0f;
	DummyLeanPitchDeg = FMath::Clamp(LeanSign * (bSeatbelt ? 16.f : 34.f), -34.f, 24.f);

	if (bNewEvent)
	{
		const FString Title = FString::Printf(TEXT("%s · %s"), *Side, bSeatbelt ? TEXT("已系安全带") : TEXT("未系安全带!"));
		const FString Detail = FString::Printf(TEXT("ΔV=%.1fkm/h HIC15=%.0f 胸%.1fmm 股骨%.1fkN"),
			DeltaVMs * 3.6f, HIC, ChestMm, FemurMax);
		PushEvent(Title, Detail, MaxAIS);
	}

	UE_LOG(LogTemp, Log, TEXT("[KeMuSanInjury] impact side=%s belted=%d dv=%.2f hic=%.1f hypo_hic=%.1f head_g=%.1f nij=%.2f chest_mm=%.1f pelvis_kn=%.1f femur_l=%.1f femur_r=%.1f tibia=%.2f max_ais=%d"),
		*Side, bSeatbelt ? 1 : 0, DeltaVMs, HIC, HypoHIC, HeadG, Nij, ChestMm, PelvisKN, FemurL, FemurR, TibiaTI, MaxAIS);
}

void UDummyInjurySensorComponent::RecordPedestrianImpact(
	float CarSpeedKmh,
	EVehicleBodyGroup BodyGroup,
	const FString& VehicleName)
{
	const float Now = GetNowSec();
	if (Now - LastPedEventSec < 1.5f)
	{
		return;
	}
	LastPedEventSec = Now;

	const float Spd = FMath::Max(4.f, CarSpeedKmh);
	const bool bHighFlatFront = (BodyGroup == EVehicleBodyGroup::HeavyTruck ||
		BodyGroup == EVehicleBodyGroup::LargeBus ||
		BodyGroup == EVehicleBodyGroup::MilitaryTruck);

	FPedestrianInjuryReport& R = PedestrianReport;
	R.bTriggered = true;
	R.ImpactSpeedKmh = Spd;
	R.TriggerTimeSeconds = Now;
	R.VehicleTypeName = VehicleName;

	// 物理差异化：低杠轿车先撞小腿抛起撞头；高平头重卡/大客直撞胸腹与头部
	if (bHighFlatFront)
	{
		R.HeadHIC15 = FMath::Clamp(1.65f * Spd * Spd, 80.f, 4800.f);
		R.ChestMm = FMath::Clamp(1.55f * Spd, 10.f, 88.f);
		R.PelvisKN = FMath::Clamp(0.24f * Spd, 1.4f, 14.5f);
		R.TibiaTI = FMath::Clamp(0.032f * Spd, 0.25f, 2.2f);
		R.SurvivalProbPct = FMath::Clamp(100.f - FMath::Pow(Spd / 38.f, 2.1f) * 65.f, 5.f, 98.f);
	}
	else
	{
		R.HeadHIC15 = FMath::Clamp(1.05f * Spd * Spd, 40.f, 3800.f);
		R.ChestMm = FMath::Clamp(0.95f * Spd, 6.f, 70.f);
		R.PelvisKN = FMath::Clamp(0.15f * Spd, 0.9f, 11.0f);
		R.TibiaTI = FMath::Clamp(0.055f * Spd, 0.35f, 2.8f);
		R.SurvivalProbPct = FMath::Clamp(100.f - FMath::Pow(Spd / 50.f, 2.2f) * 60.f, 12.f, 99.f);
	}

	R.HeadAIS = EvalHeadAIS(R.HeadHIC15);
	R.ChestAIS = EvalChestAIS(R.ChestMm);
	R.PelvisAIS = EvalPelvisAIS(R.PelvisKN);
	R.LegAIS = EvalTibiaAIS(R.TibiaTI);
	R.MaxAIS = FMath::Max(FMath::Max(R.HeadAIS, R.ChestAIS), FMath::Max(R.PelvisAIS, R.LegAIS));
	R.Summary = bHighFlatFront
		? FString::Printf(TEXT("平头大车直撞胸腹与头部 · 生存率估算 %.0f%%"), R.SurvivalProbPct)
		: FString::Printf(TEXT("轿车先撞小腿后抛起撞头 · 生存率估算 %.0f%%"), R.SurvivalProbPct);

	PushEvent(
		FString::Printf(TEXT("撞击斑马线行人 (%.0fkm/h)"), Spd),
		FString::Printf(TEXT("行人 HIC15=%.0f 胫骨TI=%.2f AIS %d"), R.HeadHIC15, R.TibiaTI, R.MaxAIS),
		FMath::Max(2, R.MaxAIS));

	UE_LOG(LogTemp, Log, TEXT("[KeMuSanInjury] pedestrian_impact speed_kmh=%.1f heavy=%d head_hic=%.1f chest_mm=%.1f pelvis_kn=%.1f tibia_ti=%.2f max_ais=%d survival=%.1f"),
		Spd, bHighFlatFront ? 1 : 0, R.HeadHIC15, R.ChestMm, R.PelvisKN, R.TibiaTI, R.MaxAIS, R.SurvivalProbPct);
}

bool UDummyInjurySensorComponent::HasRecentSevereInjury(float WindowSec) const
{
	const float Now = GetNowSec();
	return (MaxAIS >= 2 && (Now - LastSevereTimeSec) <= WindowSec) ||
		(PedestrianReport.bTriggered && (Now - PedestrianReport.TriggerTimeSeconds) <= WindowSec);
}

FString UDummyInjurySensorComponent::GetPrimaryInjuryRegionName() const
{
	int32 BestAIS = 0;
	FString BestName = TEXT("无明显损伤");
	float BestRatio = 0.f;
	for (const FDummySensorChannel& Ch : Channels)
	{
		const float Ratio = Ch.PeakValue / FMath::Max(0.01f, Ch.CriticalThreshold);
		if (Ch.AISLevel > BestAIS || (Ch.AISLevel == BestAIS && Ch.AISLevel > 0 && Ratio > BestRatio))
		{
			BestAIS = Ch.AISLevel;
			BestRatio = Ratio;
			BestName = Ch.DisplayName;
		}
	}
	return BestName;
}

FLinearColor UDummyInjurySensorComponent::GetAISColor(int32 AIS)
{
	switch (AIS)
	{
	case 0:  return FLinearColor(0.22f, 0.90f, 0.42f, 1.0f); // 翠绿
	case 1:  return FLinearColor(0.98f, 0.86f, 0.20f, 1.0f); // 明黄
	case 2:  return FLinearColor(1.00f, 0.56f, 0.14f, 1.0f); // 亮橙
	case 3:  return FLinearColor(0.98f, 0.24f, 0.20f, 1.0f); // 鲜红
	default: return FLinearColor(0.76f, 0.12f, 0.46f, 1.0f); // 深紫红(AIS 4-5)
	}
}

const TCHAR* UDummyInjurySensorComponent::GetAISLabel(int32 AIS)
{
	switch (AIS)
	{
	case 0:  return TEXT("正常");
	case 1:  return TEXT("轻伤");
	case 2:  return TEXT("中度");
	case 3:  return TEXT("重伤");
	case 4:  return TEXT("危重");
	default: return TEXT("极危");
	}
}
