#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "Sound/SoundWaveProcedural.h"
#include "PhysicAudioSynth.generated.h"

/**
 * 오디오 렌더 스레드에서 직접 순환 PCM을 공급하는 무한 루프 전용 BGM 사운드 웨이브.
 * QueueAudio(SPSC) 경합이나 프레임 드랍 언더플로우 없이 영구적으로 끊김 없는 루프를 보장합니다.
 */
UCLASS()
class PHYSIC_API UPhysicLoopingBGMWave : public USoundWaveProcedural
{
	GENERATED_BODY()

public:
	UPhysicLoopingBGMWave(const FObjectInitializer& ObjectInitializer);

	virtual int32 OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples) override;

private:
	int32 ReadSampleCursor = 0;
};

UENUM(BlueprintType)
enum class EPhysicSoundType : uint8
{
	Swing,
	PunchKiai,
	KickKiai,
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
	/** 게임 시작 전 BGM 및 모든 기합·효과음 PCM 버퍼를 사전 합성·캐싱해 플레이 중 프레임 튐 방지 */
	static void PrewarmAudioCaches();

	/** 지정한 효과음을 즉시 합성하여 2D 사운드로 재생합니다. */
	static void PlaySynthSound(const UObject* WorldContextObject, EPhysicSoundType SoundType, float PitchMultiplier = 1.0f);

	/** 16마디(30초) 도장 아케이드 챌린지 BGM 스트리밍 루프를 시작·유지·덕킹·피버 가속합니다. */
	static void TickBGM(UWorld* World, bool bBGMEnabled, bool bFeverActive, bool bDuckVolume);

	/** 재생 중인 BGM 정지 및 리소스 정리 */
	static void StopBGM();

	/** 16마디 프로시저럴 BGM PCM 버퍼를 생성·캐싱해 반환합니다 (자동화 테스트 검증 가능). */
	static const TArray<int16>& GetOrBuildBGMLoopPCM(int32& OutSampleRate);
};

