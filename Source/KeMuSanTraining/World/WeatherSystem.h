// 科目三动态多天气环境管理器（晴天 / 雨天 / 雪天 / 浓雾黄昏）
// 联动光照/天光/高度雾/后期曝光、沥青湿度与覆雪材质、环绕玩家立体雨雪粒子池、环境音与轮胎抓地力。
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ExamTypes.h"
#include "WeatherSystem.generated.h"

class UInstancedStaticMeshComponent;
class ARoadBuilder;
class ABeeper;

UCLASS()
class KEMUSANTRAINING_API AWeatherManager : public AActor
{
	GENERATED_BODY()

public:
	AWeatherManager();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void SetWeather(EWeatherType NewWeather, bool bLog = true);
	void CycleWeather();
	EWeatherType GetWeather() const { return CurrentWeather; }
	float GetGripMultiplier() const { return GripMultiplier; }
	const TCHAR* GetWeatherName() const { return WeatherDisplayName(CurrentWeather); }
	FString GetRoadConditionHint() const;

	// 查找当前世界中的天气管理器
	static AWeatherManager* Get(UWorld* World);

private:
	struct FPrecipDrop
	{
		FVector OffsetCm = FVector::ZeroVector;
		float FallSpeedCmS = 900.f;
		float Phase = 0.f;
		float Scale = 1.f;
	};

	UPROPERTY()
	USceneComponent* Root = nullptr;

	UPROPERTY()
	UInstancedStaticMeshComponent* RainPool = nullptr;

	UPROPERTY()
	UInstancedStaticMeshComponent* SnowPool = nullptr;

	UPROPERTY()
	ARoadBuilder* CachedRoadBuilder = nullptr;

	UPROPERTY()
	ABeeper* CachedBeeper = nullptr;

	EWeatherType CurrentWeather = EWeatherType::Sunny;
	float GripMultiplier = 1.0f;
	float AnimClock = 0.f;
	float GripSyncTimer = 0.f;
	bool bParticlesInitialized = false;

	TArray<FPrecipDrop> RainDrops;
	TArray<FPrecipDrop> SnowFlakes;

	void InitParticles();
	void UpdateParticles(float DeltaSeconds);
	void PushGripToAllVehicles();
	void ApplyAmbientAudio();
	void ResolveRefs();
};
