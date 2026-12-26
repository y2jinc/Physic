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
	NextSpawnTimer = 1.00f;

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
	if (!GS || GS->IsGameOver() || GS->IsWaitingToStart())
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

	const bool bChallenge = GS && GS->IsChallengeMode();
	const bool bFever = GS && GS->IsFeverActive();
	const float EffectiveMult = GlobalMultiplier * (bChallenge ? 1.18f : 1.0f);

	AFlyingObjectBase* Obj = AcquirePooledObject();
	if (Obj)
	{
		ActiveObjects.Add(Obj);
		Obj->ActivateFlyingObject(RowToSpawn, EffectiveMult, this);
	}

	// BGM 132 BPM 반박(0.2273초)에 맞춘 리듬 싱크 스폰 + 피버 타임 황금 러시 가속
	constexpr float HalfBeatSec = 60.0f / 132.0f / 2.0f; // 0.22727s
	float RawInterval = RowToSpawn.SpawnDelay / FMath::Max(0.92f, FMath::Sqrt(EffectiveMult));
	if (bFever)
	{
		RawInterval = FMath::Min(RawInterval, HalfBeatSec * 1.5f);
	}
	const int32 QuantizedHalfBeats = FMath::Max(1, FMath::RoundToInt(RawInterval / HalfBeatSec));
	NextSpawnTimer = FMath::Max(HalfBeatSec, static_cast<float>(QuantizedHalfBeats) * HalfBeatSec);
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

	// 점진적 난이도 상승 곡선: Wave 1은 편안한 600 UU/s로 시작해 웨이브당 +45 UU/s씩 가속 (상한 1000 UU/s)
	const float BaseSpeed = 600.0f + FMath::Min(400.0f, (CurrentWaveLevel - 1) * 45.0f);
	// 복합 장갑 보스(BossArmored) 후속 간격: 초반(Wave 3) 1.35초로 넉넉히 보장 -> 후반(Wave 7+) 최소 0.65초까지 점진적 압박 강화
	const float BossFollowupDelay = FMath::Clamp(1.35f - FMath::Max(0, CurrentWaveLevel - 3) * 0.16f, 0.65f, 1.35f);

	const APhysicGameState* GS = GetWorld() ? GetWorld()->GetGameState<APhysicGameState>() : nullptr;
	const bool bChallenge = GS && GS->IsChallengeMode();

	// 챌린지 모드: 랜덤 변칙 고속 패턴 생성 (기본 모드는 100% 고정 시드 패턴 유지)
	if (bChallenge)
	{
		const EFlightLane AllLanes[3] = { EFlightLane::Low, EFlightLane::Mid, EFlightLane::High };
		for (int32 i = 0; i < 5; ++i)
		{
			const float R = FMath::FRand();
			const EObjectWeakness W = (R < 0.30f) ? EObjectWeakness::PunchOnly
				: (R < 0.58f) ? EObjectWeakness::KickOnly
				: (R < 0.76f) ? EObjectWeakness::HazardUnbreakable
				: (R < 0.88f) ? EObjectWeakness::FreeHit
				: EObjectWeakness::BossArmored;
			const EFlightLane L = (W == EObjectWeakness::BossArmored) ? EFlightLane::Mid : AllLanes[FMath::RandRange(0, 2)];
			const EFlyingTrajectory T = (W != EObjectWeakness::BossArmored && FMath::FRand() < 0.28f)
				? (FMath::RandBool() ? EFlyingTrajectory::Parabolic : EFlyingTrajectory::Bouncing)
				: EFlyingTrajectory::Linear;
			const float Delay = (W == EObjectWeakness::BossArmored) ? BossFollowupDelay : FMath::FRandRange(0.38f, 0.68f);
			AddWaveItem(L, W, BaseSpeed * (W == EObjectWeakness::BossArmored ? 0.88f : 1.05f), Delay, T, W == EObjectWeakness::BossArmored ? 380 : 140, 12);
		}
		return;
	}

	// [Wave 1] 쾌적한 초반 워밍업: 가시 기뢰·복합 장갑 없이 여유 있는 간격으로 주먹[J]/발차기[K] 리듬과 볼링 연쇄 학습
	if (CurrentWaveLevel <= 1)
	{
		const int32 IntroPattern = GeneratedPatternCounter % 3;
		if (IntroPattern == 1)
		{
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 0.96f, 0.85f);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 0.96f, 0.82f);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::KickOnly, BaseSpeed * 0.94f, 0.44f, EFlyingTrajectory::Linear, 130, 10);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 0.96f, 0.44f);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::FreeHit, BaseSpeed * 0.96f, 0.95f, EFlyingTrajectory::Linear, 150, 12);
		}
		else if (IntroPattern == 2)
		{
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::KickOnly, BaseSpeed * 0.94f, 0.42f, EFlyingTrajectory::Linear, 140, 10);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 0.96f, 0.44f);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 0.96f, 0.88f);
			AddWaveItem(EFlightLane::High, EObjectWeakness::PunchOnly, BaseSpeed * 0.94f, 0.90f, EFlyingTrajectory::Linear, 120, 9);
			AddWaveItem(EFlightLane::Low, EObjectWeakness::FreeHit, BaseSpeed * 0.94f, 0.95f, EFlyingTrajectory::Linear, 150, 12);
		}
		else
		{
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::FreeHit, BaseSpeed * 0.96f, 0.78f, EFlyingTrajectory::Linear, 150, 10);
			AddWaveItem(EFlightLane::Low, EObjectWeakness::KickOnly, BaseSpeed * 0.94f, 0.44f, EFlyingTrajectory::Linear, 130, 10);
			AddWaveItem(EFlightLane::Low, EObjectWeakness::PunchOnly, BaseSpeed * 0.96f, 0.44f);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 0.96f, 0.92f);
		}
		return;
	}

	// [Wave 2] 점진적 난이도 상승: 속도 상승 + 상·중·하 자세 전환 + 예고된 가시 기뢰 첫 등장 (복합 장갑은 Wave 3부터)
	if (CurrentWaveLevel == 2)
	{
		const int32 Wave2Pattern = GeneratedPatternCounter % 3;
		if (Wave2Pattern == 1)
		{
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.70f);
			AddWaveItem(EFlightLane::High, EObjectWeakness::PunchOnly, BaseSpeed * 0.98f, 0.76f, EFlyingTrajectory::Linear, 120, 9);
			AddWaveItem(EFlightLane::Low, EObjectWeakness::KickOnly, BaseSpeed * 0.96f, 0.38f, EFlyingTrajectory::Linear, 130, 10);
			AddWaveItem(EFlightLane::Low, EObjectWeakness::PunchOnly, BaseSpeed, 0.38f);
			AddWaveItem(EFlightLane::Low, EObjectWeakness::FreeHit, BaseSpeed, 0.86f, EFlyingTrajectory::Linear, 150, 12);
		}
		else if (Wave2Pattern == 2)
		{
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::KickOnly, BaseSpeed * 0.96f, 0.36f, EFlyingTrajectory::Linear, 140, 10);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.36f);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::HazardUnbreakable, BaseSpeed, 0.42f, EFlyingTrajectory::Linear, 200, 12);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::FreeHit, BaseSpeed, 0.88f, EFlyingTrajectory::Linear, 160, 12);
		}
		else
		{
			AddWaveItem(EFlightLane::High, EObjectWeakness::HazardUnbreakable, BaseSpeed * 0.98f, 0.82f);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.68f);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::KickOnly, BaseSpeed * 0.96f, 0.38f, EFlyingTrajectory::Linear, 140, 10);
			AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.84f);
		}
		return;
	}

	// [Wave 3+] 3웨이브마다(Wave 3, 6, 9...) 중장갑 보스 코어 공세
	// 초반(Wave 3)에는 1.35초 여유 간격으로 1-2 연계 학습, 후반(Wave 6+)으로 갈수록 점진적으로 0.65초까지 타이트해짐
	if ((CurrentWaveLevel % 3 == 0) && (GeneratedPatternCounter % 2 == 1))
	{
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::BossArmored, BaseSpeed * 0.84f, BossFollowupDelay, EFlyingTrajectory::Linear, 380, 16);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.55f);
		AddWaveItem(EFlightLane::High, EObjectWeakness::HazardUnbreakable, BaseSpeed, 0.85f);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::BossArmored, BaseSpeed * 0.84f, BossFollowupDelay, EFlyingTrajectory::Linear, 380, 16);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::KickOnly, BaseSpeed, 0.55f);
		AddWaveItem(EFlightLane::High, EObjectWeakness::FreeHit, BaseSpeed, 0.85f, EFlyingTrajectory::Linear, 200, 12);
		return;
	}

	const int32 PatternType = GeneratedPatternCounter % 6;
	switch (PatternType)
	{
	case 1:
		// 패턴 1: 고속 리듬 콤보 + 중단 기뢰(저스트 회피 -> 반격 크리티컬 유도)
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.62f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::HazardUnbreakable, BaseSpeed * 1.02f, 0.66f, EFlyingTrajectory::Linear, 180, 10);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::PunchOnly, BaseSpeed, 0.58f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::KickOnly, BaseSpeed * 0.98f, 0.35f, EFlyingTrajectory::Linear, 130, 10);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.35f);
		AddWaveItem(EFlightLane::High, EObjectWeakness::PunchOnly, BaseSpeed, 0.76f);
		break;

	case 2:
		// 패턴 2: 상·중·하 스탠스 체인지 + 가시 기뢰
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.60f);
		AddWaveItem(EFlightLane::High, EObjectWeakness::PunchOnly, BaseSpeed, 0.66f, EFlyingTrajectory::Linear, 120, 9);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::KickOnly, BaseSpeed * 0.98f, 0.36f, EFlyingTrajectory::Linear, 130, 10);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::PunchOnly, BaseSpeed, 0.36f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::HazardUnbreakable, BaseSpeed, 0.76f, EFlyingTrajectory::Linear, 180, 12);
		break;

	case 3:
		// 패턴 3: 볼링 스트라이크 + 가시 기뢰 혼합 대열
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::KickOnly, BaseSpeed * 0.96f, 0.34f, EFlyingTrajectory::Linear, 140, 10);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.34f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.36f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::HazardUnbreakable, BaseSpeed, 0.38f, EFlyingTrajectory::Linear, 200, 12);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::FreeHit, BaseSpeed, 0.78f, EFlyingTrajectory::Linear, 160, 12);
		break;

	case 4:
		// 패턴 4: 가시 기뢰 회피 + 2단 복합 장갑 보스 타겟 (초반 1.35초 -> 후반 0.65초 동적 간격)
		AddWaveItem(EFlightLane::High, EObjectWeakness::HazardUnbreakable, BaseSpeed, 0.82f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::BossArmored, BaseSpeed * 0.84f, BossFollowupDelay, EFlyingTrajectory::Linear, 250, 14);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.45f);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::PunchOnly, BaseSpeed, 0.78f);
		break;

	case 5:
		// 패턴 5: 포물선/바운스 변칙 궤적 콤비네이션
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.62f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::KickOnly, BaseSpeed * 0.96f, 0.44f, EFlyingTrajectory::Bouncing, 140, 10);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed * 0.96f, 0.64f, EFlyingTrajectory::Parabolic);
		AddWaveItem(EFlightLane::Low, EObjectWeakness::HazardUnbreakable, BaseSpeed, 0.76f, EFlyingTrajectory::Linear, 180, 12);
		break;

	default:
		// 패턴 0: 상·중·하 기뢰 압박 & 복합 장갑 러시 (초반 1.35초 -> 후반 0.65초 동적 간격)
		AddWaveItem(EFlightLane::Low, EObjectWeakness::HazardUnbreakable, BaseSpeed, 0.66f);
		AddWaveItem(EFlightLane::High, EObjectWeakness::FreeHit, BaseSpeed, 0.72f, EFlyingTrajectory::Linear, 150, 10);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::HazardUnbreakable, BaseSpeed, 0.82f);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::BossArmored, BaseSpeed * 0.84f, BossFollowupDelay, EFlyingTrajectory::Linear, 250, 14);
		AddWaveItem(EFlightLane::Mid, EObjectWeakness::PunchOnly, BaseSpeed, 0.78f);
		break;
	}
}
