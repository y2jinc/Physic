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

	// 대역제한 브라스/신스리드 (90년대 CPS-1 아케이드 브라스·트럼펫 신스 특유의 선명하고 힘찬 배음)
	float SmoothArcadeBrass(float Phase, float Brightness)
	{
		const float B = FMath::Clamp(Brightness, 0.2f, 1.0f);
		return 0.56f * FMath::Sin(Phase)
			+ (0.30f * B) * FMath::Sin(Phase * 2.0f)
			+ (0.18f * B) * FMath::Sin(Phase * 3.0f)
			+ (0.10f * B) * FMath::Sin(Phase * 4.0f)
			+ (0.06f * B) * FMath::Sin(Phase * 5.0f)
			+ (0.03f * B) * FMath::Sin(Phase * 6.0f);
	}

	// 대역제한 25% 펄스 하모니 (호흡감 있는 리듬 코드·보조 성부용)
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
	// "Warrior's Stride" — 132 BPM, 32마디(58.18초 / 1,282,909 샘플) 90년대 캡콤 격투 아케이드 오리지널 BGM
	// - 레퍼런스 감성: 스트리트 파이터 II 류 테마(CPS-1 아케이드)의 당당하고 힘찬 132 BPM 무도 행진 그루브
	// - 사운드 핵심:
	//   1) 대역제한 아케이드 브라스 리드(SmoothArcadeBrass) — 맑고 힘찬 금관/신스 리드 (금속성 FM 불협 0)
	//   2) 호흡감 있는 펑키 베이스라인(쉼표 + 옥타브 슬랩 팝 + 워킹 연결음)
	//   3) 콜앤리스폰스 브라스 히트 스탭 + 섹션 시작 크래시 심벌 + 4·8마디 탐/스네어 필
	// - 구성: A(당당한 영웅 팡파르 8마디) -> B(리듬감 있는 무도 전개 8마디) -> C(고양되는 후렴 8마디) -> A'(클라이맥스 & 루프 회귀 8마디)
	// =========================================================================
	constexpr int32 NumBars = 32;
	constexpr int32 StepsPerBar = 16;
	constexpr int32 TotalSteps = NumBars * StepsPerBar; // 512 steps
	constexpr double StepSec = 60.0 / 132.0 / 4.0;      // 0.11363636s -> 512 steps = 58.181818s
	constexpr int32 TotalSamples = 1282909;             // round(58.181818 * 22050)

	TArray<float> MixBuffer;
	MixBuffer.Init(0.0f, TotalSamples);

	// 32마디 D Minor / Dorian 히로익 격투 코드 진행
	struct FWarriorBar
	{
		int32 BassRoot;
		int32 BassFifth;
		int32 BassWalk;
		int32 BrassChord[3];
	};

	const FWarriorBar Bars[NumBars] = {
		// [Section A: Bars 0-7 — Heroic Fanfare Hook] Dm -> C -> Bb -> A7 | Dm -> C -> Bb -> C
		{ 38, 45, 40, { 50, 53, 57 } },
		{ 36, 43, 38, { 48, 52, 55 } },
		{ 34, 41, 36, { 46, 50, 53 } },
		{ 33, 40, 36, { 45, 49, 52 } },
		{ 38, 45, 40, { 50, 53, 57 } },
		{ 36, 43, 38, { 48, 52, 55 } },
		{ 34, 41, 36, { 46, 50, 53 } },
		{ 36, 43, 38, { 48, 52, 55 } },

		// [Section B: Bars 8-15 — Martial Groove & Call-Response] Dm -> Dm -> Gm -> A7 | Dm -> C -> Bb -> A7
		{ 38, 45, 41, { 50, 53, 57 } },
		{ 38, 45, 40, { 50, 53, 57 } },
		{ 43, 50, 41, { 55, 58, 62 } },
		{ 33, 40, 36, { 45, 49, 52 } },
		{ 38, 45, 40, { 50, 53, 57 } },
		{ 36, 43, 38, { 48, 52, 55 } },
		{ 34, 41, 36, { 46, 50, 53 } },
		{ 33, 40, 36, { 45, 49, 52 } },

		// [Section C: Bars 16-23 — Soaring Fighting Spirit Chorus] Bb -> C -> Dm -> F | Gm -> Am -> Bb -> A7
		{ 34, 41, 36, { 46, 50, 53 } },
		{ 36, 43, 38, { 48, 52, 55 } },
		{ 38, 45, 41, { 50, 53, 57 } },
		{ 41, 48, 43, { 53, 57, 60 } },
		{ 43, 50, 45, { 55, 58, 62 } },
		{ 33, 40, 36, { 45, 48, 52 } },
		{ 34, 41, 36, { 46, 50, 53 } },
		{ 33, 40, 36, { 45, 49, 52 } },

		// [Section A': Bars 24-31 — Climactic Reprise & Turnaround] Dm -> C -> Bb -> C | Dm -> Bb -> C -> A7 (-> Bar 0 Dm!)
		{ 38, 45, 40, { 50, 53, 57 } },
		{ 36, 43, 38, { 48, 52, 55 } },
		{ 34, 41, 36, { 46, 50, 53 } },
		{ 36, 43, 38, { 48, 52, 55 } },
		{ 38, 45, 41, { 50, 53, 57 } },
		{ 34, 41, 36, { 46, 50, 53 } },
		{ 36, 43, 38, { 48, 52, 55 } },
		{ 33, 40, 36, { 45, 49, 52 } }
	};

	struct FWarriorNote
	{
		int32 Step;
		int32 LenSteps;
		int32 Midi;
		int32 HarmMidi; // 코러스/클라이맥스 2성부 브라스 하모니
		float Vel;
	};

	const FWarriorNote Melody[] = {
		// [Section A: Bars 0-7 — 당당하고 시원한 무도 팡파르 훅]
		{   0, 4, 69, 0, 0.96f }, {   4, 2, 65, 0, 0.88f }, {   6, 2, 69, 0, 0.92f }, {   8, 6, 74, 0, 1.00f }, {  14, 2, 72, 0, 0.86f },
		{  16, 4, 72, 0, 0.94f }, {  20, 2, 67, 0, 0.88f }, {  22, 2, 72, 0, 0.90f }, {  24, 6, 76, 0, 0.98f }, {  30, 2, 74, 0, 0.86f },
		{  32, 4, 74, 0, 0.96f }, {  36, 2, 70, 0, 0.88f }, {  38, 2, 74, 0, 0.92f }, {  40, 4, 77, 0, 0.98f }, {  44, 4, 74, 0, 0.90f },
		{  48, 6, 73, 0, 0.94f }, {  54, 2, 69, 0, 0.86f }, {  56, 6, 73, 0, 0.92f },

		{  64, 4, 69, 0, 0.96f }, {  68, 2, 65, 0, 0.88f }, {  70, 2, 69, 0, 0.92f }, {  72, 6, 74, 0, 1.00f }, {  78, 2, 76, 0, 0.90f },
		{  80, 4, 76, 0, 0.96f }, {  84, 2, 72, 0, 0.88f }, {  86, 2, 76, 0, 0.92f }, {  88, 6, 79, 0, 1.00f }, {  94, 2, 77, 0, 0.90f },
		{  96, 4, 77, 0, 0.96f }, { 100, 4, 74, 0, 0.92f }, { 104, 4, 70, 0, 0.90f }, { 108, 4, 74, 0, 0.92f },
		{ 112, 8, 76, 72, 0.98f }, { 120, 4, 72, 67, 0.90f }, { 124, 4, 76, 72, 0.92f },

		// [Section B: Bars 8-15 — 리듬감 있는 스텝 & 콜앤리스폰스] (중간 여백에서 브라스 히트가 받아침!)
		{ 128, 2, 74, 0, 0.94f }, { 130, 2, 74, 0, 0.88f }, { 132, 4, 69, 0, 0.92f }, { 136, 4, 72, 0, 0.92f }, { 140, 4, 74, 0, 0.94f },
		{ 144, 6, 77, 0, 0.98f }, { 150, 2, 76, 0, 0.88f }, { 152, 4, 74, 0, 0.92f },
		{ 160, 2, 74, 0, 0.94f }, { 162, 2, 74, 0, 0.88f }, { 164, 4, 70, 0, 0.92f }, { 168, 4, 74, 0, 0.94f }, { 172, 4, 77, 0, 0.96f },
		{ 176, 6, 76, 0, 0.96f }, { 182, 2, 73, 0, 0.88f }, { 184, 6, 69, 0, 0.90f },

		{ 192, 4, 74, 0, 0.94f }, { 196, 2, 72, 0, 0.88f }, { 198, 2, 69, 0, 0.86f }, { 200, 4, 72, 0, 0.92f }, { 204, 4, 74, 0, 0.94f },
		{ 208, 4, 76, 0, 0.96f }, { 212, 2, 74, 0, 0.88f }, { 214, 2, 72, 0, 0.88f }, { 216, 6, 76, 0, 0.96f },
		{ 224, 4, 77, 0, 0.96f }, { 228, 4, 74, 0, 0.92f }, { 232, 4, 70, 0, 0.90f }, { 236, 4, 74, 0, 0.92f },
		{ 240, 8, 73, 69, 0.96f }, { 248, 4, 76, 73, 0.94f }, { 252, 4, 73, 69, 0.90f },

		// [Section C: Bars 16-23 — 영웅적으로 솟아오르는 코러스 (2성부 브라스 하모니!)]
		{ 256, 6, 77, 74, 1.00f }, { 262, 2, 74, 70, 0.90f }, { 264, 4, 77, 74, 0.96f }, { 268, 4, 81, 77, 0.98f },
		{ 272, 6, 79, 76, 0.98f }, { 278, 2, 76, 72, 0.90f }, { 280, 6, 79, 76, 0.96f },
		{ 288, 6, 81, 77, 1.00f }, { 294, 2, 77, 74, 0.92f }, { 296, 4, 74, 69, 0.94f }, { 300, 4, 77, 74, 0.94f },
		{ 304, 6, 81, 77, 0.98f }, { 310, 2, 79, 76, 0.92f }, { 312, 6, 77, 72, 0.94f },

		{ 320, 4, 79, 74, 0.96f }, { 324, 4, 77, 74, 0.94f }, { 328, 4, 74, 70, 0.94f }, { 332, 4, 70, 67, 0.90f },
		{ 336, 4, 76, 72, 0.96f }, { 340, 4, 74, 69, 0.92f }, { 344, 6, 72, 69, 0.92f },
		{ 352, 4, 74, 70, 0.96f }, { 356, 4, 77, 74, 0.98f }, { 360, 4, 79, 74, 0.98f }, { 364, 4, 81, 77, 1.00f },
		{ 368, 8, 81, 76, 1.00f }, { 376, 4, 76, 73, 0.94f },

		// [Section A': Bars 24-31 — 클라이맥스 브라스 팡파르 & 완벽한 루프 회귀]
		{ 384, 4, 81, 74, 1.00f }, { 388, 2, 77, 74, 0.92f }, { 390, 2, 81, 74, 0.96f }, { 392, 6, 86, 81, 1.00f }, { 398, 2, 84, 79, 0.92f },
		{ 400, 4, 84, 79, 0.98f }, { 404, 2, 79, 76, 0.92f }, { 406, 2, 84, 79, 0.96f }, { 408, 6, 88, 84, 1.00f }, { 414, 2, 86, 81, 0.92f },
		{ 416, 4, 86, 81, 1.00f }, { 420, 2, 82, 77, 0.92f }, { 422, 2, 86, 81, 0.96f }, { 424, 4, 89, 82, 1.00f }, { 428, 4, 86, 81, 0.94f },
		{ 432, 6, 84, 79, 0.98f }, { 438, 2, 79, 76, 0.92f }, { 440, 6, 76, 72, 0.94f },

		{ 448, 4, 74, 69, 0.96f }, { 452, 4, 77, 74, 0.96f }, { 456, 6, 81, 77, 0.98f }, { 462, 2, 77, 74, 0.90f },
		{ 464, 4, 77, 74, 0.96f }, { 468, 4, 74, 70, 0.94f }, { 472, 6, 70, 65, 0.92f },
		{ 480, 4, 72, 67, 0.94f }, { 484, 4, 76, 72, 0.96f }, { 488, 6, 79, 76, 0.98f },
		{ 496, 8, 76, 73, 0.96f }, { 504, 4, 73, 69, 0.92f }
	};

	uint32 NoiseRng = 0x51A7F329u;
	auto NextNoise = [&NoiseRng]() -> float
	{
		NoiseRng = NoiseRng * 1664525u + 1013904223u;
		return (static_cast<float>(NoiseRng & 0xFFFFu) / 32768.0f) - 1.0f;
	};

	// 스텝 기반 아케이드 드럼(크래시 심벌/킥/스네어/탐/하이햇) + 펑키 쉼표 베이스 + 콜앤리스폰스 브라스 히트
	for (int32 Step = 0; Step < TotalSteps; ++Step)
	{
		const int32 Bar = Step / StepsPerBar;
		const int32 LocalStep = Step % StepsPerBar;
		const int32 StartSample = FMath::RoundToInt(Step * StepSec * BGMSampleRate);
		const bool bIsChorus = (Bar >= 16);
		const bool bIsSectionStart = (LocalStep == 0) && (Bar == 0 || Bar == 8 || Bar == 16 || Bar == 24);
		const bool bIsSectionFill = (Bar == 7 || Bar == 15 || Bar == 23 || Bar == 31) && (LocalStep >= 12);

		// 1) 섹션 시작 크래시 심벌 (Bar 0, 8, 16, 24 첫 박에 아케이드다운 시원한 심벌 히트!)
		if (bIsSectionStart)
		{
			const int32 CrashSamples = FMath::Min(TotalSamples - StartSample, static_cast<int32>(0.55f * BGMSampleRate));
			float PrevN = 0.0f;
			for (int32 i = 0; i < CrashSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float N = NextNoise();
				const float HP = N - PrevN * 0.75f;
				PrevN = N;
				MixBuffer[StartSample + i] += HP * FMath::Exp(-T * 5.8f) * 0.11f;
			}
		}

		// 2) 아케이드 록 킥 (1박, 3박 기본 + 4.5박 추진력 픽업 — 묵직하고 당당한 행진 그루브)
		const bool bKick = (LocalStep == 0 || LocalStep == 8 || (LocalStep == 14 && (Bar % 2 == 1))) && !bIsSectionFill;
		if (bKick)
		{
			const float Vel = (LocalStep == 0 || LocalStep == 8) ? 0.34f : 0.24f;
			const int32 KickSamples = FMath::Min(TotalSamples - StartSample, static_cast<int32>(0.12f * BGMSampleRate));
			float Phase = 0.0f;
			for (int32 i = 0; i < KickSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float Freq = 48.0f + 118.0f * FMath::Exp(-T * 42.0f);
				Phase += (Freq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				MixBuffer[StartSample + i] += FMath::Sin(Phase) * FMath::Exp(-T * 22.0f) * Vel;
			}
		}

		// 3) 펀치감 있는 CPS 아케이드 스네어 (2박, 4박 + 8마디 끝 탐/스네어 필)
		const bool bSnare = (!bIsSectionFill && (LocalStep == 4 || LocalStep == 12))
			|| (bIsSectionFill && (LocalStep == 12 || LocalStep == 14));
		if (bSnare)
		{
			const float Vel = bIsChorus ? 0.23f : 0.20f;
			const int32 SnareSamples = FMath::Min(TotalSamples - StartSample, static_cast<int32>(0.11f * BGMSampleRate));
			float BodyPhase = 0.0f;
			float PrevN = 0.0f;
			for (int32 i = 0; i < SnareSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float BodyFreq = 195.0f + 50.0f * FMath::Exp(-T * 40.0f);
				BodyPhase += (BodyFreq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				const float Body = FMath::Sin(BodyPhase) * FMath::Exp(-T * 30.0f) * 0.48f;
				const float N = NextNoise();
				const float Snap = (N - PrevN * 0.32f) * FMath::Exp(-T * 22.0f) * 0.52f;
				PrevN = N;
				MixBuffer[StartSample + i] += (Body + Snap) * Vel;
			}
		}

		// 4) 8마디 전환 로우 탐 히트 (Step 13, 15 — 다음 섹션 크래시로 넘겨주는 쾌감!)
		if (bIsSectionFill && (LocalStep == 13 || LocalStep == 15))
		{
			const float TomFreqBase = (LocalStep == 13) ? 165.0f : 122.0f;
			const int32 TomSamples = FMath::Min(TotalSamples - StartSample, static_cast<int32>(0.12f * BGMSampleRate));
			float Phase = 0.0f;
			for (int32 i = 0; i < TomSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float Freq = TomFreqBase * (0.72f + 0.45f * FMath::Exp(-T * 24.0f));
				Phase += (Freq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				MixBuffer[StartSample + i] += FMath::Sin(Phase) * FMath::Exp(-T * 18.0f) * 0.26f;
			}
		}

		// 5) 깔끔한 8분음표 하이햇
		if ((LocalStep % 2) == 0 && !bIsSectionFill)
		{
			const float Vel = (LocalStep % 4 == 2) ? 0.044f : 0.024f;
			const int32 HatSamples = FMath::Min(TotalSamples - StartSample, static_cast<int32>(0.022f * BGMSampleRate));
			float PrevN = 0.0f;
			for (int32 i = 0; i < HatSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float N = NextNoise();
				const float HP = N - PrevN;
				PrevN = N;
				MixBuffer[StartSample + i] += HP * FMath::Exp(-T * 140.0f) * Vel;
			}
		}

		// 6) 펑키 아케이드 일렉트릭 베이스 (쉼표가 살아있는 탄력적인 그루브: Step 0, 2, 6, 8, 10, 12, 14)
		const bool bBassHit = (LocalStep == 0 || LocalStep == 2 || LocalStep == 6 || LocalStep == 8 || LocalStep == 10 || LocalStep == 12 || LocalStep == 14);
		if (bBassHit)
		{
			int32 BassMidi = Bars[Bar].BassRoot;
			if (LocalStep == 2 || LocalStep == 10)
			{
				BassMidi = Bars[Bar].BassRoot + 12; // 경쾌한 옥타브 팝!
			}
			else if (LocalStep == 6)
			{
				BassMidi = Bars[Bar].BassFifth;
			}
			else if (LocalStep == 12 || LocalStep == 14)
			{
				BassMidi = Bars[Bar].BassWalk + ((LocalStep == 14) ? 12 : 0);
			}

			const float BassFreq = MidiToFreq(BassMidi);
			const float BassVel = (LocalStep == 0 || LocalStep == 8) ? 0.29f : 0.21f;
			const float NoteDur = (LocalStep == 2 || LocalStep == 10) ? static_cast<float>(StepSec * 1.15) : static_cast<float>(StepSec * 1.65);
			const int32 BassSamples = FMath::Min(TotalSamples - StartSample, FMath::RoundToInt(NoteDur * BGMSampleRate));

			float Phase = 0.0f;
			for (int32 i = 0; i < BassSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				Phase += (BassFreq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				const float Attack = FMath::Clamp(T / 0.005f, 0.0f, 1.0f);
				const float Release = FMath::Clamp((NoteDur - T) / 0.018f, 0.0f, 1.0f);
				const float Pluck = 0.58f + 0.42f * FMath::Exp(-T * 14.0f);
				// 탄탄한 일렉트릭 베이스 질감 (사인 + 삼각 + 은은한 2배음 어택)
				const float Wave = 0.52f * SoftTriangle(Phase) + 0.34f * FMath::Sin(Phase) + 0.14f * FMath::Exp(-T * 18.0f) * FMath::Sin(Phase * 2.0f);
				MixBuffer[StartSample + i] += Wave * Attack * Release * Pluck * BassVel;
			}
		}

		// 7) 콜앤리스폰스 브라스 히트 스탭 (Step 0, 6, 12 — 캡콤 아케이드 특유의 웅장한 리듬 펀치!)
		const bool bBrassHit = (LocalStep == 0 || LocalStep == 6 || LocalStep == 12) && !bIsSectionFill;
		if (bBrassHit)
		{
			const float HitDur = (LocalStep == 0) ? static_cast<float>(StepSec * 2.6) : static_cast<float>(StepSec * 1.6);
			const int32 HitSamples = FMath::Min(TotalSamples - StartSample, FMath::RoundToInt(HitDur * BGMSampleRate));
			const float HitVel = bIsChorus ? 0.115f : 0.090f;

			float Phases[3] = { 0.0f, 0.0f, 0.0f };
			float Freqs[3];
			for (int32 n = 0; n < 3; ++n)
			{
				Freqs[n] = MidiToFreq(Bars[Bar].BrassChord[n]);
			}

			for (int32 i = 0; i < HitSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float Attack = FMath::Clamp(T / 0.012f, 0.0f, 1.0f);
				const float Release = FMath::Clamp((HitDur - T) / 0.045f, 0.0f, 1.0f);
				const float Bright = 0.45f + 0.55f * FMath::Exp(-T * 8.0f);

				float Sum = 0.0f;
				for (int32 n = 0; n < 3; ++n)
				{
					Phases[n] += (Freqs[n] * 2.0f * PI) / static_cast<float>(BGMSampleRate);
					Sum += SmoothArcadeBrass(Phases[n], Bright);
				}
				MixBuffer[StartSample + i] += (Sum * 0.33f) * Attack * Release * HitVel;
			}
		}
	}

	// 8) 메인 히로익 브라스 리드 (SmoothArcadeBrass — 선명하고 힘차며 귀에 꽂히는 90년대 격투 메인 멜로디!)
	for (const FWarriorNote& Note : Melody)
	{
		const int32 StartSample = FMath::RoundToInt(Note.Step * StepSec * BGMSampleRate);
		const float NoteDur = static_cast<float>(Note.LenSteps * StepSec * 0.91);
		const int32 NoteSamples = FMath::Min(TotalSamples - StartSample, FMath::RoundToInt(NoteDur * BGMSampleRate));
		const float BaseFreq = MidiToFreq(Note.Midi);
		const bool bHasHarm = (Note.HarmMidi > 0);
		const float HarmFreq = bHasHarm ? MidiToFreq(Note.HarmMidi) : 0.0f;

		float Phase = 0.0f;
		float HarmPhase = 0.0f;
		for (int32 i = 0; i < NoteSamples; ++i)
		{
			const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
			const float Vib = FMath::Clamp((T - 0.08f) / 0.14f, 0.0f, 1.0f) * 0.0044f;
			const float VibMult = 1.0f + Vib * FMath::Sin(2.0f * PI * 5.6f * T);

			Phase += (BaseFreq * VibMult * 2.0f * PI) / static_cast<float>(BGMSampleRate);
			const float Attack = FMath::Clamp(T / 0.014f, 0.0f, 1.0f);
			const float Release = FMath::Clamp((NoteDur - T) / 0.036f, 0.0f, 1.0f);
			const float Bright = 0.62f + 0.38f * FMath::Exp(-T * 6.5f);

			float Sample = SmoothArcadeBrass(Phase, Bright) * 0.22f;
			if (bHasHarm)
			{
				HarmPhase += (HarmFreq * VibMult * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				Sample += SmoothRetroPulse25(HarmPhase) * 0.085f;
			}

			MixBuffer[StartSample + i] += Sample * Attack * Release * Note.Vel;
		}
	}

	// 마스터링: CPS-1 아케이드 특유의 맑고 단단한 톤(~5.0kHz 로우패스) + 소프트 리미터 + 심리스 제로크로싱
	CachedBGMPcm.SetNumUninitialized(TotalSamples);
	float LPState = 0.0f;
	constexpr float LPAlpha = 0.68f;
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

