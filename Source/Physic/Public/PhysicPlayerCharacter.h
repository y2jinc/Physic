#pragma once

#include "CoreMinimal.h"
#include "PaperCharacter.h"
#include "PhysicTypes.h"
#include "PhysicPlayerCharacter.generated.h"

class UPaperSpriteComponent;
class UInputMappingContext;
class UInputAction;

/**
 * 2D 횡스크롤 물리 격파 액션 플레이어 캐릭터 (APaperCharacter 상속).
 * - 상(점프 W/Space) · 중(기본) · 하(숙이기 S) 고도 제어 및 회피(Shift/A) 무적 액션
 * - 주먹(J/좌클릭) 파편 격파 & 발차기(K/우클릭) 물리 반사 사출 판정
 * - 역경직(Hit Stop) 및 카메라 쉐이크/줌 펀치 피드백 제어
 */
UCLASS()
class PHYSIC_API APhysicPlayerCharacter : public APaperCharacter
{
	GENERATED_BODY()

public:
	APhysicPlayerCharacter(const FObjectInitializer& ObjectInitializer);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

	// 액션 입력 핸들러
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

	/** 오판정(약점 불일치) 또는 폭발 시 가드 튕김 경직 부여 */
	void ApplyStunState(float DurationSeconds);

	/** 타격 역경직(Hit Stop) 및 화면 흔들림 부여 */
	void TriggerHitFeedback(float HitStopDuration, float ShakeIntensity);

	/** 라운드 재시작 시 캐릭터 위치 및 상태 초기화 */
	void ResetCharacterForNewRound();

	// 상태 조회
	UFUNCTION(BlueprintPure, Category = "Physic|State")
	ECharacterStance GetCurrentStance() const { return CurrentStance; }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	EFlightLane GetActiveAttackLane() const;

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	bool IsDodgingInvincible() const { return CurrentStance == ECharacterStance::Dodging && DodgeRemainingTime > 0.0f; }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	bool IsStunned() const { return CurrentStance == ECharacterStance::Stunned && StunRemainingTime > 0.0f; }

	/** 현재 캐릭터의 상·하 피격 판정 Z 범위 반환 */
	void GetBodyVerticalBounds(float& OutBottomZ, float& OutTopZ) const;

protected:
	void ExecuteAttackHitCheck(EAttackType AttackType);
	void UpdateVerticalPhysics(float DeltaTime);
	void UpdateCharacterFlipbookVisuals();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Physic|Components")
	TObjectPtr<UPaperSpriteComponent> AttackSlashSprite;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Physic|Components")
	TObjectPtr<UPaperSpriteComponent> StanceAuraSprite;

private:
	ECharacterStance CurrentStance = ECharacterStance::Standing;
	bool bWantsCrouch = false;
	bool bIsAttacking = false;
	EAttackType ActiveAttackType = EAttackType::Punch;

	float CurrentHeightZ = 52.0f;
	float VerticalVelocityZ = 0.0f;
	bool bIsInAir = false;

	float AttackAnimTimer = 0.0f;
	float DodgeRemainingTime = 0.0f;
	float DodgeCooldownTimer = 0.0f;
	float StunRemainingTime = 0.0f;
	float HitStopRemainingTime = 0.0f;
	float InvincibleBlinkTimer = 0.0f;
};

