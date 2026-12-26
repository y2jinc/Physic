#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PhysicTypes.h"
#include "FlyingObjectBase.generated.h"

class USphereComponent;
class UPaperSpriteComponent;
class AObjectWaveSpawner;
class APhysicPlayerCharacter;

/**
 * 우측에서 상(High) · 중(Mid) · 하(Low) 고도로 날아오는 격파 대상 오브젝트 베이스 클래스.
 * - [PunchOnly]: 주먹(J) 타격 시 2D 물리 파편(Fragments)으로 즉시 분쇄
 * - [KickOnly]: 발차기(K) 타격 시 우측 뒤로 물리 반사 사출되어 뒤따르는 물건들을 연쇄 격파(Chain Hit)
 * - [HazardUnbreakable]: 점프/숙이기/회피로 피해야 하는 위험 장애물
 */
UCLASS()
class PHYSIC_API AFlyingObjectBase : public AActor
{
	GENERATED_BODY()

public:
	AFlyingObjectBase();

	virtual void Tick(float DeltaTime) override;

	/** 스포너(풀)에서 오브젝트를 꺼내 궤적과 속성을 초기화합니다. */
	void ActivateFlyingObject(const FFlyingObjectWaveRow& WaveConfig, float SpeedMultiplier, AObjectWaveSpawner* InSpawner);

	/** 오브젝트를 비활성화하고 풀 대기 상태로 되돌립니다. */
	void DeactivateFlyingObject();

	/** 플레이어의 주먹/발 공격이 적중했을 때 약점 매칭 및 물리 반응을 실행합니다. */
	bool OnHitByPlayer(EAttackType AttackType, EHitJudgement Judgement, APhysicPlayerCharacter* PlayerChar);

	/** 발차기로 반사된 물체에 부딪혀 연쇄 폭발할 때 호출됩니다. */
	void ShatterFromChainHit(const FVector& ImpactVelocity, int32 ChainIndex);

	/** GAS 충격파 필살기(UGA_PhysicShockwaveUlt) 발동 시 화면 내 물체를 일제히 반사/폭파시킵니다. */
	void TriggerUltimateBlast(APhysicPlayerCharacter* PlayerChar);

	bool IsObjectActive() const { return bIsActive; }
	bool IsReflectedProjectile() const { return bIsReflected; }
	EFlightLane GetCurrentFlightLane() const;
	EObjectWeakness GetEffectiveWeakness() const;
	EFlyingTrajectory GetTrajectoryType() const { return TrajectoryType; }
	int32 GetBaseScore() const { return BaseScore; }
	float GetCollisionRadius() const { return CollisionRadius * VisualScale; }

protected:
	void ShatterIntoFragments(const FVector& HitDirection, float ImpulseMultiplier = 1.0f);
	void LaunchAsReflected(APhysicPlayerCharacter* PlayerChar);
	void ReturnToSpawnerPool();
	void CheckReflectedChainCollisions(const FVector& OldLoc, const FVector& NewLoc);
	void CheckPlayerBodyInteraction(float DeltaTime);
	void RefreshVisualAppearance();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Physic|Components")
	TObjectPtr<USphereComponent> CollisionSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Physic|Components")
	TObjectPtr<UPaperSpriteComponent> AuraSprite;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Physic|Components")
	TObjectPtr<UPaperSpriteComponent> ObjectSprite;

	/** 복합 장갑 보스 상단에 남은 주먹 횟수(2회 vs 1회)와 발차기 단계를 직관적으로 표시하는 비회전 배지 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Physic|Components")
	TObjectPtr<UPaperSpriteComponent> BossBadgeSprite;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Physic|Config")
	EFlightLane FlightLane = EFlightLane::Mid;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Physic|Config")
	EObjectWeakness WeaknessType = EObjectWeakness::PunchOnly;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Physic|Config")
	EFlyingTrajectory TrajectoryType = EFlyingTrajectory::Linear;

private:
	UPROPERTY()
	TWeakObjectPtr<AObjectWaveSpawner> OwnerSpawner;

	bool bIsActive = false;
	bool bIsReflected = false;
	bool bHasTriggeredDodgeBonus = false;
	bool bDeflectedByMismatch = false;
	bool bArmorBrokenCore = false;
	bool bFeverConverted = false;
	int32 BossArmorHitsRemaining = 1;
	bool bVisualCacheValid = false;
	EObjectWeakness CachedVisualWeakness = EObjectWeakness::PunchOnly;
	int32 CachedVisualBossHits = -1;
	bool CachedVisualArmorBroken = false;
	bool CachedVisualReflected = false;

	FVector Velocity2D = FVector::ZeroVector;
	float GravityAccelZ = 0.0f;
	float AngularSpeedDeg = 0.0f;
	float CurrentPitchDeg = 0.0f;
	float VisualScale = 1.0f;
	float CollisionRadius = 32.0f;
	int32 BaseScore = 100;
	int32 FragmentCount = 8;
	int32 CurrentChainCount = 0;
	float AuraPulseTime = 0.0f;
};

