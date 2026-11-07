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
	NextSpawnTimer = 1.35f;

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

	// 웨이브가 높아져도 보고 반응할 수 있도록 최소 스폰 간격 0.42초 보장
	const float SpeedAdjustedInterval = RowToSpawn.SpawnDelay / FMath::Max(0.90f, FMath::Sqrt(GlobalMultiplier));
	NextSpawnTimer = FMath::Max(0.42f, SpeedAdjustedInterval);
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

	// 초·중반 진입 장벽을 낮춘 쾌적한 비행 속도 (Wave 1: 520 UU/s -> 웨이브당 +20 UU/s, 상한 700 UU/s)
	const float BaseSpeed = 520.0f + FMath::Min(180.0f, (CurrentWaveLevel - 1) * 20.0f);

	// [Wave 1] 입문 워밍업 구간: 위험물(가시)이나 복합 장갑 없이 주먹[J] / 발차기[K] 볼링 연쇄의 손맛만 편안하게 학습!
	if (CurrentWaveLevel <= 1)
	{
		const int32 IntroPattern = GeneratedPatternCounter % 3;
		if (IntroPattern == 1)
		{
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 0.95f, 0.95f);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 0.95f, 0.90f);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::KickOnly, BaseSpeed * 0.92f, 0.48f, EFlyingTrajectory::Linear, 130, 10);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 0.95f, 0.48f);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::FreeHit, BaseSpeed * 0.95f, 1.15f, EFlyingTrajectory::Linear, 150, 12);
		}
		else if (IntroPattern == 2)
		{
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::KickOnly, BaseSpeed * 0.92f, 0.46f, EFlyingTrajectory::Linear, 140, 10);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 0.95f, 0.46f);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 0.95f, 1.05f);
			AddWaveItem(EFlightLane::High, EObjectWeakness::PunchOnly, BaseSpeed * 0.92f, 1.05f, EFlyingTrajectory::Linear, 120, 9);
			AddWaveItem(EFlightLane::Low, EObjectWeakness::FreeHit, BaseSpeed * 0.92f, 1.15f, EFlyingTrajectory::Linear, 150, 12);
		}
		else
		{
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::FreeHit, BaseSpeed * 0.95f, 0.85f, EFlyingTrajectory::Linear, 150, 10);
			AddWaveItem(EFlightLane::Low, EObjectWeakness::KickOnly, BaseSpeed * 0.92f, 0.48f, EFlyingTrajectory::Linear, 130, 10);
			AddWaveItem(EFlightLane::Low, EObjectWeakness::PunchOnly, BaseSpeed * 0.95f, 0.48f);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 0.95f, 1.15f);
		}
		return;
	}

	// [Wave 2] 상·중·하 자세 전환 + 충분한 예고 간격(1.0초)을 둔 회피 장애물 첫 등장 (복합 장갑은 아직 미등장)
	if (CurrentWaveLevel == 2)
	{
		const int32 Wave2Pattern = GeneratedPatternCounter % 3;
		if (Wave2Pattern == 1)
		{
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.82f);
			AddWaveItem(EFlightLane::High, EObjectWeakness::PunchOnly, BaseSpeed * 0.96f, 0.92f, EFlyingTrajectory::Linear, 120, 9);
			AddWaveItem(EFlightLane::Low, EObjectWeakness::KickOnly, BaseSpeed * 0.95f, 0.45f, EFlyingTrajectory::Linear, 130, 10);
			AddWaveItem(EFlightLane::Low, EObjectWeakness::PunchOnly, BaseSpeed, 0.45f);
			AddWaveItem(EFlightLane::Low, EObjectWeakness::FreeHit, BaseSpeed, 1.10f, EFlyingTrajectory::Linear, 150, 12);
		}
		else if (Wave2Pattern == 2)
		{
			// 앞쪽 발차기 드럼통으로 뒤쪽 위험물까지 한 번에 볼링 스트라이크로 날려버릴 수 있는 통쾌한 구성!
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::KickOnly, BaseSpeed * 0.94f, 0.44f, EFlyingTrajectory::Linear, 140, 10);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.44f);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::HazardUnbreakable, BaseSpeed, 0.48f, EFlyingTrajectory::Linear, 200, 12);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::FreeHit, BaseSpeed, 1.15f, EFlyingTrajectory::Linear, 160, 12);
		}
		else
		{
			AddWaveItem(EFlightLane::High, EObjectWeakness::HazardUnbreakable, BaseSpeed * 0.95f, 1.00f);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.80f);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::KickOnly, BaseSpeed * 0.95f, 0.46f, EFlyingTrajectory::Linear, 140, 10);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 1.10f);
		}
		return;
	}

	// [Wave 3+] 3웨이브마다(Wave 3, 6, 9...) 중장갑 보스 코어 공세 (속도 0.78배 감속 & 충분한 후속 간격 보장)
	if ((CurrentWaveLevel % 3 == 0) && (GeneratedPatternCounter % 2 == 1))
	{
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::BossArmored, BaseSpeed * 0.78f, 0.62f, EFlyingTrajectory::Linear, 380, 16);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 0.95f, 0.48f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 0.95f, 1.05f);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::BossArmored, BaseSpeed * 0.78f, 0.62f, EFlyingTrajectory::Linear, 380, 16);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::KickOnly, BaseSpeed * 0.95f, 0.48f);
		AddWaveItem(EFlightLane::High, EObjectWeakness::FreeHit, BaseSpeed * 0.95f, 1.15f, EFlyingTrajectory::Linear, 200, 12);
		return;
	}

	const int32 PatternType = GeneratedPatternCounter % 6;
	switch (PatternType)
	{
	case 1:
		// 패턴 1: 기본 리듬 콤보 (중단 주먹 x2 -> 중단 발차기 드럼통 -> 뒤따르는 상자 도미노)
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.82f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.78f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::KickOnly, BaseSpeed * 0.96f, 0.45f, EFlyingTrajectory::Linear, 130, 10);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.45f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 1.05f);
		break;

	case 2:
		// 패턴 2: 상·중·하 스탠스 체인지 (중단 주먹 -> 상단 점프 주먹 -> 하단 숙여 발차기 반사 도미노)
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.80f);
		AddWaveItem(EFlightLane::High, EObjectWeakness::PunchOnly, BaseSpeed * 0.96f, 0.88f, EFlyingTrajectory::Linear, 120, 9);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::KickOnly, BaseSpeed * 0.95f, 0.46f, EFlyingTrajectory::Linear, 130, 10);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::PunchOnly, BaseSpeed, 0.46f);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::FreeHit, BaseSpeed, 1.08f, EFlyingTrajectory::Linear, 150, 12);
		break;

	case 3:
		// 패턴 3: 볼링 스트라이크 특화 (발차기 드럼통 바로 뒤에 도미노 대열 배치!)
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::KickOnly, BaseSpeed * 0.92f, 0.44f, EFlyingTrajectory::Linear, 140, 10);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.44f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.44f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::HazardUnbreakable, BaseSpeed, 0.46f, EFlyingTrajectory::Linear, 200, 12);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::FreeHit, BaseSpeed, 1.12f, EFlyingTrajectory::Linear, 160, 12);
		break;

	case 4:
		// 패턴 4: 여유 있는 가시 철퇴 회피 + 2단 복합 장갑 보스 타겟 (1타 주먹[J] -> 2타 발차기[K] 볼링 반사!)
		AddWaveItem(EFlightLane::High, EObjectWeakness::HazardUnbreakable, BaseSpeed * 0.95f, 0.98f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::BossArmored, BaseSpeed * 0.78f, 0.62f, EFlyingTrajectory::Linear, 250, 14);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 0.96f, 0.46f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 0.96f, 1.08f);
		break;

	case 5:
		// 패턴 5: 포물선/바운스 궤적 입문 (넉넉한 간격으로 배치하여 궤적을 눈으로 보고 타격 가능)
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 0.96f, 0.78f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::KickOnly, BaseSpeed * 0.92f, 0.56f, EFlyingTrajectory::Bouncing, 140, 10);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 0.94f, 0.85f, EFlyingTrajectory::Parabolic);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::FreeHit, BaseSpeed * 0.96f, 1.08f, EFlyingTrajectory::Linear, 160, 12);
		break;

	default:
		// 패턴 0: 골든 스타 보너스 & 중단 가시 철퇴 저스트 회피(Shift) 찬스
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::FreeHit, BaseSpeed, 0.75f, EFlyingTrajectory::Linear, 150, 10);
		AddWaveItem(EFlightLane::High, EObjectWeakness::FreeHit, BaseSpeed * 0.96f, 0.85f, EFlyingTrajectory::Linear, 150, 10);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::HazardUnbreakable, BaseSpeed * 0.96f, 1.02f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::BossArmored, BaseSpeed * 0.78f, 0.62f, EFlyingTrajectory::Linear, 250, 14);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 0.96f, 1.05f);
		break;
	}
}
