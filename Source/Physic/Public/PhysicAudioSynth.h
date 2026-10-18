#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "PhysicAudioSynth.generated.h"

UENUM(BlueprintType)
enum class EPhysicSoundType : uint8
{
	Swing,
	PunchShatter,
	KickLaunch,
	ChainExplosion,
	ArmorCrack,
	UltimateShockwave,
	Jump,
	Dodge,
	MismatchStun,
	PlayerHurt,
	FeverStart
};

/**
 * 외부 오디오 파일 임포트 없이 16-bit PCM 파형(Square/Saw/Noise + Pitch Sweep)을
 * 실시간 합성하여 재생하는 프로시저럴 아케이드 사운드 신디사이저.
 */
UCLASS()
class PHYSIC_API UPhysicAudioSynth : public UObject
{
	GENERATED_BODY()

public:
	/** 지정한 효과음을 즉시 합성하여 2D 사운드로 재생합니다. */
	static void PlaySynthSound(const UObject* WorldContextObject, EPhysicSoundType SoundType, float PitchMultiplier = 1.0f);
};

