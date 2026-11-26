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
	NextSpawnTimer = 0.70f;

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

	// 속도 및 글로벌 배속에 맞춘 스폰 간격 (최소 0.22초 보장)
	const float SpeedAdjustedInterval = RowToSpawn.SpawnDelay / FMath::Max(0.95f, FMath::Sqrt(GlobalMultiplier));
	NextSpawnTimer = FMath::Max(0.22f, SpeedAdjustedInterval);
}

void AObjectWaveSpawner::RefillProceduralWaveQueue(int32 CurrentWaveLevel)
{
	++GeneratedPatternCounter;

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

	// 긴장감 있는 아케이드 비행 속도 (Wave 1: 760 UU/s -> 웨이브당 +38 UU/s, 상한 1080 UU/s)
	const float BaseSpeed = 760.0f + FMath::Min(320.0f, (CurrentWaveLevel - 1) * 38.0f);

	// [Wave 1] 본격 아케이드 오프닝: 상·중·하 자세 전환, 발차기 볼링 연쇄, 가시 기뢰 회피까지 빠르게 전개
	if (CurrentWaveLevel <= 1)
	{
		const int32 IntroPattern = GeneratedPatternCounter % 3;
		if (IntroPattern == 1)
		{
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.62f);
			AddWaveItem(EFlightLane::Low, EObjectWeakness::PunchOnly, BaseSpeed, 0.60f);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::KickOnly, BaseSpeed * 0.96f, 0.34f, EFlyingTrajectory::Linear, 130, 10);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.34f);
			AddWaveItem(EFlightLane::High, EObjectWeakness::FreeHit, BaseSpeed, 0.72f, EFlyingTrajectory::Linear, 150, 12);
		}
		else if (IntroPattern == 2)
		{
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::KickOnly, BaseSpeed * 0.96f, 0.32f, EFlyingTrajectory::Linear, 140, 10);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.34f);
			AddWaveItem(EFlightLane::High, EObjectWeakness::PunchOnly, BaseSpeed, 0.64f, EFlyingTrajectory::Linear, 120, 9);
			AddWaveItem(EFlightLane::Low, EObjectWeakness::PunchOnly, BaseSpeed, 0.62f, EFlyingTrajectory::Linear, 120, 9);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::HazardUnbreakable, BaseSpeed, 0.72f, EFlyingTrajectory::Linear, 180, 12);
		}
		else
		{
			AddWaveItem(EFlightLane::High, EObjectWeakness::HazardUnbreakable, BaseSpeed, 0.68f);
			AddWaveItem(EFlightLane::Low, EObjectWeakness::KickOnly, BaseSpeed * 0.96f, 0.34f, EFlyingTrajectory::Linear, 130, 10);
			AddWaveItem(EFlightLane::Low, EObjectWeakness::PunchOnly, BaseSpeed, 0.34f);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.68f);
		}
		return;
	}

	// [Wave 2] 상·중·하 고속 전환 + 가시 기뢰 + 포물선/바운스 + 2단 복합 장갑 첫 등장
	if (CurrentWaveLevel == 2)
	{
		const int32 Wave2Pattern = GeneratedPatternCounter % 3;
		if (Wave2Pattern == 1)
		{
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.56f);
			AddWaveItem(EFlightLane::High, EObjectWeakness::PunchOnly, BaseSpeed, 0.60f, EFlyingTrajectory::Linear, 120, 9);
			AddWaveItem(EFlightLane::Low, EObjectWeakness::KickOnly, BaseSpeed * 0.98f, 0.32f, EFlyingTrajectory::Linear, 130, 10);
			AddWaveItem(EFlightLane::Low, EObjectWeakness::PunchOnly, BaseSpeed, 0.32f);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::HazardUnbreakable, BaseSpeed, 0.68f, EFlyingTrajectory::Linear, 200, 12);
		}
		else if (Wave2Pattern == 2)
		{
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::KickOnly, BaseSpeed * 0.96f, 0.32f, EFlyingTrajectory::Linear, 140, 10);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.32f);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::HazardUnbreakable, BaseSpeed, 0.36f, EFlyingTrajectory::Linear, 200, 12);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 0.98f, 0.68f, EFlyingTrajectory::Parabolic, 160, 12);
		}
		else
		{
			AddWaveItem(EFlightLane::High, EObjectWeakness::HazardUnbreakable, BaseSpeed, 0.66f);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::BossArmored, BaseSpeed * 0.88f, 0.46f, EFlyingTrajectory::Linear, 260, 14);
			AddWaveItem(EFlightLane::Low, EObjectWeakness::KickOnly, BaseSpeed * 0.98f, 0.34f, EFlyingTrajectory::Bouncing, 140, 10);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.68f);
		}
		return;
	}

	// [Wave 3+] 3웨이브마다(Wave 3, 6, 9...) 중장갑 보스 코어 집중 공세 (속도 0.90배)
	if ((CurrentWaveLevel % 3 == 0) && (GeneratedPatternCounter % 2 == 1))
	{
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::BossArmored, BaseSpeed * 0.90f, 0.44f, EFlyingTrajectory::Linear, 380, 16);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.32f);
		AddWaveItem(EFlightLane::High, EObjectWeakness::HazardUnbreakable, BaseSpeed, 0.62f);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::BossArmored, BaseSpeed * 0.90f, 0.44f, EFlyingTrajectory::Linear, 380, 16);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::KickOnly, BaseSpeed, 0.34f);
		AddWaveItem(EFlightLane::High, EObjectWeakness::FreeHit, BaseSpeed, 0.68f, EFlyingTrajectory::Linear, 200, 12);
		return;
	}

	const int32 PatternType = GeneratedPatternCounter % 6;
	switch (PatternType)
	{
	case 1:
		// 패턴 1: 고속 리듬 콤보
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.54f);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::PunchOnly, BaseSpeed, 0.52f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::KickOnly, BaseSpeed * 0.98f, 0.32f, EFlyingTrajectory::Linear, 130, 10);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.32f);
		AddWaveItem(EFlightLane::High, EObjectWeakness::PunchOnly, BaseSpeed, 0.66f);
		break;

	case 2:
		// 패턴 2: 상·중·하 고속 스탠스 체인지
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.52f);
		AddWaveItem(EFlightLane::High, EObjectWeakness::PunchOnly, BaseSpeed, 0.56f, EFlyingTrajectory::Linear, 120, 9);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::KickOnly, BaseSpeed * 0.98f, 0.32f, EFlyingTrajectory::Linear, 130, 10);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::PunchOnly, BaseSpeed, 0.32f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::HazardUnbreakable, BaseSpeed, 0.66f, EFlyingTrajectory::Linear, 180, 12);
		break;

	case 3:
		// 패턴 3: 볼링 스트라이크 + 가시 기뢰 혼합 대열
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::KickOnly, BaseSpeed * 0.96f, 0.30f, EFlyingTrajectory::Linear, 140, 10);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.30f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.32f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::HazardUnbreakable, BaseSpeed, 0.34f, EFlyingTrajectory::Linear, 200, 12);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::FreeHit, BaseSpeed, 0.68f, EFlyingTrajectory::Linear, 160, 12);
		break;

	case 4:
		// 패턴 4: 가시 기뢰 회피 + 2단 복합 장갑 보스 타겟
		AddWaveItem(EFlightLane::High, EObjectWeakness::HazardUnbreakable, BaseSpeed, 0.62f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::BossArmored, BaseSpeed * 0.90f, 0.44f, EFlyingTrajectory::Linear, 250, 14);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.34f);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::PunchOnly, BaseSpeed, 0.66f);
		break;

	case 5:
		// 패턴 5: 포물선/바운스 변칙 궤적 콤비네이션
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.54f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::KickOnly, BaseSpeed * 0.98f, 0.40f, EFlyingTrajectory::Bouncing, 140, 10);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 0.98f, 0.56f, EFlyingTrajectory::Parabolic);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::HazardUnbreakable, BaseSpeed, 0.66f, EFlyingTrajectory::Linear, 180, 12);
		break;

	default:
		// 패턴 0: 상·중·하 기뢰 압박 & 복합 장갑 러시
		AddWaveItem(EFlightLane::Low, EObjectWeakness::HazardUnbreakable, BaseSpeed, 0.54f);
		AddWaveItem(EFlightLane::High, EObjectWeakness::FreeHit, BaseSpeed, 0.56f, EFlyingTrajectory::Linear, 150, 10);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::HazardUnbreakable, BaseSpeed, 0.64f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::BossArmored, BaseSpeed * 0.90f, 0.44f, EFlyingTrajectory::Linear, 250, 14);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.66f);
		break;
	}
}
