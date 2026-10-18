#include "PhysicStageScenery.h"
#include "PhysicTypes.h"
#include "PhysicSpriteFactory.h"
#include "PhysicGameState.h"
#include "Components/BoxComponent.h"
#include "PaperSpriteComponent.h"
#include "PaperSprite.h"
#include "Engine/World.h"

APhysicStageScenery::APhysicStageScenery()
{
	PrimaryActorTick.bCanEverTick = true;

	// 물리 파편 및 플레이어 캐릭터가 밟고 서는 견고한 바닥 콜리전 (상단 표면 Z = 0.0f)
	SolidGroundCollision = CreateDefaultSubobject<UBoxComponent>(TEXT("SolidGroundCollision"));
	SetRootComponent(SolidGroundCollision);
	SolidGroundCollision->InitBoxExtent(FVector(3000.0f, 400.0f, 50.0f));
	SolidGroundCollision->SetRelativeLocation(FVector(0.0f, 0.0f, -50.0f));
	SolidGroundCollision->SetCollisionProfileName(TEXT("BlockAll"));

	// 플레이어 전방 Sweet Spot 타격 링 마커
	HitZoneRingSprite = CreateDefaultSubobject<UPaperSpriteComponent>(TEXT("HitZoneRingSprite"));
	HitZoneRingSprite->SetupAttachment(SolidGroundCollision);
	HitZoneRingSprite->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// Z 오프셋은 Root(-50)를 감안하여 월드 Z = 135(Mid 레인) 근처에 배치
	HitZoneRingSprite->SetRelativeLocation(FVector(PhysicConstants::PlayerRunnerX + 98.0f, 5.0f, 185.0f));
	HitZoneRingSprite->SetRelativeScale3D(FVector(1.8f, 1.0f, 3.2f));
}

void APhysicStageScenery::BeginPlay()
{
	Super::BeginPlay();

	UPaperSprite* BgPanelSprite = UPhysicSpriteFactory::GetQuadSprite(
		TEXT("Stage_BuildingQuad"),
		84.0f,
		84.0f,
		FColor(28, 36, 62, 240),
		FColor(18, 22, 42, 240),
		false
	);
	UPaperSprite* FloorTileSprite = UPhysicSpriteFactory::GetQuadSprite(
		TEXT("Stage_FloorTileQuad"),
		256.0f,
		64.0f,
		FColor(46, 56, 82, 255),
		FColor(32, 39, 58, 255),
		true
	);
	UPaperSprite* RingSprite = UPhysicSpriteFactory::GetAuraRingSprite(54.0f);

	if (RingSprite)
	{
		HitZoneRingSprite->SetSprite(RingSprite);
		HitZoneRingSprite->SetSpriteColor(FLinearColor(0.25f, 0.95f, 1.0f, 0.55f));
	}

	// 1. 원경 네온 스카이라인 빌딩 패럴랙스 레이어 (Y = +45, 카메라에서 먼 쪽)
	const int32 NumBuildings = 10;
	for (int32 Index = 0; Index < NumBuildings; ++Index)
	{
		UPaperSpriteComponent* BuildingComp = NewObject<UPaperSpriteComponent>(this);
		BuildingComp->SetupAttachment(SolidGroundCollision);
		BuildingComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BuildingComp->SetSprite(BgPanelSprite);

		const float PosX = -1400.0f + Index * BuildingSpacing;
		const float ScaleZ = 4.5f + (Index % 3) * 1.4f;
		BuildingComp->SetRelativeLocation(FVector(PosX, 45.0f, 50.0f + ScaleZ * 28.0f));
		BuildingComp->SetRelativeScale3D(FVector(3.2f, 1.0f, ScaleZ));
		BuildingComp->SetSpriteColor(FLinearColor(0.16f, 0.20f, 0.34f, 0.85f));
		BuildingComp->RegisterComponent();
		ParallaxBuildings.Add(BuildingComp);
	}

	// 2. 상·중·하 3단 고도(High=245, Mid=135, Low=52) 가이드 라인 스트립 (Y = +25)
	const EFlightLane Lanes[3] = { EFlightLane::Low, EFlightLane::Mid, EFlightLane::High };
	const FLinearColor LaneColors[3] = {
		FLinearColor(0.2f, 0.85f, 1.0f, 0.16f),
		FLinearColor(1.0f, 0.85f, 0.25f, 0.20f),
		FLinearColor(1.0f, 0.35f, 0.55f, 0.16f)
	};

	for (int32 LaneIdx = 0; LaneIdx < 3; ++LaneIdx)
	{
		UPaperSpriteComponent* StripComp = NewObject<UPaperSpriteComponent>(this);
		StripComp->SetupAttachment(SolidGroundCollision);
		StripComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		StripComp->SetSprite(BgPanelSprite);

		const float WorldLaneZ = PhysicConstants::GetLaneHeightZ(Lanes[LaneIdx]);
		StripComp->SetRelativeLocation(FVector(150.0f, 25.0f, WorldLaneZ + 50.0f));
		StripComp->SetRelativeScale3D(FVector(32.0f, 1.0f, 0.06f));
		StripComp->SetSpriteColor(LaneColors[LaneIdx]);
		StripComp->RegisterComponent();
		LaneGuideStrips.Add(StripComp);
	}

	// 3. 우->좌 고속 스크롤되는 바닥 타일 (Y = +10)
	const int32 NumFloorTiles = 16;
	for (int32 Index = 0; Index < NumFloorTiles; ++Index)
	{
		UPaperSpriteComponent* TileComp = NewObject<UPaperSpriteComponent>(this);
		TileComp->SetupAttachment(SolidGroundCollision);
		TileComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		TileComp->SetSprite(FloorTileSprite);

		const float PosX = -1500.0f + Index * TileWidthWorld;
		TileComp->SetRelativeLocation(FVector(PosX, 10.0f, 18.0f));
		TileComp->SetRelativeScale3D(FVector(1.0f, 1.0f, 1.0f));
		TileComp->RegisterComponent();
		ScrollingFloorTiles.Add(TileComp);
	}
}

void APhysicStageScenery::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	PulseAccum += DeltaTime;

	UWorld* World = GetWorld();
	APhysicGameState* GS = World ? World->GetGameState<APhysicGameState>() : nullptr;
	const bool bGameOver = GS ? GS->IsGameOver() : false;
	const float SpeedMult = GS ? GS->GetScrollSpeedMultiplier() : 1.0f;
	const bool bFever = GS ? GS->IsFeverActive() : false;

	if (!bGameOver)
	{
		const float FloorScrollSpeed = 540.0f * SpeedMult;
		const float TotalFloorSpan = ScrollingFloorTiles.Num() * TileWidthWorld;

		for (UPaperSpriteComponent* Tile : ScrollingFloorTiles)
		{
			if (!Tile)
			{
				continue;
			}
			FVector Loc = Tile->GetRelativeLocation();
			Loc.X -= FloorScrollSpeed * DeltaTime;
			if (Loc.X < -1650.0f)
			{
				Loc.X += TotalFloorSpan;
			}
			Tile->SetRelativeLocation(Loc);
		}

		const float ParallaxSpeed = 140.0f * SpeedMult;
		const float TotalBuildingSpan = ParallaxBuildings.Num() * BuildingSpacing;

		for (UPaperSpriteComponent* Building : ParallaxBuildings)
		{
			if (!Building)
			{
				continue;
			}
			FVector Loc = Building->GetRelativeLocation();
			Loc.X -= ParallaxSpeed * DeltaTime;
			if (Loc.X < -1650.0f)
			{
				Loc.X += TotalBuildingSpan;
			}
			Building->SetRelativeLocation(Loc);
		}
	}

	// 타격 판정 존(Hit Zone) 호흡 펄스 연출
	if (HitZoneRingSprite)
	{
		const float ScaleWave = 1.0f + 0.08f * FMath::Sin(PulseAccum * 8.0f);
		HitZoneRingSprite->SetRelativeScale3D(FVector(1.8f * ScaleWave, 1.0f, 3.2f));
		HitZoneRingSprite->SetSpriteColor(bFever
			? FLinearColor(1.0f, 0.85f, 0.15f, 0.75f)
			: FLinearColor(0.25f, 0.95f, 1.0f, 0.50f));
	}
}
