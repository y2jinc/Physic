#include "PhysicGameplayTags.h"

namespace PhysicGameplayTags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(TAG_Ability_Action_Punch, "Ability.Action.Punch", "주먹 파편 격파 어빌리티");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(TAG_Ability_Action_Kick, "Ability.Action.Kick", "발차기 물리 반사 사출 어빌리티");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(TAG_Ability_Action_Ultimate, "Ability.Action.Ultimate", "전 화면 충격파 필살기 어빌리티 (피버 50% 소모)");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(TAG_Ability_Movement_Jump, "Ability.Movement.Jump", "상단 고도 도약 점프 어빌리티");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(TAG_Ability_Movement_Crouch, "Ability.Movement.Crouch", "하단 고도 숙이기/급강하 어빌리티");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(TAG_Ability_Movement_Dodge, "Ability.Movement.Dodge", "백스텝 무적 회피 어빌리티");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(TAG_State_Stance_Standing, "State.Stance.Standing", "기본 중단(Mid) 자세 상태");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(TAG_State_Stance_Jumping, "State.Stance.Jumping", "공중 상단(High) 점프 상태");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(TAG_State_Stance_Crouching, "State.Stance.Crouching", "지상 하단(Low) 숙이기 상태");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(TAG_State_Dodging_Invincible, "State.Dodging.Invincible", "회피 백스텝 I-Frame 무적 상태");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(TAG_State_Debuff_Stunned, "State.Debuff.Stunned", "약점 불일치 가드 경직 상태 (모든 어빌리티 발동 차단)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(TAG_State_Buff_Fever, "State.Buff.Fever", "피버 타임 만능 타격 버프 활성 상태");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(TAG_Cooldown_Movement_Dodge, "Cooldown.Movement.Dodge", "회피 어빌리티 재사용 대기시간 상태");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(TAG_Cooldown_Action_Ultimate, "Cooldown.Action.Ultimate", "충격파 필살기 재사용 대기시간 상태");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(TAG_GameplayCue_Physic_HitImpact, "GameplayCue.Physic.HitImpact", "주먹/발차기 타격 적중 시 충격파 링 및 팝업 연출 GameplayCue");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(TAG_GameplayCue_Physic_ChainExplosion, "GameplayCue.Physic.ChainExplosion", "발차기 반사 볼링 연쇄 폭발 GameplayCue");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(TAG_GameplayCue_Physic_ArmorCrack, "GameplayCue.Physic.ArmorCrack", "2단 복합 장갑 외피 파쇄 GameplayCue");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(TAG_GameplayCue_Physic_ShockwaveUlt, "GameplayCue.Physic.ShockwaveUlt", "전 화면 충격파 필살기 발동 GameplayCue");
}
