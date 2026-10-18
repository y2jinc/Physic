#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PhysicStageScenery.generated.h"

class UBoxComponent;
class UPaperSpriteComponent;
class UPaperSprite;

/**
 * 2D 횡스크롤 무대의 물리 바닥 콜리전(파편 바운스 및 캐릭터 착지용),
 * 우->좌 무한 루프 패럴랙스 배경/바닥 타일, 3단 고도(상·중·하) 가이드 라인 및
 * 플레이어 앞 타격 판정 존(Hit Zone) 마커를 렌더링하는 무대 액터.
 */
UCLASS()
class PHYSIC_API APhysicStageScenery : public AActor
{
	GENERATED_BODY()

public:
	APhysicStageScenery();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Physic|Stage")
	TObjectPtr<UBoxComponent> SolidGroundCollision;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Physic|Stage")
	TObjectPtr<UPaperSpriteComponent>HitZoneRingSprite;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPaperSpriteComponent>> ParallaxBuildings;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPaperSpriteComponent>> ScrollingFloorTiles;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPaperSpriteComponent>> LaneGuideStrips;

private:
	float TileWidthWorld = 256.0f;
	float BuildingSpacing = 360.0f;
	float PulseAccum = 0.0f;
};

