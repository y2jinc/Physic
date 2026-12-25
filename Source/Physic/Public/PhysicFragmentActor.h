#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PhysicFragmentActor.generated.h"

class USphereComponent;
class UPaperSpriteComponent;
class UTextRenderComponent;

/**
 * 물체가 주먹(Punch) 또는 연쇄 폭발(Chain Hit)로 파괴될 때 튀어나가는 2D 물리 파편 액터.
 * UFragmentPoolSubsystem에 의해 오브젝트 풀링 방식으로 재사용됩니다.
 */
UCLASS()
class PHYSIC_API APhysicFragmentActor : public AActor
{
	GENERATED_BODY()

public:
	APhysicFragmentActor();

	virtual void Tick(float DeltaTime) override;

	/** 풀에서 꺼내어 파편 물리 속도와 색상을 초기화하고 활성화합니다. */
	void ActivateFragment(
		const FVector& SpawnLocation,
		const FVector& InitialVelocity,
		float InitialAngularVelocityDeg,
		const FLinearColor& FragmentColor,
		int32 SpriteVariant,
		float LifeTimeSeconds = 1.15f);

	/** 파편을 비활성화하고 풀 대기 상태로 전환합니다. */
	void DeactivateFragment();

	bool IsFragmentActive() const { return bIsActive; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Physics")
	TObjectPtr<USphereComponent> PhysicsSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sprite")
	TObjectPtr<UPaperSpriteComponent> FragmentSprite;

private:
	bool bIsActive = false;
	float RemainingLife = 0.0f;
	float TotalLife = 1.15f;
	FVector Velocity2D = FVector::ZeroVector;
	float AngularSpeedDeg = 0.0f;
	float CurrentPitchDeg = 0.0f;
	FLinearColor BaseTintColor = FLinearColor::White;
};

/**
 * GAS GameplayCue 타격/연쇄 폭발/장갑 파쇄/필살기 발동 시 피격 지점에 생성되는
 * 2D 확산 충격파 링(Shockwave Ring) 및 월드 스페이스 플로팅 판정 팝업 텍스트 액터.
 * UFragmentPoolSubsystem에 의해 오브젝트 풀링으로 재사용됩니다.
 */
UCLASS()
class PHYSIC_API APhysicImpactRingActor : public AActor
{
	GENERATED_BODY()

public:
	APhysicImpactRingActor();

	virtual void Tick(float DeltaTime) override;

	void ActivateImpactRing(
		const FVector& SpawnLocation,
		const FLinearColor& RingColor,
		const FString& PopupLabel,
		float MaxRingScale = 2.4f,
		float DurationSeconds = 0.48f);

	void DeactivateImpactRing();

	bool IsRingActive() const { return bIsActive; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VFX")
	TObjectPtr<USceneComponent> RootScene;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VFX")
	TObjectPtr<UPaperSpriteComponent> ShockwaveRingSprite;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VFX")
	TObjectPtr<UTextRenderComponent> FloatingPopupText;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VFX")
	TObjectPtr<UTextRenderComponent> FloatingPopupShadowText;

private:
	bool bIsActive = false;
	float RemainingLife = 0.0f;
	float TotalLife = 0.48f;
	float TargetScale = 1.25f;
	float InitialPitchDeg = 0.0f;
	FVector StartLocation = FVector::ZeroVector;
	FLinearColor BaseColor = FLinearColor::White;
};

