#include "FlyingObjectBase.h"
#include "FragmentPoolSubsystem.h"
#include "ObjectWaveSpawner.h"
#include "PhysicAbilitySystemComponent.h"
#include "PhysicAudioSynth.h"
#include "PhysicGameplayTags.h"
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
	CollisionSphere->InitSphereRadius(32.0f);
	CollisionSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// 2D 평면 구속 (비시뮬레이션 커스텀 2D 적분 전용이므로 불필요한 static DOF constraint 조인트 경고를 방지)
	CollisionSphere->BodyInstance.bLockYTranslation = true;
	CollisionSphere->BodyInstance.bLockXRotation = true;
	CollisionSphere->BodyInstance.bLockZRotation = true;
	RootComponent = CollisionSphere;

	AuraSprite = CreateDefaultSubobject<UPaperSpriteComponent>(TEXT("AuraSprite"));
	AuraSprite->SetupAttachment(CollisionSphere);
	AuraSprite->SetRelativeLocation(FVector(0.0f, -2.0f, 0.0f));
	AuraSprite->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AuraSprite->SetCastShadow(false);
	AuraSprite->SetTranslucentSortPriority(10);

	ObjectSprite = CreateDefaultSubobject<UPaperSpriteComponent>(TEXT("ObjectSprite"));
	ObjectSprite->SetupAttachment(CollisionSphere);
	ObjectSprite->SetRelativeLocation(FVector(0.0f, 0.0f, 0.0f));
	ObjectSprite->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ObjectSprite->SetCastShadow(false);
	ObjectSprite->SetTranslucentSortPriority(20);

	BossBadgeSprite = CreateDefaultSubobject<UPaperSpriteComponent>(TEXT("BossBadgeSprite"));
	BossBadgeSprite->SetupAttachment(CollisionSphere);
	BossBadgeSprite->SetUsingAbsoluteRotation(true);
	BossBadgeSprite->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BossBadgeSprite->SetCastShadow(false);
	BossBadgeSprite->SetTranslucentSortPriority(35);
	BossBadgeSprite->SetVisibility(false);

	SetActorHiddenInGame(true);
}

void AFlyingObjectBase::ActivateFlyingObject(const FFlyingObjectWaveRow& WaveConfig, float SpeedMultiplier, AObjectWaveSpawner* InSpawner)
{
	OwnerSpawner = InSpawner;
	FlightLane = WaveConfig.FlightLane;
	WeaknessType = WaveConfig.WeaknessType;
	TrajectoryType = WaveConfig.TrajectoryType;
	VisualScale = FMath::Clamp(WaveConfig.VisualScale, 0.6f, 2.2f);
	if (WeaknessType == EObjectWeakness::BossArmored && VisualScale < 1.20f)
	{
		VisualScale = 1.24f;
	}
	BaseScore = FMath::Max(10, WaveConfig.BaseScore);
	FragmentCount = FMath::Clamp(WaveConfig.FragmentCount, 4, 16);

	bIsActive = true;
	bIsReflected = false;
	bHasTriggeredDodgeBonus = false;
	bDeflectedByMismatch = false;
	bArmorBrokenCore = false;
	bVisualCacheValid = false;
	const APhysicGameState* InitGS = GetWorld() ? GetWorld()->GetGameState<APhysicGameState>() : nullptr;
	bFeverConverted = (InitGS && InitGS->IsFeverActive());
	const int32 InitWave = InitGS ? InitGS->GetStageWaveNumber() : 1;
	BossArmorHitsRemaining = (WeaknessType == EObjectWeakness::BossArmored && InitWave >= 6) ? 2 : 1;
	if (WeaknessType == EObjectWeakness::BossArmored)
	{
		// 2회 주먹이 필요한 중장갑 보스는 1회 보스보다 크기와 위압감에서도 확실히 구분
		VisualScale = (BossArmorHitsRemaining >= 2) ? 1.36f : 1.22f;
	}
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
		// 비행 속도와 무관하게 포물선 최고점이 항상 카메라 가시권(HUD 아래)에 머무르며 목표 레인에 정확히 안착하도록 중력/초속도 계산
		const float TravelDistX = FMath::Max(450.0f, PhysicConstants::SpawnerStartX - (PhysicConstants::PlayerRunnerX + 90.0f));
		const float FlightTime = FMath::Max(0.45f, TravelDistX / EffectiveSpeed);
		StartZ = FMath::Min(TargetLaneZ + 60.0f, PhysicConstants::GetLaneHeightZ(EFlightLane::High) + 20.0f);
		const float PeakZ = FMath::Min(475.0f, FMath::Max(StartZ, TargetLaneZ) + 150.0f);
		const float RiseFromStart = FMath::Max(25.0f, PeakZ - StartZ);
		const float DropToTarget = FMath::Max(25.0f, PeakZ - TargetLaneZ);
		const float SqrtRise = FMath::Sqrt(RiseFromStart);
		const float SqrtDrop = FMath::Sqrt(DropToTarget);

		GravityAccelZ = -(2.0f * FMath::Square(SqrtRise + SqrtDrop)) / FMath::Square(FlightTime);
		const float InitialVZ = (2.0f * SqrtRise * (SqrtRise + SqrtDrop)) / FlightTime;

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
	bFeverConverted = false;
	Velocity2D = FVector::ZeroVector;
	if (BossBadgeSprite)
	{
		BossBadgeSprite->SetVisibility(false);
	}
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
	if (bFeverConverted && !bIsReflected)
	{
		// 피버 타임에 안전 거리에서 전환된 물체는 플레이어 코앞에서 원래 속성으로 급변하지 않도록 만능 상태를 유지
		return EObjectWeakness::FreeHit;
	}
	return WeaknessType;
}

void AFlyingObjectBase::RefreshVisualAppearance()
{
	const EObjectWeakness EffectiveWeakness = GetEffectiveWeakness();
	if (bVisualCacheValid
		&& CachedVisualWeakness == EffectiveWeakness
		&& CachedVisualBossHits == BossArmorHitsRemaining
		&& CachedVisualArmorBroken == bArmorBrokenCore
		&& CachedVisualReflected == bIsReflected)
	{
		return;
	}
	bVisualCacheValid = true;
	CachedVisualWeakness = EffectiveWeakness;
	CachedVisualBossHits = BossArmorHitsRemaining;
	CachedVisualArmorBroken = bArmorBrokenCore;
	CachedVisualReflected = bIsReflected;

	const bool bHeavyTwoPunchBoss = (EffectiveWeakness == EObjectWeakness::BossArmored && BossArmorHitsRemaining >= 2);
	const bool bSinglePunchBoss = (EffectiveWeakness == EObjectWeakness::BossArmored && BossArmorHitsRemaining == 1);
	const bool bExposedBossCore = (bArmorBrokenCore && EffectiveWeakness == EObjectWeakness::KickOnly && !bIsReflected);

	if (ObjectSprite)
	{
		ObjectSprite->SetSprite(UPhysicSpriteFactory::GetFlyingObjectSprite(EffectiveWeakness));
		// 2회 펀치 중장갑 보스는 짙은 크림슨-골드 틴트로 1회 보스와 본체 색감부터 차별화
		ObjectSprite->SetSpriteColor(bHeavyTwoPunchBoss ? FLinearColor(1.0f, 0.72f, 0.62f, 1.0f) : FLinearColor::White);
	}
	if (AuraSprite)
	{
		AuraSprite->SetSprite(UPhysicSpriteFactory::GetAuraRingSprite(bHeavyTwoPunchBoss ? 44.0f : 38.0f));
		FLinearColor AuraColor = PhysicConstants::GetWeaknessColor(EffectiveWeakness);
		if (bHeavyTwoPunchBoss)
		{
			AuraColor = FLinearColor(1.0f, 0.16f, 0.08f, 0.78f);
		}
		else if (bSinglePunchBoss)
		{
			AuraColor = FLinearColor(1.0f, 0.58f, 0.12f, 0.60f);
		}
		else if (bExposedBossCore)
		{
			AuraColor = FLinearColor(0.18f, 0.94f, 1.0f, 0.76f);
		}
		else
		{
			AuraColor.A = 0.54f;
		}
		AuraSprite->SetSpriteColor(AuraColor);
	}

	if (BossBadgeSprite)
	{
		if (bHeavyTwoPunchBoss || bSinglePunchBoss || bExposedBossCore)
		{
			const int32 BadgeMode = bHeavyTwoPunchBoss ? 2 : (bSinglePunchBoss ? 1 : 0);
			BossBadgeSprite->SetSprite(UPhysicSpriteFactory::GetBossArmorBadgeSprite(BadgeMode));
			BossBadgeSprite->SetVisibility(true);
		}
		else
		{
			BossBadgeSprite->SetVisibility(false);
		}
	}
}

void AFlyingObjectBase::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bIsActive)
	{
		return;
	}

	if (!bIsReflected && !bDeflectedByMismatch)
	{
		const APhysicGameState* GS = GetWorld() ? GetWorld()->GetGameState<APhysicGameState>() : nullptr;
		const bool bFeverNow = (GS && GS->IsFeverActive());
		const float DistFromPlayerX = GetActorLocation().X - PhysicConstants::PlayerRunnerX;
		// 플레이어와 너무 가까운 거리에서는 물체 속성/외형이 갑자기 바뀌지 않도록 충분한 예측 시야 밖에서만 피버 전환 허용
		constexpr float SafeFeverEnterMinDistX = 760.0f;
		constexpr float SafeFeverExitMinDistX = 920.0f;
		if (bFeverNow && !bFeverConverted && DistFromPlayerX >= SafeFeverEnterMinDistX)
		{
			bFeverConverted = true;
		}
		else if (!bFeverNow && bFeverConverted && DistFromPlayerX >= SafeFeverExitMinDistX)
		{
			bFeverConverted = false;
		}
	}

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
	NewLoc.Y = 0.0f;

	// 바운스 궤적 또는 반사/다이브 킥 바운스 시 바닥 탄성 충돌
	const float FloorBounceZ = PhysicConstants::GroundFloorZ + 34.0f;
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
		Velocity2D.Z = FMath::Max(480.0f, -Velocity2D.Z * 0.85f);
	}

	CurrentPitchDeg += AngularSpeedDeg * DeltaTime;
	SetActorLocationAndRotation(NewLoc, FRotator(CurrentPitchDeg, 0.0f, 0.0f));

	if (BossBadgeSprite && BossBadgeSprite->IsVisible())
	{
		// 보스가 회전해도 상단 펀치/발차기 단계 배지는 항상 수평으로 똑바로 떠 있도록 고정
		BossBadgeSprite->SetWorldLocationAndRotation(
			NewLoc + FVector(0.0f, 8.0f, 52.0f * VisualScale),
			FRotator::ZeroRotator);
		const float InvScale = 1.0f / FMath::Max(0.5f, VisualScale);
		BossBadgeSprite->SetRelativeScale3D(FVector(InvScale, 1.0f, InvScale));
	}

	if (bIsReflected)
	{
		CheckReflectedChainCollisions(OldLoc, NewLoc);

		if (NewLoc.X > PhysicConstants::DespawnRightX || NewLoc.Z > 680.0f)
		{
			ReturnToSpawnerPool();
		}
		return;
	}

	if (!bDeflectedByMismatch)
	{
		CheckPlayerBodyInteraction(DeltaTime);
	}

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
		UPhysicAudioSynth::PlaySynthSound(this, EPhysicSoundType::PlayerHurt);
		ShatterIntoFragments(FVector(-0.6f, 0.0f, 0.8f), 1.35f);
		if (GS)
		{
			GS->ApplyPlayerDamage(1, FText::FromString(TEXT("위험물 타격 폭발! (점프/숙이기/회피로 피하세요)")));
		}
		if (PlayerChar)
		{
			PlayerChar->GrantDamageInvincibility(0.75f);
			PlayerChar->ApplyStunState(0.24f);
			PlayerChar->TriggerHitFeedback(0.07f, 1.4f);
		}
		ReturnToSpawnerPool();
		return true;
	}

	// 2. [보스 복합 장갑 코어 (BossArmored)] -> Wave 3: 주먹->발차기 2연타 / Wave 6+: 주먹->주먹->발차기 3연타 클라이맥스!
	if (EffectiveWeakness == EObjectWeakness::BossArmored)
	{
		if (AttackType == EAttackType::Punch)
		{
			UPhysicAudioSynth::PlaySynthSound(this, EPhysicSoundType::ArmorCrack);
			if (UFragmentPoolSubsystem* FragPool = World ? World->GetSubsystem<UFragmentPoolSubsystem>() : nullptr)
			{
				FragPool->SpawnShatterFragments(
					GetActorLocation(),
					FVector(1.0f, 0.0f, 0.5f),
					FLinearColor(1.0f, 0.35f, 0.1f, 1.0f),
					9,
					1.35f);
			}

			--BossArmorHitsRemaining;
			const bool bCoreExposedNow = (BossArmorHitsRemaining <= 0);

			if (GS)
			{
				GS->RegisterSuccessfulHit(BaseScore + 150, Judgement, AttackType, false);
				GS->ShowFeedbackBanner(
					FText::FromString(bCoreExposedNow
						? TEXT("🥊 장갑 완전 파쇄!! 이제 노출된 푸른 코어를 발차기[K]로 날리세요!")
						: TEXT("🥊 중장갑 1차 균열!! 한 번 더 주먹[J]으로 파쇄하세요!")),
					bCoreExposedNow ? FLinearColor(0.25f, 0.95f, 1.0f, 1.0f) : FLinearColor(1.0f, 0.72f, 0.18f, 1.0f),
					1.4f);
			}
			if (PlayerChar)
			{
				PlayerChar->TriggerHitFeedback(0.052f, 1.05f);
				if (UPhysicAbilitySystemComponent* ASC = PlayerChar->GetPhysicAbilitySystemComponent())
				{
					ASC->TriggerPhysicGameplayCue(
						PhysicGameplayTags::TAG_GameplayCue_Physic_ArmorCrack,
						GetActorLocation(),
						FLinearColor(1.0f, 0.72f, 0.15f, 1.0f),
						bCoreExposedNow ? TEXT("ARMOR BREAK! -> KICK[K]!") : TEXT("ARMOR CRACK 1/2! -> PUNCH[J]!"),
						2.8f);
				}
			}

			FVector KnockbackLoc = GetActorLocation();
			KnockbackLoc.X += bCoreExposedNow ? 260.0f : 220.0f;
			SetActorLocation(KnockbackLoc);
			Velocity2D.X *= 0.86f;
			if (bCoreExposedNow)
			{
				WeaknessType = EObjectWeakness::KickOnly;
				bArmorBrokenCore = true;
				BaseScore += 300;
			}
			else
			{
				// 2회 중장갑에서 1차 외피 파쇄 시 크기도 살짝 줄어들며 1회 남은 상태로 명확히 변화
				VisualScale = 1.22f;
				SetActorScale3D(FVector(VisualScale, 1.0f, VisualScale));
			}
			RefreshVisualAppearance();
			return true;
		}
		else
		{
			// 아직 외부 붉은 장갑이 남아 있는데 발차기를 먼저 찬 경우
			UPhysicAudioSynth::PlaySynthSound(this, EPhysicSoundType::MismatchStun);
			if (GS)
			{
				GS->ShowFeedbackBanner(
					FText::FromString(TEXT("💥 복합 장갑! 먼저 주먹[J]으로 붉은 외피를 부순 뒤 발차기[K]를 차세요!")),
					FLinearColor(1.0f, 0.45f, 0.15f, 1.0f),
					1.4f);
			}
			if (PlayerChar)
			{
				PlayerChar->ApplyStunState(0.22f);
				PlayerChar->TriggerHitFeedback(0.04f, 0.7f);
			}
			return true;
		}
	}

	const FString JudgePopup = (Judgement == EHitJudgement::Perfect)
		? TEXT("PERFECT!")
		: ((Judgement == EHitJudgement::Great) ? TEXT("GREAT!") : TEXT("GOOD!"));

	// 3. 피버 타임(FreeHit) 상태일 때: 주먹은 대폭발 파편화, 발차기는 초고속 반사 연쇄 사출!
	if (EffectiveWeakness == EObjectWeakness::FreeHit)
	{
		if (AttackType == EAttackType::Kick)
		{
			UPhysicAudioSynth::PlaySynthSound(this, EPhysicSoundType::KickLaunch);
			if (GS)
			{
				GS->RegisterSuccessfulHit(BaseScore, Judgement, AttackType, true);
			}
			if (PlayerChar && PlayerChar->GetPhysicAbilitySystemComponent())
			{
				PlayerChar->GetPhysicAbilitySystemComponent()->TriggerPhysicGameplayCue(
					PhysicGameplayTags::TAG_GameplayCue_Physic_HitImpact,
					GetActorLocation(),
					FLinearColor(1.0f, 0.90f, 0.20f, 1.0f),
					JudgePopup,
					2.5f);
			}
			LaunchAsReflected(PlayerChar);
			return true;
		}
		else
		{
			UPhysicAudioSynth::PlaySynthSound(this, EPhysicSoundType::PunchShatter);
			if (GS)
			{
				GS->RegisterSuccessfulHit(BaseScore, Judgement, AttackType, false);
			}
			if (PlayerChar)
			{
				PlayerChar->TriggerHitFeedback(0.05f, 1.15f);
				if (UPhysicAbilitySystemComponent* ASC = PlayerChar->GetPhysicAbilitySystemComponent())
				{
					ASC->TriggerPhysicGameplayCue(
						PhysicGameplayTags::TAG_GameplayCue_Physic_HitImpact,
						GetActorLocation(),
						FLinearColor(1.0f, 0.88f, 0.18f, 1.0f),
						JudgePopup,
						2.4f);
				}
			}
			ShatterIntoFragments(FVector(1.0f, 0.0f, 0.45f), 1.45f);
			ReturnToSpawnerPool();
			return true;
		}
	}

	// 4. [주먹 전용(PunchOnly)] 오브젝트 판정
	if (EffectiveWeakness == EObjectWeakness::PunchOnly)
	{
		if (AttackType == EAttackType::Punch)
		{
			UPhysicAudioSynth::PlaySynthSound(this, EPhysicSoundType::PunchShatter);
			if (GS)
			{
				GS->RegisterSuccessfulHit(BaseScore, Judgement, AttackType, false);
			}
			if (PlayerChar)
			{
				const float HitStop = (Judgement == EHitJudgement::Perfect) ? 0.055f : 0.04f;
				PlayerChar->TriggerHitFeedback(HitStop, 0.95f);
				if (UPhysicAbilitySystemComponent* ASC = PlayerChar->GetPhysicAbilitySystemComponent())
				{
					ASC->TriggerPhysicGameplayCue(
						PhysicGameplayTags::TAG_GameplayCue_Physic_HitImpact,
						GetActorLocation(),
						FLinearColor(1.0f, 0.35f, 0.22f, 1.0f),
						JudgePopup,
						2.2f);
				}
			}
			// 숙이기(S) 상태에서 주먹(J) 타격 시 -> 승룡 어퍼컷 파편이 위로 솟구침!
			const bool bUppercut = PlayerChar && (PlayerChar->GetCurrentStance() == ECharacterStance::Crouching);
			const FVector ShatterDir = bUppercut ? FVector(0.65f, 0.0f, 0.95f) : FVector(1.0f, 0.0f, 0.40f);
			ShatterIntoFragments(ShatterDir, bUppercut ? 1.45f : 1.25f);
			ReturnToSpawnerPool();
			return true;
		}
		else
		{
			UPhysicAudioSynth::PlaySynthSound(this, EPhysicSoundType::MismatchStun);
			if (GS)
			{
				GS->RegisterMismatchPenalty(AttackType, EffectiveWeakness);
			}
			if (PlayerChar)
			{
				PlayerChar->ApplyStunState(0.22f);
				PlayerChar->TriggerHitFeedback(0.04f, 0.65f);
			}
			bDeflectedByMismatch = true;
			Velocity2D = FVector(320.0f, 0.0f, 420.0f);
			GravityAccelZ = -1900.0f;
			AngularSpeedDeg = -640.0f;
			return true;
		}
	}

	// 5. [발차기 전용(KickOnly)] 오브젝트 판정
	if (EffectiveWeakness == EObjectWeakness::KickOnly)
	{
		if (AttackType == EAttackType::Kick)
		{
			UPhysicAudioSynth::PlaySynthSound(this, EPhysicSoundType::KickLaunch);
			if (GS)
			{
				GS->RegisterSuccessfulHit(BaseScore, Judgement, AttackType, true);
				if (bArmorBrokenCore)
				{
					GS->RestorePlayerHealth(1);
				}
			}
			if (PlayerChar && PlayerChar->GetPhysicAbilitySystemComponent())
			{
				const FString KickPopup = bArmorBrokenCore ? TEXT("BOSS SMASH! +1 HP") : JudgePopup;
				PlayerChar->GetPhysicAbilitySystemComponent()->TriggerPhysicGameplayCue(
					PhysicGameplayTags::TAG_GameplayCue_Physic_HitImpact,
					GetActorLocation(),
					FLinearColor(0.20f, 0.92f, 1.0f, 1.0f),
					KickPopup,
					bArmorBrokenCore ? 3.1f : 2.4f);
			}
			LaunchAsReflected(PlayerChar);
			return true;
		}
		else
		{
			UPhysicAudioSynth::PlaySynthSound(this, EPhysicSoundType::MismatchStun);
			if (GS)
			{
				GS->RegisterMismatchPenalty(AttackType, EffectiveWeakness);
			}
			if (PlayerChar)
			{
				PlayerChar->ApplyStunState(0.25f);
				PlayerChar->TriggerHitFeedback(0.05f, 0.8f);
			}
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

void AFlyingObjectBase::TriggerUltimateBlast(APhysicPlayerCharacter* PlayerChar)
{
	if (!bIsActive || bIsReflected)
	{
		return;
	}

	UWorld* World = GetWorld();
	APhysicGameState* GS = World ? World->GetGameState<APhysicGameState>() : nullptr;

	// 필살기 광역 격파는 피버 게이지를 자가 재충전하지 않도록 bGrantFever = false 전달 (무한 필살기 루프 방지)
	if (WeaknessType == EObjectWeakness::KickOnly || WeaknessType == EObjectWeakness::BossArmored)
	{
		WeaknessType = EObjectWeakness::KickOnly;
		if (GS)
		{
			GS->RegisterSuccessfulHit(BaseScore + 100, EHitJudgement::Perfect, EAttackType::Kick, true, false);
		}
		LaunchAsReflected(PlayerChar);
	}
	else
	{
		if (GS)
		{
			GS->RegisterSuccessfulHit(BaseScore + 100, EHitJudgement::Perfect, EAttackType::Punch, false, false);
		}
		ShatterIntoFragments(FVector(1.0f, 0.0f, 0.55f), 1.55f);
		ReturnToSpawnerPool();
	}
}

void AFlyingObjectBase::LaunchAsReflected(APhysicPlayerCharacter* PlayerChar)
{
	bIsReflected = true;
	CurrentChainCount = 0;

	// 캐릭터의 현재 자세(숙이기=대각선 상향 어퍼 킥 / 점프=다이브 바운스 킥 / 서기=직선 강슛)에 따른 궤적 변화!
	const ECharacterStance Stance = PlayerChar ? PlayerChar->GetCurrentStance() : ECharacterStance::Standing;
	if (Stance == ECharacterStance::Crouching)
	{
		// [어퍼 킥 반사]: 하단에서 중단·상단 대각선 위로 치솟으며 공중 물체들까지 요격!
		Velocity2D = FVector(1980.0f, 0.0f, 440.0f);
		GravityAccelZ = -180.0f;
	}
	else if (Stance == ECharacterStance::Jumping)
	{
		// [다이브 바운스 킥 반사]: 상단에서 대각선 아래로 강하게 내려꽂혀 바닥을 튀며 전 고도 싹쓸이!
		Velocity2D = FVector(2080.0f, 0.0f, -640.0f);
		GravityAccelZ = -1550.0f;
	}
	else
	{
		// [기본 직선 강슛]: 해당 레인을 일직선 고속 관통!
		Velocity2D = FVector(2100.0f, 0.0f, 65.0f);
		GravityAccelZ = -120.0f;
	}

	AngularSpeedDeg = -1080.0f;

	if (AuraSprite)
	{
		AuraSprite->SetSpriteColor(FLinearColor(0.25f, 0.95f, 1.0f, 1.0f));
	}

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

	TArray<TObjectPtr<AFlyingObjectBase>> Candidates = OwnerSpawner->GetActiveObjects();
	for (AFlyingObjectBase* Other : Candidates)
	{
		if (!IsValid(Other) || Other == this || !Other->IsObjectActive() || Other->IsReflectedProjectile())
		{
			continue;
		}

		const FVector OtherLoc = Other->GetActorLocation();
		const float CombinedRadius = GetCollisionRadius() + Other->GetCollisionRadius() + 38.0f;
		const float DistX = FMath::Abs(NewLoc.X - OtherLoc.X);
		const float DistZ = FMath::Abs(NewLoc.Z - OtherLoc.Z);

		const bool bCrossedX = (OldLoc.X <= OtherLoc.X + CombinedRadius) && (NewLoc.X >= OtherLoc.X - CombinedRadius);
		if ((DistX <= CombinedRadius || bCrossedX) && DistZ <= CombinedRadius * 1.40f)
		{
			CurrentChainCount++;
			// 연쇄 폭발 단계마다 사운드 피치 상승!
			UPhysicAudioSynth::PlaySynthSound(this, EPhysicSoundType::ChainExplosion, 1.0f + CurrentChainCount * 0.14f);

			if (GS)
			{
				GS->RegisterChainDestruction(CurrentChainCount, Other->GetBaseScore());
			}
			Other->ShatterFromChainHit(Velocity2D, CurrentChainCount);

			if (PlayerChar)
			{
				PlayerChar->TriggerHitFeedback(0.03f, FMath::Min(1.8f, 0.9f + CurrentChainCount * 0.2f));
				if (UPhysicAbilitySystemComponent* ASC = PlayerChar->GetPhysicAbilitySystemComponent())
				{
					ASC->TriggerPhysicGameplayCue(
						PhysicGameplayTags::TAG_GameplayCue_Physic_ChainExplosion,
						OtherLoc,
						FLinearColor(0.18f, 0.96f, 1.0f, 1.0f),
						FString::Printf(TEXT("%d CHAIN!"), CurrentChainCount),
						FMath::Min(4.2f, 2.5f + CurrentChainCount * 0.30f));
				}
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
	const float BodyHitRadiusX = GetCollisionRadius() + 18.0f;

	if (DistX > BodyHitRadiusX)
	{
		return;
	}

	if (PlayerChar->IsDodgingInvincible())
	{
		if (!bHasTriggeredDodgeBonus)
		{
			bHasTriggeredDodgeBonus = true;
			UPhysicAudioSynth::PlaySynthSound(this, EPhysicSoundType::Dodge, 1.3f);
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

	float PlayerBottomZ = 0.0f;
	float PlayerTopZ = 0.0f;
	PlayerChar->GetBodyVerticalBounds(PlayerBottomZ, PlayerTopZ);

	const float ObjRadiusZ = GetCollisionRadius() * 0.68f;
	const float ObjBottomZ = ObjLoc.Z - ObjRadiusZ;
	const float ObjTopZ = ObjLoc.Z + ObjRadiusZ;

	const bool bVerticalOverlap = (ObjBottomZ <= PlayerTopZ) && (ObjTopZ >= PlayerBottomZ);
	if (!bVerticalOverlap)
	{
		if (!bHasTriggeredDodgeBonus && GetEffectiveWeakness() == EObjectWeakness::HazardUnbreakable && ObjLoc.X < PlayerLoc.X)
		{
			bHasTriggeredDodgeBonus = true;
			UPhysicAudioSynth::PlaySynthSound(this, EPhysicSoundType::Dodge, 1.25f);
			if (GS)
			{
				GS->RegisterJustDodge();
			}
		}
		return;
	}

	// 피격 직후 보호 무적(Mercy I-Frames) 중에는 연달아 체력이 깎이지 않도록 안전하게 튕겨내며 소멸
	if (PlayerChar->IsDamageInvincible())
	{
		ShatterIntoFragments(FVector(-0.6f, 0.0f, 0.7f), 0.75f);
		ReturnToSpawnerPool();
		return;
	}

	UPhysicAudioSynth::PlaySynthSound(this, EPhysicSoundType::PlayerHurt);
	ShatterIntoFragments(FVector(-0.8f, 0.0f, 0.6f), 1.0f);
	if (GS)
	{
		const FText Reason = (GetEffectiveWeakness() == EObjectWeakness::HazardUnbreakable)
			? FText::FromString(TEXT("위험 장애물 충돌!"))
			: FText::FromString(TEXT("날아오는 물체에 부딪힘!"));
		GS->ApplyPlayerDamage(1, Reason);
	}
	PlayerChar->GrantDamageInvincibility(0.75f);
	PlayerChar->ApplyStunState(0.22f);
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
