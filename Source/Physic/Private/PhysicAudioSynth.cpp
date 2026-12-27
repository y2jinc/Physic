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

	// 2차 공명 포먼트 필터 (인간 성도 공명 F1/F2/F3 구현)
	struct FFormantResonator
	{
		float Y1 = 0.0f;
		float Y2 = 0.0f;

		float Process(float Input, float FreqHz, float BandwidthHz, float SampleRate)
		{
			const float R = FMath::Exp(-PI * BandwidthHz / SampleRate);
			const float C1 = 2.0f * R * FMath::Cos(2.0f * PI * FreqHz / SampleRate);
			const float C2 = -R * R;
			const float Gain = (1.0f - R) * FMath::Sqrt(FMath::Max(0.05f, 1.0f - 2.0f * R * FMath::Cos(2.0f * PI * FreqHz / SampleRate) + R * R));
			const float Out = Gain * Input + C1 * Y1 + C2 * Y2;
			Y2 = Y1;
			Y1 = Out;
			return Out;
		}
	};

	// 로젠버그(Rosenberg) 성대 펄스 파형: 기계적 사각파가 아닌 실제 성대 개폐(Glottal Pulse) 배음 구조
	float RosenbergGlottalPulse(float Phase01)
	{
		constexpr float OpenPhase = 0.52f;
		constexpr float ClosePhase = 0.16f;
		if (Phase01 < OpenPhase)
		{
			const float T = Phase01 / OpenPhase;
			return 0.5f * (1.0f - FMath::Cos(PI * T));
		}
		if (Phase01 < OpenPhase + ClosePhase)
		{
			const float T = (Phase01 - OpenPhase) / ClosePhase;
			return FMath::Cos(0.5f * PI * T);
		}
		return 0.0f;
	}

	// 주먹(하ッ!/흡!/핫!) & 발차기(이야압!/하앗!/호압!) 3종 변주 무도가 기합 음성 PCM 생성 및 캐싱
	const TArray<int16>& GetOrBuildKiaiPCM(bool bIsKick, int32 VariantIndex)
	{
		const int32 SafeVariant = ((VariantIndex % 3) + 3) % 3;
		const int32 CacheSlot = (bIsKick ? 3 : 0) + SafeVariant;
		static TArray<int16> KiaiCache[6];
		if (KiaiCache[CacheSlot].Num() > 0)
		{
			return KiaiCache[CacheSlot];
		}

		struct FKiaiVoiceSpec
		{
			float DurationSec;
			float F0Start;
			float F0Peak;
			float F0End;
			float F1Start;
			float F1End;
			float F2Start;
			float F2End;
			float F3Freq;
			float AspirationEnd;
			float GritAmount;
			float Volume;
		};

		// 0~2: 주먹 기합 ("하ッ!" / "흡!" / "핫!" — 짧고 폭발적인 단발 기합)
		// 3~5: 발차기 기합 ("이야압!" / "하앗!" / "호압!" — F2 글라이드가 살아있는 강렬한 무도 기합)
		static const FKiaiVoiceSpec Specs[6] = {
			// Punch 0: "하ッ!" (선명한 개방 모음 /a/)
			{ 0.165f, 178.0f, 212.0f, 132.0f, 700.0f, 740.0f, 1280.0f, 1180.0f, 2620.0f, 0.026f, 0.14f, 0.54f },
			// Punch 1: "흡!" (단단하고 묵직한 /ʌ/ 기합)
			{ 0.150f, 164.0f, 194.0f, 124.0f, 580.0f, 610.0f, 1120.0f, 1050.0f, 2520.0f, 0.024f, 0.16f, 0.54f },
			// Punch 2: "핫!" (날카롭게 치고 빠지는 기합)
			{ 0.172f, 188.0f, 224.0f, 138.0f, 730.0f, 760.0f, 1360.0f, 1240.0f, 2720.0f, 0.028f, 0.13f, 0.52f },

			// Kick 0: "이야압!" (F2: 1980 -> 1220Hz 글라이드로 '야-' 발음 재현!)
			{ 0.245f, 162.0f, 236.0f, 146.0f, 560.0f, 760.0f, 1980.0f, 1220.0f, 2680.0f, 0.030f, 0.17f, 0.58f },
			// Kick 1: "하앗!" (강렬하고 거친 스트리트 파이터 톤)
			{ 0.230f, 152.0f, 218.0f, 134.0f, 720.0f, 790.0f, 1340.0f, 1180.0f, 2600.0f, 0.032f, 0.19f, 0.58f },
			// Kick 2: "호압!" (F2: 920 -> 1280Hz '오아-' 힘찬 발차기 기합)
			{ 0.240f, 158.0f, 226.0f, 138.0f, 520.0f, 750.0f,  920.0f, 1280.0f, 2580.0f, 0.028f, 0.18f, 0.57f }
		};

		const FKiaiVoiceSpec& S = Specs[CacheSlot];
		constexpr int32 SampleRate = BGMSampleRate;
		const int32 NumSamples = FMath::Max(128, FMath::RoundToInt(S.DurationSec * SampleRate));

		TArray<int16>& OutPCM = KiaiCache[CacheSlot];
		OutPCM.SetNumUninitialized(NumSamples);

		FFormantResonator Res1, Res2, Res3, WhooshRes;
		float Phase01 = 0.0f;
		float SubPhase01 = 0.0f;
		float PrevGlottal = 0.0f;
		float PrevNoise = 0.0f;
		uint32 Rng = 0x9E3779B9u ^ (static_cast<uint32>(CacheSlot + 1) * 0x85EBCA6Bu);

		for (int32 i = 0; i < NumSamples; ++i)
		{
			const float T = static_cast<float>(i) / static_cast<float>(SampleRate);
			const float P = static_cast<float>(i) / static_cast<float>(NumSamples);

			// 성대 피치 궤적: 초반 힘차게 상승(Peak ~ 28%) 후 격파 순간 묵직하게 하강
			float F0 = S.F0Start;
			if (P < 0.28f)
			{
				const float Up = P / 0.28f;
				F0 = FMath::Lerp(S.F0Start, S.F0Peak, FMath::Sin(Up * PI * 0.5f));
			}
			else
			{
				const float Down = (P - 0.28f) / 0.72f;
				F0 = FMath::Lerp(S.F0Peak, S.F0End, FMath::Pow(Down, 1.35f));
			}

			// 자연스러운 인간 성대 미세 지터(Jitter) 및 거친 호흡 노이즈
			Rng = Rng * 1664525u + 1013904223u;
			const float WhiteNoise = (static_cast<float>(Rng & 0xFFFFu) / 32768.0f) - 1.0f;
			const float BreathNoise = WhiteNoise - PrevNoise * 0.35f;
			PrevNoise = WhiteNoise;

			const float Jitter = 1.0f + WhiteNoise * 0.016f;
			Phase01 += (F0 * Jitter) / static_cast<float>(SampleRate);
			if (Phase01 >= 1.0f) { Phase01 -= FMath::FloorToFloat(Phase01); }

			SubPhase01 += (F0 * 0.5f) / static_cast<float>(SampleRate);
			if (SubPhase01 >= 1.0f) { SubPhase01 -= FMath::FloorToFloat(SubPhase01); }

			// 로젠버그 성대 펄스 미분(Radiation characteristic) + 흉성(Subharmonic) 거친 질감
			const float Glottal = RosenbergGlottalPulse(Phase01);
			const float GlottalDeriv = (Glottal - PrevGlottal) * 3.8f;
			PrevGlottal = Glottal;

			const float ChestGrit = (RosenbergGlottalPulse(SubPhase01) - 0.35f) * S.GritAmount;

			// 초반 기식음('ㅎ' 폭발 호흡) -> 성대 발성('아/야') -> 날카로운 성문 폐쇄('ッ!')
			const float AspEnv = FMath::Exp(-T / FMath::Max(0.008f, S.AspirationEnd)) * 0.72f;
			const float VoiceAttack = FMath::Clamp((T - 0.007f) / 0.016f, 0.0f, 1.0f);
			const float VoiceRelease = FMath::Clamp((S.DurationSec - T) / (bIsKick ? 0.032f : 0.022f), 0.0f, 1.0f);
			const float VoiceEnv = VoiceAttack * FMath::Pow(VoiceRelease, 1.25f);

			const float VocalSource = (GlottalDeriv + ChestGrit) * VoiceEnv + BreathNoise * (AspEnv + 0.14f * VoiceEnv);

			// 포먼트 글라이드 (초반 48ms 동안 F1/F2가 자연스럽게 이동하여 '야/아/오아' 모음 형성)
			const float GlideT = FMath::Clamp(T / (bIsKick ? 0.068f : 0.042f), 0.0f, 1.0f);
			const float CurF1 = FMath::Lerp(S.F1Start, S.F1End, GlideT);
			const float CurF2 = FMath::Lerp(S.F2Start, S.F2End, GlideT);

			const float OutF1 = Res1.Process(VocalSource, CurF1, 95.0f, static_cast<float>(SampleRate));
			const float OutF2 = Res2.Process(VocalSource, CurF2, 120.0f, static_cast<float>(SampleRate));
			const float OutF3 = Res3.Process(VocalSource, S.F3Freq, 185.0f, static_cast<float>(SampleRate));

			// 주먹/발이 공기를 가르는 짧은 풍절음(기계음 0, 순수 필터링 노이즈)
			const float WhooshEnv = FMath::Sin(FMath::Clamp(P * 2.2f, 0.0f, 1.0f) * PI) * 0.20f;
			const float Whoosh = WhooshRes.Process(WhiteNoise, bIsKick ? 340.0f : 520.0f, 240.0f, static_cast<float>(SampleRate)) * WhooshEnv;

			const float VoiceMix = (OutF1 * 1.15f + OutF2 * 0.95f + OutF3 * 0.55f) + Whoosh;
			const float SoftLimited = static_cast<float>(std::tanh(static_cast<double>(VoiceMix) * 1.65)) * S.Volume;
			OutPCM[i] = static_cast<int16>(FMath::Clamp(FMath::RoundToInt(SoftLimited * 32000.0f), -32767, 32767));
		}

		return OutPCM;
	}

	int32 GPunchKiaiCounter = 0;
	int32 GKickKiaiCounter = 0;

	constexpr int32 SFXWavePoolSize = 16;
	TStrongObjectPtr<USoundWaveProcedural> GSFXWavePool[SFXWavePoolSize];
	int32 GSFXWavePoolCursor = 0;

	USoundWaveProcedural* AcquirePooledSFXWave()
	{
		const int32 Slot = (GSFXWavePoolCursor++) % SFXWavePoolSize;
		USoundWaveProcedural* Wave = GSFXWavePool[Slot].Get();
		if (!Wave || !IsValid(Wave))
		{
			Wave = NewObject<USoundWaveProcedural>(GetTransientPackage());
			if (Wave)
			{
				Wave->SetSampleRate(BGMSampleRate);
				Wave->NumChannels = 1;
				Wave->SoundGroup = SOUNDGROUP_Effects;
				Wave->bLooping = false;
				GSFXWavePool[Slot].Reset(Wave);
			}
		}
		return Wave;
	}

	// 일반 효과음(EPhysicSoundType) PCM 캐시 — 매 타격마다 삼각함수 합성 반복에 의한 Wasm 프레임 튐 제거
	const TArray<int16>& GetOrBuildSynthSFXPCM(EPhysicSoundType SoundType)
	{
		const int32 Slot = static_cast<int32>(SoundType);
		static TArray<int16> SFXCache[16];
		if (Slot >= 0 && Slot < 16 && SFXCache[Slot].Num() > 0)
		{
			return SFXCache[Slot];
		}

		constexpr int32 SampleRate = BGMSampleRate;
		float Duration = 0.14f;
		float StartFreq = 260.0f;
		float EndFreq = 80.0f;
		float NoiseMix = 0.25f;
		float Volume = 0.42f;
		bool bDualTone = false;

		switch (SoundType)
		{
		case EPhysicSoundType::Swing:             Duration = 0.07f; StartFreq = 420.0f; EndFreq = 160.0f; NoiseMix = 0.45f; Volume = 0.22f; break;
		case EPhysicSoundType::PunchShatter:      Duration = 0.16f; StartFreq = 220.0f; EndFreq = 55.0f;  NoiseMix = 0.65f; Volume = 0.48f; break;
		case EPhysicSoundType::KickLaunch:        Duration = 0.20f; StartFreq = 160.0f; EndFreq = 580.0f; NoiseMix = 0.30f; Volume = 0.50f; bDualTone = true; break;
		case EPhysicSoundType::ChainExplosion:    Duration = 0.18f; StartFreq = 320.0f; EndFreq = 95.0f;  NoiseMix = 0.55f; Volume = 0.52f; bDualTone = true; break;
		case EPhysicSoundType::ArmorCrack:        Duration = 0.15f; StartFreq = 520.0f; EndFreq = 180.0f; NoiseMix = 0.40f; Volume = 0.48f; bDualTone = true; break;
		case EPhysicSoundType::UltimateShockwave: Duration = 0.42f; StartFreq = 480.0f; EndFreq = 48.0f;  NoiseMix = 0.50f; Volume = 0.60f; bDualTone = true; break;
		case EPhysicSoundType::Jump:              Duration = 0.11f; StartFreq = 240.0f; EndFreq = 540.0f; NoiseMix = 0.05f; Volume = 0.28f; break;
		case EPhysicSoundType::Dodge:             Duration = 0.12f; StartFreq = 620.0f; EndFreq = 260.0f; NoiseMix = 0.35f; Volume = 0.32f; break;
		case EPhysicSoundType::MismatchStun:      Duration = 0.22f; StartFreq = 150.0f; EndFreq = 90.0f;  NoiseMix = 0.20f; Volume = 0.45f; break;
		case EPhysicSoundType::PlayerHurt:        Duration = 0.28f; StartFreq = 190.0f; EndFreq = 52.0f;  NoiseMix = 0.60f; Volume = 0.55f; break;
		case EPhysicSoundType::FeverStart:        Duration = 0.36f; StartFreq = 330.0f; EndFreq = 880.0f; NoiseMix = 0.12f; Volume = 0.52f; bDualTone = true; break;
		default: break;
		}

		const int32 NumSamples = FMath::Max(64, FMath::RoundToInt(Duration * SampleRate));
		TArray<int16>& OutPCM = SFXCache[FMath::Clamp(Slot, 0, 15)];
		OutPCM.SetNumUninitialized(NumSamples);

		float Phase = 0.0f;
		float Phase2 = 0.0f;
		uint32 RngState = 0x13579BDFu ^ (static_cast<uint32>(Slot + 1) * 0x9E3779B1u);

		for (int32 i = 0; i < NumSamples; ++i)
		{
			const float Progress = static_cast<float>(i) / static_cast<float>(NumSamples);
			const float Envelope = FMath::Pow(1.0f - Progress, 1.35f);
			const float CurFreq = FMath::Lerp(StartFreq, EndFreq, Progress);

			Phase += (CurFreq * 2.0f * PI) / static_cast<float>(SampleRate);
			Phase2 += (CurFreq * 1.5f * 2.0f * PI) / static_cast<float>(SampleRate);

			const float Tone1 = (FMath::Sin(Phase) >= 0.0f ? 0.65f : -0.65f) + 0.35f * FMath::Sin(Phase);
			const float Tone2 = bDualTone ? (0.5f * FMath::Sin(Phase2)) : 0.0f;

			RngState = RngState * 1664525u + 1013904223u;
			const float Noise = (static_cast<float>(RngState & 0xFFFFu) / 32768.0f) - 1.0f;

			const float Mixed = FMath::Lerp(Tone1 + Tone2, Noise, NoiseMix) * Envelope * Volume;
			OutPCM[i] = static_cast<int16>(FMath::Clamp(FMath::RoundToInt(Mixed * 32000.0f), -32767, 32767));
		}

		return OutPCM;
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

void UPhysicAudioSynth::PrewarmAudioCaches()
{
	int32 SampleRate = BGMSampleRate;
	GetOrBuildBGMLoopPCM(SampleRate);

	for (int32 v = 0; v < 3; ++v)
	{
		GetOrBuildKiaiPCM(false, v);
		GetOrBuildKiaiPCM(true, v);
	}

	const EPhysicSoundType AllTypes[] = {
		EPhysicSoundType::Swing,
		EPhysicSoundType::PunchShatter,
		EPhysicSoundType::KickLaunch,
		EPhysicSoundType::ChainExplosion,
		EPhysicSoundType::ArmorCrack,
		EPhysicSoundType::UltimateShockwave,
		EPhysicSoundType::Jump,
		EPhysicSoundType::Dodge,
		EPhysicSoundType::MismatchStun,
		EPhysicSoundType::PlayerHurt,
		EPhysicSoundType::FeverStart
	};
	for (EPhysicSoundType T : AllTypes)
	{
		GetOrBuildSynthSFXPCM(T);
	}

	// 효과음 링 풀 16개 사전 할당 (플레이 중 NewObject/GC 스파이크 0)
	for (int32 i = 0; i < SFXWavePoolSize; ++i)
	{
		AcquirePooledSFXWave();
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

	const TArray<int16>* PCMToPlay = nullptr;
	float PlayPitch = FMath::Clamp(PitchMultiplier, 0.75f, 2.2f);
	if (SoundType == EPhysicSoundType::PunchKiai || SoundType == EPhysicSoundType::KickKiai)
	{
		const bool bIsKick = (SoundType == EPhysicSoundType::KickKiai);
		const int32 Variant = bIsKick ? (GKickKiaiCounter++ % 3) : (GPunchKiaiCounter++ % 3);
		PCMToPlay = &GetOrBuildKiaiPCM(bIsKick, Variant);
		PlayPitch = FMath::Clamp(PitchMultiplier, 0.88f, 1.14f);
	}
	else
	{
		PCMToPlay = &GetOrBuildSynthSFXPCM(SoundType);
	}

	if (!PCMToPlay || PCMToPlay->Num() <= 0)
	{
		return;
	}

	USoundWaveProcedural* SynthWave = AcquirePooledSFXWave();
	if (!SynthWave)
	{
		return;
	}

	SynthWave->ResetAudio();
	SynthWave->SetSampleRate(BGMSampleRate);
	SynthWave->NumChannels = 1;
	SynthWave->Duration = static_cast<float>(PCMToPlay->Num()) / static_cast<float>(BGMSampleRate);
	SynthWave->SoundGroup = SOUNDGROUP_Effects;
	SynthWave->bLooping = false;
	SynthWave->QueueAudio(reinterpret_cast<const uint8*>(PCMToPlay->GetData()), PCMToPlay->Num() * sizeof(int16));

	UGameplayStatics::PlaySound2D(World, SynthWave, 1.0f, PlayPitch);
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
	// "Warrior's Stride" — 132 BPM, 32마디(58.19초 / 1,283,072 샘플) 심리스 무한 루프 아케이드 BGM
	// - 정확한 정수 스텝 샘플(2506 samples/step) + 원형 랩어라운드 믹싱 + 연속 로우패스 프리롤로 루프 이음새 0
	// - 구성: A(영웅 팡파르 8마디) -> B(그루브 전개 8마디) -> C(2성부 후렴 8마디) -> D(브릿지 & 자연스러운 턴어라운드 8마디) -> A
	// - 화성 정리: 모든 A7 코드 바의 워킹 베이스를 C#(37)로 정정해 불협 제거, 멜로디는 따뜻한 중·고음역(65~81) 유지
	// =========================================================================
	constexpr int32 NumBars = 32;
	constexpr int32 StepsPerBar = 16;
	constexpr int32 TotalSteps = NumBars * StepsPerBar;      // 512 steps
	constexpr int32 SamplesPerStep = 2506;                   // 2506 / 22050 = 0.1136508s (~131.98 BPM)
	constexpr double StepSec = static_cast<double>(SamplesPerStep) / static_cast<double>(BGMSampleRate);
	constexpr int32 TotalSamples = TotalSteps * SamplesPerStep; // 1,283,072 samples (정확한 정수 배수)

	TArray<float> MixBuffer;
	MixBuffer.Init(0.0f, TotalSamples);
	TArray<float> LeadBuffer;
	LeadBuffer.Init(0.0f, TotalSamples);

	auto AddWrap = [&MixBuffer, TotalSamples](int32 Index, float Value)
	{
		MixBuffer[Index % TotalSamples] += Value;
	};
	auto AddLeadWrap = [&LeadBuffer, TotalSamples](int32 Index, float Value)
	{
		LeadBuffer[Index % TotalSamples] += Value;
	};

	// 32마디 D Minor / Harmonic Minor 히로익 격투 코드 진행 (전 마디 불협 0)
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
		{ 33, 40, 37, { 45, 49, 52 } }, // A7: C#(37) -> D(38) 자연 해결
		{ 38, 45, 40, { 50, 53, 57 } },
		{ 36, 43, 38, { 48, 52, 55 } },
		{ 34, 41, 36, { 46, 50, 53 } },
		{ 36, 43, 38, { 48, 52, 55 } },

		// [Section B: Bars 8-15 — Martial Groove & Call-Response] Dm -> Dm -> Gm -> A7 | Dm -> C -> Bb -> A7
		{ 38, 45, 41, { 50, 53, 57 } },
		{ 38, 45, 40, { 50, 53, 57 } },
		{ 43, 50, 41, { 55, 58, 62 } },
		{ 33, 40, 37, { 45, 49, 52 } },
		{ 38, 45, 40, { 50, 53, 57 } },
		{ 36, 43, 38, { 48, 52, 55 } },
		{ 34, 41, 36, { 46, 50, 53 } },
		{ 33, 40, 37, { 45, 49, 52 } },

		// [Section C: Bars 16-23 — Soaring Fighting Spirit Chorus] Bb -> C -> Dm -> F | Gm -> Am -> Bb -> A7
		{ 34, 41, 36, { 46, 50, 53 } },
		{ 36, 43, 38, { 48, 52, 55 } },
		{ 38, 45, 41, { 50, 53, 57 } },
		{ 41, 48, 43, { 53, 57, 60 } },
		{ 43, 50, 45, { 55, 58, 62 } },
		{ 33, 40, 36, { 45, 48, 52 } }, // Am: C(36) 화성 일치
		{ 34, 41, 36, { 46, 50, 53 } },
		{ 33, 40, 37, { 45, 49, 52 } },

		// [Section D: Bars 24-31 — Driving Bridge & Seamless Turnaround into Bar 0 Dm]
		// Gm -> C -> F -> Dm | Bb -> Gm -> A7 -> A7 (C#37 -> D38 완벽 순환!)
		{ 43, 50, 41, { 55, 58, 62 } },
		{ 36, 43, 38, { 48, 52, 55 } },
		{ 41, 48, 43, { 53, 57, 60 } },
		{ 38, 45, 40, { 50, 53, 57 } },
		{ 34, 41, 36, { 46, 50, 53 } },
		{ 43, 50, 45, { 55, 58, 62 } },
		{ 33, 40, 37, { 45, 49, 52 } },
		{ 33, 40, 37, { 45, 49, 52 } }
	};

	struct FWarriorNote
	{
		int32 Step;
		int32 LenSteps;
		int32 Midi;
		int32 HarmMidi; // 코러스/브릿지 2성부 브라스 하모니
		float Vel;
	};

	const FWarriorNote Melody[] = {
		// [Section A: Bars 0-7 — 당당하고 시원한 무도 팡파르 훅]
		{   0, 4, 69, 0, 0.94f }, {   4, 2, 65, 0, 0.86f }, {   6, 2, 69, 0, 0.90f }, {   8, 6, 74, 0, 0.98f }, {  14, 2, 72, 0, 0.85f },
		{  16, 4, 72, 0, 0.92f }, {  20, 2, 67, 0, 0.86f }, {  22, 2, 72, 0, 0.88f }, {  24, 6, 76, 0, 0.96f }, {  30, 2, 74, 0, 0.85f },
		{  32, 4, 74, 0, 0.94f }, {  36, 2, 70, 0, 0.86f }, {  38, 2, 74, 0, 0.90f }, {  40, 4, 77, 0, 0.96f }, {  44, 4, 74, 0, 0.88f },
		{  48, 6, 73, 0, 0.92f }, {  54, 2, 69, 0, 0.84f }, {  56, 6, 73, 0, 0.90f },

		{  64, 4, 69, 0, 0.94f }, {  68, 2, 65, 0, 0.86f }, {  70, 2, 69, 0, 0.90f }, {  72, 6, 74, 0, 0.98f }, {  78, 2, 76, 0, 0.88f },
		{  80, 4, 76, 0, 0.94f }, {  84, 2, 72, 0, 0.86f }, {  86, 2, 76, 0, 0.90f }, {  88, 6, 79, 0, 0.98f }, {  94, 2, 77, 0, 0.88f },
		{  96, 4, 77, 0, 0.94f }, { 100, 4, 74, 0, 0.90f }, { 104, 4, 70, 0, 0.88f }, { 108, 4, 74, 0, 0.90f },
		{ 112, 8, 76, 72, 0.96f }, { 120, 4, 72, 67, 0.88f }, { 124, 4, 76, 72, 0.90f },

		// [Section B: Bars 8-15 — 리듬감 있는 스텝 & 콜앤리스폰스]
		{ 128, 2, 74, 0, 0.92f }, { 130, 2, 74, 0, 0.86f }, { 132, 4, 69, 0, 0.90f }, { 136, 4, 72, 0, 0.90f }, { 140, 4, 74, 0, 0.92f },
		{ 144, 6, 77, 0, 0.96f }, { 150, 2, 76, 0, 0.86f }, { 152, 4, 74, 0, 0.90f },
		{ 160, 2, 74, 0, 0.92f }, { 162, 2, 74, 0, 0.86f }, { 164, 4, 70, 0, 0.90f }, { 168, 4, 74, 0, 0.92f }, { 172, 4, 77, 0, 0.94f },
		{ 176, 6, 76, 0, 0.94f }, { 182, 2, 73, 0, 0.86f }, { 184, 6, 69, 0, 0.88f },

		{ 192, 4, 74, 0, 0.92f }, { 196, 2, 72, 0, 0.86f }, { 198, 2, 69, 0, 0.84f }, { 200, 4, 72, 0, 0.90f }, { 204, 4, 74, 0, 0.92f },
		{ 208, 4, 76, 0, 0.94f }, { 212, 2, 74, 0, 0.86f }, { 214, 2, 72, 0, 0.86f }, { 216, 6, 76, 0, 0.94f },
		{ 224, 4, 77, 0, 0.94f }, { 228, 4, 74, 0, 0.90f }, { 232, 4, 70, 0, 0.88f }, { 236, 4, 74, 0, 0.90f },
		{ 240, 8, 73, 69, 0.94f }, { 248, 4, 76, 73, 0.92f }, { 252, 4, 73, 69, 0.88f },

		// [Section C: Bars 16-23 — 영웅적으로 솟아오르는 코러스 (2성부 브라스 하모니)]
		{ 256, 6, 77, 74, 0.98f }, { 262, 2, 74, 70, 0.88f }, { 264, 4, 77, 74, 0.94f }, { 268, 4, 81, 77, 0.96f },
		{ 272, 6, 79, 76, 0.96f }, { 278, 2, 76, 72, 0.88f }, { 280, 6, 79, 76, 0.94f },
		{ 288, 6, 81, 77, 0.98f }, { 294, 2, 77, 74, 0.90f }, { 296, 4, 74, 69, 0.92f }, { 300, 4, 77, 74, 0.92f },
		{ 304, 6, 81, 77, 0.96f }, { 310, 2, 79, 76, 0.90f }, { 312, 6, 77, 72, 0.92f },

		{ 320, 4, 79, 74, 0.94f }, { 324, 4, 77, 74, 0.92f }, { 328, 4, 74, 70, 0.92f }, { 332, 4, 70, 67, 0.88f },
		{ 336, 4, 76, 72, 0.94f }, { 340, 4, 74, 69, 0.90f }, { 344, 6, 72, 69, 0.90f },
		{ 352, 4, 74, 70, 0.94f }, { 356, 4, 77, 74, 0.96f }, { 360, 4, 79, 74, 0.96f }, { 364, 4, 81, 77, 0.98f },
		{ 368, 8, 81, 76, 0.98f }, { 376, 4, 76, 73, 0.92f }, { 380, 4, 73, 69, 0.88f },

		// [Section D: Bars 24-31 — 추진력 있는 브릿지 & Bar 0으로 자연스럽게 이어지는 픽업 턴어라운드]
		{ 384, 6, 79, 74, 0.94f }, { 390, 2, 77, 74, 0.86f }, { 392, 4, 74, 70, 0.90f }, { 396, 4, 77, 74, 0.92f },
		{ 400, 6, 76, 72, 0.94f }, { 406, 2, 72, 67, 0.86f }, { 408, 6, 76, 72, 0.92f },
		{ 416, 6, 77, 72, 0.94f }, { 422, 2, 74, 69, 0.88f }, { 424, 4, 72, 69, 0.90f }, { 428, 4, 77, 72, 0.92f },
		{ 432, 6, 74, 69, 0.94f }, { 438, 2, 72, 69, 0.86f }, { 440, 6, 69, 65, 0.90f },

		{ 448, 4, 70, 65, 0.92f }, { 452, 4, 74, 70, 0.94f }, { 456, 6, 77, 74, 0.96f }, { 462, 2, 74, 70, 0.88f },
		{ 464, 4, 74, 70, 0.94f }, { 468, 4, 77, 74, 0.94f }, { 472, 6, 79, 74, 0.96f },
		{ 480, 6, 76, 73, 0.96f }, { 486, 2, 73, 69, 0.88f }, { 488, 6, 76, 73, 0.94f },
		// Bar 31: A7에서 자연스럽게 상승 픽업(E5 -> C#5 -> E5 -> A4)으로 Bar 0 첫 음(69)에 매끄럽게 안착!
		{ 496, 6, 73, 69, 0.94f }, { 502, 2, 69, 0, 0.86f }, { 504, 4, 73, 69, 0.92f }, { 508, 2, 67, 0, 0.86f }, { 510, 2, 69, 0, 0.90f }
	};

	uint32 NoiseRng = 0x51A7F329u;
	auto NextNoise = [&NoiseRng]() -> float
	{
		NoiseRng = NoiseRng * 1664525u + 1013904223u;
		return (static_cast<float>(NoiseRng & 0xFFFFu) / 32768.0f) - 1.0f;
	};

	// 스텝 기반 아케이드 드럼 + 펑키 베이스 + 브라스 스탭 (모든 테일을 원형 랩어라운드로 믹싱!)
	for (int32 Step = 0; Step < TotalSteps; ++Step)
	{
		const int32 Bar = Step / StepsPerBar;
		const int32 LocalStep = Step % StepsPerBar;
		const int32 StartSample = Step * SamplesPerStep;
		const bool bIsChorus = (Bar >= 16 && Bar < 24);
		const bool bIsBridge = (Bar >= 24);
		const bool bIsSectionStart = (LocalStep == 0) && (Bar == 0 || Bar == 8 || Bar == 16 || Bar == 24);
		const bool bIsSectionFill = (Bar == 7 || Bar == 15 || Bar == 23 || Bar == 31) && (LocalStep >= 12);

		// 1) 섹션 시작 크래시 심벌 (부드러운 4ms 어택으로 루프 회귀 시 튀지 않고 시원하게 열림)
		if (bIsSectionStart)
		{
			const int32 CrashSamples = static_cast<int32>(0.52f * BGMSampleRate);
			const float CrashVel = (Bar == 16) ? 0.10f : 0.082f;
			float PrevN = 0.0f;
			for (int32 i = 0; i < CrashSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float Attack = FMath::Clamp(T / 0.004f, 0.0f, 1.0f);
				const float N = NextNoise();
				const float HP = N - PrevN * 0.75f;
				PrevN = N;
				AddWrap(StartSample + i, HP * Attack * FMath::Exp(-T * 6.0f) * CrashVel);
			}
		}

		// 2) 아케이드 록 킥
		const bool bKick = (LocalStep == 0 || LocalStep == 8 || (LocalStep == 14 && (Bar % 2 == 1))) && !bIsSectionFill;
		if (bKick)
		{
			const float Vel = (LocalStep == 0 || LocalStep == 8) ? 0.32f : 0.22f;
			const int32 KickSamples = static_cast<int32>(0.12f * BGMSampleRate);
			float Phase = 0.0f;
			for (int32 i = 0; i < KickSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float Freq = 48.0f + 112.0f * FMath::Exp(-T * 42.0f);
				Phase += (Freq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				AddWrap(StartSample + i, FMath::Sin(Phase) * FMath::Exp(-T * 22.0f) * Vel);
			}
		}

		// 3) 펀치감 있는 CPS 아케이드 스네어
		const bool bSnare = (!bIsSectionFill && (LocalStep == 4 || LocalStep == 12))
			|| (bIsSectionFill && (LocalStep == 12 || LocalStep == 14));
		if (bSnare)
		{
			const float Vel = bIsChorus ? 0.22f : 0.19f;
			const int32 SnareSamples = static_cast<int32>(0.11f * BGMSampleRate);
			float BodyPhase = 0.0f;
			float PrevN = 0.0f;
			for (int32 i = 0; i < SnareSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float BodyFreq = 195.0f + 48.0f * FMath::Exp(-T * 40.0f);
				BodyPhase += (BodyFreq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				const float Body = FMath::Sin(BodyPhase) * FMath::Exp(-T * 30.0f) * 0.48f;
				const float N = NextNoise();
				const float Snap = (N - PrevN * 0.32f) * FMath::Exp(-T * 22.0f) * 0.52f;
				PrevN = N;
				AddWrap(StartSample + i, (Body + Snap) * Vel);
			}
		}

		// 4) 8마디 전환 로우 탐 히트 (테일이 다음 섹션 첫 박까지 원형 랩어라운드로 자연스럽게 이어짐!)
		if (bIsSectionFill && (LocalStep == 13 || LocalStep == 15))
		{
			const float TomFreqBase = (LocalStep == 13) ? 165.0f : 124.0f;
			const int32 TomSamples = static_cast<int32>(0.12f * BGMSampleRate);
			float Phase = 0.0f;
			for (int32 i = 0; i < TomSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float Freq = TomFreqBase * (0.72f + 0.44f * FMath::Exp(-T * 24.0f));
				Phase += (Freq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				AddWrap(StartSample + i, FMath::Sin(Phase) * FMath::Exp(-T * 18.0f) * 0.24f);
			}
		}

		// 5) 깔끔한 8분음표 하이햇
		if ((LocalStep % 2) == 0 && !bIsSectionFill)
		{
			const float Vel = (LocalStep % 4 == 2) ? 0.042f : 0.022f;
			const int32 HatSamples = static_cast<int32>(0.022f * BGMSampleRate);
			float PrevN = 0.0f;
			for (int32 i = 0; i < HatSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				const float N = NextNoise();
				const float HP = N - PrevN;
				PrevN = N;
				AddWrap(StartSample + i, HP * FMath::Exp(-T * 140.0f) * Vel);
			}
		}

		// 6) 펑키 아케이드 일렉트릭 베이스 (섹션별 미세 리듬 변주로 반복 피로감 제거)
		const bool bBassHit = bIsBridge
			? (LocalStep == 0 || LocalStep == 3 || LocalStep == 6 || LocalStep == 8 || LocalStep == 10 || LocalStep == 12 || LocalStep == 14)
			: (LocalStep == 0 || LocalStep == 2 || LocalStep == 6 || LocalStep == 8 || LocalStep == 10 || LocalStep == 12 || LocalStep == 14);
		if (bBassHit)
		{
			int32 BassMidi = Bars[Bar].BassRoot;
			if (LocalStep == 2 || LocalStep == 3 || LocalStep == 10)
			{
				BassMidi = Bars[Bar].BassRoot + 12;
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
			const float BassVel = (LocalStep == 0 || LocalStep == 8) ? 0.28f : 0.20f;
			const float NoteDur = (LocalStep == 2 || LocalStep == 3 || LocalStep == 10) ? static_cast<float>(StepSec * 1.12) : static_cast<float>(StepSec * 1.60);
			const int32 BassSamples = FMath::RoundToInt(NoteDur * BGMSampleRate);

			float Phase = 0.0f;
			for (int32 i = 0; i < BassSamples; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
				Phase += (BassFreq * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				const float Attack = FMath::Clamp(T / 0.005f, 0.0f, 1.0f);
				const float Release = FMath::Clamp((NoteDur - T) / 0.018f, 0.0f, 1.0f);
				const float Pluck = 0.58f + 0.42f * FMath::Exp(-T * 14.0f);
				const float Wave = 0.52f * SoftTriangle(Phase) + 0.34f * FMath::Sin(Phase) + 0.14f * FMath::Exp(-T * 18.0f) * FMath::Sin(Phase * 2.0f);
				AddWrap(StartSample + i, Wave * Attack * Release * Pluck * BassVel);
			}
		}

		// 7) 콜앤리스폰스 브라스 히트 스탭 (섹션 B/D에서는 한 박 덜어 호흡감 확보)
		const bool bBrassHit = (!bIsSectionFill) && (
			(LocalStep == 0) ||
			(LocalStep == 6) ||
			(LocalStep == 12 && (Bar < 8 || bIsChorus))
		);
		if (bBrassHit)
		{
			const float HitDur = (LocalStep == 0) ? static_cast<float>(StepSec * 2.5) : static_cast<float>(StepSec * 1.55);
			const int32 HitSamples = FMath::RoundToInt(HitDur * BGMSampleRate);
			const float HitVel = bIsChorus ? 0.105f : 0.082f;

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
				const float Bright = 0.44f + 0.52f * FMath::Exp(-T * 8.0f);

				float Sum = 0.0f;
				for (int32 n = 0; n < 3; ++n)
				{
					Phases[n] += (Freqs[n] * 2.0f * PI) / static_cast<float>(BGMSampleRate);
					Sum += SmoothArcadeBrass(Phases[n], Bright);
				}
				AddWrap(StartSample + i, (Sum * 0.33f) * Attack * Release * HitVel);
			}
		}
	}

	// 8) 메인 히로익 브라스 리드 (원형 랩어라운드 + 점8분음표 은은한 아케이드 에코로 자연스러운 공간감·이음새)
	for (const FWarriorNote& Note : Melody)
	{
		const int32 StartSample = Note.Step * SamplesPerStep;
		const float NoteDur = static_cast<float>(Note.LenSteps * StepSec * 0.90);
		const int32 NoteSamples = FMath::RoundToInt(NoteDur * BGMSampleRate);
		const float BaseFreq = MidiToFreq(Note.Midi);
		const bool bHasHarm = (Note.HarmMidi > 0);
		const float HarmFreq = bHasHarm ? MidiToFreq(Note.HarmMidi) : 0.0f;

		float Phase = 0.0f;
		float HarmPhase = 0.0f;
		for (int32 i = 0; i < NoteSamples; ++i)
		{
			const float T = static_cast<float>(i) / static_cast<float>(BGMSampleRate);
			const float Vib = FMath::Clamp((T - 0.09f) / 0.14f, 0.0f, 1.0f) * 0.0040f;
			const float VibMult = 1.0f + Vib * FMath::Sin(2.0f * PI * 5.4f * T);

			Phase += (BaseFreq * VibMult * 2.0f * PI) / static_cast<float>(BGMSampleRate);
			const float Attack = FMath::Clamp(T / 0.015f, 0.0f, 1.0f);
			const float Release = FMath::Clamp((NoteDur - T) / 0.038f, 0.0f, 1.0f);
			const float Bright = 0.58f + 0.36f * FMath::Exp(-T * 6.5f);

			float Sample = SmoothArcadeBrass(Phase, Bright) * 0.21f;
			if (bHasHarm)
			{
				HarmPhase += (HarmFreq * VibMult * 2.0f * PI) / static_cast<float>(BGMSampleRate);
				Sample += SmoothRetroPulse25(HarmPhase) * 0.080f;
			}

			AddLeadWrap(StartSample + i, Sample * Attack * Release * Note.Vel);
		}
	}

	// 리드 + 점8분음표(3스텝) 은은한 원형 에코 합성 (Bar 31 끝 잔향이 Bar 0으로 자연스럽게 흘러감)
	const int32 EchoDelaySamples = 3 * SamplesPerStep;
	for (int32 i = 0; i < TotalSamples; ++i)
	{
		const int32 EchoSrc = (i + TotalSamples - EchoDelaySamples) % TotalSamples;
		MixBuffer[i] += LeadBuffer[i] + LeadBuffer[EchoSrc] * 0.14f;
	}

	// 마스터링: 연속 상태 프리롤 로우패스 + 소프트 리미터 (경계 페이드 딥 제거 -> 클릭/끊김 0의 완벽 심리스 루프!)
	CachedBGMPcm.SetNumUninitialized(TotalSamples);
	float LPState = 0.0f;
	constexpr float LPAlpha = 0.65f;
	constexpr int32 PreRollSamples = 256;
	for (int32 k = TotalSamples - PreRollSamples; k < TotalSamples; ++k)
	{
		LPState += LPAlpha * (MixBuffer[k] - LPState);
	}

	for (int32 i = 0; i < TotalSamples; ++i)
	{
		LPState += LPAlpha * (MixBuffer[i] - LPState);
		const float Sample = static_cast<float>(std::tanh(static_cast<double>(LPState) * 1.12)) * 0.74f;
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

	// 피버 타임(약간의 피치/에너지 상승) & 일시정지/타이틀/게임오버(부드러운 볼륨 덕킹) 동적 보간
	// (WebAudio -3dB 헤드룸 환경에서도 명확히 들리도록 기본 음량 보강)
	const float TargetVolume = bDuckVolume ? 0.16f : (bFeverActive ? 0.38f : 0.32f);
	const float TargetPitch = bDuckVolume ? 0.98f : (bFeverActive ? 1.045f : 1.0f);
	GBGMCurrentVolume = FMath::Lerp(GBGMCurrentVolume, TargetVolume, 0.12f);
	GBGMCurrentPitch = FMath::Lerp(GBGMCurrentPitch, TargetPitch, 0.10f);

	AudioComp->SetVolumeMultiplier(GBGMCurrentVolume);
	AudioComp->SetPitchMultiplier(GBGMCurrentPitch);
}

