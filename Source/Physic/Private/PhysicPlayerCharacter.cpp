#include "PhysicPlayerCharacter.h"
#include "FlyingObjectBase.h"
#include "ObjectWaveSpawner.h"
#include "PhysicAbilitySystemComponent.h"
#include "PhysicAttributeSet.h"
#include "PhysicAudioSynth.h"
#include "PhysicGameplayTags.h"
#include "PhysicGameState.h"
#include "PhysicPlayerController.h"
#include "PhysicSpriteFactory.h"
#include "PaperFlipbookComponent.h"
#include "PaperSpriteComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"

DEFINE_LOG_CATEGORY_STATIC(LogPhysicAutoDemo, Log, All);

APhysicPlayerCharacter::APhysicPlayerCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(36.0f, 64.0f);
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);

	// 1. Gameplay Ability System (GAS) 컴포넌트 및 어트리뷰트 셋 생성
	AbilitySystemComp = CreateDefaultSubobject<UPhysicAbilitySystemComponent>(TEXT("AbilitySystemComp"));
	AttributeSet = CreateDefaultSubobject<UPhysicAttributeSet>(TEXT("AttributeSet"));

	// 2D XZ 평면 이동 구속
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->bConstrainToPlane = true;
		MoveComp->SetPlaneConstraintNormal(FVector(0.0f, 1.0f, 0.0f));
		MoveComp->GravityScale = 0.0f; // 커스텀 2D 고도 점프 물리로 정교하게 제어
	}

	if (UPaperFlipbookComponent* FlipbookComp = GetSprite())
	{
		FlipbookComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		FlipbookComp->SetCastShadow(false);
		FlipbookComp->SetTranslucentSortPriority(50);
		FlipbookComp->SetRelativeLocation(FVector(0.0f, 0.0f, 43.0f));
	}

	StanceAuraSprite = CreateDefaultSubobject<UPaperSpriteComponent>(TEXT("StanceAuraSprite"));
	StanceAuraSprite->SetupAttachment(GetCapsuleComponent());
	StanceAuraSprite->SetRelativeLocation(FVector(0.0f, -3.0f, 44.0f));
	StanceAuraSprite->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	StanceAuraSprite->SetCastShadow(false);
	StanceAuraSprite->SetTranslucentSortPriority(40);

	AttackSlashSprite = CreateDefaultSubobject<UPaperSpriteComponent>(TEXT("AttackSlashSprite"));
	AttackSlashSprite->SetupAttachment(GetCapsuleComponent());
	AttackSlashSprite->SetRelativeLocation(FVector(110.0f, 5.0f, 95.0f));
	AttackSlashSprite->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AttackSlashSprite->SetCastShadow(false);
	AttackSlashSprite->SetTranslucentSortPriority(60);
	AttackSlashSprite->SetVisibility(false);

	HadoukenWaveSprite = CreateDefaultSubobject<UPaperSpriteComponent>(TEXT("HadoukenWaveSprite"));
	HadoukenWaveSprite->SetupAttachment(GetCapsuleComponent());
	HadoukenWaveSprite->SetUsingAbsoluteLocation(true);
	HadoukenWaveSprite->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HadoukenWaveSprite->SetCastShadow(false);
	HadoukenWaveSprite->SetTranslucentSortPriority(70);
	HadoukenWaveSprite->SetVisibility(false);
}

UAbilitySystemComponent* APhysicPlayerCharacter::GetAbilitySystemComponent() const
{
	return AbilitySystemComp;
}

void APhysicPlayerCharacter::BeginPlay()
{
	Super::BeginPlay();

	if (AbilitySystemComp)
	{
		AbilitySystemComp->InitAbilityActorInfo(this, this);
		AbilitySystemComp->GrantDefaultPhysicAbilities();
	}

	if (StanceAuraSprite)
	{
		StanceAuraSprite->SetSprite(UPhysicSpriteFactory::GetAuraRingSprite(95.0f));
		StanceAuraSprite->SetVisibility(false);
	}
	if (HadoukenWaveSprite)
	{
		HadoukenWaveSprite->SetSprite(UPhysicSpriteFactory::GetHadoukenSprite());
		HadoukenWaveSprite->SetVisibility(false);
	}

	if (FParse::Param(FCommandLine::Get(), TEXT("AutoDemo")))
	{
		bAutoPlayDemoMode = true;
	}
	FParse::Value(FCommandLine::Get(), TEXT("AutoTestSeconds="), AutoTestMaxSeconds);

	ResetCharacterForNewRound();

	if (bAutoPlayDemoMode)
	{
		UE_LOG(LogPhysicAutoDemo, Display, TEXT("[AutoDemo] Mode ENABLED (AutoTestSeconds=%.1f)"), AutoTestMaxSeconds);
	}
}

void APhysicPlayerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		UGameplayStatics::SetGlobalTimeDilation(World, 1.0f);
	}
	Super::EndPlay(EndPlayReason);
}

void APhysicPlayerCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	if (AbilitySystemComp)
	{
		AbilitySystemComp->InitAbilityActorInfo(this, this);
		AbilitySystemComp->GrantDefaultPhysicAbilities();
	}
}

void APhysicPlayerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	if (!PlayerInputComponent)
	{
		return;
	}

	// 점프 어빌리티 (UGA_PhysicJump - 상단 고도 대응 & 하단 위험물 회피): W / SpaceBar / Up
	PlayerInputComponent->BindKey(EKeys::W, IE_Pressed, this, &APhysicPlayerCharacter::ActionJumpPressed);
	PlayerInputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &APhysicPlayerCharacter::ActionJumpPressed);
	PlayerInputComponent->BindKey(EKeys::Up, IE_Pressed, this, &APhysicPlayerCharacter::ActionJumpPressed);

	// 숙이기 어빌리티 (UGA_PhysicCrouch - 하단 고도 타격 & 상·중단 위험물 회피): S / Down
	PlayerInputComponent->BindKey(EKeys::S, IE_Pressed, this, &APhysicPlayerCharacter::ActionCrouchPressed);
	PlayerInputComponent->BindKey(EKeys::S, IE_Released, this, &APhysicPlayerCharacter::ActionCrouchReleased);
	PlayerInputComponent->BindKey(EKeys::Down, IE_Pressed, this, &APhysicPlayerCharacter::ActionCrouchPressed);
	PlayerInputComponent->BindKey(EKeys::Down, IE_Released, this, &APhysicPlayerCharacter::ActionCrouchReleased);

	// 회피/백스텝 어빌리티 (UGA_PhysicDodge - 무적 프레임 I-Frame): LeftShift / RightShift / A / Left
	PlayerInputComponent->BindKey(EKeys::LeftShift, IE_Pressed, this, &APhysicPlayerCharacter::ActionDodgePressed);
	PlayerInputComponent->BindKey(EKeys::RightShift, IE_Pressed, this, &APhysicPlayerCharacter::ActionDodgePressed);
	PlayerInputComponent->BindKey(EKeys::A, IE_Pressed, this, &APhysicPlayerCharacter::ActionDodgePressed);
	PlayerInputComponent->BindKey(EKeys::Left, IE_Pressed, this, &APhysicPlayerCharacter::ActionDodgePressed);

	// 주먹 어빌리티 (UGA_PhysicPunch - 파편 격파): J / Z / 마우스 좌클릭
	PlayerInputComponent->BindKey(EKeys::J, IE_Pressed, this, &APhysicPlayerCharacter::ActionPunchPressed);
	PlayerInputComponent->BindKey(EKeys::Z, IE_Pressed, this, &APhysicPlayerCharacter::ActionPunchPressed);
	PlayerInputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &APhysicPlayerCharacter::ActionPunchPressed);

	// 발차기 어빌리티 (UGA_PhysicKick - 물리 반사 연쇄): K / X / 마우스 우클릭
	PlayerInputComponent->BindKey(EKeys::K, IE_Pressed, this, &APhysicPlayerCharacter::ActionKickPressed);
	PlayerInputComponent->BindKey(EKeys::X, IE_Pressed, this, &APhysicPlayerCharacter::ActionKickPressed);
	PlayerInputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &APhysicPlayerCharacter::ActionKickPressed);

	// GAS 충격파 필살기 어빌리티 (UGA_PhysicShockwaveUlt): Q / L / 마우스 휠클릭
	PlayerInputComponent->BindKey(EKeys::Q, IE_Pressed, this, &APhysicPlayerCharacter::ActionUltimatePressed);
	PlayerInputComponent->BindKey(EKeys::L, IE_Pressed, this, &APhysicPlayerCharacter::ActionUltimatePressed);
	PlayerInputComponent->BindKey(EKeys::MiddleMouseButton, IE_Pressed, this, &APhysicPlayerCharacter::ActionUltimatePressed);

	// AI 자동 시연(Auto-Demo Showcase) 모드 토글: Tab / F1
	PlayerInputComponent->BindKey(EKeys::Tab, IE_Pressed, this, &APhysicPlayerCharacter::ToggleAutoDemoMode);
	PlayerInputComponent->BindKey(EKeys::F1, IE_Pressed, this, &APhysicPlayerCharacter::ToggleAutoDemoMode);
}

void APhysicPlayerCharacter::ToggleAutoDemoMode()
{
	bAutoPlayDemoMode = !bAutoPlayDemoMode;
	if (!bAutoPlayDemoMode && bWantsCrouch)
	{
		ActionCrouchReleased();
	}
	if (UWorld* World = GetWorld())
	{
		if (APhysicGameState* GS = World->GetGameState<APhysicGameState>())
		{
			GS->ShowFeedbackBanner(
				FText::FromString(bAutoPlayDemoMode
					? TEXT("🤖 [AI 자동 시연 모드 ON] GAS 어빌리티·2단 장갑·볼링 연쇄 자동 시연 중! (Tab/F1로 수동 전환)")
					: TEXT("🎮 [수동 조작 모드 ON] 직접 플레이합니다! (Tab/F1로 AI 자동 시연 전환)")),
				bAutoPlayDemoMode ? FLinearColor(0.30f, 1.0f, 0.75f, 1.0f) : FLinearColor(1.0f, 0.90f, 0.30f, 1.0f),
				2.2f);
		}
	}
}

void APhysicPlayerCharacter::ResetCharacterForNewRound()
{
	CurrentStance = ECharacterStance::Standing;
	bWantsCrouch = false;
	bIsAttacking = false;
	bIsInAir = false;
	CurrentHeightZ = PhysicConstants::GetLaneHeightZ(EFlightLane::Low);
	VerticalVelocityZ = 0.0f;
	AttackAnimTimer = 0.0f;
	ActiveHitWindowTimer = 0.0f;
	bActiveAttackHasHit = false;
	AttackRecoveryTimer = 0.0f;
	BufferedAction = EBufferedInputAction::None;
	InputBufferTimer = 0.0f;
	bHadoukenActive = false;
	HadoukenBlastedCount = 0;
	if (HadoukenWaveSprite)
	{
		HadoukenWaveSprite->SetVisibility(false);
	}
	DodgeRemainingTime = 0.0f;
	DodgeCooldownTimer = 0.0f;
	UltimateCooldownTimer = 0.0f;
	bWasUltimateReady = false;
	StunRemainingTime = 0.0f;
	DamageInvincibleTimer = 0.0f;
	HitStopRemainingTime = 0.0f;
	if (UWorld* World = GetWorld())
	{
		UGameplayStatics::SetGlobalTimeDilation(World, 1.0f);
	}
	AutoDemoTelemetryTimer = 0.0f;
	AutoDemoLastLoggedWave = 1;
	AutoDemoUltCount = 0;
	AutoDemoDodgeCount = 0;
	AutoDemoPunchCount = 0;
	AutoDemoKickCount = 0;
	bAutoDemoTestExitRequested = false;
	bAutoDemoWasFeverActive = false;
	CustomTimeDilation = 1.0f;

	if (AttributeSet)
	{
		const APhysicGameState* GS = GetWorld() ? GetWorld()->GetGameState<APhysicGameState>() : nullptr;
		const float MaxHP = GS ? static_cast<float>(GS->GetMaxPlayerHP()) : 6.0f;
		AttributeSet->ResetAttributes(MaxHP, 100.0f);
	}

	SyncGameplayTagsWithState();

	SetActorLocationAndRotation(
		FVector(PhysicConstants::PlayerRunnerX, 0.0f, CurrentHeightZ),
		FRotator::ZeroRotator,
		false,
		nullptr,
		ETeleportType::TeleportPhysics);

	UpdateCharacterFlipbookVisuals();
}

// ============================================================================
// 입력 -> GAS 어빌리티 활성화 요청
// ============================================================================
void APhysicPlayerCharacter::BufferInputAction(EBufferedInputAction Action)
{
	BufferedAction = Action;
	InputBufferTimer = 0.12f;
}

void APhysicPlayerCharacter::ActionJumpPressed()
{
	if (const APhysicGameState* GS = GetWorld() ? GetWorld()->GetGameState<APhysicGameState>() : nullptr)
	{
		if (GS->IsWaitingToStart() || GS->IsGameOver()) { return; }
	}
	if (IsStunned() || bIsInAir)
	{
		BufferInputAction(EBufferedInputAction::Jump);
		return;
	}
	if (AbilitySystemComp)
	{
		AbilitySystemComp->TryActivateAbilityByTagName(PhysicGameplayTags::TAG_Ability_Movement_Jump);
	}
}

void APhysicPlayerCharacter::ActionCrouchPressed()
{
	if (const APhysicGameState* GS = GetWorld() ? GetWorld()->GetGameState<APhysicGameState>() : nullptr)
	{
		if (GS->IsWaitingToStart() || GS->IsGameOver()) { return; }
	}
	bWantsCrouch = true;
	if (AbilitySystemComp)
	{
		AbilitySystemComp->TryActivateAbilityByTagName(PhysicGameplayTags::TAG_Ability_Movement_Crouch);
	}
}

void APhysicPlayerCharacter::ActionCrouchReleased()
{
	bWantsCrouch = false;
	if (!bIsInAir && CurrentStance == ECharacterStance::Crouching)
	{
		CurrentStance = ECharacterStance::Standing;
		SyncGameplayTagsWithState();
		UpdateCharacterFlipbookVisuals();
	}
}

void APhysicPlayerCharacter::ActionDodgePressed()
{
	if (const APhysicGameState* GS = GetWorld() ? GetWorld()->GetGameState<APhysicGameState>() : nullptr)
	{
		if (GS->IsWaitingToStart() || GS->IsGameOver()) { return; }
	}
	if (IsStunned() || DodgeCooldownTimer > 0.0f)
	{
		BufferInputAction(EBufferedInputAction::Dodge);
		return;
	}
	if (AbilitySystemComp)
	{
		AbilitySystemComp->TryActivateAbilityByTagName(PhysicGameplayTags::TAG_Ability_Movement_Dodge);
	}
}

void APhysicPlayerCharacter::ActionPunchPressed()
{
	if (const APhysicGameState* GS = GetWorld() ? GetWorld()->GetGameState<APhysicGameState>() : nullptr)
	{
		if (GS->IsWaitingToStart() || GS->IsGameOver()) { return; }
	}
	if (IsStunned() || AttackRecoveryTimer > 0.0f)
	{
		BufferInputAction(EBufferedInputAction::Punch);
		return;
	}
	if (AbilitySystemComp)
	{
		AbilitySystemComp->TryActivateAbilityByTagName(PhysicGameplayTags::TAG_Ability_Action_Punch);
	}
}

void APhysicPlayerCharacter::ActionKickPressed()
{
	if (const APhysicGameState* GS = GetWorld() ? GetWorld()->GetGameState<APhysicGameState>() : nullptr)
	{
		if (GS->IsWaitingToStart() || GS->IsGameOver()) { return; }
	}
	if (IsStunned() || AttackRecoveryTimer > 0.0f)
	{
		BufferInputAction(EBufferedInputAction::Kick);
		return;
	}
	if (AbilitySystemComp)
	{
		AbilitySystemComp->TryActivateAbilityByTagName(PhysicGameplayTags::TAG_Ability_Action_Kick);
	}
}

void APhysicPlayerCharacter::ActionUltimatePressed()
{
	if (const APhysicGameState* GS = GetWorld() ? GetWorld()->GetGameState<APhysicGameState>() : nullptr)
	{
		if (GS->IsWaitingToStart() || GS->IsGameOver()) { return; }
	}
	if (AbilitySystemComp)
	{
		AbilitySystemComp->TryActivateAbilityByTagName(PhysicGameplayTags::TAG_Ability_Action_Ultimate);
	}
}

// ============================================================================
// GAS GameplayAbility 내부 실행 동작
// ============================================================================
void APhysicPlayerCharacter::ExecuteJumpAbilityInternal()
{
	if (!bIsInAir)
	{
		UPhysicAudioSynth::PlaySynthSound(this, EPhysicSoundType::Jump);
		bIsInAir = true;
		bWantsCrouch = false;
		// 상단(High Lane = 290.f) 고도에 정확히 주먹/발이 닿는 점프 초기 속도
		VerticalVelocityZ = 1040.0f;
		CurrentStance = ECharacterStance::Jumping;
		SyncGameplayTagsWithState();
		UpdateCharacterFlipbookVisuals();
	}
}

void APhysicPlayerCharacter::ExecuteCrouchAbilityInternal()
{
	if (bIsInAir)
	{
		// 공중에서 S/아래 키 입력 시 고속 급강하(Fast Fall)!
		VerticalVelocityZ = FMath::Min(VerticalVelocityZ, -1550.0f);
	}
	else
	{
		CurrentStance = ECharacterStance::Crouching;
		SyncGameplayTagsWithState();
		UpdateCharacterFlipbookVisuals();
	}
}

void APhysicPlayerCharacter::ExecuteDodgeAbilityInternal()
{
	UPhysicAudioSynth::PlaySynthSound(this, EPhysicSoundType::Dodge);
	DodgeRemainingTime = 0.40f;
	DodgeCooldownTimer = 0.50f;
	CurrentStance = ECharacterStance::Dodging;
	SyncGameplayTagsWithState();
	UpdateCharacterFlipbookVisuals();
}

void APhysicPlayerCharacter::ExecutePunchAbilityInternal()
{
	UPhysicAudioSynth::PlaySynthSound(this, EPhysicSoundType::PunchKiai, FMath::FRandRange(0.97f, 1.05f));
	bIsAttacking = true;
	ActiveAttackType = EAttackType::Punch;
	AttackAnimTimer = 0.17f;

	if (AttackSlashSprite)
	{
		const bool bLowAttack = (CurrentStance == ECharacterStance::Crouching || bWantsCrouch) && !bIsInAir;
		const float SlashZ = bLowAttack ? 14.0f : (bIsInAir ? 115.0f : 96.0f);
		AttackSlashSprite->SetRelativeLocation(FVector(bLowAttack ? 96.0f : 90.0f, 5.0f, SlashZ));
		AttackSlashSprite->SetRelativeScale3D(FVector(0.72f, 1.0f, 0.85f));
		AttackSlashSprite->SetSprite(UPhysicSpriteFactory::GetAttackSlashSprite(EAttackType::Punch));
		AttackSlashSprite->SetSpriteColor(FLinearColor(1.0f, 0.96f, 0.86f, 0.96f));
		AttackSlashSprite->SetVisibility(true);
	}

	UpdateCharacterFlipbookVisuals();
	ActiveHitWindowTimer = 0.085f;
	bActiveAttackHasHit = false;
	AttackRecoveryTimer = 0.0f;
	if (ExecuteAttackHitCheck(EAttackType::Punch))
	{
		bActiveAttackHasHit = true;
		ActiveHitWindowTimer = 0.0f;
		AttackRecoveryTimer = 0.0f;
	}
}

void APhysicPlayerCharacter::ExecuteKickAbilityInternal()
{
	UPhysicAudioSynth::PlaySynthSound(this, EPhysicSoundType::KickKiai, FMath::FRandRange(0.96f, 1.04f));
	bIsAttacking = true;
	ActiveAttackType = EAttackType::Kick;
	AttackAnimTimer = 0.22f;

	if (AttackSlashSprite)
	{
		const bool bLowAttack = (CurrentStance == ECharacterStance::Crouching || bWantsCrouch) && !bIsInAir;
		const float SlashZ = bLowAttack ? 12.0f : (bIsInAir ? 115.0f : 96.0f);
		AttackSlashSprite->SetRelativeLocation(FVector(bLowAttack ? 100.0f : 94.0f, 5.0f, SlashZ));
		AttackSlashSprite->SetRelativeScale3D(FVector(0.76f, 1.0f, 0.88f));
		AttackSlashSprite->SetSprite(UPhysicSpriteFactory::GetAttackSlashSprite(EAttackType::Kick));
		AttackSlashSprite->SetSpriteColor(FLinearColor(0.82f, 0.98f, 1.0f, 0.96f));
		AttackSlashSprite->SetVisibility(true);
	}

	UpdateCharacterFlipbookVisuals();
	ActiveHitWindowTimer = 0.095f;
	bActiveAttackHasHit = false;
	AttackRecoveryTimer = 0.0f;
	if (ExecuteAttackHitCheck(EAttackType::Kick))
	{
		bActiveAttackHasHit = true;
		ActiveHitWindowTimer = 0.0f;
		AttackRecoveryTimer = 0.0f;
	}
}

bool APhysicPlayerCharacter::IsUltimateReady() const
{
	const UWorld* World = GetWorld();
	const APhysicGameState* GS = World ? World->GetGameState<APhysicGameState>() : nullptr;
	if (!GS || GS->IsGameOver() || GS->IsWaitingToStart())
	{
		return false;
	}
	return (UltimateCooldownTimer <= 0.0f) && (GS->IsFeverActive() || GS->GetFeverPercent() >= 0.50f);
}

void APhysicPlayerCharacter::ExecuteUltimateAbilityInternal()
{
	UWorld* World = GetWorld();
	APhysicGameState* GS = World ? World->GetGameState<APhysicGameState>() : nullptr;
	if (!GS || GS->IsGameOver() || GS->IsWaitingToStart())
	{
		return;
	}

	const float CurrentFeverPct = GS->GetFeverPercent() * 100.0f;
	if (!GS->IsFeverActive() && CurrentFeverPct < 50.0f)
	{
		GS->ShowFeedbackBanner(
			FText::FromString(TEXT("⚡ 충격파 필살기[Q/L]는 피버 게이지 50% 이상일 때 발동 가능합니다!")),
			FLinearColor(1.0f, 0.55f, 0.25f, 1.0f),
			1.2f);
		return;
	}

	if (!GS->IsFeverActive())
	{
		GS->AddFeverGauge(-50.0f);
	}

	// 피버 중 무료 파동권은 4.5초 쿨다운으로 과도한 연속 남발 방지 (일반 시 3.2초)
	UltimateCooldownTimer = GS->IsFeverActive() ? 4.5f : 3.2f;
	bIsAttacking = true;
	ActiveAttackType = EAttackType::Punch;
	AttackAnimTimer = 0.26f;
	UpdateCharacterFlipbookVisuals();

	UPhysicAudioSynth::PlaySynthSound(this, EPhysicSoundType::UltimateShockwave);
	TriggerHitFeedback(0.055f, 1.25f);

	if (AbilitySystemComp)
	{
		AbilitySystemComp->TriggerPhysicGameplayCue(
			PhysicGameplayTags::TAG_GameplayCue_Physic_ShockwaveUlt,
			GetActorLocation() + FVector(120.0f, 0.0f, 80.0f),
			FLinearColor(0.25f, 0.85f, 1.0f, 1.0f),
			TEXT("HADOUKEN!! 파동권!!"),
			4.8f);
	}

	// 류 스타일 거대 푸른 파동권(Hadouken) 에너지탄 발사 -> 화면을 가로지르며 전 레인 물체 연쇄 격파!
	bHadoukenActive = true;
	HadoukenWorldX = GetActorLocation().X + 120.0f;
	HadoukenWorldZ = PhysicConstants::GetLaneHeightZ(EFlightLane::Mid);
	HadoukenBlastedCount = 0;
	if (HadoukenWaveSprite)
	{
		HadoukenWaveSprite->SetWorldLocation(FVector(HadoukenWorldX, 12.0f, HadoukenWorldZ));
		HadoukenWaveSprite->SetRelativeScale3D(FVector(1.35f, 1.0f, 1.35f));
		HadoukenWaveSprite->SetVisibility(true);
	}

	GS->ShowFeedbackBanner(
		FText::FromString(TEXT("🌊 파동권(HADOUKEN)!! 전방위 기공파 발사!!")),
		FLinearColor(0.25f, 0.92f, 1.0f, 1.0f),
		1.5f);

	if (bAutoPlayDemoMode)
	{
		++AutoDemoUltCount;
		UE_LOG(LogPhysicAutoDemo, Display, TEXT("[AutoDemo] Event=HadoukenFired Count=%d Wave=%d Score=%d Combo=%d"),
			AutoDemoUltCount, GS->GetStageWaveNumber(), GS->GetCurrentScore(), GS->GetCurrentCombo());
	}

	SyncGameplayTagsWithState();
}

void APhysicPlayerCharacter::UpdateHadoukenProjectile(float DeltaTime)
{
	if (!bHadoukenActive)
	{
		return;
	}

	UWorld* World = GetWorld();
	HadoukenWorldX += 2150.0f * DeltaTime;

	if (HadoukenWaveSprite)
	{
		const float Pulse = 1.32f + 0.12f * FMath::Sin(HadoukenWorldX * 0.035f);
		HadoukenWaveSprite->SetWorldLocation(FVector(HadoukenWorldX, 12.0f, HadoukenWorldZ));
		HadoukenWaveSprite->SetRelativeScale3D(FVector(Pulse, 1.0f, Pulse));
	}

	if (World)
	{
		const float PlayerX = GetActorLocation().X;
		for (TActorIterator<AFlyingObjectBase> It(World); It; ++It)
		{
			AFlyingObjectBase* Obj = *It;
			if (!IsValid(Obj) || !Obj->IsObjectActive() || Obj->IsReflectedProjectile())
			{
				continue;
			}
			const float ObjX = Obj->GetActorLocation().X;
			if (ObjX >= PlayerX - 80.0f && ObjX <= HadoukenWorldX + 145.0f)
			{
				Obj->TriggerUltimateBlast(this);
				++HadoukenBlastedCount;
			}
		}
	}

	if (HadoukenWorldX > PhysicConstants::DespawnRightX)
	{
		bHadoukenActive = false;
		if (HadoukenWaveSprite)
		{
			HadoukenWaveSprite->SetVisibility(false);
		}
	}
}

void APhysicPlayerCharacter::ApplyStunState(float DurationSeconds)
{
	StunRemainingTime = FMath::Max(StunRemainingTime, DurationSeconds);
	DodgeRemainingTime = 0.0f;
	bIsAttacking = false;
	if (AttackSlashSprite)
	{
		AttackSlashSprite->SetVisibility(false);
	}
	CurrentStance = ECharacterStance::Stunned;
	SyncGameplayTagsWithState();
	UpdateCharacterFlipbookVisuals();
}

void APhysicPlayerCharacter::GrantDamageInvincibility(float DurationSeconds)
{
	DamageInvincibleTimer = FMath::Max(DamageInvincibleTimer, DurationSeconds);
}

void APhysicPlayerCharacter::TriggerHitFeedback(float HitStopDuration, float ShakeIntensity)
{
	// 일반 타격마다 월드 전체를 정지시키면 횡스크롤 프레임이 뚝뚝 끊겨 보이므로,
	// 강한 피격/필살기/대형 반사(>= 0.058s)에만 0.022초 미세 감속(0.25x)만 적용해 60fps 흐름 유지
	if (HitStopDuration >= 0.058f)
	{
		HitStopRemainingTime = FMath::Max(HitStopRemainingTime, 0.022f);
		if (UWorld* World = GetWorld())
		{
			UGameplayStatics::SetGlobalTimeDilation(World, 0.25f);
		}
	}

	if (APhysicPlayerController* PC = Cast<APhysicPlayerController>(GetController()))
	{
		PC->TriggerCameraImpact(ShakeIntensity);
	}
}

bool APhysicPlayerCharacter::IsDodgingInvincible() const
{
	if (AbilitySystemComp && AbilitySystemComp->HasMatchingGameplayTag(PhysicGameplayTags::TAG_State_Dodging_Invincible))
	{
		return true;
	}
	return CurrentStance == ECharacterStance::Dodging && DodgeRemainingTime > 0.0f;
}

bool APhysicPlayerCharacter::IsStunned() const
{
	if (AbilitySystemComp && AbilitySystemComp->HasMatchingGameplayTag(PhysicGameplayTags::TAG_State_Debuff_Stunned))
	{
		return true;
	}
	return CurrentStance == ECharacterStance::Stunned && StunRemainingTime > 0.0f;
}

EFlightLane APhysicPlayerCharacter::GetActiveAttackLane() const
{
	if (bIsInAir || CurrentHeightZ > 120.0f)
	{
		return EFlightLane::High;
	}
	if (CurrentStance == ECharacterStance::Crouching || bWantsCrouch)
	{
		return EFlightLane::Low;
	}
	return EFlightLane::Mid;
}

void APhysicPlayerCharacter::GetBodyVerticalBounds(float& OutBottomZ, float& OutTopZ) const
{
	if (CurrentStance == ECharacterStance::Crouching)
	{
		// 숙이기 상태: 하단(Low=65)만 차지하므로 상단(High=290) 및 중단(Mid=175) 물체를 안전하게 흘려보냄
		OutBottomZ = 10.0f;
		OutTopZ = 115.0f;
	}
	else if (bIsInAir)
	{
		// 점프 상태: 하단(Low=65) 물체를 뛰어넘음
		OutBottomZ = CurrentHeightZ + 35.0f;
		OutTopZ = CurrentHeightZ + 165.0f;
	}
	else
	{
		// 기본 서 있는 상태: 하단(Low=65) 및 중단(Mid=175) 영역 차지, 상단(High=290)은 머리 위로 지나감
		OutBottomZ = 10.0f;
		OutTopZ = 215.0f;
	}
}

bool APhysicPlayerCharacter::ExecuteAttackHitCheck(EAttackType AttackType)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	const FVector PlayerLoc = GetActorLocation();
	const EFlightLane PlayerAttackLane = GetActiveAttackLane();
	const float TargetLaneCenterZ = PhysicConstants::GetLaneHeightZ(PlayerAttackLane);
	const APhysicGameState* GS = World->GetGameState<APhysicGameState>();
	const float ReachMult = GS ? GS->GetStrikeReachMultiplier() : 1.0f;
	const float MaxForwardReachX = 300.0f * ReachMult;
	const float PerfectWindowX = 66.0f * ReachMult;
	const float GreatWindowX = 132.0f * ReachMult;

	AFlyingObjectBase* BestTarget = nullptr;
	float BestDistX = TNumericLimits<float>::Max();

	for (TActorIterator<AFlyingObjectBase> It(World); It; ++It)
	{
		AFlyingObjectBase* Obj = *It;
		if (!IsValid(Obj) || !Obj->IsObjectActive() || Obj->IsReflectedProjectile())
		{
			continue;
		}

		const FVector ObjLoc = Obj->GetActorLocation();
		const float DeltaX = ObjLoc.X - PlayerLoc.X;

		// 전방 타격 판정 구간: 캐릭터 뒤쪽(-95cm) ~ 전방(+300cm * 달인의 안목 특성 배율)
		if (DeltaX < -95.0f || DeltaX > MaxForwardReachX)
		{
			continue;
		}

		// 상·중·하 자세 일치 검사 (포물선·바운스 변칙 궤적은 수직 판정 여유 148cm로 불합리한 헛스윙 방지)
		const EFlightLane ObjLane = Obj->GetCurrentFlightLane();
		const float VerticalDiff = FMath::Abs(ObjLoc.Z - TargetLaneCenterZ);
		const bool bCurvedTrajectory = (Obj->GetTrajectoryType() != EFlyingTrajectory::Linear);
		const float VerticalTolerance = bCurvedTrajectory ? 148.0f : 108.0f;
		const bool bLaneMatches = (ObjLane == PlayerAttackLane) || (VerticalDiff <= VerticalTolerance);

		if (!bLaneMatches)
		{
			continue;
		}

		const float AbsDistX = FMath::Abs(DeltaX - 115.0f);
		if (AbsDistX < BestDistX)
		{
			BestDistX = AbsDistX;
			BestTarget = Obj;
		}
	}

	if (BestTarget)
	{
		EHitJudgement Judgement = EHitJudgement::Good;
		if (BestDistX <= PerfectWindowX)
		{
			Judgement = EHitJudgement::Perfect;
		}
		else if (BestDistX <= GreatWindowX)
		{
			Judgement = EHitJudgement::Great;
		}

		return BestTarget->OnHitByPlayer(AttackType, Judgement, this);
	}
	return false;
}

void APhysicPlayerCharacter::Tick(float DeltaTime)
{
	// 글로벌 역경직(Hit Stop) 타이머는 실제 경과 시간 기준으로 복구
	UWorld* World = GetWorld();
	const float CurrentDilation = World ? UGameplayStatics::GetGlobalTimeDilation(World) : 1.0f;
	const float RealDelta = DeltaTime / FMath::Max(0.01f, CurrentDilation);
	if (HitStopRemainingTime > 0.0f)
	{
		HitStopRemainingTime -= RealDelta;
		if (HitStopRemainingTime <= 0.0f)
		{
			HitStopRemainingTime = 0.0f;
			if (World)
			{
				UGameplayStatics::SetGlobalTimeDilation(World, 1.0f);
			}
		}
	}

	Super::Tick(DeltaTime);

	if (AttackRecoveryTimer > 0.0f)
	{
		AttackRecoveryTimer = FMath::Max(0.0f, AttackRecoveryTimer - DeltaTime);
	}

	// 타격 유지 프레임(Active Hit Window): 0.085초 동안 들어오는 물체도 공정하게 적중(적중 시 즉시 캔슬, 헛스윙 시 0.13초 리커버리)
	if (ActiveHitWindowTimer > 0.0f && !bActiveAttackHasHit && !IsStunned())
	{
		if (ExecuteAttackHitCheck(ActiveAttackType))
		{
			bActiveAttackHasHit = true;
			ActiveHitWindowTimer = 0.0f;
			AttackRecoveryTimer = 0.0f;
		}
		else
		{
			ActiveHitWindowTimer = FMath::Max(0.0f, ActiveHitWindowTimer - DeltaTime);
			if (ActiveHitWindowTimer <= 0.0f && !bActiveAttackHasHit)
			{
				AttackRecoveryTimer = 0.13f;
			}
		}
	}

	// 선입력 버퍼(Input Buffer 0.12초): 경직·리커버리·착지 직전 입력이 즉시 이어지도록 처리
	if (InputBufferTimer > 0.0f)
	{
		InputBufferTimer = FMath::Max(0.0f, InputBufferTimer - DeltaTime);
		if (BufferedAction != EBufferedInputAction::None && !IsStunned())
		{
			if (BufferedAction == EBufferedInputAction::Punch && AttackRecoveryTimer <= 0.0f)
			{
				BufferedAction = EBufferedInputAction::None;
				InputBufferTimer = 0.0f;
				ActionPunchPressed();
			}
			else if (BufferedAction == EBufferedInputAction::Kick && AttackRecoveryTimer <= 0.0f)
			{
				BufferedAction = EBufferedInputAction::None;
				InputBufferTimer = 0.0f;
				ActionKickPressed();
			}
			else if (BufferedAction == EBufferedInputAction::Jump && !bIsInAir)
			{
				BufferedAction = EBufferedInputAction::None;
				InputBufferTimer = 0.0f;
				ActionJumpPressed();
			}
			else if (BufferedAction == EBufferedInputAction::Dodge && DodgeCooldownTimer <= 0.0f)
			{
				BufferedAction = EBufferedInputAction::None;
				InputBufferTimer = 0.0f;
				ActionDodgePressed();
			}
		}
		if (InputBufferTimer <= 0.0f)
		{
			BufferedAction = EBufferedInputAction::None;
		}
	}

	UpdateHadoukenProjectile(DeltaTime);

	if (DodgeCooldownTimer > 0.0f)
	{
		DodgeCooldownTimer = FMath::Max(0.0f, DodgeCooldownTimer - DeltaTime);
	}

	if (UltimateCooldownTimer > 0.0f)
	{
		UltimateCooldownTimer = FMath::Max(0.0f, UltimateCooldownTimer - DeltaTime);
	}

	if (DamageInvincibleTimer > 0.0f)
	{
		DamageInvincibleTimer = FMath::Max(0.0f, DamageInvincibleTimer - DeltaTime);
	}

	bool bVisualStateDirty = false;

	if (AttackAnimTimer > 0.0f)
	{
		AttackAnimTimer -= DeltaTime;
		if (AttackAnimTimer <= 0.0f)
		{
			AttackAnimTimer = 0.0f;
			bIsAttacking = false;
			if (AttackSlashSprite)
			{
				AttackSlashSprite->SetVisibility(false);
			}
			bVisualStateDirty = true;
		}
	}

	if (StunRemainingTime > 0.0f)
	{
		StunRemainingTime -= DeltaTime;
		if (StunRemainingTime <= 0.0f)
		{
			StunRemainingTime = 0.0f;
			CurrentStance = bIsInAir ? ECharacterStance::Jumping : (bWantsCrouch ? ECharacterStance::Crouching : ECharacterStance::Standing);
			bVisualStateDirty = true;
		}
	}

	if (DodgeRemainingTime > 0.0f)
	{
		DodgeRemainingTime -= DeltaTime;
		if (DodgeRemainingTime <= 0.0f)
		{
			DodgeRemainingTime = 0.0f;
			if (StunRemainingTime <= 0.0f)
			{
				CurrentStance = bIsInAir ? ECharacterStance::Jumping : (bWantsCrouch ? ECharacterStance::Crouching : ECharacterStance::Standing);
			}
			bVisualStateDirty = true;
		}
	}

	if (bAutoPlayDemoMode)
	{
		UpdateAutoDemoAI(DeltaTime);
	}

	UpdateVerticalPhysics(DeltaTime);
	SyncGameplayTagsWithState();

	if (bVisualStateDirty)
	{
		UpdateCharacterFlipbookVisuals();
	}

	// 필살기 사용 가능 전환 순간 알림(청량한 차임 + 월드 팝업) 및 캐릭터 주변 기공 오라 연출
	const bool bUltReadyNow = IsUltimateReady();
	if (bUltReadyNow && !bWasUltimateReady)
	{
		UPhysicAudioSynth::PlaySynthSound(this, EPhysicSoundType::FeverStart, 1.38f);
		if (AbilitySystemComp)
		{
			AbilitySystemComp->TriggerPhysicGameplayCue(
				PhysicGameplayTags::TAG_GameplayCue_Physic_HitImpact,
				GetActorLocation() + FVector(0.0f, 0.0f, 125.0f),
				FLinearColor(0.22f, 0.94f, 1.0f, 1.0f),
				TEXT("ULT READY! [Q/L]"),
				1.3f);
		}
	}
	bWasUltimateReady = bUltReadyNow;

	// 회피 무적 / 피버 모드 / 필살기 준비 완료 시 캐릭터 주변 오라 링 표시
	if (StanceAuraSprite)
	{
		const APhysicGameState* GS = GetWorld() ? GetWorld()->GetGameState<APhysicGameState>() : nullptr;
		const bool bFever = GS && GS->IsFeverActive();
		const float PulseTime = GetWorld() ? static_cast<float>(GetWorld()->GetTimeSeconds()) : 0.0f;
		const float PulseWave = 0.5f + 0.5f * FMath::Sin(PulseTime * 8.5f);
		if (IsDodgingInvincible())
		{
			StanceAuraSprite->SetVisibility(true);
			StanceAuraSprite->SetRelativeScale3D(FVector(1.0f, 1.0f, 1.0f));
			StanceAuraSprite->SetSpriteColor(FLinearColor(0.15f, 0.95f, 1.0f, 0.85f));
		}
		else if (IsDamageInvincible())
		{
			StanceAuraSprite->SetVisibility(true);
			StanceAuraSprite->SetRelativeScale3D(FVector(1.0f, 1.0f, 1.0f));
			StanceAuraSprite->SetSpriteColor(FLinearColor(0.75f, 0.92f, 1.0f, 0.55f));
		}
		else if (bFever)
		{
			StanceAuraSprite->SetVisibility(true);
			const float FeverScale = 1.02f + 0.06f * PulseWave;
			StanceAuraSprite->SetRelativeScale3D(FVector(FeverScale, 1.0f, FeverScale));
			StanceAuraSprite->SetSpriteColor(FLinearColor(1.0f, 0.85f, 0.15f, 0.72f + 0.16f * PulseWave));
		}
		else if (bUltReadyNow)
		{
			// 필살기(파동권) 사용 가능 시 푸른 기공 오라가 캐릭터 주변에서 맥동
			StanceAuraSprite->SetVisibility(true);
			const float UltScale = 0.94f + 0.10f * PulseWave;
			StanceAuraSprite->SetRelativeScale3D(FVector(UltScale, 1.0f, UltScale));
			StanceAuraSprite->SetSpriteColor(FLinearColor(0.16f, 0.88f, 1.0f, 0.42f + 0.28f * PulseWave));
		}
		else
		{
			StanceAuraSprite->SetVisibility(false);
		}
	}
}

void APhysicPlayerCharacter::UpdateAutoDemoAI(float DeltaTime)
{
	UWorld* World = GetWorld();
	APhysicGameState* GS = World ? World->GetGameState<APhysicGameState>() : nullptr;
	if (!World || !GS)
	{
		return;
	}

	// 1. Auto-Demo 진행 이벤트 및 주기적 텔레메트리 로깅 (자동화 검증용)
	const int32 CurrentWave = GS->GetStageWaveNumber();
	if (CurrentWave > AutoDemoLastLoggedWave)
	{
		AutoDemoLastLoggedWave = CurrentWave;
		UE_LOG(LogPhysicAutoDemo, Display, TEXT("[AutoDemo] WaveAdvanced Wave=%d BossWave=%s Score=%d HP=%d/%d Combo=%d MaxCombo=%d Perk=\"%s\""),
			CurrentWave,
			GS->IsBossWave() ? TEXT("true") : TEXT("false"),
			GS->GetCurrentScore(),
			GS->GetPlayerHP(),
			GS->GetMaxPlayerHP(),
			GS->GetCurrentCombo(),
			GS->GetMaxCombo(),
			*GS->GetActivePerkSummary());
	}

	const bool bFeverNow = GS->IsFeverActive();
	if (bFeverNow != bAutoDemoWasFeverActive)
	{
		bAutoDemoWasFeverActive = bFeverNow;
		UE_LOG(LogPhysicAutoDemo, Display, TEXT("[AutoDemo] FeverState=%s Time=%.1fs Wave=%d Score=%d Combo=%d"),
			bFeverNow ? TEXT("ACTIVE") : TEXT("ENDED"),
			GS->GetElapsedSurvivalTime(),
			CurrentWave,
			GS->GetCurrentScore(),
			GS->GetCurrentCombo());
	}

	AutoDemoTelemetryTimer += DeltaTime;
	if (AutoDemoTelemetryTimer >= 5.0f)
	{
		AutoDemoTelemetryTimer -= 5.0f;
		int32 ActiveNonReflected = 0;
		for (TActorIterator<AFlyingObjectBase> It(World); It; ++It)
		{
			if (IsValid(*It) && (*It)->IsObjectActive() && !(*It)->IsReflectedProjectile())
			{
				++ActiveNonReflected;
			}
		}

		UE_LOG(LogPhysicAutoDemo, Display, TEXT("[AutoDemo] Status Time=%.1fs Wave=%d HP=%d/%d Score=%d Combo=%d MaxCombo=%d Smashed=%d Chains=%d MaxChain=%d Fever=%.0f%% Speed=%.2fx Punch=%d Kick=%d Dodge=%d Ult=%d ActiveObjs=%d"),
			GS->GetElapsedSurvivalTime(),
			CurrentWave,
			GS->GetPlayerHP(),
			GS->GetMaxPlayerHP(),
			GS->GetCurrentScore(),
			GS->GetCurrentCombo(),
			GS->GetMaxCombo(),
			GS->GetTotalObjectsSmashed(),
			GS->GetTotalChainHits(),
			GS->GetMaxChainRecord(),
			GS->GetFeverPercent() * 100.0f,
			GS->GetScrollSpeedMultiplier(),
			AutoDemoPunchCount,
			AutoDemoKickCount,
			AutoDemoDodgeCount,
			AutoDemoUltCount,
			ActiveNonReflected);
	}

	if (AutoTestMaxSeconds > 0.0f && !bAutoDemoTestExitRequested && GS->GetElapsedSurvivalTime() >= AutoTestMaxSeconds)
	{
		bAutoDemoTestExitRequested = true;
		UE_LOG(LogPhysicAutoDemo, Display, TEXT("[AutoDemo] TEST_COMPLETE Time=%.1fs Wave=%d HP=%d/%d Score=%d HighScore=%d Combo=%d MaxCombo=%d Smashed=%d Chains=%d MaxChain=%d Punch=%d Kick=%d Dodge=%d Ult=%d GameOver=%s"),
			GS->GetElapsedSurvivalTime(),
			CurrentWave,
			GS->GetPlayerHP(),
			GS->GetMaxPlayerHP(),
			GS->GetCurrentScore(),
			GS->GetHighScore(),
			GS->GetCurrentCombo(),
			GS->GetMaxCombo(),
			GS->GetTotalObjectsSmashed(),
			GS->GetTotalChainHits(),
			GS->GetMaxChainRecord(),
			AutoDemoPunchCount,
			AutoDemoKickCount,
			AutoDemoDodgeCount,
			AutoDemoUltCount,
			GS->IsGameOver() ? TEXT("true") : TEXT("false"));

		UKismetSystemLibrary::QuitGame(World, Cast<APlayerController>(GetController()), EQuitPreference::Quit, true);
		return;
	}

	if (GS->IsGameOver() || GS->IsWaitingToStart() || IsStunned())
	{
		return;
	}

	const FVector PlayerLoc = GetActorLocation();
	AFlyingObjectBase* ClosestHazard = nullptr;
	float ClosestHazardDeltaX = TNumericLimits<float>::Max();
	AFlyingObjectBase* ClosestTarget = nullptr;
	float ClosestTargetDeltaX = TNumericLimits<float>::Max();
	int32 ScreenObjectCount = 0;

	for (TActorIterator<AFlyingObjectBase> It(World); It; ++It)
	{
		AFlyingObjectBase* Obj = *It;
		if (!IsValid(Obj) || !Obj->IsObjectActive() || Obj->IsReflectedProjectile())
		{
			continue;
		}

		const float DeltaX = Obj->GetActorLocation().X - PlayerLoc.X;
		if (DeltaX > -20.0f && DeltaX < 1050.0f)
		{
			++ScreenObjectCount;
		}

		if (Obj->GetEffectiveWeakness() == EObjectWeakness::HazardUnbreakable)
		{
			// 이미 캐릭터 정면을 안전하게 통과 중인 위험물(DeltaX <= -12)은 무시하여 후속 타겟 반응을 막지 않음
			if (DeltaX > -12.0f && DeltaX < ClosestHazardDeltaX && DeltaX < 420.0f)
			{
				ClosestHazardDeltaX = DeltaX;
				ClosestHazard = Obj;
			}
		}
		else
		{
			if (DeltaX > -25.0f && DeltaX < ClosestTargetDeltaX && DeltaX < 850.0f)
			{
				ClosestTargetDeltaX = DeltaX;
				ClosestTarget = Obj;
			}
		}
	}

	// 2. 화면에 물체가 3개 이상 몰려 있고 피버 게이지가 55% 이상(또는 피버 타임 중)이면 GAS 충격파 필살기 자동 시연!
	if (ScreenObjectCount >= 3 && UltimateCooldownTimer <= 0.0f && (GS->IsFeverActive() || GS->GetFeverPercent() >= 0.55f))
	{
		ActionUltimatePressed();
		return;
	}

	auto TryStrikeTargetInRange = [&](AFlyingObjectBase* Target, float TargetDeltaX)
	{
		if (!Target || TargetDeltaX < -20.0f || TargetDeltaX > 160.0f || AttackAnimTimer > 0.02f || AttackRecoveryTimer > 0.0f)
		{
			return;
		}

		const EObjectWeakness TargetWeakness = Target->GetEffectiveWeakness();
		if (TargetWeakness == EObjectWeakness::PunchOnly || TargetWeakness == EObjectWeakness::BossArmored)
		{
			++AutoDemoPunchCount;
			ActionPunchPressed();
		}
		else if (TargetWeakness == EObjectWeakness::KickOnly || TargetWeakness == EObjectWeakness::FreeHit)
		{
			++AutoDemoKickCount;
			ActionKickPressed();
		}
	};

	// 3. 위험물(HazardUnbreakable)이 우선 처리 대상일 때: 고도별 회피 수행 + 동일 고도 타겟 반격 허용
	if (ClosestHazard && (!ClosestTarget || ClosestHazardDeltaX <= ClosestTargetDeltaX + 35.0f))
	{
		const EFlightLane HazardLane = ClosestHazard->GetCurrentFlightLane();
		if (ClosestHazardDeltaX <= 360.0f)
		{
			if (HazardLane == EFlightLane::High)
			{
				if (!bWantsCrouch)
				{
					ActionCrouchPressed();
				}
			}
			else if (HazardLane == EFlightLane::Low)
			{
				if (bWantsCrouch)
				{
					ActionCrouchReleased();
				}
				if (!bIsInAir && ClosestHazardDeltaX <= 260.0f)
				{
					ActionJumpPressed();
				}
			}
			else // Mid Lane Hazard -> Just Dodge!
			{
				if (ClosestHazardDeltaX <= 155.0f && DodgeCooldownTimer <= 0.0f)
				{
					++AutoDemoDodgeCount;
					ActionDodgePressed();
					return;
				}
				else if (!bWantsCrouch && ClosestHazardDeltaX <= 230.0f)
				{
					ActionCrouchPressed();
				}
			}
		}

		if (ClosestTarget && ClosestTarget->GetCurrentFlightLane() == GetActiveAttackLane())
		{
			TryStrikeTargetInRange(ClosestTarget, ClosestTargetDeltaX);
		}
		return;
	}

	if (!ClosestTarget)
	{
		if (bWantsCrouch)
		{
			ActionCrouchReleased();
		}
		return;
	}

	// 4. 타격 가능 오브젝트(주먹/발/복합장갑/피버) 접근 시: 상·중·하 자세 정렬
	const EFlightLane TargetLane = ClosestTarget->GetCurrentFlightLane();
	if (ClosestTargetDeltaX <= 340.0f)
	{
		if (TargetLane == EFlightLane::High)
		{
			if (bWantsCrouch)
			{
				ActionCrouchReleased();
			}
			if (!bIsInAir && ClosestTargetDeltaX <= 285.0f && ClosestTargetDeltaX >= 95.0f)
			{
				ActionJumpPressed();
			}
		}
		else if (TargetLane == EFlightLane::Low)
		{
			if (!bIsInAir && !bWantsCrouch)
			{
				ActionCrouchPressed();
			}
		}
		else // Mid Lane
		{
			if (bWantsCrouch)
			{
				ActionCrouchReleased();
			}
		}
	}

	// 5. PERFECT 스윗스팟(DeltaX 55 ~ 160 UU) 진입 시 약점 맞춤형 GAS 공격 어빌리티 발동!
	TryStrikeTargetInRange(ClosestTarget, ClosestTargetDeltaX);
}

void APhysicPlayerCharacter::UpdateVerticalPhysics(float DeltaTime)
{
	const float GroundZ = PhysicConstants::GetLaneHeightZ(EFlightLane::Low);

	if (bIsInAir)
	{
		constexpr float JumpGravityZ = -2450.0f;
		VerticalVelocityZ += JumpGravityZ * DeltaTime;
		CurrentHeightZ += VerticalVelocityZ * DeltaTime;

		if (CurrentHeightZ <= GroundZ)
		{
			CurrentHeightZ = GroundZ;
			VerticalVelocityZ = 0.0f;
			bIsInAir = false;
			if (!IsStunned() && !IsDodgingInvincible())
			{
				CurrentStance = bWantsCrouch ? ECharacterStance::Crouching : ECharacterStance::Standing;
				UpdateCharacterFlipbookVisuals();
			}
		}
	}
	else
	{
		CurrentHeightZ = GroundZ;
	}

	// 화면 좌측 가장자리(-530 ~ -420)에 안정적으로 배치하여 우측 전체 폭(약 90%)을 비행 시야로 활용
	const APhysicGameState* GS = GetWorld() ? GetWorld()->GetGameState<APhysicGameState>() : nullptr;
	const float WaveProgress = GS ? (FMath::Fmod(GS->GetElapsedSurvivalTime(), 20.0f) / 20.0f) : 0.0f;
	const float BaseForwardX = FMath::Lerp(-530.0f, -420.0f, WaveProgress);
	const float ActionOffsetX = IsDodgingInvincible() ? -85.0f : (bIsAttacking ? 26.0f : 0.0f);
	const float TargetX = BaseForwardX + ActionOffsetX;
	const float NewX = FMath::FInterpTo(GetActorLocation().X, TargetX, DeltaTime, 16.0f);

	if (UPaperFlipbookComponent* FlipbookComp = GetSprite())
	{
		// 128x128 스프라이트 내 발바닥(Y=124..125)이 지면 상단 라인(World Z = 0)에 정확히 닿도록 중심 오프셋 통일
		constexpr float GroundedSpriteRelZ = 43.0f;
		FlipbookComp->SetRelativeLocation(FVector(0.0f, 0.0f, GroundedSpriteRelZ));
	}

	// 공격 슬래시 이펙트 동적 전방 뻗음 + 페이드아웃 연출 (정지된 스티커 느낌 제거)
	if (AttackSlashSprite && bIsAttacking)
	{
		const float TotalDur = (ActiveAttackType == EAttackType::Kick) ? 0.22f : 0.17f;
		const float AttackProg = FMath::Clamp(1.0f - (AttackAnimTimer / TotalDur), 0.0f, 1.0f);
		const float ThrustEase = 1.0f - FMath::Pow(1.0f - AttackProg, 3.0f);
		const float SlashZ = (CurrentStance == ECharacterStance::Crouching) ? 14.0f : (bIsInAir ? 115.0f : 96.0f);
		const float SlashX = FMath::Lerp(88.0f, 126.0f, ThrustEase);
		const float ScaleX = FMath::Lerp(0.72f, 1.12f, ThrustEase);
		const float ScaleZ = FMath::Lerp(0.84f, 0.98f, ThrustEase);
		const float FadeAlpha = (AttackProg < 0.35f)
			? 0.96f
			: FMath::Clamp(1.0f - ((AttackProg - 0.35f) / 0.65f), 0.0f, 1.0f) * 0.96f;

		AttackSlashSprite->SetRelativeLocation(FVector(SlashX, 5.0f, SlashZ));
		AttackSlashSprite->SetRelativeScale3D(FVector(ScaleX, 1.0f, ScaleZ));
		const FLinearColor BaseTint = (ActiveAttackType == EAttackType::Kick)
			? FLinearColor(0.82f, 0.98f, 1.0f, FadeAlpha)
			: FLinearColor(1.0f, 0.94f, 0.80f, FadeAlpha);
		AttackSlashSprite->SetSpriteColor(BaseTint);
	}

	SetActorLocation(FVector(NewX, 0.0f, CurrentHeightZ));
}

void APhysicPlayerCharacter::UpdateCharacterFlipbookVisuals()
{
	if (UPaperFlipbookComponent* FlipbookComp = GetSprite())
	{
		UPaperFlipbook* TargetFB = UPhysicSpriteFactory::GetCharacterFlipbook(CurrentStance, bIsAttacking, ActiveAttackType);
		if (TargetFB && FlipbookComp->GetFlipbook() != TargetFB)
		{
			FlipbookComp->SetFlipbook(TargetFB);
			FlipbookComp->PlayFromStart();
		}
	}
}

void APhysicPlayerCharacter::SetLooseTagState(const FGameplayTag& Tag, bool bShouldHaveTag)
{
	if (!AbilitySystemComp)
	{
		return;
	}

	const bool bHasTag = AbilitySystemComp->HasMatchingGameplayTag(Tag);
	if (bShouldHaveTag && !bHasTag)
	{
		AbilitySystemComp->AddLooseGameplayTag(Tag);
	}
	else if (!bShouldHaveTag && bHasTag)
	{
		AbilitySystemComp->RemoveLooseGameplayTags(FGameplayTagContainer(Tag), 99);
	}
}

void APhysicPlayerCharacter::SyncGameplayTagsWithState()
{
	if (!AbilitySystemComp)
	{
		return;
	}

	const APhysicGameState* GS = GetWorld() ? GetWorld()->GetGameState<APhysicGameState>() : nullptr;
	const bool bFever = GS && GS->IsFeverActive();

	SetLooseTagState(PhysicGameplayTags::TAG_State_Stance_Standing, CurrentStance == ECharacterStance::Standing);
	SetLooseTagState(PhysicGameplayTags::TAG_State_Stance_Jumping, bIsInAir || CurrentStance == ECharacterStance::Jumping);
	SetLooseTagState(PhysicGameplayTags::TAG_State_Stance_Crouching, CurrentStance == ECharacterStance::Crouching);
	SetLooseTagState(PhysicGameplayTags::TAG_State_Dodging_Invincible, DodgeRemainingTime > 0.0f);
	SetLooseTagState(PhysicGameplayTags::TAG_Cooldown_Movement_Dodge, DodgeCooldownTimer > 0.0f);
	SetLooseTagState(PhysicGameplayTags::TAG_Cooldown_Action_Ultimate, UltimateCooldownTimer > 0.0f);
	SetLooseTagState(PhysicGameplayTags::TAG_State_Debuff_Stunned, StunRemainingTime > 0.0f);
	SetLooseTagState(PhysicGameplayTags::TAG_State_Buff_Fever, bFever);
}

