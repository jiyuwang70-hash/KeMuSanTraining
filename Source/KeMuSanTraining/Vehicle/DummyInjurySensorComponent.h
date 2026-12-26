// 车载撞击假人 & 车外行人多通道生物力学传感器仿真组件
// 参考 C-NCAP / Euro-NCAP / FMVSS 208 与 Hybrid III 50% 男性假人传感通道简化建模，
// 响应驾驶操作失误（未系安全带急刹、重刹、猛打方向侧滑、飞跃重落地）与真实碰撞/侧翻/撞行人。
// 注：仅用于教学安全演示，不构成医疗诊断或真实碰撞认证。
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ExamTypes.h"
#include "DummyInjurySensorComponent.generated.h"

// 车内假人 6 个解剖传感通道
UENUM(BlueprintType)
enum class EDummySensorRegion : uint8
{
	Head       = 0 UMETA(DisplayName = "头部"),
	Neck       = 1 UMETA(DisplayName = "颈部"),
	Chest      = 2 UMETA(DisplayName = "胸部"),
	Pelvis     = 3 UMETA(DisplayName = "骨盆"),
	Femur      = 4 UMETA(DisplayName = "股骨"),
	TibiaSpine = 5 UMETA(DisplayName = "胫骨/脊柱")
};

// 单个传感通道实时与峰值读数
USTRUCT(BlueprintType)
struct FDummySensorChannel
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) EDummySensorRegion Region = EDummySensorRegion::Head;
	UPROPERTY(BlueprintReadOnly) FString DisplayName;
	UPROPERTY(BlueprintReadOnly) FString MetricName;
	UPROPERTY(BlueprintReadOnly) FString Unit;
	UPROPERTY(BlueprintReadOnly) float CurrentValue = 0.f;
	UPROPERTY(BlueprintReadOnly) float PeakValue = 0.f;
	UPROPERTY(BlueprintReadOnly) float WarningThreshold = 1.f;
	UPROPERTY(BlueprintReadOnly) float CriticalThreshold = 2.f;
	// 简明创伤定级（0=无伤 1=轻伤 2=中度 3=重伤 4=危重 5=极危重）
	UPROPERTY(BlueprintReadOnly) int32 AISLevel = 0;
	UPROPERTY(BlueprintReadOnly) FString Diagnosis;
};

// 车外骨骼行人 4 通道碰撞伤情报告
USTRUCT(BlueprintType)
struct FPedestrianInjuryReport
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) bool bTriggered = false;
	UPROPERTY(BlueprintReadOnly) float ImpactSpeedKmh = 0.f;
	UPROPERTY(BlueprintReadOnly) float TriggerTimeSeconds = -999.f;
	UPROPERTY(BlueprintReadOnly) FString VehicleTypeName;
	UPROPERTY(BlueprintReadOnly) float HeadHIC15 = 0.f;
	UPROPERTY(BlueprintReadOnly) float ChestMm = 0.f;
	UPROPERTY(BlueprintReadOnly) float PelvisKN = 0.f;
	UPROPERTY(BlueprintReadOnly) float TibiaTI = 0.f;
	UPROPERTY(BlueprintReadOnly) int32 HeadAIS = 0;
	UPROPERTY(BlueprintReadOnly) int32 ChestAIS = 0;
	UPROPERTY(BlueprintReadOnly) int32 PelvisAIS = 0;
	UPROPERTY(BlueprintReadOnly) int32 LegAIS = 0;
	UPROPERTY(BlueprintReadOnly) int32 MaxAIS = 0;
	UPROPERTY(BlueprintReadOnly) float SurvivalProbPct = 100.f;
	UPROPERTY(BlueprintReadOnly) FString Summary;
};

// 伤情触发事件记录（最新在前）
USTRUCT(BlueprintType)
struct FInjuryEventEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) float TimeSeconds = 0.f;
	UPROPERTY(BlueprintReadOnly) FString Title;
	UPROPERTY(BlueprintReadOnly) FString Detail;
	UPROPERTY(BlueprintReadOnly) int32 SeverityAIS = 0;
};

UCLASS(ClassGroup=(KeMuSan), meta=(BlueprintSpawnableComponent))
class KEMUSANTRAINING_API UDummyInjurySensorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDummyInjurySensorComponent();

	// 重置所有 6 通道峰值、AIS、G 曲线、事件日志与行人报告
	void ResetAll();

	// 每帧采样车辆局部三轴加速度与操作失误负荷
	void SampleKinematics(
		float DT,
		const FVector& WorldVelMs,
		const FTransform& CarTransform,
		bool bSeatbelt,
		bool bSkidding,
		bool bOverturned,
		float BrakeInput);

	// 真实撞击时按碰撞方位、速度变化量、安全带与车重结算 6 通道创伤
	void RecordCollisionImpact(
		const FVector& LocalHitPosCm,
		const FVector& LocalImpulseDir,
		float DeltaVMs,
		bool bSeatbelt,
		bool bIsHeavyVehicle);

	// 撞击斑马线骨骼行人时结算 4 通道行人伤情（区分低杠轿车与高平头大车）
	void RecordPedestrianImpact(
		float CarSpeedKmh,
		EVehicleBodyGroup BodyGroup,
		const FString& VehicleName);

	// 数据查询接口
	const TArray<FDummySensorChannel>& GetChannels() const { return Channels; }
	const FDummySensorChannel& GetChannel(EDummySensorRegion Region) const;
	int32 GetMaxAIS() const { return MaxAIS; }
	float GetCurrentTotalG() const { return CurrentTotalG; }
	float GetPeakTotalG() const { return PeakTotalG; }
	float GetPeakLongG() const { return PeakLongG; }
	float GetCurrentLongG() const { return CurrentLongG; }
	float GetCurrentLatG() const { return CurrentLatG; }
	float GetCurrentVertG() const { return CurrentVertG; }
	float GetLeftFemurKN() const { return PeakLeftFemurKN; }
	float GetRightFemurKN() const { return PeakRightFemurKN; }
	float GetHeadPeakG() const { return HeadPeakG; }
	float GetNeckMomentNm() const { return PeakNeckMomentNm; }
	float GetLastImpactTimeSec() const { return LastImpactTimeSec; }
	float GetLastSevereTimeSec() const { return LastSevereTimeSec; }
	float GetLastImpactHIC15() const { return LastImpactHIC15; }
	float GetLastHypotheticalHIC15() const { return LastHypotheticalHIC15; }
	bool WasLastImpactBelted() const { return bLastImpactBelted; }
	bool HasRecordedImpact() const { return bHasRecordedImpact; }
	const FString& GetLastImpactSide() const { return LastImpactSide; }
	float GetDummyLeanPitchDeg() const { return DummyLeanPitchDeg; }
	float GetDummyLeanRollDeg() const { return DummyLeanRollDeg; }
	const TArray<float>& GetAccelHistoryG() const { return AccelHistoryG; }
	const TArray<FInjuryEventEntry>& GetEventLogs() const { return EventLogs; }
	const FPedestrianInjuryReport& GetPedestrianReport() const { return PedestrianReport; }

	bool HasRecentSevereInjury(float WindowSec = 5.0f) const;
	FString GetPrimaryInjuryRegionName() const;

	// AIS 等级统一配色与中文标签
	static FLinearColor GetAISColor(int32 AIS);
	static const TCHAR* GetAISLabel(int32 AIS);

private:
	void InitChannels();
	void RecomputeChannelStatus(FDummySensorChannel& Ch);
	void RefreshMaxAIS();
	void PushEvent(const FString& Title, const FString& Detail, int32 SeverityAIS);
	float GetNowSec() const;

	static int32 EvalHeadAIS(float HIC15);
	static int32 EvalNeckAIS(float Nij);
	static int32 EvalChestAIS(float DeflMm);
	static int32 EvalPelvisAIS(float ForceKN);
	static int32 EvalFemurAIS(float ForceKN);
	static int32 EvalTibiaAIS(float TibiaIndex);
	static FString DiagnoseRegion(EDummySensorRegion Region, int32 AIS, bool bSeatbeltHint);

	UPROPERTY() TArray<FDummySensorChannel> Channels;
	UPROPERTY() TArray<FInjuryEventEntry> EventLogs;
	UPROPERTY() FPedestrianInjuryReport PedestrianReport;

	TArray<float> AccelHistoryG;
	static constexpr int32 HistoryMaxCount = 80;

	bool bHasPrevVel = false;
	FVector PrevWorldVelMs = FVector::ZeroVector;
	FVector FilteredAccelG = FVector::ZeroVector;

	float CurrentLongG = 0.f;
	float CurrentLatG = 0.f;
	float CurrentVertG = 0.f;
	float CurrentTotalG = 0.f;
	float PeakTotalG = 0.f;
	float PeakLongG = 0.f;
	float HeadPeakG = 0.f;
	float PeakNeckMomentNm = 0.f;
	float PeakLeftFemurKN = 0.f;
	float PeakRightFemurKN = 0.f;
	int32 MaxAIS = 0;

	// 假人实时惯性俯仰/侧倾角（供 3D 假人骨骼动画驱动）
	float DummyLeanPitchDeg = 0.f;
	float DummyLeanRollDeg = 0.f;

	// 最近一次碰撞对比信息
	bool bHasRecordedImpact = false;
	bool bLastImpactBelted = false;
	float LastImpactHIC15 = 0.f;
	float LastHypotheticalHIC15 = 0.f;
	float LastImpactTimeSec = -999.f;
	float LastSevereTimeSec = -999.f;
	FString LastImpactSide;

	// 节流时间戳（防止物理多帧重复刷屏）
	float LastHardBrakeEventSec = -999.f;
	float LastSkidEventSec = -999.f;
	float LastRollEventSec = -999.f;
	float LastVertEventSec = -999.f;
	float LastCollisionEventSec = -999.f;
	float LastCollisionDeltaV = 0.f;
	float LastPedEventSec = -999.f;
};
