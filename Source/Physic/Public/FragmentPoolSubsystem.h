#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "FragmentPoolSubsystem.generated.h"

class APhysicFragmentActor;
class APhysicImpactRingActor;

/**
 * 2D 물리 파편(Gibs/Fragments) 및 GAS GameplayCue 타격 충격파 링/플로팅 팝업 오브젝트 풀링 월드 서브시스템.
 * 다수의 물체가 주먹 격파 또는 발차기 연쇄 폭발로 부서질 때 GC 및 스폰 부하 없이 파편과 2D 충격파 연출을 즉시 사출합니다.
 */
UCLASS()
class PHYSIC_API UFragmentPoolSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** 파편 풀 및 충격파 링 풀을 사전 할당(Pre-warm)합니다. */
	void PrewarmPool(int32 DesiredPoolSize = 96);

	/** 지정한 위치에서 방사형/방향성 2D 물리 파편들을 사출합니다. */
	UFUNCTION(BlueprintCallable, Category = "Physic|FragmentPool")
	void SpawnShatterFragments(
		FVector Origin,
		FVector ImpactDirection,
		FLinearColor FragmentColor,
		int32 FragmentCount = 8,
		float ImpulseScale = 1.0f);

	/** GAS GameplayCue 연동: 지정한 2D 월드 좌표에 확산 충격파 링과 플로팅 팝업 텍스트를 생성합니다. */
	UFUNCTION(BlueprintCallable, Category = "Physic|FragmentPool")
	void SpawnImpactShockwaveAndPopup(
		FVector Origin,
		FLinearColor RingColor,
		const FString& PopupLabel,
		float MaxRingScale = 2.4f,
		float DurationSeconds = 0.48f);

	/** 수명이 끝난 파편을 풀로 반환합니다. */
	void ReturnFragmentToPool(APhysicFragmentActor* Fragment);

	/** 수명이 끝난 충격파 링을 풀로 반환합니다. */
	void ReturnImpactRingToPool(APhysicImpactRingActor* ImpactRing);

	/** 라운드 재시작 시 모든 활성 파편과 충격파 링을 즉시 회수합니다. */
	void ReclaimAllFragments();

private:
	APhysicFragmentActor* AcquireFragment();
	APhysicImpactRingActor* AcquireImpactRing();

	UPROPERTY()
	TArray<TObjectPtr<APhysicFragmentActor>> InactivePool;

	UPROPERTY()
	TArray<TObjectPtr<APhysicFragmentActor>> ActiveFragments;

	UPROPERTY()
	TArray<TObjectPtr<APhysicImpactRingActor>> InactiveRingPool;

	UPROPERTY()
	TArray<TObjectPtr<APhysicImpactRingActor>> ActiveImpactRings;
};

