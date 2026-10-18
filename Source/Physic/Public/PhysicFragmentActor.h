#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PhysicFragmentActor.generated.h"

class USphereComponent;
class UPaperSpriteComponent;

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

