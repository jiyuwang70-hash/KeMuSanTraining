// 科目三玩家控制器：挡位 / 灯光模拟答案 / 开始暂停重考 / 学员档案交互
// 所有自动化测试驱动逻辑已抽离至 UKeMuSanPCTestDriver。
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "ExamTypes.h"
#include "KeMuSanPlayerController.generated.h"

class AKeMuSanGameMode;
class AExamController;
class AKeMuSanPawn;
class UKeMuSanPCTestDriver;
struct FKey;

UCLASS()
class KEMUSANTRAINING_API AKeMuSanPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AKeMuSanPlayerController();

	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;
	virtual void Tick(float DeltaSeconds) override;

	void GearKey(int32 GearIndex);
	void AnswerKey(int32 Answer);
	void HandleGearKey(FKey Key);
	void HandleAnswerKey(FKey Key);

	void ConfirmPressed();
	void PausePressed();
	void FreePracticePressed();
	void ManualExamPressed();       // F1
	void AutoExamPressed();         // F2
	void HistoryRecordPressed();    // F3（学员档案与错题分析）
	void CycleWeatherPressed();     // F4（晴/雨/雪/浓雾黄昏动态切换）
	void CycleTimeOfDayPressed();   // F5（午后/日落/霓虹深夜/清晨/自动昼夜循环）
	void CyclePaintPressed();       // C（6款原厂精品车漆切换）
	void CycleRadioPressed();       // P（44.1kHz 复古电台频道切换）
	void ToggleCoachTipsPressed();  // G（毒舌/幽默老教练弹幕开关）
	void ToggleSightPointsPressed();// X（驾校看点三态循环：关/标点/标点+口诀详解）
	void CycleVehicleModelPressed();// U（切换一汽-大众 / 东风悦达起亚 / 雪铁龙爱丽舍）
	void ToggleInjuryHudPressed();  // I（假人生物力学传感器伤情面板三态循环：关/紧凑/法医详单）
	void TurboBoostPressed();       // LeftShift 按下（仅自由练习模式激活）
	void TurboBoostReleased();      // LeftShift 松开
	void CloseHistoryPanel();
	void HistoryPreviousRecord();
	void HistoryNextRecord();
	void HistoryPreviousPage();
	void HistoryNextPage();
	int32 GetHistorySelectedIndex() const { return HistorySelectedIndex; }
	int32 GetHistoryPage() const { return HistorySelectedIndex / 5; }
	bool IsShowingHistoryDetails() const { return bHistoryDetails; }
	bool DidHistoryIntroducePause() const { return bHistoryIntroducedPause; }
	int32 GetHistoryDetailPage() const { return HistoryDetailPage; }

	void CycleGearOrMirror();       // Tab（调镜切换镜面；自动挡切换 N/R/D）
	void ToggleCameraPressed();     // V（座舱 / 追尾视角）
	void ToggleMirrorModePressed(); // T（后视镜校准模式）
	void MirrorUp();
	void MirrorDown();
	void MirrorLeft();
	void MirrorRight();

	AKeMuSanGameMode* GetGameMode() const;
	AExamController* GetExamController() const;
	AKeMuSanPawn* GetTrainingPawn() const;

protected:
	int32 LastGearValue = 0;
	bool bHistoryIntroducedPause = false;
	bool bHistoryDetails = false;
	int32 HistorySelectedIndex = 0;
	int32 HistoryDetailPage = 0;

	UPROPERTY()
	UKeMuSanPCTestDriver* TestDriver = nullptr;

	void MoveHistorySelection(int32 Delta);
};
