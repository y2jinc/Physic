#include "FragmentPoolSubsystem.h"
#include "PhysicFragmentActor.h"
#include "Engine/World.h"

void UFragmentPoolSubsystem::PrewarmPool(int32 DesiredPoolSize)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const int32 CurrentTotal = InactivePool.Num() + ActiveFragments.Num();
	for (int32 i = CurrentTotal; i < DesiredPoolSize; ++i)
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (APhysicFragmentActor* NewFrag = World->SpawnActor<APhysicFragmentActor>(APhysicFragmentActor::StaticClass(), FVector(0.0f, 0.0f, -2000.0f), FRotator::ZeroRotator, SpawnParams))
		{
			NewFrag->DeactivateFragment();
			InactivePool.Add(NewFrag);
		}
	}

	const int32 CurrentRings = InactiveRingPool.Num() + ActiveImpactRings.Num();
	for (int32 i = CurrentRings; i < 20; ++i)
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (APhysicImpactRingActor* NewRing = World->SpawnActor<APhysicImpactRingActor>(APhysicImpactRingActor::StaticClass(), FVector(0.0f, 0.0f, -2200.0f), FRotator::ZeroRotator, SpawnParams))
		{
			NewRing->DeactivateImpactRing();
			InactiveRingPool.Add(NewRing);
		}
	}
}

APhysicFragmentActor* UFragmentPoolSubsystem::AcquireFragment()
{
	while (InactivePool.Num() > 0)
	{
		APhysicFragmentActor* Candidate = InactivePool.Pop(EAllowShrinking::No);
		if (IsValid(Candidate))
		{
			ActiveFragments.Add(Candidate);
			return Candidate;
		}
	}

	// 풀이 비어 있으면 새로 생성하되, 너무 많으면 가장 오래된 활성 파편을 재사용
	if (ActiveFragments.Num() >= 140)
	{
		APhysicFragmentActor* Oldest = ActiveFragments[0];
		ActiveFragments.RemoveAt(0);
		if (IsValid(Oldest))
		{
			ActiveFragments.Add(Oldest);
			return Oldest;
		}
	}

	if (UWorld* World = GetWorld())
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (APhysicFragmentActor* Created = World->SpawnActor<APhysicFragmentActor>(APhysicFragmentActor::StaticClass(), FVector(0.0f, 0.0f, -2000.0f), FRotator::ZeroRotator, SpawnParams))
		{
			ActiveFragments.Add(Created);
			return Created;
		}
	}
	return nullptr;
}

APhysicImpactRingActor* UFragmentPoolSubsystem::AcquireImpactRing()
{
	while (InactiveRingPool.Num() > 0)
	{
		APhysicImpactRingActor* Candidate = InactiveRingPool.Pop(EAllowShrinking::No);
		if (IsValid(Candidate))
		{
			ActiveImpactRings.Add(Candidate);
			return Candidate;
		}
	}

	if (ActiveImpactRings.Num() >= 32)
	{
		APhysicImpactRingActor* Oldest = ActiveImpactRings[0];
		ActiveImpactRings.RemoveAt(0);
		if (IsValid(Oldest))
		{
			ActiveImpactRings.Add(Oldest);
			return Oldest;
		}
	}

	if (UWorld* World = GetWorld())
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (APhysicImpactRingActor* Created = World->SpawnActor<APhysicImpactRingActor>(APhysicImpactRingActor::StaticClass(), FVector(0.0f, 0.0f, -2200.0f), FRotator::ZeroRotator, SpawnParams))
		{
			ActiveImpactRings.Add(Created);
			return Created;
		}
	}
	return nullptr;
}

void UFragmentPoolSubsystem::SpawnShatterFragments(
	FVector Origin,
	FVector ImpactDirection,
	FLinearColor FragmentColor,
	int32 FragmentCount,
	float ImpulseScale)
{
	const int32 ClampedCount = FMath::Clamp(FragmentCount, 1, 20);
	FVector BaseDir = ImpactDirection;
	BaseDir.Y = 0.0f;
	if (BaseDir.IsNearlyZero())
	{
		BaseDir = FVector(1.0f, 0.0f, 0.45f);
	}
	BaseDir.Normalize();

	for (int32 i = 0; i < ClampedCount; ++i)
	{
		APhysicFragmentActor* Frag = AcquireFragment();
		if (!Frag)
		{
			continue;
		}

		// 부채꼴 각도로 파편 비산 (우측 및 상하 방향 물리 사출)
		const float AngleSpreadDeg = FMath::FRandRange(-68.0f, 75.0f);
		const float Rad = FMath::DegreesToRadians(AngleSpreadDeg);
		FVector RotatedDir;
		RotatedDir.X = BaseDir.X * FMath::Cos(Rad) - BaseDir.Z * FMath::Sin(Rad);
		RotatedDir.Y = 0.0f;
		RotatedDir.Z = BaseDir.X * FMath::Sin(Rad) + BaseDir.Z * FMath::Cos(Rad);
		RotatedDir.Z += FMath::FRandRange(0.25f, 0.75f); // 위쪽 팝업 탄도 보강
		RotatedDir.Normalize();

		const float Speed = FMath::FRandRange(480.0f, 1080.0f) * FMath::Max(0.4f, ImpulseScale);
		const FVector JitterOffset(FMath::FRandRange(-16.0f, 16.0f), 0.0f, FMath::FRandRange(-16.0f, 16.0f));
		const float AngularVel = FMath::FRandRange(-920.0f, 920.0f);

		// 파편마다 미세한 명도 변화 부여
		const FLinearColor VariedColor = FragmentColor * FMath::FRandRange(0.85f, 1.25f);
		Frag->ActivateFragment(
			Origin + JitterOffset,
			RotatedDir * Speed,
			AngularVel,
			VariedColor,
			i % 4,
			FMath::FRandRange(0.75f, 1.30f));
	}
}

void UFragmentPoolSubsystem::SpawnImpactShockwaveAndPopup(
	FVector Origin,
	FLinearColor RingColor,
	const FString& PopupLabel,
	float MaxRingScale,
	float DurationSeconds)
{
	if (APhysicImpactRingActor* Ring = AcquireImpactRing())
	{
		Ring->ActivateImpactRing(Origin, RingColor, PopupLabel, MaxRingScale, DurationSeconds);
	}
}

void UFragmentPoolSubsystem::ReturnFragmentToPool(APhysicFragmentActor* Fragment)
{
	if (!IsValid(Fragment))
	{
		return;
	}

	Fragment->DeactivateFragment();
	ActiveFragments.RemoveSingleSwap(Fragment);
	InactivePool.AddUnique(Fragment);
}

void UFragmentPoolSubsystem::ReturnImpactRingToPool(APhysicImpactRingActor* ImpactRing)
{
	if (!IsValid(ImpactRing))
	{
		return;
	}

	ImpactRing->DeactivateImpactRing();
	ActiveImpactRings.RemoveSingleSwap(ImpactRing);
	InactiveRingPool.AddUnique(ImpactRing);
}

void UFragmentPoolSubsystem::ReclaimAllFragments()
{
	TArray<TObjectPtr<APhysicFragmentActor>> CopyActive = ActiveFragments;
	ActiveFragments.Reset();

	for (TObjectPtr<APhysicFragmentActor> Frag : CopyActive)
	{
		if (IsValid(Frag))
		{
			Frag->DeactivateFragment();
			InactivePool.AddUnique(Frag);
		}
	}

	TArray<TObjectPtr<APhysicImpactRingActor>> CopyRings = ActiveImpactRings;
	ActiveImpactRings.Reset();

	for (TObjectPtr<APhysicImpactRingActor> Ring : CopyRings)
	{
		if (IsValid(Ring))
		{
			Ring->DeactivateImpactRing();
			InactiveRingPool.AddUnique(Ring);
		}
	}
}


