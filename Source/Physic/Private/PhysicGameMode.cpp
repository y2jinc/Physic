#include "PhysicGameMode.h"
#include "PhysicGameState.h"
#include "PhysicPlayerCharacter.h"
#include "PhysicPlayerController.h"
#include "PhysicStageScenery.h"
#include "ObjectWaveSpawner.h"
#include "FragmentPoolSubsystem.h"
#include "PhysicAudioSynth.h"
#include "PhysicSpriteFactory.h"
#include "PhysicTypes.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

APhysicGameMode::APhysicGameMode()
{
	PrimaryActorTick.bCanEverTick = true;

	DefaultPawnClass = APhysicPlayerCharacter::StaticClass();
	PlayerControllerClass = APhysicPlayerController::StaticClass();
	GameStateClass = APhysicGameState::StaticClass();
}

void APhysicGameMode::BeginPlay()
{
	Super::BeginPlay();

	EnsureStageAndSpawner();

	// 게임 시작 전(타이틀 화면 뒤) 모든 2D 스프라이트·플립북 및 BGM/효과음 PCM 캐시를 사전 예열해 플레이 중 프레임 튐 제거
	UPhysicSpriteFactory::PrewarmAllAssets();
	UPhysicAudioSynth::PrewarmAudioCaches();

	if (UWorld* World = GetWorld())
	{
		if (UFragmentPoolSubsystem* FragPool = World->GetSubsystem<UFragmentPoolSubsystem>())
		{
			FragPool->PrewarmPool(72);
		}
	}

	if (FParse::Param(FCommandLine::Get(), TEXT("AutoDemo")))
	{
		RestartRound();
	}
	else
	{
		PrepareTitleScreen();
	}
}

void APhysicGameMode::PrepareTitleScreen()
{
	EnsureStageAndSpawner();

	// 게임 시작 전(타이틀 화면 뒤) 모든 2D 스프라이트·플립북 및 BGM/효과음 PCM 캐시를 사전 예열해 플레이 중 프레임 튐 제거
	UPhysicSpriteFactory::PrewarmAllAssets();
	UPhysicAudioSynth::PrewarmAudioCaches();

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (APhysicGameState* GS = GetGameState<APhysicGameState>())
	{
		GS->ResetStateForNewGame(false);
	}

	if (UFragmentPoolSubsystem* FragPool = World->GetSubsystem<UFragmentPoolSubsystem>())
	{
		FragPool->ReclaimAllFragments();
	}

	if (IsValid(WaveSpawner))
	{
		WaveSpawner->ResetAndStartWaves();
	}

	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		APhysicPlayerCharacter* PlayerChar = Cast<APhysicPlayerCharacter>(PC->GetPawn());
		if (!IsValid(PlayerChar))
		{
			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			PlayerChar = World->SpawnActor<APhysicPlayerCharacter>(
				APhysicPlayerCharacter::StaticClass(),
				FVector(PhysicConstants::PlayerRunnerX, 0.0f, 92.0f),
				FRotator::ZeroRotator,
				SpawnParams
			);
			if (PlayerChar)
			{
				PC->Possess(PlayerChar);
			}
		}

		if (PlayerChar)
		{
			PlayerChar->ResetCharacterForNewRound();
		}
	}
}

void APhysicGameMode::EnsureStageAndSpawner()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 1. 무대 액터(바닥 콜리전 + 스크롤 배경 + 타격 존) 보장
	for (TActorIterator<APhysicStageScenery> It(World); It; ++It)
	{
		StageScenery = *It;
		break;
	}
	if (!IsValid(StageScenery))
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		StageScenery = World->SpawnActor<APhysicStageScenery>(
			APhysicStageScenery::StaticClass(),
			FVector::ZeroVector,
			FRotator::ZeroRotator,
			SpawnParams
		);
	}

	// 2. 웨이브 스포너 보장
	for (TActorIterator<AObjectWaveSpawner> It(World); It; ++It)
	{
		WaveSpawner = *It;
		break;
	}
	if (!IsValid(WaveSpawner))
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		WaveSpawner = World->SpawnActor<AObjectWaveSpawner>(
			AObjectWaveSpawner::StaticClass(),
			FVector(PhysicConstants::SpawnerStartX, 0.0f, PhysicConstants::GetLaneHeightZ(EFlightLane::Mid)),
			FRotator::ZeroRotator,
			SpawnParams
		);
	}
}

void APhysicGameMode::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (APhysicGameState* GS = GetGameState<APhysicGameState>())
	{
		GS->TickGameState(DeltaTime);
	}
}

void APhysicGameMode::RestartRound()
{
	EnsureStageAndSpawner();

	// 게임 시작 전(타이틀 화면 뒤) 모든 2D 스프라이트·플립북 및 BGM/효과음 PCM 캐시를 사전 예열해 플레이 중 프레임 튐 제거
	UPhysicSpriteFactory::PrewarmAllAssets();
	UPhysicAudioSynth::PrewarmAudioCaches();

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (APhysicGameState* GS = GetGameState<APhysicGameState>())
	{
		GS->ResetStateForNewGame(true);
	}

	if (UFragmentPoolSubsystem* FragPool = World->GetSubsystem<UFragmentPoolSubsystem>())
	{
		FragPool->ReclaimAllFragments();
	}

	if (IsValid(WaveSpawner))
	{
		WaveSpawner->ResetAndStartWaves();
	}

	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		APhysicPlayerCharacter* PlayerChar = Cast<APhysicPlayerCharacter>(PC->GetPawn());
		if (!IsValid(PlayerChar))
		{
			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			PlayerChar = World->SpawnActor<APhysicPlayerCharacter>(
				APhysicPlayerCharacter::StaticClass(),
				FVector(PhysicConstants::PlayerRunnerX, 0.0f, 92.0f),
				FRotator::ZeroRotator,
				SpawnParams
			);
			if (PlayerChar)
			{
				PC->Possess(PlayerChar);
			}
		}

		if (PlayerChar)
		{
			PlayerChar->ResetCharacterForNewRound();
		}
	}
}
