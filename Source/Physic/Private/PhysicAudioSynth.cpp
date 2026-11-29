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
	// "Simple Dojo Breeze" — 심플하고 편안해 오래 들어도 질리지 않는 16마디(30.0초) 레트로 미디 BGM
	// - 템포: 128 BPM, 16마디(정확히 30.0초 / 661,500 샘플 심리스 루프)
	// - 편성: 과도한 레이어를 모두 덜어내고 딱 3악기(부드러운 레트로 멜로디 + 따뜻한 베이스 + 은은한 코드 패드) + 절제된 펄스 비트
	// - 특징: 여백이 살아 있는 단순하고 기억에 남는 펜타토닉 멜로디 + 부드러운 2.6kHz 로우패스 스무딩으로 장시간 청취 피로 0
	// =========================================================================
	constexpr int32 NumBars = 16;
	constexpr int32 StepsPerBar = 16;
	constexpr double StepSec = 60.0 / 128.0 / 4.0;      // 0.1171875s -> 256 steps = 30.0s exact
	constexpr int32 TotalSamples = static_cast<int32>(30.0 * BGMSampleRate); // 661,500 samples

	TArray<float> MixBuffer;
	MixBuffer.Init(0.0f, TotalSamples);

	// 16마디 편안하고 밝은 C Major / A Minor 순환 코드 진행 (누구에게나 익숙하고 듣기 편한 클래식 게임 화성)
	struct FSimpleBar
	{
		int32 BassMidi;
		int32 Triad[3];
	};

	const FSimpleBar Bars[NumBars] = {
		// Section A (Bars 0-3): Fmaj7 -> G6 -> Em7 -> Am7
		{ 41, { 53, 57, 60 } },
		{ 43, { 55, 59, 62 } },
		{ 40, { 52, 55, 59 } },
		{ 45, { 57, 60, 64 } },

		// Section A' (Bars 4-7): Dm7 -> G7 -> Cmaj7 -> Cmaj7
		{ 38, { 50, 53, 57 } },
		{ 43, { 55, 59, 62 } },
		{ 36, { 52, 55, 60 } },
		{ 36, { 52, 55, 60 } },

		// Section B (Bars 8-11): Fmaj7 -> G6 -> Am7 -> Em7
		{ 41, { 53, 57, 60 } },
		{ 43, { 55, 59, 62 } },
		{ 45, { 57, 60, 64 } },
		{ 40, { 52, 55, 59 } },

		// Section C (Bars 12-15): Dm7 -> Em7 -> Fmaj7 -> G6 (자연스럽게 1마디 Fmaj7으로 연결)
		{ 38, { 50, 53, 57 } },
		{ 40, { 52, 55, 59 } },
		{ 41, { 53, 57, 60 } },
		{ 43, { 55, 59, 62 } }
	};

	// 여백이 충분하고 단순·명쾌한 레트로 MIDI 멜로디 (4분/2분음표 중심)
	struct FSimpleNote
	{
		int32 Step;
		int32 LenSteps;
		int32 Midi;
		float Vel;
	};

	const FSimpleNote Melody[] = {
		// Section A (Bars 0-3)
		{   0, 4, 69, 0.85f }, {   4, 4, 72, 0.90f }, {   8, 6, 76, 0.92f },
		{  16, 4, 74, 0.86f }, {  20, 4, 72, 0.84f }, {  24, 6, 71, 0.86f },
		{  32, 4, 67, 0.82f }, {  36, 4, 71, 0.86f }, {  40, 6, 74, 0.88f },
		{  48, 8, 72, 0.88f }, {  56, 4, 69, 0.80f },

		// Section A' (Bars 4-7)
		{  64, 4, 69, 0.84f }, {  68, 4, 72, 0.88f }, {  72, 6, 74, 0.90f },
		{  80, 4, 76, 0.90f }, {  84, 4, 74, 0.86f }, {  88, 6, 71, 0.86f },
		{  96, 10, 72, 0.90f }, { 108, 4, 67, 0.78f }, { 112, 8, 72, 0.84f },

		// Section B (Bars 8-11, 살짝 고조되는 편안한 후렴)
		{ 128, 4, 76, 0.92f }, { 132, 4, 79, 0.95f }, { 136, 6, 76, 0.90f },
		{ 144, 4, 74, 0.88f }, { 148, 4, 76, 0.90f }, { 152, 6, 79, 0.94f },
		{ 160, 4, 81, 0.96f }, { 164, 4, 79, 0.90f }, { 168, 6, 76, 0.88f },
		{ 176, 8, 74, 0.86f }, { 184, 4, 71, 0.80f },

		// Section C (Bars 12-15, 잔잔하게 정리하며 루프 복귀)
		{ 192, 6, 72, 0.84f }, { 198, 2, 69, 0.78f }, { 200, 6, 69, 0.80f },
		{ 208, 6, 71, 0.84f }, { 214, 2, 67, 0.78f }, { 216, 6, 71, 0.82f },
		{ 224, 6, 72, 0.86f }, { 230, 2, 74, 0.86f }, { 232, 6, 76, 0.90f },
		{ 240, 8, 74, 0.88f }, { 248, 6, 71, 0.82f }
	};

	// 1) 은은한 레트로 일렉트릭 피아노 코드 패드 (마디당 1회, 부드러운 어택/릴리즈)
	for (int32 Bar = 0; Bar < NumBars; ++Bar)
	{
		const int32 BarStart = FMath::RoundToInt(Bar * StepsPerBar * StepSec * BGMSampleRate);
		const int32 BarEnd = FMath::Min(TotalSamples, FMath::RoundToInt((Bar + 1) * StepsPerBar * StepSec * BGMSampleRate));
		const int32 BarLen = BarEnd - BarStart;

		float Phases[3] = { 0.0f, 0.0f, 0.0f };
		float Freqs[3];
		for (int32 n = 0; n < 3; ++n)
		{
			Freqs[n] = MidiToFreq(Bars[Bar].Triad[n]);
		}

		for (int32 i = 0; i < BarLen; ++i)
		{
			const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
			const float BarDur = static_cast<float>(BarLen) / static_cast<float>(BGMSampleRate);
			const float Attack = FMath::Clamp(T / 0.045f, 0.0f, 1.0f);
			const float Release = FMath::Clamp((BarDur - T) / 0.14f, 0.0f, 1.0f);
			const float Decay = 0.55f + 0.45f * FMath::Exp(-T * 1.4f);

			float Sum = 0.0f;
			for (int32 n = 0; n < 3; ++n)
			{
				Phases[n] += (Freqs[n] * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				Sum += FMath::Sin(Phases[n]);
			}
			MixBuffer[BarStart + i] += (Sum * 0.33f) * Attack * Release * Decay * 0.14f;
		}
	}

	// 2) 단순·안정적인 2박자 베이스 & 아주 절제된 소프트 리듬 펄스
	for (int32 Bar = 0; Bar < NumBars; ++Bar)
	{
		const float BassFreq = MidiToFreq(Bars[Bar].BassMidi);

		// 베이스: 1박(Step 0) & 3박(Step 8)에만 차분하게 울림
		const int32 BassSteps[2] = { 0, 8 };
		for (int32 b = 0; b < 2; ++b)
		{
			const int32 StartSample = FMath::RoundToInt((Bar * StepsPerBar + BassSteps[b]) * StepSec * BGMSampleRate);
			const float NoteDur = static_cast<float>(StepSec * 6.5);
			const int32 NoteSamples = FMath::Min(TotalSamples - StartSample, FMath::RoundToInt(NoteDur * BGMSampleRate));
			float Phase = 0.0f;
			for (int32 i = 0; i < NoteSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				Phase += (BassFreq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				const float Attack = FMath::Clamp(T / 0.015f, 0.0f, 1.0f);
				const float Release = FMath::Clamp((NoteDur - T) / 0.06f, 0.0f, 1.0f);
				const float Decay = 0.60f + 0.40f * FMath::Exp(-T * 4.0f);
				const float Wave = 0.72f * FMath::Sin(Phase) + 0.28f * SoftTriangle(Phase);
				MixBuffer[StartSample + i] += Wave * Attack * Release * Decay * 0.25f;
			}
		}

		// 소프트 킥: 1박(0), 3박(8) — 과하지 않고 리듬감만 은은하게 유지
		for (int32 b = 0; b < 2; ++b)
		{
			const int32 StartSample = FMath::RoundToInt((Bar * StepsPerBar + BassSteps[b]) * StepSec * BGMSampleRate);
			const int32 KickSamples = FMath::Min(TotalSamples - StartSample, static_cast<int32>(0.12f * BGMSampleRate));
			float KickPhase = 0.0f;
			for (int32 i = 0; i < KickSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float Freq = 48.0f + 72.0f * FMath::Exp(-T * 32.0f);
				KickPhase += (Freq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				MixBuffer[StartSample + i] += FMath::Sin(KickPhase) * FMath::Exp(-T * 22.0f) * 0.22f;
			}
		}

		// 소프트 림 클릭: 2박(4), 4박(12) — 노이즈 스네어 대신 부드러운 우드/림 틱
		const int32 RimSteps[2] = { 4, 12 };
		for (int32 r = 0; r < 2; ++r)
		{
			const int32 StartSample = FMath::RoundToInt((Bar * StepsPerBar + RimSteps[r]) * StepSec * BGMSampleRate);
			const int32 RimSamples = FMath::Min(TotalSamples - StartSample, static_cast<int32>(0.045f * BGMSampleRate));
			float RimPhase = 0.0f;
			for (int32 i = 0; i < RimSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				RimPhase += (520.0f * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				MixBuffer[StartSample + i] += FMath::Sin(RimPhase) * FMath::Exp(-T * 85.0f) * 0.09f;
			}
		}
	}

	// 3) 심플하고 따뜻한 레트로 MIDI 멜로디 리드 (부드러운 삼각파 + 사인파 블렌드)
	for (const FSimpleNote& Note : Melody)
	{
		const int32 StartSample = FMath::RoundToInt(Note.Step * StepSec * BGMSampleRate);
		const float NoteDur = static_cast<float>(Note.LenSteps * StepSec * 0.92);
		const int32 NoteSamples = FMath::Min(TotalSamples - StartSample, FMath::RoundToInt(NoteDur * BGMSampleRate));
		const float BaseFreq = MidiToFreq(Note.Midi);

		float Phase = 0.0f;
		for (int32 i = 0; i < NoteSamples; ++i)
		{
			const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
			const float Vib = FMath::Clamp((T - 0.12f) / 0.18f, 0.0f, 1.0f) * 0.0032f;
			const float Freq = BaseFreq * (1.0f + Vib * FMath::Sin(2.0f * PI * 4.8f * T));
			Phase += (Freq * 2.0f * PI) / static_cast<float>(BGMSampleRate);

			const float Attack = FMath::Clamp(T / 0.018f, 0.0f, 1.0f);
			const float Release = FMath::Clamp((NoteDur - T) / 0.065f, 0.0f, 1.0f);
			const float Sustain = 0.65f + 0.35f * FMath::Exp(-T * 3.8f);
			const float Wave = 0.55f * SoftTriangle(Phase) + 0.45f * FMath::Sin(Phase);

			MixBuffer[StartSample + i] += Wave * Attack * Release * Sustain * Note.Vel * 0.24f;
		}
	}

	// 4) 실키 마스터링: 부드러운 2.6kHz 로우패스 + 소프트 리미터 + 심리스 제로크로싱
	CachedBGMPcm.SetNumUninitialized(TotalSamples);
	float LPState = 0.0f;
	constexpr float LPAlpha = 0.44f;
	constexpr int32 EdgeFadeSamples = 64;

	for (int32 i = 0; i < TotalSamples; ++i)
	{
		LPState += LPAlpha * (MixBuffer[i] - LPState);
		float Sample = static_cast<float>(std::tanh(static_cast<double>(LPState) * 1.10)) * 0.72f;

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

