#pragma once

#include "CoreMinimal.h"
#include "PaperCharacter.h"
#include "AbilitySystemInterface.h"
#include "PhysicTypes.h"
#include "PhysicPlayerCharacter.generated.h"

class UPaperSpriteComponent;
class UPhysicAbilitySystemComponent;
class UPhysicAttributeSet;

/**
 * 2D 횡스크롤 물리 격파 액션 플레이어 캐릭터 (APaperCharacter + IAbilitySystemInterface).
 * - Unreal Gameplay Ability System (GAS)을 통해 모든 액션(주먹, 발차기, 점프, 숙이기, 회피)을 어빌리티로 발동
 * - 상(점프 W/Space) · 중(기본) · 하(숙이기 S) 고도 제어 및 회피(Shift/A) 무적 액션
 * - 주먹(J/좌클릭) 파편 격파 & 발차기(K/우클릭) 물리 반사 사출 판정
 * - 역경직(Hit Stop) 및 카메라 쉐이크/줌 펀치 피드백 제어
 */
UCLASS()
class PHYSIC_API APhysicPlayerCharacter : public APaperCharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	APhysicPlayerCharacter(const FObjectInitializer& ObjectInitializer);

	// IAbilitySystemInterface 구현
	virtual class UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	UPhysicAbilitySystemComponent* GetPhysicAbilitySystemComponent() const { return AbilitySystemComp; }
	UPhysicAttributeSet* GetPhysicAttributeSet() const { return AttributeSet; }

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void Tick(float DeltaTime) override;
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

	// 입력 핸들러 (GAS 어빌리티 발동 요청)
	UFUNCTION(BlueprintCallable, Category = "Physic|Actions")
	void ActionJumpPressed();

	UFUNCTION(BlueprintCallable, Category = "Physic|Actions")
	void ActionCrouchPressed();

	UFUNCTION(BlueprintCallable, Category = "Physic|Actions")
	void ActionCrouchReleased();

	UFUNCTION(BlueprintCallable, Category = "Physic|Actions")
	void ActionDodgePressed();

	UFUNCTION(BlueprintCallable, Category = "Physic|Actions")
	void ActionPunchPressed();

	UFUNCTION(BlueprintCallable, Category = "Physic|Actions")
	void ActionKickPressed();

	UFUNCTION(BlueprintCallable, Category = "Physic|Actions")
	void ActionUltimatePressed();

	/** AI 자동 시연(Auto-Demo Showcase) 모드 토글 (Tab / F1 키 또는 -AutoDemo 실행 옵션) */
	UFUNCTION(BlueprintCallable, Category = "Physic|Demo")
	void ToggleAutoDemoMode();

	UFUNCTION(BlueprintPure, Category = "Physic|Demo")
	bool IsAutoDemoMode() const { return bAutoPlayDemoMode; }

	// GAS GameplayAbility 내부 실행 콜백
	void ExecuteJumpAbilityInternal();
	void ExecuteCrouchAbilityInternal();
	void ExecuteDodgeAbilityInternal();
	void ExecutePunchAbilityInternal();
	void ExecuteKickAbilityInternal();
	void ExecuteUltimateAbilityInternal();

	/** 오판정(약점 불일치) 또는 폭발 시 가드 튕김 경직 부여 (GAS State.Debuff.Stunned 태그 활성화) */
	void ApplyStunState(float DurationSeconds);

	/** 피격 직후 연속 다단 히트(순삭)를 방지하는 보호 무적 시간 부여 */
	void GrantDamageInvincibility(float DurationSeconds = 1.0f);

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	bool IsDamageInvincible() const { return DamageInvincibleTimer > 0.0f; }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	bool IsUltimateReady() const;

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	float GetUltimateCooldownRemaining() const { return FMath::Max(0.0f, UltimateCooldownTimer); }

	/** 타격 역경직(Hit Stop) 및 화면 흔들림 부여 */
	void TriggerHitFeedback(float HitStopDuration, float ShakeIntensity);

	/** 라운드 재시작 시 캐릭터 위치, 어트리뷰트 및 태그 초기화 */
	void ResetCharacterForNewRound();

	// 상태 조회
	UFUNCTION(BlueprintPure, Category = "Physic|State")
	ECharacterStance GetCurrentStance() const { return CurrentStance; }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	EFlightLane GetActiveAttackLane() const;

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	bool IsDodgingInvincible() const;

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	bool IsStunned() const;

	/** 현재 캐릭터의 상·하 피격 판정 Z 범위 반환 */
	void GetBodyVerticalBounds(float& OutBottomZ, float& OutTopZ) const;

protected:
	bool ExecuteAttackHitCheck(EAttackType AttackType);
	void UpdateVerticalPhysics(float DeltaTime);
	void UpdateCharacterFlipbookVisuals();
	void SyncGameplayTagsWithState();
	void UpdateAutoDemoAI(float DeltaTime);
	void UpdateHadoukenProjectile(float DeltaTime);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Physic|GAS")
	TObjectPtr<UPhysicAbilitySystemComponent> AbilitySystemComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Physic|GAS")
	TObjectPtr<UPhysicAttributeSet> AttributeSet;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Physic|Components")
	TObjectPtr<UPaperSpriteComponent> AttackSlashSprite;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Physic|Components")
	TObjectPtr<UPaperSpriteComponent> StanceAuraSprite;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Physic|Components")
	TObjectPtr<UPaperSpriteComponent> HadoukenWaveSprite;

private:
	enum class EBufferedInputAction : uint8
	{
		None,
		Punch,
		Kick,
		Jump,
		Dodge
	};

	void SetLooseTagState(const struct FGameplayTag& Tag, bool bShouldHaveTag);
	void BufferInputAction(EBufferedInputAction Action);

	ECharacterStance CurrentStance = ECharacterStance::Standing;
	bool bWantsCrouch = false;
	bool bIsAttacking = false;
	bool bAutoPlayDemoMode = false;
	EAttackType ActiveAttackType = EAttackType::Punch;

	float CurrentHeightZ = 65.0f;
	float VerticalVelocityZ = 0.0f;
	bool bIsInAir = false;

	float AttackAnimTimer = 0.0f;
	float ActiveHitWindowTimer = 0.0f;
	bool bActiveAttackHasHit = false;
	float AttackRecoveryTimer = 0.0f;
	EBufferedInputAction BufferedAction = EBufferedInputAction::None;
	float InputBufferTimer = 0.0f;

	bool bHadoukenActive = false;
	float HadoukenWorldX = 0.0f;
	float HadoukenWorldZ = 155.0f;
	int32 HadoukenBlastedCount = 0;

	float DodgeRemainingTime = 0.0f;
	float DodgeCooldownTimer = 0.0f;
	float UltimateCooldownTimer = 0.0f;
	bool bWasUltimateReady = false;
	float StunRemainingTime = 0.0f;
	float DamageInvincibleTimer = 0.0f;
	float HitStopRemainingTime = 0.0f;

	// Auto-Demo 텔레메트리 및 자동 테스트 타이머
	float AutoDemoTelemetryTimer = 0.0f;
	float AutoTestMaxSeconds = 0.0f;
	int32 AutoDemoLastLoggedWave = 1;
	int32 AutoDemoUltCount = 0;
	int32 AutoDemoDodgeCount = 0;
	int32 AutoDemoPunchCount = 0;
	int32 AutoDemoKickCount = 0;
	bool bAutoDemoTestExitRequested = false;
	bool bAutoDemoWasFeverActive = false;
};
