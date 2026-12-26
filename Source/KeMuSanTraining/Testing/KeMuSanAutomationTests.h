// 科目三统一输入注入辅助与自动化测试驱动模块
// 将所有命令行驱动的自动化回归逻辑从 GameMode / PlayerController / ExamController 中彻底剥离，
// 并使用 UE 5.7 推荐的 FInputKeyEventArgs::CreateSimulated 接口，消除全部 C4996 弃用警告。
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "InputCoreTypes.h"
#include "KeMuSanAutomationTests.generated.h"

class APlayerController;
class AKeMuSanGameMode;
class AKeMuSanPlayerController;
class AExamController;
class AKeMuSanPawn;
class AAICar;
class ACameraActor;
class UBoxComponent;

namespace KeMuSanInput
{
	// 使用 UE 5.7 FInputKeyEventArgs::CreateSimulated 通过正式 PlayerInput 队列注入真实按键
	bool InjectKey(APlayerController* PC, const FKey& Key, EInputEvent EventType, float AmountDepressed = -1.f);
}

namespace KeMuSanTests
{
	// 路线几何、连续性、实体碰撞间隙及掉头夹具回归（-test-route-geometry）
	void RunRouteGeometryTest(AExamController* EC);
}

// 挂在 AKeMuSanPlayerController 上的测试驱动组件：负责输入链、F1/F2 启动、存档/重载验证
UCLASS()
class KEMUSANTRAINING_API UKeMuSanPCTestDriver : public UActorComponent
{
	GENERATED_BODY()

public:
	UKeMuSanPCTestDriver();

	void InitializeFromCommandLine();
	void TickDriver(float DeltaSeconds);
	bool HasActiveTest() const
	{
		return bInputChainTesting || bExamStartTesting || bArchiveTesting || bArchiveReloadTesting;
	}

private:
	void TickInputChainTest(float DeltaSeconds);
	void TickExamStartTest(float DeltaSeconds);
	void TickArchiveTest(float DeltaSeconds);
	void TickArchiveReloadTest(float DeltaSeconds);
	void ArchiveTestResult(const TCHAR* Marker, bool bPassed);
	void RequestArchiveScreenshot(const TCHAR* Name);

	AKeMuSanPlayerController* GetOwnerPC() const;
	AKeMuSanGameMode* GetGM() const;
	AExamController* GetEC() const;
	AKeMuSanPawn* GetCar() const;

	// ---- 输入链回归（-test-input-chain）----
	bool bInputChainTesting = false;
	float InputChainTimer = 0.f;
	int32 InputChainStep = 0;
	int32 InputChainSubStep = 0;
	int32 InputChainFailures = 0;
	float InputChainJourneyTimer = 0.f;
	FVector InputChainStartLocation = FVector::ZeroVector;
	UPROPERTY() AActor* InputCrashObstacle = nullptr;
	UPROPERTY() ACameraActor* InputCrashCamera = nullptr;
	float InputCrashStartTime = 0.f;
	float InputCrashWheelStart = 0.f;
	float InputCrashDent = 0.f;
	FString InputShotDir;

	// ---- 独立考试启动验证（-test-exam-start=manual/auto）----
	bool bExamStartTesting = false;
	FString ExamStartTarget;
	int32 ExamStartStep = 0;
	float ExamStartTimer = 0.f;

	// ---- 存档与错题分析验证（-test-archive-analysis / -test-archive-reload）----
	bool bArchiveTesting = false;
	bool bArchiveReloadTesting = false;
	int32 ArchiveTestStep = 0;
	float ArchiveTestTimer = 0.f;
	FString ArchiveTestId;
	FString ArchiveTestShotDir;
	double ArchivePreviousWallTime = 0.0;
	float ArchivePauseWorldTime = 0.f;
	FVector ArchivePauseLocation = FVector::ZeroVector;
};

// 挂在 AKeMuSanGameMode 上的测试驱动组件：负责实机展示截图与车辆物理/碰撞/形变/翻覆验证
UCLASS()
class KEMUSANTRAINING_API UKeMuSanGMTestDriver : public UActorComponent
{
	GENERATED_BODY()

public:
	UKeMuSanGMTestDriver();

	void InitializeFromCommandLine();
	void TickDriver(float DeltaSeconds);

private:
	void TickShowcaseCapture(float DeltaSeconds);
	void TickPhysicsVerification(float DeltaSeconds);
	void TickWorldWeatherVfxVerification(float DeltaSeconds);
	void TickFunElementsVerification(float DeltaSeconds);
	void TickSightPointsVerification(float DeltaSeconds);
	void TickCockpitModelsVerification(float DeltaSeconds);
	void TickDummyInjuryVerification(float DeltaSeconds);

	AKeMuSanGameMode* GetOwnerGM() const;

	// ---- 实机展示截图（-capture-showcase）----
	bool bShowcaseCapturing = false;
	int32 ShowcasePhase = 0;
	float ShowcaseTimerSec = 0.f;
	FVector ShowcaseStartLoc = FVector::ZeroVector;
	FVector ShowcaseStopLoc = FVector::ZeroVector;
	bool bShot1Ok = false;
	bool bShot2Ok = false;
	bool bShot3Ok = false;
	bool bShot4aOk = false;
	bool bShot4bOk = false;
	bool bShot5Ok = false;
	bool bShot6Ok = false;

	// ---- 物理碰撞/凹陷/翻覆回归（-test-vehicle-physics）----
	bool bPhysicsVerification = false;
	int32 PhysicsCase = -1;
	int32 PhysicsFailures = 0;
	float PhysicsTime = 0.f;
	float PhysicsPeakSpeed = 0.f;
	float PhysicsPeakAngular = 0.f;
	float LightImpactSpeed = 0.f;
	float LightDent = 0.f;
	float PhysicsMinUp = 1.f;
	float PhysicsMaxRoll = 0.f;
	bool bRollShot = false;
	bool bCornerStarted = false;
	bool bPlayerImpactStarted = false;
	bool bDamageShot = false;
	UPROPERTY() ACameraActor* TestCamera = nullptr;
	FString DamageScreenshotDir;
	UPROPERTY() AAICar* PhysicsA = nullptr;
	UPROPERTY() AAICar* PhysicsB = nullptr;
	FVector PhysicsOrigin = FVector::ZeroVector;
	FString PhysicsScreenshot;

	// ---- 多天气/大世界/多关节路人/碰撞爆炸专项验证（-verify-world-weather-vfx）----
	bool bWorldWeatherVfxTesting = false;
	int32 WorldTestStep = 0;
	float WorldTestTimer = 0.f;
	int32 WorldTestFailures = 0;
	FString WorldTestShotDir;
	UPROPERTY() TArray<AActor*> WorldTestActors;
	UPROPERTY() AAICar* ExplosionCar = nullptr;

	// ---- 趣味元素与活态世界专项验证（-verify-fun-elements）----
	bool bFunElementsTesting = false;
	int32 FunTestStep = 0;
	float FunTestTimer = 0.f;
	float FunTurboEmitAccum = 0.f;
	int32 FunTestFailures = 0;
	FString FunTestShotDir;
	float FunStartFerrisDeg = 0.f;
	float FunStartCruiseDistM = 0.f;
	float FunStartBalloonClock = 0.f;

	// ---- 驾校看点精准几何对齐与雨天雨刮器验证（-verify-sight-points）----
	bool bSightPointsTesting = false;
	int32 SightTestStep = 0;
	float SightTestTimer = 0.f;
	int32 SightTestFailures = 0;
	FString SightTestShotDir;
	float SightWiperMinDeg = 999.f;
	float SightWiperMaxDeg = -999.f;

	// ---- 实车座舱 A柱/3D后视镜/多车型视角车距与旋钮拨杆验证（-verify-cockpit-models）----
	bool bCockpitModelsTesting = false;
	int32 CockpitTestStep = 0;
	float CockpitTestTimer = 0.f;
	int32 CockpitTestFailures = 0;
	FString CockpitTestShotDir;
	FVector2D VwStopLineProj = FVector2D::ZeroVector;
	FVector VwCamLocCache = FVector::ZeroVector;
	float VwFovCache = 0.f;
	float BusDriveStartX = 0.f;
	UPROPERTY() ACameraActor* CockpitExtCam = nullptr;

	// ---- 假人生物力学传感器与行人伤情验证（-test-dummy-injury）----
	bool bDummyInjuryTesting = false;
	int32 DummyTestStep = 0;
	float DummyTestTimer = 0.f;
	int32 DummyTestFailures = 0;
	FString DummyTestShotDir;
	float DummyBeltedHIC = 0.f;
	float DummyBeltedChest = 0.f;
	int32 DummyBeltedAIS = 0;
	UPROPERTY() AActor* DummyCrashWall = nullptr;
	UPROPERTY() class APedestrian* DummyTestPed = nullptr;
	UPROPERTY() ACameraActor* DummyExtCam = nullptr;
};
