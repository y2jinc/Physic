#include "FlyingObjectBase.h"
#include "FragmentPoolSubsystem.h"
#include "ObjectWaveSpawner.h"
#include "PhysicGameState.h"
#include "PhysicPlayerCharacter.h"
#include "PhysicSpriteFactory.h"
#include "PaperSpriteComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

AFlyingObjectBase::AFlyingObjectBase()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	CollisionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("CollisionSphere"));
	CollisionSphere->InitSphereRadius(42.0f);
	CollisionSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// 2D 평면 구속 (Y축 이동 및 X/Z축 회전 잠금 -> XZ 평면 전용)
	CollisionSphere->BodyInstance.bLockYTranslation = true;
	CollisionSphere->BodyInstance.bLockXRotation = true;
	CollisionSphere->BodyInstance.bLockZRotation = true;
	CollisionSphere->SetConstraintMode(EDOFMode::XZPlane);
	RootComponent = CollisionSphere;

	AuraSprite = CreateDefaultSubobject<UPaperSpriteComponent>(TEXT("AuraSprite"));
	AuraSprite->SetupAttachment(CollisionSphere);
	AuraSprite->SetRelativeLocation(FVector(0.0f, 2.0f, 0.0f));
	AuraSprite->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AuraSprite->SetCastShadow(false);

	ObjectSprite = CreateDefaultSubobject<UPaperSpriteComponent>(TEXT("ObjectSprite"));
	ObjectSprite->SetupAttachment(CollisionSphere);
	ObjectSprite->SetRelativeLocation(FVector(0.0f, 0.0f, 0.0f));
	ObjectSprite->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ObjectSprite->SetCastShadow(false);

	SetActorHiddenInGame(true);
}

void AFlyingObjectBase::ActivateFlyingObject(const FFlyingObjectWaveRow& WaveConfig, float SpeedMultiplier, AObjectWaveSpawner* InSpawner)
{
	OwnerSpawner = InSpawner;
	FlightLane = WaveConfig.FlightLane;
	WeaknessType = WaveConfig.WeaknessType;
	TrajectoryType = WaveConfig.TrajectoryType;
	VisualScale = FMath::Clamp(WaveConfig.VisualScale, 0.6f, 2.2f);
	BaseScore = FMath::Max(10, WaveConfig.BaseScore);
	FragmentCount = FMath::Clamp(WaveConfig.FragmentCount, 4, 16);

	bIsActive = true;
	bIsReflected = false;
	bHasTriggeredDodgeBonus = false;
	bDeflectedByMismatch = false;
	CurrentChainCount = 0;
	CurrentPitchDeg = 0.0f;
	AuraPulseTime = FMath::FRandRange(0.0f, 3.14f);

	const float EffectiveSpeed = FMath::Max(280.0f, WaveConfig.FlightSpeed * SpeedMultiplier);
	const float TargetLaneZ = PhysicConstants::GetLaneHeightZ(FlightLane);
	float StartZ = TargetLaneZ;

	// 궤적별 물리 파라미터 초기화 (XZ 평면)
	if (TrajectoryType == EFlyingTrajectory::Linear)
	{
		Velocity2D = FVector(-EffectiveSpeed, 0.0f, 0.0f);
		GravityAccelZ = 0.0f;
		AngularSpeedDeg = (WeaknessType == EObjectWeakness::HazardUnbreakable) ? 240.0f : 95.0f;
	}
	else if (TrajectoryType == EFlyingTrajectory::Parabolic)
	{
		// 플레이어 X 좌표(PlayerRunnerX)에 도달할 때쯤 목표 고도(TargetLaneZ)를 지나도록 포물선 초기 속도 계산
		const float TravelDistX = PhysicConstants::SpawnerStartX - PhysicConstants::PlayerRunnerX;
		const float FlightTime = TravelDistX / EffectiveSpeed;
		GravityAccelZ = -1150.0f;
		StartZ = FMath::Min(TargetLaneZ + 120.0f, PhysicConstants::GetLaneHeightZ(EFlightLane::High) + 60.0f);
		const float DeltaZ = TargetLaneZ - StartZ;
		const float InitialVZ = (DeltaZ - 0.5f * GravityAccelZ * FlightTime * FlightTime) / FMath::Max(0.25f, FlightTime);

		Velocity2D = FVector(-EffectiveSpeed, 0.0f, InitialVZ);
		AngularSpeedDeg = 210.0f;
	}
	else // EFlyingTrajectory::Bouncing
	{
		GravityAccelZ = -1750.0f;
		StartZ = TargetLaneZ + 45.0f;
		Velocity2D = FVector(-EffectiveSpeed, 0.0f, 320.0f);
		AngularSpeedDeg = 290.0f;
	}

	RefreshVisualAppearance();

	const FVector SpawnLoc(PhysicConstants::SpawnerStartX, 0.0f, StartZ);
	SetActorLocationAndRotation(SpawnLoc, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
	SetActorScale3D(FVector(VisualScale, 1.0f, VisualScale));
	SetActorHiddenInGame(false);
	SetActorTickEnabled(true);
}

void AFlyingObjectBase::DeactivateFlyingObject()
{
	bIsActive = false;
	bIsReflected = false;
	Velocity2D = FVector::ZeroVector;
	SetActorHiddenInGame(true);
	SetActorTickEnabled(false);
}

EFlightLane AFlyingObjectBase::GetCurrentFlightLane() const
{
	const float Z = GetActorLocation().Z;
	if (Z >= 230.0f)
	{
		return EFlightLane::High;
	}
	if (Z >= 115.0f)
	{
		return EFlightLane::Mid;
	}
	return EFlightLane::Low;
}

EObjectWeakness AFlyingObjectBase::GetEffectiveWeakness() const
{
	if (const UWorld* World = GetWorld())
	{
		if (const APhysicGameState* GS = World->GetGameState<APhysicGameState>())
		{
			if (GS->IsFeverActive())
			{
				// 피버 타임 중에는 모든 날아오는 물체(위험물 포함)가 황금빛 만능 격파 상태로 전환!
				return EObjectWeakness::FreeHit;
			}
		}
	}
	return WeaknessType;
}

void AFlyingObjectBase::RefreshVisualAppearance()
{
	const EObjectWeakness EffectiveWeakness = GetEffectiveWeakness();
	if (ObjectSprite)
	{
		ObjectSprite->SetSprite(UPhysicSpriteFactory::GetFlyingObjectSprite(EffectiveWeakness));
		ObjectSprite->SetSpriteColor(FLinearColor::White);
	}
	if (AuraSprite)
	{
		AuraSprite->SetSprite(UPhysicSpriteFactory::GetAuraRingSprite(54.0f));
		FLinearColor AuraColor = PhysicConstants::GetWeaknessColor(EffectiveWeakness);
		AuraColor.A = 0.78f;
		AuraSprite->SetSpriteColor(AuraColor);
	}
}

void AFlyingObjectBase::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bIsActive)
	{
		return;
	}

	// 피버 상태 전환 시 스프라이트 외형 즉시 동기화
	RefreshVisualAppearance();

	AuraPulseTime += DeltaTime * 8.0f;
	if (AuraSprite)
	{
		const float PulseScale = bIsReflected ? 1.35f : (1.0f + 0.10f * FMath::Sin(AuraPulseTime));
		AuraSprite->SetRelativeScale3D(FVector(PulseScale, 1.0f, PulseScale));
	}

	const FVector OldLoc = GetActorLocation();

	// 2D XZ 평면 물리 적분
	Velocity2D.Z += GravityAccelZ * DeltaTime;
	FVector NewLoc = OldLoc + (Velocity2D * DeltaTime);
	NewLoc.Y = 0.0f; // 2D 평면 구속 강제

	// 바운스 궤적 또는 반사/튕김 시 바닥 탄성 충돌
	const float FloorBounceZ = PhysicConstants::GroundFloorZ + 44.0f;
	if (TrajectoryType == EFlyingTrajectory::Bouncing && !bIsReflected && !bDeflectedByMismatch)
	{
		if (NewLoc.Z < FloorBounceZ && Velocity2D.Z < 0.0f)
		{
			NewLoc.Z = FloorBounceZ;
			Velocity2D.Z = FMath::Max(540.0f, -Velocity2D.Z * 0.92f);
		}
	}
	else if (bIsReflected && NewLoc.Z < FloorBounceZ && Velocity2D.Z < 0.0f)
	{
		NewLoc.Z = FloorBounceZ;
		Velocity2D.Z = -Velocity2D.Z * 0.75f;
	}

	CurrentPitchDeg += AngularSpeedDeg * DeltaTime;
	SetActorLocationAndRotation(NewLoc, FRotator(CurrentPitchDeg, 0.0f, 0.0f));

	if (bIsReflected)
	{
		// 발차기로 우측 반사 사출된 물체는 뒤따라오는 모든 물체들을 도미노/볼링처럼 연쇄 폭파!
		CheckReflectedChainCollisions(OldLoc, NewLoc);

		if (NewLoc.X > PhysicConstants::DespawnRightX || NewLoc.Z > 650.0f)
		{
			ReturnToSpawnerPool();
		}
		return;
	}

	if (!bDeflectedByMismatch)
	{
		CheckPlayerBodyInteraction(DeltaTime);
	}

	// 화면 왼쪽 밖으로 벗어나면 풀 복귀
	if (bIsActive && (NewLoc.X < PhysicConstants::DespawnLeftX || NewLoc.Z < -220.0f))
	{
		ReturnToSpawnerPool();
	}
}

bool AFlyingObjectBase::OnHitByPlayer(EAttackType AttackType, EHitJudgement Judgement, APhysicPlayerCharacter* PlayerChar)
{
	if (!bIsActive || bIsReflected || bDeflectedByMismatch)
	{
		return false;
	}

	UWorld* World = GetWorld();
	APhysicGameState* GS = World ? World->GetGameState<APhysicGameState>() : nullptr;
	const EObjectWeakness EffectiveWeakness = GetEffectiveWeakness();

	// 1. 파괴 불가 위험물(가시 철구/폭탄)을 공격한 경우 -> 즉시 폭발 및 피격 페널티!
	if (EffectiveWeakness == EObjectWeakness::HazardUnbreakable)
	{
		ShatterIntoFragments(FVector(-0.6f, 0.0f, 0.8f), 1.35f);
		if (GS)
		{
			GS->ApplyPlayerDamage(1, FText::FromString(TEXT("위험물 타격 폭발! (점프/숙이기/회피로 피하세요)")));
		}
		if (PlayerChar)
		{
			PlayerChar->ApplyStunState(0.42f);
			PlayerChar->TriggerHitFeedback(0.07f, 1.4f);
		}
		ReturnToSpawnerPool();
		return true;
	}

	// 2. 피버 타임(FreeHit) 상태일 때: 주먹은 대폭발 파편화, 발차기는 초고속 반사 연쇄 사출!
	if (EffectiveWeakness == EObjectWeakness::FreeHit)
	{
		if (AttackType == EAttackType::Kick)
		{
			if (GS)
			{
				GS->RegisterSuccessfulHit(BaseScore, Judgement, AttackType, true);
			}
			LaunchAsReflected(PlayerChar);
			return true;
		}
		else
		{
			if (GS)
			{
				GS->RegisterSuccessfulHit(BaseScore, Judgement, AttackType, false);
			}
			if (PlayerChar)
			{
				PlayerChar->TriggerHitFeedback(0.05f, 1.15f);
			}
			ShatterIntoFragments(FVector(1.0f, 0.0f, 0.45f), 1.45f);
			ReturnToSpawnerPool();
			return true;
		}
	}

	// 3. [주먹 전용(PunchOnly)] 오브젝트 판정
	if (EffectiveWeakness == EObjectWeakness::PunchOnly)
	{
		if (AttackType == EAttackType::Punch)
		{
			// 정답: 시원하게 산산조각 파편화!
			if (GS)
			{
				GS->RegisterSuccessfulHit(BaseScore, Judgement, AttackType, false);
			}
			if (PlayerChar)
			{
				const float HitStop = (Judgement == EHitJudgement::Perfect) ? 0.055f : 0.04f;
				PlayerChar->TriggerHitFeedback(HitStop, 0.95f);
			}
			ShatterIntoFragments(FVector(1.0f, 0.0f, 0.40f), 1.25f);
			ReturnToSpawnerPool();
			return true;
		}
		else
		{
			// 오판정(발로 주먹 전용 상자를 참): 불완전 튕김 + 경직 페널티
			if (GS)
			{
				GS->RegisterMismatchPenalty(AttackType, EffectiveWeakness);
			}
			if (PlayerChar)
			{
				PlayerChar->ApplyStunState(0.35f);
				PlayerChar->TriggerHitFeedback(0.04f, 0.65f);
			}
			bDeflectedByMismatch = true;
			Velocity2D = FVector(320.0f, 0.0f, 420.0f);
			GravityAccelZ = -1900.0f;
			AngularSpeedDeg = -640.0f;
			return true;
		}
	}

	// 4. [발차기 전용(KickOnly)] 오브젝트 판정
	if (EffectiveWeakness == EObjectWeakness::KickOnly)
	{
		if (AttackType == EAttackType::Kick)
		{
			// 정답: 강력한 우측 물리 임펄스 반사 사출 -> 뒤쪽 물건 연쇄 격파!
			if (GS)
			{
				GS->RegisterSuccessfulHit(BaseScore, Judgement, AttackType, true);
			}
			LaunchAsReflected(PlayerChar);
			return true;
		}
		else
		{
			// 오판정(무거운 철제 드럼통을 주먹으로 침): 손이 튕기며 Hand Stun 경직!
			if (GS)
			{
				GS->RegisterMismatchPenalty(AttackType, EffectiveWeakness);
			}
			if (PlayerChar)
			{
				PlayerChar->ApplyStunState(0.45f);
				PlayerChar->TriggerHitFeedback(0.06f, 0.9f);
			}
			// 금속 스파크 파편 소량 발생 후 위로 튕겨 나감
			if (UFragmentPoolSubsystem* FragPool = World ? World->GetSubsystem<UFragmentPoolSubsystem>() : nullptr)
			{
				FragPool->SpawnShatterFragments(GetActorLocation(), FVector(-1.0f, 0.0f, 0.6f), FLinearColor(1.0f, 0.75f, 0.2f, 1.0f), 4, 0.7f);
			}
			bDeflectedByMismatch = true;
			Velocity2D = FVector(220.0f, 0.0f, 380.0f);
			GravityAccelZ = -1900.0f;
			AngularSpeedDeg = 520.0f;
			return true;
		}
	}

	return false;
}

void AFlyingObjectBase::LaunchAsReflected(APhysicPlayerCharacter* PlayerChar)
{
	bIsReflected = true;
	CurrentChainCount = 0;

	// 우측(+X) 고속 사출 임펄스 및 약간의 상향 각도 부여
	Velocity2D = FVector(2050.0f, 0.0f, 75.0f);
	GravityAccelZ = -140.0f; // 거의 일직선으로 날아가며 뒤따르는 물체들을 관통 요격
	AngularSpeedDeg = -1080.0f;

	if (AuraSprite)
	{
		AuraSprite->SetSpriteColor(FLinearColor(0.25f, 0.95f, 1.0f, 1.0f));
	}

	// 발차기 타격 지점에 쇼크웨이브 파편 스파크 생성
	if (UWorld* World = GetWorld())
	{
		if (UFragmentPoolSubsystem* FragPool = World->GetSubsystem<UFragmentPoolSubsystem>())
		{
			FragPool->SpawnShatterFragments(GetActorLocation(), FVector(1.0f, 0.0f, 0.3f), FLinearColor(0.2f, 0.85f, 1.0f, 1.0f), 5, 0.9f);
		}
	}

	if (PlayerChar)
	{
		PlayerChar->TriggerHitFeedback(0.065f, 1.35f);
	}
}

void AFlyingObjectBase::CheckReflectedChainCollisions(const FVector& OldLoc, const FVector& NewLoc)
{
	if (!OwnerSpawner.IsValid())
	{
		return;
	}

	UWorld* World = GetWorld();
	APhysicGameState* GS = World ? World->GetGameState<APhysicGameState>() : nullptr;
	APhysicPlayerCharacter* PlayerChar = Cast<APhysicPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));

	// 스냅샷 복사 후 순회 (연쇄 폭발 시 배열 변경 안전 처리)
	TArray<TObjectPtr<AFlyingObjectBase>> Candidates = OwnerSpawner->GetActiveObjects();
	for (AFlyingObjectBase* Other : Candidates)
	{
		if (!IsValid(Other) || Other == this || !Other->IsObjectActive() || Other->IsReflectedProjectile())
		{
			continue;
		}

		const FVector OtherLoc = Other->GetActorLocation();
		const float CombinedRadius = GetCollisionRadius() + Other->GetCollisionRadius() + 34.0f;
		const float DistX = FMath::Abs(NewLoc.X - OtherLoc.X);
		const float DistZ = FMath::Abs(NewLoc.Z - OtherLoc.Z);

		// 고속 이동 터널링 방지를 위해 X구간 교차 및 Z 반경 체크
		const bool bCrossedX = (OldLoc.X <= OtherLoc.X + CombinedRadius) && (NewLoc.X >= OtherLoc.X - CombinedRadius);
		if ((DistX <= CombinedRadius || bCrossedX) && DistZ <= CombinedRadius * 1.35f)
		{
			CurrentChainCount++;
			if (GS)
			{
				GS->RegisterChainDestruction(CurrentChainCount, Other->GetBaseScore());
			}
			Other->ShatterFromChainHit(Velocity2D, CurrentChainCount);

			if (PlayerChar)
			{
				PlayerChar->TriggerHitFeedback(0.03f, FMath::Min(1.8f, 0.9f + CurrentChainCount * 0.2f));
			}
		}
	}
}

void AFlyingObjectBase::ShatterFromChainHit(const FVector& ImpactVelocity, int32 ChainIndex)
{
	if (!bIsActive)
	{
		return;
	}

	ShatterIntoFragments(ImpactVelocity.GetSafeNormal(), 1.35f + (ChainIndex * 0.15f));
	ReturnToSpawnerPool();
}

void AFlyingObjectBase::ShatterIntoFragments(const FVector& HitDirection, float ImpulseMultiplier)
{
	if (UWorld* World = GetWorld())
	{
		if (UFragmentPoolSubsystem* FragPool = World->GetSubsystem<UFragmentPoolSubsystem>())
		{
			const FLinearColor Color = PhysicConstants::GetWeaknessColor(GetEffectiveWeakness());
			FragPool->SpawnShatterFragments(GetActorLocation(), HitDirection, Color, FragmentCount, ImpulseMultiplier);
		}
	}
}

void AFlyingObjectBase::CheckPlayerBodyInteraction(float DeltaTime)
{
	APhysicPlayerCharacter* PlayerChar = Cast<APhysicPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	if (!PlayerChar)
	{
		return;
	}

	UWorld* World = GetWorld();
	APhysicGameState* GS = World ? World->GetGameState<APhysicGameState>() : nullptr;
	if (GS && GS->IsGameOver())
	{
		return;
	}

	const FVector ObjLoc = GetActorLocation();
	const FVector PlayerLoc = PlayerChar->GetActorLocation();
	const float DistX = FMath::Abs(ObjLoc.X - PlayerLoc.X);
	const float BodyHitRadiusX = GetCollisionRadius() + 28.0f;

	if (DistX > BodyHitRadiusX)
	{
		return;
	}

	// 플레이어가 회피(Dodging) 무적 상태일 때 근처를 스쳐 지나가면 Just Dodge 보너스!
	if (PlayerChar->IsDodgingInvincible())
	{
		if (!bHasTriggeredDodgeBonus)
		{
			bHasTriggeredDodgeBonus = true;
			if (GS)
			{
				GS->RegisterJustDodge();
			}
			if (UFragmentPoolSubsystem* FragPool = World ? World->GetSubsystem<UFragmentPoolSubsystem>() : nullptr)
			{
				FragPool->SpawnShatterFragments(PlayerLoc + FVector(20.0f, 0.0f, 40.0f), FVector(-1.0f, 0.0f, 0.5f), FLinearColor(0.25f, 1.0f, 0.9f, 1.0f), 4, 0.6f);
			}
		}
		return;
	}

	// 현재 플레이어 자세(점프/기본/숙이기)의 상·하 캡슐 범위와 물체 Z 범위 비교
	float PlayerBottomZ = 0.0f;
	float PlayerTopZ = 0.0f;
	PlayerChar->GetBodyVerticalBounds(PlayerBottomZ, PlayerTopZ);

	const float ObjRadiusZ = GetCollisionRadius() * 0.78f;
	const float ObjBottomZ = ObjLoc.Z - ObjRadiusZ;
	const float ObjTopZ = ObjLoc.Z + ObjRadiusZ;

	const bool bVerticalOverlap = (ObjBottomZ <= PlayerTopZ) && (ObjTopZ >= PlayerBottomZ);
	if (!bVerticalOverlap)
	{
		// 점프로 하단 물체를 뛰어넘었거나, 숙이기로 상/중단 물체를 피한 경우!
		if (!bHasTriggeredDodgeBonus && WeaknessType == EObjectWeakness::HazardUnbreakable && ObjLoc.X < PlayerLoc.X)
		{
			bHasTriggeredDodgeBonus = true;
			if (GS)
			{
				GS->RegisterJustDodge();
			}
		}
		return;
	}

	// 몸통 충돌(피격)!
	ShatterIntoFragments(FVector(-0.8f, 0.0f, 0.6f), 1.0f);
	if (GS)
	{
		const FText Reason = (WeaknessType == EObjectWeakness::HazardUnbreakable)
			? FText::FromString(TEXT("위험 장애물 충돌!"))
			: FText::FromString(TEXT("날아오는 물체에 부딪힘!"));
		GS->ApplyPlayerDamage(1, Reason);
	}
	PlayerChar->ApplyStunState(0.32f);
	PlayerChar->TriggerHitFeedback(0.06f, 1.25f);
	ReturnToSpawnerPool();
}

void AFlyingObjectBase::ReturnToSpawnerPool()
{
	if (OwnerSpawner.IsValid())
	{
		OwnerSpawner->ReturnObjectToPool(this);
	}
	else
	{
		DeactivateFlyingObject();
	}
}

