// 科目三 44.1kHz 多轨实时混音程序化音频合成器
// 支持并发独立音轨（互不吞音）：
//   1. 四缸发动机引擎声（基频 + 2x/3x/4x 谐波 + 柔和进气滤波 + 软削波）
//   2. 机械转向继电器（双脉冲咔哒）
//   3. 轮胎侧滑尖叫声（带通共振噪声，随侧滑状态调制）
//   4. 碰撞金属闷响（随碰撞速度变化 DeltaV 调制低频冲击与阻尼金属衰减）
//   5. 双音蜗牛喇叭（410Hz + 510Hz 谐波）
//   6. 考场提示音（叮 / 双叮 / 警示长音）
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sound/SoundWaveProcedural.h"
#include <atomic>
#include "BeepSynth.generated.h"

class UAudioComponent;

UCLASS()
class KEMUSANTRAINING_API USimpleToneWave : public USoundWaveProcedural
{
	GENERATED_BODY()

public:
	USimpleToneWave(const FObjectInitializer& ObjectInitializer);

	// 兼容旧接口：1 叮 / 2 双叮 / 3 警示
	void TriggerPrompt(int32 InPromptType);
	void TriggerImpact(float DeltaVMs);
	void TriggerExplosion(float Intensity = 1.0f);
	void SetWeatherAmbient(float InRain, float InWind);
	void SetRadioChannel(int32 InChannel);
	void SetTurboBoostLevel(float InLevel);
	void TriggerCameraShutter();
	void SetHornState(bool bOn) { bHornOn.store(bOn, std::memory_order_relaxed); }
	void SetIndicatorState(bool bOn) { bIndicatorOn.store(bOn, std::memory_order_relaxed); }
	void SetEngineParams(float InRpm, float InThrottle, bool bInStalled);
	void SetHeavyDieselAudio(bool bHeavy) { bHeavyDiesel.store(bHeavy, std::memory_order_relaxed); }
	void SetSkidIntensity(float Intensity) { SkidLevel.store(FMath::Clamp(Intensity, 0.f, 1.f), std::memory_order_relaxed); }

	virtual int32 OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples) override;

private:
	// 音频线程无锁读取状态
	std::atomic<float> EngineRpm{ 850.f };
	std::atomic<float> EngineThrottle{ 0.f };
	std::atomic<bool> bEngineStalled{ false };
	std::atomic<bool> bHeavyDiesel{ false };
	std::atomic<bool> bHornOn{ false };
	std::atomic<bool> bIndicatorOn{ false };
	std::atomic<float> SkidLevel{ 0.f };
	std::atomic<int32> PendingPrompt{ 0 };
	std::atomic<float> PendingImpactStrength{ 0.f };
	std::atomic<float> PendingExplosionStrength{ 0.f };
	std::atomic<float> RainAmbient{ 0.f };
	std::atomic<float> WindAmbient{ 0.f };
	std::atomic<int32> RadioChannel{ 0 };
	std::atomic<float> TurboLevel{ 0.f };
	std::atomic<bool> bPendingShutter{ false };

	// 仅在音频回调线程读写的相位与滤波器状态
	double EnginePhase = 0.0;
	double HornPhase = 0.0;
	double PromptPhase = 0.0;
	double PromptTime = 99.0;
	int32 ActivePrompt = 0;

	double IndicatorClock = 0.0;
	double ImpactTime = 99.0;
	float ImpactAmp = 0.f;
	double ImpactPhase = 0.0;
	double ExplosionTime = 99.0;
	float ExplosionAmp = 0.f;
	double ExplosionPhase = 0.0;
	float WeatherLowState = 0.f;
	float WindLowState = 0.f;
	float ExpLowState = 0.f;
	double RadioClock = 0.0;
	double RadioPhaseA = 0.0;
	double RadioPhaseB = 0.0;
	double TurboPhase = 0.0;
	double ShutterTime = 99.0;

	float NoiseState = 0.f;
	float SkidBandState = 0.f;
	float SkidLowState = 0.f;
	uint32 RngSeed = 0x5A3C91F7u;

	float NextWhiteNoise();
};

UCLASS()
class KEMUSANTRAINING_API ABeeper : public AActor
{
	GENERATED_BODY()

public:
	ABeeper();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void PlayDing();
	void PlayDoubleDing();
	void PlayWarn();
	void PlayImpact(float DeltaVMs);
	void PlayExplosion(float Intensity = 1.0f);
	void SetWeatherAmbient(float InRain, float InWind);
	void SetRadioChannel(int32 InChannel);
	void SetTurboBoostLevel(float InLevel);
	void PlayCameraShutter();

	void SetHorn(bool bOn);
	void SetIndicator(bool bOn);
	void SetEngineRpm(float Rpm);
	void SetEngineState(float Rpm, float Throttle, bool bStalled);
	void SetHeavyDieselAudio(bool bHeavy);
	void SetSkidIntensity(float Intensity);

protected:
	UPROPERTY(VisibleAnywhere)
	UAudioComponent* AudioComp = nullptr;

	UPROPERTY()
	USimpleToneWave* Wave = nullptr;

	bool bHornOn = false;
	bool bIndicatorOn = false;
	bool bEngineStalled = false;
	bool bHeavyDiesel = false;
	float EngineRpm = 850.f;
	float EngineThrottle = 0.f;
	float SkidIntensity = 0.f;
	float RainLevel = 0.f;
	float WindLevel = 0.f;
	int32 RadioChannel = 0;
	float TurboLevel = 0.f;
};
