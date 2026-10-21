#include "PhysicStageScenery.h"
#include "PhysicTypes.h"
#include "PhysicSpriteFactory.h"
#include "PhysicGameState.h"
#include "PhysicPlayerCharacter.h"
#include "Components/BoxComponent.h"
#include "PaperSpriteComponent.h"
#include "PaperSprite.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

APhysicStageScenery::APhysicStageScenery()
{
	PrimaryActorTick.bCanEverTick = true;

	// 물리 파편 및 플레이어 캐릭터가 밟고 서는 견고한 바닥 콜리전 (상단 표면 Z = 0.0f)
	SolidGroundCollision = CreateDefaultSubobject<UBoxComponent>(TEXT("SolidGroundCollision"));
	SetRootComponent(SolidGroundCollision);
	SolidGroundCollision->InitBoxExtent(FVector(3000.0f, 400.0f, 50.0f));
	SolidGroundCollision->SetRelativeLocation(FVector(0.0f, 0.0f, -50.0f));
	SolidGroundCollision->SetCollisionProfileName(TEXT("BlockAll"));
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
	UPaperSprite* ReticleSprite = UPhysicSpriteFactory::GetAuraRingSprite(44.0f);

	// 1. 원경 네온 스카이라인 빌딩 패럴랙스 레이어 (Y = -45, 카메라(Y=+1100)에서 먼 배경 쪽)
	const int32 NumBuildings = 10;
	for (int32 Index = 0; Index < NumBuildings; ++Index)
	{
		UPaperSpriteComponent* BuildingComp = NewObject<UPaperSpriteComponent>(this);
		BuildingComp->SetupAttachment(SolidGroundCollision);
		BuildingComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BuildingComp->SetSprite(BgPanelSprite);

		const float PosX = -1400.0f + Index * BuildingSpacing;
		const float ScaleZ = 5.0f + (Index % 3) * 1.6f;
		BuildingComp->SetRelativeLocation(FVector(PosX, -45.0f, 50.0f + ScaleZ * 28.0f));
		BuildingComp->SetRelativeScale3D(FVector(3.2f, 1.0f, ScaleZ));
		BuildingComp->SetSpriteColor(FLinearColor(0.14f, 0.18f, 0.30f, 0.85f));
		BuildingComp->RegisterComponent();
		ParallaxBuildings.Add(BuildingComp);
	}

	// 2. 상·중·하 3단 고도(Low=65, Mid=175, High=290) 가이드 라인 & 전방 타격 조준점(Reticle)
	const EFlightLane Lanes[3] = { EFlightLane::Low, EFlightLane::Mid, EFlightLane::High };
	const FLinearColor LaneColors[3] = {
		FLinearColor(0.20f, 0.90f, 1.0f, 0.24f), // 하단 (Low - 청록)
		FLinearColor(1.0f, 0.88f, 0.25f, 0.28f), // 중단 (Mid - 골드)
		FLinearColor(1.0f, 0.38f, 0.60f, 0.24f)  // 상단 (High - 핑크/마젠타)
	};

	for (int32 LaneIdx = 0; LaneIdx < 3; ++LaneIdx)
	{
		const float WorldLaneZ = PhysicConstants::GetLaneHeightZ(Lanes[LaneIdx]);

		// 가로 고도 가이드 라인
		UPaperSpriteComponent* StripComp = NewObject<UPaperSpriteComponent>(this);
		StripComp->SetupAttachment(SolidGroundCollision);
		StripComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		StripComp->SetSprite(BgPanelSprite);
		StripComp->SetRelativeLocation(FVector(150.0f, -25.0f, WorldLaneZ + 50.0f));
		StripComp->SetRelativeScale3D(FVector(34.0f, 1.0f, 0.07f));
		StripComp->SetSpriteColor(LaneColors[LaneIdx]);
		StripComp->RegisterComponent();
		LaneGuideStrips.Add(StripComp);

		// 캐릭터 주먹/발이 닿는 전방 타격 스윗스팟 조준점 (PlayerRunnerX + 115)
		UPaperSpriteComponent* ReticleComp = NewObject<UPaperSpriteComponent>(this);
		ReticleComp->SetupAttachment(SolidGroundCollision);
		ReticleComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ReticleComp->SetSprite(ReticleSprite);
		ReticleComp->SetRelativeLocation(FVector(PhysicConstants::PlayerRunnerX + 115.0f, -4.0f, WorldLaneZ + 50.0f));
		ReticleComp->SetRelativeScale3D(FVector(0.35f, 1.0f, 0.35f));
		ReticleComp->SetSpriteColor(FLinearColor(1.0f, 1.0f, 1.0f, 0.20f));
		ReticleComp->RegisterComponent();
		LaneTargetReticles.Add(ReticleComp);
	}

	// 3. 우->좌 고속 스크롤되는 바닥 타일 (Y = -10, 캐릭터 뒤쪽 배경)
	const int32 NumFloorTiles = 16;
	for (int32 Index = 0; Index < NumFloorTiles; ++Index)
	{
		UPaperSpriteComponent* TileComp = NewObject<UPaperSpriteComponent>(this);
		TileComp->SetupAttachment(SolidGroundCollision);
		TileComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		TileComp->SetSprite(FloorTileSprite);

		const float PosX = -1500.0f + Index * TileWidthWorld;
		TileComp->SetRelativeLocation(FVector(PosX, -10.0f, 18.0f));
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
	const int32 WaveNum = GS ? GS->GetStageWaveNumber() : 1;

	// 웨이브 단계 및 피버 모드에 따른 다이나믹 무대 테마 색상 진화
	FLinearColor BuildingThemeColor(0.14f, 0.18f, 0.32f, 0.85f);
	if (bFever)
	{
		BuildingThemeColor = FLinearColor(0.42f, 0.32f, 0.08f, 0.90f);
	}
	else if (WaveNum == 2)
	{
		BuildingThemeColor = FLinearColor(0.28f, 0.14f, 0.34f, 0.85f);
	}
	else if (WaveNum == 3)
	{
		BuildingThemeColor = FLinearColor(0.35f, 0.12f, 0.18f, 0.86f);
	}
	else if (WaveNum >= 4)
	{
		BuildingThemeColor = FLinearColor(0.10f, 0.30f, 0.24f, 0.86f);
	}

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
			Building->SetSpriteColor(BuildingThemeColor);
		}
	}

	// 플레이어의 현재 자세(점프=High, 서기=Mid, 숙이기=Low) 및 좌->우 전진 X 위치에 맞춰 타격 조준점 동기화!
	APhysicPlayerCharacter* PlayerChar = Cast<APhysicPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	const EFlightLane ActiveLane = PlayerChar ? PlayerChar->GetActiveAttackLane() : EFlightLane::Mid;
	const float CurrentPlayerX = PlayerChar ? PlayerChar->GetActorLocation().X : PhysicConstants::PlayerRunnerX;
	const EFlightLane Lanes[3] = { EFlightLane::Low, EFlightLane::Mid, EFlightLane::High };

	for (int32 LaneIdx = 0; LaneIdx < LaneTargetReticles.Num() && LaneIdx < 3; ++LaneIdx)
	{
		UPaperSpriteComponent* Reticle = LaneTargetReticles[LaneIdx];
		if (!Reticle)
		{
			continue;
		}

		const float WorldLaneZ = PhysicConstants::GetLaneHeightZ(Lanes[LaneIdx]);
		Reticle->SetRelativeLocation(FVector(CurrentPlayerX + 115.0f, -4.0f, WorldLaneZ + 50.0f));

		const bool bIsActiveTarget = (Lanes[LaneIdx] == ActiveLane);
		if (bIsActiveTarget)
		{
			const float Pulse = 0.95f + 0.08f * FMath::Sin(PulseAccum * 9.0f);
			Reticle->SetRelativeScale3D(FVector(Pulse, 1.0f, Pulse));
			Reticle->SetSpriteColor(bFever
				? FLinearColor(1.0f, 0.88f, 0.15f, 0.92f)
				: FLinearColor(0.30f, 1.0f, 0.85f, 0.88f));
		}
		else
		{
			// 비활성 고도는 아주 작은 점으로만 위치를 안내하여 시야 방해 제거
			Reticle->SetRelativeScale3D(FVector(0.28f, 1.0f, 0.28f));
			Reticle->SetSpriteColor(FLinearColor(0.65f, 0.75f, 0.90f, 0.20f));
		}
	}
}
