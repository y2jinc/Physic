#include "PhysicGameplayAbilities.h"
#include "PhysicGameplayTags.h"
#include "PhysicPlayerCharacter.h"

UPhysicGameplayAbility::UPhysicGameplayAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;

	// 가드 경직(State.Debuff.Stunned) 상태일 때는 모든 공격/이동 어빌리티 발동 차단
	ActivationBlockedTags.AddTag(PhysicGameplayTags::TAG_State_Debuff_Stunned);
}

APhysicPlayerCharacter* UPhysicGameplayAbility::GetPhysicCharacterFromActorInfo() const
{
	return CurrentActorInfo ? Cast<APhysicPlayerCharacter>(CurrentActorInfo->AvatarActor.Get()) : nullptr;
}

// ============================================================================
// 1. 주먹 어빌리티 (UGA_PhysicPunch)
// ============================================================================
UGA_PhysicPunch::UGA_PhysicPunch()
{
	FGameplayTagContainer Tags;
	Tags.AddTag(PhysicGameplayTags::TAG_Ability_Action_Punch);
	SetAssetTags(Tags);
}

void UGA_PhysicPunch::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (APhysicPlayerCharacter* Character = GetPhysicCharacterFromActorInfo())
	{
		Character->ExecutePunchAbilityInternal();
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================================
// 2. 발차기 어빌리티 (UGA_PhysicKick)
// ============================================================================
UGA_PhysicKick::UGA_PhysicKick()
{
	FGameplayTagContainer Tags;
	Tags.AddTag(PhysicGameplayTags::TAG_Ability_Action_Kick);
	SetAssetTags(Tags);
}

void UGA_PhysicKick::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (APhysicPlayerCharacter* Character = GetPhysicCharacterFromActorInfo())
	{
		Character->ExecuteKickAbilityInternal();
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================================
// 3. 점프 어빌리티 (UGA_PhysicJump)
// ============================================================================
UGA_PhysicJump::UGA_PhysicJump()
{
	FGameplayTagContainer Tags;
	Tags.AddTag(PhysicGameplayTags::TAG_Ability_Movement_Jump);
	SetAssetTags(Tags);
}

void UGA_PhysicJump::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (APhysicPlayerCharacter* Character = GetPhysicCharacterFromActorInfo())
	{
		Character->ExecuteJumpAbilityInternal();
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================================
// 4. 숙이기 어빌리티 (UGA_PhysicCrouch)
// ============================================================================
UGA_PhysicCrouch::UGA_PhysicCrouch()
{
	FGameplayTagContainer Tags;
	Tags.AddTag(PhysicGameplayTags::TAG_Ability_Movement_Crouch);
	SetAssetTags(Tags);
}

void UGA_PhysicCrouch::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (APhysicPlayerCharacter* Character = GetPhysicCharacterFromActorInfo())
	{
		Character->ExecuteCrouchAbilityInternal();
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================================
// 5. 회피 어빌리티 (UGA_PhysicDodge)
// ============================================================================
UGA_PhysicDodge::UGA_PhysicDodge()
{
	FGameplayTagContainer Tags;
	Tags.AddTag(PhysicGameplayTags::TAG_Ability_Movement_Dodge);
	SetAssetTags(Tags);

	// 쿨다운 태그가 활성화된 동안에는 회피 재발동 불가
	ActivationBlockedTags.AddTag(PhysicGameplayTags::TAG_Cooldown_Movement_Dodge);
}

void UGA_PhysicDodge::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (APhysicPlayerCharacter* Character = GetPhysicCharacterFromActorInfo())
	{
		Character->ExecuteDodgeAbilityInternal();
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================================
// 6. 충격파 필살기 어빌리티 (UGA_PhysicShockwaveUlt)
// ============================================================================
UGA_PhysicShockwaveUlt::UGA_PhysicShockwaveUlt()
{
	FGameplayTagContainer Tags;
	Tags.AddTag(PhysicGameplayTags::TAG_Ability_Action_Ultimate);
	SetAssetTags(Tags);

	ActivationBlockedTags.AddTag(PhysicGameplayTags::TAG_Cooldown_Action_Ultimate);
}

void UGA_PhysicShockwaveUlt::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (APhysicPlayerCharacter* Character = GetPhysicCharacterFromActorInfo())
	{
		Character->ExecuteUltimateAbilityInternal();
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}


