#include "BeepSynth.h"

#include "Components/AudioComponent.h"

USimpleToneWave::USimpleToneWave(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetSampleRate(44100);
	NumChannels = 1;
	bLooping = true;
}

void USimpleToneWave::TriggerPrompt(int32 InPromptType)
{
	PendingPrompt.store(InPromptType, std::memory_order_release);
}

void USimpleToneWave::TriggerImpact(float DeltaVMs)
{
	const float Strength = FMath::Clamp(DeltaVMs / 8.f, 0.15f, 1.0f);
	float Prev = PendingImpactStrength.load(std::memory_order_relaxed);
	while (Strength > Prev && !PendingImpactStrength.compare_exchange_weak(Prev, Strength, std::memory_order_release))
	{
	}
}

void USimpleToneWave::TriggerExplosion(float Intensity)
{
	const float Strength = FMath::Clamp(Intensity, 0.25f, 1.2f);
	float Prev = PendingExplosionStrength.load(std::memory_order_relaxed);
	while (Strength > Prev && !PendingExplosionStrength.compare_exchange_weak(Prev, Strength, std::memory_order_release))
	{
	}
}

void USimpleToneWave::SetWeatherAmbient(float InRain, float InWind)
{
	RainAmbient.store(FMath::Clamp(InRain, 0.f, 1.f), std::memory_order_relaxed);
	WindAmbient.store(FMath::Clamp(InWind, 0.f, 1.f), std::memory_order_relaxed);
}

void USimpleToneWave::SetRadioChannel(int32 InChannel)
{
	RadioChannel.store(FMath::Clamp(InChannel, 0, 3), std::memory_order_relaxed);
}

void USimpleToneWave::SetTurboBoostLevel(float InLevel)
{
	TurboLevel.store(FMath::Clamp(InLevel, 0.f, 1.f), std::memory_order_relaxed);
}

void USimpleToneWave::TriggerCameraShutter()
{
	bPendingShutter.store(true, std::memory_order_release);
}

void USimpleToneWave::SetEngineParams(float InRpm, float InThrottle, bool bInStalled)
{
	EngineRpm.store(FMath::Clamp(InRpm, 0.f, 7000.f), std::memory_order_relaxed);
	EngineThrottle.store(FMath::Clamp(InThrottle, 0.f, 1.f), std::memory_order_relaxed);
	bEngineStalled.store(bInStalled, std::memory_order_relaxed);
}

float USimpleToneWave::NextWhiteNoise()
{
	// 轻量 Xorshift32，无锁零分配
	RngSeed ^= RngSeed << 13;
	RngSeed ^= RngSeed >> 17;
	RngSeed ^= RngSeed << 5;
	return (static_cast<float>(RngSeed & 0xFFFFu) / 32767.5f) - 1.0f;
}

int32 USimpleToneWave::OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples)
{
	OutAudio.SetNum(NumSamples * sizeof(int16));
	int16* Ptr = reinterpret_cast<int16*>(OutAudio.GetData());

	const double SR = static_cast<double>(SampleRate);
	const double InvSR = 1.0 / SR;

	// 提取一次性触发事件
	const int32 NewPrompt = PendingPrompt.exchange(0, std::memory_order_acquire);
	if (NewPrompt > 0)
	{
		ActivePrompt = NewPrompt;
		PromptTime = 0.0;
		PromptPhase = 0.0;
	}
	const float NewImpact = PendingImpactStrength.exchange(0.f, std::memory_order_acquire);
	if (NewImpact > 0.f)
	{
		ImpactAmp = FMath::Max(ImpactAmp, NewImpact);
		ImpactTime = 0.0;
		ImpactPhase = 0.0;
	}
	const float NewExplosion = PendingExplosionStrength.exchange(0.f, std::memory_order_acquire);
	if (NewExplosion > 0.f)
	{
		ExplosionAmp = FMath::Max(ExplosionAmp, NewExplosion);
		ExplosionTime = 0.0;
		ExplosionPhase = 0.0;
	}

	const float Rpm = EngineRpm.load(std::memory_order_relaxed);
	const float Thr = EngineThrottle.load(std::memory_order_relaxed);
	const bool bStalled = bEngineStalled.load(std::memory_order_relaxed);
	const bool bDiesel = bHeavyDiesel.load(std::memory_order_relaxed);
	const bool bHorn = bHornOn.load(std::memory_order_relaxed);
	const bool bInd = bIndicatorOn.load(std::memory_order_relaxed);
	const float Skid = SkidLevel.load(std::memory_order_relaxed);
	const float Rain = RainAmbient.load(std::memory_order_relaxed);
	const float Wind = WindAmbient.load(std::memory_order_relaxed);
	const int32 Radio = RadioChannel.load(std::memory_order_relaxed);
	const float Turbo = TurboLevel.load(std::memory_order_relaxed);
	if (bPendingShutter.exchange(false, std::memory_order_acquire))
	{
		ShutterTime = 0.0;
	}

	static const float JazzChords[4][3] = {
		{ 261.63f, 329.63f, 392.00f }, // Cmaj
		{ 220.00f, 261.63f, 329.63f }, // Am
		{ 174.61f, 220.00f, 261.63f }, // F
		{ 196.00f, 246.94f, 293.66f }  // G
	};
	static const float SynthNotes[8] = { 110.0f, 130.81f, 146.83f, 164.81f, 196.0f, 164.81f, 146.83f, 130.81f };
	static const float MusicBoxNotes[8] = { 523.25f, 659.25f, 783.99f, 659.25f, 587.33f, 659.25f, 783.99f, 1046.50f };

	for (int32 i = 0; i < NumSamples; ++i)
	{
		float Mix = 0.f;
		const float Noise = NextWhiteNoise();

		// 1. 发动机音轨（轿车四缸汽油 vs 重卡/大客/军车低沉浑厚柴油机）
		if (!bStalled && Rpm > 120.f)
		{
			const double Scale = bDiesel ? 0.65 : 1.0;
			const double FireFreq = FMath::Clamp((static_cast<double>(Rpm) / 30.0) * Scale, bDiesel ? 18.0 : 26.0, 240.0);
			EnginePhase += FireFreq * InvSR;
			if (EnginePhase >= 1.0) { EnginePhase -= 1.0; }
			const double P = EnginePhase * 2.0 * PI;
			const float Harmonic = bDiesel
				? (FMath::Sin(P) * 0.56f + FMath::Sin(P * 1.5) * 0.16f + FMath::Sin(P * 2.0) * (0.28f + 0.16f * Thr) + FMath::Sin(P * 3.0) * (0.14f + 0.18f * Thr))
				: (FMath::Sin(P) * 0.48f + FMath::Sin(P * 2.0) * (0.24f + 0.14f * Thr) + FMath::Sin(P * 3.0) * (0.10f + 0.16f * Thr) + FMath::Sin(P * 4.0) * (0.05f + 0.08f * Thr));
			NoiseState += (bDiesel ? 0.06f : 0.04f) * (Noise - NoiseState);
			const float EngineGain = (bDiesel ? 0.13f : 0.11f) + 0.13f * Thr + FMath::Clamp((Rpm - 850.f) / 5400.f, 0.f, 1.f) * 0.07f;
			Mix += (Harmonic + NoiseState * (bDiesel ? 0.50f : 0.35f)) * EngineGain;
		}

		// 2. 机械转向灯继电器（每 0.7s 双脉冲：咔 2.2kHz / 哒 1.7kHz）
		if (bInd)
		{
			IndicatorClock += InvSR;
			if (IndicatorClock >= 0.70) { IndicatorClock -= 0.70; }
			if (IndicatorClock < 0.018)
			{
				const float Env = static_cast<float>(1.0 - IndicatorClock / 0.018);
				Mix += FMath::Sin(IndicatorClock * 2.0 * PI * 2200.0) * Env * 0.22f;
			}
			else if (IndicatorClock >= 0.35 && IndicatorClock < 0.368)
			{
				const double Lt = IndicatorClock - 0.35;
				const float Env = static_cast<float>(1.0 - Lt / 0.018);
				Mix += FMath::Sin(Lt * 2.0 * PI * 1700.0) * Env * 0.18f;
			}
		}
		else
		{
			IndicatorClock = 0.0;
		}

		// 3. 轮胎侧滑共振音（高通+低通带通近似 1.8~2.6kHz 橡胶摩擦声）
		if (Skid > 0.02f)
		{
			SkidLowState += 0.26f * (Noise - SkidLowState);
			SkidBandState += 0.18f * ((Noise - SkidLowState) - SkidBandState);
			const float SquealTone = FMath::Sin(EnginePhase * 2.0 * PI * 17.0) * 0.22f;
			Mix += (SkidBandState * 0.75f + SquealTone * 0.25f) * Skid * 0.30f;
		}

		// 4. 碰撞金属闷响（低频冲击 + 金属衰减泛音）
		if (ImpactTime < 0.55)
		{
			ImpactTime += InvSR;
			const float T = static_cast<float>(ImpactTime);
			const float EnvLow = FMath::Exp(-T * 11.f);
			const float EnvNoise = FMath::Exp(-T * 18.f);
			ImpactPhase += (115.0 - 45.0 * FMath::Min(T * 3.0, 1.0)) * InvSR;
			const float Thud = FMath::Sin(ImpactPhase * 2.0 * PI) * EnvLow * 0.65f +
				(Noise * 0.45f + FMath::Sin(ImpactPhase * 7.3 * PI) * 0.25f) * EnvNoise * 0.45f;
			Mix += Thud * ImpactAmp * 0.70f;
		}

		// 5. 喇叭（轿车双音蜗牛喇叭 410+510Hz vs 重卡/大客/军车双音气笛 185+232Hz）
		if (bHorn)
		{
			const double BaseFreq = bDiesel ? 185.0 : 410.0;
			HornPhase += BaseFreq * InvSR;
			if (HornPhase >= 1.0) { HornPhase -= 1.0; }
			const double HP = HornPhase * 2.0 * PI;
			const float SecondRatio = bDiesel ? 1.254f : 1.244f;
			Mix += (FMath::Sin(HP) * 0.50f + FMath::Sin(HP * SecondRatio) * 0.42f + FMath::Sin(HP * 2.0) * (bDiesel ? 0.22f : 0.15f)) * (bDiesel ? 0.42f : 0.36f);
		}

		// 6. 考场提示音（高优先级叠加，永不被引擎或转向音吞掉）
		if (ActivePrompt > 0)
		{
			PromptTime += InvSR;
			const float T = static_cast<float>(PromptTime);
			float PSample = 0.f;
			if (ActivePrompt == 1) // 叮
			{
				if (T < 0.28f)
				{
					const float Env = 1.f - T / 0.28f;
					PSample = FMath::Sin(PromptPhase * 2.0 * PI) * Env * 0.42f;
					PromptPhase += 880.0 * InvSR;
				}
				else { ActivePrompt = 0; }
			}
			else if (ActivePrompt == 2) // 双叮
			{
				const float T1 = T - 0.01f;
				const float T2 = T - 0.24f;
				float Env = 0.f;
				if (T1 >= 0.f && T1 < 0.18f) { Env = 1.f - T1 / 0.18f; }
				else if (T2 >= 0.f && T2 < 0.22f) { Env = 1.f - T2 / 0.22f; }
				if (Env > 0.f)
				{
					PSample = FMath::Sin(PromptPhase * 2.0 * PI) * Env * 0.42f;
					PromptPhase += 980.0 * InvSR;
				}
				else if (T > 0.52f) { ActivePrompt = 0; }
			}
			else if (ActivePrompt == 3) // 警示长音
			{
				if (T < 0.48f)
				{
					const float Env = 1.f - T / 0.48f;
					PSample = (FMath::Sin(PromptPhase * 2.0 * PI) * 0.8f + FMath::Sin(PromptPhase * 4.0 * PI) * 0.2f) * Env * 0.48f;
					PromptPhase += 420.0 * InvSR;
				}
				else { ActivePrompt = 0; }
			}
			Mix += PSample;
		}

		// 7. 雨声与寒风环境音轨（柔和低通/带通噪声）
		if (Rain > 0.01f)
		{
			WeatherLowState += 0.28f * (Noise - WeatherLowState);
			const float RainHiss = (Noise - WeatherLowState * 0.55f) * 0.14f * Rain;
			Mix += RainHiss;
		}
		if (Wind > 0.01f)
		{
			WindLowState += 0.025f * (Noise - WindLowState);
			Mix += WindLowState * 0.35f * Wind;
		}

		// 8. 剧烈爆炸音轨（深沉低频爆轰 + 碎裂冲击尾音）
		if (ExplosionTime < 2.2)
		{
			ExplosionTime += InvSR;
			const float T = static_cast<float>(ExplosionTime);
			const float BoomEnv = FMath::Exp(-T * 3.4f);
			const float CrackEnv = FMath::Exp(-T * 10.5f);
			ExplosionPhase += (72.0 - 46.0 * FMath::Min(T * 1.4f, 1.0f)) * InvSR;
			ExpLowState += 0.08f * (Noise - ExpLowState);
			const float Boom = FMath::Sin(ExplosionPhase * 2.0 * PI) * BoomEnv * 0.85f +
				ExpLowState * BoomEnv * 0.95f +
				Noise * CrackEnv * 0.55f;
			Mix += Boom * ExplosionAmp * 0.82f;
		}

		// 9. 车载复古电台（默认 Channel=0 零开销）
		if (Radio > 0)
		{
			RadioClock += InvSR;
			if (Radio == 1) // FM 98.5 午后轻爵士 Lo-Fi
			{
				const double BeatLen = 1.6;
				const int32 ChordIdx = static_cast<int32>(RadioClock / BeatLen) % 4;
				const float BeatFrac = static_cast<float>(FMath::Fmod(RadioClock, BeatLen) / BeatLen);
				const float Env = FMath::Sin(BeatFrac * PI) * 0.65f + 0.25f;
				const float F0 = JazzChords[ChordIdx][0];
				const float F1 = JazzChords[ChordIdx][1];
				const float F2 = JazzChords[ChordIdx][2];
				RadioPhaseA += static_cast<double>(F0) * InvSR;
				RadioPhaseB += static_cast<double>(F1) * InvSR;
				if (RadioPhaseA >= 1.0) { RadioPhaseA -= 1.0; }
				if (RadioPhaseB >= 1.0) { RadioPhaseB -= 1.0; }
				const float Pad = (FMath::Sin(RadioPhaseA * 2.0 * PI) * 0.45f +
					FMath::Sin(RadioPhaseB * 2.0 * PI) * 0.35f +
					FMath::Sin(RadioClock * 2.0 * PI * F2) * 0.25f) * Env;
				Mix += Pad * 0.14f + Noise * 0.008f; // 轻微黑胶温暖底噪
			}
			else if (Radio == 2) // FM 103.9 霓虹夜巡 Synthwave 琶音
			{
				const double StepLen = 0.18;
				const int32 NoteIdx = static_cast<int32>(RadioClock / StepLen) % 8;
				const float StepFrac = static_cast<float>(FMath::Fmod(RadioClock, StepLen) / StepLen);
				const float Env = FMath::Exp(-StepFrac * 3.8f);
				const float Freq = SynthNotes[NoteIdx];
				RadioPhaseA += static_cast<double>(Freq) * InvSR;
				RadioPhaseB += static_cast<double>(Freq * 2.0f) * InvSR;
				if (RadioPhaseA >= 1.0) { RadioPhaseA -= 1.0; }
				if (RadioPhaseB >= 1.0) { RadioPhaseB -= 1.0; }
				const float SawA = static_cast<float>(RadioPhaseA * 2.0 - 1.0);
				const float SqB = RadioPhaseB < 0.5 ? 0.5f : -0.5f;
				Mix += (SawA * 0.55f + SqB * 0.25f) * Env * 0.13f;
			}
			else if (Radio == 3) // FM 88.8 驾校解压八音盒
			{
				const double StepLen = 0.42;
				const int32 NoteIdx = static_cast<int32>(RadioClock / StepLen) % 8;
				const float StepFrac = static_cast<float>(FMath::Fmod(RadioClock, StepLen) / StepLen);
				const float Env = FMath::Exp(-StepFrac * 4.5f);
				const float Freq = MusicBoxNotes[NoteIdx];
				RadioPhaseA += static_cast<double>(Freq) * InvSR;
				if (RadioPhaseA >= 1.0) { RadioPhaseA -= 1.0; }
				const float Bell = FMath::Sin(RadioPhaseA * 2.0 * PI) * 0.72f + FMath::Sin(RadioPhaseA * 4.0 * PI) * 0.22f;
				Mix += Bell * Env * 0.15f;
			}
		}

		// 10. 涡轮氮气高频柔哨音 + 电子眼干脆双脉冲快门咔嚓声
		if (Turbo > 0.02f)
		{
			TurboPhase += (1350.0 + 950.0 * static_cast<double>(Turbo)) * InvSR;
			if (TurboPhase >= 1.0) { TurboPhase -= 1.0; }
			Mix += (FMath::Sin(TurboPhase * 2.0 * PI) * 0.48f + Noise * 0.22f) * Turbo * 0.16f;
		}
		if (ShutterTime < 0.16)
		{
			ShutterTime += InvSR;
			const float T = static_cast<float>(ShutterTime);
			float Click = 0.f;
			if (T < 0.022f) { Click = (1.f - T / 0.022f) * (Noise * 0.85f + FMath::Sin(T * 2.0f * PI * 3200.f) * 0.45f); }
			else if (T >= 0.055f && T < 0.080f)
			{
				const float Lt = T - 0.055f;
				Click = (1.f - Lt / 0.025f) * (Noise * 0.75f + FMath::Sin(Lt * 2.0f * PI * 2400.f) * 0.40f);
			}
			Mix += Click * 0.62f;
		}

		// 软削波防止多轨叠加爆音
		const float SoftClipped = Mix / (1.0f + FMath::Abs(Mix) * 0.45f);
		Ptr[i] = static_cast<int16>(FMath::Clamp(SoftClipped, -0.98f, 0.98f) * 32000.f);
	}

	return NumSamples;
}

// ---------------------------------------------------------------------------
// ABeeper
// ---------------------------------------------------------------------------
ABeeper::ABeeper()
{
	PrimaryActorTick.bCanEverTick = true;
	AudioComp = CreateDefaultSubobject<UAudioComponent>(TEXT("Audio"));
	AudioComp->bIsUISound = true;
	AudioComp->SetVolumeMultiplier(0.65f);
}

void ABeeper::BeginPlay()
{
	Super::BeginPlay();

	Wave = NewObject<USimpleToneWave>(this);
	if (Wave && AudioComp)
	{
		AudioComp->SetSound(Wave);
		AudioComp->Play();
	}
}

void ABeeper::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Wave)
	{
		return;
	}
	Wave->SetHornState(bHornOn);
	Wave->SetIndicatorState(bIndicatorOn);
	Wave->SetEngineParams(EngineRpm, EngineThrottle, bEngineStalled);
	Wave->SetHeavyDieselAudio(bHeavyDiesel);
	Wave->SetSkidIntensity(SkidIntensity);
	Wave->SetWeatherAmbient(RainLevel, WindLevel);
	Wave->SetRadioChannel(RadioChannel);
	Wave->SetTurboBoostLevel(TurboLevel);
}

void ABeeper::PlayDing()
{
	if (Wave) { Wave->TriggerPrompt(1); }
}

void ABeeper::PlayDoubleDing()
{
	if (Wave) { Wave->TriggerPrompt(2); }
}

void ABeeper::PlayWarn()
{
	if (Wave) { Wave->TriggerPrompt(3); }
}

void ABeeper::PlayImpact(float DeltaVMs)
{
	if (Wave) { Wave->TriggerImpact(DeltaVMs); }
}

void ABeeper::PlayExplosion(float Intensity)
{
	if (Wave) { Wave->TriggerExplosion(Intensity); }
}

void ABeeper::SetWeatherAmbient(float InRain, float InWind)
{
	RainLevel = FMath::Clamp(InRain, 0.f, 1.f);
	WindLevel = FMath::Clamp(InWind, 0.f, 1.f);
}

void ABeeper::SetRadioChannel(int32 InChannel)
{
	RadioChannel = FMath::Clamp(InChannel, 0, 3);
	if (Wave) { Wave->SetRadioChannel(RadioChannel); }
}

void ABeeper::SetTurboBoostLevel(float InLevel)
{
	TurboLevel = FMath::Clamp(InLevel, 0.f, 1.f);
	if (Wave) { Wave->SetTurboBoostLevel(TurboLevel); }
}

void ABeeper::PlayCameraShutter()
{
	if (Wave) { Wave->TriggerCameraShutter(); }
}

void ABeeper::SetHorn(bool bOn) { bHornOn = bOn; }
void ABeeper::SetIndicator(bool bOn) { bIndicatorOn = bOn; }
void ABeeper::SetEngineRpm(float Rpm) { EngineRpm = Rpm; }
void ABeeper::SetEngineState(float Rpm, float Throttle, bool bStalled)
{
	EngineRpm = Rpm;
	EngineThrottle = Throttle;
	bEngineStalled = bStalled;
}
void ABeeper::SetHeavyDieselAudio(bool bHeavy) { bHeavyDiesel = bHeavy; }
void ABeeper::SetSkidIntensity(float Intensity) { SkidIntensity = Intensity; }
