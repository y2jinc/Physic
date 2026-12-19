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

	UPaperSprite* SkyGradientSprite = UPhysicSpriteFactory::GetQuadSprite(
		TEXT("Stage_SunsetSkyQuad"),
		128.0f,
		128.0f,
		FColor(22, 32, 68, 255),
		FColor(120, 56, 42, 255),
		false
	);
	UPaperSprite* BgPanelSprite = UPhysicSpriteFactory::GetQuadSprite(
		TEXT("Stage_BuildingQuad"),
		84.0f,
		84.0f,
		FColor(28, 36, 62, 240),
		FColor(18, 22, 42, 240),
		false
	);
	UPaperSprite* FloorFoundationSprite = UPhysicSpriteFactory::GetQuadSprite(
		TEXT("Stage_FloorFoundationQuad"),
		256.0f,
		256.0f,
		FColor(34, 41, 60, 255),
		FColor(12, 16, 26, 255),
		false
	);
	UPaperSprite* FloorTileSprite = UPhysicSpriteFactory::GetFloorTileSprite(256.0f, 96.0f);
	UPaperSprite* ReticleSprite = UPhysicSpriteFactory::GetAuraRingSprite(44.0f);

	// 0. 스트리트 파이터 석양 도장 스카이 백드롭 (SortPriority = -130)
	SkyBackdropComp = NewObject<UPaperSpriteComponent>(this);
	SkyBackdropComp->SetupAttachment(SolidGroundCollision);
	SkyBackdropComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SkyBackdropComp->SetCastShadow(false);
	SkyBackdropComp->SetSprite(SkyGradientSprite);
	SkyBackdropComp->SetTranslucentSortPriority(-130);
	SkyBackdropComp->SetRelativeLocation(FVector(250.0f, -75.0f, 360.0f));
	SkyBackdropComp->SetRelativeScale3D(FVector(36.0f, 1.0f, 6.2f));
	SkyBackdropComp->RegisterComponent();

	// 1. 원경 네온 스카이라인 빌딩 패럴랙스 레이어 (Y = -45, SortPriority = -100, 하단이 바닥(World Z=0) 위에 정확히 놓이도록 배치)
	const int32 NumBuildings = 12;
	for (int32 Index = 0; Index < NumBuildings; ++Index)
	{
		UPaperSpriteComponent* BuildingComp = NewObject<UPaperSpriteComponent>(this);
		BuildingComp->SetupAttachment(SolidGroundCollision);
		BuildingComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BuildingComp->SetCastShadow(false);
		BuildingComp->SetSprite(BgPanelSprite);
		BuildingComp->SetTranslucentSortPriority(-100);

		const float PosX = -1600.0f + Index * BuildingSpacing;
		const float ScaleZ = 5.0f + (Index % 3) * 1.6f;
		// SolidGroundCollision(Z=-50) 기준 RelZ = 50 + ScaleZ * 42 -> 빌딩 하단이 정확히 World Z = 0.0f에 위치하여 바닥과 겹치지 않음
		BuildingComp->SetRelativeLocation(FVector(PosX, -45.0f, 50.0f + ScaleZ * 42.0f));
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
		StripComp->SetCastShadow(false);
		StripComp->SetSprite(BgPanelSprite);
		StripComp->SetTranslucentSortPriority(-80);
		StripComp->SetRelativeLocation(FVector(250.0f, -25.0f, WorldLaneZ + 50.0f));
		StripComp->SetRelativeScale3D(FVector(48.0f, 1.0f, 0.07f));
		StripComp->SetSpriteColor(LaneColors[LaneIdx]);
		StripComp->RegisterComponent();
		LaneGuideStrips.Add(StripComp);

		// 캐릭터 주먹/발이 닿는 전방 타격 스윗스팟 조준점 (PlayerRunnerX + 115)
		UPaperSpriteComponent* ReticleComp = NewObject<UPaperSpriteComponent>(this);
		ReticleComp->SetupAttachment(SolidGroundCollision);
		ReticleComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ReticleComp->SetCastShadow(false);
		ReticleComp->SetSprite(ReticleSprite);
		ReticleComp->SetTranslucentSortPriority(-20);
		ReticleComp->SetRelativeLocation(FVector(PhysicConstants::PlayerRunnerX + 115.0f, -4.0f, WorldLaneZ + 50.0f));
		ReticleComp->SetRelativeScale3D(FVector(0.35f, 1.0f, 0.35f));
		ReticleComp->SetSpriteColor(FLinearColor(1.0f, 1.0f, 1.0f, 0.20f));
		ReticleComp->RegisterComponent();
		LaneTargetReticles.Add(ReticleComp);
	}

	// 3-A. 고정 하부 지반 백드롭 (SortPriority = -60, 타일 이음매 및 화면 하단 전체를 빈틈없이 메우는 불투명 지반)
	FloorFoundationComp = NewObject<UPaperSpriteComponent>(this);
	FloorFoundationComp->SetupAttachment(SolidGroundCollision);
	FloorFoundationComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FloorFoundationComp->SetCastShadow(false);
	FloorFoundationComp->SetSprite(FloorFoundationSprite);
	FloorFoundationComp->SetTranslucentSortPriority(-60);
	FloorFoundationComp->SetRelativeLocation(FVector(200.0f, -14.0f, -150.0f));
	FloorFoundationComp->SetRelativeScale3D(FVector(22.0f, 1.0f, 1.5625f));
	FloorFoundationComp->RegisterComponent();

	// 3-B. 우->좌 고속 스크롤되는 바닥 타일 (Y = -10, SortPriority = -50)
	const int32 NumFloorTiles = 20;
	for (int32 Index = 0; Index < NumFloorTiles; ++Index)
	{
		UPaperSpriteComponent* TileComp = NewObject<UPaperSpriteComponent>(this);
		TileComp->SetupAttachment(SolidGroundCollision);
		TileComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		TileComp->SetCastShadow(false);
		TileComp->SetSprite(FloorTileSprite);
		TileComp->SetTranslucentSortPriority(-50);

		const float PosX = -2048.0f + Index * TileWidthWorld;
		TileComp->SetRelativeLocation(FVector(PosX, -10.0f, 2.0f));
		// 인접 타일 간 서브픽셀 틈새가 생기지 않도록 X 스케일을 미세하게 확장
		TileComp->SetRelativeScale3D(FVector(1.004f, 1.0f, 1.0f));
		TileComp->RegisterComponent();
		ScrollingFloorTiles.Add(TileComp);
	}

	// 3-C. 바닥 최상단(World Z = 0) 연속 네온 스틸 접촉 라인 (SortPriority = -45, 스크롤 시에도 수평선 깜빡임 0%)
	FloorTopEdgeComp = NewObject<UPaperSpriteComponent>(this);
	FloorTopEdgeComp->SetupAttachment(SolidGroundCollision);
	FloorTopEdgeComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FloorTopEdgeComp->SetCastShadow(false);
	FloorTopEdgeComp->SetSprite(BgPanelSprite);
	FloorTopEdgeComp->SetTranslucentSortPriority(-45);
	FloorTopEdgeComp->SetRelativeLocation(FVector(200.0f, -8.0f, 49.0f));
	FloorTopEdgeComp->SetRelativeScale3D(FVector(64.0f, 1.0f, 0.045f));
	FloorTopEdgeComp->SetSpriteColor(FLinearColor(0.42f, 0.62f, 0.92f, 0.95f));
	FloorTopEdgeComp->RegisterComponent();

	// 4. 고속 질주 & 피버 타임 애니메 스타일 스피드 라인 (SortPriority = -30)
	for (int32 i = 0; i < 8; ++i)
	{
		UPaperSpriteComponent* LineComp = NewObject<UPaperSpriteComponent>(this);
		LineComp->SetupAttachment(SolidGroundCollision);
		LineComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		LineComp->SetCastShadow(false);
		LineComp->SetSprite(BgPanelSprite);
		LineComp->SetTranslucentSortPriority(-30);
		LineComp->SetRelativeLocation(FVector(-900.0f + i * 380.0f, -18.0f, 110.0f + (i % 4) * 95.0f));
		LineComp->SetRelativeScale3D(FVector(2.8f + (i % 3) * 1.1f, 1.0f, 0.032f));
		LineComp->SetSpriteColor(FLinearColor(1.0f, 0.95f, 0.78f, 0.14f));
		LineComp->RegisterComponent();
		SpeedLines.Add(LineComp);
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

	if (SkyBackdropComp)
	{
		SkyBackdropComp->SetSpriteColor(bFever
			? FLinearColor(1.0f, 0.85f, 0.35f, 1.0f)
			: (WaveNum % 3 == 0 ? FLinearColor(0.95f, 0.55f, 0.45f, 1.0f) : FLinearColor(0.72f, 0.66f, 0.82f, 1.0f)));
	}

	if (FloorTopEdgeComp)
	{
		FloorTopEdgeComp->SetSpriteColor(bFever
			? FLinearColor(1.0f, 0.82f, 0.22f, 0.98f)
			: FLinearColor(0.42f, 0.62f, 0.92f, 0.95f));
	}

	if (!bGameOver)
	{
		const float FloorScrollSpeed = 540.0f * SpeedMult;
		FloorScrollOffset = FMath::Fmod(FloorScrollOffset + FloorScrollSpeed * DeltaTime, TileWidthWorld);
		if (FloorScrollOffset < 0.0f)
		{
			FloorScrollOffset += TileWidthWorld;
		}

		for (int32 Index = 0; Index < ScrollingFloorTiles.Num(); ++Index)
		{
			if (UPaperSpriteComponent* Tile = ScrollingFloorTiles[Index])
			{
				const float PosX = -2048.0f + Index * TileWidthWorld - FloorScrollOffset;
				Tile->SetRelativeLocation(FVector(PosX, -10.0f, 2.0f));
			}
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
			if (Loc.X < -1850.0f)
			{
				Loc.X += TotalBuildingSpan;
			}
			Building->SetRelativeLocation(Loc);
			Building->SetSpriteColor(BuildingThemeColor);
		}

		// 고속 질주 & 피버 타임 스피드 라인 스크롤
		const float LineSpeed = (bFever ? 2200.0f : 1250.0f) * SpeedMult;
		const FLinearColor LineColor = bFever
			? FLinearColor(1.0f, 0.90f, 0.25f, 0.42f)
			: FLinearColor(0.85f, 0.95f, 1.0f, FMath::Clamp((SpeedMult - 1.0f) * 0.28f + 0.08f, 0.08f, 0.32f));
		for (UPaperSpriteComponent* Line : SpeedLines)
		{
			if (!Line) continue;
			FVector L = Line->GetRelativeLocation();
			L.X -= LineSpeed * DeltaTime;
			if (L.X < -1600.0f)
			{
				L.X += 3100.0f;
			}
			Line->SetRelativeLocation(L);
			Line->SetSpriteColor(LineColor);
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
