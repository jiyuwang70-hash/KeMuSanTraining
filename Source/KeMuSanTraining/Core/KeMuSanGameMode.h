// 科目三模拟游戏 GameMode（已将展示截图与物理测试驱动剥离至 UKeMuSanGMTestDriver）
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "ExamTypes.h"
#include "KeMuSanGameMode.generated.h"

class AController;
class AExamController;
class AWeatherManager;
class AFunWorldManager;
class UKeMuSanGMTestDriver;

UCLASS()
class KEMUSANTRAINING_API AKeMuSanGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AKeMuSanGameMode();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void RestartPlayer(AController* NewPlayer) override;

	UFUNCTION(BlueprintCallable, Category = "Exam")
	void StartExam(ETransmissionType TransType = ETransmissionType::Manual);

	UFUNCTION(BlueprintCallable, Category = "Exam")
	void StartFreePractice(ETransmissionType TransType = ETransmissionType::Manual);

	UFUNCTION(BlueprintCallable, Category = "Exam")
	void RestartGame();

	UFUNCTION(BlueprintCallable, Category = "Exam")
	void TogglePause();

	UFUNCTION(BlueprintPure, Category = "Exam")
	AExamController* GetExamController() const { return ExamController; }

	UFUNCTION(BlueprintPure, Category = "Exam")
	AWeatherManager* GetWeatherManager() const { return WeatherManager; }

	UFUNCTION(BlueprintPure, Category = "Exam")
	AFunWorldManager* GetFunWorldManager() const { return FunWorldManager; }

	UFUNCTION(BlueprintPure, Category = "Exam")
	bool IsGameStarted() const { return bGameStarted; }

	UPROPERTY(BlueprintReadOnly, Category = "Exam")
	bool bExamMode = false;

	UPROPERTY(BlueprintReadOnly, Category = "Exam")
	bool bGameStarted = false;

	UPROPERTY(BlueprintReadOnly, Category = "Exam")
	bool bPaused = false;

	UPROPERTY(BlueprintReadOnly, Category = "Exam")
	ETransmissionType CurrentTransmission = ETransmissionType::Manual;

protected:
	UPROPERTY()
	AExamController* ExamController = nullptr;

	UPROPERTY()
	AWeatherManager* WeatherManager = nullptr;

	UPROPERTY()
	AFunWorldManager* FunWorldManager = nullptr;

	UPROPERTY()
	UKeMuSanGMTestDriver* TestDriver = nullptr;

	FTimerHandle AutoShotTimer;
	FTimerHandle TrafficRegressionExitTimer;
};
