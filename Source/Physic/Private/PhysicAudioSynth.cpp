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

	// 에일리어싱 없는 부드러운 8-bit 레트로 펄스파 (5차 배음 푸리에 합성 — 정통 NES/패미컴 음색이면서 귀가 편안함)
	float SmoothRetroSquare(float Phase)
	{
		return 0.64f * FMath::Sin(Phase)
			+ 0.21f * FMath::Sin(Phase * 3.0f)
			+ 0.11f * FMath::Sin(Phase * 5.0f)
			+ 0.05f * FMath::Sin(Phase * 7.0f);
	}

	// 에일리어싱 없는 25% 펄스파 (레트로 게임 특유의 통통 튀는 하모니 음색)
	float SmoothRetroPulse25(float Phase)
	{
		return 0.52f * FMath::Sin(Phase)
			+ 0.36f * FMath::Sin(Phase * 2.0f)
			+ 0.17f * FMath::Sin(Phase * 3.0f)
			+ 0.07f * FMath::Sin(Phase * 5.0f);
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
	// "Retro Dash 8-Bit" — 144 BPM, 16마디(26.67초 / 588,000 샘플) 정통 레트로 8-bit 아케이드 BGM
	// - FM/MIDI의 복잡한 배음을 완전히 빼고, 정통 NES/패미컴 4채널(스퀘어 리드 + 25% 펄스 하모니 + 삼각파 베이스 + 레트로 드럼)로 구성
	// - 대역제한 푸리에 펄스파(SmoothRetroSquare/Pulse25)를 사용해 8-bit 특유의 통통 튀는 레트로 감성과 장시간 청취 편안함을 동시 확보
	// - 화성: 누구에게나 친숙하고 신나는 A Minor / C Major 레트로 액션 진행 (Am -> F -> C -> G / Chorus F -> G -> C -> Am)
	// =========================================================================
	constexpr int32 NumBars = 16;
	constexpr int32 StepsPerBar = 16;
	constexpr int32 TotalSteps = NumBars * StepsPerBar; // 256 steps
	constexpr double StepSec = 60.0 / 144.0 / 4.0;      // 0.10416667s -> 256 steps = 26.666667s exact
	constexpr int32 TotalSamples = 588000;              // 26.6666667 * 22050 = 588,000 samples exact

	TArray<float> MixBuffer;
	MixBuffer.Init(0.0f, TotalSamples);

	// 16마디 클래식 레트로 게임 코드 진행 (Am - F - C - G 기반, 단순하고 중독성 강함)
	struct FRetroBar
	{
		int32 BassMidi;
		int32 HarmonyNotes[3];
	};

	const FRetroBar Bars[NumBars] = {
		// Section A (Bars 0-3): Am -> F -> C -> G
		{ 45, { 57, 60, 64 } },
		{ 41, { 53, 57, 60 } },
		{ 48, { 60, 64, 67 } },
		{ 43, { 55, 59, 62 } },

		// Section A' (Bars 4-7): Am -> F -> G -> G
		{ 45, { 57, 60, 64 } },
		{ 41, { 53, 57, 60 } },
		{ 43, { 55, 59, 62 } },
		{ 43, { 55, 59, 62 } },

		// Section B (Bars 8-11, Upbeat Retro Chorus): F -> G -> C -> Am
		{ 41, { 53, 57, 60 } },
		{ 43, { 55, 59, 62 } },
		{ 48, { 60, 64, 67 } },
		{ 45, { 57, 60, 64 } },

		// Section C (Bars 12-15, Catchy Turnaround): F -> G -> Am -> G (자연스럽게 1마디 Am으로 복귀)
		{ 41, { 53, 57, 60 } },
		{ 43, { 55, 59, 62 } },
		{ 45, { 57, 60, 64 } },
		{ 43, { 55, 59, 62 } }
	};

	// 한 번만 들어도 흥얼거릴 수 있는 단순·경쾌한 8-bit 레트로 메인 멜로디
	struct FRetroNote
	{
		int32 Step;
		int32 LenSteps;
		int32 Midi;
		float Vel;
	};

	const FRetroNote Melody[] = {
		// Section A (Bars 0-3): 경쾌하게 통통 튀는 레트로 메인 테마
		{   0, 2, 69, 0.90f }, {   2, 2, 72, 0.88f }, {   4, 4, 76, 0.96f }, {   8, 2, 74, 0.86f }, {  10, 2, 72, 0.86f }, {  12, 4, 69, 0.88f },
		{  16, 2, 69, 0.88f }, {  18, 2, 72, 0.88f }, {  20, 4, 74, 0.92f }, {  24, 6, 72, 0.90f }, {  30, 2, 69, 0.80f },
		{  32, 2, 72, 0.90f }, {  34, 2, 76, 0.92f }, {  36, 4, 79, 0.98f }, {  40, 2, 76, 0.88f }, {  42, 2, 74, 0.86f }, {  44, 4, 72, 0.88f },
		{  48, 4, 74, 0.92f }, {  52, 4, 71, 0.86f }, {  56, 6, 74, 0.90f },

		// Section A' (Bars 4-7): 신나게 한 번 더 받고 코러스로 점프!
		{  64, 2, 69, 0.90f }, {  66, 2, 72, 0.90f }, {  68, 4, 76, 0.96f }, {  72, 2, 79, 0.96f }, {  74, 2, 76, 0.88f }, {  76, 4, 72, 0.88f },
		{  80, 2, 69, 0.88f }, {  82, 2, 72, 0.90f }, {  84, 4, 74, 0.94f }, {  88, 6, 72, 0.90f }, {  94, 2, 71, 0.82f },
		{  96, 4, 71, 0.88f }, { 100, 4, 74, 0.92f }, { 104, 4, 76, 0.94f }, { 108, 4, 74, 0.90f },
		{ 112, 8, 79, 0.96f }, { 120, 4, 76, 0.88f }, { 124, 4, 74, 0.88f },

		// Section B (Bars 8-11, Upbeat Chorus): 밝고 시원하게 뻗는 레트로 후렴
		{ 128, 4, 77, 0.96f }, { 132, 2, 76, 0.88f }, { 134, 2, 74, 0.88f }, { 136, 4, 72, 0.92f }, { 140, 4, 69, 0.86f },
		{ 144, 4, 74, 0.94f }, { 148, 2, 76, 0.92f }, { 150, 2, 77, 0.96f }, { 152, 8, 79, 1.00f },
		{ 160, 4, 81, 0.98f }, { 164, 2, 79, 0.92f }, { 166, 2, 76, 0.90f }, { 168, 4, 72, 0.92f }, { 172, 4, 76, 0.92f },
		{ 176, 8, 76, 0.94f }, { 184, 4, 74, 0.88f }, { 188, 4, 72, 0.88f },

		// Section C (Bars 12-15, Bouncy Turnaround): 경쾌하게 감아올려 1마디로 완벽 루프
		{ 192, 4, 69, 0.90f }, { 196, 4, 72, 0.92f }, { 200, 4, 74, 0.94f }, { 204, 4, 72, 0.88f },
		{ 208, 4, 71, 0.90f }, { 212, 4, 74, 0.94f }, { 216, 6, 79, 0.96f }, { 222, 2, 76, 0.86f },
		{ 224, 4, 76, 0.94f }, { 228, 4, 72, 0.90f }, { 232, 4, 69, 0.90f }, { 236, 4, 72, 0.90f },
		{ 240, 6, 74, 0.94f }, { 246, 2, 72, 0.86f }, { 248, 4, 71, 0.88f }, { 252, 4, 67, 0.84f }
	};

	uint32 NoiseRng = 0x51A7F329u;
	auto NextNoise = [&NoiseRng]() -> float
	{
		NoiseRng = NoiseRng * 1664525u + 1013904223u;
		return (static_cast<float>(NoiseRng & 0xFFFFu) / 32768.0f) - 1.0f;
	};

	// 채널 2(25% 펄스 오프비트 하모니) + 채널 3(NES 삼각파 베이스) + 채널 4(레트로 드럼)
	for (int32 Step = 0; Step < TotalSteps; ++Step)
	{
		const int32 Bar = Step / StepsPerBar;
		const int32 LocalStep = Step % StepsPerBar;
		const int32 StartSample = FMath::RoundToInt(Step * StepSec * BGMSampleRate);
		const bool bIsChorus = (Bar >= 8 && Bar < 12);
		const bool bIsEndFill = (Bar == 15 && LocalStep >= 12);

		// Channel 4a: 8-bit Triangle Pitch-Drop Kick (1박, 2.5박, 3박)
		const bool bKick = (LocalStep == 0 || LocalStep == 6 || LocalStep == 8);
		if (bKick && !bIsEndFill)
		{
			const float Vel = (LocalStep == 0 || LocalStep == 8) ? 0.30f : 0.22f;
			const int32 KickSamples = FMath::Min(TotalSamples - StartSample, static_cast<int32>(0.10f * BGMSampleRate));
			float Phase = 0.0f;
			for (int32 i = 0; i < KickSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float Freq = 52.0f + 110.0f * FMath::Exp(-T * 46.0f);
				Phase += (Freq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				MixBuffer[StartSample + i] += SoftTriangle(Phase) * FMath::Exp(-T * 26.0f) * Vel;
			}
		}

		// Channel 4b: Crisp 8-bit Retro Noise Snare (2박, 4박 + 마지막 마디 간단한 3타 필)
		const bool bSnare = (!bIsEndFill && (LocalStep == 4 || LocalStep == 12))
			|| (bIsEndFill && (LocalStep == 12 || LocalStep == 14 || LocalStep == 15));
		if (bSnare)
		{
			const float Vel = bIsEndFill ? 0.17f : (bIsChorus ? 0.20f : 0.17f);
			const int32 SnareSamples = FMath::Min(TotalSamples - StartSample, static_cast<int32>(0.085f * BGMSampleRate));
			float BodyPhase = 0.0f;
			// 레트로 8-bit 계단형 노이즈(4샘플 홀드)로 정통 게임기 스네어 질감 재현
			float HeldNoise = 0.0f;
			for (int32 i = 0; i < SnareSamples; ++i)
			{
				if ((i & 3) == 0)
				{
					HeldNoise = NextNoise();
				}
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				BodyPhase += (205.0f * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				const float Body = FMath::Sin(BodyPhase) * FMath::Exp(-T * 36.0f) * 0.45f;
				const float Noise = HeldNoise * FMath::Exp(-T * 30.0f) * 0.55f;
				MixBuffer[StartSample + i] += (Body + Noise) * Vel;
			}
		}

		// Channel 4c: Tiny Retro Hi-Hat Tick (8분음표 경쾌한 틱)
		if ((LocalStep % 2) == 0 && !bIsEndFill)
		{
			const float Vel = (LocalStep % 4 == 2) ? 0.042f : 0.022f;
			const int32 HatSamples = FMath::Min(TotalSamples - StartSample, static_cast<int32>(0.018f * BGMSampleRate));
			float PrevN = 0.0f;
			for (int32 i = 0; i < HatSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float N = NextNoise();
				const float HP = N - PrevN;
				PrevN = N;
				MixBuffer[StartSample + i] += HP * FMath::Exp(-T * 150.0f) * Vel;
			}
		}

		// Channel 3: NES Pure Triangle Bass (통통 튀는 8분음표 옥타브 레트로 베이스!)
		if ((LocalStep % 2) == 0)
		{
			const bool bOctaveUp = (LocalStep == 2 || LocalStep == 6 || LocalStep == 10 || LocalStep == 14);
			const int32 BassMidi = Bars[Bar].BassMidi + (bOctaveUp ? 12 : 0);
			const float BassFreq = MidiToFreq(BassMidi);
			const float BassVel = bOctaveUp ? 0.21f : 0.28f;
			const float NoteDur = static_cast<float>(StepSec * 1.55);
			const int32 BassSamples = FMath::Min(TotalSamples - StartSample, FMath::RoundToInt(NoteDur * BGMSampleRate));

			float Phase = 0.0f;
			for (int32 i = 0; i < BassSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				Phase += (BassFreq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				const float Attack = FMath::Clamp(T / 0.005f, 0.0f, 1.0f);
				const float Release = FMath::Clamp((NoteDur - T) / 0.020f, 0.0f, 1.0f);
				MixBuffer[StartSample + i] += SoftTriangle(Phase) * Attack * Release * BassVel;
			}
		}

		// Channel 2: 25% Pulse Offbeat Pluck Harmony (뒷박 2, 6, 10, 14에 가볍게 튕겨주는 경쾌한 레트로 반주)
		if ((LocalStep % 4) == 2 && !bIsEndFill)
		{
			const float PluckDur = static_cast<float>(StepSec * 1.35);
			const int32 PluckSamples = FMath::Min(TotalSamples - StartSample, FMath::RoundToInt(PluckDur * BGMSampleRate));
			const float PluckVel = bIsChorus ? 0.090f : 0.070f;

			float Phases[3] = { 0.0f, 0.0f, 0.0f };
			float Freqs[3];
			for (int32 n = 0; n < 3; ++n)
			{
				Freqs[n] = MidiToFreq(Bars[Bar].HarmonyNotes[n]);
			}

			for (int32 i = 0; i < PluckSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float Attack = FMath::Clamp(T / 0.005f, 0.0f, 1.0f);
				const float Decay = FMath::Exp(-T * 11.0f);
				float Sum = 0.0f;
				for (int32 n = 0; n < 3; ++n)
				{
					Phases[n] += (Freqs[n] * 2.0f * PI) / static_cast<float>(BGMSampleRate);
					Sum += SmoothRetroPulse25(Phases[n]);
				}
				MixBuffer[StartSample + i] += (Sum * 0.33f) * Attack * Decay * PluckVel;
			}
		}
	}

	// Channel 1: Smooth 8-Bit Square Main Melody + 은은한 1스텝 레트로 에코 (단순·명쾌·중독성 최고!)
	for (const FRetroNote& Note : Melody)
	{
		const int32 StartSample = FMath::RoundToInt(Note.Step * StepSec * BGMSampleRate);
		const float NoteDur = static_cast<float>(Note.LenSteps * StepSec * 0.88);
		const int32 NoteSamples = FMath::Min(TotalSamples - StartSample, FMath::RoundToInt(NoteDur * BGMSampleRate));
		const float BaseFreq = MidiToFreq(Note.Midi);

		// 메인 리드
		float Phase = 0.0f;
		for (int32 i = 0; i < NoteSamples; ++i)
		{
			const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
			const float Vib = FMath::Clamp((T - 0.10f) / 0.14f, 0.0f, 1.0f) * 0.0038f;
			const float Freq = BaseFreq * (1.0f + Vib * FMath::Sin(2.0f * PI * 5.5f * T));
			Phase += (Freq * 2.0f * PI) / static_cast<float>(BGMSampleRate);

			const float Attack = FMath::Clamp(T / 0.008f, 0.0f, 1.0f);
			const float Release = FMath::Clamp((NoteDur - T) / 0.032f, 0.0f, 1.0f);
			const float Sustain = 0.72f + 0.28f * FMath::Exp(-T * 6.0f);

			MixBuffer[StartSample + i] += SmoothRetroSquare(Phase) * Attack * Release * Sustain * Note.Vel * 0.21f;
		}

		// 8-bit 게임기 특유의 은은한 딜레이 에코 (2스텝 뒤, 볼륨 25%로 25% 펄스파 재생 -> 공간감 확보)
		const int32 EchoStart = StartSample + FMath::RoundToInt(2.0 * StepSec * BGMSampleRate);
		const int32 EchoSamples = FMath::Min(TotalSamples - EchoStart, NoteSamples);
		if (EchoSamples > 0)
		{
			float EchoPhase = 0.0f;
			for (int32 i = 0; i < EchoSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				EchoPhase += (BaseFreq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				const float Attack = FMath::Clamp(T / 0.008f, 0.0f, 1.0f);
				const float Release = FMath::Clamp((NoteDur - T) / 0.032f, 0.0f, 1.0f);
				MixBuffer[EchoStart + i] += SmoothRetroPulse25(EchoPhase) * Attack * Release * Note.Vel * 0.052f;
			}
		}
	}

	// 마스터링: 깔끔한 레트로 톤(~4.5kHz 로우패스) + 소프트 리미터 + 심리스 제로크로싱
	CachedBGMPcm.SetNumUninitialized(TotalSamples);
	float LPState = 0.0f;
	constexpr float LPAlpha = 0.62f;
	constexpr int32 EdgeFadeSamples = 64;

	for (int32 i = 0; i < TotalSamples; ++i)
	{
		LPState += LPAlpha * (MixBuffer[i] - LPState);
		float Sample = static_cast<float>(std::tanh(static_cast<double>(LPState) * 1.12)) * 0.74f;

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

