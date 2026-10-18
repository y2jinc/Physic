#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayEffect.h"
#include "PhysicGameplayAbilities.generated.h"

class APhysicPlayerCharacter;

/**
 * Physic Smasher 공통 베이스 게임플레이 어빌리티.
 * 기본적으로 가드 경직(State.Debuff.Stunned) 상태일 때는 어빌리티 발동을 차단합니다.
 */
UCLASS(Abstract)
class PHYSIC_API UPhysicGameplayAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UPhysicGameplayAbility();

protected:
	APhysicPlayerCharacter* GetPhysicCharacterFromActorInfo() const;
};

/**
 * [주먹 격파 어빌리티] (Ability.Action.Punch)
 * 전방 스윗스팟 내 [주먹 약점] 물체를 다수의 2D 물리 파편으로 즉시 분쇄합니다.
 */
UCLASS()
class PHYSIC_API UGA_PhysicPunch : public UPhysicGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_PhysicPunch();

	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;
};

/**
 * [발차기 반사 어빌리티] (Ability.Action.Kick)
 * 전방 스윗스팟 내 [발차기 약점] 물체를 우측 뒤로 강하게 걷어차 도미노 연쇄 격파(Chain Hit)를 유발합니다.
 */
UCLASS()
class PHYSIC_API UGA_PhysicKick : public UPhysicGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_PhysicKick();

	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;
};

/**
 * [점프 어빌리티] (Ability.Movement.Jump)
 * 하단 위험물을 회피하고 상단(High) 고도 타격 위치로 도약합니다.
 */
UCLASS()
class PHYSIC_API UGA_PhysicJump : public UPhysicGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_PhysicJump();

	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;
};

/**
 * [숙이기 어빌리티] (Ability.Movement.Crouch)
 * 상·중단 위험물을 흘려보내고 하단(Low) 고도 타격 자세로 전환(공중에서는 급강하)합니다.
 */
UCLASS()
class PHYSIC_API UGA_PhysicCrouch : public UPhysicGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_PhysicCrouch();

	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;
};

/**
 * [회피 어빌리티] (Ability.Movement.Dodge)
 * 순간 백스텝과 함께 무적 프레임(State.Dodging.Invincible)을 부여합니다.
 */
UCLASS()
class PHYSIC_API UGA_PhysicDodge : public UPhysicGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_PhysicDodge();

	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;
};

/**
 * [충격파 필살기 어빌리티] (Ability.Action.Ultimate)
 * 피버 게이지 50% 이상(또는 피버 타임 중)일 때 발동 가능하며,
 * 화면 내 모든 비행 물체를 일제히 반사 사출 및 대폭발 파편화시킵니다.
 */
UCLASS()
class PHYSIC_API UGA_PhysicShockwaveUlt : public UPhysicGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_PhysicShockwaveUlt();

	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;
};

/** 체력 증감용 Instant GameplayEffect */
UCLASS()
class PHYSIC_API UGE_PhysicDamage : public UGameplayEffect
{
	GENERATED_BODY()
};

/** 피버 게이지 충전용 Instant GameplayEffect */
UCLASS()
class PHYSIC_API UGE_PhysicFeverGain : public UGameplayEffect
{
	GENERATED_BODY()
};

/** 가드 경직(State.Debuff.Stunned) 부여용 GameplayEffect */
UCLASS()
class PHYSIC_API UGE_PhysicStun : public UGameplayEffect
{
	GENERATED_BODY()
};

/** 피버 타임(State.Buff.Fever) 부여용 GameplayEffect */
UCLASS()
class PHYSIC_API UGE_PhysicFeverState : public UGameplayEffect
{
	GENERATED_BODY()
};

