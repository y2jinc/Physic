#pragma once

#include "CoreMinimal.h"
#include "NativeGameplayTags.h"

namespace PhysicGameplayTags
{
	// 공격 및 필살기 어빌리티 태그 (Attack & Ultimate Abilities)
	PHYSIC_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_Ability_Action_Punch);
	PHYSIC_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_Ability_Action_Kick);
	PHYSIC_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_Ability_Action_Ultimate);

	// 이동 및 자세 어빌리티 태그 (Movement & Stance Abilities)
	PHYSIC_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_Ability_Movement_Jump);
	PHYSIC_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_Ability_Movement_Crouch);
	PHYSIC_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_Ability_Movement_Dodge);

	// 캐릭터 자세 상태 태그 (Stance State Tags)
	PHYSIC_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_State_Stance_Standing);
	PHYSIC_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_State_Stance_Jumping);
	PHYSIC_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_State_Stance_Crouching);

	// 무적 / 가드 경직 / 피버 버프 / 쿨다운 상태 태그
	PHYSIC_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_State_Dodging_Invincible);
	PHYSIC_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_State_Debuff_Stunned);
	PHYSIC_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_State_Buff_Fever);
	PHYSIC_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_Cooldown_Movement_Dodge);
	PHYSIC_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_Cooldown_Action_Ultimate);

	// GAS GameplayCue 시각/청각 연출 태그 (GameplayCue Tags)
	PHYSIC_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_GameplayCue_Physic_HitImpact);
	PHYSIC_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_GameplayCue_Physic_ChainExplosion);
	PHYSIC_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_GameplayCue_Physic_ArmorCrack);
	PHYSIC_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_GameplayCue_Physic_ShockwaveUlt);
}
