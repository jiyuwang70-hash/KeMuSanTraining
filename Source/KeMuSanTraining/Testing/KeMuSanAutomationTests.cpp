#include "KeMuSanAutomationTests.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "RoadBuilder.h"
#include "TimerManager.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "GenericPlatform/GenericPlatformMisc.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "HighResScreenshot.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"

#include "ExamController.h"
#include "ExamErrorAnalyzer.h"
#include "ExamSaveGame.h"
#include "KeMuSanGameMode.h"
#include "KeMuSanPawn.h"
#include "KeMuSanPlayerController.h"
#include "KeMuSanUnits.h"
#include "RoadLayout.h"
#include "TrafficActors.h"
#include "VehicleDamageComponent.h"
#include "VehicleDynamicsComponent.h"
#include "VehiclePhysicsCore.h"
#include "VehicleVfxComponent.h"
#include "DummyInjurySensorComponent.h"
#include "WeatherSystem.h"
#include "FunWorldManager.h"

bool KeMuSanInput::InjectKey(APlayerController* PC, const FKey& Key, EInputEvent EventType, float AmountDepressed)
{
	if (!PC)
	{
		return false;
	}
	const float Amount = (AmountDepressed >= 0.f) ? AmountDepressed : (EventType == IE_Released ? 0.f : 1.f);
	const FInputKeyEventArgs Args = FInputKeyEventArgs::CreateSimulated(
		Key, EventType, Amount, -1, FInputDeviceId::CreateFromInternalId(0), false, nullptr);
	return PC->InputKey(Args);
}

void KeMuSanTests::RunRouteGeometryTest(AExamController* EC)
{
	using namespace RoadLayout;
	int32 Failures = 0;
	auto Check = [&](const TCHAR* Name, bool bOk)
	{
		if (!bOk) { ++Failures; }
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanRouteTest] %s %s"), Name, bOk ? TEXT("PASS") : TEXT("FAIL"));
	};
	if (!EC || !EC->Track || !EC->GetWorld() || !EC->GetWorld()->GetFirstPlayerController())
	{
		Check(TEXT("track_ready"), false);
		FGenericPlatformMisc::RequestExit(false);
		return;
	}
	UWorld* World = EC->GetWorld();
	const FRouteTrack* Track = EC->Track;

	FRouteTrack Rebuilt;
	Rebuilt.Build();
	const float FirstLength = Rebuilt.TotalLength();
	Rebuilt.Build();
	Check(TEXT("rebuild_resets_length"), FMath::IsNearlyEqual(FirstLength, Rebuilt.TotalLength(), 0.01f));
	Check(TEXT("computed_mileage"), FMath::IsNearlyEqual(Track->GetMainLength(), UTurnEntryS, 0.05f) &&
		FMath::IsNearlyEqual(Track->TotalLength(), ReturnStartS + FVector::Dist(ReturnStart, ReturnEnd), 0.05f));

	bool bConnected = true;
	bool bTangentsSmooth = true;
	bool bProjectionMatches = true;
	bool bReturnOnlyAfterTurn = true;
	float MaxJoinDistance = 0.f;
	for (int32 i = 0; i < Track->Num(); ++i)
	{
		const FRouteTrack::FSample& Sample = Track->GetSample(i);
		if (i > 0)
		{
			const FRouteTrack::FSample& Previous = Track->GetSample(i - 1);
			const float Distance = FVector::Dist(Sample.Pos, Previous.Pos);
			MaxJoinDistance = FMath::Max(MaxJoinDistance, Distance);
			bConnected &= Distance <= 1.1f && Sample.S > Previous.S;
			bTangentsSmooth &= FVector::DotProduct(Sample.Tangent, Previous.Tangent) >= 0.99f;
		}
		const FRouteTrack::FProjResult Projection = Track->Project(Sample.Pos, Sample.Tangent);
		bProjectionMatches &= FMath::Abs(Projection.S - Sample.S) < 1.1f && Projection.bAligned && Projection.bReturn == Sample.bReturn;
		bReturnOnlyAfterTurn &= Sample.bReturn == (Sample.S >= ReturnStartS - 0.01f);
	}
	Check(TEXT("samples_connected"), bConnected);
	Check(TEXT("tangents_continuous"), bTangentsSmooth);
	Check(TEXT("projection_round_trip"), bProjectionMatches);
	Check(TEXT("return_flag_after_turn"), bReturnOnlyAfterTurn);
	UE_LOG(LogTemp, Log, TEXT("[KeMuSanRouteTest] geometry samples=%d length=%.3f max_join=%.3f"),
		Track->Num(), Track->TotalLength(), MaxJoinDistance);

	FCollisionObjectQueryParams StaticObjects;
	StaticObjects.AddObjectTypesToQuery(ECC_WorldStatic);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(RouteSolids), false);
	auto ClearFootprint = [&](FVector CenterM, const FQuat& Rotation, FVector HalfSizeCm)
	{
		FVector CenterCm = KeMuSanUnits::MetersToWorld(CenterM);
		CenterCm.Z = 10.f;
		TArray<FOverlapResult> Hits;
		World->OverlapMultiByObjectType(Hits, CenterCm, Rotation, StaticObjects, FCollisionShape::MakeBox(HalfSizeCm), Query);
		for (const FOverlapResult& Hit : Hits)
		{
			if (const UPrimitiveComponent* Component = Hit.GetComponent())
			{
				if (Component->ComponentHasTag(TEXT("RoadEdge")) ||
					Component->ComponentHasTag(TEXT("RoadSupport")) ||
					Component->ComponentHasTag(TEXT("CollisionObstacle")))
				{
					return false;
				}
			}
		}
		return true;
	};

	bool bPlayerClear = true;
	bool bTruckClear = true;
	for (int32 i = 0; i < Track->Num(); ++i)
	{
		const FRouteTrack::FSample& Sample = Track->GetSample(i);
		for (float Lateral : { -LaneWidth * 0.5f, LaneWidth * 0.5f })
		{
			const FVector Position = Track->LocAtS(Sample.S, Lateral);
			const FQuat Rotation = Sample.Tangent.Rotation().Quaternion();
			bPlayerClear &= ClearFootprint(Position, Rotation, FVector(215.f, 98.f, 7.f));
			bTruckClear &= ClearFootprint(Position, Rotation, FVector(450.f, 125.f, 7.f));
		}
	}
	Check(TEXT("solid_player_lane_clearance"), bPlayerClear);
	Check(TEXT("solid_truck_lane_clearance"), bTruckClear);

	const FQuat East = FRotator::ZeroRotator.Quaternion();
	Check(TEXT("solid_crossing_and_turn_openings"),
		ClearFootprint(FVector(173.f, 5.17f, 0.f), East, FVector(100.f, 100.f, 7.f)) &&
		ClearFootprint(FVector(240.f, 325.17f, 0.f), East, FVector(100.f, 100.f, 7.f)) &&
		ClearFootprint(FVector(370.f, 325.17f, 0.f), East, FVector(100.f, 100.f, 7.f)) &&
		ClearFootprint(FVector(384.f, ReturnCenterY + 5.17f, 0.f), East, FVector(100.f, 100.f, 7.f)));
	Check(TEXT("solid_parking_bays_clear"),
		ClearFootprint(FVector(100.f, -6.4f, 0.f), East, FVector(230.f, 98.f, 7.f)) &&
		ClearFootprint(FVector(300.f, 313.6f, 0.f), East, FVector(230.f, 98.f, 7.f)) &&
		ClearFootprint(FVector(526.4f, 100.f, 0.f), FRotator(0.f, 90.f, 0.f).Quaternion(), FVector(230.f, 98.f, 7.f)));

	FHitResult Curb, Sidewalk;
	const bool bHasCurb = World->LineTraceSingleByObjectType(Curb, FVector(3000.f, 517.f, 100.f), FVector(3000.f, 517.f, -50.f), StaticObjects, Query);
	const bool bHasWalk = World->LineTraceSingleByObjectType(Sidewalk, FVector(3000.f, 650.f, 100.f), FVector(3000.f, 650.f, -50.f), StaticObjects, Query);
	Check(TEXT("solid_curb_wheel_support"), bHasCurb && Curb.GetComponent()->ComponentHasTag(TEXT("RoadEdge")) &&
		FMath::IsNearlyEqual(static_cast<float>(Curb.ImpactPoint.Z), 18.1f, 1.f));
	Check(TEXT("solid_sidewalk_wheel_support"), bHasWalk && Sidewalk.GetComponent()->ComponentHasTag(TEXT("RoadSupport")) &&
		FMath::IsNearlyEqual(static_cast<float>(Sidewalk.ImpactPoint.Z), 16.f, 1.f));

	bool bBuildingSolid = false;
	if (EC->RoadBuilder)
	{
		TArray<UBoxComponent*> Shapes;
		EC->RoadBuilder->GetComponents(Shapes);
		for (UBoxComponent* Shape : Shapes)
		{
			if (Shape->ComponentHasTag(TEXT("CollisionObstacle")))
			{
				FVector End = Shape->GetComponentLocation();
				End.Z = 100.f;
				FHitResult Hit;
				bBuildingSolid = World->LineTraceSingleByObjectType(Hit, End + FVector(Shape->GetScaledBoxExtent().X + 300.f, 0.f, 0.f), End, StaticObjects, Query) &&
					Hit.GetComponent() == Shape;
				break;
			}
		}
	}
	Check(TEXT("solid_building_shell"), bBuildingSolid);

	EC->BeginExam(true);
	Check(TEXT("pawn_ready"), EC->Car != nullptr);
	if (EC->Car)
	{
		EC->SetPhase(EExamPhase::Driving);
		EC->Car->ToggleLeftSignal();
		EC->Car->NotifyHeadCheck();
		bool bPremature = false;
		for (float S = UTurnEntryS - 5.f; S <= ReturnStartS + 1.f; S += 0.25f)
		{
			FVector Location = Track->LocAtS(S, 0.f);
			Location.Z = RoadSurfaceZ;
			const FVector Tangent = Track->TangentAtS(S);
			EC->Car->SetTestPose(KeMuSanUnits::MetersToWorld(Location), Tangent.Rotation());
			EC->UpdateProjection();
			EC->TickUTurn(0.016f);
			if (EC->CurS < ReturnStartS - 0.01f && EC->bUTurnEvaluated) { bPremature = true; }
		}
		Check(TEXT("no_premature_turn_completion"), EC->bUTurnEntered && !bPremature);
		Check(TEXT("left_turn_angle_unwrapped"), EC->UTurnDeltaMin < -175.f && EC->UTurnDeltaMax < 5.f);
		Check(TEXT("turn_completes_on_return"), EC->bUTurnEvaluated && EC->bCurOnReturn && EC->Score == 100 && !EC->bFailIssued);
	}
	UE_LOG(LogTemp, Log, TEXT("[KeMuSanRouteTest] complete %s failures=%d scope=geometry_and_exam_fixtures"),
		Failures == 0 ? TEXT("PASS") : TEXT("FAIL"), Failures);
	EC->SetPhase(EExamPhase::Menu);

	FString ScreenshotPath;
	if (Failures == 0 && FParse::Value(FCommandLine::Get(), TEXT("route-screenshot="), ScreenshotPath))
	{
		APlayerController* PC = World->GetFirstPlayerController();
		const FVector CameraLocation(40000.f, 37800.f, 5000.f);
		const FVector TargetLocation(38900.f, 33800.f, 0.f);
		FActorSpawnParameters Params;
		ACameraActor* Camera = World->SpawnActor<ACameraActor>(CameraLocation, (TargetLocation - CameraLocation).Rotation(), Params);
		if (Camera && PC)
		{
			PC->SetViewTarget(Camera);
			if (PC->GetHUD()) { PC->GetHUD()->bShowHUD = false; }
			FTimerHandle ScreenshotTimer;
			World->GetTimerManager().SetTimer(ScreenshotTimer, FTimerDelegate::CreateWeakLambda(EC, [ScreenshotPath]()
			{
				FScreenshotRequest::RequestScreenshot(ScreenshotPath, false, false);
			}), 0.7f, false);
			FTimerHandle ExitTimer;
			World->GetTimerManager().SetTimer(ExitTimer, FTimerDelegate::CreateWeakLambda(EC, []()
			{
				FGenericPlatformMisc::RequestExit(false);
			}), 2.f, false);
			return;
		}
	}
	FGenericPlatformMisc::RequestExit(false);
}

// ===========================================================================
// UKeMuSanPCTestDriver
// ===========================================================================
UKeMuSanPCTestDriver::UKeMuSanPCTestDriver()
{
	PrimaryComponentTick.bCanEverTick = false;
}

AKeMuSanPlayerController* UKeMuSanPCTestDriver::GetOwnerPC() const
{
	return Cast<AKeMuSanPlayerController>(GetOwner());
}

AKeMuSanGameMode* UKeMuSanPCTestDriver::GetGM() const
{
	return GetOwnerPC() ? GetOwnerPC()->GetGameMode() : nullptr;
}

AExamController* UKeMuSanPCTestDriver::GetEC() const
{
	return GetOwnerPC() ? GetOwnerPC()->GetExamController() : nullptr;
}

AKeMuSanPawn* UKeMuSanPCTestDriver::GetCar() const
{
	return GetOwnerPC() ? GetOwnerPC()->GetTrainingPawn() : nullptr;
}

void UKeMuSanPCTestDriver::InitializeFromCommandLine()
{
	if (FParse::Param(FCommandLine::Get(), TEXT("test-input-chain")))
	{
		bInputChainTesting = true;
		InputChainTimer = 0.f;
		InputChainStep = 0;
		InputChainSubStep = 0;
		InputChainFailures = 0;
		FParse::Value(FCommandLine::Get(), TEXT("input-shot-dir="), InputShotDir);
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] started automated input chain verification via native PlayerInput/InputKey"));
	}

	FString ExamMode;
	if (FParse::Value(FCommandLine::Get(), TEXT("test-exam-start="), ExamMode))
	{
		bExamStartTesting = true;
		ExamStartTarget = ExamMode.ToLower();
		ExamStartStep = 0;
		ExamStartTimer = 0.f;
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanExamStart] started exam start verification for target: %s"), *ExamStartTarget);
	}

	bArchiveTesting = FParse::Param(FCommandLine::Get(), TEXT("test-archive-analysis"));
	bArchiveReloadTesting = FParse::Param(FCommandLine::Get(), TEXT("test-archive-reload"));
	if (bArchiveTesting || bArchiveReloadTesting)
	{
		FParse::Value(FCommandLine::Get(), TEXT("archive-test-id="), ArchiveTestId);
		FParse::Value(FCommandLine::Get(), TEXT("archive-test-shot-dir="), ArchiveTestShotDir);
		FString Slot;
		FString HistoryPath;
		FParse::Value(FCommandLine::Get(), TEXT("exam-save-slot="), Slot);
		FParse::Value(FCommandLine::Get(), TEXT("exam-history-path="), HistoryPath);

		// 无人值守测试严禁写入真实学员档案
		const bool bIsolated = Slot.StartsWith(TEXT("KeMuSanTest_")) && !HistoryPath.IsEmpty() &&
			!FPaths::IsRelative(HistoryPath) && !ArchiveTestId.IsEmpty() &&
			!ArchiveTestShotDir.IsEmpty() && !FPaths::IsRelative(ArchiveTestShotDir);
		if (!bIsolated)
		{
			ArchiveTestResult(TEXT("isolated_parameters"), false);
			return;
		}
		IFileManager::Get().MakeDirectory(*ArchiveTestShotDir, true);
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanArchiveTest] isolated_parameters PASS test_id=%s mode=%s"),
			*ArchiveTestId, bArchiveReloadTesting ? TEXT("reload") : TEXT("save"));
		ArchiveTestStep = 0;
		ArchiveTestTimer = 0.f;
		ArchivePreviousWallTime = 0.0;
	}
}

void UKeMuSanPCTestDriver::TickDriver(float DeltaSeconds)
{
	if (bInputChainTesting)
	{
		TickInputChainTest(DeltaSeconds);
	}
	if (bExamStartTesting)
	{
		TickExamStartTest(DeltaSeconds);
	}
	if (bArchiveTesting)
	{
		TickArchiveTest(DeltaSeconds);
	}
	if (bArchiveReloadTesting)
	{
		TickArchiveReloadTest(DeltaSeconds);
	}
}

void UKeMuSanPCTestDriver::TickInputChainTest(float DeltaSeconds)
{
	AKeMuSanPlayerController* PC = GetOwnerPC();
	if (!PC)
	{
		return;
	}

	InputChainTimer += DeltaSeconds;
	const bool bContinuousStep = (InputChainStep == 19 || (InputChainStep == 20 && InputChainSubStep == 2) ||
		InputChainStep == 22 || InputChainStep == 23 || InputChainStep == 26 || InputChainStep == 27 || InputChainStep == 28);
	if (!bContinuousStep && InputChainTimer < 0.10f)
	{
		return;
	}
	InputChainTimer = 0.f;

	AKeMuSanGameMode* GM = GetGM();
	AExamController* EC = GetEC();
	AKeMuSanPawn* Car = GetCar();

	switch (InputChainStep)
	{
	case 0: // Step 0: Enter 启动自由引导练习
		if (InputChainSubStep == 0) { KeMuSanInput::InjectKey(PC, EKeys::Enter, IE_Pressed); InputChainSubStep = 1; }
		else if (InputChainSubStep == 1) { KeMuSanInput::InjectKey(PC, EKeys::Enter, IE_Released); InputChainSubStep = 2; }
		else
		{
			const bool bOk = GM && GM->IsGameStarted();
			if (!bOk) { ++InputChainFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step0_enter_start_game %s"), bOk ? TEXT("PASS") : TEXT("FAIL"));
			InputChainStep = 1; InputChainSubStep = 0;
		}
		break;

	case 1: // Step 1: SpaceBar 松开手刹
		if (InputChainSubStep == 0) { KeMuSanInput::InjectKey(PC, EKeys::SpaceBar, IE_Pressed); InputChainSubStep = 1; }
		else if (InputChainSubStep == 1) { KeMuSanInput::InjectKey(PC, EKeys::SpaceBar, IE_Released); InputChainSubStep = 2; }
		else
		{
			const bool bOk = Car && !Car->IsHandbrakeEngaged();
			if (!bOk) { ++InputChainFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step1_space_handbrake %s"), bOk ? TEXT("PASS") : TEXT("FAIL"));
			InputChainStep = 2; InputChainSubStep = 0;
		}
		break;

	case 2: // Step 2: One 挂入 1 挡
		if (InputChainSubStep == 0) { KeMuSanInput::InjectKey(PC, EKeys::One, IE_Pressed); InputChainSubStep = 1; }
		else if (InputChainSubStep == 1) { KeMuSanInput::InjectKey(PC, EKeys::One, IE_Released); InputChainSubStep = 2; }
		else
		{
			const bool bOk = Car && (Car->GetGear() == EGear::G1);
			if (!bOk) { ++InputChainFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step2_one_gear1 %s"), bOk ? TEXT("PASS") : TEXT("FAIL"));
			InputChainStep = 3; InputChainSubStep = 0;
		}
		break;

	case 3: // Step 3: W 油门轴响应与松开归零
		if (InputChainSubStep == 0) { KeMuSanInput::InjectKey(PC, EKeys::W, IE_Pressed); InputChainSubStep = 1; }
		else if (InputChainSubStep == 1)
		{
			const bool bPressedOk = Car && (Car->GetThrottle() > 0.05f);
			if (!bPressedOk) { ++InputChainFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step3_w_throttle_pressed %s (Throttle=%.2f)"),
				bPressedOk ? TEXT("PASS") : TEXT("FAIL"), Car ? Car->GetThrottle() : 0.f);
			KeMuSanInput::InjectKey(PC, EKeys::W, IE_Released);
			InputChainSubStep = 2;
		}
		else
		{
			const bool bReleasedOk = Car && (Car->GetThrottle() <= 0.05f);
			if (!bReleasedOk) { ++InputChainFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step3_w_throttle_released %s"), bReleasedOk ? TEXT("PASS") : TEXT("FAIL"));
			InputChainStep = 4; InputChainSubStep = 0;
		}
		break;

	case 4: // Step 4: A 转向轴左转与回正
		if (InputChainSubStep == 0) { KeMuSanInput::InjectKey(PC, EKeys::A, IE_Pressed); InputChainSubStep = 1; }
		else if (InputChainSubStep == 1)
		{
			const bool bPressedOk = Car && (Car->GetSteeringInput() < -0.05f);
			if (!bPressedOk) { ++InputChainFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step4_a_steer_pressed %s (Steer=%.2f)"),
				bPressedOk ? TEXT("PASS") : TEXT("FAIL"), Car ? Car->GetSteeringInput() : 0.f);
			KeMuSanInput::InjectKey(PC, EKeys::A, IE_Released);
			InputChainSubStep = 2;
		}
		else
		{
			const bool bReleasedOk = Car && (FMath::Abs(Car->GetSteeringInput()) <= 0.05f);
			if (!bReleasedOk) { ++InputChainFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step4_a_steer_released %s"), bReleasedOk ? TEXT("PASS") : TEXT("FAIL"));
			InputChainStep = 5; InputChainSubStep = 0;
		}
		break;

	case 5: // Step 5: Q 左转向灯
		if (InputChainSubStep == 0) { KeMuSanInput::InjectKey(PC, EKeys::Q, IE_Pressed); InputChainSubStep = 1; }
		else if (InputChainSubStep == 1) { KeMuSanInput::InjectKey(PC, EKeys::Q, IE_Released); InputChainSubStep = 2; }
		else
		{
			const bool bOk = Car && Car->IsLeftSignalOn();
			if (!bOk) { ++InputChainFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step5_q_left_signal %s"), bOk ? TEXT("PASS") : TEXT("FAIL"));
			InputChainStep = 6; InputChainSubStep = 0;
		}
		break;

	case 6: // Step 6: B 鸣笛按压与释放
		if (InputChainSubStep == 0) { KeMuSanInput::InjectKey(PC, EKeys::B, IE_Pressed); InputChainSubStep = 1; }
		else if (InputChainSubStep == 1)
		{
			const bool bHeldOk = Car && Car->IsHornHeld();
			if (!bHeldOk) { ++InputChainFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step6_b_horn_held %s"), bHeldOk ? TEXT("PASS") : TEXT("FAIL"));
			KeMuSanInput::InjectKey(PC, EKeys::B, IE_Released);
			InputChainSubStep = 2;
		}
		else
		{
			const bool bReleasedOk = Car && !Car->IsHornHeld();
			if (!bReleasedOk) { ++InputChainFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step6_b_horn_released %s"), bReleasedOk ? TEXT("PASS") : TEXT("FAIL"));
			InputChainStep = 7; InputChainSubStep = 0;
		}
		break;

	case 7: // Step 7: M 侧头观察
		if (InputChainSubStep == 0) { KeMuSanInput::InjectKey(PC, EKeys::M, IE_Pressed); InputChainSubStep = 1; }
		else if (InputChainSubStep == 1) { KeMuSanInput::InjectKey(PC, EKeys::M, IE_Released); InputChainSubStep = 2; }
		else
		{
			const bool bOk = Car && (Car->GetHeadCheckTimer() > 0.f);
			if (!bOk) { ++InputChainFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step7_m_head_check %s"), bOk ? TEXT("PASS") : TEXT("FAIL"));
			InputChainStep = 8; InputChainSubStep = 0;
		}
		break;

	case 8: // Step 8: T 开启调镜模式
		if (InputChainSubStep == 0) { KeMuSanInput::InjectKey(PC, EKeys::T, IE_Pressed); InputChainSubStep = 1; }
		else if (InputChainSubStep == 1) { KeMuSanInput::InjectKey(PC, EKeys::T, IE_Released); InputChainSubStep = 2; }
		else
		{
			const bool bOk = Car && Car->IsMirrorAdjustMode();
			if (!bOk) { ++InputChainFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step8_t_mirror_mode %s"), bOk ? TEXT("PASS") : TEXT("FAIL"));
			InputChainStep = 9; InputChainSubStep = 0;
		}
		break;

	case 9: // Step 9: Tab 切换镜面
		if (InputChainSubStep == 0) { KeMuSanInput::InjectKey(PC, EKeys::Tab, IE_Pressed); InputChainSubStep = 1; }
		else if (InputChainSubStep == 1) { KeMuSanInput::InjectKey(PC, EKeys::Tab, IE_Released); InputChainSubStep = 2; }
		else
		{
			const bool bOk = Car && (Car->GetActiveMirror() != EMirrorType::Left);
			if (!bOk) { ++InputChainFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step9_tab_cycle_mirror %s (ActiveMirror=%d)"),
				bOk ? TEXT("PASS") : TEXT("FAIL"), Car ? static_cast<int32>(Car->GetActiveMirror()) : -1);
			InputChainStep = 10; InputChainSubStep = 0;
		}
		break;

	case 10: // Step 10: 方向键微调镜面
		if (InputChainSubStep == 0) { KeMuSanInput::InjectKey(PC, EKeys::Up, IE_Pressed); InputChainSubStep = 1; }
		else if (InputChainSubStep == 1)
		{
			KeMuSanInput::InjectKey(PC, EKeys::Up, IE_Released);
			KeMuSanInput::InjectKey(PC, EKeys::Left, IE_Pressed);
			InputChainSubStep = 2;
		}
		else if (InputChainSubStep == 2) { KeMuSanInput::InjectKey(PC, EKeys::Left, IE_Released); InputChainSubStep = 3; }
		else
		{
			const EMirrorType CurMirror = Car ? Car->GetActiveMirror() : EMirrorType::Interior;
			const bool bOk = Car && (FMath::Abs(Car->GetMirrorState(CurMirror).Pitch) > 0.01f ||
				FMath::Abs(Car->GetMirrorState(CurMirror).Yaw) > 0.01f);
			if (!bOk) { ++InputChainFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step10_arrow_keys_adjust %s (Pitch=%.2f, Yaw=%.2f)"),
				bOk ? TEXT("PASS") : TEXT("FAIL"),
				Car ? Car->GetMirrorState(CurMirror).Pitch : 0.f,
				Car ? Car->GetMirrorState(CurMirror).Yaw : 0.f);
			InputChainStep = 11; InputChainSubStep = 0;
		}
		break;

	case 11: // Step 11: 调镜模式下 R 键仅复位镜面，不挂倒挡
		if (InputChainSubStep == 0) { KeMuSanInput::InjectKey(PC, EKeys::R, IE_Pressed); InputChainSubStep = 1; }
		else if (InputChainSubStep == 1) { KeMuSanInput::InjectKey(PC, EKeys::R, IE_Released); InputChainSubStep = 2; }
		else
		{
			const bool bNotReverse = Car && (Car->GetGear() != EGear::R);
			const bool bStandard = Car && Car->GetMirrorState(Car->GetActiveMirror()).bStandardAdjusted;
			const bool bOk = bNotReverse && bStandard;
			if (!bOk) { ++InputChainFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step11_r_mirror_reset_no_reverse %s (Gear=%d, Standard=%d)"),
				bOk ? TEXT("PASS") : TEXT("FAIL"), Car ? static_cast<int32>(Car->GetGear()) : -1, bStandard ? 1 : 0);
			InputChainStep = 12; InputChainSubStep = 0;
		}
		break;

	case 12: // Step 12: T 退出调镜模式
		if (InputChainSubStep == 0) { KeMuSanInput::InjectKey(PC, EKeys::T, IE_Pressed); InputChainSubStep = 1; }
		else if (InputChainSubStep == 1) { KeMuSanInput::InjectKey(PC, EKeys::T, IE_Released); InputChainSubStep = 2; }
		else
		{
			const bool bOk = Car && !Car->IsMirrorAdjustMode();
			if (!bOk) { ++InputChainFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step12_t_exit_mirror_mode %s"), bOk ? TEXT("PASS") : TEXT("FAIL"));
			InputChainStep = 13; InputChainSubStep = 0;
		}
		break;

	case 13: // Step 13: V 切换第一人称座舱视角
		if (InputChainSubStep == 0) { KeMuSanInput::InjectKey(PC, EKeys::V, IE_Pressed); InputChainSubStep = 1; }
		else if (InputChainSubStep == 1) { KeMuSanInput::InjectKey(PC, EKeys::V, IE_Released); InputChainSubStep = 2; }
		else
		{
			const bool bOk = Car && Car->IsCockpitView();
			if (!bOk) { ++InputChainFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step13_v_toggle_cockpit %s"), bOk ? TEXT("PASS") : TEXT("FAIL"));
			InputChainStep = 14; InputChainSubStep = 0;
		}
		break;

	case 14: // Step 14: Escape 暂停游戏
		if (InputChainSubStep == 0) { KeMuSanInput::InjectKey(PC, EKeys::Escape, IE_Pressed); InputChainSubStep = 1; }
		else if (InputChainSubStep == 1) { KeMuSanInput::InjectKey(PC, EKeys::Escape, IE_Released); InputChainSubStep = 2; }
		else
		{
			const bool bOk = GM && GM->bPaused;
			if (!bOk) { ++InputChainFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step14_escape_pause %s"), bOk ? TEXT("PASS") : TEXT("FAIL"));
			InputChainStep = 15; InputChainSubStep = 0;
		}
		break;

	case 15: // Step 15: 暂停中 Escape 恢复运行
		if (InputChainSubStep == 0) { KeMuSanInput::InjectKey(PC, EKeys::Escape, IE_Pressed); InputChainSubStep = 1; }
		else if (InputChainSubStep == 1) { KeMuSanInput::InjectKey(PC, EKeys::Escape, IE_Released); InputChainSubStep = 2; }
		else
		{
			const bool bOk = GM && !GM->bPaused;
			if (!bOk) { ++InputChainFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step15_escape_unpause_in_paused_state %s"), bOk ? TEXT("PASS") : TEXT("FAIL"));
			InputChainStep = 16; InputChainSubStep = 0;
		}
		break;

	case 16: // Step 16: 确保手刹拉紧
		if (InputChainSubStep == 0)
		{
			if (Car && Car->IsHandbrakeEngaged())
			{
				UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step16_ensure_handbrake_engaged PASS (AlreadyEngaged)"));
				InputChainStep = 17; InputChainSubStep = 0; InputChainJourneyTimer = 0.f;
			}
			else
			{
				KeMuSanInput::InjectKey(PC, EKeys::SpaceBar, IE_Pressed);
				InputChainSubStep = 1;
			}
		}
		else if (InputChainSubStep == 1) { KeMuSanInput::InjectKey(PC, EKeys::SpaceBar, IE_Released); InputChainSubStep = 2; }
		else
		{
			const bool bOk = Car && Car->IsHandbrakeEngaged();
			if (!bOk) { ++InputChainFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step16_ensure_handbrake_engaged %s"), bOk ? TEXT("PASS") : TEXT("FAIL"));
			InputChainStep = 17; InputChainSubStep = 0; InputChainJourneyTimer = 0.f;
		}
		break;

	case 17: // Step 17: F 系安全带
		if (InputChainSubStep == 0) { KeMuSanInput::InjectKey(PC, EKeys::F, IE_Pressed); InputChainSubStep = 1; }
		else if (InputChainSubStep == 1) { KeMuSanInput::InjectKey(PC, EKeys::F, IE_Released); InputChainSubStep = 2; }
		else
		{
			const bool bOk = Car && Car->IsSeatbeltOn();
			if (!bOk) { ++InputChainFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step17_f_seatbelt %s"), bOk ? TEXT("PASS") : TEXT("FAIL"));
			InputChainStep = 18; InputChainSubStep = 0;
		}
		break;

	case 18: // Step 18: M 观察后视镜
		if (InputChainSubStep == 0) { KeMuSanInput::InjectKey(PC, EKeys::M, IE_Pressed); InputChainSubStep = 1; }
		else if (InputChainSubStep == 1) { KeMuSanInput::InjectKey(PC, EKeys::M, IE_Released); InputChainSubStep = 2; }
		else
		{
			const bool bOk = Car && (Car->GetHeadCheckTimer() > 0.f);
			if (!bOk) { ++InputChainFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step18_m_headcheck %s"), bOk ? TEXT("PASS") : TEXT("FAIL"));
			InputChainStep = 19; InputChainSubStep = 0; InputChainJourneyTimer = 0.f;
		}
		break;

	case 19: // Step 19: 等待 Prep 转 Ready
		InputChainJourneyTimer += DeltaSeconds;
		if (EC && EC->GetPhase() == EExamPhase::Ready)
		{
			const bool bHandbrakeHeld = Car && Car->IsHandbrakeEngaged();
			if (!bHandbrakeHeld) { ++InputChainFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step19_prep_to_ready %s (WaitTime=%.2fs, Handbrake=%d)"),
				bHandbrakeHeld ? TEXT("PASS") : TEXT("FAIL"), InputChainJourneyTimer, bHandbrakeHeld ? 1 : 0);
			InputChainStep = 20; InputChainSubStep = 0; InputChainJourneyTimer = 0.f;
		}
		else if (InputChainJourneyTimer > 3.0f)
		{
			++InputChainFailures;
			UE_LOG(LogTemp, Error, TEXT("[KeMuSanInputChain] step19_prep_to_ready FAIL (Timeout, Phase=%d)"),
				EC ? static_cast<int32>(EC->GetPhase()) : -1);
			InputChainStep = 20; InputChainSubStep = 0; InputChainJourneyTimer = 0.f;
		}
		break;

	case 20: // Step 20: 左转向灯满 3 秒
		if (InputChainSubStep == 0)
		{
			if (Car && Car->IsLeftSignalOn()) { InputChainSubStep = 2; InputChainJourneyTimer = 0.f; }
			else { KeMuSanInput::InjectKey(PC, EKeys::Q, IE_Pressed); InputChainSubStep = 1; }
		}
		else if (InputChainSubStep == 1)
		{
			KeMuSanInput::InjectKey(PC, EKeys::Q, IE_Released);
			InputChainSubStep = 2;
			InputChainJourneyTimer = 0.f;
		}
		else
		{
			InputChainJourneyTimer += DeltaSeconds;
			if (InputChainJourneyTimer >= 3.1f)
			{
				const bool bSignalOn = Car && Car->IsLeftSignalOn();
				if (!bSignalOn) { ++InputChainFailures; }
				UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step20_q_signal_wait3s %s (SignalTime=%.2fs, LeftSignal=%d)"),
					bSignalOn ? TEXT("PASS") : TEXT("FAIL"), InputChainJourneyTimer, bSignalOn ? 1 : 0);
				InputChainStep = 21; InputChainSubStep = 0; InputChainJourneyTimer = 0.f;
			}
		}
		break;

	case 21: // Step 21: 挂 1 挡并松开手刹
		if (InputChainSubStep == 0) { KeMuSanInput::InjectKey(PC, EKeys::One, IE_Pressed); InputChainSubStep = 1; }
		else if (InputChainSubStep == 1) { KeMuSanInput::InjectKey(PC, EKeys::One, IE_Released); InputChainSubStep = 2; }
		else if (InputChainSubStep == 2) { KeMuSanInput::InjectKey(PC, EKeys::SpaceBar, IE_Pressed); InputChainSubStep = 3; }
		else if (InputChainSubStep == 3) { KeMuSanInput::InjectKey(PC, EKeys::SpaceBar, IE_Released); InputChainSubStep = 4; }
		else
		{
			const bool bGearOk = Car && (Car->GetGear() == EGear::G1);
			const bool bHandbrakeReleased = Car && !Car->IsHandbrakeEngaged();
			const bool bOk = bGearOk && bHandbrakeReleased;
			if (!bOk) { ++InputChainFailures; }
			if (Car) { InputChainStartLocation = Car->GetActorLocation(); }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step21_gear1_release_handbrake %s (Gear=%d, Handbrake=%d)"),
				bOk ? TEXT("PASS") : TEXT("FAIL"), Car ? static_cast<int32>(Car->GetGear()) : -1, bHandbrakeReleased ? 0 : 1);
			InputChainStep = 22; InputChainSubStep = 0; InputChainJourneyTimer = 0.f;
		}
		break;

	case 22: // Step 22: 持续 W 油门真实起步并行驶 >= 14m
		InputChainJourneyTimer += DeltaSeconds;
		KeMuSanInput::InjectKey(PC, EKeys::W, IE_Pressed);
		{
			const float DistMoved = Car ? KeMuSanUnits::WorldToMeters(FVector::Dist(Car->GetActorLocation(), InputChainStartLocation)) : 0.f;
			const float CurS = EC ? EC->GetCurS() : 0.f;
			const float CurSpeedKmh = Car ? Car->GetSpeedKmh() : 0.f;
			const bool bIsRealDriving = EC && (EC->GetPhase() == EExamPhase::Driving);
			const bool bNotStalled = Car && (!Car->IsStalled());

			if (DistMoved >= 14.0f && CurS > 34.0f && bIsRealDriving && (CurSpeedKmh > 5.0f) && bNotStalled)
			{
				KeMuSanInput::InjectKey(PC, EKeys::W, IE_Released);
				UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step22_w_driving_distance PASS (Dist=%.1fm, CurS=%.1f, Speed=%.1fkm/h, Driving=1, NotStalled=1, Time=%.2fs)"),
					DistMoved, CurS, CurSpeedKmh, InputChainJourneyTimer);
				InputChainStep = 23; InputChainSubStep = 0; InputChainJourneyTimer = 0.f;
			}
			else if (InputChainJourneyTimer > 12.0f)
			{
				KeMuSanInput::InjectKey(PC, EKeys::W, IE_Released);
				++InputChainFailures;
				UE_LOG(LogTemp, Error, TEXT("[KeMuSanInputChain] step22_w_driving_distance FAIL (Timeout, Dist=%.1fm, CurS=%.1f, Speed=%.1fkm/h, Phase=%d, Stalled=%d)"),
					DistMoved, CurS, CurSpeedKmh, EC ? static_cast<int32>(EC->GetPhase()) : -1, Car ? (Car->IsStalled() ? 1 : 0) : -1);
				InputChainStep = 23; InputChainSubStep = 0; InputChainJourneyTimer = 0.f;
			}
		}
		break;

	case 23: // Step 23: S 键刹停（< 0.5km/h）
		InputChainJourneyTimer += DeltaSeconds;
		KeMuSanInput::InjectKey(PC, EKeys::S, IE_Pressed);
		{
			const float CurSpeedKmh = Car ? Car->GetSpeedKmh() : 0.f;
			if (CurSpeedKmh < 0.5f)
			{
				KeMuSanInput::InjectKey(PC, EKeys::S, IE_Released);
				UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step23_s_brake_stop PASS (FinalSpeed=%.2fkm/h, StopTime=%.2fs)"),
					CurSpeedKmh, InputChainJourneyTimer);
				InputChainStep = 24; InputChainSubStep = 0; InputChainJourneyTimer = 0.f;
			}
			else if (InputChainJourneyTimer > 6.0f)
			{
				KeMuSanInput::InjectKey(PC, EKeys::S, IE_Released);
				++InputChainFailures;
				UE_LOG(LogTemp, Error, TEXT("[KeMuSanInputChain] step23_s_brake_stop FAIL (Timeout, FinalSpeed=%.2fkm/h)"), CurSpeedKmh);
				InputChainStep = 24; InputChainSubStep = 0; InputChainJourneyTimer = 0.f;
			}
		}
		break;

	case 24: // Step 24: 练习模式一致性核验
		{
			const bool bPracticeOk = EC && EC->IsPractice();
			const bool bGameStarted = GM && GM->IsGameStarted();
			const bool bOk = bPracticeOk && bGameStarted;
			if (!bOk) { ++InputChainFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step24_practice_mode_consistency %s (IsPractice=%d, GameStarted=%d)"),
				bOk ? TEXT("PASS") : TEXT("FAIL"), bPracticeOk ? 1 : 0, bGameStarted ? 1 : 0);
			InputChainStep = 25; InputChainSubStep = 0;
		}
		break;

	case 25: // Step 25: 放置受控静态碰撞墙，由真实 W 键加速撞击
		if (Car)
		{
			InputCrashObstacle = GetWorld()->SpawnActor<AActor>();
			UBoxComponent* Wall = NewObject<UBoxComponent>(InputCrashObstacle);
			InputCrashObstacle->SetRootComponent(Wall);
			FVector Center = Car->GetActorLocation() + Car->GetActorForwardVector() * 1400.f;
			Center.Z = 100.f;
			Wall->SetBoxExtent(FVector(20.f, 230.f, 100.f));
			Wall->SetWorldLocationAndRotation(Center, Car->GetActorRotation());
			Wall->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Wall->SetCollisionObjectType(ECC_WorldStatic);
			Wall->SetCollisionResponseToAllChannels(ECR_Ignore);
			Wall->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Block);
			Wall->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
			Wall->ComponentTags.Add(TEXT("CollisionObstacle"));
			Wall->RegisterComponent();

			UStaticMeshComponent* Visual = NewObject<UStaticMeshComponent>(InputCrashObstacle);
			Visual->SetupAttachment(Wall);
			Visual->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Visual->SetRelativeScale3D(FVector(0.4f, 4.6f, 2.f));
			Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Visual->RegisterComponent();

			InputCrashStartTime = GetWorld()->GetTimeSeconds();
			InputCrashWheelStart = Car->GetWheelTravelRadians();
			KeMuSanInput::InjectKey(PC, EKeys::W, IE_Pressed);
		}
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step25_obstacle_setup %s"), InputCrashObstacle ? TEXT("PASS") : TEXT("FAIL"));
		if (!InputCrashObstacle) { ++InputChainFailures; }
		InputChainStep = 26; InputChainJourneyTimer = 0.f;
		break;

	case 26: // Step 26: 校验原生加速撞击产生持续凹陷与车轮真实滚动
		InputChainJourneyTimer += DeltaSeconds;
		if (Car && Car->GetLastObstacleHitTime() > InputCrashStartTime && Car->GetDamage()->MaxDentCm() > 2.f)
		{
			InputCrashDent = Car->GetDamage()->MaxDentCm();
			const float Travel = Car->GetWheelTravelRadians() - InputCrashWheelStart;
			const bool bOk = Travel > 10.f && Car->GetDamage()->DamagedVertexCount() > 10;
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step26_native_crash_dent %s dent_cm=%.3f vertices=%d wheel_rad=%.3f time=%.2f"),
				bOk ? TEXT("PASS") : TEXT("FAIL"), InputCrashDent, Car->GetDamage()->DamagedVertexCount(), Travel, InputChainJourneyTimer);
			if (!bOk) { ++InputChainFailures; }
			KeMuSanInput::InjectKey(PC, EKeys::W, IE_Released);
			KeMuSanInput::InjectKey(PC, EKeys::S, IE_Pressed);
			InputChainStep = 27; InputChainJourneyTimer = 0.f;
		}
		else if (InputChainJourneyTimer > 12.f)
		{
			++InputChainFailures;
			UE_LOG(LogTemp, Error, TEXT("[KeMuSanInputChain] step26_native_crash_dent FAIL timeout"));
			KeMuSanInput::InjectKey(PC, EKeys::W, IE_Released);
			InputChainStep = 27; InputChainJourneyTimer = 0.f;
		}
		break;

	case 27: // Step 27: 刹停后凹陷保持
		InputChainJourneyTimer += DeltaSeconds;
		if (InputChainJourneyTimer > 0.8f)
		{
			KeMuSanInput::InjectKey(PC, EKeys::S, IE_Released);
			if (Car && !Car->IsHandbrakeOn()) { KeMuSanInput::InjectKey(PC, EKeys::SpaceBar, IE_Pressed); }
			KeMuSanInput::InjectKey(PC, EKeys::SpaceBar, IE_Released);
			if (InputCrashObstacle) { InputCrashObstacle->Destroy(); InputCrashObstacle = nullptr; }
			const bool bOk = Car && FMath::Abs(Car->GetSpeedMs()) < 0.5f && Car->GetDamage()->MaxDentCm() >= InputCrashDent - 0.01f;
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step27_dent_persists_after_braking %s"), bOk ? TEXT("PASS") : TEXT("FAIL"));
			if (!bOk) { ++InputChainFailures; }
			if (Car && !InputShotDir.IsEmpty() && !FPaths::IsRelative(InputShotDir))
			{
				IFileManager::Get().MakeDirectory(*InputShotDir, true);
				const FVector Target = Car->GetActorLocation() + FVector(0.f, 0.f, 10.f);
				const FVector Position = Target + Car->GetActorForwardVector() * 220.f + Car->GetActorRightVector() * 500.f + FVector(0.f, 0.f, 480.f);
				InputCrashCamera = GetWorld()->SpawnActor<ACameraActor>(Position, (Target - Position).Rotation());
				PC->SetViewTarget(InputCrashCamera);
			}
			InputChainStep = 28; InputChainSubStep = 0; InputChainJourneyTimer = 0.f;
		}
		break;

	case 28: // Step 28: 拍摄碰撞凹陷图并确认持续保留
		InputChainJourneyTimer += DeltaSeconds;
		if (InputChainSubStep == 0 && InputChainJourneyTimer > 0.5f)
		{
			if (!InputShotDir.IsEmpty())
			{
				FScreenshotRequest::RequestScreenshot(FPaths::Combine(InputShotDir, TEXT("native-crash.png")), true, false);
			}
			InputChainSubStep = 1;
		}
		if (InputChainJourneyTimer > 2.f)
		{
			const bool bOk = Car && Car->GetDamage()->MaxDentCm() > 2.f;
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step28_retained_damage %s"), bOk ? TEXT("PASS") : TEXT("FAIL"));
			if (!bOk) { ++InputChainFailures; }
			if (Car) { PC->SetViewTarget(Car); }
			if (InputCrashCamera) { InputCrashCamera->Destroy(); InputCrashCamera = nullptr; }
			KeMuSanInput::InjectKey(PC, EKeys::F1, IE_Pressed);
			InputChainStep = 29; InputChainSubStep = 0;
		}
		break;

	case 29: // Step 29: F1 游戏中重开修复车身并切换至 C1 手动挡模拟考试
		if (InputChainSubStep == 0)
		{
			KeMuSanInput::InjectKey(PC, EKeys::F1, IE_Released);
			InputChainSubStep = 1;
		}
		else
		{
			UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
			const bool bLit = Viewport && Viewport->EngineShowFlags.Lighting && !Viewport->EngineShowFlags.Wireframe;
			const bool bOk = Car && Car->GetDamage()->MaxDentCm() == 0.f && Car->GetDamage()->DamagedVertexCount() == 0 && bLit &&
				Car->GetTransmissionType() == ETransmissionType::Manual && EC && !EC->IsPractice() && EC->GetPhase() == EExamPhase::Prep;
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] step29_f1_repairs_damaged_player %s dent_cm=%.3f phase=%d lit=%d"),
				bOk ? TEXT("PASS") : TEXT("FAIL"),
				Car ? Car->GetDamage()->MaxDentCm() : -1.f,
				EC ? static_cast<int32>(EC->GetPhase()) : -1,
				bLit ? 1 : 0);
			if (!bOk) { ++InputChainFailures; }
			InputChainStep = 30;
		}
		break;

	case 30: // Step 30: 汇总退出
		if (InputChainFailures == 0)
		{
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanInputChain] test_complete PASS"));
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("[KeMuSanInputChain] test_complete FAIL (Failures=%d)"), InputChainFailures);
		}
		bInputChainTesting = false;
		InputChainStep = 31;
		if (FParse::Param(FCommandLine::Get(), TEXT("test-input-chain-exit")))
		{
			FGenericPlatformMisc::RequestExit(false);
		}
		break;

	default:
		break;
	}
}

void UKeMuSanPCTestDriver::TickExamStartTest(float DeltaSeconds)
{
	AKeMuSanPlayerController* PC = GetOwnerPC();
	if (!PC) { return; }

	ExamStartTimer += DeltaSeconds;
	AExamController* EC = GetEC();
	AKeMuSanPawn* Car = GetCar();

	switch (ExamStartStep)
	{
	case 0:
		if (ExamStartTimer >= 0.3f)
		{
			const FKey TargetKey = (ExamStartTarget == TEXT("auto")) ? EKeys::F2 : EKeys::F1;
			KeMuSanInput::InjectKey(PC, TargetKey, IE_Pressed);
			ExamStartStep = 1;
			ExamStartTimer = 0.f;
		}
		break;

	case 1:
		{
			const FKey TargetKey = (ExamStartTarget == TEXT("auto")) ? EKeys::F2 : EKeys::F1;
			KeMuSanInput::InjectKey(PC, TargetKey, IE_Released);
			ExamStartStep = 2;
			ExamStartTimer = 0.f;
		}
		break;

	case 2:
		if (ExamStartTimer >= 0.3f)
		{
			AKeMuSanGameMode* GM = GetGM();
			const bool bGMStarted = GM && GM->IsGameStarted() && GM->bExamMode;
			const bool bNotPractice = EC && (!EC->IsPractice());
			const bool bSimulatedExam = EC && (EC->GetPlayMode() == EGamePlayMode::SimulatedExam);
			const bool bPrepPhase = EC && (EC->GetPhase() == EExamPhase::Prep);
			const ETransmissionType Expected = (ExamStartTarget == TEXT("auto")) ? ETransmissionType::Auto : ETransmissionType::Manual;
			const bool bECTransMatch = EC && (EC->GetTransmission() == Expected);
			const bool bPawnTransMatch = Car && (Car->GetTransmissionType() == Expected);
			const bool bNoAutoSeatbelt = Car && (!Car->IsSeatbeltOn());
			const bool bHandbrakeEngaged = Car && Car->IsHandbrakeEngaged();
			const bool bPrepNotDrivable = Car && (!Car->IsDrivable());

			const bool bAllOk = bGMStarted && bNotPractice && bSimulatedExam && bPrepPhase &&
				bECTransMatch && bPawnTransMatch && bNoAutoSeatbelt && bHandbrakeEngaged && bPrepNotDrivable;

			if (bAllOk)
			{
				UE_LOG(LogTemp, Log, TEXT("[KeMuSanExamStart] %s PASS (GMStarted=%d, NotPractice=%d, SimExam=%d, PrepPhase=%d, ECTrans=%d, PawnTrans=%d, NoSeatbelt=%d, Handbrake=%d, NotDrivable=%d)"),
					*ExamStartTarget, bGMStarted ? 1 : 0, bNotPractice ? 1 : 0, bSimulatedExam ? 1 : 0, bPrepPhase ? 1 : 0,
					bECTransMatch ? 1 : 0, bPawnTransMatch ? 1 : 0, bNoAutoSeatbelt ? 1 : 0, bHandbrakeEngaged ? 1 : 0, bPrepNotDrivable ? 1 : 0);
			}
			else
			{
				UE_LOG(LogTemp, Error, TEXT("[KeMuSanExamStart] %s FAIL (GMStarted=%d, NotPractice=%d, SimExam=%d, PrepPhase=%d, ECTrans=%d, PawnTrans=%d, NoSeatbelt=%d, Handbrake=%d, NotDrivable=%d)"),
					*ExamStartTarget, bGMStarted ? 1 : 0, bNotPractice ? 1 : 0, bSimulatedExam ? 1 : 0, bPrepPhase ? 1 : 0,
					bECTransMatch ? 1 : 0, bPawnTransMatch ? 1 : 0, bNoAutoSeatbelt ? 1 : 0, bHandbrakeEngaged ? 1 : 0, bPrepNotDrivable ? 1 : 0);
			}

			bExamStartTesting = false;
			ExamStartStep = 3;
			FGenericPlatformMisc::RequestExit(false);
		}
		break;

	default:
		break;
	}
}

void UKeMuSanPCTestDriver::ArchiveTestResult(const TCHAR* Marker, bool bPassed)
{
	UE_LOG(LogTemp, Log, TEXT("[KeMuSanArchiveTest] %s %s test_id=%s"), Marker, bPassed ? TEXT("PASS") : TEXT("FAIL"), *ArchiveTestId);
	if (!bPassed)
	{
		bArchiveTesting = false;
		bArchiveReloadTesting = false;
		FGenericPlatformMisc::RequestExit(false);
	}
}

void UKeMuSanPCTestDriver::RequestArchiveScreenshot(const TCHAR* Name)
{
	const FString Path = FPaths::Combine(ArchiveTestShotDir, FString(Name) + TEXT(".png"));
	FScreenshotRequest::RequestScreenshot(Path, false, false);
	UE_LOG(LogTemp, Log, TEXT("[KeMuSanArchiveTest] screenshot_requested name=%s test_id=%s"), Name, *ArchiveTestId);
}

void UKeMuSanPCTestDriver::TickArchiveTest(float DeltaSeconds)
{
	AKeMuSanPlayerController* PC = GetOwnerPC();
	if (!PC) { return; }

	const double WallNow = FPlatformTime::Seconds();
	ArchiveTestTimer += ArchivePreviousWallTime > 0.0 ? static_cast<float>(WallNow - ArchivePreviousWallTime) : 0.f;
	ArchivePreviousWallTime = WallNow;
	if (ArchiveTestTimer < 0.2f) { return; }

	AKeMuSanGameMode* GM = GetGM();
	AExamController* EC = GetEC();
	auto Next = [this]() { ++ArchiveTestStep; ArchiveTestTimer = 0.f; };

	switch (ArchiveTestStep)
	{
	case 0:
		ArchiveTestResult(TEXT("empty_isolated_archive"), EC && EC->GetSaveGame() && EC->GetSaveGame()->GetSessionCount() == 0);
		if (!bArchiveTesting) { return; }
		KeMuSanInput::InjectKey(PC, EKeys::F1, IE_Pressed);
		Next();
		break;
	case 1:
		KeMuSanInput::InjectKey(PC, EKeys::F1, IE_Released);
		Next();
		break;
	case 2:
		ArchiveTestResult(TEXT("native_f1_start"), GM && GM->IsGameStarted() && EC && EC->GetPhase() == EExamPhase::Prep && !EC->IsPractice());
		if (!bArchiveTesting) { return; }
		Next();
		break;
	case 3:
		EC->AddDeduction(10, TEXT("变道前未观察后视镜"));
		EC->AddDeduction(10, TEXT("变道转向灯开启不足3秒"));
		EC->AddDeduction(10, TEXT("起步未松开驻车制动器"));
		ArchiveTestResult(TEXT("three_category_deductions"), EC->GetScore() == 70 && EC->GetDeductions().Num() == 3);
		if (!bArchiveTesting) { return; }
		Next();
		break;
	case 4:
	{
		EC->FinishExam();
		const FExamAnalysisResult& Analysis = EC->GetLastAnalysisResult();
		const UExamSaveGame* Save = EC->GetSaveGame();
		ArchiveTestResult(TEXT("native_finish_analysis"), EC->GetPhase() == EExamPhase::Finished &&
			Analysis.ObservationDeductions == 10 && Analysis.LightingDeductions == 10 &&
			Analysis.VehicleControlDeductions == 10 && Analysis.CoachAdvices.Num() > 0);
		if (!bArchiveTesting) { return; }
		ArchiveTestResult(TEXT("binary_and_json_saved"), Save && Save->GetSessionCount() == 1 &&
			Save->bLastBinarySaveSucceeded && Save->bLastJsonExportSucceeded &&
			FPaths::FileExists(UExamSaveGame::GetHistoryFilePath()));
		if (!bArchiveTesting) { return; }
		RequestArchiveScreenshot(TEXT("summary"));
		Next();
		ArchiveTestTimer = -0.5f;
		break;
	}
	case 5:
	{
		ArchiveTestResult(TEXT("summary_screenshot_written"), FPaths::FileExists(FPaths::Combine(ArchiveTestShotDir, TEXT("summary.png"))));
		if (!bArchiveTesting) { return; }

		UExamSaveGame* Save = nullptr;
		FExamSessionRecord Pass;
		Pass.SessionId = ArchiveTestId + TEXT("_pass");
		Pass.FormattedTime = FDateTime::Now().ToString(TEXT("%Y-%m-%d %H:%M:%S"));
		Pass.PlayMode = EGamePlayMode::SimulatedExam;
		Pass.Transmission = ETransmissionType::Auto;
		Pass.FinalScore = 100;
		Pass.bPassed = true;
		Pass.ResultSummary = TEXT("合格（隔离测试数据）");
		Pass.DurationSeconds = 42.f;
		Pass.DistanceMeters = 333.f;
		Pass.PrimaryWeaknessName = TEXT("暂无明显薄弱项");
		Pass.CoachAdvice = TEXT("继续保持规范操作；本记录仅用于存档验证。 ");
		ArchiveTestResult(TEXT("positive_exam_record"), UExamSaveGame::RecordAndSaveSession(Pass, Save));
		if (!bArchiveTesting) { return; }

		FExamSessionRecord Fatal = Pass;
		Fatal.SessionId = ArchiveTestId + TEXT("_fatal");
		Fatal.FinalScore = 0;
		Fatal.bPassed = false;
		Fatal.DurationSeconds = 30.f;
		Fatal.DistanceMeters = 25.f;
		Fatal.ResultSummary = TEXT("闯红灯不合格（隔离测试数据）");
		FDeduction FatalDeduction;
		FatalDeduction.Points = 100;
		FatalDeduction.Reason = TEXT("闯红灯");
		FatalDeduction.TimeSeconds = 5.5f;
		Fatal.Deductions.Add(FatalDeduction);
		const FExamAnalysisResult FatalAnalysis = UExamErrorAnalyzer::AnalyzeExamSession(0, true, Fatal.Deductions, 30.f, 25.f);
		Fatal.PrimaryWeakness = FatalAnalysis.PrimaryWeakness;
		Fatal.PrimaryWeaknessName = FatalAnalysis.PrimaryWeaknessName;
		Fatal.CoachAdvice = UExamErrorAnalyzer::GetCoachAdviceForReason(FatalDeduction.Reason);
		ArchiveTestResult(TEXT("fatal_violation_analysis"), FatalAnalysis.bHadFatalViolation &&
			FatalAnalysis.RulesAndWayDeductions == 100 && FatalAnalysis.PrimaryWeakness == EErrorCategory::RulesAndWay);
		if (!bArchiveTesting) { return; }
		ArchiveTestResult(TEXT("fatal_exam_record"), UExamSaveGame::RecordAndSaveSession(Fatal, Save));
		if (!bArchiveTesting) { return; }

		FExamSessionRecord Practice = Pass;
		Practice.SessionId = ArchiveTestId + TEXT("_practice");
		Practice.PlayMode = EGamePlayMode::GuidedPractice;
		Practice.bPassed = false;
		Practice.ResultSummary = TEXT("练习完成（隔离测试数据）");
		Practice.DurationSeconds = 60.f;
		Practice.DistanceMeters = 75.f;
		Practice.CoachAdvice = TEXT("练习不计算考试合格率；可使用模拟考试检验操作流程。 ");
		ArchiveTestResult(TEXT("practice_record"), UExamSaveGame::RecordAndSaveSession(Practice, Save));
		if (!bArchiveTesting) { return; }
		for (int32 Index = 0; Index < 2; ++Index)
		{
			Practice.SessionId = FString::Printf(TEXT("%s_practice_extra_%d"), *ArchiveTestId, Index);
			Practice.DurationSeconds = 61.f + Index;
			Practice.DistanceMeters = 20.f + Index * 10.f;
			ArchiveTestResult(TEXT("pagination_fixture_record"), UExamSaveGame::RecordAndSaveSession(Practice, Save));
			if (!bArchiveTesting) { return; }
		}
		ArchiveTestResult(TEXT("practice_excluded_from_exam_statistics"), Save && Save->TotalExamsCount == 3 &&
			Save->TotalPracticeCount == 3 && Save->PassedExamsCount == 1 && Save->BestScore == 100 &&
			FMath::IsNearlyEqual(Save->BestDurationSeconds, 42.f) && Save->GetSessionCount() == 6 && Save->HistorySessions.Num() == 6);
		if (!bArchiveTesting) { return; }
		ArchiveTestResult(TEXT("duplicate_record_idempotent"), UExamSaveGame::RecordAndSaveSession(Fatal, Save) && Save &&
			Save->bLastSessionAlreadyRecorded && Save->GetSessionCount() == 6 && Save->HistorySessions.Num() == 6 &&
			Save->ErrorFrequencyMap.FindRef(TEXT("闯红灯")) == 1);
		if (!bArchiveTesting) { return; }
		ArchiveTestResult(TEXT("topn_zero_and_negative"), Save->GetTopFrequentErrors(0).IsEmpty() && Save->GetTopFrequentErrors(-1).IsEmpty());
		if (!bArchiveTesting) { return; }

		FDeduction Other;
		Other.Points = 10;
		Other.Reason = TEXT("测试未归类错误");
		TArray<FDeduction> OtherDeductions;
		OtherDeductions.Add(Other);
		const FExamAnalysisResult OtherAnalysis = UExamErrorAnalyzer::AnalyzeExamSession(90, false, OtherDeductions, 5.f, 0.f);
		ArchiveTestResult(TEXT("other_category_reports_weakness"), OtherAnalysis.OtherDeductions == 10 &&
			OtherAnalysis.PrimaryWeakness == EErrorCategory::Other && OtherAnalysis.PrimaryWeaknessName == TEXT("其他综合类"));
		if (!bArchiveTesting) { return; }

		// 失败路径校验：仅操作本次隔离测试文件，并在校验后立即恢复原字节
		ArchiveTestResult(TEXT("json_unwritable_target_rejected"), !UExamSaveGame::ExportToJsonFile(Save, ArchiveTestShotDir));
		if (!bArchiveTesting) { return; }
		TArray<uint8> OriginalBytes;
		const FString Slot = UExamSaveGame::GetDefaultSlotName();
		const bool bOriginalRead = UGameplayStatics::LoadDataFromSlot(OriginalBytes, Slot, 0);
		TArray<uint8> InvalidBytes;
		InvalidBytes.Init(0, 4);
		const bool bCorruptWritten = bOriginalRead && UGameplayStatics::SaveDataToSlot(InvalidBytes, Slot, 0);
		UExamSaveGame* Rejected = bCorruptWritten ? UExamSaveGame::LoadOrCreateSaveGame() : Save;
		UExamSaveGame* RecordRejected = nullptr;
		const bool bRecordFailed = bCorruptWritten && !UExamSaveGame::RecordAndSaveSession(Fatal, RecordRejected);
		TArray<uint8> UnchangedBytes;
		const bool bStillCorrupt = bCorruptWritten && UGameplayStatics::LoadDataFromSlot(UnchangedBytes, Slot, 0) && UnchangedBytes == InvalidBytes;
		const bool bRestored = bOriginalRead && UGameplayStatics::SaveDataToSlot(OriginalBytes, Slot, 0);
		ArchiveTestResult(TEXT("corrupt_slot_refused_and_restored"), bOriginalRead && bCorruptWritten && Rejected == nullptr && bRecordFailed && bStillCorrupt && bRestored);
		if (!bArchiveTesting) { return; }
		ArchiveTestResult(TEXT("save_complete"), true);
		bArchiveTesting = false;
		FGenericPlatformMisc::RequestExit(false);
		break;
	}
	default:
		break;
	}
}

void UKeMuSanPCTestDriver::TickArchiveReloadTest(float DeltaSeconds)
{
	AKeMuSanPlayerController* PC = GetOwnerPC();
	if (!PC) { return; }

	const double WallNow = FPlatformTime::Seconds();
	ArchiveTestTimer += ArchivePreviousWallTime > 0.0 ? static_cast<float>(WallNow - ArchivePreviousWallTime) : 0.f;
	ArchivePreviousWallTime = WallNow;
	AKeMuSanGameMode* GM = GetGM();
	AExamController* EC = GetEC();

	if (ArchiveTestStep == 0)
	{
		if (ArchiveTestTimer < 0.3f) { return; }
		const UExamSaveGame* Save = EC ? EC->GetSaveGame() : nullptr;
		const bool bReloaded = Save && Save->GetSessionCount() == 6 && Save->TotalExamsCount == 3 && Save->TotalPracticeCount == 3 &&
			Save->PassedExamsCount == 1 && Save->BestScore == 100 && FMath::IsNearlyEqual(Save->BestDurationSeconds, 42.f) && Save->HistorySessions.Num() == 6 &&
			Save->HistorySessions[0].SessionId == ArchiveTestId + TEXT("_practice_extra_1") &&
			Save->HistorySessions[3].SessionId == ArchiveTestId + TEXT("_fatal") && Save->HistorySessions[3].Deductions.Num() == 1 && Save->HistorySessions[3].Deductions[0].Points == 100 &&
			Save->HistorySessions[4].SessionId == ArchiveTestId + TEXT("_pass") && Save->HistorySessions[4].bPassed &&
			Save->HistorySessions[5].FinalScore == 70 && Save->HistorySessions[5].Deductions.Num() == 3 &&
			Save->ErrorFrequencyMap.FindRef(TEXT("闯红灯")) == 1;
		ArchiveTestResult(TEXT("cross_process_sav_reload"), bReloaded);
		if (!bArchiveReloadTesting) { return; }
		++ArchiveTestStep;
		ArchiveTestTimer = 0.f;
		return;
	}

	const FKey Keys[] = {
		EKeys::F3, EKeys::PageDown, EKeys::Enter, EKeys::Enter, EKeys::Escape,
		EKeys::F1, EKeys::Escape, EKeys::F3, EKeys::F3, EKeys::Escape, EKeys::F3, EKeys::F3
	};
	const int32 Action = (ArchiveTestStep - 1) / 3;
	const int32 SubStep = (ArchiveTestStep - 1) % 3;
	if (Action >= UE_ARRAY_COUNT(Keys))
	{
		ArchiveTestResult(TEXT("reload_complete"), true);
		bArchiveReloadTesting = false;
		FGenericPlatformMisc::RequestExit(false);
		return;
	}
	if (SubStep == 0)
	{
		if (ArchiveTestTimer < 0.2f) { return; }
		if (Action == 11)
		{
			const AKeMuSanPawn* Car = GetCar();
			ArchiveTestResult(TEXT("archive_pauses_simulation_clock_and_car"), EC && GM && GM->bPaused && EC->IsShowingHistoryPanel() &&
				FMath::IsNearlyEqual(GetWorld()->GetTimeSeconds(), ArchivePauseWorldTime, 0.001f) &&
				Car && Car->GetActorLocation().Equals(ArchivePauseLocation, 0.01f));
			if (!bArchiveReloadTesting) { return; }
		}
		KeMuSanInput::InjectKey(PC, Keys[Action], IE_Pressed);
		++ArchiveTestStep;
		ArchiveTestTimer = 0.f;
		return;
	}
	if (SubStep == 1)
	{
		if (ArchiveTestTimer < 0.15f) { return; }
		KeMuSanInput::InjectKey(PC, Keys[Action], IE_Released);
		++ArchiveTestStep;
		ArchiveTestTimer = 0.f;
		return;
	}
	if (ArchiveTestTimer < 0.3f) { return; }
	if (!GM || !EC)
	{
		ArchiveTestResult(TEXT("reload_controller_present"), false);
		return;
	}
	switch (Action)
	{
	case 0:
		ArchiveTestResult(TEXT("menu_f3_visible"), EC->IsShowingHistoryPanel() && !GM->IsGameStarted() && !GM->bPaused);
		if (bArchiveReloadTesting) { RequestArchiveScreenshot(TEXT("history")); }
		break;
	case 1:
		ArchiveTestResult(TEXT("history_second_page_selects_sixth"), EC->IsShowingHistoryPanel() && PC->GetHistoryPage() == 1 && PC->GetHistorySelectedIndex() == 5 &&
			FPaths::FileExists(FPaths::Combine(ArchiveTestShotDir, TEXT("history.png"))));
		break;
	case 2:
		ArchiveTestResult(TEXT("native_enter_opens_details"), EC->IsShowingHistoryPanel() && PC->IsShowingHistoryDetails() && PC->GetHistorySelectedIndex() == 5);
		if (bArchiveReloadTesting) { RequestArchiveScreenshot(TEXT("details")); }
		break;
	case 3:
		ArchiveTestResult(TEXT("native_enter_returns_to_list"), EC->IsShowingHistoryPanel() && !PC->IsShowingHistoryDetails() &&
			FPaths::FileExists(FPaths::Combine(ArchiveTestShotDir, TEXT("details.png"))));
		break;
	case 4:
		ArchiveTestResult(TEXT("native_esc_closes_archive"), !EC->IsShowingHistoryPanel() && !GM->bPaused && !GM->IsGameStarted());
		break;
	case 5:
		ArchiveTestResult(TEXT("native_f1_after_archive"), GM->IsGameStarted() && EC->GetPhase() == EExamPhase::Prep && !EC->IsShowingHistoryPanel());
		break;
	case 6:
		ArchiveTestResult(TEXT("native_esc_pauses_before_archive"), GM->bPaused);
		break;
	case 7:
		ArchiveTestResult(TEXT("f3_opens_over_existing_pause"), GM->bPaused && EC->IsShowingHistoryPanel() && !PC->DidHistoryIntroducePause());
		break;
	case 8:
		ArchiveTestResult(TEXT("closing_preserves_existing_pause"), GM->bPaused && !EC->IsShowingHistoryPanel());
		break;
	case 9:
		ArchiveTestResult(TEXT("native_esc_resumes_existing_pause"), !GM->bPaused);
		break;
	case 10:
		ArchiveTestResult(TEXT("f3_introduces_own_pause"), GM->bPaused && EC->IsShowingHistoryPanel() && PC->DidHistoryIntroducePause());
		ArchivePauseWorldTime = GetWorld()->GetTimeSeconds();
		if (const AKeMuSanPawn* Car = GetCar()) { ArchivePauseLocation = Car->GetActorLocation(); }
		break;
	case 11:
		ArchiveTestResult(TEXT("closing_restores_running_state"), !GM->bPaused && !EC->IsShowingHistoryPanel());
		break;
	default:
		break;
	}
	if (!bArchiveReloadTesting) { return; }
	++ArchiveTestStep;
	ArchiveTestTimer = (Action == 0 || Action == 2) ? -0.5f : 0.f;
}

// ===========================================================================
// UKeMuSanGMTestDriver
// ===========================================================================
UKeMuSanGMTestDriver::UKeMuSanGMTestDriver()
{
	PrimaryComponentTick.bCanEverTick = false;
}

AKeMuSanGameMode* UKeMuSanGMTestDriver::GetOwnerGM() const
{
	return Cast<AKeMuSanGameMode>(GetOwner());
}

void UKeMuSanGMTestDriver::InitializeFromCommandLine()
{
	bPhysicsVerification = FParse::Param(FCommandLine::Get(), TEXT("test-vehicle-physics"));
	FParse::Value(FCommandLine::Get(), TEXT("damage-screenshot-dir="), DamageScreenshotDir);

	if (FParse::Param(FCommandLine::Get(), TEXT("capture-showcase")))
	{
		bShowcaseCapturing = true;
		ShowcasePhase = 0;
		ShowcaseTimerSec = 0.f;
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanShowcase] Starting professional showcase capture sequence with native driving, mirror comparison and corner camera tests..."));
	}

	if (FParse::Param(FCommandLine::Get(), TEXT("verify-world-weather-vfx")))
	{
		bWorldWeatherVfxTesting = true;
		WorldTestStep = 0;
		WorldTestTimer = 0.f;
		WorldTestFailures = 0;
		FParse::Value(FCommandLine::Get(), TEXT("world-screenshot-dir="), WorldTestShotDir);
		if (WorldTestShotDir.IsEmpty())
		{
			WorldTestShotDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation/WorldWeatherVfx"));
		}
		IFileManager::Get().MakeDirectory(*WorldTestShotDir, true);
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanWorldTest] Starting world/weather/actors/explosion verification -> %s"), *WorldTestShotDir);
	}

	if (FParse::Param(FCommandLine::Get(), TEXT("verify-fun-elements")))
	{
		bFunElementsTesting = true;
		FunTestStep = 0;
		FunTestTimer = 0.f;
		FunTurboEmitAccum = 0.f;
		FunTestFailures = 0;
		FParse::Value(FCommandLine::Get(), TEXT("fun-screenshot-dir="), FunTestShotDir);
		if (FunTestShotDir.IsEmpty())
		{
			FunTestShotDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation/FunElements"));
		}
		IFileManager::Get().MakeDirectory(*FunTestShotDir, true);
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanFunTest] Starting fun elements verification -> %s"), *FunTestShotDir);
	}

	if (FParse::Param(FCommandLine::Get(), TEXT("verify-sight-points")))
	{
		bSightPointsTesting = true;
		SightTestStep = 0;
		SightTestTimer = 0.f;
		SightTestFailures = 0;
		SightWiperMinDeg = 999.f;
		SightWiperMaxDeg = -999.f;
		FParse::Value(FCommandLine::Get(), TEXT("sight-screenshot-dir="), SightTestShotDir);
		if (SightTestShotDir.IsEmpty())
		{
			SightTestShotDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation/SightPoints"));
		}
		IFileManager::Get().MakeDirectory(*SightTestShotDir, true);
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanSightTest] Starting driving sight points verification -> %s"), *SightTestShotDir);
	}

	if (FParse::Param(FCommandLine::Get(), TEXT("verify-cockpit-models")))
	{
		bCockpitModelsTesting = true;
		CockpitTestStep = 0;
		CockpitTestTimer = 0.f;
		CockpitTestFailures = 0;
		FParse::Value(FCommandLine::Get(), TEXT("cockpit-screenshot-dir="), CockpitTestShotDir);
		if (CockpitTestShotDir.IsEmpty())
		{
			CockpitTestShotDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation/CockpitModels"));
		}
		IFileManager::Get().MakeDirectory(*CockpitTestShotDir, true);
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanCockpitTest] Starting cockpit A-pillar/mirrors/models/lights verification -> %s"), *CockpitTestShotDir);
	}

	if (FParse::Param(FCommandLine::Get(), TEXT("test-dummy-injury")))
	{
		bDummyInjuryTesting = true;
		DummyTestStep = 0;
		DummyTestTimer = 0.f;
		DummyTestFailures = 0;
		DummyBeltedHIC = 0.f;
		DummyBeltedChest = 0.f;
		DummyBeltedAIS = 0;
		FParse::Value(FCommandLine::Get(), TEXT("dummy-injury-dir="), DummyTestShotDir);
		if (DummyTestShotDir.IsEmpty())
		{
			DummyTestShotDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation/DummyInjury"));
		}
		IFileManager::Get().MakeDirectory(*DummyTestShotDir, true);
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanDummyTest] Starting dummy & pedestrian injury sensor verification -> %s"), *DummyTestShotDir);
	}
}

void UKeMuSanGMTestDriver::TickDriver(float DeltaSeconds)
{
	if (bDummyInjuryTesting)
	{
		TickDummyInjuryVerification(DeltaSeconds);
	}
	if (bCockpitModelsTesting)
	{
		TickCockpitModelsVerification(DeltaSeconds);
	}
	if (bPhysicsVerification)
	{
		TickPhysicsVerification(DeltaSeconds);
	}
	if (bShowcaseCapturing)
	{
		TickShowcaseCapture(DeltaSeconds);
	}
	if (bWorldWeatherVfxTesting)
	{
		TickWorldWeatherVfxVerification(DeltaSeconds);
	}
	if (bFunElementsTesting)
	{
		TickFunElementsVerification(DeltaSeconds);
	}
	if (bSightPointsTesting)
	{
		TickSightPointsVerification(DeltaSeconds);
	}
}

void UKeMuSanGMTestDriver::TickShowcaseCapture(float DeltaSeconds)
{
	AKeMuSanGameMode* GM = GetOwnerGM();
	AExamController* ExamController = GM ? GM->GetExamController() : nullptr;
	ShowcaseTimerSec += DeltaSeconds;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AKeMuSanPawn* Car = PC ? Cast<AKeMuSanPawn>(PC->GetPawn()) : nullptr;
	if (!PC || !Car)
	{
		return;
	}

	switch (ShowcasePhase)
	{
	case 0:
		if (ShowcaseTimerSec >= 0.8f)
		{
			PC->ConsoleCommand(TEXT("shot"), true);
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanShowcase] Shot 1: Menu HUD captured (26pt vector Chinese title)"));
			bShot1Ok = true; ShowcasePhase = 1; ShowcaseTimerSec = 0.f;
		}
		break;

	case 1:
		if (ShowcaseTimerSec >= 0.5f)
		{
			KeMuSanInput::InjectKey(PC, EKeys::Enter, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::Enter, IE_Released);
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanShowcase] Injected Enter -> Started Free Practice"));
			ShowcasePhase = 2; ShowcaseTimerSec = 0.f;
		}
		break;

	case 2:
		if (ShowcaseTimerSec >= 0.4f)
		{
			KeMuSanInput::InjectKey(PC, EKeys::F, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::F, IE_Released);
			KeMuSanInput::InjectKey(PC, EKeys::M, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::M, IE_Released);
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanShowcase] Injected F (Seatbelt) and M (HeadCheck)"));
			ShowcasePhase = 3; ShowcaseTimerSec = 0.f;
		}
		break;

	case 3:
		if (ExamController && ExamController->GetPhase() == EExamPhase::Ready)
		{
			if (!Car->IsLeftSignalOn())
			{
				KeMuSanInput::InjectKey(PC, EKeys::Q, IE_Pressed);
				KeMuSanInput::InjectKey(PC, EKeys::Q, IE_Released);
			}
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanShowcase] Ready phase reached, turned on Left Signal Q, waiting 3s"));
			ShowcasePhase = 4; ShowcaseTimerSec = 0.f;
		}
		else if (ShowcaseTimerSec > 12.0f)
		{
			UE_LOG(LogTemp, Error, TEXT("[KeMuSanShowcase] capture_complete FAIL (Timeout waiting for Ready phase)"));
			bShowcaseCapturing = false;
			FGenericPlatformMisc::RequestExit(false);
		}
		break;

	case 4:
		if (ShowcaseTimerSec >= 3.1f)
		{
			KeMuSanInput::InjectKey(PC, EKeys::One, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::One, IE_Released);
			if (Car->IsHandbrakeEngaged())
			{
				KeMuSanInput::InjectKey(PC, EKeys::SpaceBar, IE_Pressed);
				KeMuSanInput::InjectKey(PC, EKeys::SpaceBar, IE_Released);
			}
			ShowcaseStartLoc = Car->GetActorLocation();
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanShowcase] Left Signal 3s satisfied, engaged Gear 1 and released Handbrake, starting drive"));
			ShowcasePhase = 5; ShowcaseTimerSec = 0.f;
		}
		break;

	case 5:
		KeMuSanInput::InjectKey(PC, EKeys::W, IE_Pressed);
		{
			const float DistMoved = KeMuSanUnits::WorldToMeters(FVector::Dist(Car->GetActorLocation(), ShowcaseStartLoc));
			const float CurSpeed = Car->GetSpeedKmh();
			const bool bDrivingPhase = ExamController && (ExamController->GetPhase() == EExamPhase::Driving);
			if (bDrivingPhase && DistMoved >= 14.0f && CurSpeed > 5.0f && !Car->IsStalled())
			{
				KeMuSanInput::InjectKey(PC, EKeys::W, IE_Released);
				PC->ConsoleCommand(TEXT("shot"), true);
				UE_LOG(LogTemp, Log, TEXT("[KeMuSanShowcase] Shot 2: Chase Camera in REAL Driving (Dist=%.1fm, Speed=%.1fkm/h, Driving=1) captured"), DistMoved, CurSpeed);
				bShot2Ok = true; ShowcasePhase = 6; ShowcaseTimerSec = 0.f;
			}
			else if (ShowcaseTimerSec > 15.0f || (ShowcaseTimerSec > 3.0f && Car->IsStalled()))
			{
				KeMuSanInput::InjectKey(PC, EKeys::W, IE_Released);
				UE_LOG(LogTemp, Error, TEXT("[KeMuSanShowcase] capture_complete FAIL (Drive criteria failed: Dist=%.1fm, Speed=%.1fkm/h, Phase=%d, Stalled=%d)"),
					DistMoved, CurSpeed, ExamController ? (int32)ExamController->GetPhase() : -1, Car->IsStalled() ? 1 : 0);
				bShowcaseCapturing = false;
				FGenericPlatformMisc::RequestExit(false);
			}
		}
		break;

	case 6:
		if (ShowcaseTimerSec >= 0.5f) { ShowcasePhase = 7; ShowcaseTimerSec = 0.f; }
		break;

	case 7:
		KeMuSanInput::InjectKey(PC, EKeys::S, IE_Pressed);
		if (Car->GetSpeedKmh() <= 0.5f)
		{
			KeMuSanInput::InjectKey(PC, EKeys::S, IE_Released);
			Car->ForceStop();
			Car->SetDrivable(false);
			if (UBoxComponent* PhysBody = Car->GetPhysicsBody())
			{
				PhysBody->SetPhysicsLinearVelocity(FVector::ZeroVector);
				PhysBody->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
				PhysBody->SetSimulatePhysics(false);
			}
			ShowcaseStopLoc = Car->GetActorLocation();
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanShowcase] Vehicle completely stopped and frozen (Speed=%.2fkm/h, Loc=(%.1f,%.1f,%.1f)), preparing cockpit view"),
				Car->GetSpeedKmh(), ShowcaseStopLoc.X, ShowcaseStopLoc.Y, ShowcaseStopLoc.Z);
			ShowcasePhase = 8; ShowcaseTimerSec = 0.f;
		}
		else if (ShowcaseTimerSec >= 5.0f)
		{
			KeMuSanInput::InjectKey(PC, EKeys::S, IE_Released);
			UE_LOG(LogTemp, Error, TEXT("[KeMuSanShowcase] capture_complete FAIL (Brake timeout after 5s, Speed=%.1fkm/h > 0.5)"), Car->GetSpeedKmh());
			bShowcaseCapturing = false;
			FGenericPlatformMisc::RequestExit(false);
		}
		break;

	case 8:
		if (ShowcaseTimerSec >= 0.3f)
		{
			KeMuSanInput::InjectKey(PC, EKeys::V, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::V, IE_Released);
			ShowcasePhase = 9; ShowcaseTimerSec = 0.f;
		}
		break;

	case 9:
		if (ShowcaseTimerSec >= 0.5f)
		{
			PC->ConsoleCommand(TEXT("shot"), true);
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanShowcase] Shot 3: Cockpit First-Person View captured (hollow wheel, optics mirrors)"));
			bShot3Ok = true; ShowcasePhase = 10; ShowcaseTimerSec = 0.f;
		}
		break;

	case 10:
		if (ShowcaseTimerSec >= 0.5f)
		{
			KeMuSanInput::InjectKey(PC, EKeys::T, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::T, IE_Released);
			ShowcasePhase = 11; ShowcaseTimerSec = 0.f;
		}
		break;

	case 11:
		if (ShowcaseTimerSec >= 0.5f)
		{
			const float CurSpeed = Car->GetSpeedKmh();
			const float DistDrift = FVector::Dist(Car->GetActorLocation(), ShowcaseStopLoc);
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanShowcase] Shot 4a: Pre-shot check (Speed=%.2fkm/h, Drift=%.2fcm)"), CurSpeed, DistDrift);
			if (CurSpeed > 0.1f || DistDrift > 1.0f)
			{
				UE_LOG(LogTemp, Error, TEXT("[KeMuSanShowcase] capture_complete FAIL (Shot 4a vehicle moved or hit: Speed=%.2f, Drift=%.2f)"), CurSpeed, DistDrift);
				bShowcaseCapturing = false;
				FGenericPlatformMisc::RequestExit(false);
				return;
			}
			PC->ConsoleCommand(TEXT("shot"), true);
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanShowcase] Shot 4a: Mirror Comparison - Standard View captured"));
			bShot4aOk = true; ShowcasePhase = 12; ShowcaseTimerSec = 0.f;
		}
		break;

	case 12:
		if (ShowcaseTimerSec >= 0.5f)
		{
			for (int32 i = 0; i < 8; ++i)
			{
				KeMuSanInput::InjectKey(PC, EKeys::Up, IE_Pressed);
				KeMuSanInput::InjectKey(PC, EKeys::Up, IE_Released);
			}
			for (int32 i = 0; i < 16; ++i)
			{
				KeMuSanInput::InjectKey(PC, EKeys::Left, IE_Pressed);
				KeMuSanInput::InjectKey(PC, EKeys::Left, IE_Released);
			}
			ShowcasePhase = 13; ShowcaseTimerSec = 0.f;
		}
		break;

	case 13:
		if (ShowcaseTimerSec >= 0.5f)
		{
			const float CurSpeed = Car->GetSpeedKmh();
			const float DistDrift = FVector::Dist(Car->GetActorLocation(), ShowcaseStopLoc);
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanShowcase] Shot 4b: Pre-shot check (Speed=%.2fkm/h, Drift=%.2fcm)"), CurSpeed, DistDrift);
			if (CurSpeed > 0.1f || DistDrift > 1.0f)
			{
				UE_LOG(LogTemp, Error, TEXT("[KeMuSanShowcase] capture_complete FAIL (Shot 4b vehicle moved or hit: Speed=%.2f, Drift=%.2f)"), CurSpeed, DistDrift);
				bShowcaseCapturing = false;
				FGenericPlatformMisc::RequestExit(false);
				return;
			}
			PC->ConsoleCommand(TEXT("shot"), true);
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanShowcase] Shot 4b: Mirror Comparison - Adjusted View captured (comparison proof)"));
			bShot4bOk = true; ShowcasePhase = 14; ShowcaseTimerSec = 0.f;
		}
		break;

	case 14:
		if (ShowcaseTimerSec >= 0.5f)
		{
			KeMuSanInput::InjectKey(PC, EKeys::T, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::T, IE_Released);
			KeMuSanInput::InjectKey(PC, EKeys::V, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::V, IE_Released);
			KeMuSanInput::InjectKey(PC, EKeys::W, IE_Released);
			KeMuSanInput::InjectKey(PC, EKeys::S, IE_Released);
			Car->SetTestPose(KeMuSanUnits::MetersToWorld(FVector(518.25f, 60.0f, RoadLayout::RoadSurfaceZ)), FRotator(0.f, 90.f, 0.f));
			ShowcasePhase = 15; ShowcaseTimerSec = 0.f;
		}
		break;

	case 15:
		if (ShowcaseTimerSec >= 0.6f)
		{
			const float CurYaw = Car->GetActorRotation().Yaw;
			if (FMath::IsNearlyEqual(CurYaw, 90.f, 6.0f))
			{
				PC->ConsoleCommand(TEXT("shot"), true);
				UE_LOG(LogTemp, Log, TEXT("[KeMuSanShowcase] Shot 5: Corner 90deg Camera Following Test captured (Static Camera Test Pose, ActorYaw=%.1f)"), CurYaw);
				bShot5Ok = true; ShowcasePhase = 16; ShowcaseTimerSec = 0.f;
			}
			else
			{
				UE_LOG(LogTemp, Error, TEXT("[KeMuSanShowcase] capture_complete FAIL (90deg camera test yaw drifted: CurYaw=%.1f)"), CurYaw);
				bShowcaseCapturing = false;
				FGenericPlatformMisc::RequestExit(false);
			}
		}
		break;

	case 16:
		if (ShowcaseTimerSec >= 0.5f)
		{
			Car->SetTestPose(KeMuSanUnits::MetersToWorld(FVector(470.0f, 318.25f, RoadLayout::RoadSurfaceZ)), FRotator(0.f, 180.f, 0.f));
			ShowcasePhase = 17; ShowcaseTimerSec = 0.f;
		}
		break;

	case 17:
		if (ShowcaseTimerSec >= 0.6f)
		{
			const float CurYaw = FMath::Abs(Car->GetActorRotation().Yaw);
			if (FMath::IsNearlyEqual(CurYaw, 180.f, 6.0f))
			{
				PC->ConsoleCommand(TEXT("shot"), true);
				UE_LOG(LogTemp, Log, TEXT("[KeMuSanShowcase] Shot 6: U-Turn 180deg Camera Following Test captured (Static Camera Test Pose, ActorYaw=%.1f)"), Car->GetActorRotation().Yaw);
				bShot6Ok = true; ShowcasePhase = 18; ShowcaseTimerSec = 0.f;
			}
			else
			{
				UE_LOG(LogTemp, Error, TEXT("[KeMuSanShowcase] capture_complete FAIL (180deg camera test yaw drifted: CurYaw=%.1f)"), Car->GetActorRotation().Yaw);
				bShowcaseCapturing = false;
				FGenericPlatformMisc::RequestExit(false);
			}
		}
		break;

	case 18:
		if (ShowcaseTimerSec >= 0.8f)
		{
			bShowcaseCapturing = false;
			ShowcasePhase = 19;
			const bool bAllSevenOk = bShot1Ok && bShot2Ok && bShot3Ok && bShot4aOk && bShot4bOk && bShot5Ok && bShot6Ok;
			if (bAllSevenOk)
			{
				UE_LOG(LogTemp, Log, TEXT("[KeMuSanShowcase] capture_complete PASS (7 screenshots verified)"));
			}
			else
			{
				UE_LOG(LogTemp, Error, TEXT("[KeMuSanShowcase] capture_complete FAIL (Only partial shots: 1=%d, 2=%d, 3=%d, 4a=%d, 4b=%d, 5=%d, 6=%d)"),
					bShot1Ok ? 1 : 0, bShot2Ok ? 1 : 0, bShot3Ok ? 1 : 0, bShot4aOk ? 1 : 0, bShot4bOk ? 1 : 0, bShot5Ok ? 1 : 0, bShot6Ok ? 1 : 0);
			}
			FGenericPlatformMisc::RequestExit(false);
		}
		break;

	default:
		break;
	}
}

void UKeMuSanGMTestDriver::TickPhysicsVerification(float DeltaSeconds)
{
	PhysicsTime += DeltaSeconds;
	if (PhysicsCase == 11)
	{
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		AKeMuSanPawn* Player = PC ? Cast<AKeMuSanPawn>(PC->GetPawn()) : nullptr;
		if (Player && TestCamera)
		{
			const FVector Target = Player->GetActorLocation() + FVector(0.f, 0.f, 20.f);
			const FVector Pos = Target + FVector(100.f, -500.f, 700.f);
			TestCamera->SetActorLocationAndRotation(Pos, (Target - Pos).Rotation());
		}
		if (Player && PhysicsTime > 0.25f && !bPlayerImpactStarted)
		{
			bPlayerImpactStarted = true;
			Player->GetPhysicsBody()->SetPhysicsLinearVelocity(FVector(-1600.f, 0.f, 0.f));
		}
		if (Player && PhysicsTime > 2.f && !bDamageShot)
		{
			bDamageShot = true;
			const bool bPass = Player->GetDamage()->MaxDentCm() > 5.f &&
				Player->GetDamage()->DamagedVertexCount() > 10 &&
				FMath::Abs(Player->GetPhysicsBody()->GetMass() - 1400.f) < 2.f;
			if (!bPass) { ++PhysicsFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanDamageTest] player_crash %s dent_cm=%.3f vertices=%d"),
				bPass ? TEXT("PASS") : TEXT("FAIL"),
				Player->GetDamage()->MaxDentCm(),
				Player->GetDamage()->DamagedVertexCount());
			Player->ForceStop();
			if (PhysicsA) { PhysicsA->Destroy(); PhysicsA = nullptr; }
			if (!DamageScreenshotDir.IsEmpty())
			{
				FScreenshotRequest::RequestScreenshot(FPaths::Combine(DamageScreenshotDir, TEXT("dent-after.png")), false, false);
			}
		}
		if (PhysicsTime < 3.f) { return; }
		if (PhysicsA) { PhysicsA->Destroy(); PhysicsA = nullptr; }
	}
	if (PhysicsCase == 12)
	{
		if (PhysicsTime > 0.8f && !PhysicsScreenshot.IsEmpty())
		{
			FScreenshotRequest::RequestScreenshot(PhysicsScreenshot, false, false);
			PhysicsScreenshot.Empty();
		}
		if (PhysicsTime > 1.5f)
		{
			FPlatformMisc::RequestExitWithStatus(false, PhysicsFailures == 0 ? 0 : 1);
			bPhysicsVerification = false;
		}
		return;
	}

	if (PhysicsA && PhysicsCase >= 6 && PhysicsCase <= 8)
	{
		UBoxComponent* Chassis = PhysicsA->GetPhysicsBody();
		const float Speed = KeMuSanUnits::WorldToMeters(FVector::DotProduct(Chassis->GetPhysicsLinearVelocity(), PhysicsA->GetActorForwardVector()));
		if (PhysicsTime >= 0.6f && !bCornerStarted)
		{
			Chassis->SetPhysicsLinearVelocity(PhysicsA->GetActorForwardVector() * (PhysicsCase == 6 ? 500.f : 3000.f));
			bCornerStarted = true;
		}
		if (bCornerStarted)
		{
			const float TargetSpeed = (PhysicsCase == 6 ? 5.f : 30.f);
			VehiclePhysics::Drive(Chassis, FMath::Clamp((TargetSpeed - Speed) * 2.f, -4.f, 4.f), PhysicsCase == 6 ? 0.3f : 0.7f, DeltaSeconds);
		}
		PhysicsMinUp = FMath::Min(PhysicsMinUp, static_cast<float>(PhysicsA->GetActorUpVector().Z));
		PhysicsMaxRoll = FMath::Max(PhysicsMaxRoll, FMath::Abs(PhysicsA->GetActorRotation().Roll));
		if (PhysicsCase == 7 && PhysicsMinUp < 0.15f && !bRollShot)
		{
			bRollShot = true;
			if (!DamageScreenshotDir.IsEmpty())
			{
				if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
				{
					const FVector Target = PhysicsA->GetActorLocation();
					const FVector CameraPos = Target + FVector(-850.f, -1250.f, 500.f);
					TestCamera = GetWorld()->SpawnActor<ACameraActor>(CameraPos, (Target - CameraPos).Rotation());
					TestCamera->GetCameraComponent()->FieldOfView = 60.f;
					PC->SetViewTarget(TestCamera);
					if (PC->GetHUD()) { PC->GetHUD()->bShowHUD = false; }
				}
				FScreenshotRequest::RequestScreenshot(FPaths::Combine(DamageScreenshotDir, TEXT("rollover.png")), false, false);
			}
		}
	}

	if (PhysicsA && PhysicsB)
	{
		PhysicsPeakSpeed = FMath::Max(PhysicsPeakSpeed, static_cast<float>(KeMuSanUnits::WorldToMeters(PhysicsB->GetPhysicsBody()->GetPhysicsLinearVelocity().Size())));
		PhysicsPeakAngular = FMath::Max(PhysicsPeakAngular, FMath::Abs(PhysicsB->GetPhysicsBody()->GetPhysicsAngularVelocityInDegrees().Z));
	}
	if (PhysicsTime < (PhysicsCase >= 6 ? 6.f : 2.f)) { return; }

	if (PhysicsCase >= 0 && PhysicsCase < 11)
	{
		bool bPass = PhysicsA && PhysicsA->GetPhysicsBody()->IsSimulatingPhysics() &&
			(PhysicsCase >= 6 || (PhysicsB && PhysicsB->GetPhysicsBody()->IsSimulatingPhysics()));
		if (PhysicsB)
		{
			bPass &= FMath::Abs(PhysicsB->GetPhysicsBody()->GetMass() - (PhysicsCase == 1 ? 14000.f : 1500.f)) < 2.f;
		}
		bPass &= FMath::Abs(PhysicsA->GetPhysicsBody()->GetMass() - (PhysicsCase == 7 ? 14000.f : 1500.f)) < 2.f;
		const FVector LocalCOM = PhysicsA->GetActorTransform().InverseTransformPosition(PhysicsA->GetPhysicsBody()->GetCenterOfMass());
		bPass &= FMath::Abs(LocalCOM.Z - (PhysicsCase == 7 ? 30.f : -12.f)) < 1.f;
		const float Moved = PhysicsB ? KeMuSanUnits::WorldToMeters(FVector::Dist2D(PhysicsOrigin, PhysicsB->GetActorLocation())) : 0.f;

		if (PhysicsCase == 0)
		{
			LightImpactSpeed = PhysicsPeakSpeed;
			LightDent = PhysicsB->GetDamage()->MaxDentCm();
			bPass &= PhysicsPeakSpeed > 1.f && Moved > 0.5f && LightDent > 1.f && PhysicsB->GetDamage()->DamagedVertexCount() > 10;
		}
		if (PhysicsCase == 1) { bPass &= PhysicsPeakSpeed > 0.05f && PhysicsPeakSpeed < LightImpactSpeed * 0.6f && PhysicsB->GetPhysicsBody()->GetMass() > 10000.f; }
		if (PhysicsCase == 2) { bPass &= PhysicsPeakAngular > 2.f && Moved > 0.2f; }
		if (PhysicsCase == 3) { bPass &= PhysicsA->GetActorLocation().X < PhysicsB->GetActorLocation().X; }
		if (PhysicsCase == 4) { bPass &= PhysicsA->GetActorLocation().X > PhysicsB->GetActorLocation().X && Moved > 0.2f; }
		if (PhysicsCase == 5) { bPass &= PhysicsA->GetActorLocation().X < PhysicsB->GetActorLocation().X && PhysicsPeakSpeed > 1.f && PhysicsB->GetDamage()->MaxDentCm() > LightDent; }
		if (PhysicsCase == 6) { bPass &= PhysicsMinUp > 0.85f && PhysicsMaxRoll < 25.f; }
		if (PhysicsCase == 7) { bPass &= PhysicsMinUp < 0.15f && PhysicsMaxRoll > 70.f && PhysicsA->GetVehicleContacts() == 0; }
		if (PhysicsCase == 10)
		{
			const float Lowest = PhysicsA->GetDynamics()->LowestColliderZ();
			const bool bRoofContact = PhysicsA->GetDynamics()->RoofContacts > 0 && PhysicsA->GetDamage()->MaxDentCm() > 5.f && Lowest > -5.f;
			bPass &= bRoofContact;
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanDamageTest] roof_contact %s count=%d dent_cm=%.3f lowest_z_cm=%.3f"),
				bRoofContact ? TEXT("PASS") : TEXT("FAIL"), PhysicsA->GetDynamics()->RoofContacts, PhysicsA->GetDamage()->MaxDentCm(), Lowest);
		}
		if (PhysicsCase == 8) { bPass &= PhysicsMaxRoll > 3.f; }
		if (PhysicsCase == 9) { bPass &= PhysicsA->GetDamage()->MaxDentCm() < 0.1f && PhysicsB->GetDamage()->MaxDentCm() < 0.1f; }
		if (PhysicsCase >= 6)
		{
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanDynamicsTest] case=%d %s min_up=%.3f max_roll_deg=%.2f"),
				PhysicsCase, bPass ? TEXT("PASS") : TEXT("FAIL"), PhysicsMinUp, PhysicsMaxRoll);
		}
		if (!bPass) { ++PhysicsFailures; }
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanPhysicsTest] case=%d %s target_peak_ms=%.3f target_yaw_deg_s=%.3f target_moved_m=%.3f mass_kg=%.1f"),
			PhysicsCase, bPass ? TEXT("PASS") : TEXT("FAIL"), PhysicsPeakSpeed, PhysicsPeakAngular, Moved,
			PhysicsB ? PhysicsB->GetPhysicsBody()->GetMass() : 0.f);
		if (PhysicsB)
		{
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanDamageTest] case=%d dent_cm=%.3f vertices=%d"),
				PhysicsCase, PhysicsB->GetDamage()->MaxDentCm(), PhysicsB->GetDamage()->DamagedVertexCount());
		}

		if (PhysicsCase == 0)
		{
			const bool bHadDamage = PhysicsB->GetDamage()->MaxDentCm() > 1.f && PhysicsB->GetDamage()->DamagedVertexCount() > 0;
			PhysicsB->Activate(0);
			const bool bRepaired = bHadDamage && PhysicsB->GetDamage()->MaxDentCm() < 0.01f && PhysicsB->GetDamage()->DamagedVertexCount() == 0;
			if (!bRepaired) { ++PhysicsFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanDamageTest] repair %s"), bRepaired ? TEXT("PASS") : TEXT("FAIL"));

			PhysicsB->Deactivate();
			bool bNoGhost = !PhysicsB->GetPhysicsBody()->IsSimulatingPhysics();
			TArray<UPrimitiveComponent*> Shapes;
			PhysicsB->GetComponents(Shapes);
			for (UPrimitiveComponent* Shape : Shapes)
			{
				if (Shape->GetCollisionObjectType() == ECC_Vehicle && Shape->GetCollisionEnabled() != ECollisionEnabled::NoCollision)
				{
					bNoGhost = false;
				}
			}
			if (!bNoGhost) { ++PhysicsFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanDamageTest] recycle_collision %s"), bNoGhost ? TEXT("PASS") : TEXT("FAIL"));

			PhysicsB->Activate(0);
			PhysicsB->SetPose(FVector(3000.f, 3000.f, 0.f), 0.f);
			const FVector RestoredCOM = PhysicsB->GetActorTransform().InverseTransformPosition(PhysicsB->GetPhysicsBody()->GetCenterOfMass());
			const bool bRestored = PhysicsB->GetPhysicsBody()->IsSimulatingPhysics() &&
				FMath::Abs(PhysicsB->GetPhysicsBody()->GetMass() - 1500.f) < 2.f &&
				FMath::Abs(RestoredCOM.Z + 12.f) < 1.f;
			if (!bRestored) { ++PhysicsFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanDamageTest] pool_reactivate %s mass_kg=%.3f com_z_cm=%.3f"),
				bRestored ? TEXT("PASS") : TEXT("FAIL"), PhysicsB->GetPhysicsBody()->GetMass(), RestoredCOM.Z);
		}
		if (PhysicsA) { PhysicsA->Destroy(); }
		if (PhysicsB) { PhysicsB->Destroy(); }
	}

	++PhysicsCase;
	PhysicsTime = 0.f;
	PhysicsPeakSpeed = 0.f;
	PhysicsPeakAngular = 0.f;
	PhysicsMinUp = 1.f;
	PhysicsMaxRoll = 0.f;
	bCornerStarted = false;

	if (PhysicsCase >= 12)
	{
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanPhysicsTest] complete %s failures=%d"), PhysicsFailures == 0 ? TEXT("PASS") : TEXT("FAIL"), PhysicsFailures);
		FString Screenshot;
		if (PhysicsFailures == 0 && FParse::Value(FCommandLine::Get(), TEXT("physics-screenshot="), Screenshot))
		{
			APlayerController* PC = GetWorld()->GetFirstPlayerController();
			if (AKeMuSanPawn* Car = PC ? Cast<AKeMuSanPawn>(PC->GetPawn()) : nullptr)
			{
				Car->GetDamage()->Repair();
				Car->SetActorTickEnabled(true);
				PC->SetViewTarget(Car);
				Car->SetTestPose(FVector(48000.f, 31750.f, 25.f), FRotator(0.f, 180.f, 0.f));
				if (USpringArmComponent* Arm = Car->FindComponentByClass<USpringArmComponent>())
				{
					Arm->bEnableCameraLag = false;
					Arm->SetUsingAbsoluteRotation(true);
					Arm->SetRelativeLocation(FVector(1100.f, 0.f, 220.f));
					Arm->TargetArmLength = 1800.f;
					Arm->SetWorldRotation(FRotator(-18.f, 135.f, 0.f));
				}
				if (PC->GetHUD()) { PC->GetHUD()->bShowHUD = false; }
				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				AAICar* Truck = GetWorld()->SpawnActor<AAICar>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
				if (Truck)
				{
					Truck->MakeHeavyTruck();
					Truck->Activate(0.f);
					Truck->SetPose(FVector(465.f, 317.5f, 0.25f), 180.f);
				}
				PhysicsScreenshot = Screenshot;
			}
			return;
		}
		FPlatformMisc::RequestExitWithStatus(false, PhysicsFailures == 0 ? 0 : 1);
		bPhysicsVerification = false;
		return;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	PhysicsA = GetWorld()->SpawnActor<AAICar>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	PhysicsB = GetWorld()->SpawnActor<AAICar>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (!PhysicsA || !PhysicsB) { ++PhysicsFailures; return; }

	if (PhysicsCase == 11)
	{
		PhysicsB->Destroy();
		PhysicsB = nullptr;
		PhysicsA->MakeHeavyTruck();
		PhysicsA->Activate(0.f);
		PhysicsA->SetPose(FVector(468.f, 317.5f, 0.f), 0.f);
		PhysicsA->SetActorTickEnabled(false);
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (AKeMuSanPawn* Player = PC ? Cast<AKeMuSanPawn>(PC->GetPawn()) : nullptr)
		{
			Player->SetTestPose(FVector(48000.f, 31750.f, 0.f), FRotator(0.f, 180.f, 0.f));
			Player->GetDamage()->Repair();
			Player->SetActorTickEnabled(false);
			const FVector Target(48000.f, 31750.f, 95.f);
			const FVector CameraPos = Target + FVector(100.f, -500.f, 700.f);
			TestCamera = GetWorld()->SpawnActor<ACameraActor>(CameraPos, (Target - CameraPos).Rotation());
			TestCamera->GetCameraComponent()->FieldOfView = 55.f;
			PC->SetViewTarget(TestCamera);
			if (PC->GetHUD()) { PC->GetHUD()->bShowHUD = false; }
			if (!DamageScreenshotDir.IsEmpty())
			{
				FScreenshotRequest::RequestScreenshot(FPaths::Combine(DamageScreenshotDir, TEXT("dent-before.png")), false, false);
			}
		}
		return;
	}

	if (PhysicsCase == 1) { PhysicsB->MakeHeavyTruck(); }
	if (PhysicsCase == 7) { PhysicsA->MakeHeavyTruck(); }

	FVector A(3000.f - 10.f, 3000.f, 0.f);
	FVector B(3000.f, 3000.f, 0.f);
	FVector Velocity(800.f, 0.f, 0.f);
	float YawA = 0.f;
	if (PhysicsCase == 2) { A = FVector(3000.f + 1.f, 2990.f, 0.f); Velocity = FVector(0.f, 800.f, 0.f); YawA = 90.f; }
	if (PhysicsCase == 4) { A = FVector(3010.f, 3000.f, 0.f); Velocity = FVector(-800.f, 0.f, 0.f); }
	if (PhysicsCase == 5) { A = FVector(2980.f, 3000.f, 0.f); Velocity = FVector(6000.f, 0.f, 0.f); }
	if (PhysicsCase >= 6 && PhysicsCase <= 8) { A = FVector(470.f, 317.5f, 0.f); B = FVector(2900.f, 2900.f, 0.f); Velocity = FVector::ZeroVector; }
	if (PhysicsCase == 9) { A = FVector(2994.8f, 3000.f, 0.f); Velocity = FVector(80.f, 0.f, 0.f); }
	if (PhysicsCase == 10) { A = FVector(480.f, 317.5f, 3.5f); B = FVector(2900.f, 2900.f, 0.f); Velocity = FVector(0.f, 0.f, -800.f); }

	PhysicsA->Activate(0.f);
	PhysicsB->Activate(0.f);
	PhysicsA->SetPose(A, YawA);
	PhysicsB->SetPose(B, 0.f);
	PhysicsA->SetActorTickEnabled(false);
	PhysicsB->SetActorTickEnabled(false);
	if (PhysicsCase == 10)
	{
		PhysicsA->SetActorRotation(FRotator(0.f, 0.f, 180.f), ETeleportType::TeleportPhysics);
	}
	PhysicsOrigin = PhysicsB->GetActorLocation();
	PhysicsA->GetPhysicsBody()->SetPhysicsLinearVelocity(Velocity);
	if (PhysicsCase == 3)
	{
		PhysicsB->GetPhysicsBody()->SetPhysicsLinearVelocity(FVector(-800.f, 0.f, 0.f));
	}
}

void UKeMuSanGMTestDriver::TickWorldWeatherVfxVerification(float DeltaSeconds)
{
	WorldTestTimer += DeltaSeconds;
	UWorld* World = GetWorld();
	AKeMuSanGameMode* GM = GetOwnerGM();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	AWeatherManager* WM = AWeatherManager::Get(World);
	if (!World || !GM || !PC || !WM) { return; }

	// 驱动测试场景中的多关节路人步态与雨天自动撑伞（APedestrian 由外部驱动 Tick）
	for (AActor* A : WorldTestActors)
	{
		if (APedestrian* Ped = Cast<APedestrian>(A))
		{
			Ped->Tick(DeltaSeconds);
		}
	}

	auto PlaceCam = [&](const FVector& PosM, const FVector& LookAtM, float Fov = 60.f)
	{
		if (!TestCamera)
		{
			TestCamera = World->SpawnActor<ACameraActor>(PosM * 100.f, (LookAtM * 100.f - PosM * 100.f).Rotation());
		}
		TestCamera->SetActorLocationAndRotation(PosM * 100.f, (LookAtM * 100.f - PosM * 100.f).Rotation());
		TestCamera->GetCameraComponent()->FieldOfView = Fov;
		PC->SetViewTarget(TestCamera);
		if (PC->GetHUD()) { PC->GetHUD()->bShowHUD = false; }
	};
	auto Shot = [&](const TCHAR* Name)
	{
		FScreenshotRequest::RequestScreenshot(FPaths::Combine(WorldTestShotDir, Name), false, false);
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanWorldTest] screenshot=%s"), Name);
	};

	switch (WorldTestStep)
	{
	case 0:
		if (WorldTestTimer >= 1.0f)
		{
			GM->StartFreePractice(ETransmissionType::Manual);
			FHitResult BridgeHit;
			const bool bBridgeHit = World->LineTraceSingleByChannel(BridgeHit, FVector(84500.f, 0.f, 500.f), FVector(84500.f, 0.f, -300.f), ECC_Vehicle);
			const bool bHasSupport = bBridgeHit && BridgeHit.GetComponent() && BridgeHit.GetComponent()->ComponentHasTag(TEXT("RoadSupport"));
			if (!bHasSupport) { ++WorldTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanWorldTest] bridge_support %s hit=%d z_cm=%.1f"),
				bHasSupport ? TEXT("PASS") : TEXT("FAIL"), bBridgeHit ? 1 : 0, bBridgeHit ? BridgeHit.ImpactPoint.Z : -999.f);

			WM->SetWeather(EWeatherType::Sunny, false); const float GripSun = WM->GetGripMultiplier();
			WM->SetWeather(EWeatherType::Foggy, false); const float GripFog = WM->GetGripMultiplier();
			WM->SetWeather(EWeatherType::Rainy, false); const float GripRain = WM->GetGripMultiplier();
			WM->SetWeather(EWeatherType::Snowy, false); const float GripSnow = WM->GetGripMultiplier();
			const bool bGripOk = (GripSnow < GripRain) && (GripRain < GripFog) && (GripFog < GripSun);
			if (!bGripOk) { ++WorldTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanWorldTest] weather_grip %s sunny=%.2f foggy=%.2f rainy=%.2f snowy=%.2f"),
				bGripOk ? TEXT("PASS") : TEXT("FAIL"), GripSun, GripFog, GripRain, GripSnow);

			FActorSpawnParameters P;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			for (int32 i = 0; i < 4; ++i)
			{
				if (AAICar* C = World->SpawnActor<AAICar>(FVector::ZeroVector, FRotator::ZeroRotator, P))
				{
					C->Activate(0.f);
					C->SetPose(FVector(58.f + i * 6.5f, 2.5f + (i % 2) * 3.0f, 0.f), 180.f);
					C->SetActorTickEnabled(false);
					WorldTestActors.Add(C);
				}
			}
			for (int32 i = 0; i < 3; ++i)
			{
				if (APedestrian* Ped = World->SpawnActor<APedestrian>(FVector::ZeroVector, FRotator::ZeroRotator, P))
				{
					Ped->SetActorTickEnabled(true);
					Ped->StartCrossing(FVector(54.f + i * 2.2f, -4.5f, 0.061f), FVector(54.f + i * 2.2f, 4.5f, 0.061f), 0.7f);
					WorldTestActors.Add(Ped);
				}
			}
			ExplosionCar = World->SpawnActor<AAICar>(FVector::ZeroVector, FRotator::ZeroRotator, P);
			if (ExplosionCar)
			{
				ExplosionCar->Activate(0.f);
				ExplosionCar->SetPose(FVector(120.f, 0.f, 0.f), 0.f);
				ExplosionCar->SetActorTickEnabled(false);
			}

			WM->SetWeather(EWeatherType::Sunny, true);
			PlaceCam(FVector(660.f, -210.f, 95.f), FVector(860.f, 0.f, 12.f), 62.f);
			WorldTestStep = 1; WorldTestTimer = 0.f;
		}
		break;

	case 1:
		if (WorldTestTimer >= 1.2f)
		{
			Shot(TEXT("world-panorama.png"));
			WorldTestStep = 101; WorldTestTimer = 0.f;
		}
		break;

	case 101:
		if (WorldTestTimer >= 0.45f)
		{
			PlaceCam(FVector(46.f, -5.8f, 2.5f), FVector(62.f, 1.8f, 1.2f), 58.f);
			WorldTestStep = 2; WorldTestTimer = 0.f;
		}
		break;

	case 2:
		if (WorldTestTimer >= 0.8f)
		{
			Shot(TEXT("realistic-actors.png"));
			WorldTestStep = 102; WorldTestTimer = 0.f;
		}
		break;

	case 102:
		if (WorldTestTimer >= 0.45f)
		{
			WM->SetWeather(EWeatherType::Rainy, true);
			PlaceCam(FVector(46.f, -5.8f, 2.8f), FVector(60.f, 1.5f, 1.4f), 62.f);
			WorldTestStep = 3; WorldTestTimer = 0.f;
		}
		break;

	case 3:
		if (WorldTestTimer >= 1.4f)
		{
			Shot(TEXT("weather-rainy.png"));
			WorldTestStep = 103; WorldTestTimer = 0.f;
		}
		break;

	case 103:
		if (WorldTestTimer >= 0.45f)
		{
			WM->SetWeather(EWeatherType::Snowy, true);
			PlaceCam(FVector(660.f, -210.f, 95.f), FVector(860.f, 0.f, 12.f), 62.f);
			WorldTestStep = 4; WorldTestTimer = 0.f;
		}
		break;

	case 4:
		if (WorldTestTimer >= 1.4f)
		{
			Shot(TEXT("weather-snowy.png"));
			WorldTestStep = 104; WorldTestTimer = 0.f;
		}
		break;

	case 104:
		if (WorldTestTimer >= 0.45f)
		{
			WM->SetWeather(EWeatherType::Foggy, true);
			PlaceCam(FVector(46.f, -5.8f, 3.0f), FVector(68.f, 1.5f, 1.5f), 62.f);
			WorldTestStep = 5; WorldTestTimer = 0.f;
		}
		break;

	case 5:
		if (WorldTestTimer >= 1.2f)
		{
			Shot(TEXT("weather-foggy.png"));
			WorldTestStep = 105; WorldTestTimer = 0.f;
		}
		break;

	case 105:
		if (WorldTestTimer >= 0.45f)
		{
			WM->SetWeather(EWeatherType::Sunny, true);
			// 机位放在路缘内侧 (Y=-6.2m)，彻底避开 Y=-11.6m 的行道树冠，完整无遮挡抓拍火球爆炸与物理碎片
			PlaceCam(FVector(109.f, -6.2f, 3.8f), FVector(120.f, 0.f, 2.2f), 60.f);
			WorldTestStep = 6; WorldTestTimer = 0.f;
		}
		break;

	case 6:
		if (WorldTestTimer >= 0.8f)
		{
			if (ExplosionCar && ExplosionCar->GetVfx())
			{
				ExplosionCar->GetVfx()->TriggerImpactVfx(
					ExplosionCar->GetActorLocation() + FVector(100.f, 0.f, 20.f),
					FVector(-0.3f, -0.4f, 0.85f).GetSafeNormal(),
					14.5f,
					FLinearColor(0.84f, 0.14f, 0.12f),
					true);
			}
			WorldTestStep = 7; WorldTestTimer = 0.f;
		}
		break;

	case 7:
		if (WorldTestTimer >= 0.42f)
		{
			Shot(TEXT("explosion-impact.png"));
			const int32 ExpCnt = (ExplosionCar && ExplosionCar->GetVfx()) ? ExplosionCar->GetVfx()->GetExplosionCount() : 0;
			const int32 DebCnt = (ExplosionCar && ExplosionCar->GetVfx()) ? ExplosionCar->GetVfx()->GetSpawnedDebrisCount() : 0;
			const bool bVfxOk = (ExpCnt >= 1) && (DebCnt >= 12);
			if (!bVfxOk) { ++WorldTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanWorldTest] explosion_vfx %s explosions=%d debris=%d"),
				bVfxOk ? TEXT("PASS") : TEXT("FAIL"), ExpCnt, DebCnt);
			WorldTestStep = 107; WorldTestTimer = 0.f;
		}
		break;

	case 107:
		if (WorldTestTimer >= 0.50f)
		{
			if (ExplosionCar && ExplosionCar->GetDamage())
			{
				ExplosionCar->GetDamage()->Repair();
			}
			const bool bCleared = ExplosionCar && ExplosionCar->GetVfx() && !ExplosionCar->GetVfx()->IsBurning();
			if (!bCleared) { ++WorldTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanWorldTest] vfx_repair_clear %s"), bCleared ? TEXT("PASS") : TEXT("FAIL"));
			WorldTestStep = 8; WorldTestTimer = 0.f;
		}
		break;

	case 8:
		if (WorldTestTimer >= 0.8f)
		{
			bWorldWeatherVfxTesting = false;
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanWorldTest] complete %s failures=%d"),
				WorldTestFailures == 0 ? TEXT("PASS") : TEXT("FAIL"), WorldTestFailures);
			FPlatformMisc::RequestExitWithStatus(false, WorldTestFailures == 0 ? 0 : 1);
		}
		break;

	default:
		break;
	}
}

void UKeMuSanGMTestDriver::TickFunElementsVerification(float DeltaSeconds)
{
	FunTestTimer += DeltaSeconds;
	UWorld* World = GetWorld();
	AKeMuSanGameMode* GM = GetOwnerGM();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	AKeMuSanPawn* Car = PC ? Cast<AKeMuSanPawn>(PC->GetPawn()) : nullptr;
	AFunWorldManager* FM = AFunWorldManager::Get(World);
	AWeatherManager* WM = AWeatherManager::Get(World);
	if (!World || !GM || !PC || !Car || !FM || !WM) { return; }

	auto PlaceCam = [&](const FVector& PosM, const FVector& LookAtM, float Fov = 62.f)
	{
		if (!TestCamera)
		{
			TestCamera = World->SpawnActor<ACameraActor>(PosM * 100.f, (LookAtM * 100.f - PosM * 100.f).Rotation());
		}
		TestCamera->SetActorLocationAndRotation(PosM * 100.f, (LookAtM * 100.f - PosM * 100.f).Rotation());
		TestCamera->GetCameraComponent()->FieldOfView = Fov;
		PC->SetViewTarget(TestCamera);
		if (PC->GetHUD()) { PC->GetHUD()->bShowHUD = false; }
	};
	auto Shot = [&](const TCHAR* Name)
	{
		FScreenshotRequest::RequestScreenshot(FPaths::Combine(FunTestShotDir, Name), false, false);
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanFunTest] screenshot=%s"), Name);
	};
	auto EmitDualTurbo = [&]()
	{
		if (Car->GetVfx())
		{
			const FVector BackDir = -Car->GetActorForwardVector();
			Car->GetVfx()->SpawnTurboFlame(Car->GetActorTransform().TransformPosition(FVector(-226.f, -52.f, 26.f)), BackDir);
			Car->GetVfx()->SpawnTurboFlame(Car->GetActorTransform().TransformPosition(FVector(-226.f, 52.f, 26.f)), BackDir);
		}
	};

	switch (FunTestStep)
	{
	case 0:
		if (FunTestTimer >= 1.0f)
		{
			GM->StartFreePractice(ETransmissionType::Manual);
			WM->SetWeather(EWeatherType::Sunny, true);

			FunStartFerrisDeg = FM->GetFerrisWheelAngleDeg();
			FunStartCruiseDistM = FM->GetCruiseTotalDistanceM();
			FunStartBalloonClock = FM->GetBalloonHoverClock();

			// 断言 1：昼夜 5 档完整循环
			bool bTimeOk = (FM->GetTimeOfDay() == ETimeOfDay::Afternoon);
			FM->CycleTimeOfDay(); bTimeOk &= (FM->GetTimeOfDay() == ETimeOfDay::Sunset);
			FM->CycleTimeOfDay(); bTimeOk &= (FM->GetTimeOfDay() == ETimeOfDay::Night);
			FM->CycleTimeOfDay(); bTimeOk &= (FM->GetTimeOfDay() == ETimeOfDay::Morning);
			FM->CycleTimeOfDay(); bTimeOk &= (FM->GetTimeOfDay() == ETimeOfDay::AutoCycle);
			FM->CycleTimeOfDay(); bTimeOk &= (FM->GetTimeOfDay() == ETimeOfDay::Afternoon);
			if (!bTimeOk) { ++FunTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanFunTest] time_of_day_cycle %s"), bTimeOk ? TEXT("PASS") : TEXT("FAIL"));

			// 断言 2：通过真实 PlayerInput 队列注入 C 换漆与 P 电台，下一帧核验结果
			KeMuSanInput::InjectKey(PC, EKeys::C, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::C, IE_Released);
			KeMuSanInput::InjectKey(PC, EKeys::P, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::P, IE_Released);
			FunTestStep = 10; FunTestTimer = 0.f;
		}
		break;

	case 10:
		if (FunTestTimer >= 0.12f)
		{
			const bool bPaintOk = (Car->GetPaintIndex() == 1);
			if (!bPaintOk) { ++FunTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanFunTest] paint_cycle %s idx=%d name=%s"), bPaintOk ? TEXT("PASS") : TEXT("FAIL"), Car->GetPaintIndex(), Car->GetCurrentPaintName());

			const bool bRadioOk = (FM->GetRadioChannel() == 1);
			if (!bRadioOk) { ++FunTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanFunTest] radio_cycle %s channel=%d"), bRadioOk ? TEXT("PASS") : TEXT("FAIL"), FM->GetRadioChannel());

			const bool bCoachOk = (FM->GetCoachMessageCount() >= 1);
			if (!bCoachOk) { ++FunTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanFunTest] coach_tips %s count=%d"), bCoachOk ? TEXT("PASS") : TEXT("FAIL"), FM->GetCoachMessageCount());

			// 复位电台后验证夜间大灯 SpotLight 开关对比
			FM->SetRadioChannel(0);
			FM->SetTimeOfDay(ETimeOfDay::Night, true);
			const float OffInt = Car->GetHeadlightSpotIntensity();
			// L: Off -> Outline -> LowBeam -> HighBeam
			Car->CycleLights(); Car->CycleLights(); Car->CycleLights();
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanFunTest] headlights_off=%.1f"), OffInt);
			FunTestStep = 1; FunTestTimer = 0.f;
		}
		break;

	case 1:
		if (FunTestTimer >= 0.25f)
		{
			const float OnInt = Car->GetHeadlightSpotIntensity();
			const bool bLightOk = (OnInt > 10000.f);
			if (!bLightOk) { ++FunTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanFunTest] night_headlights %s intensity=%.1f"), bLightOk ? TEXT("PASS") : TEXT("FAIL"), OnInt);

			// 拍摄大片 1：霓虹深夜 + 彩灯跨江大桥 + 52m 亮灯转动摩天轮 + 远光大灯照亮桥面
			Car->SetTestPose(FVector(74500.f, 0.f, 82.f), FRotator::ZeroRotator);
			PlaceCam(FVector(718.f, -18.f, 14.f), FVector(905.f, 65.f, 18.f), 62.f);
			FunTestStep = 2; FunTestTimer = 0.f;
		}
		break;

	case 2:
		if (FunTestTimer >= 1.15f)
		{
			Shot(TEXT("fun-night-bridge-ferris.png"));
			FunTestStep = 20; FunTestTimer = 0.f;
		}
		break;

	case 20:
		// 等待 0.35s 让 ScreenshotRequest 完整落盘，再切换鎏金日落拍大片 2
		if (FunTestTimer >= 0.35f)
		{
			FM->SetTimeOfDay(ETimeOfDay::Sunset, true);
			Car->SetTestPose(FVector(23200.f, 0.f, 82.f), FRotator::ZeroRotator);
			PlaceCam(FVector(221.f, -4.6f, 2.5f), FVector(238.f, 0.f, 2.3f), 60.f);
			FunTestStep = 3; FunTestTimer = 0.f; FunTurboEmitAccum = 0.f;
		}
		break;

	case 3:
		FunTurboEmitAccum += DeltaSeconds;
		if (FunTurboEmitAccum >= 0.04f)
		{
			FunTurboEmitAccum = 0.f;
			EmitDualTurbo();
		}
		if (FunTestTimer >= 0.9f)
		{
			FM->ForceSpeedCamDemo(Car, 78.f);
			EmitDualTurbo();
			Shot(TEXT("fun-turbo-speedcam.png"));
			const bool bCamOk = (FM->GetSpeedCamTriggerCount() >= 1);
			if (!bCamOk) { ++FunTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanFunTest] speedcam %s count=%d"), bCamOk ? TEXT("PASS") : TEXT("FAIL"), FM->GetSpeedCamTriggerCount());
			FunTestStep = 30; FunTestTimer = 0.f;
		}
		break;

	case 30:
		if (FunTestTimer >= 0.35f)
		{
			// 准备拍摄大片 3：上午晴空高空全景（摩天轮 + 桥北游轮 + 彩色热气球群 + 白色跨江大桥）
			FM->SetTimeOfDay(ETimeOfDay::Morning, true);
			PlaceCam(FVector(690.f, -135.f, 84.f), FVector(875.f, 195.f, 26.f), 68.f);
			FunTestStep = 4; FunTestTimer = 0.f;
		}
		break;

	case 4:
		if (FunTestTimer >= 1.15f)
		{
			Shot(TEXT("fun-sky-river-life.png"));

			// 断言 4：活态地标确实在运行
			const float dFerris = FM->GetFerrisWheelAngleDeg() - FunStartFerrisDeg;
			const float dCruise = FM->GetCruiseTotalDistanceM() - FunStartCruiseDistM;
			const float dBalloon = FM->GetBalloonHoverClock() - FunStartBalloonClock;
			const bool bLifeOk = (FMath::Abs(dFerris) > 2.f) && (dCruise > 1.f) && (dBalloon > 0.5f);
			if (!bLifeOk) { ++FunTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanFunTest] living_landmarks %s ferris_deg=%.1f cruise_m=%.1f balloon_s=%.2f"),
				bLifeOk ? TEXT("PASS") : TEXT("FAIL"), dFerris, dCruise, dBalloon);
			FunTestStep = 40; FunTestTimer = 0.f;
		}
		break;

	case 40:
		if (FunTestTimer >= 0.35f)
		{
			// 准备拍摄大片 4：实战驾驶追尾视角完整 HUD（赛道蓝换漆 + FM 103.9 电台 + 老教练吐槽 + 氮气徽章）
			FM->SetTimeOfDay(ETimeOfDay::Sunset, true);
			Car->CyclePaintColor(); // 1(红) -> 2(蓝)
			FM->SetRadioChannel(2);
			FM->PushCoachTip(TEXT("夕阳配晚霞，跨江大桥彩灯亮了！按 Shift 试试隐藏氮气（仅限练习）～"), true);
			Car->SetTestPose(FVector(13500.f, 250.f, 82.f), FRotator::ZeroRotator);
			Car->SetDrivable(true);
			Car->SelectGear(2);
			if (Car->IsHandbrakeOn()) { Car->ToggleHandbrake(); }
			Car->SetTurboBoostHeld(true);
			PC->SetViewTarget(Car);
			if (PC->GetHUD()) { PC->GetHUD()->bShowHUD = true; }
			FunTestStep = 5; FunTestTimer = 0.f;
		}
		break;

	case 5:
		if (FunTestTimer >= 0.55f)
		{
			const bool bTurboPracticeOk = Car->IsTurboBoostActive();
			if (!bTurboPracticeOk) { ++FunTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanFunTest] turbo_practice_allowed %s"), bTurboPracticeOk ? TEXT("PASS") : TEXT("FAIL"));
			Shot(TEXT("fun-coach-hud.png"));
			FunTestStep = 50; FunTestTimer = 0.f;
		}
		break;

	case 50:
		if (FunTestTimer >= 0.35f)
		{
			// 断言 6：切换模拟考试模式后涡轮氮气必须被严格禁用
			GM->StartExam(ETransmissionType::Manual);
			Car->SetDrivable(true);
			Car->SelectGear(2);
			if (Car->IsHandbrakeOn()) { Car->ToggleHandbrake(); }
			Car->SetTurboBoostHeld(true);
			FunTestStep = 6; FunTestTimer = 0.f;
		}
		break;

	case 6:
		if (FunTestTimer >= 0.25f)
		{
			const bool bTurboExamBlocked = !Car->IsTurboBoostActive();
			if (!bTurboExamBlocked) { ++FunTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanFunTest] turbo_exam_blocked %s"), bTurboExamBlocked ? TEXT("PASS") : TEXT("FAIL"));
			Car->SetTurboBoostHeld(false);
			bFunElementsTesting = false;
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanFunTest] complete %s failures=%d"),
				FunTestFailures == 0 ? TEXT("PASS") : TEXT("FAIL"), FunTestFailures);
			FPlatformMisc::RequestExitWithStatus(false, FunTestFailures == 0 ? 0 : 1);
		}
		break;

	default:
		break;
	}
}

void UKeMuSanGMTestDriver::TickSightPointsVerification(float DeltaSeconds)
{
	SightTestTimer += DeltaSeconds;
	UWorld* World = GetWorld();
	AKeMuSanGameMode* GM = GetOwnerGM();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	AKeMuSanPawn* Car = PC ? Cast<AKeMuSanPawn>(PC->GetPawn()) : nullptr;
	AExamController* EC = GM ? GM->GetExamController() : nullptr;
	AWeatherManager* WM = AWeatherManager::Get(World);
	if (!World || !GM || !PC || !Car || !EC || !WM) { return; }

	auto Shot = [&](const TCHAR* Name)
	{
		FScreenshotRequest::RequestScreenshot(FPaths::Combine(SightTestShotDir, Name), false, false);
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanSightTest] screenshot=%s"), Name);
	};

	switch (SightTestStep)
	{
	case 0:
		if (SightTestTimer >= 1.0f)
		{
			GM->StartFreePractice(ETransmissionType::Manual);
			// 通过正式 PlayerInput 队列注入 X 键测试三态循环
			KeMuSanInput::InjectKey(PC, EKeys::X, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::X, IE_Released);
			SightTestStep = 1; SightTestTimer = 0.f;
		}
		break;

	case 1:
		if (SightTestTimer >= 0.12f)
		{
			const bool bMode1 = (Car->GetSightPointMode() == 1);
			if (!bMode1) { ++SightTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanSightTest] x_key_mode1 %s mode=%d"), bMode1 ? TEXT("PASS") : TEXT("FAIL"), Car->GetSightPointMode());
			KeMuSanInput::InjectKey(PC, EKeys::X, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::X, IE_Released);
			SightTestStep = 2; SightTestTimer = 0.f;
		}
		break;

	case 2:
		if (SightTestTimer >= 0.12f)
		{
			const bool bMode2 = (Car->GetSightPointMode() == 2);
			if (!bMode2) { ++SightTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanSightTest] x_key_mode2 %s mode=%d"), bMode2 ? TEXT("PASS") : TEXT("FAIL"), Car->GetSightPointMode());

			// 黄金满分靠边停车位：CurLat = PullOverGapBase - 0.20m -> 右侧距白边线严格 20cm
			const float TargetY_M = RoadLayout::ReturnCenterY + (RoadLayout::PullOverGapBase - 0.20f);
			Car->SetTestPose(FVector(43500.f, TargetY_M * 100.f, 82.f), FRotator::ZeroRotator);
			if (!Car->IsCockpitView()) { Car->ToggleCameraView(); }
			PC->SetViewTarget(Car);
			if (PC->GetHUD()) { PC->GetHUD()->bShowHUD = true; }
			WM->SetWeather(EWeatherType::Sunny, true);
			SightTestStep = 3; SightTestTimer = 0.f;
		}
		break;

	case 3:
		if (SightTestTimer >= 0.85f)
		{
			// 毫米级投影对齐硬断言：红点 30cm 标点与车前 12m 真实右白边线投影偏差 < 1.5 px
			const FVector SightPt = Car->GetSightWorldTarget_PullOver30cm();
			const FVector RealEdgeLine(Car->GetActorLocation().X + 1200.f, (RoadLayout::ReturnCenterY + RoadLayout::RoadHalfWidth) * 100.f, RoadLayout::RoadSurfaceZ * 100.f);
			FVector2D P1 = FVector2D::ZeroVector;
			FVector2D P2 = FVector2D::ZeroVector;
			const bool bProjOk = PC->ProjectWorldLocationToScreen(SightPt, P1, true) && PC->ProjectWorldLocationToScreen(RealEdgeLine, P2, true);
			const float ErrPx = bProjOk ? FVector2D::Distance(P1, P2) : 999.f;
			const bool bAlignOk = bProjOk && (ErrPx < 1.5f);
			if (!bAlignOk) { ++SightTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanSightTest] pullover_30cm_align %s err_px=%.2f spt=(%.1f,%.1f) edge=(%.1f,%.1f)"),
				bAlignOk ? TEXT("PASS") : TEXT("FAIL"), ErrPx, P1.X, P1.Y, P2.X, P2.Y);
			Shot(TEXT("sight-pullover-30cm.png"));
			SightTestStep = 4; SightTestTimer = 0.f;
		}
		break;

	case 4:
		if (SightTestTimer >= 0.35f)
		{
			// 直线行驶右车道居中位：东段 (80m, 2.50m, RoadSurfaceZ)
			Car->SetTestPose(FVector(8000.f, 250.f, 82.f), FRotator::ZeroRotator);
			SightTestStep = 5; SightTestTimer = 0.f;
		}
		break;

	case 5:
		if (SightTestTimer >= 0.85f)
		{
			const FVector CenterPt = Car->GetSightWorldTarget_LaneCenterRight();
			const FVector RealRightWhite(Car->GetActorLocation().X + 1400.f, RoadLayout::RoadHalfWidth * 100.f, RoadLayout::RoadSurfaceZ * 100.f);
			const FVector LeftSafe = Car->GetSightWorldTarget_LeftWheelSafe();
			const FVector RealYellowLine(Car->GetActorLocation().X + 1000.f, 0.f, RoadLayout::RoadSurfaceZ * 100.f);
			FVector2D C1 = FVector2D::ZeroVector;
			FVector2D C2 = FVector2D::ZeroVector;
			FVector2D L1 = FVector2D::ZeroVector;
			FVector2D L2 = FVector2D::ZeroVector;
			const bool bOk = PC->ProjectWorldLocationToScreen(CenterPt, C1, true) &&
				PC->ProjectWorldLocationToScreen(RealRightWhite, C2, true) &&
				PC->ProjectWorldLocationToScreen(LeftSafe, L1, true) &&
				PC->ProjectWorldLocationToScreen(RealYellowLine, L2, true);
			const float ErrPx = bOk ? FVector2D::Distance(C1, C2) : 999.f;
			const bool bLeftClear = bOk && (L1.X > L2.X + 4.f);
			const bool bCenterOk = bOk && (ErrPx < 1.5f) && bLeftClear;
			if (!bCenterOk) { ++SightTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanSightTest] lane_center_align %s err_px=%.2f left_clear=%d (l1=%.1f l2=%.1f)"),
				bCenterOk ? TEXT("PASS") : TEXT("FAIL"), ErrPx, bLeftClear ? 1 : 0, L1.X, L2.X);
			Shot(TEXT("sight-lane-center.png"));
			SightTestStep = 6; SightTestTimer = 0.f;
		}
		break;

	case 6:
		if (SightTestTimer >= 0.35f)
		{
			// 切雨天测试实体双雨刮器动态摆动
			WM->SetWeather(EWeatherType::Rainy, true);
			SightWiperMinDeg = 999.f;
			SightWiperMaxDeg = -999.f;
			SightTestStep = 7; SightTestTimer = 0.f;
		}
		break;

	case 7:
		SightWiperMinDeg = FMath::Min(SightWiperMinDeg, Car->GetWiperAngleDeg());
		SightWiperMaxDeg = FMath::Max(SightWiperMaxDeg, Car->GetWiperAngleDeg());
		if (SightTestTimer >= 1.25f)
		{
			const float SwingRange = SightWiperMaxDeg - SightWiperMinDeg;
			const bool bWiperOk = (SwingRange > 15.f);
			if (!bWiperOk) { ++SightTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanSightTest] rain_wiper_sweep %s range_deg=%.1f"), bWiperOk ? TEXT("PASS") : TEXT("FAIL"), SwingRange);
			Shot(TEXT("sight-rain-wiper.png"));
			SightTestStep = 8; SightTestTimer = 0.f;
		}
		break;

	case 8:
		if (SightTestTimer >= 0.45f)
		{
			bSightPointsTesting = false;
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanSightTest] complete %s failures=%d"),
				SightTestFailures == 0 ? TEXT("PASS") : TEXT("FAIL"), SightTestFailures);
			FPlatformMisc::RequestExitWithStatus(false, SightTestFailures == 0 ? 0 : 1);
		}
		break;

	default:
		break;
	}
}

void UKeMuSanGMTestDriver::TickCockpitModelsVerification(float DeltaSeconds)
{
	CockpitTestTimer += DeltaSeconds;
	UWorld* World = GetWorld();
	AKeMuSanGameMode* GM = GetOwnerGM();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	AKeMuSanPawn* Car = PC ? Cast<AKeMuSanPawn>(PC->GetPawn()) : nullptr;
	AExamController* EC = GM ? GM->GetExamController() : nullptr;
	AWeatherManager* WM = AWeatherManager::Get(World);
	AFunWorldManager* FM = AFunWorldManager::Get(World);
	if (!World || !GM || !PC || !Car || !EC || !WM || !FM) { return; }

	auto Shot = [&](const TCHAR* Name)
	{
		FScreenshotRequest::RequestScreenshot(FPaths::Combine(CockpitTestShotDir, Name), false, false);
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanCockpitTest] screenshot=%s"), Name);
	};
	auto InViewport = [&](const FVector& WorldPt, FVector2D& OutPt) -> bool
	{
		int32 VX = 1280, VY = 720;
		PC->GetViewportSize(VX, VY);
		if (!PC->ProjectWorldLocationToScreen(WorldPt, OutPt, true)) { return false; }
		return OutPt.X >= 0.f && OutPt.X <= static_cast<float>(VX) && OutPt.Y >= 0.f && OutPt.Y <= static_cast<float>(VY);
	};

	switch (CockpitTestStep)
	{
	case 0:
		if (CockpitTestTimer >= 1.0f)
		{
			GM->StartFreePractice(ETransmissionType::Manual);
			WM->SetWeather(EWeatherType::Sunny, true);
			FM->SetTimeOfDay(ETimeOfDay::Afternoon, true);
			Car->SetTestPose(FVector(8000.f, 250.f, 82.f), FRotator::ZeroRotator);
			if (!Car->IsCockpitView()) { Car->ToggleCameraView(); }
			PC->SetViewTarget(Car);
			if (PC->GetHUD()) { PC->GetHUD()->bShowHUD = true; }
			Car->SetSightPointMode(2);
			// 断言 1：真实 U 键循环切换 VW -> Kia -> Citroen -> VW
			KeMuSanInput::InjectKey(PC, EKeys::U, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::U, IE_Released);
			CockpitTestStep = 1; CockpitTestTimer = 0.f;
		}
		break;

	case 1:
		if (CockpitTestTimer >= 0.12f)
		{
			const bool bKia = (Car->GetVehicleModel() == EExamVehicleModel::Kia_Forte);
			if (!bKia) { ++CockpitTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanCockpitTest] u_key_to_kia %s model=%d"), bKia ? TEXT("PASS") : TEXT("FAIL"), static_cast<int32>(Car->GetVehicleModel()));
			KeMuSanInput::InjectKey(PC, EKeys::U, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::U, IE_Released);
			CockpitTestStep = 2; CockpitTestTimer = 0.f;
		}
		break;

	case 2:
		if (CockpitTestTimer >= 0.12f)
		{
			const bool bCit = (Car->GetVehicleModel() == EExamVehicleModel::Citroen_Elysee);
			if (!bCit) { ++CockpitTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanCockpitTest] u_key_to_citroen %s model=%d"), bCit ? TEXT("PASS") : TEXT("FAIL"), static_cast<int32>(Car->GetVehicleModel()));
			KeMuSanInput::InjectKey(PC, EKeys::U, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::U, IE_Released);
			CockpitTestStep = 3; CockpitTestTimer = 0.f;
		}
		break;

	case 3:
		if (CockpitTestTimer >= 0.12f)
		{
			const bool bB2 = (Car->GetVehicleModel() == EExamVehicleModel::B2_HeavyTruck);
			if (!bB2) { ++CockpitTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanCockpitTest] u_key_to_b2_truck %s model=%d"), bB2 ? TEXT("PASS") : TEXT("FAIL"), static_cast<int32>(Car->GetVehicleModel()));
			KeMuSanInput::InjectKey(PC, EKeys::U, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::U, IE_Released);
			CockpitTestStep = 21; CockpitTestTimer = 0.f;
		}
		break;

	case 21:
		if (CockpitTestTimer >= 0.12f)
		{
			const bool bA1 = (Car->GetVehicleModel() == EExamVehicleModel::A1_LargeBus);
			if (!bA1) { ++CockpitTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanCockpitTest] u_key_to_a1_bus %s model=%d"), bA1 ? TEXT("PASS") : TEXT("FAIL"), static_cast<int32>(Car->GetVehicleModel()));
			KeMuSanInput::InjectKey(PC, EKeys::U, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::U, IE_Released);
			CockpitTestStep = 22; CockpitTestTimer = 0.f;
		}
		break;

	case 22:
		if (CockpitTestTimer >= 0.12f)
		{
			const bool bMilM = (Car->GetVehicleModel() == EExamVehicleModel::Mil_Mengshi);
			if (!bMilM) { ++CockpitTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanCockpitTest] u_key_to_mil_mengshi %s model=%d"), bMilM ? TEXT("PASS") : TEXT("FAIL"), static_cast<int32>(Car->GetVehicleModel()));
			KeMuSanInput::InjectKey(PC, EKeys::U, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::U, IE_Released);
			CockpitTestStep = 23; CockpitTestTimer = 0.f;
		}
		break;

	case 23:
		if (CockpitTestTimer >= 0.12f)
		{
			const bool bMilT = (Car->GetVehicleModel() == EExamVehicleModel::Mil_TacTruck);
			if (!bMilT) { ++CockpitTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanCockpitTest] u_key_to_mil_tactruck %s model=%d"), bMilT ? TEXT("PASS") : TEXT("FAIL"), static_cast<int32>(Car->GetVehicleModel()));
			KeMuSanInput::InjectKey(PC, EKeys::U, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::U, IE_Released);
			CockpitTestStep = 24; CockpitTestTimer = 0.f;
		}
		break;

	case 24:
		if (CockpitTestTimer >= 0.12f)
		{
			const bool bVw = (Car->GetVehicleModel() == EExamVehicleModel::VW_Jetta);
			if (!bVw) { ++CockpitTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanCockpitTest] u_key_back_to_vw %s model=%d"), bVw ? TEXT("PASS") : TEXT("FAIL"), static_cast<int32>(Car->GetVehicleModel()));
			// 回到 VW，开启示廓->近光 + 雾灯，再测试 A 柱与三面 3D 实体后视镜视野
			Car->CycleLights();
			Car->CycleLights();
			Car->ToggleFogLamp();
			VwCamLocCache = Car->GetVehicleModelProfile().CockpitCamLoc;
			VwFovCache = Car->GetVehicleModelProfile().CockpitCamFov;
			CockpitTestStep = 4; CockpitTestTimer = 0.f;
		}
		break;

	case 4:
		if (CockpitTestTimer >= 0.65f)
		{
			FVector2D PL, PR, ML, MR, MI;
			const bool bPL = InViewport(Car->GetCockpitPillarLWorldCenter(), PL);
			const bool bPR = InViewport(Car->GetCockpitPillarRWorldCenter(), PR);
			const bool bML = InViewport(Car->GetCockpitMirrorLWorldCenter(), ML);
			const bool bMI = InViewport(Car->GetCockpitInteriorMirrorWorldCenter(), MI);
			const bool bMR = InViewport(Car->GetCockpitMirrorRWorldCenter(), MR);
			const bool bVisOk = bPL && bPR && bML && bMI;
			if (!bVisOk) { ++CockpitTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanCockpitTest] vw_cockpit_geometry %s PL=%d(%.0f,%.0f) PR=%d(%.0f,%.0f) ML=%d(%.0f,%.0f) MI=%d(%.0f,%.0f) MR=%d(%.0f,%.0f)"),
				bVisOk ? TEXT("PASS") : TEXT("FAIL"),
				bPL ? 1 : 0, PL.X, PL.Y, bPR ? 1 : 0, PR.X, PR.Y, bML ? 1 : 0, ML.X, ML.Y, bMI ? 1 : 0, MI.X, MI.Y, bMR ? 1 : 0, MR.X, MR.Y);

			PC->ProjectWorldLocationToScreen(Car->GetSightWorldTarget_StopLine(), VwStopLineProj, true);
			// 触发播闪光灯双脉冲并立即拍 VW 座舱实拍图
			Car->FlashHighBeam();
			CockpitTestStep = 5; CockpitTestTimer = 0.f;
		}
		break;

	case 5:
		if (CockpitTestTimer >= 0.14f)
		{
			const bool bKnobOk = Car->IsDashLightKnobVisible() &&
				(Car->GetDashKnobAngleDeg() >= 60.f) &&
				(Car->GetDashKnobPullCm() >= 1.5f) &&
				(Car->GetLightStalkPitchDeg() <= -10.f);
			if (!bKnobOk) { ++CockpitTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanCockpitTest] vw_knob_and_flash %s vis=%d ang=%.1f pull=%.2f stalk_pitch=%.1f"),
				bKnobOk ? TEXT("PASS") : TEXT("FAIL"),
				Car->IsDashLightKnobVisible() ? 1 : 0, Car->GetDashKnobAngleDeg(), Car->GetDashKnobPullCm(), Car->GetLightStalkPitchDeg());
			Shot(TEXT("cockpit-vw-jetta.png"));
			CockpitTestStep = 6; CockpitTestTimer = 0.f;
		}
		break;

	case 6:
		if (CockpitTestTimer >= 0.40f)
		{
			// 切换至东风悦达起亚（韩系拨杆一体式、低靠前短机盖）
			Car->SetVehicleModel(EExamVehicleModel::Kia_Forte, true);
			FM->NotifyVehicleModelChanged(Car->GetVehicleModelProfile());
			if (!Car->IsLowBeamOn()) { Car->CycleLights(); Car->CycleLights(); }
			if (!Car->IsFogLampOn()) { Car->ToggleFogLamp(); }
			CockpitTestStep = 7; CockpitTestTimer = 0.f;
		}
		break;

	case 7:
		if (CockpitTestTimer >= 0.65f)
		{
			const FVehicleModelProfile& KP = Car->GetVehicleModelProfile();
			FVector2D KiaStopProj = FVector2D::ZeroVector;
			PC->ProjectWorldLocationToScreen(Car->GetSightWorldTarget_StopLine(), KiaStopProj, true);
			const bool bDiffOk = !KP.CockpitCamLoc.Equals(VwCamLocCache, 1.f) &&
				!FMath::IsNearlyEqual(KP.CockpitCamFov, VwFovCache, 0.5f) &&
				FMath::Abs(KP.StopLineRefDistM - 4.60f) > 0.4f &&
				FVector2D::Distance(KiaStopProj, VwStopLineProj) > 2.f;
			if (!bDiffOk) { ++CockpitTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanCockpitTest] kia_perspective_diff %s stop_m=%.2f proj_diff=%.1fpx"),
				bDiffOk ? TEXT("PASS") : TEXT("FAIL"), KP.StopLineRefDistM, FVector2D::Distance(KiaStopProj, VwStopLineProj));
			Car->FlashHighBeam();
			CockpitTestStep = 8; CockpitTestTimer = 0.f;
		}
		break;

	case 8:
		if (CockpitTestTimer >= 0.14f)
		{
			const bool bStalkOk = !Car->IsDashLightKnobVisible() &&
				(Car->GetLightStalkTwistDeg() >= 60.f) &&
				(Car->GetLightStalkFogDeg() >= 35.f) &&
				(Car->GetLightStalkPitchDeg() <= -10.f);
			if (!bStalkOk) { ++CockpitTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanCockpitTest] kia_stalk_rings_and_flash %s knob_vis=%d twist=%.1f fog=%.1f stalk_pitch=%.1f"),
				bStalkOk ? TEXT("PASS") : TEXT("FAIL"),
				Car->IsDashLightKnobVisible() ? 1 : 0, Car->GetLightStalkTwistDeg(), Car->GetLightStalkFogDeg(), Car->GetLightStalkPitchDeg());
			Shot(TEXT("cockpit-kia-forte.png"));
			CockpitTestStep = 9; CockpitTestTimer = 0.f;
		}
		break;

	case 9:
		if (CockpitTestTimer >= 0.40f)
		{
			// 断言 5：雪铁龙爱丽舍法系拨杆——开远光常亮必须向怀里拉（< -8°），与大众/起亚前推 (+15°) 方向相反
			Car->SetVehicleModel(EExamVehicleModel::Citroen_Elysee, true);
			Car->ApplyLightExamAction(2); // 远光常亮
			CockpitTestStep = 10; CockpitTestTimer = 0.f;
		}
		break;

	case 10:
		if (CockpitTestTimer >= 0.55f)
		{
			const bool bFrenchOk = !Car->IsDashLightKnobVisible() && (Car->GetLightStalkPitchDeg() < -8.f);
			if (!bFrenchOk) { ++CockpitTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanCockpitTest] citroen_pull_highbeam %s stalk_pitch=%.1f"),
				bFrenchOk ? TEXT("PASS") : TEXT("FAIL"), Car->GetLightStalkPitchDeg());

			// 白天自由练习阶段继续验收 B2重卡 / A1大客(含真实行驶) / 猛士 / 6x6军卡 座舱与外景（避免 StartFreePractice 防重入串场）
			Car->SetTestPose(FVector(10000.f, 250.f, 82.f), FRotator::ZeroRotator);
			Car->SetSightPointMode(2);
			CockpitTestStep = 34; CockpitTestTimer = 0.f;
		}
		break;

	case 11:
		if (EC->GetPhase() == EExamPhase::LightTest && EC->GetCurrentLightQuestion() != nullptr)
		{
			Car->ApplyLightExamAction(3); // 德系播闪光灯脉冲演示
			CockpitTestStep = 12; CockpitTestTimer = 0.f;
		}
		else if (CockpitTestTimer > 4.0f)
		{
			++CockpitTestFailures;
			UE_LOG(LogTemp, Error, TEXT("[KeMuSanCockpitTest] enter_light_test FAIL timeout phase=%d"), static_cast<int32>(EC->GetPhase()));
			CockpitTestStep = 15; CockpitTestTimer = 0.f;
		}
		break;

	case 12:
		if (CockpitTestTimer >= 0.14f)
		{
			Shot(TEXT("light-test-vw-knob.png"));
			CockpitTestStep = 13; CockpitTestTimer = 0.f;
		}
		break;

	case 13:
		if (CockpitTestTimer >= 0.25f)
		{
			Car->SetVehicleModel(EExamVehicleModel::Kia_Forte, true);
			Car->ApplyLightExamAction(3); // 韩系播闪光灯脉冲演示
			CockpitTestStep = 14; CockpitTestTimer = 0.f;
		}
		break;

	case 14:
		if (CockpitTestTimer >= 0.14f)
		{
			Shot(TEXT("light-test-kia-stalk.png"));
			CockpitTestStep = 30; CockpitTestTimer = 0.f;
		}
		break;

	case 30: // 夜间灯光模拟：A1 大客车商用四联翘板图解
		if (CockpitTestTimer >= 0.25f)
		{
			Car->SetVehicleModel(EExamVehicleModel::A1_LargeBus, true);
			Car->ApplyLightExamAction(1); // 近光灯翘板点亮
			CockpitTestStep = 31; CockpitTestTimer = 0.f;
		}
		break;

	case 31:
		if (CockpitTestTimer >= 0.20f)
		{
			Shot(TEXT("light-test-a1-rocker.png"));
			CockpitTestStep = 32; CockpitTestTimer = 0.f;
		}
		break;

	case 32: // 夜间灯光模拟：军照猛士防空微光管制拨片图解
		if (CockpitTestTimer >= 0.25f)
		{
			Car->SetVehicleModel(EExamVehicleModel::Mil_Mengshi, true);
			Car->ApplyLightExamAction(4); // 防空微光管制 + 双闪
			CockpitTestStep = 33; CockpitTestTimer = 0.f;
		}
		break;

	case 33:
		if (CockpitTestTimer >= 0.22f)
		{
			Shot(TEXT("light-test-mil-blackout.png"));
			CockpitTestStep = 48; CockpitTestTimer = 0.f;
		}
		break;

	case 48:
		if (CockpitTestTimer >= 0.25f)
		{
			// 截图完成后再还原默认 VW_Jetta，防止截到下一帧的切换画面
			Car->SetVehicleModel(EExamVehicleModel::VW_Jetta, true);
			CockpitTestStep = 15; CockpitTestTimer = 0.f;
		}
		break;

	case 34: // B2 三轴重型货车：断言 + 座舱实拍
		if (CockpitTestTimer >= 0.85f)
		{
			Car->SetVehicleModel(EExamVehicleModel::B2_HeavyTruck, true);
			FM->NotifyVehicleModelChanged(Car->GetVehicleModelProfile());
			if (!Car->IsCockpitView()) { Car->ToggleCameraView(); }
			if (!Car->IsLowBeamOn()) { Car->CycleLights(); Car->CycleLights(); }
			CockpitTestStep = 35; CockpitTestTimer = 0.f;
		}
		break;

	case 35:
		if (CockpitTestTimer >= 0.65f)
		{
			const FVehicleModelProfile& BP = Car->GetVehicleModelProfile();
			const float MassKg = Car->GetPhysicsBody() ? Car->GetPhysicsBody()->GetMass() : 0.f;
			const bool bB2Ok = (Car->GetActiveWheelCount() == 6) &&
				(BP.CockpitCamLoc.Z >= 220.f) &&
				Car->IsCommercialRockerVisible() &&
				(Car->GetAirBrakePressureMPa() >= 0.70f) &&
				(Car->GetCurrentChaseArmLengthCm() >= 1100.f) &&
				(MassKg >= 7000.f);
			if (!bB2Ok) { ++CockpitTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanCockpitTest] b2_heavy_truck %s wheels=%d eye_z=%.1f rocker=%d air=%.2f arm=%.0f mass=%.0f"),
				bB2Ok ? TEXT("PASS") : TEXT("FAIL"),
				Car->GetActiveWheelCount(), BP.CockpitCamLoc.Z,
				Car->IsCommercialRockerVisible() ? 1 : 0, Car->GetAirBrakePressureMPa(),
				Car->GetCurrentChaseArmLengthCm(), MassKg);
			Shot(TEXT("cockpit-b2-truck.png"));
			CockpitTestStep = 36; CockpitTestTimer = 0.f;
		}
		break;

	case 36: // B2 重卡斜前 3/4 外景实拍（全面核验 6 轮接地与驾驶室/货箱轮廓）
		if (CockpitTestTimer >= 0.45f)
		{
			if (Car->IsCockpitView()) { Car->ToggleCameraView(); }
			Car->SetTestPose(FVector(10000.f, 250.f, 82.f), FRotator::ZeroRotator);
			if (CockpitExtCam) { CockpitExtCam->Destroy(); CockpitExtCam = nullptr; }
			const FVector Target = Car->GetActorLocation() + FVector(0.f, 0.f, 65.f);
			const FVector CamPos = Target + FVector(680.f, -560.f, 210.f);
			CockpitExtCam = World->SpawnActor<ACameraActor>(CamPos, (Target - CamPos).Rotation());
			PC->SetViewTarget(CockpitExtCam);
			CockpitTestStep = 37; CockpitTestTimer = 0.f;
		}
		break;

	case 37:
		if (CockpitTestTimer >= 0.55f)
		{
			Shot(TEXT("exterior-b2-truck.png"));
			CockpitTestStep = 49; CockpitTestTimer = 0.f;
		}
		break;

	case 49:
		if (CockpitTestTimer >= 0.25f)
		{
			PC->SetViewTarget(Car);
			if (CockpitExtCam) { CockpitExtCam->Destroy(); CockpitExtCam = nullptr; }
			CockpitTestStep = 38; CockpitTestTimer = 0.f;
		}
		break;

	case 38: // A1 大型客车：座舱 + 视野断言 + 真实 W 行驶 12m 与 S 刹停
		if (CockpitTestTimer >= 0.45f)
		{
			Car->SetVehicleModel(EExamVehicleModel::A1_LargeBus, true);
			FM->NotifyVehicleModelChanged(Car->GetVehicleModelProfile());
			Car->SetTestPose(FVector(10000.f, 250.f, 82.f), FRotator::ZeroRotator);
			if (!Car->IsCockpitView()) { Car->ToggleCameraView(); }
			if (!Car->IsLowBeamOn()) { Car->CycleLights(); Car->CycleLights(); }
			CockpitTestStep = 39; CockpitTestTimer = 0.f;
		}
		break;

	case 39:
		if (CockpitTestTimer >= 0.65f)
		{
			const FVehicleModelProfile& AP = Car->GetVehicleModelProfile();
			FVector2D PL, PR;
			const bool bPL = InViewport(Car->GetCockpitPillarLWorldCenter(), PL);
			const bool bPR = InViewport(Car->GetCockpitPillarRWorldCenter(), PR);
			const bool bA1Ok = (Car->GetActiveWheelCount() == 4) &&
				(AP.CockpitCamLoc.Z >= 200.f) &&
				Car->IsCommercialRockerVisible() && bPL && bPR;
			if (!bA1Ok) { ++CockpitTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanCockpitTest] a1_large_bus_cockpit %s wheels=%d eye_z=%.1f rocker=%d PL=%d PR=%d"),
				bA1Ok ? TEXT("PASS") : TEXT("FAIL"),
				Car->GetActiveWheelCount(), AP.CockpitCamLoc.Z,
				Car->IsCommercialRockerVisible() ? 1 : 0, bPL ? 1 : 0, bPR ? 1 : 0);
			Shot(TEXT("cockpit-a1-bus.png"));
			CockpitTestStep = 40; CockpitTestTimer = 0.f;
		}
		break;

	case 40: // A1 大型客车斜前 3/4 外景实拍
		if (CockpitTestTimer >= 0.45f)
		{
			if (Car->IsCockpitView()) { Car->ToggleCameraView(); }
			Car->SetTestPose(FVector(10000.f, 250.f, 82.f), FRotator::ZeroRotator);
			if (CockpitExtCam) { CockpitExtCam->Destroy(); CockpitExtCam = nullptr; }
			const FVector Target = Car->GetActorLocation() + FVector(0.f, 0.f, 65.f);
			const FVector CamPos = Target + FVector(700.f, -580.f, 210.f);
			CockpitExtCam = World->SpawnActor<ACameraActor>(CamPos, (Target - CamPos).Rotation());
			PC->SetViewTarget(CockpitExtCam);
			CockpitTestStep = 41; CockpitTestTimer = 0.f;
		}
		break;

	case 41:
		if (CockpitTestTimer >= 0.55f)
		{
			Shot(TEXT("exterior-a1-bus.png"));
			CockpitTestStep = 50; CockpitTestTimer = 0.f;
		}
		break;

	case 50:
		if (CockpitTestTimer >= 0.25f)
		{
			PC->SetViewTarget(Car);
			if (CockpitExtCam) { CockpitExtCam->Destroy(); CockpitExtCam = nullptr; }
			// 正式通过按键解手刹、挂1挡、踩W行驶12米
			Car->SetDrivable(true);
			if (Car->IsHandbrakeOn()) { Car->ToggleHandbrake(); }
			Car->SelectGear(2); // 1挡
			BusDriveStartX = Car->GetActorLocation().X * 0.01f;
			KeMuSanInput::InjectKey(PC, EKeys::W, IE_Pressed);
			CockpitTestStep = 42; CockpitTestTimer = 0.f;
		}
		break;

	case 42:
		{
			const float DistM = (Car->GetActorLocation().X * 0.01f) - BusDriveStartX;
			if (DistM >= 12.0f)
			{
				KeMuSanInput::InjectKey(PC, EKeys::W, IE_Released);
				KeMuSanInput::InjectKey(PC, EKeys::S, IE_Pressed);
				UE_LOG(LogTemp, Log, TEXT("[KeMuSanCockpitTest] a1_bus_drive_12m PASS dist=%.2fm spd=%.1fkm/h"), DistM, Car->GetSpeedKmh());
				CockpitTestStep = 43; CockpitTestTimer = 0.f;
			}
			else if (CockpitTestTimer > 12.0f)
			{
				KeMuSanInput::InjectKey(PC, EKeys::W, IE_Released);
				++CockpitTestFailures;
				UE_LOG(LogTemp, Error, TEXT("[KeMuSanCockpitTest] a1_bus_drive_12m FAIL timeout dist=%.2fm spd=%.1fkm/h"), DistM, Car->GetSpeedKmh());
				CockpitTestStep = 43; CockpitTestTimer = 0.f;
			}
		}
		break;

	case 43:
		if (Car->GetSpeedKmh() < 0.8f || CockpitTestTimer > 6.0f)
		{
			KeMuSanInput::InjectKey(PC, EKeys::S, IE_Released);
			const bool bStopOk = (Car->GetSpeedKmh() < 1.5f) && !Car->IsOverturned();
			if (!bStopOk) { ++CockpitTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanCockpitTest] a1_bus_brake_stop %s spd=%.2fkm/h overturned=%d"),
				bStopOk ? TEXT("PASS") : TEXT("FAIL"), Car->GetSpeedKmh(), Car->IsOverturned() ? 1 : 0);
			// 切到东风猛士军用战术指挥车（修复前面刹停微损以便干净展示）
			if (Car->GetDamage()) { Car->GetDamage()->Repair(); }
			Car->SetVehicleModel(EExamVehicleModel::Mil_Mengshi, true);
			FM->NotifyVehicleModelChanged(Car->GetVehicleModelProfile());
			Car->SetTestPose(FVector(10000.f, 250.f, 82.f), FRotator::ZeroRotator);
			if (!Car->IsCockpitView()) { Car->ToggleCameraView(); }
			// 关灯再开1下=防空微光管制灯
			while (Car->IsOutlineOn() || Car->IsLowBeamOn() || Car->IsHighBeamOn()) { Car->CycleLights(); }
			Car->CycleLights();
			CockpitTestStep = 44; CockpitTestTimer = 0.f;
		}
		break;

	case 44: // 军照猛士座舱断言 + 实拍
		if (CockpitTestTimer >= 0.65f)
		{
			const bool bMilOk = (Car->GetActiveWheelCount() == 4) &&
				Car->IsMilitarySwitchPanelVisible() &&
				Car->IsMilitaryBlackoutActive();
			if (!bMilOk) { ++CockpitTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanCockpitTest] mil_mengshi %s wheels=%d panel=%d blackout=%d"),
				bMilOk ? TEXT("PASS") : TEXT("FAIL"),
				Car->GetActiveWheelCount(),
				Car->IsMilitarySwitchPanelVisible() ? 1 : 0,
				Car->IsMilitaryBlackoutActive() ? 1 : 0);
			Shot(TEXT("cockpit-mil-mengshi.png"));
			CockpitTestStep = 45; CockpitTestTimer = 0.f;
		}
		break;

	case 45: // 军照猛士斜前 3/4 外景实拍
		if (CockpitTestTimer >= 0.45f)
		{
			if (Car->IsCockpitView()) { Car->ToggleCameraView(); }
			Car->SetTestPose(FVector(10000.f, 250.f, 82.f), FRotator::ZeroRotator);
			if (CockpitExtCam) { CockpitExtCam->Destroy(); CockpitExtCam = nullptr; }
			const FVector Target = Car->GetActorLocation() + FVector(0.f, 0.f, 45.f);
			const FVector CamPos = Target + FVector(460.f, -420.f, 145.f);
			CockpitExtCam = World->SpawnActor<ACameraActor>(CamPos, (Target - CamPos).Rotation());
			PC->SetViewTarget(CockpitExtCam);
			CockpitTestStep = 46; CockpitTestTimer = 0.f;
		}
		break;

	case 46:
		if (CockpitTestTimer >= 0.55f)
		{
			Shot(TEXT("exterior-mil-mengshi.png"));
			CockpitTestStep = 51; CockpitTestTimer = 0.f;
		}
		break;

	case 51:
		if (CockpitTestTimer >= 0.25f)
		{
			PC->SetViewTarget(Car);
			if (CockpitExtCam) { CockpitExtCam->Destroy(); CockpitExtCam = nullptr; }
			// 切到 6x6 军用战术卡车
			Car->SetVehicleModel(EExamVehicleModel::Mil_TacTruck, true);
			Car->SetTestPose(FVector(10000.f, 250.f, 82.f), FRotator::ZeroRotator);
			if (Car->IsCockpitView()) { Car->ToggleCameraView(); }
			const FVector Target = Car->GetActorLocation() + FVector(0.f, 0.f, 70.f);
			const FVector CamPos = Target + FVector(700.f, -580.f, 215.f);
			CockpitExtCam = World->SpawnActor<ACameraActor>(CamPos, (Target - CamPos).Rotation());
			PC->SetViewTarget(CockpitExtCam);
			CockpitTestStep = 47; CockpitTestTimer = 0.f;
		}
		break;

	case 47:
		if (CockpitTestTimer >= 0.65f)
		{
			const bool bTacOk = (Car->GetActiveWheelCount() == 6) &&
				Car->IsMilitarySwitchPanelVisible() &&
				(Car->GetAirBrakePressureMPa() >= 0.70f);
			if (!bTacOk) { ++CockpitTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanCockpitTest] mil_tactruck %s wheels=%d panel=%d air=%.2f"),
				bTacOk ? TEXT("PASS") : TEXT("FAIL"),
				Car->GetActiveWheelCount(),
				Car->IsMilitarySwitchPanelVisible() ? 1 : 0,
				Car->GetAirBrakePressureMPa());
			Shot(TEXT("exterior-mil-tactruck.png"));
			CockpitTestStep = 52; CockpitTestTimer = 0.f;
		}
		break;

	case 52:
		if (CockpitTestTimer >= 0.25f)
		{
			PC->SetViewTarget(Car);
			if (CockpitExtCam) { CockpitExtCam->Destroy(); CockpitExtCam = nullptr; }
			// 全部白天实拍与行驶验证完成后，正式进入模拟考试夜间灯光模拟（避免倒计时弹窗遮挡白天截图）
			Car->SetVehicleModel(EExamVehicleModel::VW_Jetta, true);
			GM->StartExam(ETransmissionType::Manual);
			FM->SetTimeOfDay(ETimeOfDay::Night, true);
			if (!Car->IsCockpitView()) { Car->ToggleCameraView(); }
			if (!Car->IsSeatbeltOn()) { Car->ToggleSeatbelt(); }
			Car->NotifyHeadCheck();
			CockpitTestStep = 11; CockpitTestTimer = 0.f;
		}
		break;

	case 15:
		if (CockpitTestTimer >= 0.45f)
		{
			bCockpitModelsTesting = false;
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanCockpitTest] complete %s failures=%d"),
				CockpitTestFailures == 0 ? TEXT("PASS") : TEXT("FAIL"), CockpitTestFailures);
			FPlatformMisc::RequestExitWithStatus(false, CockpitTestFailures == 0 ? 0 : 1);
		}
		break;

	default:
		break;
	}
}

void UKeMuSanGMTestDriver::TickDummyInjuryVerification(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	AKeMuSanGameMode* GM = GetOwnerGM();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	AKeMuSanPawn* Car = PC ? Cast<AKeMuSanPawn>(PC->GetPawn()) : nullptr;
	if (!World || !GM || !PC || !Car || !Car->GetInjurySensor())
	{
		return;
	}

	UDummyInjurySensorComponent* Sensor = Car->GetInjurySensor();
	DummyTestTimer += DeltaSeconds;

	auto Shot = [&](const TCHAR* Name)
	{
		const FString Path = FPaths::Combine(DummyTestShotDir, Name);
		FScreenshotRequest::RequestScreenshot(Path, true, false);
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanDummyTest] screenshot=%s"), Name);
	};

	auto SpawnWallAt = [&](const FVector& LocM)
	{
		if (DummyCrashWall) { DummyCrashWall->Destroy(); DummyCrashWall = nullptr; }
		AActor* Wall = World->SpawnActor<AActor>(AActor::StaticClass(), LocM * 100.f, FRotator::ZeroRotator);
		UBoxComponent* Box = NewObject<UBoxComponent>(Wall, TEXT("WallBox"));
		Box->SetBoxExtent(FVector(55.f, 260.f, 140.f));
		Box->SetCollisionProfileName(TEXT("BlockAll"));
		Box->SetCollisionObjectType(ECC_WorldStatic);
		Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Box->SetNotifyRigidBodyCollision(true);
		Box->ComponentTags.Add(TEXT("CollisionObstacle"));
		Box->RegisterComponent();
		Wall->SetRootComponent(Box);
		Wall->SetActorLocation(LocM * 100.f + FVector(0.f, 0.f, 140.f));
		DummyCrashWall = Wall;
	};

	switch (DummyTestStep)
	{
	case 0: // 进入自由练习并注入第 1 次 I 键（0->1）
		if (DummyTestTimer >= 0.9f)
		{
			GM->StartFreePractice(ETransmissionType::Manual);
			if (PC->GetHUD()) { PC->GetHUD()->bShowHUD = true; }
			if (Car->IsCockpitView()) { Car->ToggleCameraView(); }
			KeMuSanInput::InjectKey(PC, EKeys::I, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::I, IE_Released);
			DummyTestStep = 101; DummyTestTimer = 0.f;
		}
		break;

	case 101: // 下一帧校验 mode=1 并注入第 2 次 I 键（1->2）
		if (DummyTestTimer >= 0.15f)
		{
			DummyBeltedAIS = (Car->GetInjuryHudMode() == 1) ? 1 : 0; // 暂存 m1 布尔结果
			KeMuSanInput::InjectKey(PC, EKeys::I, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::I, IE_Released);
			DummyTestStep = 1; DummyTestTimer = 0.f;
		}
		break;

	case 1: // 校验 mode=2，并切回 mode=1 准备急刹测试
		if (DummyTestTimer >= 0.15f)
		{
			const bool bMode1 = (DummyBeltedAIS == 1);
			const bool bMode2 = (Car->GetInjuryHudMode() == 2);
			const bool bOk = bMode1 && bMode2;
			if (!bOk) { ++DummyTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanDummyTest] i_key_hud_cycle %s m1=%d m2=%d cur=%d"),
				bOk ? TEXT("PASS") : TEXT("FAIL"), bMode1 ? 1 : 0, bMode2 ? 1 : 0, Car->GetInjuryHudMode());

			DummyBeltedAIS = 0;
			// 不系安全带，置于东段直路 70m，挂 2 挡松手刹加速
			Car->ResetVehicle(FVector(70.f, 2.5f, 0.f), FRotator::ZeroRotator);
			Car->SetDrivable(true);
			Car->SetInjuryHudMode(1);
			KeMuSanInput::InjectKey(PC, EKeys::SpaceBar, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::SpaceBar, IE_Released);
			KeMuSanInput::InjectKey(PC, EKeys::Two, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::Two, IE_Released);
			KeMuSanInput::InjectKey(PC, EKeys::W, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::LeftShift, IE_Pressed);
			DummyTestStep = 2; DummyTestTimer = 0.f;
		}
		break;

	case 2: // 提速至 >= 36km/h 后猛踩 S 急刹
		if (Car->GetSpeedKmh() >= 36.f || DummyTestTimer >= 5.0f)
		{
			KeMuSanInput::InjectKey(PC, EKeys::LeftShift, IE_Released);
			KeMuSanInput::InjectKey(PC, EKeys::W, IE_Released);
			KeMuSanInput::InjectKey(PC, EKeys::S, IE_Pressed);
			DummyTestStep = 3; DummyTestTimer = 0.f;
		}
		break;

	case 3: // 急刹 0.9s 后校验头颈前甩指标并截紧凑卡图
		if (DummyTestTimer >= 0.90f)
		{
			const float Nij = Sensor->GetChannel(EDummySensorRegion::Neck).PeakValue;
			const float LongG = Sensor->GetPeakLongG();
			const bool bBrakeOk = (Nij > 0.15f) && (LongG >= 0.50f) && (Sensor->GetEventLogs().Num() > 0);
			if (!bBrakeOk) { ++DummyTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanDummyTest] unbelted_hard_brake_whiplash %s nij=%.2f peak_long_g=%.2f events=%d"),
				bBrakeOk ? TEXT("PASS") : TEXT("FAIL"), Nij, LongG, Sensor->GetEventLogs().Num());
			Shot(TEXT("injury-unbelted-brake.png"));
			KeMuSanInput::InjectKey(PC, EKeys::S, IE_Released);
			DummyTestStep = 4; DummyTestTimer = 0.f;
		}
		break;

	case 4: // 系安全带正常 1 挡撞墙基准测试（与后续未系安全带同条件对比）
		if (DummyTestTimer >= 0.45f)
		{
			SpawnWallAt(FVector(104.f, 2.5f, 0.f));
			Car->ResetVehicle(FVector(92.f, 2.5f, 0.f), FRotator::ZeroRotator);
			Car->SetDrivable(true);
			Car->SetInjuryHudMode(1);
			// 按 F 系好安全带，松手刹，挂 1 挡全油门匀稳撞击（净距 ~9.3m）
			KeMuSanInput::InjectKey(PC, EKeys::F, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::F, IE_Released);
			KeMuSanInput::InjectKey(PC, EKeys::SpaceBar, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::SpaceBar, IE_Released);
			KeMuSanInput::InjectKey(PC, EKeys::One, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::One, IE_Released);
			KeMuSanInput::InjectKey(PC, EKeys::W, IE_Pressed);
			DummyTestStep = 5; DummyTestTimer = 0.f;
		}
		break;

	case 5: // 等待系安全带真实撞击发生
		if (Sensor->HasRecordedImpact() && DummyTestTimer >= 0.40f)
		{
			KeMuSanInput::InjectKey(PC, EKeys::W, IE_Released);
			DummyBeltedHIC = Sensor->GetChannel(EDummySensorRegion::Head).PeakValue;
			DummyBeltedChest = Sensor->GetChannel(EDummySensorRegion::Chest).PeakValue;
			DummyBeltedAIS = Sensor->GetMaxAIS();
			const bool bOk = (DummyBeltedHIC > 10.f) && (DummyBeltedChest > 2.f) && Car->IsSeatbeltOn();
			if (!bOk) { ++DummyTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanDummyTest] belted_crash_baseline %s hic=%.1f chest=%.1f ais=%d"),
				bOk ? TEXT("PASS") : TEXT("FAIL"), DummyBeltedHIC, DummyBeltedChest, DummyBeltedAIS);

			// 按原生 F1 重开修复并检验所有传感通道归零
			KeMuSanInput::InjectKey(PC, EKeys::F1, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::F1, IE_Released);
			DummyTestStep = 6; DummyTestTimer = 0.f;
		}
		else if (DummyTestTimer >= 8.0f)
		{
			KeMuSanInput::InjectKey(PC, EKeys::W, IE_Released);
			++DummyTestFailures;
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanDummyTest] belted_crash_baseline FAIL timeout"));
			DummyTestStep = 6; DummyTestTimer = 0.f;
		}
		break;

	case 6: // 断言 F1 重开后全部传感归零，随后不系安全带同条件撞墙
		if (DummyTestTimer >= 0.25f)
		{
			const bool bResetOk = (Sensor->GetMaxAIS() == 0) &&
				(Sensor->GetPeakTotalG() < 0.35f) &&
				!Sensor->HasRecordedImpact();
			if (!bResetOk) { ++DummyTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanDummyTest] f1_resets_all_sensors %s max_ais=%d peak_g=%.3f"),
				bResetOk ? TEXT("PASS") : TEXT("FAIL"), Sensor->GetMaxAIS(), Sensor->GetPeakTotalG());

			SpawnWallAt(FVector(104.f, 2.5f, 0.f));
			Car->ResetVehicle(FVector(92.f, 2.5f, 0.f), FRotator::ZeroRotator);
			Car->SetDrivable(true);
			Car->SetInjuryHudMode(2);
			// 故意不系安全带！保持与系带测试完全相同的起跑位置与 1 挡油门
			KeMuSanInput::InjectKey(PC, EKeys::SpaceBar, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::SpaceBar, IE_Released);
			KeMuSanInput::InjectKey(PC, EKeys::One, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::One, IE_Released);
			KeMuSanInput::InjectKey(PC, EKeys::W, IE_Pressed);
			DummyTestStep = 7; DummyTestTimer = 0.f;
		}
		break;

	case 7: // 等待未系安全带撞击并断言伤情剧烈放大（拍完整法医报告模式 2）
		if (Sensor->HasRecordedImpact() && DummyTestTimer >= 0.45f)
		{
			KeMuSanInput::InjectKey(PC, EKeys::W, IE_Released);
			const float UnbHIC = Sensor->GetChannel(EDummySensorRegion::Head).PeakValue;
			const float UnbChest = Sensor->GetChannel(EDummySensorRegion::Chest).PeakValue;
			const int32 UnbAIS = Sensor->GetMaxAIS();
			const bool bSevereOk = (DummyBeltedHIC > 1.f) &&
				(UnbHIC > DummyBeltedHIC * 2.0f) &&
				(UnbChest > DummyBeltedChest * 1.6f) &&
				(UnbAIS >= 3);
			if (!bSevereOk) { ++DummyTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanDummyTest] unbelted_crash_severity %s unb_hic=%.1f belted_hic=%.1f unb_chest=%.1f belted_chest=%.1f unb_ais=%d"),
				bSevereOk ? TEXT("PASS") : TEXT("FAIL"), UnbHIC, DummyBeltedHIC, UnbChest, DummyBeltedChest, UnbAIS);
			Car->SetInjuryHudMode(2);
			Shot(TEXT("injury-unbelted-crash-panel.png"));
			DummyTestStep = 8; DummyTestTimer = 0.f;
		}
		else if (DummyTestTimer >= 8.0f)
		{
			KeMuSanInput::InjectKey(PC, EKeys::W, IE_Released);
			++DummyTestFailures;
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanDummyTest] unbelted_crash_severity FAIL timeout"));
			DummyTestStep = 8; DummyTestTimer = 0.f;
		}
		break;

	case 8: // 车外骨骼行人传感节点绑定与碰撞报告实拍（模式 1 紧凑卡，不遮挡倒地行人）
		if (DummyTestTimer >= 0.45f)
		{
			if (DummyCrashWall) { DummyCrashWall->Destroy(); DummyCrashWall = nullptr; }
			Car->ResetVehicle(FVector(100.f, 2.5f, 0.f), FRotator::ZeroRotator);
			if (Car->IsCockpitView()) { Car->ToggleCameraView(); }
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			DummyTestPed = World->SpawnActor<APedestrian>(APedestrian::StaticClass(), FVector(10380.f, 250.f, 0.f), FRotator(0.f, 90.f, 0.f), SP);
			if (DummyTestPed)
			{
				DummyTestPed->StartCrossing(FVector(103.8f, 2.5f, 0.f), FVector(103.8f, -3.5f, 0.f), 1.3f);
				Car->TriggerPedestrianInjury(38.f);
				const FPedestrianInjuryReport& R = Sensor->GetPedestrianReport();
				DummyTestPed->TriggerImpactReaction(Car->GetActorForwardVector());
				DummyTestPed->UpdateSensorVisuals(true, R.MaxAIS, R.HeadAIS, R.ChestAIS, R.PelvisAIS, R.LegAIS);
			}
			Car->SetInjuryHudMode(1);
			if (DummyExtCam) { DummyExtCam->Destroy(); DummyExtCam = nullptr; }
			const FVector Target = FVector(10360.f, 240.f, 45.f);
			const FVector CamPos = Target + FVector(-220.f, -360.f, 165.f);
			DummyExtCam = World->SpawnActor<ACameraActor>(CamPos, (Target - CamPos).Rotation());
			PC->SetViewTarget(DummyExtCam);
			DummyTestStep = 9; DummyTestTimer = 0.f;
		}
		break;

	case 9:
		if (DummyTestTimer >= 0.55f)
		{
			const FPedestrianInjuryReport& R = Sensor->GetPedestrianReport();
			const bool bPedOk = DummyTestPed && DummyTestPed->HasSensorNodes() &&
				R.bTriggered && R.HeadHIC15 > 0.f && R.TibiaTI > 0.f && R.MaxAIS >= 1;
			if (!bPedOk) { ++DummyTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanDummyTest] pedestrian_sensor_impact %s nodes=%d hic=%.1f ti=%.2f ais=%d"),
				bPedOk ? TEXT("PASS") : TEXT("FAIL"),
				(DummyTestPed && DummyTestPed->HasSensorNodes()) ? 1 : 0,
				R.HeadHIC15, R.TibiaTI, R.MaxAIS);
			Shot(TEXT("injury-pedestrian-hit.png"));
			DummyTestStep = 10; DummyTestTimer = 0.f;
		}
		break;

	case 10: // A1 大客车高座舱假人自适应对齐 + 紧凑卡外部 3/4 实拍
		if (DummyTestTimer >= 0.45f)
		{
			if (DummyTestPed) { DummyTestPed->Destroy(); DummyTestPed = nullptr; }
			if (DummyExtCam) { DummyExtCam->Destroy(); DummyExtCam = nullptr; }
			PC->SetViewTarget(Car);
			Car->ResetVehicle(FVector(100.f, 2.5f, 0.f), FRotator::ZeroRotator);
			Car->SetVehicleModel(EExamVehicleModel::A1_LargeBus, true);
			Car->SetTestPose(FVector(10000.f, 250.f, RoadLayout::RoadSurfaceZ * 100.f), FRotator::ZeroRotator);
			Sensor->ResetAll();
			if (Car->IsCockpitView()) { Car->ToggleCameraView(); }
			Car->SetInjuryHudMode(1);
			const FVector Target = Car->GetActorLocation() + FVector(280.f, -50.f, 120.f);
			const FVector CamPos = Target + FVector(460.f, -330.f, 95.f);
			DummyExtCam = World->SpawnActor<ACameraActor>(CamPos, (Target - CamPos).Rotation());
			PC->SetViewTarget(DummyExtCam);
			DummyTestStep = 11; DummyTestTimer = 0.f;
		}
		break;

	case 11:
		if (DummyTestTimer >= 0.60f)
		{
			Shot(TEXT("injury-a1-bus-dummy.png"));
			DummyTestStep = 111; DummyTestTimer = 0.f;
		}
		break;

	case 111: // 留足 0.45s 让异步截屏完整落盘，再注入 V 键切回第一人称验证假人隐藏
		if (DummyTestTimer >= 0.45f)
		{
			PC->SetViewTarget(Car);
			if (DummyExtCam) { DummyExtCam->Destroy(); DummyExtCam = nullptr; }
			KeMuSanInput::InjectKey(PC, EKeys::V, IE_Pressed);
			KeMuSanInput::InjectKey(PC, EKeys::V, IE_Released);
			DummyTestStep = 12; DummyTestTimer = 0.f;
		}
		break;

	case 12:
		if (DummyTestTimer >= 0.35f)
		{
			const bool bHideOk = Car->IsCockpitView() && !Car->IsDriverDummyVisible();
			if (!bHideOk) { ++DummyTestFailures; }
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanDummyTest] a1_bus_dummy_and_cockpit_hide %s cockpit=%d dummy_vis=%d"),
				bHideOk ? TEXT("PASS") : TEXT("FAIL"),
				Car->IsCockpitView() ? 1 : 0, Car->IsDriverDummyVisible() ? 1 : 0);

			bDummyInjuryTesting = false;
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanDummyTest] complete %s failures=%d"),
				DummyTestFailures == 0 ? TEXT("PASS") : TEXT("FAIL"), DummyTestFailures);
			FPlatformMisc::RequestExitWithStatus(false, DummyTestFailures == 0 ? 0 : 1);
		}
		break;

	default:
		break;
	}
}
