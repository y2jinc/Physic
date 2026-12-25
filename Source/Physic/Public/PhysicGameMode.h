#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "PhysicGameMode.generated.h"

class APhysicStageScenery;
class AObjectWaveSpawner;

/**
 * 2D 횡스크롤 물리 격파 액션(Physic Smasher) 메인 게임 모드.
 * 어떤 맵에서 실행하든 자동으로 무대 배경/바닥(APhysicStageScenery), 웨이브 스포너(AObjectWaveSpawner),
 * 파편 풀(UFragmentPoolSubsystem) 및 좌측 앵커 플레이어를 구성하여 즉시 플레이 가능하게 만듭니다.
 */
UCLASS()
class PHYSIC_API APhysicGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	APhysicGameMode();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** 시작 대기 화면 상태로 무대와 캐릭터를 준비합니다 (시작 버튼을 누르기 전까지 스폰 중단). */
	UFUNCTION(BlueprintCallable, Category = "Physic|Game")
	void PrepareTitleScreen();

	/** 라운드를 초기 상태로 리셋하고 즉시 시작/재시작합니다. */
	UFUNCTION(BlueprintCallable, Category = "Physic|Game")
	void RestartRound();

protected:
	void EnsureStageAndSpawner();

	UPROPERTY(Transient)
	TObjectPtr<APhysicStageScenery> StageScenery;

	UPROPERTY(Transient)
	TObjectPtr<AObjectWaveSpawner> WaveSpawner;
};

