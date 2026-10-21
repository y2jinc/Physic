#include "ObjectWaveSpawner.h"
#include "FlyingObjectBase.h"
#include "PhysicGameState.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"

AObjectWaveSpawner::AObjectWaveSpawner()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AObjectWaveSpawner::BeginPlay()
{
	Super::BeginPlay();
	PrewarmObjectPool(36);
	ResetAndStartWaves();
}

void AObjectWaveSpawner::PrewarmObjectPool(int32 PoolCount)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const int32 CurrentTotal = InactiveObjectPool.Num() + ActiveObjects.Num();
	for (int32 Index = CurrentTotal; Index < PoolCount; ++Index)
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AFlyingObjectBase* NewObj = World->SpawnActor<AFlyingObjectBase>(
			AFlyingObjectBase::StaticClass(),
			FVector(2500.0f, 0.0f, -1000.0f),
			FRotator::ZeroRotator,
			SpawnParams
		);

		if (NewObj)
		{
			NewObj->DeactivateFlyingObject();
			InactiveObjectPool.Add(NewObj);
		}
	}
}

AFlyingObjectBase* AObjectWaveSpawner::AcquirePooledObject()
{
	while (InactiveObjectPool.Num() > 0)
	{
		TObjectPtr<AFlyingObjectBase> Candidate = InactiveObjectPool.Pop(EAllowShrinking::No);
		if (IsValid(Candidate))
		{
			return Candidate;
		}
	}

	PrewarmObjectPool(InactiveObjectPool.Num() + ActiveObjects.Num() + 8);
	return InactiveObjectPool.Num() > 0 ? InactiveObjectPool.Pop(EAllowShrinking::No).Get() : nullptr;
}

void AObjectWaveSpawner::ResetAndStartWaves()
{
	TArray<TObjectPtr<AFlyingObjectBase>> CopyActive = ActiveObjects;
	ActiveObjects.Reset();

	for (TObjectPtr<AFlyingObjectBase> Obj : CopyActive)
	{
		if (IsValid(Obj))
		{
			Obj->DeactivateFlyingObject();
			InactiveObjectPool.AddUnique(Obj);
		}
	}

	PendingWaveQueue.Reset();
	DataTableRowIndex = 0;
	GeneratedPatternCounter = 0;
	NextSpawnTimer = 0.85f;

	RefillProceduralWaveQueue(1);
}

void AObjectWaveSpawner::ReturnObjectToPool(AFlyingObjectBase* ObjectActor)
{
	if (!ObjectActor)
	{
		return;
	}

	ActiveObjects.RemoveSingleSwap(ObjectActor);
	ObjectActor->DeactivateFlyingObject();
	InactiveObjectPool.AddUnique(ObjectActor);
}

void AObjectWaveSpawner::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	UWorld* World = GetWorld();
	APhysicGameState* GS = World ? World->GetGameState<APhysicGameState>() : nullptr;
	if (!GS || GS->IsGameOver())
	{
		return;
	}

	NextSpawnTimer -= DeltaTime;
	if (NextSpawnTimer <= 0.0f)
	{
		SpawnFromNextWaveRow();
	}
}

void AObjectWaveSpawner::SpawnFromNextWaveRow()
{
	UWorld* World = GetWorld();
	APhysicGameState* GS = World ? World->GetGameState<APhysicGameState>() : nullptr;
	const int32 WaveLevel = GS ? GS->GetStageWaveNumber() : 1;
	const float GlobalMultiplier = GS ? GS->GetScrollSpeedMultiplier() : 1.0f;

	FFlyingObjectWaveRow RowToSpawn;
	bool bHasRow = false;

	if (WaveDataTable)
	{
		TArray<FFlyingObjectWaveRow*> AllRows;
		WaveDataTable->GetAllRows<FFlyingObjectWaveRow>(TEXT("ObjectWaveSpawner"), AllRows);
		if (AllRows.Num() > 0)
		{
			RowToSpawn = *AllRows[DataTableRowIndex % AllRows.Num()];
			++DataTableRowIndex;
			bHasRow = true;
		}
	}

	if (!bHasRow)
	{
		if (PendingWaveQueue.Num() == 0)
		{
			RefillProceduralWaveQueue(WaveLevel);
		}

		if (PendingWaveQueue.Num() > 0)
		{
			RowToSpawn = PendingWaveQueue[0];
			PendingWaveQueue.RemoveAt(0, EAllowShrinking::No);
			bHasRow = true;
		}
	}

	if (!bHasRow)
	{
		NextSpawnTimer = 0.75f;
		return;
	}

	AFlyingObjectBase* Obj = AcquirePooledObject();
	if (Obj)
	{
		ActiveObjects.Add(Obj);
		Obj->ActivateFlyingObject(RowToSpawn, GlobalMultiplier, this);
	}

	// 웨이브가 높아질수록 스폰 간격이 쫀쫀해지되 최소 0.22초 보장
	const float SpeedAdjustedInterval = RowToSpawn.SpawnDelay / FMath::Max(0.85f, FMath::Sqrt(GlobalMultiplier));
	NextSpawnTimer = FMath::Max(0.22f, SpeedAdjustedInterval);
}

void AObjectWaveSpawner::RefillProceduralWaveQueue(int32 CurrentWaveLevel)
{
	++GeneratedPatternCounter;
	const int32 PatternType = GeneratedPatternCounter % 6;

	auto AddWaveItem = [this](
		EFlightLane Lane,
		EObjectWeakness Weakness,
		float Speed,
		float DelayAfter,
		EFlyingTrajectory Trajectory = EFlyingTrajectory::Linear,
		int32 Score = 100,
		int32 Fragments = 8)
	{
		FFlyingObjectWaveRow Row;
		Row.SpawnDelay = DelayAfter;
		Row.FlightLane = Lane;
		Row.WeaknessType = Weakness;
		Row.TrajectoryType = Trajectory;
		Row.FlightSpeed = Speed;
		Row.VisualScale = 1.0f;
		Row.BaseScore = Score;
		Row.FragmentCount = Fragments;
		PendingWaveQueue.Add(Row);
	};

	const float BaseSpeed = 720.0f + FMath::Min(280.0f, (CurrentWaveLevel - 1) * 32.0f);

	// 3웨이브마다(Wave 3, 6, 9...) 중장갑 보스 코어 집중 공세(Boss Wave Barrage) 발동!
	if (CurrentWaveLevel >= 3 && (CurrentWaveLevel % 3 == 0) && (GeneratedPatternCounter % 2 == 1))
	{
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::BossArmored, BaseSpeed * 0.88f, 0.36f, EFlyingTrajectory::Linear, 380, 16);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.30f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.30f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::HazardUnbreakable, BaseSpeed, 0.58f, EFlyingTrajectory::Linear, 220, 12);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::BossArmored, BaseSpeed * 0.90f, 0.36f, EFlyingTrajectory::Linear, 380, 16);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::KickOnly, BaseSpeed, 0.32f);
		AddWaveItem(EFlightLane::High, EObjectWeakness::FreeHit, BaseSpeed, 0.85f, EFlyingTrajectory::Linear, 200, 12);
		return;
	}

	switch (PatternType)
	{
	case 1:
		// 패턴 1: 기본 워밍업 콤보 (중단 주먹 상자 x2 -> 중단 발차기 드럼통 -> 뒤따르는 상자 도미노)
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.72f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.68f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::KickOnly, BaseSpeed, 0.34f, EFlyingTrajectory::Linear, 130, 10);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 1.02f, 0.34f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 1.04f, 0.90f);
		break;

	case 2:
		// 패턴 2: 상·중·하 스탠스 체인지 (중단 주먹 -> 상단 점프 주먹 -> 하단 숙여 발차기 반사 도미노)
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.65f);
		AddWaveItem(EFlightLane::High, EObjectWeakness::PunchOnly, BaseSpeed, 0.72f, EFlyingTrajectory::Linear, 120, 9);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::KickOnly, BaseSpeed, 0.35f, EFlyingTrajectory::Linear, 130, 10);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::PunchOnly, BaseSpeed, 0.35f);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::FreeHit, BaseSpeed, 0.92f, EFlyingTrajectory::Linear, 150, 12);
		break;

	case 3:
		// 패턴 3: 볼링 스트라이크 특화 (발차기 드럼통 바로 뒤에 4연속 도미노 대열 배치!)
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::KickOnly, BaseSpeed * 0.96f, 0.28f, EFlyingTrajectory::Linear, 140, 10);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.28f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.28f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::HazardUnbreakable, BaseSpeed, 0.28f, EFlyingTrajectory::Linear, 200, 12);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::FreeHit, BaseSpeed, 0.95f, EFlyingTrajectory::Linear, 160, 12);
		break;

	case 4:
		// 패턴 4: 가시 철퇴 회피 + 2단 복합 장갑 보스 타겟 등장! (1타 주먹[J]으로 장갑 파쇄 -> 2타 발차기[K]로 볼링 반사!)
		AddWaveItem(EFlightLane::High, EObjectWeakness::HazardUnbreakable, BaseSpeed * 1.05f, 0.68f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::BossArmored, BaseSpeed * 0.88f, 0.36f, EFlyingTrajectory::Linear, 250, 14);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.34f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.34f);
		AddWaveItem(EFlightLane::High, EObjectWeakness::KickOnly, BaseSpeed, 0.90f, EFlyingTrajectory::Linear, 140, 10);
		break;

	case 5:
		// 패턴 5: 주먹/발차기 고속 교차 리듬 + 포물선/바운스 궤적 + 복합 장갑 타겟
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 1.05f, 0.52f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::KickOnly, BaseSpeed * 1.05f, 0.32f, EFlyingTrajectory::Bouncing, 140, 10);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 1.05f, 0.56f, EFlyingTrajectory::Parabolic);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::BossArmored, BaseSpeed * 0.90f, 0.36f, EFlyingTrajectory::Linear, 260, 14);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::FreeHit, BaseSpeed * 1.05f, 0.88f, EFlyingTrajectory::Linear, 160, 12);
		break;

	default:
		// 패턴 0: 골든 스타 보너스 & 중단 가시 철퇴 저스트 회피(Shift) 찬스
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::FreeHit, BaseSpeed, 0.55f, EFlyingTrajectory::Linear, 150, 10);
		AddWaveItem(EFlightLane::High, EObjectWeakness::FreeHit, BaseSpeed, 0.62f, EFlyingTrajectory::Linear, 150, 10);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::HazardUnbreakable, BaseSpeed * 1.08f, 0.72f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::BossArmored, BaseSpeed * 0.90f, 0.38f, EFlyingTrajectory::Linear, 250, 14);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::KickOnly, BaseSpeed, 0.32f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.85f);
		break;
	}
}
