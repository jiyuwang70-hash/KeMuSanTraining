#include "KeMuSanGameMode.h"

#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/GenericPlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "TimerManager.h"

#include "ExamController.h"
#include "KeMuSanAutomationTests.h"
#include "KeMuSanHUD.h"
#include "KeMuSanPawn.h"
#include "KeMuSanPlayerController.h"
#include "KeMuSanUnits.h"
#include "RoadLayout.h"
#include "WeatherSystem.h"
#include "FunWorldManager.h"

AKeMuSanGameMode::AKeMuSanGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = AKeMuSanPawn::StaticClass();
	PlayerControllerClass = AKeMuSanPlayerController::StaticClass();
	HUDClass = AKeMuSanHUD::StaticClass();
	TestDriver = CreateDefaultSubobject<UKeMuSanGMTestDriver>(TEXT("TestDriver"));
}

void AKeMuSanGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (TestDriver)
	{
		TestDriver->TickDriver(DeltaSeconds);
	}
}

void AKeMuSanGameMode::BeginPlay()
{
	Super::BeginPlay();

	// 铺设大范围静态地面碰撞体，托举道路、车辆及测试区域
	UBoxComponent* Ground = NewObject<UBoxComponent>(this, TEXT("VehicleGround"));
	Ground->SetMobility(EComponentMobility::Static);
	Ground->SetBoxExtent(FVector(500000.f, 500000.f, 100.f));
	Ground->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Ground->SetCollisionObjectType(ECC_WorldStatic);
	Ground->SetCollisionResponseToAllChannels(ECR_Ignore);
	Ground->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Block);
	Ground->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Ground->SetWorldLocation(FVector(150000.f, 150000.f, -100.f));
	Ground->RegisterComponent();

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ExamController = GetWorld()->SpawnActor<AExamController>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	WeatherManager = GetWorld()->SpawnActor<AWeatherManager>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	FunWorldManager = GetWorld()->SpawnActor<AFunWorldManager>(FVector::ZeroVector, FRotator::ZeroRotator, Params);

	UE_LOG(LogTemp, Log, TEXT("[KeMuSan] GameMode BeginPlay, ExamController=%s"), ExamController ? TEXT("OK") : TEXT("NULL"));

	if (TestDriver)
	{
		TestDriver->InitializeFromCommandLine();
	}

	// 自动驾驶截图回归入口（支持交通回归与 FPS 基准采集）
	if (FParse::Param(FCommandLine::Get(), TEXT("autotest")))
	{
		UE_LOG(LogTemp, Log, TEXT("[KeMuSan] autotest flag detected, starting free practice"));
		StartFreePractice(ETransmissionType::Manual);

		if (!FParse::Param(FCommandLine::Get(), TEXT("no-auto-shot")))
		{
			GetWorldTimerManager().SetTimer(AutoShotTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
			{
				if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
				{
					PC->ConsoleCommand(TEXT("shot"), true);
				}
			}), 4.f, true, 4.f);
		}

		if (FParse::Param(FCommandLine::Get(), TEXT("traffic-regression")))
		{
			FString RegressionScenario(TEXT("road_test_default"));
			FParse::Value(FCommandLine::Get(), TEXT("traffic-scenario="), RegressionScenario);
			float ExitAfter = 18.f;
			if (RegressionScenario.Equals(TEXT("crosswalk_yield"), ESearchCase::IgnoreCase) ||
				RegressionScenario.Equals(TEXT("pedestrian_yield"), ESearchCase::IgnoreCase))
			{
				ExitAfter = 52.f;
			}
			else if (RegressionScenario.Equals(TEXT("follow_and_meet"), ESearchCase::IgnoreCase))
			{
				ExitAfter = 30.f;
			}
			else if (RegressionScenario.Equals(TEXT("full_mix"), ESearchCase::IgnoreCase) ||
				RegressionScenario.Equals(TEXT("road_test_default"), ESearchCase::IgnoreCase))
			{
				ExitAfter = 34.f;
			}
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanTraffic] regression_window scenario=%s seconds=%.0f"), *RegressionScenario, ExitAfter);
			GetWorldTimerManager().SetTimer(TrafficRegressionExitTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
			{
				UE_LOG(LogTemp, Log, TEXT("[KeMuSanTraffic] regression_complete"));
				FGenericPlatformMisc::RequestExit(false);
			}), ExitAfter, false);
		}
	}
}

void AKeMuSanGameMode::RestartPlayer(AController* NewPlayer)
{
	if (!NewPlayer || !DefaultPawnClass)
	{
		return;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector SpawnWorld = KeMuSanUnits::MetersToWorld(RoadLayout::StartPose);
	APawn* NewPawn = GetWorld()->SpawnActor<APawn>(DefaultPawnClass, SpawnWorld, FRotator::ZeroRotator, Params);
	if (NewPawn)
	{
		NewPlayer->Possess(NewPawn);
		NewPawn->SetActorLocationAndRotation(SpawnWorld, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("[KeMuSan] Failed to spawn default pawn!"));
	}
}

void AKeMuSanGameMode::StartExam(ETransmissionType TransType)
{
	if (!ExamController)
	{
		return;
	}
	UGameplayStatics::SetGamePaused(GetWorld(), false);
	bPaused = false;
	ExamController->OnPauseChanged(false);
	CurrentTransmission = TransType;
	bGameStarted = true;
	bExamMode = true;
	ExamController->SetTransmission(TransType);
	ExamController->BeginExam(true);

	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (AKeMuSanPawn* Car = Cast<AKeMuSanPawn>(PC->GetPawn()))
		{
			Car->SetTransmission(TransType);
		}
	}
}

void AKeMuSanGameMode::StartFreePractice(ETransmissionType TransType)
{
	if (bGameStarted || !ExamController)
	{
		return;
	}
	CurrentTransmission = TransType;
	bGameStarted = true;
	bExamMode = false;
	ExamController->SetTransmission(TransType);
	ExamController->BeginExam(false);

	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (AKeMuSanPawn* Car = Cast<AKeMuSanPawn>(PC->GetPawn()))
		{
			Car->SetTransmission(TransType);
		}
	}
}

void AKeMuSanGameMode::RestartGame()
{
	UGameplayStatics::SetGamePaused(GetWorld(), false);
	bPaused = false;
	UGameplayStatics::OpenLevel(this, TEXT("/Engine/Maps/Entry"), true);
}

void AKeMuSanGameMode::TogglePause()
{
	if (!bGameStarted)
	{
		return;
	}
	bPaused = !bPaused;
	UGameplayStatics::SetGamePaused(GetWorld(), bPaused);
	if (ExamController)
	{
		ExamController->OnPauseChanged(bPaused);
	}
}
