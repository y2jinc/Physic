#include "PhysicGameState.h"
#include "PhysicPlayerCharacter.h"
#include "PhysicAbilitySystemComponent.h"
#include "PhysicAttributeSet.h"
#include "PhysicAudioSynth.h"
#include "PhysicGameplayTags.h"
#include "PhysicSaveGame.h"
#include "Kismet/GameplayStatics.h"

APhysicGameState::APhysicGameState()
{
	if (!HasAnyFlags(RF_ClassDefaultObject))
	{
		ResetStateForNewGame();
	}
}

void APhysicGameState::LoadCareerSaveData()
{
	if (bCareerDataLoaded || HasAnyFlags(RF_ClassDefaultObject) || !GetWorld())
	{
		return;
	}
	bCareerDataLoaded = true;

	if (UGameplayStatics::DoesSaveGameExist(UPhysicSaveGame::SaveSlotName, UPhysicSaveGame::SaveUserIndex))
	{
		if (UPhysicSaveGame* Loaded = Cast<UPhysicSaveGame>(UGameplayStatics::LoadGameFromSlot(UPhysicSaveGame::SaveSlotName, UPhysicSaveGame::SaveUserIndex)))
		{
			HighScore = FMath::Max(HighScore, Loaded->BestScore);
			MaxCombo = FMath::Max(MaxCombo, Loaded->BestCombo);
			MaxChainRecord = FMath::Max(MaxChainRecord, Loaded->BestBowlingChain);
			TotalObjectsSmashed = FMath::Max(TotalObjectsSmashed, Loaded->TotalObjectsSmashed);
			bTutorialPopupsEnabled = Loaded->bTutorialPopupsEnabled;
			bBGMEnabled = Loaded->bBGMEnabled;
		}
	}
}

void APhysicGameState::SaveCareerData()
{
	UPhysicSaveGame* SaveInst = Cast<UPhysicSaveGame>(UGameplayStatics::CreateSaveGameObject(UPhysicSaveGame::StaticClass()));
	if (!SaveInst)
	{
		return;
	}

	SaveInst->BestScore = HighScore;
	SaveInst->BestCombo = MaxCombo;
	SaveInst->BestBowlingChain = MaxChainRecord;
	SaveInst->TotalObjectsSmashed = TotalObjectsSmashed;
	SaveInst->bTutorialPopupsEnabled = bTutorialPopupsEnabled;
	SaveInst->bBGMEnabled = bBGMEnabled;

	UGameplayStatics::SaveGameToSlot(SaveInst, UPhysicSaveGame::SaveSlotName, UPhysicSaveGame::SaveUserIndex);
	bCareerSaveDirty = false;
}

void APhysicGameState::SetTutorialPopupsEnabled(bool bEnabled)
{
	if (bTutorialPopupsEnabled != bEnabled)
	{
		bTutorialPopupsEnabled = bEnabled;
		SaveCareerData();
		OnStateChanged.Broadcast();
	}
}

void APhysicGameState::SetBGMEnabled(bool bEnabled)
{
	if (bBGMEnabled != bEnabled)
	{
		bBGMEnabled = bEnabled;
		SaveCareerData();
		OnStateChanged.Broadcast();
	}
}

void APhysicGameState::SetChallengeMode(bool bEnabled)
{
	if (bChallengeMode != bEnabled)
	{
		bChallengeMode = bEnabled;
		ShowFeedbackBanner(
			FText::FromString(bEnabled
				? TEXT("🔥 챌린지 모드 ON! (랜덤 고속 변칙 패턴 + 점수 1.5배)")
				: TEXT("🥋 기본 모드 ON! (고정 패턴 숙달 & 기록 경신)")),
			bEnabled ? FLinearColor(1.0f, 0.48f, 0.18f, 1.0f) : FLinearColor(0.35f, 0.90f, 1.0f, 1.0f),
			2.0f);
		OnStateChanged.Broadcast();
	}
}

FString APhysicGameState::GetRankGrade() const
{
	if (CurrentScore >= 280000) return TEXT("SS");
	if (CurrentScore >= 160000) return TEXT("S+");
	if (CurrentScore >= 85000)  return TEXT("S");
	if (CurrentScore >= 40000)  return TEXT("A");
	if (CurrentScore >= 15000)  return TEXT("B");
	return TEXT("C");
}

void APhysicGameState::SetWaitingToStart(bool bWaiting)
{
	if (bIsWaitingToStart != bWaiting)
	{
		bIsWaitingToStart = bWaiting;
		OnStateChanged.Broadcast();
	}
}

void APhysicGameState::ResetStateForNewGame(bool bStartImmediately)
{
	LoadCareerSaveData();

	CurrentScore = 0;
	CurrentCombo = 0;
	TotalChainHits = 0;
	PlayerHP = MaxPlayerHP;
	FeverGauge = 0.0f;
	bIsFeverActive = false;
	FeverRemainingTime = 0.0f;
	FeverRefillCooldownTimer = 0.0f;
	bCounterCritReady = false;
	CounterCritTimer = 0.0f;
	ScrollSpeedMultiplier = 1.0f;
	StageWaveNumber = 1;
	LastAnnouncedWave = 1;
	ElapsedSurvivalTime = 0.0f;
	bIsWaitingToStart = !bStartImmediately;
	bIsGameOver = false;
	StrikeReachBonusMultiplier = 1.0f;
	FeverGainBonusMultiplier = 1.0f;
	ChainScoreBonusMultiplier = 1.0f;

	if (GetWorld() && !HasAnyFlags(RF_ClassDefaultObject))
	{
		if (APhysicPlayerCharacter* PlayerChar = Cast<APhysicPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)))
		{
			if (UPhysicAttributeSet* AttrSet = PlayerChar->GetPhysicAttributeSet())
			{
				AttrSet->ResetAttributes(static_cast<float>(MaxPlayerHP), 100.0f);
			}
		}
	}

	if (bStartImmediately)
	{
		ShowFeedbackBanner(
			FText::FromString(TEXT("🥊 붉은 물건은 주먹[J] 격파!  🦵 푸른 물건은 발차기[K] 반사!  ⚡ [Q/L] 필살기!")),
			FLinearColor(1.0f, 0.92f, 0.35f, 1.0f),
			3.2f);
	}
	else
	{
		FeedbackDisplayTimer = 0.0f;
		LastFeedbackText = FText::GetEmpty();
	}

	OnStateChanged.Broadcast();
}

void APhysicGameState::TickGameState(float DeltaTime)
{
	if (bIsGameOver || bIsWaitingToStart)
	{
		return;
	}

	ElapsedSurvivalTime += DeltaTime;
	const int32 ComputedWave = 1 + FMath::FloorToInt(ElapsedSurvivalTime / 20.0f);
	if (ComputedWave > StageWaveNumber)
	{
		StageWaveNumber = ComputedWave;
		HandleWaveAdvanced(StageWaveNumber);
	}
	// 초반(Wave 1)은 편안하게 시작해 후반부로 갈수록 뚜렷하게 빨라지는 점진적 상승 곡선 (최대 2.05배)
	ScrollSpeedMultiplier = FMath::Clamp(1.0f + (ElapsedSurvivalTime * 0.0095f), 1.0f, 2.05f);

	if (FeedbackDisplayTimer > 0.0f)
	{
		FeedbackDisplayTimer = FMath::Max(0.0f, FeedbackDisplayTimer - DeltaTime);
	}

	if (FeverRefillCooldownTimer > 0.0f)
	{
		FeverRefillCooldownTimer = FMath::Max(0.0f, FeverRefillCooldownTimer - DeltaTime);
	}

	if (bCounterCritReady)
	{
		CounterCritTimer -= DeltaTime;
		if (CounterCritTimer <= 0.0f)
		{
			bCounterCritReady = false;
			CounterCritTimer = 0.0f;
		}
	}

	if (bIsFeverActive)
	{
		FeverRemainingTime -= DeltaTime;
		FeverGauge = FMath::Clamp((FeverRemainingTime / FeverTotalDuration) * 100.0f, 0.0f, 100.0f);
		if (APhysicPlayerCharacter* PlayerChar = Cast<APhysicPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)))
		{
			if (UPhysicAttributeSet* AttrSet = PlayerChar->GetPhysicAttributeSet())
			{
				AttrSet->SetFeverGauge(FeverGauge);
			}
		}

		if (FeverRemainingTime <= 0.0f)
		{
			bIsFeverActive = false;
			FeverRemainingTime = 0.0f;
			FeverGauge = 0.0f;
			// 피버 종료 직후 4.5초간은 과도한 연속 피버 순환을 막기 위해 충전 속도 완만화
			FeverRefillCooldownTimer = 4.5f;
			ShowFeedbackBanner(FText::FromString(TEXT("FEVER TIME 종료!")), FLinearColor(0.85f, 0.85f, 0.95f, 1.0f), 1.0f);
			OnFeverModeChanged.Broadcast(false);
		}
	}
}

void APhysicGameState::RegisterSuccessfulHit(int32 BasePoints, EHitJudgement Judgement, EAttackType AttackType, bool bLaunchedKick, bool bGrantFever)
{
	if (bIsGameOver)
	{
		return;
	}

	TotalObjectsSmashed++;
	CurrentCombo++;
	const bool bNewComboRecord = (CurrentCombo > MaxCombo);
	MaxCombo = FMath::Max(MaxCombo, CurrentCombo);

	float JudgementMult = 1.0f;
	FString JudgeLabel = TEXT("GOOD");
	FLinearColor BannerColor(0.55f, 0.95f, 0.55f, 1.0f);

	if (Judgement == EHitJudgement::Perfect)
	{
		JudgementMult = 1.5f;
		JudgeLabel = TEXT("PERFECT!");
		BannerColor = FLinearColor(1.0f, 0.88f, 0.18f, 1.0f);
	}
	else if (Judgement == EHitJudgement::Great)
	{
		JudgementMult = 1.25f;
		JudgeLabel = TEXT("GREAT!");
		BannerColor = FLinearColor(0.25f, 0.85f, 1.0f, 1.0f);
	}

	const float ComboMult = 1.0f + FMath::Min(CurrentCombo * 0.05f, 2.0f);
	const float FeverMult = bIsFeverActive ? 2.0f : 1.0f;
	const float ModeMult = bChallengeMode ? 1.5f : 1.0f;
	const bool bConsumedCounterCrit = bCounterCritReady;
	if (bConsumedCounterCrit)
	{
		bCounterCritReady = false;
		CounterCritTimer = 0.0f;
	}
	const float CounterMult = bConsumedCounterCrit ? 2.0f : 1.0f;
	const int32 FinalPoints = FMath::RoundToInt(BasePoints * JudgementMult * ComboMult * FeverMult * ModeMult * CounterMult);

	CurrentScore += FinalPoints;
	const bool bNewHighScore = (CurrentScore > HighScore);
	HighScore = FMath::Max(HighScore, CurrentScore);

	if (bNewHighScore || bNewComboRecord)
	{
		// 플레이 중 매 타격마다 동기 디스크(Wasm OPFS) 저장으로 프레임이 멈칫하지 않도록 지연 저장 플래그만 설정
		bCareerSaveDirty = true;
	}

	if (bGrantFever)
	{
		AddFeverGauge((Judgement == EHitJudgement::Perfect) ? 7.5f : 5.0f);
	}

	const FString ActionName = bLaunchedKick
		? TEXT("🦵 발차기 반사 사출!")
		: ((AttackType == EAttackType::Punch) ? TEXT("🥊 주먹 파편 격파!") : TEXT("🦵 발차기 격파!"));

	if (bConsumedCounterCrit)
	{
		ShowFeedbackBanner(
			FText::FromString(FString::Printf(TEXT("⚡ COUNTER CRIT 2x!! %s %s (+%s)"), *JudgeLabel, *ActionName, *FormatCompactScore(FinalPoints))),
			FLinearColor(0.32f, 1.0f, 0.78f, 1.0f),
			1.2f);
	}
	else
	{
		ShowFeedbackBanner(
			FText::FromString(FString::Printf(TEXT("%s %s (+%s)"), *JudgeLabel, *ActionName, *FormatCompactScore(FinalPoints))),
			BannerColor,
			0.9f);
	}

	OnStateChanged.Broadcast();
}

void APhysicGameState::RegisterChainDestruction(int32 ChainIndex, int32 BasePoints)
{
	if (bIsGameOver)
	{
		return;
	}

	TotalObjectsSmashed++;
	TotalChainHits++;
	const bool bNewChainRecord = (ChainIndex > MaxChainRecord);
	MaxChainRecord = FMath::Max(MaxChainRecord, ChainIndex);
	CurrentCombo++;
	MaxCombo = FMath::Max(MaxCombo, CurrentCombo);

	const float ModeMult = bChallengeMode ? 1.5f : 1.0f;
	const int32 ChainBonus = FMath::RoundToInt(BasePoints * FMath::Clamp(ChainIndex, 1, 10) * (bIsFeverActive ? 3.0f : 2.0f) * ChainScoreBonusMultiplier * ModeMult);
	CurrentScore += ChainBonus;
	HighScore = FMath::Max(HighScore, CurrentScore);

	if (bNewChainRecord || CurrentScore == HighScore)
	{
		bCareerSaveDirty = true;
	}

	// 후반 무한 피버 방지를 위해 연쇄 단계별 피버 충전량 점감 적용 (5.2 -> 4.35 -> 3.5 -> 2.65 -> 1.8)
	const float ChainFeverGain = FMath::Max(1.8f, 5.2f - static_cast<float>(FMath::Max(0, ChainIndex - 1)) * 0.85f);
	AddFeverGauge(ChainFeverGain);

	ShowFeedbackBanner(
		FText::FromString(FString::Printf(TEXT("🔥 %d CHAIN 연쇄 폭파!! (+%s)"), ChainIndex, *FormatCompactScore(ChainBonus))),
		FLinearColor(0.18f, 0.92f, 1.0f, 1.0f),
		1.25f);

	OnStateChanged.Broadcast();
}

void APhysicGameState::RegisterJustDodge()
{
	if (bIsGameOver)
	{
		return;
	}

	CurrentCombo++;
	MaxCombo = FMath::Max(MaxCombo, CurrentCombo);
	const float ModeMult = bChallengeMode ? 1.5f : 1.0f;
	const int32 DodgeBonus = FMath::RoundToInt(400.0f * ModeMult);
	CurrentScore += DodgeBonus;
	HighScore = FMath::Max(HighScore, CurrentScore);

	// 저스트 회피 리워드: 다음 1타 반격 시 점수 2배 크리티컬 버프(4.5초) 활성화!
	bCounterCritReady = true;
	CounterCritTimer = 4.5f;

	AddFeverGauge(11.0f);

	ShowFeedbackBanner(
		FText::FromString(FString::Printf(TEXT("⚡ JUST DODGE! 다음 타격 반격 크리티컬 2배!! (+%d)"), DodgeBonus)),
		FLinearColor(0.35f, 1.0f, 0.85f, 1.0f),
		1.25f);

	OnStateChanged.Broadcast();
}

void APhysicGameState::RegisterMismatchPenalty(EAttackType UsedAttack, EObjectWeakness TargetWeakness)
{
	if (bIsGameOver)
	{
		return;
	}

	CurrentCombo = 0;

	if (TargetWeakness == EObjectWeakness::KickOnly && UsedAttack == EAttackType::Punch)
	{
		ShowFeedbackBanner(
			FText::FromString(TEXT("💥 가드 튕김 경직! (푸른 철제 물건은 발차기[K]로 차야 합니다!)")),
			FLinearColor(1.0f, 0.42f, 0.15f, 1.0f),
			1.4f);
	}
	else if (TargetWeakness == EObjectWeakness::PunchOnly && UsedAttack == EAttackType::Kick)
	{
		ShowFeedbackBanner(
			FText::FromString(TEXT("💥 약점 불일치 경직! (붉은 상자는 주먹[J]으로 깨야 합니다!)")),
			FLinearColor(1.0f, 0.42f, 0.15f, 1.0f),
			1.4f);
	}
	else if (TargetWeakness == EObjectWeakness::BossArmored && UsedAttack == EAttackType::Kick)
	{
		ShowFeedbackBanner(
			FText::FromString(TEXT("🛡️ 복합 장갑 튕김! 먼저 주먹[J]으로 장갑을 깬 뒤 발차기[K]를 날리세요!")),
			FLinearColor(1.0f, 0.42f, 0.15f, 1.0f),
			1.5f);
	}

	OnStateChanged.Broadcast();
}

bool APhysicGameState::ApplyPlayerDamage(int32 DamageAmount, const FText& HitReason)
{
	if (bIsGameOver)
	{
		return true;
	}

	const int32 ClampedDmg = FMath::Max(1, DamageAmount);
	if (APhysicPlayerCharacter* PlayerChar = Cast<APhysicPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)))
	{
		if (UPhysicAbilitySystemComponent* ASC = PlayerChar->GetPhysicAbilitySystemComponent())
		{
			ASC->ApplyHealthDeltaViaEffect(-static_cast<float>(ClampedDmg));
		}
		if (const UPhysicAttributeSet* AttrSet = PlayerChar->GetPhysicAttributeSet())
		{
			PlayerHP = FMath::RoundToInt(AttrSet->GetHealth());
		}
		else
		{
			PlayerHP = FMath::Max(0, PlayerHP - ClampedDmg);
		}
	}
	else
	{
		PlayerHP = FMath::Max(0, PlayerHP - ClampedDmg);
	}

	CurrentCombo = 0;

	if (PlayerHP <= 0)
	{
		bIsGameOver = true;
		SaveCareerData();
		ShowFeedbackBanner(
			FText::FromString(TEXT("💀 GAME OVER! [R] 또는 [Enter] 키로 즉시 재도전")),
			FLinearColor(1.0f, 0.18f, 0.22f, 1.0f),
			10.0f);
	}
	else
	{
		ShowFeedbackBanner(
			FText::FromString(FString::Printf(TEXT("💔 피격! %s (남은 체력: %d / %d)"), *HitReason.ToString(), PlayerHP, MaxPlayerHP)),
			FLinearColor(1.0f, 0.22f, 0.28f, 1.0f),
			1.35f);
	}

	OnStateChanged.Broadcast();
	return bIsGameOver;
}

void APhysicGameState::RestorePlayerHealth(int32 HealAmount)
{
	if (bIsGameOver || PlayerHP >= MaxPlayerHP)
	{
		return;
	}

	const int32 ClampedHeal = FMath::Max(1, HealAmount);
	if (APhysicPlayerCharacter* PlayerChar = Cast<APhysicPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)))
	{
		if (UPhysicAbilitySystemComponent* ASC = PlayerChar->GetPhysicAbilitySystemComponent())
		{
			ASC->ApplyHealthDeltaViaEffect(static_cast<float>(ClampedHeal));
		}
		if (const UPhysicAttributeSet* AttrSet = PlayerChar->GetPhysicAttributeSet())
		{
			PlayerHP = FMath::RoundToInt(AttrSet->GetHealth());
		}
		else
		{
			PlayerHP = FMath::Min(MaxPlayerHP, PlayerHP + ClampedHeal);
		}
	}
	else
	{
		PlayerHP = FMath::Min(MaxPlayerHP, PlayerHP + ClampedHeal);
	}

	UPhysicAudioSynth::PlaySynthSound(this, EPhysicSoundType::FeverStart, 1.35f);
	ShowFeedbackBanner(
		FText::FromString(FString::Printf(TEXT("💖 보스 코어 2단 격파 보너스! 체력 +1 회복 (%d / %d)"), PlayerHP, MaxPlayerHP)),
		FLinearColor(0.35f, 1.0f, 0.55f, 1.0f),
		1.5f);

	OnStateChanged.Broadcast();
}

void APhysicGameState::AddFeverGauge(float Amount)
{
	if (bIsGameOver || (bIsFeverActive && Amount > 0.0f))
	{
		return;
	}

	const float PostFeverDamp = (Amount > 0.0f && FeverRefillCooldownTimer > 0.0f) ? 0.35f : 1.0f;
	const float ScaledAmount = (Amount > 0.0f) ? (Amount * FeverGainBonusMultiplier * PostFeverDamp) : Amount;

	if (APhysicPlayerCharacter* PlayerChar = Cast<APhysicPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)))
	{
		if (UPhysicAbilitySystemComponent* ASC = PlayerChar->GetPhysicAbilitySystemComponent())
		{
			ASC->ApplyFeverDeltaViaEffect(ScaledAmount);
		}
		if (const UPhysicAttributeSet* AttrSet = PlayerChar->GetPhysicAttributeSet())
		{
			FeverGauge = AttrSet->GetFeverGauge();
		}
		else
		{
			FeverGauge = FMath::Clamp(FeverGauge + ScaledAmount, 0.0f, 100.0f);
		}
	}
	else
	{
		FeverGauge = FMath::Clamp(FeverGauge + ScaledAmount, 0.0f, 100.0f);
	}

	if (!bIsFeverActive && FeverGauge >= 100.0f)
	{
		bIsFeverActive = true;
		FeverRemainingTime = FeverTotalDuration;
		UPhysicAudioSynth::PlaySynthSound(this, EPhysicSoundType::FeverStart);
		ShowFeedbackBanner(
			FText::FromString(TEXT("🌟 FEVER TIME 발동!! 모든 물건 만능 격파 & 점수 2배! 🌟")),
			FLinearColor(1.0f, 0.88f, 0.12f, 1.0f),
			2.0f);
		OnFeverModeChanged.Broadcast(true);
	}
	OnStateChanged.Broadcast();
}

void APhysicGameState::ShowFeedbackBanner(const FText& Message, const FLinearColor& Color, float Duration)
{
	LastFeedbackText = Message;
	LastFeedbackColor = Color;
	FeedbackDisplayTimer = Duration;
}

void APhysicGameState::HandleWaveAdvanced(int32 NewWave)
{
	if (NewWave <= LastAnnouncedWave)
	{
		return;
	}
	LastAnnouncedWave = NewWave;

	UPhysicAudioSynth::PlaySynthSound(this, EPhysicSoundType::FeverStart);

	APhysicPlayerCharacter* PlayerChar = Cast<APhysicPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	const int32 PerkIndex = (NewWave - 2) % 3;
	FString CueLabel = FString::Printf(TEXT("WAVE %d PERK UP!"), NewWave);

	if (PerkIndex == 0)
	{
		// 달인의 안목: 타격 사거리 및 PERFECT 판정 범위 +12% 확장
		StrikeReachBonusMultiplier = FMath::Min(1.48f, StrikeReachBonusMultiplier + 0.12f);
		ShowFeedbackBanner(
			FText::FromString(FString::Printf(TEXT("⚡ WAVE %d 돌파! [특성 각성: 달인의 안목] 타격 사거리 & PERFECT 판정 +12%% 확장!"), NewWave)),
			FLinearColor(0.35f, 0.95f, 1.0f, 1.0f),
			2.4f);
		CueLabel = TEXT("PERK: MASTER'S EYE!");
	}
	else if (PerkIndex == 1)
	{
		// 보스 웨이브 돌입 + 기공 공명: 피버 게이지 충전량 +8% 증가 (후반 무한 피버 방지를 위해 상한 1.24배)
		FeverGainBonusMultiplier = FMath::Min(1.24f, FeverGainBonusMultiplier + 0.08f);
		ShowFeedbackBanner(
			FText::FromString(FString::Printf(TEXT("🚨 BOSS WAVE %d 돌입! [특성 각성: 기공 공명] 피버 충전 +8%% & 중장갑 보스 집중 공세!"), NewWave)),
			FLinearColor(1.0f, 0.45f, 0.18f, 1.0f),
			2.8f);
		CueLabel = TEXT("BOSS WAVE! KI RESONANCE!");
	}
	else
	{
		// 금강불괴: 볼링 연쇄 점수 배율 +25% 강화 & 체력 +1 회복
		ChainScoreBonusMultiplier = FMath::Min(2.0f, ChainScoreBonusMultiplier + 0.25f);
		RestorePlayerHealth(1);
		ShowFeedbackBanner(
			FText::FromString(FString::Printf(TEXT("🛡️ WAVE %d 돌파! [특성 각성: 금강불괴] 볼링 연쇄 점수 +25%% 강화 & 체력 +1 회복!"), NewWave)),
			FLinearColor(0.45f, 1.0f, 0.55f, 1.0f),
			2.5f);
		CueLabel = TEXT("PERK: IRON BODY +1 HP!");
	}

	if (PlayerChar && PlayerChar->GetPhysicAbilitySystemComponent())
	{
		PlayerChar->GetPhysicAbilitySystemComponent()->TriggerPhysicGameplayCue(
			PhysicGameplayTags::TAG_GameplayCue_Physic_ShockwaveUlt,
			PlayerChar->GetActorLocation() + FVector(40.0f, 0.0f, 95.0f),
			IsBossWave() ? FLinearColor(1.0f, 0.35f, 0.15f, 1.0f) : FLinearColor(0.25f, 0.95f, 1.0f, 1.0f),
			CueLabel,
			4.2f);
	}

	if (bCareerSaveDirty)
	{
		SaveCareerData();
	}

	OnStateChanged.Broadcast();
}

FString APhysicGameState::GetActivePerkSummary() const
{
	const int32 PerkLv = GetUnlockedPerkLevel();
	if (PerkLv <= 0)
	{
		return TEXT("PERK Lv.0 (Wave 2 돌파 시 특성 각성)");
	}
	return FString::Printf(
		TEXT("PERK Lv.%d [사거리 +%d%% | 피버 +%d%% | 연쇄 +%d%%]"),
		PerkLv,
		FMath::RoundToInt((StrikeReachBonusMultiplier - 1.0f) * 100.0f),
		FMath::RoundToInt((FeverGainBonusMultiplier - 1.0f) * 100.0f),
		FMath::RoundToInt((ChainScoreBonusMultiplier - 1.0f) * 100.0f));
}

FString APhysicGameState::FormatCompactScore(int32 Score)
{
	const int64 AbsScore = FMath::Abs(static_cast<int64>(Score));
	const FString Sign = (Score < 0) ? TEXT("-") : TEXT("");

	if (AbsScore < 1000)
	{
		return FString::Printf(TEXT("%s%lld"), *Sign, AbsScore);
	}

	auto TrimTrailingZeros = [](FString NumStr) -> FString
	{
		if (NumStr.Contains(TEXT(".")))
		{
			while (NumStr.EndsWith(TEXT("0")))
			{
				NumStr.LeftChopInline(1, EAllowShrinking::No);
			}
			if (NumStr.EndsWith(TEXT(".")))
			{
				NumStr.LeftChopInline(1, EAllowShrinking::No);
			}
		}
		return NumStr;
	};

	const double Value = static_cast<double>(AbsScore);
	if (Value >= 999950000.0)
	{
		const FString Formatted = TrimTrailingZeros(FString::Printf(TEXT("%.2f"), Value / 1000000000.0));
		return FString::Printf(TEXT("%s%sB"), *Sign, *Formatted);
	}
	if (Value >= 999950.0)
	{
		const double Millions = Value / 1000000.0;
		const FString Raw = (Millions < 10.0)
			? FString::Printf(TEXT("%.2f"), Millions)
			: FString::Printf(TEXT("%.1f"), Millions);
		return FString::Printf(TEXT("%s%sM"), *Sign, *TrimTrailingZeros(Raw));
	}

	const double Thousands = Value / 1000.0;
	const FString Raw = FString::Printf(TEXT("%.1f"), Thousands);
	return FString::Printf(TEXT("%s%sK"), *Sign, *TrimTrailingZeros(Raw));
}

FString APhysicGameState::FormatPlayTime(float Seconds)
{
	const int32 TotalSeconds = FMath::Max(0, FMath::FloorToInt(Seconds));
	const int32 Hours = TotalSeconds / 3600;
	const int32 Minutes = (TotalSeconds % 3600) / 60;
	const int32 RemSeconds = TotalSeconds % 60;

	if (Hours > 0)
	{
		return FString::Printf(TEXT("%d:%02d:%02d"), Hours, Minutes, RemSeconds);
	}
	return FString::Printf(TEXT("%02d:%02d"), Minutes, RemSeconds);
}
