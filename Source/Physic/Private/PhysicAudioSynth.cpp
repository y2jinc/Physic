#include "PhysicAudioSynth.h"
#include "Sound/SoundWaveProcedural.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"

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

