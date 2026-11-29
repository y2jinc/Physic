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
	// "Dojo Spirit" — 128 BPM, 16마디(정확히 30.0초) 심리스 아케이드 챌린지 BGM
	// - 조성: D Minor / Dorian (도전의식을 고취하는 영웅적 무도 아케이드 톤)
	// - 구성: A(집중 그루브) -> A'(하모니 상승) -> B(영웅적 코러스) -> C(아르페지오 브릿지 & 턴어라운드)
	// - 반복 청취 시 귀가 피로하지 않도록 따뜻한 삼각파/사인파/로즈 패드 + 마스터 로우패스 + 소프트 리미터 적용
	// =========================================================================
	constexpr int32 NumBars = 16;
	constexpr int32 StepsPerBar = 16;
	constexpr int32 TotalSteps = NumBars * StepsPerBar; // 256 steps
	constexpr double StepSec = 60.0 / 128.0 / 4.0;      // 0.1171875s -> 256 * 0.1171875 = 30.0s exact
	constexpr int32 TotalSamples = static_cast<int32>(30.0 * BGMSampleRate); // 661,500 samples

	TArray<float> MixBuffer;
	MixBuffer.Init(0.0f, TotalSamples);

	// 16마디 코드 진행 (각 마디 4음: Root, 3rd/4th, 5th, 7th/6th MIDI)
	struct FBarChord
	{
		int32 BassMidi;
		int32 PadNotes[4];
		int32 ArpNotes[4];
	};

	const FBarChord Chords[NumBars] = {
		// Section A (Bars 0-3): Dm7 -> Bbmaj7 -> C6 -> Am7
		{ 38, { 50, 53, 57, 60 }, { 62, 65, 69, 72 } },
		{ 34, { 46, 50, 53, 57 }, { 58, 62, 65, 69 } },
		{ 36, { 48, 52, 55, 57 }, { 60, 64, 67, 69 } },
		{ 33, { 45, 48, 52, 55 }, { 57, 60, 64, 67 } },

		// Section A' (Bars 4-7): Dm7 -> Fmaj7 -> Gm7 -> A7sus4
		{ 38, { 50, 53, 57, 60 }, { 62, 65, 69, 74 } },
		{ 41, { 53, 57, 60, 64 }, { 65, 69, 72, 76 } },
		{ 43, { 55, 58, 62, 65 }, { 67, 70, 74, 77 } },
		{ 33, { 45, 50, 52, 55 }, { 57, 62, 64, 69 } },

		// Section B (Bars 8-11, Heroic Chorus): Bbmaj7 -> C -> Dm7 -> Fmaj7
		{ 34, { 46, 50, 53, 57 }, { 58, 62, 65, 69 } },
		{ 36, { 48, 52, 55, 60 }, { 60, 64, 67, 72 } },
		{ 38, { 50, 53, 57, 60 }, { 62, 65, 69, 72 } },
		{ 41, { 53, 57, 60, 64 }, { 65, 69, 72, 76 } },

		// Section C (Bars 12-15, Spirit Bridge & Turnaround): Gm7 -> Am7 -> Bbmaj7 -> A7sus4
		{ 43, { 55, 58, 62, 65 }, { 67, 70, 74, 77 } },
		{ 33, { 45, 48, 52, 55 }, { 57, 60, 64, 67 } },
		{ 34, { 46, 50, 53, 57 }, { 58, 62, 65, 69 } },
		{ 33, { 45, 50, 52, 55 }, { 57, 61, 64, 69 } }
	};

	// 16마디 리드 멜로디 (스텝 인덱스 0..255, 길이(스텝 수), MIDI 음정)
	struct FLeadNote
	{
		int32 Step;
		int32 LenSteps;
		int32 Midi;
		float Vel;
	};

	const FLeadNote LeadNotes[] = {
		// Section A (Bars 0-3): 단단하고 리드미컬한 도장 테마
		{   0, 3, 62, 0.85f }, {   3, 3, 65, 0.80f }, {   6, 2, 69, 0.90f }, {   8, 4, 67, 0.82f }, {  12, 4, 65, 0.78f },
		{  16, 3, 62, 0.85f }, {  19, 3, 65, 0.82f }, {  22, 2, 67, 0.88f }, {  24, 6, 69, 0.90f }, {  30, 2, 67, 0.72f },
		{  32, 3, 67, 0.85f }, {  35, 3, 69, 0.88f }, {  38, 2, 72, 0.94f }, {  40, 4, 69, 0.84f }, {  44, 4, 67, 0.78f },
		{  48, 4, 64, 0.80f }, {  52, 2, 67, 0.76f }, {  54, 2, 69, 0.84f }, {  56, 6, 67, 0.78f },

		// Section A' (Bars 4-7): 옥타브 위로 도약하며 도전의식 고취
		{  64, 3, 69, 0.90f }, {  67, 3, 72, 0.88f }, {  70, 2, 74, 0.96f }, {  72, 4, 72, 0.86f }, {  76, 4, 69, 0.82f },
		{  80, 3, 69, 0.88f }, {  83, 3, 72, 0.86f }, {  86, 2, 76, 0.95f }, {  88, 6, 74, 0.90f }, {  94, 2, 72, 0.76f },
		{  96, 3, 70, 0.86f }, {  99, 3, 74, 0.90f }, { 102, 2, 72, 0.88f }, { 104, 4, 70, 0.84f }, { 108, 4, 69, 0.82f },
		{ 112, 4, 69, 0.86f }, { 116, 4, 67, 0.82f }, { 120, 6, 69, 0.88f },

		// Section B (Bars 8-11): 영웅적 상승 코러스
		{ 128, 4, 74, 0.96f }, { 132, 2, 72, 0.86f }, { 134, 2, 70, 0.84f }, { 136, 4, 69, 0.90f }, { 140, 4, 65, 0.82f },
		{ 144, 4, 72, 0.94f }, { 148, 2, 74, 0.92f }, { 150, 2, 76, 0.98f }, { 152, 6, 74, 0.94f }, { 158, 2, 72, 0.80f },
		{ 160, 3, 74, 0.96f }, { 163, 3, 76, 0.94f }, { 166, 2, 77, 1.00f }, { 168, 4, 76, 0.90f }, { 172, 4, 74, 0.88f },
		{ 176, 4, 72, 0.92f }, { 180, 2, 69, 0.84f }, { 182, 2, 72, 0.88f }, { 184, 6, 74, 0.92f },

		// Section C (Bars 12-15): 숨 고르기 브릿지 & 루프 복귀 빌드업
		{ 192, 6, 70, 0.80f }, { 198, 2, 69, 0.76f }, { 200, 4, 67, 0.78f }, { 204, 4, 65, 0.74f },
		{ 208, 6, 69, 0.82f }, { 214, 2, 67, 0.76f }, { 216, 6, 64, 0.78f },
		{ 224, 3, 65, 0.84f }, { 227, 3, 69, 0.86f }, { 230, 2, 70, 0.90f }, { 232, 4, 72, 0.92f }, { 236, 4, 74, 0.94f },
		{ 240, 4, 72, 0.88f }, { 244, 4, 69, 0.86f }, { 248, 4, 67, 0.84f }, { 252, 3, 64, 0.80f }
	};

	uint32 NoiseRng = 0x51A7F329u;
	auto NextNoise = [&NoiseRng]() -> float
	{
		NoiseRng = NoiseRng * 1664525u + 1013904223u;
		return (static_cast<float>(NoiseRng & 0xFFFFu) / 32768.0f) - 1.0f;
	};

	// 1) 따뜻한 로즈 스타일 일렉트릭 피아노 패드 (마디 단위)
	for (int32 Bar = 0; Bar < NumBars; ++Bar)
	{
		const int32 BarStart = FMath::RoundToInt(Bar * StepsPerBar * StepSec * BGMSampleRate);
		const int32 BarEnd = FMath::Min(TotalSamples, FMath::RoundToInt((Bar + 1) * StepsPerBar * StepSec * BGMSampleRate));
		const int32 BarLen = BarEnd - BarStart;
		const float SectionPadGain = (Bar >= 8 && Bar < 12) ? 0.145f : ((Bar >= 12) ? 0.130f : 0.115f);

		float Phases[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		float Freqs[4];
		for (int32 n = 0; n < 4; ++n)
		{
			Freqs[n] = MidiToFreq(Chords[Bar].PadNotes[n]);
		}

		for (int32 i = 0; i < BarLen; ++i)
		{
			const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
			const float BarDur = static_cast<float>(BarLen) / static_cast<float>(BGMSampleRate);
			const float Attack = FMath::Clamp(T / 0.035f, 0.0f, 1.0f);
			const float Release = FMath::Clamp((BarDur - T) / 0.11f, 0.0f, 1.0f);
			const float Decay = 0.55f + 0.45f * FMath::Exp(-T * 1.65f);
			const float Env = Attack * Release * Decay;

			float ChordSample = 0.0f;
			for (int32 n = 0; n < 4; ++n)
			{
				Phases[n] += (Freqs[n] * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				// 기본 사인파 + 은은한 2배음 벨(초반 감쇠)
				const float Bell = 0.20f * FMath::Exp(-T * 5.5f) * FMath::Sin(Phases[n] * 2.0f);
				ChordSample += (FMath::Sin(Phases[n]) + Bell);
			}
			MixBuffer[BarStart + i] += (ChordSample * 0.25f) * Env * SectionPadGain;
		}
	}

	// 2) 스텝 기반 드럼(킥/스네어/소프트 하이햇) + 드라이빙 베이스 + 반짝이는 아르페지오
	for (int32 Step = 0; Step < TotalSteps; ++Step)
	{
		const int32 Bar = Step / StepsPerBar;
		const int32 LocalStep = Step % StepsPerBar;
		const int32 StartSample = FMath::RoundToInt(Step * StepSec * BGMSampleRate);
		const bool bIsBridge = (Bar >= 12);
		const bool bIsChorus = (Bar >= 8 && Bar < 12);
		const bool bIsTurnaroundFill = (Bar == 15 && LocalStep >= 12);

		// 2a) Kick Drum (Four-on-the-floor + syncopated martial push)
		const bool bKickHit = (LocalStep == 0 || LocalStep == 6 || LocalStep == 8 || LocalStep == 14)
			|| (bIsChorus && LocalStep == 4);
		if (bKickHit && !bIsTurnaroundFill)
		{
			const float KickVel = (LocalStep == 0 || LocalStep == 8) ? 0.34f : 0.23f;
			const int32 KickSamples = FMath::Min(TotalSamples - StartSample, static_cast<int32>(0.155f * BGMSampleRate));
			float KickPhase = 0.0f;
			for (int32 i = 0; i < KickSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float Freq = 46.0f + 98.0f * FMath::Exp(-T * 34.0f);
				KickPhase += (Freq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				const float Env = FMath::Exp(-T * 19.0f);
				MixBuffer[StartSample + i] += FMath::Sin(KickPhase) * Env * KickVel;
			}
		}

		// 2b) Snare Drum (Beats 2 & 4 + Bar 15 turnaround fill)
		const bool bSnareHit = (LocalStep == 4 || LocalStep == 12) || (bIsTurnaroundFill && (LocalStep == 13 || LocalStep == 14 || LocalStep == 15));
		if (bSnareHit)
		{
			const float SnareVel = bIsTurnaroundFill ? (0.14f + 0.04f * (LocalStep - 12)) : 0.21f;
			const int32 SnareSamples = FMath::Min(TotalSamples - StartSample, static_cast<int32>(0.13f * BGMSampleRate));
			float BodyPhase = 0.0f;
			float PrevNoise = 0.0f;
			for (int32 i = 0; i < SnareSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				BodyPhase += (192.0f * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				const float Body = FMath::Sin(BodyPhase) * FMath::Exp(-T * 32.0f) * 0.55f;
				const float RawN = NextNoise();
				const float ShapedN = (RawN - PrevNoise * 0.45f) * FMath::Exp(-T * 24.0f) * 0.45f;
				PrevNoise = RawN;
				MixBuffer[StartSample + i] += (Body + ShapedN) * SnareVel;
			}
		}

		// 2c) Soft Hi-Hat (귀에 거슬리지 않게 매우 절제된 레벨)
		const bool bHatHit = bIsChorus ? true : ((LocalStep % 2) == 0);
		if (bHatHit)
		{
			const bool bOffBeat = (LocalStep % 4) == 2;
			const float HatVel = bOffBeat ? 0.055f : 0.028f;
			const int32 HatSamples = FMath::Min(TotalSamples - StartSample, static_cast<int32>(0.032f * BGMSampleRate));
			float PrevN = 0.0f;
			for (int32 i = 0; i < HatSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float N = NextNoise();
				const float HP = N - PrevN;
				PrevN = N;
				MixBuffer[StartSample + i] += HP * FMath::Exp(-T * 115.0f) * HatVel;
			}
		}

		// 2d) Driving Synth Bass (옥타브 펌핑 리듬)
		const bool bBassHit = (LocalStep % 2 == 0) || (LocalStep == 15);
		if (bBassHit)
		{
			const bool bOctaveUp = (LocalStep == 2 || LocalStep == 6 || LocalStep == 10 || LocalStep == 14 || LocalStep == 15);
			const int32 BassMidi = Chords[Bar].BassMidi + (bOctaveUp ? 12 : 0);
			const float BassFreq = MidiToFreq(BassMidi);
			const float BassVel = (LocalStep % 4 == 0) ? 0.25f : 0.17f;
			const float NoteDur = (LocalStep == 15) ? static_cast<float>(StepSec * 0.85) : static_cast<float>(StepSec * 1.65);
			const int32 BassSamples = FMath::Min(TotalSamples - StartSample, FMath::RoundToInt(NoteDur * BGMSampleRate));

			float BassPhase = 0.0f;
			for (int32 i = 0; i < BassSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				BassPhase += (BassFreq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				const float Attack = FMath::Clamp(T / 0.008f, 0.0f, 1.0f);
				const float Release = FMath::Clamp((NoteDur - T) / 0.022f, 0.0f, 1.0f);
				const float Pluck = 0.55f + 0.45f * FMath::Exp(-T * 11.0f);
				const float Wave = 0.68f * SoftTriangle(BassPhase) + 0.32f * FMath::Sin(BassPhase);
				MixBuffer[StartSample + i] += Wave * Attack * Release * Pluck * BassVel;
			}
		}

		// 2e) Sparkle Pentatonic Arpeggio (A', B, C 구간에서 배경에 생동감 부여)
		if (Bar >= 4 && ((LocalStep % 2) == 0 || bIsBridge))
		{
			const int32 ArpIdx = (LocalStep + Bar) % 4;
			const float ArpFreq = MidiToFreq(Chords[Bar].ArpNotes[ArpIdx]);
			const float ArpVel = bIsBridge ? 0.095f : 0.068f;
			const float ArpDur = static_cast<float>(StepSec * 1.4);
			const int32 ArpSamples = FMath::Min(TotalSamples - StartSample, FMath::RoundToInt(ArpDur * BGMSampleRate));
			float ArpPhase = 0.0f;
			for (int32 i = 0; i < ArpSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				ArpPhase += (ArpFreq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				const float Attack = FMath::Clamp(T / 0.006f, 0.0f, 1.0f);
				const float Decay = FMath::Exp(-T * 10.5f);
				const float Tone = 0.80f * FMath::Sin(ArpPhase) + 0.20f * SoftTriangle(ArpPhase * 2.0f);
				MixBuffer[StartSample + i] += Tone * Attack * Decay * ArpVel;
			}
		}
	}

	// 3) 영웅적 멜로디 리드 (부드러운 삼각파+사인파+비브라토로 귀 피로 없이 중독성 확보)
	for (const FLeadNote& Note : LeadNotes)
	{
		const int32 StartSample = FMath::RoundToInt(Note.Step * StepSec * BGMSampleRate);
		const float NoteDur = static_cast<float>(Note.LenSteps * StepSec * 0.94);
		const int32 NoteSamples = FMath::Min(TotalSamples - StartSample, FMath::RoundToInt(NoteDur * BGMSampleRate));
		const float BaseFreq = MidiToFreq(Note.Midi);

		float LeadPhase = 0.0f;
		for (int32 i = 0; i < NoteSamples; ++i)
		{
			const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
			const float VibratoAmt = FMath::Clamp((T - 0.08f) / 0.14f, 0.0f, 1.0f) * 0.0045f;
			const float CurFreq = BaseFreq * (1.0f + VibratoAmt * FMath::Sin(2.0f * PI * 5.5f * T));
			LeadPhase += (CurFreq * 2.0f * PI) / static_cast<float>(BGMSampleRate);

			const float Attack = FMath::Clamp(T / 0.016f, 0.0f, 1.0f);
			const float Release = FMath::Clamp((NoteDur - T) / 0.045f, 0.0f, 1.0f);
			const float Sustain = 0.72f + 0.28f * FMath::Exp(-T * 4.5f);

			const float Wave = 0.56f * SoftTriangle(LeadPhase)
				+ 0.34f * FMath::Sin(LeadPhase)
				+ 0.10f * FMath::Sin(LeadPhase * 2.0f);

			MixBuffer[StartSample + i] += Wave * Attack * Release * Sustain * Note.Vel * 0.22f;
		}
	}

	// 4) 마스터 컨디셔닝: 1-Pole 로우패스 스무딩 + 심리스 루프 경계 마이크로 페이드 + 소프트 리미터(tanh)
	CachedBGMPcm.SetNumUninitialized(TotalSamples);
	float LPState = 0.0f;
	constexpr float LPAlpha = 0.54f; // ~3.5kHz 따뜻한 롤오프
	constexpr int32 EdgeFadeSamples = 64;

	for (int32 i = 0; i < TotalSamples; ++i)
	{
		LPState += LPAlpha * (MixBuffer[i] - LPState);
		float Sample = static_cast<float>(std::tanh(static_cast<double>(LPState) * 1.18)) * 0.74f;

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

