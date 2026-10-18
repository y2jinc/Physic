#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "FragmentPoolSubsystem.generated.h"

class APhysicFragmentActor;

/**
 * 2D 물리 파편(Gibs/Fragments) 오브젝트 풀링 월드 서브시스템.
 * 다수의 물체가 주먹 격파 또는 발차기 연쇄 폭발로 부서질 때 GC 및 스폰 부하 없이 파편을 즉시 사출합니다.
 */
UCLASS()
class PHYSIC_API UFragmentPoolSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** 파편 풀을 사전 할당(Pre-warm)합니다. */
	void PrewarmPool(int32 DesiredPoolSize = 96);

	/** 지정한 위치에서 방사형/방향성 2D 물리 파편들을 사출합니다. */
	UFUNCTION(BlueprintCallable, Category = "Physic|FragmentPool")
	void SpawnShatterFragments(
		FVector Origin,
		FVector ImpactDirection,
		FLinearColor FragmentColor,
		int32 FragmentCount = 8,
		float ImpulseScale = 1.0f);

	/** 수명이 끝난 파편을 풀로 반환합니다. */
	void ReturnFragmentToPool(APhysicFragmentActor* Fragment);

	/** 라운드 재시작 시 모든 활성 파편을 즉시 회수합니다. */
	void ReclaimAllFragments();

private:
	APhysicFragmentActor* AcquireFragment();

	UPROPERTY()
	TArray<TObjectPtr<APhysicFragmentActor>> InactivePool;

	UPROPERTY()
	TArray<TObjectPtr<APhysicFragmentActor>> ActiveFragments;
};

