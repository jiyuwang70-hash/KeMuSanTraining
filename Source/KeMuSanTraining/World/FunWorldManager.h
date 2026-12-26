// 活态大世界地标与趣味互动总控：
//   1. F5 昼夜时段与霓虹夜景管理（午后/日落/深夜/清晨/自动流转）
//   2. 52m 滨江观景摩天轮“江城之眼”（16 个反旋水平彩色轿厢 + 霓虹流光）
//   3. 湿地湖畔 5 只彩色热气球编队（起伏旋转 + 夜晚暖橙火光）
//   4. 2 艘大江双层观光游轮（桥北/桥南分航道巡航，零穿模大桥）
//   5. 2 处高空龙门架电子眼超速闪光抓拍（快门音效 + 纪念卡，不乱扣考试分）
//   6. 东岸滨江特技飞跃跳台（实心斜坡 + 滞空时长与飞跃距离播报）
//   7. 毒舌/幽默老教练副驾吐槽弹幕（G 键开关，传统自动化测试自动静默）
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ExamTypes.h"
#include "VehicleModelCatalog.h"
#include "FunWorldManager.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class UPointLightComponent;
class UMaterialInstanceDynamic;
class AKeMuSanPawn;
class ARoadBuilder;
class ABeeper;
class AWeatherManager;

USTRUCT()
struct FFunFerrisGondola
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<USceneComponent> Pivot = nullptr;

	float BaseAngleRad = 0.f;
};

USTRUCT()
struct FFunBalloon
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<USceneComponent> Root = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> GlowMat = nullptr;

	FVector BaseLocCm = FVector::ZeroVector;
	float Phase = 0.f;
	float HoverAmpCm = 240.f;
	float SpinSpeedDegS = 6.f;
};

USTRUCT()
struct FFunCruiseShip
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<USceneComponent> Root = nullptr;

	float LaneXCm = 83500.f;
	float MinYCm = 5500.f;
	float MaxYCm = 54000.f;
	float CurYCm = 12000.f;
	float Dir = 1.f;
	float SpeedCmS = 680.f;
};

USTRUCT()
struct FFunSpeedGate
{
	GENERATED_BODY()

	float GateXCm = 24000.f;
	float HalfSpanYCm = 780.f;
	float PrevCarXCm = 0.f;
	bool bHasPrev = false;
	float Cooldown = 0.f;
	float FlashTimer = 0.f;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> FlashLight = nullptr;
};

UCLASS()
class KEMUSANTRAINING_API AFunWorldManager : public AActor
{
	GENERATED_BODY()

public:
	AFunWorldManager();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	static AFunWorldManager* Get(UWorld* World);

	// ---- 昼夜时段 ----
	void SetTimeOfDay(ETimeOfDay NewTime, bool bLog = true);
	void CycleTimeOfDay();
	ETimeOfDay GetTimeOfDay() const { return CurrentTimeOfDay; }
	const TCHAR* GetTimeOfDayName() const { return TimeOfDayDisplayName(CurrentTimeOfDay); }
	float GetDynamicHour() const { return DynamicHour; }
	bool IsNightVisual() const;

	// ---- 车载复古电台 ----
	void CycleRadioChannel();
	void SetRadioChannel(int32 Channel);
	int32 GetRadioChannel() const { return RadioChannel; }
	const TCHAR* GetRadioChannelName() const;

	// ---- 老教练幽默弹幕 ----
	void ToggleCoachTips();
	bool IsCoachTipsEnabled() const { return bCoachEnabled && !bSuppressVisualPopups; }
	void PushCoachTip(const FString& Message, bool bBypassCooldown = false);
	const FString& GetActiveCoachMessage() const { return ActiveCoachMessage; }
	float GetCoachMessageAlpha() const;
	int32 GetCoachMessageCount() const { return CoachMessageCount; }

	// ---- 电子眼抓拍与飞跃跳台查询 ----
	int32 GetSpeedCamTriggerCount() const { return SpeedCamTriggerCount; }
	float GetSpeedCamFlashAlpha() const { return FMath::Clamp(ScreenFlashTimer / 0.24f, 0.f, 1.f); }
	const FString& GetLastSpeedCamBanner() const { return LastSpeedCamBanner; }
	float GetSpeedCamBannerAlpha() const;
	float GetBestJumpDistanceM() const { return BestJumpDistanceM; }
	float GetLastJumpDistanceM() const { return LastJumpDistanceM; }
	float GetLastJumpAirTimeS() const { return LastJumpAirTimeS; }

	// ---- 活态地标状态（供测试断言） ----
	float GetFerrisWheelAngleDeg() const { return FerrisAngleDeg; }
	float GetBalloonHoverClock() const { return WorldClock; }
	float GetCruiseTotalDistanceM() const { return CruiseTotalDistanceM; }

	// ---- 外部事件通知 ----
	void NotifyPaintChanged(const TCHAR* PaintName);
	void NotifyWeatherChanged(EWeatherType Weather);
	void NotifySightPointModeChanged(int32 Mode);
	void NotifyVehicleModelChanged(const FVehicleModelProfile& Profile);
	void NotifyExplosion();
	void ForceSpeedCamDemo(AKeMuSanPawn* Car, float DemoSpeedKmh);

protected:
	UPROPERTY()
	USceneComponent* Root = nullptr;

	UPROPERTY()
	USceneComponent* FerrisHub = nullptr;

	UPROPERTY()
	TArray<FFunFerrisGondola> FerrisGondolas;

	UPROPERTY()
	TArray<UMaterialInstanceDynamic*> FerrisNeonMats;

	UPROPERTY()
	TArray<FFunBalloon> Balloons;

	UPROPERTY()
	TArray<FFunCruiseShip> CruiseShips;

	UPROPERTY()
	TArray<FFunSpeedGate> SpeedGates;

	UPROPERTY()
	TArray<UMaterialInstanceDynamic*> NightGlowMats;

	ETimeOfDay CurrentTimeOfDay = ETimeOfDay::Afternoon;
	float DynamicHour = 14.5f;
	float AutoCycleSyncAccum = 0.f;
	int32 RadioChannel = 0;

	bool bCoachEnabled = true;
	bool bSuppressVisualPopups = false;
	FString ActiveCoachMessage;
	float CoachMessageTimer = 0.f;
	float CoachMessageDuration = 4.2f;
	float CoachGlobalCooldown = 0.f;
	int32 CoachMessageCount = 0;
	TMap<FName, float> EventCooldowns;

	float ScreenFlashTimer = 0.f;
	FString LastSpeedCamBanner;
	float SpeedCamBannerTimer = 0.f;
	int32 SpeedCamTriggerCount = 0;

	float FerrisAngleDeg = 0.f;
	float WorldClock = 0.f;
	float CruiseTotalDistanceM = 0.f;

	// 特技飞跃跟踪
	bool bAirborne = false;
	float AirborneTime = 0.f;
	FVector JumpStartLocCm = FVector::ZeroVector;
	float BestJumpDistanceM = 0.f;
	float LastJumpDistanceM = 0.f;
	float LastJumpAirTimeS = 0.f;

	UStaticMesh* CubeMesh = nullptr;
	UStaticMesh* CylMesh = nullptr;
	UStaticMesh* SphereMesh = nullptr;
	UStaticMesh* ConeMesh = nullptr;

	UPROPERTY()
	ARoadBuilder* CachedRoadBuilder = nullptr;
	UPROPERTY()
	ABeeper* CachedBeeper = nullptr;
	UPROPERTY()
	AWeatherManager* CachedWeather = nullptr;

	void ResolveRefs();
	void BuildFerrisWheel();
	void BuildHotAirBalloons();
	void BuildCruiseShips();
	void BuildSpeedCamGates();
	void BuildStuntRamp();
	void UpdateLandmarks(float Dt);
	void UpdateSpeedCams(float Dt, AKeMuSanPawn* Car);
	void UpdateJumpTracker(float Dt, AKeMuSanPawn* Car);
	void UpdateCoachMonitor(float Dt, AKeMuSanPawn* Car);
	void UpdateNightGlows();
	bool TryPushCategoryTip(FName Key, const FString& Msg, float CooldownS);

	UStaticMeshComponent* AddMeshChild(USceneComponent* Parent, UStaticMesh* Mesh, const FVector& RelLocCm,
		const FVector& Scale, const FRotator& RelRot, const FLinearColor& Color,
		bool bEmissive = false, float EmissiveBoost = 0.f, bool bTrackNightGlow = false);
};
