#include "KeMuSanPlayerController.h"

#include "Components/InputComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerInput.h"

#include "ExamController.h"
#include "ExamSaveGame.h"
#include "KeMuSanAutomationTests.h"
#include "KeMuSanGameMode.h"
#include "KeMuSanPawn.h"
#include "WeatherSystem.h"
#include "FunWorldManager.h"

AKeMuSanPlayerController::AKeMuSanPlayerController()
{
	bShowMouseCursor = false;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	TestDriver = CreateDefaultSubobject<UKeMuSanPCTestDriver>(TEXT("TestDriver"));
}

void AKeMuSanPlayerController::BeginPlay()
{
	Super::BeginPlay();

	// F1-F5 归游戏考试、档案、天气与昼夜控制，移除引擎默认调试绑定，避免触发线框/着色器复杂度视图
	if (PlayerInput)
	{
		PlayerInput->DebugExecBindings.RemoveAll([](const FKeyBind& Binding)
		{
			return Binding.Key == EKeys::F1 || Binding.Key == EKeys::F2 || Binding.Key == EKeys::F3 || Binding.Key == EKeys::F4 || Binding.Key == EKeys::F5;
		});
	}

	if (TestDriver)
	{
		TestDriver->InitializeFromCommandLine();
	}
}

void AKeMuSanPlayerController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (TestDriver)
	{
		TestDriver->TickDriver(DeltaSeconds);
	}
}

void AKeMuSanPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (!InputComponent)
	{
		return;
	}

	// 挡位（1-5、N、R）
	InputComponent->BindAction(TEXT("Gear1"), IE_Pressed, this, &AKeMuSanPlayerController::HandleGearKey);
	InputComponent->BindAction(TEXT("Gear2"), IE_Pressed, this, &AKeMuSanPlayerController::HandleGearKey);
	InputComponent->BindAction(TEXT("Gear3"), IE_Pressed, this, &AKeMuSanPlayerController::HandleGearKey);
	InputComponent->BindAction(TEXT("Gear4"), IE_Pressed, this, &AKeMuSanPlayerController::HandleGearKey);
	InputComponent->BindAction(TEXT("Gear5"), IE_Pressed, this, &AKeMuSanPlayerController::HandleGearKey);
	InputComponent->BindAction(TEXT("GearN"), IE_Pressed, this, &AKeMuSanPlayerController::HandleGearKey);
	InputComponent->BindAction(TEXT("GearR"), IE_Pressed, this, &AKeMuSanPlayerController::HandleGearKey);

	// 灯光模拟答案（与挡位共用数字键，按阶段分流）
	InputComponent->BindAction(TEXT("Answer1"), IE_Pressed, this, &AKeMuSanPlayerController::HandleAnswerKey);
	InputComponent->BindAction(TEXT("Answer2"), IE_Pressed, this, &AKeMuSanPlayerController::HandleAnswerKey);
	InputComponent->BindAction(TEXT("Answer3"), IE_Pressed, this, &AKeMuSanPlayerController::HandleAnswerKey);
	InputComponent->BindAction(TEXT("Answer4"), IE_Pressed, this, &AKeMuSanPlayerController::HandleAnswerKey);
	InputComponent->BindAction(TEXT("Answer5"), IE_Pressed, this, &AKeMuSanPlayerController::HandleAnswerKey);

	// 全局按键（允许暂停时执行）
	InputComponent->BindAction(TEXT("Confirm"), IE_Pressed, this, &AKeMuSanPlayerController::ConfirmPressed).bExecuteWhenPaused = true;
	InputComponent->BindAction(TEXT("Pause"), IE_Pressed, this, &AKeMuSanPlayerController::PausePressed).bExecuteWhenPaused = true;
	InputComponent->BindAction(TEXT("FreePractice"), IE_Pressed, this, &AKeMuSanPlayerController::FreePracticePressed);
	InputComponent->BindAction(TEXT("ManualExam"), IE_Pressed, this, &AKeMuSanPlayerController::ManualExamPressed).bExecuteWhenPaused = true;
	InputComponent->BindAction(TEXT("AutoExam"), IE_Pressed, this, &AKeMuSanPlayerController::AutoExamPressed).bExecuteWhenPaused = true;
	InputComponent->BindAction(TEXT("HistoryRecord"), IE_Pressed, this, &AKeMuSanPlayerController::HistoryRecordPressed).bExecuteWhenPaused = true;
	InputComponent->BindAction(TEXT("CycleWeather"), IE_Pressed, this, &AKeMuSanPlayerController::CycleWeatherPressed).bExecuteWhenPaused = true;
	InputComponent->BindAction(TEXT("CycleTimeOfDay"), IE_Pressed, this, &AKeMuSanPlayerController::CycleTimeOfDayPressed).bExecuteWhenPaused = true;
	InputComponent->BindAction(TEXT("CyclePaint"), IE_Pressed, this, &AKeMuSanPlayerController::CyclePaintPressed);
	InputComponent->BindAction(TEXT("CycleRadio"), IE_Pressed, this, &AKeMuSanPlayerController::CycleRadioPressed).bExecuteWhenPaused = true;
	InputComponent->BindAction(TEXT("ToggleCoachTips"), IE_Pressed, this, &AKeMuSanPlayerController::ToggleCoachTipsPressed).bExecuteWhenPaused = true;
	InputComponent->BindAction(TEXT("ToggleSightPoints"), IE_Pressed, this, &AKeMuSanPlayerController::ToggleSightPointsPressed).bExecuteWhenPaused = true;
	InputComponent->BindAction(TEXT("CycleVehicleModel"), IE_Pressed, this, &AKeMuSanPlayerController::CycleVehicleModelPressed).bExecuteWhenPaused = true;
	InputComponent->BindAction(TEXT("ToggleInjuryHud"), IE_Pressed, this, &AKeMuSanPlayerController::ToggleInjuryHudPressed).bExecuteWhenPaused = true;
	InputComponent->BindAction(TEXT("TurboBoost"), IE_Pressed, this, &AKeMuSanPlayerController::TurboBoostPressed);
	InputComponent->BindAction(TEXT("TurboBoost"), IE_Released, this, &AKeMuSanPlayerController::TurboBoostReleased);

	auto BindArchiveNav = [this](const TCHAR* Action, void (AKeMuSanPlayerController::*Handler)())
	{
		InputComponent->BindAction(FName(Action), IE_Pressed, this, Handler).bExecuteWhenPaused = true;
	};
	BindArchiveNav(TEXT("HistoryPrevious"), &AKeMuSanPlayerController::HistoryPreviousRecord);
	BindArchiveNav(TEXT("HistoryNext"), &AKeMuSanPlayerController::HistoryNextRecord);
	BindArchiveNav(TEXT("HistoryPreviousPage"), &AKeMuSanPlayerController::HistoryPreviousPage);
	BindArchiveNav(TEXT("HistoryNextPage"), &AKeMuSanPlayerController::HistoryNextPage);

	// 调镜与视角按键
	InputComponent->BindAction(TEXT("CycleGearAuto"), IE_Pressed, this, &AKeMuSanPlayerController::CycleGearOrMirror);
	InputComponent->BindAction(TEXT("ToggleCamera"), IE_Pressed, this, &AKeMuSanPlayerController::ToggleCameraPressed);
	InputComponent->BindAction(TEXT("ToggleMirrorMode"), IE_Pressed, this, &AKeMuSanPlayerController::ToggleMirrorModePressed);
	InputComponent->BindAction(TEXT("MirrorUp"), IE_Pressed, this, &AKeMuSanPlayerController::MirrorUp);
	InputComponent->BindAction(TEXT("MirrorDown"), IE_Pressed, this, &AKeMuSanPlayerController::MirrorDown);
	InputComponent->BindAction(TEXT("MirrorLeft"), IE_Pressed, this, &AKeMuSanPlayerController::MirrorLeft);
	InputComponent->BindAction(TEXT("MirrorRight"), IE_Pressed, this, &AKeMuSanPlayerController::MirrorRight);
}

void AKeMuSanPlayerController::HandleGearKey(FKey Key)
{
	int32 Idx = -1;
	if (Key == EKeys::One) { Idx = 2; }
	else if (Key == EKeys::Two) { Idx = 3; }
	else if (Key == EKeys::Three) { Idx = 4; }
	else if (Key == EKeys::Four) { Idx = 5; }
	else if (Key == EKeys::Five) { Idx = 6; }
	else if (Key == EKeys::N) { Idx = 0; }
	else if (Key == EKeys::R) { Idx = 1; }
	if (Idx >= 0)
	{
		GearKey(Idx);
	}
}

void AKeMuSanPlayerController::HandleAnswerKey(FKey Key)
{
	int32 Ans = 0;
	if (Key == EKeys::One) { Ans = 1; }
	else if (Key == EKeys::Two) { Ans = 2; }
	else if (Key == EKeys::Three) { Ans = 3; }
	else if (Key == EKeys::Four) { Ans = 4; }
	else if (Key == EKeys::Five) { Ans = 5; }
	if (Ans > 0)
	{
		AnswerKey(Ans);
	}
}

void AKeMuSanPlayerController::GearKey(int32 GearIndex)
{
	AExamController* EC = GetExamController();
	if (EC && EC->IsShowingHistoryPanel()) { return; }
	if (EC && EC->GetPhase() == EExamPhase::LightTest) { return; }

	if (AKeMuSanPawn* Car = GetTrainingPawn())
	{
		if (Car->IsMirrorAdjustMode() && GearIndex == 1)
		{
			Car->ResetActiveMirrorToStandard();
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInput] Mirror reset to standard via R key (no reverse gear)"));
			return;
		}
		Car->SelectGear(GearIndex);
		LastGearValue = GearIndex;
	}
}

void AKeMuSanPlayerController::AnswerKey(int32 Answer)
{
	AExamController* EC = GetExamController();
	if (!EC || EC->IsShowingHistoryPanel() || EC->GetPhase() != EExamPhase::LightTest)
	{
		return;
	}
	EC->SubmitLightAnswer(Answer);
}

void AKeMuSanPlayerController::ConfirmPressed()
{
	AKeMuSanGameMode* GM = GetGameMode();
	if (!GM) { return; }

	AExamController* EC = GM->GetExamController();
	if (EC && EC->IsShowingHistoryPanel())
	{
		const UExamSaveGame* Save = EC->GetSaveGame();
		if (Save && Save->HistorySessions.Num() > 0)
		{
			bHistoryDetails = !bHistoryDetails;
			HistoryDetailPage = 0;
		}
		else
		{
			CloseHistoryPanel();
		}
		return;
	}

	if (GM->bPaused)
	{
		GM->TogglePause();
		return;
	}
	if (!GM->IsGameStarted())
	{
		GM->StartFreePractice(ETransmissionType::Manual);
		return;
	}
	if (EC && EC->GetPhase() == EExamPhase::Finished)
	{
		GM->RestartGame();
	}
}

void AKeMuSanPlayerController::ManualExamPressed()
{
	if (AExamController* EC = GetExamController(); EC && EC->IsShowingHistoryPanel()) { return; }
	if (AKeMuSanGameMode* GM = GetGameMode()) { GM->StartExam(ETransmissionType::Manual); }
}

void AKeMuSanPlayerController::AutoExamPressed()
{
	if (AExamController* EC = GetExamController(); EC && EC->IsShowingHistoryPanel()) { return; }
	if (AKeMuSanGameMode* GM = GetGameMode()) { GM->StartExam(ETransmissionType::Auto); }
}

void AKeMuSanPlayerController::HistoryRecordPressed()
{
	AKeMuSanGameMode* GM = GetGameMode();
	AExamController* EC = GetExamController();
	if (!GM || !EC) { return; }
	if (EC->IsShowingHistoryPanel())
	{
		CloseHistoryPanel();
		return;
	}
	EC->RefreshArchive();
	HistorySelectedIndex = 0;
	HistoryDetailPage = 0;
	bHistoryDetails = false;
	bHistoryIntroducedPause = GM->IsGameStarted() && !GM->bPaused;
	if (bHistoryIntroducedPause) { GM->TogglePause(); }
	EC->SetShowingHistoryPanel(true);
}

void AKeMuSanPlayerController::CloseHistoryPanel()
{
	if (AExamController* EC = GetExamController()) { EC->SetShowingHistoryPanel(false); }
	if (bHistoryIntroducedPause)
	{
		if (AKeMuSanGameMode* GM = GetGameMode(); GM && GM->bPaused)
		{
			GM->TogglePause();
		}
	}
	bHistoryIntroducedPause = false;
	bHistoryDetails = false;
}

void AKeMuSanPlayerController::MoveHistorySelection(int32 Delta)
{
	AExamController* EC = GetExamController();
	if (!EC || !EC->IsShowingHistoryPanel()) { return; }
	const UExamSaveGame* Save = EC->GetSaveGame();
	if (!Save || Save->HistorySessions.Num() == 0) { return; }

	if (bHistoryDetails)
	{
		if (FMath::Abs(Delta) >= 5 && Save->HistorySessions.IsValidIndex(HistorySelectedIndex))
		{
			const int32 LastPage = FMath::Max(0, (Save->HistorySessions[HistorySelectedIndex].Deductions.Num() - 1) / 6);
			HistoryDetailPage = FMath::Clamp(HistoryDetailPage + (Delta > 0 ? 1 : -1), 0, LastPage);
		}
		return;
	}
	HistorySelectedIndex = FMath::Clamp(HistorySelectedIndex + Delta, 0, Save->HistorySessions.Num() - 1);
}

void AKeMuSanPlayerController::HistoryPreviousRecord() { MoveHistorySelection(-1); }
void AKeMuSanPlayerController::HistoryNextRecord() { MoveHistorySelection(1); }
void AKeMuSanPlayerController::HistoryPreviousPage() { MoveHistorySelection(-5); }
void AKeMuSanPlayerController::HistoryNextPage() { MoveHistorySelection(5); }

void AKeMuSanPlayerController::CycleGearOrMirror()
{
	if (AExamController* EC = GetExamController(); EC && EC->IsShowingHistoryPanel()) { return; }
	if (AKeMuSanPawn* Car = GetTrainingPawn())
	{
		if (Car->IsMirrorAdjustMode())
		{
			Car->CycleActiveMirror();
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInput] Tab switched active mirror: %d"), static_cast<int32>(Car->GetActiveMirror()));
			return;
		}
		if (Car->GetTransmissionType() == ETransmissionType::Auto)
		{
			Car->CycleGearAuto();
		}
	}
}

void AKeMuSanPlayerController::ToggleCameraPressed()
{
	if (AExamController* EC = GetExamController(); EC && EC->IsShowingHistoryPanel()) { return; }
	if (AKeMuSanPawn* Car = GetTrainingPawn())
	{
		Car->ToggleCameraView();
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanInput] Camera view toggled (Cockpit=%d)"), Car->IsCockpitView() ? 1 : 0);
	}
}

void AKeMuSanPlayerController::ToggleMirrorModePressed()
{
	if (AExamController* EC = GetExamController(); EC && EC->IsShowingHistoryPanel()) { return; }
	if (AKeMuSanPawn* Car = GetTrainingPawn())
	{
		Car->ToggleMirrorAdjustMode();
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanInput] Mirror adjust mode toggled (%d)"), Car->IsMirrorAdjustMode() ? 1 : 0);
	}
}

void AKeMuSanPlayerController::MirrorUp()
{
	if (AExamController* EC = GetExamController(); EC && EC->IsShowingHistoryPanel()) { return; }
	if (AKeMuSanPawn* Car = GetTrainingPawn(); Car && Car->IsMirrorAdjustMode()) { Car->AdjustActiveMirror(0.5f, 0.0f); }
}

void AKeMuSanPlayerController::MirrorDown()
{
	if (AExamController* EC = GetExamController(); EC && EC->IsShowingHistoryPanel()) { return; }
	if (AKeMuSanPawn* Car = GetTrainingPawn(); Car && Car->IsMirrorAdjustMode()) { Car->AdjustActiveMirror(-0.5f, 0.0f); }
}

void AKeMuSanPlayerController::MirrorLeft()
{
	if (AExamController* EC = GetExamController(); EC && EC->IsShowingHistoryPanel()) { return; }
	if (AKeMuSanPawn* Car = GetTrainingPawn(); Car && Car->IsMirrorAdjustMode()) { Car->AdjustActiveMirror(0.0f, -0.5f); }
}

void AKeMuSanPlayerController::MirrorRight()
{
	if (AExamController* EC = GetExamController(); EC && EC->IsShowingHistoryPanel()) { return; }
	if (AKeMuSanPawn* Car = GetTrainingPawn(); Car && Car->IsMirrorAdjustMode()) { Car->AdjustActiveMirror(0.0f, 0.5f); }
}

void AKeMuSanPlayerController::PausePressed()
{
	if (AExamController* EC = GetExamController(); EC && EC->IsShowingHistoryPanel())
	{
		if (bHistoryDetails) { bHistoryDetails = false; }
		else { CloseHistoryPanel(); }
		return;
	}
	if (AKeMuSanGameMode* GM = GetGameMode(); GM && GM->IsGameStarted())
	{
		GM->TogglePause();
	}
}

void AKeMuSanPlayerController::CycleWeatherPressed()
{
	if (AWeatherManager* WM = AWeatherManager::Get(GetWorld()))
	{
		WM->CycleWeather();
	}
}

void AKeMuSanPlayerController::CycleTimeOfDayPressed()
{
	if (AFunWorldManager* FM = AFunWorldManager::Get(GetWorld()))
	{
		FM->CycleTimeOfDay();
	}
}

void AKeMuSanPlayerController::CyclePaintPressed()
{
	if (AExamController* EC = GetExamController(); EC && EC->IsShowingHistoryPanel()) { return; }
	if (AKeMuSanPawn* Car = GetTrainingPawn())
	{
		Car->CyclePaintColor();
		if (AFunWorldManager* FM = AFunWorldManager::Get(GetWorld()))
		{
			FM->NotifyPaintChanged(Car->GetCurrentPaintName());
		}
	}
}

void AKeMuSanPlayerController::CycleRadioPressed()
{
	if (AFunWorldManager* FM = AFunWorldManager::Get(GetWorld()))
	{
		FM->CycleRadioChannel();
	}
}

void AKeMuSanPlayerController::ToggleCoachTipsPressed()
{
	if (AFunWorldManager* FM = AFunWorldManager::Get(GetWorld()))
	{
		FM->ToggleCoachTips();
	}
}

void AKeMuSanPlayerController::ToggleSightPointsPressed()
{
	if (AKeMuSanPawn* Car = GetTrainingPawn())
	{
		Car->CycleSightPointMode();
		if (AFunWorldManager* FM = AFunWorldManager::Get(GetWorld()))
		{
			FM->NotifySightPointModeChanged(Car->GetSightPointMode());
		}
	}
}

void AKeMuSanPlayerController::CycleVehicleModelPressed()
{
	if (AExamController* EC = GetExamController(); EC && EC->IsShowingHistoryPanel()) { return; }
	if (AKeMuSanPawn* Car = GetTrainingPawn())
	{
		Car->CycleVehicleModel();
		if (AFunWorldManager* FM = AFunWorldManager::Get(GetWorld()))
		{
			FM->NotifyVehicleModelChanged(Car->GetVehicleModelProfile());
		}
	}
}

void AKeMuSanPlayerController::ToggleInjuryHudPressed()
{
	if (AExamController* EC = GetExamController(); EC && EC->IsShowingHistoryPanel()) { return; }
	if (AKeMuSanPawn* Car = GetTrainingPawn())
	{
		Car->CycleInjuryHudMode();
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanInput] ToggleInjuryHud mode=%d"), Car->GetInjuryHudMode());
	}
}

void AKeMuSanPlayerController::TurboBoostPressed()
{
	if (AExamController* EC = GetExamController(); EC && EC->IsShowingHistoryPanel()) { return; }
	if (AKeMuSanPawn* Car = GetTrainingPawn())
	{
		Car->SetTurboBoostHeld(true);
	}
}

void AKeMuSanPlayerController::TurboBoostReleased()
{
	if (AKeMuSanPawn* Car = GetTrainingPawn())
	{
		Car->SetTurboBoostHeld(false);
	}
}

void AKeMuSanPlayerController::FreePracticePressed()
{
	if (AExamController* EC = GetExamController(); EC && EC->IsShowingHistoryPanel()) { return; }
	if (AKeMuSanGameMode* GM = GetGameMode(); GM && !GM->IsGameStarted())
	{
		GM->StartFreePractice();
	}
}

AKeMuSanGameMode* AKeMuSanPlayerController::GetGameMode() const
{
	return GetWorld() ? GetWorld()->GetAuthGameMode<AKeMuSanGameMode>() : nullptr;
}

AExamController* AKeMuSanPlayerController::GetExamController() const
{
	AKeMuSanGameMode* GM = GetGameMode();
	return GM ? GM->GetExamController() : nullptr;
}

AKeMuSanPawn* AKeMuSanPlayerController::GetTrainingPawn() const
{
	return Cast<AKeMuSanPawn>(GetPawn());
}
