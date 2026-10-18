#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "GameplayTagContainer.h"
#include "PhysicAbilitySystemComponent.generated.h"

/**
 * Physic Smasher 전용 AbilitySystemComponent.
 * 캐릭터의 기본 어빌리티(Punch, Kick, Jump, Crouch, Dodge) 부여 및
 * GameplayTag 기반 발동, GameplayEffect(데미지, 피버 충전, 가드 경직, 피버 버프) 적용을 담당합니다.
 */
UCLASS(ClassGroup = (Physic), meta = (BlueprintSpawnableComponent))
class PHYSIC_API UPhysicAbilitySystemComponent : public UAbilitySystemComponent
{
	GENERATED_BODY()

public:
	UPhysicAbilitySystemComponent();

	/** 캐릭터 시작 시 기본 5종 GAS 어빌리티(주먹, 발차기, 점프, 숙이기, 회피)를 부여합니다. */
	void GrantDefaultPhysicAbilities();

	/** 지정한 어빌리티 태그(예: Ability.Action.Punch)와 일치하는 어빌리티를 즉시 발동합니다. */
	UFUNCTION(BlueprintCallable, Category = "Physic|GAS")
	bool TryActivateAbilityByTagName(const FGameplayTag& AbilityTag);

	/** Instant GameplayEffect를 생성하여 Health 어트리뷰트를 증감합니다. */
	void ApplyHealthDeltaViaEffect(float DeltaHealth);

	/** Instant GameplayEffect를 생성하여 FeverGauge 어트리뷰트를 증감합니다. */
	void ApplyFeverDeltaViaEffect(float DeltaFever);

	/** GAS GameplayCue를 실행하고 오브젝트 풀 기반 2D 충격파 링 & 월드 플로팅 텍스트를 사출합니다. */
	void TriggerPhysicGameplayCue(
		const FGameplayTag& CueTag,
		const FVector& WorldLocation,
		const FLinearColor& RingColor,
		const FString& PopupLabel,
		float MaxRingScale = 2.4f);

	/** 현재 캐릭터가 보유 중인 주요 GameplayTag 목록을 읽기 쉬운 문자열로 반환합니다 (HUD 표시용). */
	FString GetFormattedActiveTagsString() const;

private:
	bool bAbilitiesGranted = false;
};

