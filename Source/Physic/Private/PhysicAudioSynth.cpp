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
	TStrongObjectPtr<UPhysicLoopingBGMWave> GActiveBGMWave;
	FDelegateHandle GBGMWorldTearDownHandle;
	float GBGMCurrentVolume = 0.24f;
	float GBGMCurrentPitch = 1.0f;

	float MidiToFreq(int32 MidiNote)
	{
		return 440.0f * FMath::Pow(2.0f, (static_cast<float>(MidiNote) - 69.0f) / 12.0f);
	}

	// 2-Operator FM 합성 (90년대 캡콤 CPS / YM2151 아케이드 브라스·리드·베이스 질감)
	float SynthArcadeFM(float CarrierPhase, float ModPhase, float ModIndex)
	{
		return FMath::Sin(CarrierPhase + ModIndex * FMath::Sin(ModPhase));
	}

	// 부드러운 삼각파 (-1 ~ +1)
	float SoftTriangle(float Phase)
	{
		const float Norm = FMath::Fmod(Phase / (2.0f * PI), 1.0f);
		const float Wrapped = (Norm < 0.0f) ? (Norm + 1.0f) : Norm;
		return (Wrapped < 0.5f) ? (4.0f * Wrapped - 1.0f) : (3.0f - 4.0f * Wrapped);
	}

	void ResetBGMHandles()
	{
		if (GBGMWorldTearDownHandle.IsValid())
		{
			FWorldDelegates::OnWorldBeginTearDown.Remove(GBGMWorldTearDownHandle);
			GBGMWorldTearDownHandle.Reset();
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
	}
}

UPhysicLoopingBGMWave::UPhysicLoopingBGMWave(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bProcedural = true;
	bCanProcessAsync = true;
	bLooping = true;
	Duration = INDEFINITELY_LOOPING_DURATION;
	NumChannels = 1;
	SoundGroup = SOUNDGROUP_Music;
	VirtualizationMode = EVirtualizationMode::PlayWhenSilent;
	Priority = 100.0f; // 효과음 다중 재생 시 BGM 보이스가 밀려 중단되지 않도록 최상위 우선순위 부여
	SetSampleRate(BGMSampleRate);
}

int32 UPhysicLoopingBGMWave::OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples)
{
	int32 LocalSampleRate = BGMSampleRate;
	const TArray<int16>& LoopPCM = UPhysicAudioSynth::GetOrBuildBGMLoopPCM(LocalSampleRate);
	const int32 LoopSampleCount = LoopPCM.Num();

	OutAudio.Reset();
	if (NumSamples <= 0 || LoopSampleCount <= 0)
	{
		return 0;
	}

	OutAudio.SetNumUninitialized(NumSamples * static_cast<int32>(sizeof(int16)));
	int16* Dest = reinterpret_cast<int16*>(OutAudio.GetData());

	int32 Remaining = NumSamples;
	int32 WriteOffset = 0;
	while (Remaining > 0)
	{
		const int32 AvailableToEnd = LoopSampleCount - ReadSampleCursor;
		const int32 CopyCount = FMath::Min(Remaining, AvailableToEnd);
		FMemory::Memcpy(Dest + WriteOffset, LoopPCM.GetData() + ReadSampleCursor, CopyCount * static_cast<int32>(sizeof(int16)));

		ReadSampleCursor += CopyCount;
		if (ReadSampleCursor >= LoopSampleCount)
		{
			ReadSampleCursor = 0;
		}
		WriteOffset += CopyCount;
		Remaining -= CopyCount;
	}

	return NumSamples;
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
	// "Street Fighter Dojo" — 144 BPM, 16마디(26.67초 / 588,000 샘플) 클래식 격투 아케이드 BGM
	// - 영감: 90년대 스트리트 파이터(Ryu/Guile/Ken) 스타일의 경쾌하고 영웅적인 4악기 편성
	// - 편성: 군더더기 없는 4트랙(히로익 FM 브라스·리드 + 8분음표 드라이빙 베이스 + 리듬 파워 코드 스탭 + 아케이드 록 드럼)
	// - 구성: A(시그니처 격투 훅) -> A'(상승 응답) -> B(열혈 영웅 코러스) -> C(긴장 브릿지 & 턴어라운드 필)
	// =========================================================================
	constexpr int32 NumBars = 16;
	constexpr int32 StepsPerBar = 16;
	constexpr int32 TotalSteps = NumBars * StepsPerBar; // 256 steps
	constexpr double StepSec = 60.0 / 144.0 / 4.0;      // 0.10416667s -> 256 steps = 26.666667s exact
	constexpr int32 TotalSamples = 588000;              // 26.6666667 * 22050 = 588,000 samples exact

	TArray<float> MixBuffer;
	MixBuffer.Init(0.0f, TotalSamples);

	// 16마디 클래식 캡콤 히로익 파이터 코드 진행 (D Minor / Aeolian)
	struct FFighterBar
	{
		int32 BassMidi;
		int32 StabChord[3];
	};

	const FFighterBar Bars[NumBars] = {
		// Section A (Bars 0-3): Dm -> Bb -> C -> Dm (시그니처 격투 테마)
		{ 38, { 50, 53, 57 } },
		{ 34, { 46, 50, 53 } },
		{ 36, { 48, 52, 55 } },
		{ 38, { 50, 53, 57 } },

		// Section A' (Bars 4-7): Dm -> Bb -> C -> A7 (코러스로 치솟는 응답구)
		{ 38, { 50, 53, 57 } },
		{ 34, { 46, 50, 53 } },
		{ 36, { 48, 52, 55 } },
		{ 33, { 45, 49, 52 } },

		// Section B (Bars 8-11, Heroic Chorus): Bb -> C -> Dm -> F (웅장하고 시원한 코러스)
		{ 34, { 46, 50, 53 } },
		{ 36, { 48, 52, 55 } },
		{ 38, { 50, 53, 57 } },
		{ 41, { 53, 57, 60 } },

		// Section C (Bars 12-15, Bridge & Turnaround): Gm -> Am -> Bb -> A7
		{ 43, { 55, 58, 62 } },
		{ 33, { 45, 48, 52 } },
		{ 34, { 46, 50, 53 } },
		{ 33, { 45, 49, 52 } }
	};

	// 기억에 박히는 단순·강렬한 스트리트 파이터 스타일 메인 멜로디 (호흡감 있는 싱코페이션 + 롱톤 강조)
	struct FFighterNote
	{
		int32 Step;
		int32 LenSteps;
		int32 Midi;
		float Vel;
		bool bHeroicOctave; // 코러스에서 옥타브 레이어 보강
	};

	const FFighterNote Melody[] = {
		// Section A (Bars 0-3): 단단하고 기억에 남는 격투가 시그니처 훅
		{   0, 3, 62, 0.92f, false }, {   3, 3, 65, 0.90f, false }, {   6, 4, 69, 0.98f, false }, {  10, 2, 67, 0.86f, false }, {  12, 4, 65, 0.88f, false },
		{  16, 3, 62, 0.90f, false }, {  19, 3, 65, 0.88f, false }, {  22, 6, 70, 0.96f, false }, {  28, 4, 69, 0.88f, false },
		{  32, 3, 67, 0.92f, false }, {  35, 3, 69, 0.94f, false }, {  38, 4, 72, 1.00f, false }, {  42, 2, 70, 0.88f, false }, {  44, 4, 69, 0.90f, false },
		{  48, 8, 62, 0.92f, false }, {  56, 4, 65, 0.84f, false }, {  60, 4, 67, 0.88f, false },

		// Section A' (Bars 4-7): 한 단계 위로 도약하며 에너지 고조
		{  64, 3, 69, 0.96f, false }, {  67, 3, 72, 0.94f, false }, {  70, 4, 74, 1.00f, false }, {  74, 2, 72, 0.90f, false }, {  76, 4, 69, 0.92f, false },
		{  80, 3, 70, 0.94f, false }, {  83, 3, 74, 0.96f, false }, {  86, 6, 72, 0.96f, false }, {  92, 4, 70, 0.88f, false },
		{  96, 3, 67, 0.92f, false }, {  99, 3, 72, 0.96f, false }, { 102, 6, 76, 1.00f, false }, { 108, 4, 74, 0.92f, false },
		{ 112, 8, 73, 0.96f, false }, { 120, 4, 76, 0.96f, false }, { 124, 4, 73, 0.90f, false },

		// Section B (Bars 8-11, Heroic Chorus): 가일/류 테마 감성의 시원한 영웅 코러스
		{ 128, 6, 74, 1.00f, true }, { 134, 2, 72, 0.90f, true }, { 136, 4, 70, 0.94f, true }, { 140, 4, 69, 0.92f, true },
		{ 144, 6, 72, 0.98f, true }, { 150, 2, 74, 0.94f, true }, { 152, 8, 76, 1.00f, true },
		{ 160, 4, 77, 1.00f, true }, { 164, 2, 76, 0.92f, true }, { 166, 4, 74, 0.98f, true }, { 170, 2, 72, 0.90f, true }, { 172, 4, 69, 0.92f, true },
		{ 176, 6, 72, 0.96f, true }, { 182, 2, 74, 0.94f, true }, { 184, 8, 76, 0.98f, true },

		// Section C (Bars 12-15, Bridge & Turnaround): 긴장감 있게 감아올려 1마디로 완벽 복귀
		{ 192, 4, 74, 0.94f, false }, { 196, 4, 70, 0.90f, false }, { 200, 6, 67, 0.90f, false }, { 206, 2, 69, 0.86f, false },
		{ 208, 4, 72, 0.94f, false }, { 212, 4, 69, 0.90f, false }, { 216, 6, 64, 0.88f, false }, { 222, 2, 67, 0.86f, false },
		{ 224, 3, 69, 0.94f, true  }, { 227, 3, 70, 0.94f, true  }, { 230, 4, 72, 0.98f, true  }, { 234, 2, 74, 0.96f, true  }, { 236, 4, 76, 0.98f, true  },
		{ 240, 8, 73, 0.96f, true  }, { 248, 4, 69, 0.90f, false }
	};

	uint32 NoiseRng = 0x51A7F329u;
	auto NextNoise = [&NoiseRng]() -> float
	{
		NoiseRng = NoiseRng * 1664525u + 1013904223u;
		return (static_cast<float>(NoiseRng & 0xFFFFu) / 32768.0f) - 1.0f;
	};

	// 1) 스텝 기반 3개 리듬 섹션: 아케이드 록 드럼 + 8분음표 드라이빙 베이스 + 절제된 브라스/파워코드 스탭
	for (int32 Step = 0; Step < TotalSteps; ++Step)
	{
		const int32 Bar = Step / StepsPerBar;
		const int32 LocalStep = Step % StepsPerBar;
		const int32 StartSample = FMath::RoundToInt(Step * StepSec * BGMSampleRate);
		const bool bIsChorus = (Bar >= 8 && Bar < 12);
		const bool bIsFill = (Bar == 15 && LocalStep >= 12);

		// 1a) Arcade Rock Kick (1박, 2.5박, 3박 — 스트리트 파이터 특유의 힘찬 추진력!)
		const bool bKickHit = (LocalStep == 0 || LocalStep == 6 || LocalStep == 8 || (bIsChorus && LocalStep == 14));
		if (bKickHit && !bIsFill)
		{
			const float KickVel = (LocalStep == 0 || LocalStep == 8) ? 0.34f : 0.25f;
			const int32 KickSamples = FMath::Min(TotalSamples - StartSample, static_cast<int32>(0.125f * BGMSampleRate));
			float KickPhase = 0.0f;
			for (int32 i = 0; i < KickSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float Freq = 46.0f + 115.0f * FMath::Exp(-T * 40.0f);
				KickPhase += (Freq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				const float Env = FMath::Exp(-T * 23.0f);
				MixBuffer[StartSample + i] += FMath::Sin(KickPhase) * Env * KickVel;
			}
		}

		// 1b) Snappy Arcade Snare (2박, 4박 + 16마디 끝 4연타 턴어라운드 필)
		const bool bSnareHit = (!bIsFill && (LocalStep == 4 || LocalStep == 12))
			|| (bIsFill && (LocalStep == 12 || LocalStep == 14 || LocalStep == 15));
		if (bSnareHit)
		{
			const float SnareVel = bIsFill ? (0.19f + 0.03f * (LocalStep - 12)) : (bIsChorus ? 0.24f : 0.21f);
			const int32 SnareSamples = FMath::Min(TotalSamples - StartSample, static_cast<int32>(0.115f * BGMSampleRate));
			float BodyPhase = 0.0f;
			float PrevN = 0.0f;
			for (int32 i = 0; i < SnareSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float BodyFreq = 190.0f + 55.0f * FMath::Exp(-T * 42.0f);
				BodyPhase += (BodyFreq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				const float Body = FMath::Sin(BodyPhase) * FMath::Exp(-T * 30.0f) * 0.50f;
				const float N = NextNoise();
				const float Snap = (N - PrevN * 0.35f) * FMath::Exp(-T * 24.0f) * 0.50f;
				PrevN = N;
				MixBuffer[StartSample + i] += (Body + Snap) * SnareVel;
			}
		}

		// 1c) Clean 8th-Note Hi-Hat (깔끔하고 일정한 8분음표 그루브 — 과한 치찰음 없이 경쾌하게)
		if ((LocalStep % 2) == 0 && !bIsFill)
		{
			const bool bOffBeat = (LocalStep % 4) == 2;
			const float HatVel = bOffBeat ? 0.048f : 0.026f;
			const int32 HatSamples = FMath::Min(TotalSamples - StartSample, static_cast<int32>(0.024f * BGMSampleRate));
			float PrevN = 0.0f;
			for (int32 i = 0; i < HatSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float N = NextNoise();
				const float HP = N - PrevN;
				PrevN = N;
				MixBuffer[StartSample + i] += HP * FMath::Exp(-T * 130.0f) * HatVel;
			}
		}

		// 1d) Driving 8th-Note Arcade Bass (스트리트 파이터 특유의 질주하는 8분음표 베이스!)
		if ((LocalStep % 2) == 0)
		{
			const bool bOctaveLift = (LocalStep == 6 || LocalStep == 14);
			const int32 BassMidi = Bars[Bar].BassMidi + (bOctaveLift ? 12 : 0);
			const float BassFreq = MidiToFreq(BassMidi);
			const float BassVel = (LocalStep % 4 == 0) ? 0.25f : 0.19f;
			const float NoteDur = static_cast<float>(StepSec * 1.65);
			const int32 BassSamples = FMath::Min(TotalSamples - StartSample, FMath::RoundToInt(NoteDur * BGMSampleRate));

			float CPhase = 0.0f;
			float MPhase = 0.0f;
			for (int32 i = 0; i < BassSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				CPhase += (BassFreq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				MPhase += (BassFreq * 2.0f * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				const float Attack = FMath::Clamp(T / 0.006f, 0.0f, 1.0f);
				const float Release = FMath::Clamp((NoteDur - T) / 0.022f, 0.0f, 1.0f);
				const float PunchIdx = 0.45f + 1.35f * FMath::Exp(-T * 22.0f);
				const float Wave = 0.65f * SynthArcadeFM(CPhase, MPhase, PunchIdx) + 0.35f * SoftTriangle(CPhase);
				MixBuffer[StartSample + i] += Wave * Attack * Release * BassVel;
			}
		}

		// 1e) Syncopated Arcade Brass / Power-Chord Stabs (딱 핵심 박자 0, 6, 12에만 쳐서 깔끔한 공간감 유지)
		const bool bStabHit = (LocalStep == 0 || LocalStep == 6 || LocalStep == 12);
		if (bStabHit && !bIsFill)
		{
			const float StabDur = (LocalStep == 0) ? static_cast<float>(StepSec * 3.0) : static_cast<float>(StepSec * 1.8);
			const int32 StabSamples = FMath::Min(TotalSamples - StartSample, FMath::RoundToInt(StabDur * BGMSampleRate));
			const float StabVel = bIsChorus ? 0.115f : 0.092f;

			float CPhases[3] = { 0.0f, 0.0f, 0.0f };
			float MPhases[3] = { 0.0f, 0.0f, 0.0f };
			float Freqs[3];
			for (int32 n = 0; n < 3; ++n)
			{
				Freqs[n] = MidiToFreq(Bars[Bar].StabChord[n]);
			}

			for (int32 i = 0; i < StabSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float Attack = FMath::Clamp(T / 0.010f, 0.0f, 1.0f);
				const float Release = FMath::Clamp((StabDur - T) / 0.045f, 0.0f, 1.0f);
				const float BrassIdx = 0.55f + 0.95f * FMath::Exp(-T * 12.0f);

				float Sum = 0.0f;
				for (int32 n = 0; n < 3; ++n)
				{
					CPhases[n] += (Freqs[n] * 2.0f * PI) / static_cast<float>(BGMSampleRate);
					MPhases[n] += (Freqs[n] * 2.0f * 2.0f * PI) / static_cast<float>(BGMSampleRate);
					Sum += SynthArcadeFM(CPhases[n], MPhases[n], BrassIdx);
				}
				MixBuffer[StartSample + i] += (Sum * 0.33f) * Attack * Release * StabVel;
			}
		}
	}

	// 2) 히로익 아케이드 브라스/신스 리드 멜로디 (선명하고 호소력 있는 스트리트 파이터 스타일 리드!)
	for (const FFighterNote& Note : Melody)
	{
		const int32 StartSample = FMath::RoundToInt(Note.Step * StepSec * BGMSampleRate);
		const float NoteDur = static_cast<float>(Note.LenSteps * StepSec * 0.93);
		const int32 NoteSamples = FMath::Min(TotalSamples - StartSample, FMath::RoundToInt(NoteDur * BGMSampleRate));
		const float BaseFreq = MidiToFreq(Note.Midi);

		float CPhase = 0.0f;
		float MPhase = 0.0f;
		float SubPhase = 0.0f;
		for (int32 i = 0; i < NoteSamples; ++i)
		{
			const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
			const float Vib = FMath::Clamp((T - 0.07f) / 0.12f, 0.0f, 1.0f) * 0.0048f;
			const float CurFreq = BaseFreq * (1.0f + Vib * FMath::Sin(2.0f * PI * 5.8f * T));

			CPhase += (CurFreq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
			MPhase += (CurFreq * 2.0f * 2.0f * PI) / static_cast<float>(BGMSampleRate);
			SubPhase += (CurFreq * 0.5f * 2.0f * PI) / static_cast<float>(BGMSampleRate);

			const float Attack = FMath::Clamp(T / 0.012f, 0.0f, 1.0f);
			const float Release = FMath::Clamp((NoteDur - T) / 0.038f, 0.0f, 1.0f);
			const float ModIdx = Note.bHeroicOctave
				? (0.95f + 1.15f * FMath::Exp(-T * 11.0f))
				: (0.70f + 0.85f * FMath::Exp(-T * 13.0f));

			float Lead = 0.72f * SynthArcadeFM(CPhase, MPhase, ModIdx) + 0.28f * SoftTriangle(CPhase);
			if (Note.bHeroicOctave)
			{
				Lead = 0.80f * Lead + 0.20f * FMath::Sin(SubPhase); // 코러스 두툼한 히로익 두께감
			}

			MixBuffer[StartSample + i] += Lead * Attack * Release * Note.Vel * 0.225f;
		}
	}

	// 3) 밸런스 아케이드 마스터링: 선명하지만 자극 없는 ~4.8kHz 로우패스 + 소프트 리미터 + 심리스 제로크로싱
	CachedBGMPcm.SetNumUninitialized(TotalSamples);
	float LPState = 0.0f;
	constexpr float LPAlpha = 0.65f;
	constexpr int32 EdgeFadeSamples = 64;

	for (int32 i = 0; i < TotalSamples; ++i)
	{
		LPState += LPAlpha * (MixBuffer[i] - LPState);
		float Sample = static_cast<float>(std::tanh(static_cast<double>(LPState) * 1.14)) * 0.74f;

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
	UPhysicLoopingBGMWave* BGMWave = GActiveBGMWave.Get();

	if (!AudioComp || !IsValid(AudioComp) || !BGMWave || !IsValid(BGMWave))
	{
		ResetBGMHandles();

		BGMWave = NewObject<UPhysicLoopingBGMWave>(GetTransientPackage());
		if (!BGMWave)
		{
			return;
		}

		AudioComp = UGameplayStatics::CreateSound2D(World, BGMWave, 0.24f, 1.0f, 0.0f, nullptr, false, false);
		if (!AudioComp)
		{
			return;
		}
		AudioComp->bAutoDestroy = false;
		AudioComp->bIsUISound = true;
		AudioComp->bAlwaysPlay = true;
		AudioComp->bAllowSpatialization = false;

		GActiveBGMWorld = World;
		GActiveBGMComp.Reset(AudioComp);
		GActiveBGMWave.Reset(BGMWave);
		GBGMCurrentVolume = bDuckVolume ? 0.10f : 0.24f;
		GBGMCurrentPitch = bFeverActive ? 1.045f : 1.0f;

		GBGMWorldTearDownHandle = FWorldDelegates::OnWorldBeginTearDown.AddLambda([](UWorld* TearingDownWorld)
		{
			if (TearingDownWorld == GActiveBGMWorld.Get())
			{
				ResetBGMHandles();
			}
		});

		AudioComp->Play(0.0f);
	}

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

