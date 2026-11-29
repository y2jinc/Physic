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
	// "Arcade Runner 32" — 140 BPM, 32마디(54.86초 / 1,209,600 샘플) 다이내믹 레트로 아케이드 BGM
	// - 지루함 해소 핵심: 짧은 16마디 반복을 2배(32마디 약 55초)로 확장하고,
	//   [1] 펀치감 있는 메인 훅(8마디) -> [2] 하모니가 얹히는 열혈 코러스(8마디)
	//   -> [3] 멜로디가 빠지고 워킹 베이스·아르페지오가 돋보이는 브레이크다운(8마디)
	//   -> [4] 클라이맥스 피날레 코러스(8마디)의 뚜렷한 기승전결로 장시간 들어도 지겹지 않음
	// - 정통 V7 -> i(E7 -> Am) 화성 추진력 + 마디 연결 워킹 베이스 + 4마디마다 깔끔한 드럼 픽업 적용
	// =========================================================================
	constexpr int32 NumBars = 32;
	constexpr int32 StepsPerBar = 16;
	constexpr int32 TotalSteps = NumBars * StepsPerBar; // 512 steps
	constexpr double StepSec = 60.0 / 140.0 / 4.0;      // 0.107142857s -> 512 steps = 54.857143s exact
	constexpr int32 TotalSamples = 1209600;             // 54.857142857 * 22050 = 1,209,600 samples exact

	TArray<float> MixBuffer;
	MixBuffer.Init(0.0f, TotalSamples);

	// 32마디 코드 진행 (Am 중심 + E7 도미넌트 추진력 + 마디 끝 워킹 베이스 연결음 포함)
	struct FArcadeBar
	{
		int32 BassRoot;
		int32 BassWalk;     // 마디 마지막 박자(Step 12,14)에서 다음 마디로 자연스럽게 이어주는 워킹 베이스음
		int32 Chord[3];
		int32 Arp[4];
	};

	const FArcadeBar Bars[NumBars] = {
		// [Section 1: Bars 0-7 — Main Arcade Hook] Am -> F -> C -> G | Am -> F -> E7 -> Am
		{ 45, 43, { 57, 60, 64 }, { 69, 72, 76, 81 } },
		{ 41, 45, { 53, 57, 60 }, { 65, 69, 72, 77 } },
		{ 48, 47, { 60, 64, 67 }, { 72, 76, 79, 84 } },
		{ 43, 47, { 55, 59, 62 }, { 67, 71, 74, 79 } },
		{ 45, 43, { 57, 60, 64 }, { 69, 72, 76, 81 } },
		{ 41, 40, { 53, 57, 60 }, { 65, 69, 72, 77 } },
		{ 40, 44, { 52, 56, 59 }, { 64, 68, 71, 76 } }, // E7 추진력!
		{ 45, 43, { 57, 60, 64 }, { 69, 72, 76, 81 } },

		// [Section 2: Bars 8-15 — Upbeat Heroic Chorus] F -> G -> C -> Am | Dm -> G -> E7 -> Am
		{ 41, 45, { 53, 57, 60 }, { 65, 69, 72, 77 } },
		{ 43, 47, { 55, 59, 62 }, { 67, 71, 74, 79 } },
		{ 48, 47, { 60, 64, 67 }, { 72, 76, 79, 84 } },
		{ 45, 43, { 57, 60, 64 }, { 69, 72, 76, 81 } },
		{ 38, 41, { 50, 53, 57 }, { 62, 65, 69, 74 } },
		{ 43, 47, { 55, 59, 62 }, { 67, 71, 74, 79 } },
		{ 40, 44, { 52, 56, 59 }, { 64, 68, 71, 76 } }, // E7!
		{ 45, 43, { 57, 60, 64 }, { 69, 72, 76, 81 } },

		// [Section 3: Bars 16-23 — Cool Breakdown & Build-up] Am -> G -> F -> E7 | Dm -> Em -> F -> E7
		{ 45, 47, { 57, 60, 64 }, { 69, 72, 76, 81 } },
		{ 43, 45, { 55, 59, 62 }, { 67, 71, 74, 79 } },
		{ 41, 43, { 53, 57, 60 }, { 65, 69, 72, 77 } },
		{ 40, 44, { 52, 56, 59 }, { 64, 68, 71, 76 } },
		{ 38, 41, { 50, 53, 57 }, { 62, 65, 69, 74 } },
		{ 40, 43, { 52, 55, 59 }, { 64, 67, 71, 76 } },
		{ 41, 45, { 53, 57, 60 }, { 65, 69, 72, 77 } },
		{ 40, 44, { 52, 56, 59 }, { 64, 68, 71, 76 } }, // 빌드업 정점!

		// [Section 4: Bars 24-31 — Climactic Finale Chorus] F -> G -> C -> Am | Dm -> F -> G -> E7 (-> Bar 0 Am!)
		{ 41, 45, { 53, 57, 60 }, { 65, 69, 72, 77 } },
		{ 43, 47, { 55, 59, 62 }, { 67, 71, 74, 79 } },
		{ 48, 47, { 60, 64, 67 }, { 72, 76, 79, 84 } },
		{ 45, 43, { 57, 60, 64 }, { 69, 72, 76, 81 } },
		{ 38, 41, { 50, 53, 57 }, { 62, 65, 69, 74 } },
		{ 41, 45, { 53, 57, 60 }, { 65, 69, 72, 77 } },
		{ 43, 47, { 55, 59, 62 }, { 67, 71, 74, 79 } },
		{ 40, 44, { 52, 56, 59 }, { 64, 68, 71, 76 } }
	};

	struct FArcadeNote
	{
		int32 Step;
		int32 LenSteps;
		int32 Midi;
		int32 HarmonyMidi; // 0이면 단선율, 값이 있으면 코러스에서 25% 펄스 2성부 하모니 추가
		float Vel;
	};

	const FArcadeNote Melody[] = {
		// [Section 1: Bars 0-7 — Main Arcade Hook] 경쾌하고 귀에 꽂히는 메인 리프
		{   0, 2, 69, 0, 0.92f }, {   2, 2, 72, 0, 0.88f }, {   4, 4, 76, 0, 0.96f }, {   8, 2, 79, 0, 0.94f }, {  10, 2, 76, 0, 0.88f }, {  12, 4, 72, 0, 0.88f },
		{  16, 4, 77, 0, 0.94f }, {  20, 2, 76, 0, 0.88f }, {  22, 2, 72, 0, 0.86f }, {  24, 4, 69, 0, 0.90f }, {  28, 4, 72, 0, 0.88f },
		{  32, 2, 72, 0, 0.92f }, {  34, 2, 76, 0, 0.92f }, {  36, 4, 79, 0, 0.98f }, {  40, 2, 81, 0, 0.96f }, {  42, 2, 79, 0, 0.90f }, {  44, 4, 76, 0, 0.90f },
		{  48, 6, 74, 0, 0.94f }, {  54, 2, 71, 0, 0.86f }, {  56, 6, 74, 0, 0.90f },

		{  64, 2, 69, 0, 0.92f }, {  66, 2, 72, 0, 0.88f }, {  68, 4, 76, 0, 0.96f }, {  72, 2, 81, 0, 0.96f }, {  74, 2, 79, 0, 0.90f }, {  76, 4, 76, 0, 0.90f },
		{  80, 4, 77, 0, 0.94f }, {  84, 2, 74, 0, 0.88f }, {  86, 2, 72, 0, 0.86f }, {  88, 6, 69, 0, 0.90f },
		{  96, 4, 76, 0, 0.94f }, { 100, 4, 71, 0, 0.90f }, { 104, 4, 76, 0, 0.94f }, { 108, 4, 80, 0, 0.96f }, // E7 G#(80) 추진력!
		{ 112, 8, 81, 0, 0.98f }, { 120, 4, 76, 0, 0.88f }, { 124, 4, 72, 0, 0.86f },

		// [Section 2: Bars 8-15 — Upbeat Heroic Chorus] 2성부 하모니가 얹히는 신나는 후렴
		{ 128, 4, 81, 77, 0.98f }, { 132, 2, 79, 76, 0.90f }, { 134, 2, 77, 72, 0.90f }, { 136, 4, 76, 72, 0.94f }, { 140, 4, 72, 69, 0.88f },
		{ 144, 4, 74, 71, 0.94f }, { 148, 2, 76, 71, 0.92f }, { 150, 2, 79, 74, 0.96f }, { 152, 8, 79, 74, 0.98f },
		{ 160, 4, 84, 79, 1.00f }, { 164, 2, 81, 76, 0.94f }, { 166, 2, 79, 76, 0.92f }, { 168, 4, 76, 72, 0.94f }, { 172, 4, 79, 76, 0.92f },
		{ 176, 6, 76, 72, 0.94f }, { 182, 2, 72, 69, 0.88f }, { 184, 6, 69, 64, 0.90f },

		{ 192, 4, 74, 69, 0.94f }, { 196, 2, 77, 74, 0.94f }, { 198, 2, 81, 77, 0.98f }, { 200, 4, 77, 74, 0.92f }, { 204, 4, 74, 69, 0.88f },
		{ 208, 4, 79, 74, 0.96f }, { 212, 4, 74, 71, 0.92f }, { 216, 6, 71, 67, 0.90f },
		{ 224, 4, 76, 71, 0.94f }, { 228, 4, 80, 76, 0.98f }, { 232, 4, 83, 80, 1.00f }, { 236, 4, 80, 76, 0.94f },
		{ 240, 10, 81, 76, 0.98f },

		// [Section 3: Bars 16-23]
		// Bars 16-19: 의도적 멜로디 휴지! (워킹 베이스 + 16분 아르페지오 + 드럼 솔로 브레이크다운으로 귀를 환기!)
		// Bars 20-23: 짧은 펀치 리프로 다시 빌드업!
		{ 320, 4, 74, 0, 0.90f }, { 324, 4, 77, 0, 0.92f }, { 328, 6, 81, 0, 0.96f },
		{ 336, 4, 76, 0, 0.90f }, { 340, 4, 79, 0, 0.94f }, { 344, 6, 83, 0, 0.98f },
		{ 352, 4, 77, 0, 0.94f }, { 356, 4, 81, 0, 0.96f }, { 360, 6, 84, 0, 1.00f },
		{ 368, 4, 83, 76, 0.98f }, { 372, 4, 80, 76, 0.96f }, { 376, 6, 76, 71, 0.94f },

		// [Section 4: Bars 24-31 — Climactic Finale Chorus] 최고조 에너지 + 완벽한 루프 복귀
		{ 384, 4, 81, 77, 1.00f }, { 388, 2, 79, 76, 0.92f }, { 390, 2, 77, 72, 0.92f }, { 392, 4, 76, 72, 0.96f }, { 396, 4, 72, 69, 0.90f },
		{ 400, 4, 74, 71, 0.96f }, { 404, 2, 76, 71, 0.94f }, { 406, 2, 79, 74, 0.98f }, { 408, 8, 83, 79, 1.00f },
		{ 416, 4, 84, 79, 1.00f }, { 420, 2, 81, 76, 0.94f }, { 422, 2, 79, 76, 0.92f }, { 424, 4, 76, 72, 0.94f }, { 428, 4, 79, 76, 0.94f },
		{ 432, 6, 81, 76, 0.98f }, { 438, 2, 79, 76, 0.92f }, { 440, 6, 76, 72, 0.92f },

		{ 448, 4, 74, 69, 0.94f }, { 452, 4, 77, 74, 0.96f }, { 456, 4, 81, 77, 0.98f }, { 460, 4, 77, 74, 0.92f },
		{ 464, 4, 77, 72, 0.94f }, { 468, 4, 81, 77, 0.98f }, { 472, 6, 84, 81, 1.00f },
		{ 480, 4, 83, 79, 0.98f }, { 484, 4, 79, 74, 0.96f }, { 488, 6, 74, 71, 0.94f },
		{ 496, 4, 76, 71, 0.96f }, { 500, 4, 80, 76, 0.98f }, { 504, 4, 76, 71, 0.94f }
	};

	uint32 NoiseRng = 0x51A7F329u;
	auto NextNoise = [&NoiseRng]() -> float
	{
		NoiseRng = NoiseRng * 1664525u + 1013904223u;
		return (static_cast<float>(NoiseRng & 0xFFFFu) / 32768.0f) - 1.0f;
	};

	// 채널 2(하모니 코드 / 브레이크다운 아르페지오) + 채널 3(워킹 삼각파 베이스) + 채널 4(다이내믹 8-bit 드럼)
	for (int32 Step = 0; Step < TotalSteps; ++Step)
	{
		const int32 Bar = Step / StepsPerBar;
		const int32 LocalStep = Step % StepsPerBar;
		const int32 StartSample = FMath::RoundToInt(Step * StepSec * BGMSampleRate);
		const bool bIsChorus = (Bar >= 8 && Bar < 16) || (Bar >= 24);
		const bool bIsBreakdown = (Bar >= 16 && Bar < 24);
		const bool bIs4BarTurn = ((Bar % 4) == 3);
		const bool bIsSectionEndFill = (Bar == 7 || Bar == 15 || Bar == 23 || Bar == 31) && (LocalStep >= 12);

		// Channel 4a: 8-bit Kick (기본 1·3박 정박 + 코러스/4마디 전환에서 살짝 추진력 추가)
		const bool bKick = (LocalStep == 0 || LocalStep == 8)
			|| (bIsChorus && LocalStep == 10 && !bIsSectionEndFill)
			|| (bIs4BarTurn && LocalStep == 10 && !bIsSectionEndFill);
		if (bKick && !bIsSectionEndFill)
		{
			const float Vel = (LocalStep == 0 || LocalStep == 8) ? 0.31f : 0.22f;
			const int32 KickSamples = FMath::Min(TotalSamples - StartSample, static_cast<int32>(0.105f * BGMSampleRate));
			float Phase = 0.0f;
			for (int32 i = 0; i < KickSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float Freq = 50.0f + 112.0f * FMath::Exp(-T * 45.0f);
				Phase += (Freq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				MixBuffer[StartSample + i] += SoftTriangle(Phase) * FMath::Exp(-T * 25.0f) * Vel;
			}
		}

		// Channel 4b: 8-bit Retro Snare (2·4박 기본 + 8마디 섹션 전환 시 깔끔한 3타 필)
		const bool bSnare = (!bIsSectionEndFill && (LocalStep == 4 || LocalStep == 12))
			|| (bIsSectionEndFill && (LocalStep == 12 || LocalStep == 14 || LocalStep == 15));
		if (bSnare)
		{
			const float Vel = bIsSectionEndFill ? (0.16f + 0.025f * (LocalStep - 12)) : (bIsChorus ? 0.21f : 0.17f);
			const int32 SnareSamples = FMath::Min(TotalSamples - StartSample, static_cast<int32>(0.085f * BGMSampleRate));
			float BodyPhase = 0.0f;
			float HeldNoise = 0.0f;
			for (int32 i = 0; i < SnareSamples; ++i)
			{
				if ((i & 3) == 0)
				{
					HeldNoise = NextNoise();
				}
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				BodyPhase += (208.0f * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				const float Body = FMath::Sin(BodyPhase) * FMath::Exp(-T * 36.0f) * 0.45f;
				const float Noise = HeldNoise * FMath::Exp(-T * 30.0f) * 0.55f;
				MixBuffer[StartSample + i] += (Body + Noise) * Vel;
			}
		}

		// Channel 4c: 8분음표 레트로 하이햇 (코러스에서는 살짝 오픈 악센트로 에너지 상승)
		if ((LocalStep % 2) == 0 && !bIsSectionEndFill)
		{
			const bool bOpen = bIsChorus && (LocalStep == 14);
			const float Vel = bOpen ? 0.055f : ((LocalStep % 4 == 2) ? 0.038f : 0.020f);
			const float Decay = bOpen ? 48.0f : 150.0f;
			const int32 HatSamples = FMath::Min(TotalSamples - StartSample, static_cast<int32>((bOpen ? 0.06f : 0.018f) * BGMSampleRate));
			float PrevN = 0.0f;
			for (int32 i = 0; i < HatSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float N = NextNoise();
				const float HP = N - PrevN;
				PrevN = N;
				MixBuffer[StartSample + i] += HP * FMath::Exp(-T * Decay) * Vel;
			}
		}

		// Channel 3: 워킹 NES 삼각파 베이스 (마디 끝에서 다음 코드로 자연스럽게 걸어가는 리얼 베이스라인!)
		if ((LocalStep % 2) == 0)
		{
			int32 BassMidi = Bars[Bar].BassRoot;
			if (LocalStep == 12 || LocalStep == 14)
			{
				BassMidi = Bars[Bar].BassWalk + ((LocalStep == 14) ? 12 : 0);
			}
			else if (LocalStep == 2 || LocalStep == 6 || LocalStep == 10)
			{
				BassMidi = Bars[Bar].BassRoot + 12;
			}

			const float BassFreq = MidiToFreq(BassMidi);
			const float BassVel = (LocalStep % 4 == 0) ? 0.29f : 0.18f;
			const float NoteDur = static_cast<float>(StepSec * 1.65);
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

		// Channel 2: 섹션별 질감 변화!
		// - 브레이크다운(Bars 16-23): 반짝이는 16분음표 레트로 칩튠 아르페지오 솔로 (귀를 환기!)
		// - 그 외 구간: 2·4박 25% 펄스 코드 반주 (코러스에서는 1박에도 힘 실어줌)
		if (bIsBreakdown && !bIsSectionEndFill)
		{
			const int32 ArpIdx = LocalStep % 4;
			const float ArpFreq = MidiToFreq(Bars[Bar].Arp[ArpIdx]);
			const float ArpVel = (Bar < 20) ? 0.125f : 0.085f;
			const float ArpDur = static_cast<float>(StepSec * 0.85);
			const int32 ArpSamples = FMath::Min(TotalSamples - StartSample, FMath::RoundToInt(ArpDur * BGMSampleRate));
			float Phase = 0.0f;
			for (int32 i = 0; i < ArpSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				Phase += (ArpFreq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				MixBuffer[StartSample + i] += SmoothRetroPulse25(Phase) * FMath::Exp(-T * 15.0f) * ArpVel;
			}
		}
		else if (((LocalStep == 4 || LocalStep == 12) || (bIsChorus && LocalStep == 0)) && !bIsSectionEndFill)
		{
			const float PluckDur = static_cast<float>(StepSec * 2.0);
			const int32 PluckSamples = FMath::Min(TotalSamples - StartSample, FMath::RoundToInt(PluckDur * BGMSampleRate));
			const float PluckVel = bIsChorus ? 0.085f : 0.068f;

			float Phases[3] = { 0.0f, 0.0f, 0.0f };
			float Freqs[3];
			for (int32 n = 0; n < 3; ++n)
			{
				Freqs[n] = MidiToFreq(Bars[Bar].Chord[n]);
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

	// Channel 1: Smooth 8-Bit Square 메인 멜로디 + 코러스 2성부 25% 펄스 하모니
	for (const FArcadeNote& Note : Melody)
	{
		const int32 StartSample = FMath::RoundToInt(Note.Step * StepSec * BGMSampleRate);
		const float NoteDur = static_cast<float>(Note.LenSteps * StepSec * 0.88);
		const int32 NoteSamples = FMath::Min(TotalSamples - StartSample, FMath::RoundToInt(NoteDur * BGMSampleRate));
		const float BaseFreq = MidiToFreq(Note.Midi);
		const bool bHasHarmony = (Note.HarmonyMidi > 0);
		const float HarmFreq = bHasHarmony ? MidiToFreq(Note.HarmonyMidi) : 0.0f;

		float Phase = 0.0f;
		float HarmPhase = 0.0f;
		for (int32 i = 0; i < NoteSamples; ++i)
		{
			const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
			const float Vib = FMath::Clamp((T - 0.09f) / 0.14f, 0.0f, 1.0f) * 0.0040f;
			const float VibMult = 1.0f + Vib * FMath::Sin(2.0f * PI * 5.6f * T);

			Phase += (BaseFreq * VibMult * 2.0f * PI) / static_cast<float>(BGMSampleRate);
			const float Attack = FMath::Clamp(T / 0.008f, 0.0f, 1.0f);
			const float Release = FMath::Clamp((NoteDur - T) / 0.030f, 0.0f, 1.0f);
			const float Sustain = 0.74f + 0.26f * FMath::Exp(-T * 6.0f);

			float Sample = SmoothRetroSquare(Phase) * 0.215f;
			if (bHasHarmony)
			{
				HarmPhase += (HarmFreq * VibMult * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				Sample += SmoothRetroPulse25(HarmPhase) * 0.088f;
			}

			MixBuffer[StartSample + i] += Sample * Attack * Release * Sustain * Note.Vel;
		}
	}

	// 마스터링: 깔끔하고 탄력 있는 레트로 톤(~4.6kHz 로우패스) + 소프트 리미터 + 심리스 제로크로싱
	CachedBGMPcm.SetNumUninitialized(TotalSamples);
	float LPState = 0.0f;
	constexpr float LPAlpha = 0.64f;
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

