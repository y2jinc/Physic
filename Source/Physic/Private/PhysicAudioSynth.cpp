#include "PhysicAudioSynth.h"
#include "Sound/SoundWaveProcedural.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "UObject/StrongObjectPtr.h"
#include "HAL/CriticalSection.h"
#include "Misc/ScopeLock.h"
#include <cmath>

namespace
{
	constexpr int32 BGMSampleRate = 22050;

	TWeakObjectPtr<UWorld> GActiveBGMWorld;
	TStrongObjectPtr<UAudioComponent> GActiveBGMComp;
	TStrongObjectPtr<USoundWaveProcedural> GActiveBGMWave;
	FDelegateHandle GBGMWorldTearDownHandle;
	FCriticalSection GBGMQueueMutex;
	int32 GBGMStreamReadSample = 0;
	float GBGMCurrentVolume = 0.25f;
	float GBGMCurrentPitch = 1.0f;

	float MidiToFreq(int32 MidiNote)
	{
		return 440.0f * FMath::Pow(2.0f, (static_cast<float>(MidiNote) - 69.0f) / 12.0f);
	}

	// 2-Operator FM 합성 유틸리티 (90년대 SoundBlaster / OPL3 / 아케이드 FM 음원 특유의 윤기)
	float SynthFM2Op(float CarrierPhase, float ModPhase, float ModIndex)
	{
		return FMath::Sin(CarrierPhase + ModIndex * FMath::Sin(ModPhase));
	}

	// 클래식 레트로 펄스파 (Duty = 0.25f / 0.50f)
	float RetroPulse(float Phase, float Duty)
	{
		const float Norm = FMath::Fmod(Phase / (2.0f * PI), 1.0f);
		const float Wrapped = (Norm < 0.0f) ? (Norm + 1.0f) : Norm;
		return (Wrapped < Duty) ? 1.0f : -1.0f;
	}

	// 부드러운 삼각파 (-1 ~ +1)
	float SoftTriangle(float Phase)
	{
		const float Norm = FMath::Fmod(Phase / (2.0f * PI), 1.0f);
		const float Wrapped = (Norm < 0.0f) ? (Norm + 1.0f) : Norm;
		return (Wrapped < 0.5f) ? (4.0f * Wrapped - 1.0f) : (3.0f - 4.0f * Wrapped);
	}

	void PumpBGMAudio(USoundWaveProcedural* Wave, int32 MinTargetBytes)
	{
		if (!Wave)
		{
			return;
		}
		int32 SampleRate = BGMSampleRate;
		const TArray<int16>& LoopPCM = UPhysicAudioSynth::GetOrBuildBGMLoopPCM(SampleRate);
		if (LoopPCM.Num() <= 0)
		{
			return;
		}

		FScopeLock Lock(&GBGMQueueMutex);
		const int32 ChunkSamples = (SampleRate * 3) / 2; // 1.5s chunk
		while (Wave->GetAvailableAudioByteCount() < MinTargetBytes)
		{
			const int32 RemainingToEnd = LoopPCM.Num() - GBGMStreamReadSample;
			const int32 Count = FMath::Min(ChunkSamples, RemainingToEnd);
			if (Count > 0)
			{
				Wave->QueueAudio(
					reinterpret_cast<const uint8*>(LoopPCM.GetData() + GBGMStreamReadSample),
					Count * static_cast<int32>(sizeof(int16)));
				GBGMStreamReadSample = (GBGMStreamReadSample + Count) % LoopPCM.Num();
			}
			else
			{
				GBGMStreamReadSample = 0;
			}
		}
	}

	void ResetBGMHandles()
	{
		if (GBGMWorldTearDownHandle.IsValid())
		{
			FWorldDelegates::OnWorldBeginTearDown.Remove(GBGMWorldTearDownHandle);
			GBGMWorldTearDownHandle.Reset();
		}
		if (USoundWaveProcedural* Wave = GActiveBGMWave.Get())
		{
			Wave->OnSoundWaveProceduralUnderflow.Unbind();
		}
		if (UAudioComponent* Comp = GActiveBGMComp.Get())
		{
			if (IsValid(Comp))
			{
				Comp->Stop();
				Comp->DestroyComponent();
			}
		}
		GActiveBGMComp.Reset();
		GActiveBGMWave.Reset();
		GActiveBGMWorld.Reset();

		FScopeLock Lock(&GBGMQueueMutex);
		GBGMStreamReadSample = 0;
	}
}

void UPhysicAudioSynth::PlaySynthSound(const UObject* WorldContextObject, EPhysicSoundType SoundType, float PitchMultiplier)
{
	if (!WorldContextObject)
	{
		return;
	}

	UWorld* World = WorldContextObject->GetWorld();
	if (!World || World->bIsTearingDown)
	{
		return;
	}

	constexpr int32 SampleRate = 22050;
	float Duration = 0.14f;
	float StartFreq = 260.0f;
	float EndFreq = 80.0f;
	float NoiseMix = 0.25f;
	float Volume = 0.42f;
	bool bDualTone = false;

	switch (SoundType)
	{
	case EPhysicSoundType::Swing:
		Duration = 0.07f;
		StartFreq = 420.0f;
		EndFreq = 160.0f;
		NoiseMix = 0.45f;
		Volume = 0.22f;
		break;

	case EPhysicSoundType::PunchShatter:
		Duration = 0.16f;
		StartFreq = 220.0f;
		EndFreq = 55.0f;
		NoiseMix = 0.65f;
		Volume = 0.48f;
		break;

	case EPhysicSoundType::KickLaunch:
		Duration = 0.20f;
		StartFreq = 160.0f;
		EndFreq = 580.0f;
		NoiseMix = 0.30f;
		Volume = 0.50f;
		bDualTone = true;
		break;

	case EPhysicSoundType::ChainExplosion:
		Duration = 0.18f;
		StartFreq = 320.0f * FMath::Clamp(PitchMultiplier, 0.8f, 2.4f);
		EndFreq = 95.0f * FMath::Clamp(PitchMultiplier, 0.8f, 2.0f);
		NoiseMix = 0.55f;
		Volume = 0.52f;
		bDualTone = true;
		break;

	case EPhysicSoundType::ArmorCrack:
		Duration = 0.15f;
		StartFreq = 520.0f;
		EndFreq = 180.0f;
		NoiseMix = 0.40f;
		Volume = 0.48f;
		bDualTone = true;
		break;

	case EPhysicSoundType::UltimateShockwave:
		Duration = 0.42f;
		StartFreq = 480.0f;
		EndFreq = 48.0f;
		NoiseMix = 0.50f;
		Volume = 0.60f;
		bDualTone = true;
		break;

	case EPhysicSoundType::Jump:
		Duration = 0.11f;
		StartFreq = 240.0f;
		EndFreq = 540.0f;
		NoiseMix = 0.05f;
		Volume = 0.28f;
		break;

	case EPhysicSoundType::Dodge:
		Duration = 0.12f;
		StartFreq = 620.0f;
		EndFreq = 260.0f;
		NoiseMix = 0.35f;
		Volume = 0.32f;
		break;

	case EPhysicSoundType::MismatchStun:
		Duration = 0.22f;
		StartFreq = 150.0f;
		EndFreq = 90.0f;
		NoiseMix = 0.20f;
		Volume = 0.45f;
		break;

	case EPhysicSoundType::PlayerHurt:
		Duration = 0.28f;
		StartFreq = 190.0f;
		EndFreq = 52.0f;
		NoiseMix = 0.60f;
		Volume = 0.55f;
		break;

	case EPhysicSoundType::FeverStart:
		Duration = 0.36f;
		StartFreq = 330.0f;
		EndFreq = 880.0f;
		NoiseMix = 0.12f;
		Volume = 0.52f;
		bDualTone = true;
		break;
	}

	const int32 NumSamples = FMath::Max(64, FMath::RoundToInt(Duration * SampleRate));
	TArray<int16> PCMBuffer;
	PCMBuffer.SetNumUninitialized(NumSamples);

	float Phase = 0.0f;
	float Phase2 = 0.0f;
	uint32 RngState = 0x13579BDFu;

	for (int32 i = 0; i < NumSamples; ++i)
	{
		const float Progress = static_cast<float>(i) / static_cast<float>(NumSamples);
		const float Envelope = FMath::Pow(1.0f - Progress, 1.35f);
		const float CurFreq = FMath::Lerp(StartFreq, EndFreq, Progress);

		Phase += (CurFreq * 2.0f * PI) / static_cast<float>(SampleRate);
		Phase2 += (CurFreq * 1.5f * 2.0f * PI) / static_cast<float>(SampleRate);

		// Square + Sine hybrid wave
		const float Tone1 = (FMath::Sin(Phase) >= 0.0f ? 0.65f : -0.65f) + 0.35f * FMath::Sin(Phase);
		const float Tone2 = bDualTone ? (0.5f * FMath::Sin(Phase2)) : 0.0f;

		// Fast LCG pseudo-random noise
		RngState = RngState * 1664525u + 1013904223u;
		const float Noise = (static_cast<float>(RngState & 0xFFFFu) / 32768.0f) - 1.0f;

		const float Mixed = FMath::Lerp(Tone1 + Tone2, Noise, NoiseMix) * Envelope * Volume;
		const int32 SampleInt = FMath::Clamp(FMath::RoundToInt(Mixed * 32000.0f), -32767, 32767);
		PCMBuffer[i] = static_cast<int16>(SampleInt);
	}

	USoundWaveProcedural* SynthWave = NewObject<USoundWaveProcedural>(GetTransientPackage());
	if (!SynthWave)
	{
		return;
	}

	SynthWave->SetSampleRate(SampleRate);
	SynthWave->NumChannels = 1;
	SynthWave->Duration = Duration;
	SynthWave->SoundGroup = SOUNDGROUP_Effects;
	SynthWave->bLooping = false;
	SynthWave->QueueAudio(reinterpret_cast<const uint8*>(PCMBuffer.GetData()), PCMBuffer.Num() * sizeof(int16));

	UGameplayStatics::PlaySound2D(World, SynthWave);
}

const TArray<int16>& UPhysicAudioSynth::GetOrBuildBGMLoopPCM(int32& OutSampleRate)
{
	OutSampleRate = BGMSampleRate;

	static TArray<int16> CachedBGMPcm;
	if (CachedBGMPcm.Num() > 0)
	{
		return CachedBGMPcm;
	}

	// =========================================================================
	// "Dojo Spirit 1994" — 90년대 레트로 MIDI / FM 음원(SoundBlaster OPL3 / 아케이드) 16마디(30.0초) BGM
	// - 템포: 128 BPM, 16마디(256 스텝, 정확히 30.0초 / 661,500 샘플 심리스 루프)
	// - 음색: 2-Op FM 슬랩 베이스 + FM 브라스/리드 + DX/OPL3 스타카토 코드 + 25% 펄스 아르페지오 + GM 드럼/탐 필
	// - 구성: A(경쾌한 아케이드 오프닝) -> A'(하모니 업) -> B(열혈 브라스 코러스) -> C(아르페지오 브릿지 & 탐탐 필)
	// =========================================================================
	constexpr int32 NumBars = 16;
	constexpr int32 StepsPerBar = 16;
	constexpr int32 TotalSteps = NumBars * StepsPerBar; // 256 steps
	constexpr double StepSec = 60.0 / 128.0 / 4.0;      // 0.1171875s -> 30.0s exact
	constexpr int32 TotalSamples = static_cast<int32>(30.0 * BGMSampleRate); // 661,500 samples

	TArray<float> MixBuffer;
	MixBuffer.Init(0.0f, TotalSamples);

	// 16마디 코드 진행 (GM / 아케이드 액션 스타일)
	struct FBarChord
	{
		int32 BassMidi;
		int32 ChordNotes[3];
		int32 ArpNotes[4];
	};

	const FBarChord Chords[NumBars] = {
		// Section A (Bars 0-3): Dm -> Bb -> C -> Am
		{ 38, { 50, 53, 57 }, { 62, 65, 69, 74 } },
		{ 34, { 46, 50, 53 }, { 58, 62, 65, 70 } },
		{ 36, { 48, 52, 55 }, { 60, 64, 67, 72 } },
		{ 33, { 45, 48, 52 }, { 57, 60, 64, 69 } },

		// Section A' (Bars 4-7): Dm -> F -> Gm -> A7
		{ 38, { 50, 53, 57 }, { 62, 65, 69, 74 } },
		{ 41, { 53, 57, 60 }, { 65, 69, 72, 77 } },
		{ 43, { 55, 58, 62 }, { 67, 70, 74, 79 } },
		{ 33, { 45, 49, 52 }, { 57, 61, 64, 69 } },

		// Section B (Bars 8-11, Heroic Retro Chorus): Bb -> C -> Dm -> F
		{ 34, { 46, 50, 53 }, { 58, 62, 65, 70 } },
		{ 36, { 48, 52, 55 }, { 60, 64, 67, 72 } },
		{ 38, { 50, 53, 57 }, { 62, 65, 69, 74 } },
		{ 41, { 53, 57, 60 }, { 65, 69, 72, 77 } },

		// Section C (Bars 12-15, Arcade Bridge & Tom Turnaround): Gm -> Am -> Bb -> A7
		{ 43, { 55, 58, 62 }, { 67, 70, 74, 79 } },
		{ 33, { 45, 48, 52 }, { 57, 60, 64, 69 } },
		{ 34, { 46, 50, 53 }, { 58, 62, 65, 70 } },
		{ 33, { 45, 49, 52 }, { 57, 61, 64, 69 } }
	};

	// 16마디 레트로 MIDI 리드 멜로디 (경쾌한 스타카토 + 싱코페이션 + 열혈 코러스)
	struct FLeadNote
	{
		int32 Step;
		int32 LenSteps;
		int32 Midi;
		float Vel;
		bool bBrassLayer; // 코러스에서 FM 브라스 레이어 추가
	};

	const FLeadNote LeadNotes[] = {
		// Section A (Bars 0-3): 캐치하고 리드미컬한 90년대 아케이드 메인 리프
		{   0, 2, 62, 0.90f, false }, {   2, 2, 65, 0.85f, false }, {   4, 2, 69, 0.95f, false }, {   6, 2, 67, 0.86f, false },
		{   8, 3, 65, 0.88f, false }, {  11, 2, 62, 0.84f, false }, {  13, 3, 65, 0.86f, false },
		{  16, 2, 62, 0.88f, false }, {  18, 2, 65, 0.86f, false }, {  20, 2, 67, 0.92f, false }, {  22, 2, 69, 0.95f, false },
		{  24, 5, 70, 0.94f, false }, {  30, 2, 69, 0.82f, false },
		{  32, 2, 67, 0.90f, false }, {  34, 2, 69, 0.90f, false }, {  36, 2, 72, 0.98f, false }, {  38, 2, 69, 0.88f, false },
		{  40, 3, 67, 0.88f, false }, {  43, 2, 64, 0.84f, false }, {  45, 3, 67, 0.86f, false },
		{  48, 3, 64, 0.88f, false }, {  51, 3, 67, 0.90f, false }, {  54, 2, 69, 0.92f, false }, {  56, 6, 67, 0.86f, false },

		// Section A' (Bars 4-7): 옥타브 위로 도약하는 MIDI 멜로디
		{  64, 2, 69, 0.94f, false }, {  66, 2, 72, 0.92f, false }, {  68, 2, 74, 1.00f, false }, {  70, 2, 72, 0.90f, false },
		{  72, 3, 69, 0.92f, false }, {  75, 2, 67, 0.86f, false }, {  77, 3, 69, 0.90f, false },
		{  80, 2, 69, 0.92f, false }, {  82, 2, 72, 0.92f, false }, {  84, 2, 76, 0.98f, false }, {  86, 2, 74, 0.94f, false },
		{  88, 5, 72, 0.94f, false }, {  94, 2, 69, 0.84f, false },
		{  96, 2, 70, 0.92f, false }, {  98, 2, 74, 0.96f, false }, { 100, 2, 72, 0.92f, false }, { 102, 2, 70, 0.88f, false },
		{ 104, 3, 69, 0.90f, false }, { 107, 2, 67, 0.86f, false }, { 109, 3, 70, 0.88f, false },
		{ 112, 4, 69, 0.92f, false }, { 116, 2, 73, 0.94f, false }, { 118, 2, 76, 0.96f, false }, { 120, 6, 73, 0.92f, false },

		// Section B (Bars 8-11): 열혈 FM 브라스 + 리드 코러스!
		{ 128, 3, 74, 1.00f, true }, { 131, 3, 72, 0.92f, true }, { 134, 2, 70, 0.92f, true }, { 136, 4, 69, 0.94f, true }, { 140, 4, 65, 0.88f, true },
		{ 144, 3, 72, 0.96f, true }, { 147, 3, 74, 0.96f, true }, { 150, 2, 76, 1.00f, true }, { 152, 6, 74, 0.98f, true }, { 158, 2, 72, 0.86f, true },
		{ 160, 2, 74, 1.00f, true }, { 162, 2, 76, 0.98f, true }, { 164, 2, 77, 1.00f, true }, { 166, 2, 76, 0.94f, true },
		{ 168, 4, 74, 0.96f, true }, { 172, 4, 69, 0.90f, true },
		{ 176, 3, 72, 0.96f, true }, { 179, 3, 69, 0.90f, true }, { 182, 2, 72, 0.94f, true }, { 184, 6, 74, 0.98f, true },

		// Section C (Bars 12-15): 90년대 게임 브릿지 & 루프 복귀 리프
		{ 192, 4, 70, 0.88f, false }, { 196, 2, 69, 0.84f, false }, { 198, 2, 67, 0.86f, false }, { 200, 4, 65, 0.86f, false }, { 204, 4, 67, 0.86f, false },
		{ 208, 4, 69, 0.90f, false }, { 212, 2, 67, 0.84f, false }, { 214, 2, 64, 0.86f, false }, { 216, 6, 67, 0.88f, false },
		{ 224, 2, 65, 0.90f, true  }, { 226, 2, 69, 0.92f, true  }, { 228, 2, 70, 0.94f, true  }, { 230, 2, 72, 0.96f, true  },
		{ 232, 4, 74, 0.98f, true  }, { 236, 4, 72, 0.94f, true  },
		{ 240, 3, 73, 0.96f, true  }, { 243, 3, 76, 0.98f, true  }, { 246, 2, 73, 0.92f, true  }, { 248, 4, 69, 0.92f, true  }
	};

	uint32 NoiseRng = 0x51A7F329u;
	auto NextNoise = [&NoiseRng]() -> float
	{
		NoiseRng = NoiseRng * 1664525u + 1013904223u;
		return (static_cast<float>(NoiseRng & 0xFFFFu) / 32768.0f) - 1.0f;
	};

	// 1) 스텝 기반 레트로 MIDI 드럼(킥/스네어/하이햇/탐 필) + FM 슬랩 베이스 + FM 스타카토 코드 + 25% 펄스 아르페지오
	for (int32 Step = 0; Step < TotalSteps; ++Step)
	{
		const int32 Bar = Step / StepsPerBar;
		const int32 LocalStep = Step % StepsPerBar;
		const int32 StartSample = FMath::RoundToInt(Step * StepSec * BGMSampleRate);
		const bool bIsChorus = (Bar >= 8 && Bar < 12);
		const bool bIsBridge = (Bar >= 12);
		const bool bIsTomFill = (Bar == 15 && LocalStep >= 10);

		// 1a) Retro GM Kick Drum (펀치감 있는 90년대 아케이드 킥)
		const bool bKickHit = (LocalStep == 0 || LocalStep == 6 || LocalStep == 8 || LocalStep == 14)
			|| (bIsChorus && LocalStep == 10);
		if (bKickHit && !bIsTomFill)
		{
			const float KickVel = (LocalStep == 0 || LocalStep == 8) ? 0.34f : 0.24f;
			const int32 KickSamples = FMath::Min(TotalSamples - StartSample, static_cast<int32>(0.135f * BGMSampleRate));
			float KickPhase = 0.0f;
			for (int32 i = 0; i < KickSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float Freq = 44.0f + 125.0f * FMath::Exp(-T * 42.0f);
				KickPhase += (Freq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				const float Click = (T < 0.004f) ? (NextNoise() * 0.25f * (1.0f - T / 0.004f)) : 0.0f;
				const float Env = FMath::Exp(-T * 22.0f);
				MixBuffer[StartSample + i] += (FMath::Sin(KickPhase) * Env + Click) * KickVel;
			}
		}

		// 1b) Retro GM Snare Drum (Beats 2 & 4)
		if ((LocalStep == 4 || LocalStep == 12) && !bIsTomFill)
		{
			const float SnareVel = bIsChorus ? 0.25f : 0.21f;
			const int32 SnareSamples = FMath::Min(TotalSamples - StartSample, static_cast<int32>(0.125f * BGMSampleRate));
			float BodyPhase = 0.0f;
			float PrevN = 0.0f;
			for (int32 i = 0; i < SnareSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float BodyFreq = 185.0f + 65.0f * FMath::Exp(-T * 45.0f);
				BodyPhase += (BodyFreq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				const float Body = FMath::Sin(BodyPhase) * FMath::Exp(-T * 30.0f) * 0.45f;
				const float N = NextNoise();
				const float CrispNoise = (N - PrevN * 0.30f) * FMath::Exp(-T * 22.0f) * 0.55f;
				PrevN = N;
				MixBuffer[StartSample + i] += (Body + CrispNoise) * SnareVel;
			}
		}

		// 1c) Classic 90s MIDI Tom-Tom Turnaround Fill (Bar 15 steps 10..15)
		if (bIsTomFill && (LocalStep == 10 || LocalStep == 12 || LocalStep == 13 || LocalStep == 14 || LocalStep == 15))
		{
			const float TomBaseFreq = (LocalStep == 10) ? 240.0f : ((LocalStep <= 13) ? 175.0f : 120.0f);
			const int32 TomSamples = FMath::Min(TotalSamples - StartSample, static_cast<int32>(0.14f * BGMSampleRate));
			float TomPhase = 0.0f;
			for (int32 i = 0; i < TomSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float Freq = TomBaseFreq * (0.68f + 0.52f * FMath::Exp(-T * 26.0f));
				TomPhase += (Freq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				const float Env = FMath::Exp(-T * 18.0f);
				MixBuffer[StartSample + i] += FMath::Sin(TomPhase) * Env * 0.27f;
			}
		}

		// 1d) Crisp Retro Closed / Open Hi-Hat
		const bool bHatHit = ((LocalStep % 2) == 0) || (bIsChorus && (LocalStep % 4 == 3));
		if (bHatHit && !bIsTomFill)
		{
			const bool bOpenHat = (LocalStep == 14);
			const float HatVel = bOpenHat ? 0.075f : ((LocalStep % 4 == 2) ? 0.060f : 0.035f);
			const float HatDecay = bOpenHat ? 32.0f : 125.0f;
			const int32 HatSamples = FMath::Min(TotalSamples - StartSample, static_cast<int32>((bOpenHat ? 0.085f : 0.028f) * BGMSampleRate));
			float PrevN = 0.0f;
			for (int32 i = 0; i < HatSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float N = NextNoise();
				const float HP = N - PrevN;
				PrevN = N;
				MixBuffer[StartSample + i] += HP * FMath::Exp(-T * HatDecay) * HatVel;
			}
		}

		// 1e) 90s FM Slap / Synth Bass (GM #37/#39 특유의 탄력 있는 FM 슬랩 어택!)
		const bool bBassHit = (LocalStep % 2 == 0) || (LocalStep == 15);
		if (bBassHit)
		{
			const bool bOctaveUp = (LocalStep == 2 || LocalStep == 6 || LocalStep == 10 || LocalStep == 14 || LocalStep == 15);
			const int32 BassMidi = Chords[Bar].BassMidi + (bOctaveUp ? 12 : 0);
			const float BassFreq = MidiToFreq(BassMidi);
			const float BassVel = (LocalStep % 4 == 0) ? 0.26f : 0.19f;
			const float NoteDur = (LocalStep == 15) ? static_cast<float>(StepSec * 0.85) : static_cast<float>(StepSec * 1.45);
			const int32 BassSamples = FMath::Min(TotalSamples - StartSample, FMath::RoundToInt(NoteDur * BGMSampleRate));

			float CPhase = 0.0f;
			float MPhase = 0.0f;
			for (int32 i = 0; i < BassSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				CPhase += (BassFreq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				MPhase += (BassFreq * 2.0f * 2.0f * PI) / static_cast<float>(BGMSampleRate); // Ratio 2:1
				const float Attack = FMath::Clamp(T / 0.004f, 0.0f, 1.0f);
				const float Release = FMath::Clamp((NoteDur - T) / 0.018f, 0.0f, 1.0f);
				const float SlapIndex = 0.65f + 2.45f * FMath::Exp(-T * 26.0f);
				const float FM = SynthFM2Op(CPhase, MPhase, SlapIndex);
				MixBuffer[StartSample + i] += FM * Attack * Release * BassVel;
			}
		}

		// 1f) FM Electric Piano / Brass Staccato Chords (싱코페이션 리듬 코드 스탭!)
		const bool bChordStab = (LocalStep == 0 || LocalStep == 3 || LocalStep == 6 || LocalStep == 10 || LocalStep == 12);
		if (bChordStab && !bIsTomFill)
		{
			const float ChordDur = (LocalStep == 0 || LocalStep == 12) ? static_cast<float>(StepSec * 2.4) : static_cast<float>(StepSec * 1.4);
			const int32 ChordSamples = FMath::Min(TotalSamples - StartSample, FMath::RoundToInt(ChordDur * BGMSampleRate));
			const float ChordVel = bIsChorus ? 0.115f : 0.095f;

			float CPhases[3] = { 0.0f, 0.0f, 0.0f };
			float MPhases[3] = { 0.0f, 0.0f, 0.0f };
			float Freqs[3];
			for (int32 n = 0; n < 3; ++n)
			{
				Freqs[n] = MidiToFreq(Chords[Bar].ChordNotes[n]);
			}

			for (int32 i = 0; i < ChordSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float Attack = FMath::Clamp(T / 0.006f, 0.0f, 1.0f);
				const float Release = FMath::Clamp((ChordDur - T) / 0.035f, 0.0f, 1.0f);
				const float TineIdx = 0.35f + 1.55f * FMath::Exp(-T * 14.0f); // DX7 / OPL3 벨 타인 감쇠

				float Sum = 0.0f;
				for (int32 n = 0; n < 3; ++n)
				{
					CPhases[n] += (Freqs[n] * 2.0f * PI) / static_cast<float>(BGMSampleRate);
					MPhases[n] += (Freqs[n] * 3.0f * 2.0f * PI) / static_cast<float>(BGMSampleRate);
					Sum += SynthFM2Op(CPhases[n], MPhases[n], TineIdx);
				}
				MixBuffer[StartSample + i] += (Sum * 0.33f) * Attack * Release * ChordVel;
			}
		}

		// 1g) 16-bit Retro 25% Pulse Arpeggio (빠르게 굴러가는 레트로 칩튠 아르페지오)
		if ((Bar >= 2 || bIsBridge) && !bIsTomFill)
		{
			const int32 ArpIdx = (LocalStep + Bar) % 4;
			const float ArpFreq = MidiToFreq(Chords[Bar].ArpNotes[ArpIdx]);
			const float ArpVel = bIsBridge ? 0.068f : (bIsChorus ? 0.055f : 0.042f);
			const float ArpDur = static_cast<float>(StepSec * 0.82);
			const int32 ArpSamples = FMath::Min(TotalSamples - StartSample, FMath::RoundToInt(ArpDur * BGMSampleRate));

			float ArpPhase = 0.0f;
			for (int32 i = 0; i < ArpSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				ArpPhase += (ArpFreq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				const float Env = FMath::Exp(-T * 16.0f);
				const float Wave = 0.65f * RetroPulse(ArpPhase, 0.25f) + 0.35f * SoftTriangle(ArpPhase);
				MixBuffer[StartSample + i] += Wave * Env * ArpVel;
			}
		}
	}

	// 2) 레트로 MIDI FM 리드 & 코러스 FM 브라스 멜로디 (90년대 아케이드 사운드트랙 핵심 멜로디)
	for (const FLeadNote& Note : LeadNotes)
	{
		const int32 StartSample = FMath::RoundToInt(Note.Step * StepSec * BGMSampleRate);
		const float NoteDur = static_cast<float>(Note.LenSteps * StepSec * 0.90);
		const int32 NoteSamples = FMath::Min(TotalSamples - StartSample, FMath::RoundToInt(NoteDur * BGMSampleRate));
		const float BaseFreq = MidiToFreq(Note.Midi);

		float LeadCPhase = 0.0f;
		float LeadMPhase = 0.0f;
		float PulsePhase = 0.0f;
		for (int32 i = 0; i < NoteSamples; ++i)
		{
			const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
			// 클래식 MIDI 비브라토 (6 Hz)
			const float VibAmt = FMath::Clamp((T - 0.06f) / 0.12f, 0.0f, 1.0f) * 0.0055f;
			const float CurFreq = BaseFreq * (1.0f + VibAmt * FMath::Sin(2.0f * PI * 6.0f * T));

			LeadCPhase += (CurFreq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
			LeadMPhase += (CurFreq * 2.0f * 2.0f * PI) / static_cast<float>(BGMSampleRate);
			PulsePhase += (CurFreq * 2.0f * PI) / static_cast<float>(BGMSampleRate);

			const float Attack = FMath::Clamp(T / 0.010f, 0.0f, 1.0f);
			const float Release = FMath::Clamp((NoteDur - T) / 0.030f, 0.0f, 1.0f);
			const float ModIdx = Note.bBrassLayer
				? (1.10f + 1.45f * FMath::Exp(-T * 10.0f)) // 열혈 FM 브라스 어택
				: (0.75f + 0.95f * FMath::Exp(-T * 14.0f)); // 선명한 GM 스퀘어/FM 리드

			const float FMLead = SynthFM2Op(LeadCPhase, LeadMPhase, ModIdx);
			const float PulseBlend = 0.72f * FMLead + 0.28f * RetroPulse(PulsePhase, 0.35f);
			MixBuffer[StartSample + i] += PulseBlend * Attack * Release * Note.Vel * (Note.bBrassLayer ? 0.21f : 0.18f);
		}
	}

	// 3) 레트로 16-bit DAC 마스터링: 선명한 SoundBlaster 톤(~6.2kHz 로우패스) + 소프트 리미터 + 심리스 제로크로싱
	CachedBGMPcm.SetNumUninitialized(TotalSamples);
	float LPState = 0.0f;
	constexpr float LPAlpha = 0.78f; // 레트로 MIDI / FM 칩셋의 선명한 고음 질감을 살리면서 치찰음만 억제
	constexpr int32 EdgeFadeSamples = 64;

	for (int32 i = 0; i < TotalSamples; ++i)
	{
		LPState += LPAlpha * (MixBuffer[i] - LPState);
		float Sample = static_cast<float>(std::tanh(static_cast<double>(LPState) * 1.15)) * 0.72f;

		if (i < EdgeFadeSamples)
		{
			Sample *= static_cast<float>(i) / static_cast<float>(EdgeFadeSamples);
		}
		else if (i >= TotalSamples - EdgeFadeSamples)
		{
			Sample *= static_cast<float>(TotalSamples - 1 - i) / static_cast<float>(EdgeFadeSamples);
		}

		const int32 SampleInt = FMath::Clamp(FMath::RoundToInt(Sample * 32000.0f), -32767, 32767);
		CachedBGMPcm[i] = static_cast<int16>(SampleInt);
	}

	return CachedBGMPcm;
}

void UPhysicAudioSynth::StopBGM()
{
	ResetBGMHandles();
}

void UPhysicAudioSynth::TickBGM(UWorld* World, bool bBGMEnabled, bool bFeverActive, bool bDuckVolume)
{
	if (!World || World->bIsTearingDown || !bBGMEnabled)
	{
		if (GActiveBGMComp.IsValid() || GActiveBGMWave.IsValid())
		{
			ResetBGMHandles();
		}
		return;
	}

	if (GActiveBGMWorld.Get() != World)
	{
		ResetBGMHandles();
	}

	int32 SampleRate = BGMSampleRate;
	const TArray<int16>& LoopPCM = GetOrBuildBGMLoopPCM(SampleRate);
	if (LoopPCM.Num() <= 0)
	{
		return;
	}

	UAudioComponent* AudioComp = GActiveBGMComp.Get();
	USoundWaveProcedural* BGMWave = GActiveBGMWave.Get();

	if (!AudioComp || !IsValid(AudioComp) || !BGMWave || !IsValid(BGMWave))
	{
		ResetBGMHandles();

		BGMWave = NewObject<USoundWaveProcedural>(GetTransientPackage());
		if (!BGMWave)
		{
			return;
		}
		BGMWave->SetSampleRate(SampleRate);
		BGMWave->NumChannels = 1;
		BGMWave->Duration = INDEFINITELY_LOOPING_DURATION;
		BGMWave->SoundGroup = SOUNDGROUP_Music;
		BGMWave->VirtualizationMode = EVirtualizationMode::PlayWhenSilent;
		BGMWave->bLooping = false;
		BGMWave->bProcedural = true;

		// 오디오 스레드 언더플로우 콜백 바인딩: 프레임 드랍/일시정지 중에도 절대 끊기지 않고 즉시 순환 공급
		BGMWave->OnSoundWaveProceduralUnderflow.BindLambda([](USoundWaveProcedural* InWave, int32 SamplesNeeded)
		{
			const int32 NeededBytes = FMath::Max(
				SamplesNeeded * static_cast<int32>(sizeof(int16)),
				BGMSampleRate * 2 * static_cast<int32>(sizeof(int16)));
			PumpBGMAudio(InWave, NeededBytes);
		});

		AudioComp = UGameplayStatics::CreateSound2D(World, BGMWave, 0.25f, 1.0f, 0.0f, nullptr, false, false);
		if (!AudioComp)
		{
			return;
		}
		AudioComp->bAutoDestroy = false;
		AudioComp->bIsUISound = true;  // 일시정지 중에도 부드럽게 감쇠된 배경음 유지
		AudioComp->bAlwaysPlay = true; // 볼륨 덕킹/가상화 시에도 절대 정지하지 않음

		// TStrongObjectPtr로 60초 주기 GC에 의한 컴포넌트·사운드웨이브 강제 수거 원천 차단
		GActiveBGMWorld = World;
		GActiveBGMComp.Reset(AudioComp);
		GActiveBGMWave.Reset(BGMWave);
		GBGMCurrentVolume = bDuckVolume ? 0.10f : 0.25f;
		GBGMCurrentPitch = bFeverActive ? 1.045f : 1.0f;

		// 월드 종료/맵 전환 시 강한 참조 자동 해제
		GBGMWorldTearDownHandle = FWorldDelegates::OnWorldBeginTearDown.AddLambda([](UWorld* TearingDownWorld)
		{
			if (TearingDownWorld == GActiveBGMWorld.Get())
			{
				ResetBGMHandles();
			}
		});

		// 재생 시작 전 6.0초 분량 선행 버퍼링
		PumpBGMAudio(BGMWave, SampleRate * 6 * static_cast<int32>(sizeof(int16)));
		AudioComp->Play(0.0f);
	}

	// 매 틱 최소 4.0초 이상 버퍼 상시 유지 (심리스 무한 루프)
	PumpBGMAudio(BGMWave, SampleRate * 4 * static_cast<int32>(sizeof(int16)));

	if (AudioComp->GetPlayState() != EAudioComponentPlayState::Playing)
	{
		AudioComp->Play(0.0f);
	}

	// 피버 타임(약간의 피치/에너지 상승) & 일시정지/게임오버(부드러운 볼륨 덕킹) 동적 보간
	const float TargetVolume = bDuckVolume ? 0.10f : (bFeverActive ? 0.29f : 0.25f);
	const float TargetPitch = bDuckVolume ? 0.98f : (bFeverActive ? 1.045f : 1.0f);
	GBGMCurrentVolume = FMath::Lerp(GBGMCurrentVolume, TargetVolume, 0.12f);
	GBGMCurrentPitch = FMath::Lerp(GBGMCurrentPitch, TargetPitch, 0.10f);

	AudioComp->SetVolumeMultiplier(GBGMCurrentVolume);
	AudioComp->SetPitchMultiplier(GBGMCurrentPitch);
}

