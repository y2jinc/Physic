#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "PhysicTypes.h"
#include "PhysicGameState.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnPhysicStateChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnFeverModeChanged, bool, bFeverActive);

/**
 * 2D 물리 격파 런 액션 게임 상태 클래스.
 * 점수, 콤보, 연쇄 격파(Chain Hit), 피버 게이지, 체력(HP), 웨이브 배속 및 실시간 판정 문구를 관리합니다.
 */
UCLASS()
class PHYSIC_API APhysicGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	APhysicGameState();

	void ResetStateForNewGame(bool bStartImmediately = true);
	void TickGameState(float DeltaTime);

	/** 주먹/발 격파 성공 시 점수, 콤보, 피버 게이지 반영 */
	void RegisterSuccessfulHit(int32 BasePoints, EHitJudgement Judgement, EAttackType AttackType, bool bLaunchedKick = false, bool bGrantFever = true);

	/** 발차기로 날아간 물체가 뒤쪽 물체를 연쇄 격파했을 때 호출 */
	void RegisterChainDestruction(int32 ChainIndex, int32 BasePoints);

	/** 아슬아슬한 회피(Just Dodge) 성공 시 보너스 부여 */
	void RegisterJustDodge();

	/** 약점 불일치(Mismatch) 오판정 시 가드 경직 및 콤보 초기화 */
	void RegisterMismatchPenalty(EAttackType UsedAttack, EObjectWeakness TargetWeakness);

	/** 플레이어 피격 처리 (체력 감소 및 게임오버 판정) */
	bool ApplyPlayerDamage(int32 DamageAmount, const FText& HitReason);

	/** 2단 복합 장갑 보스 코어 반사 격파 성공 시 체력(+1 HP) 회복 */
	void RestorePlayerHealth(int32 HealAmount = 1);

	/** 피버 게이지 충전 */
	void AddFeverGauge(float Amount);

	/** 화면 중앙 팝업 피드백 텍스트 설정 */
	void ShowFeedbackBanner(const FText& Message, const FLinearColor& Color, float Duration = 1.1f);

	/** 영구 커리어 세이브 데이터 로드 및 저장 */
	void LoadCareerSaveData();
	void SaveCareerData();

	// Blueprint / UI Getters
	UFUNCTION(BlueprintPure, Category = "Physic|State")
	int32 GetCurrentScore() const { return CurrentScore; }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	int32 GetHighScore() const { return HighScore; }

	/** 점수를 1K / 2.5M / 1.2B 형태로 한눈에 들어오게 축약 포맷팅합니다. */
	UFUNCTION(BlueprintPure, Category = "Physic|State")
	static FString FormatCompactScore(int32 Score);

	/** 플레이 경과 시간(초)을 MM:SS (1시간 이상 H:MM:SS) 형태로 포맷팅합니다. */
	UFUNCTION(BlueprintPure, Category = "Physic|State")
	static FString FormatPlayTime(float Seconds);

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	int32 GetCurrentCombo() const { return CurrentCombo; }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	int32 GetMaxCombo() const { return MaxCombo; }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	int32 GetTotalChainHits() const { return TotalChainHits; }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	int32 GetMaxChainRecord() const { return MaxChainRecord; }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	int32 GetTotalObjectsSmashed() const { return TotalObjectsSmashed; }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	int32 GetPlayerHP() const { return PlayerHP; }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	int32 GetMaxPlayerHP() const { return MaxPlayerHP; }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	float GetFeverPercent() const { return FMath::Clamp(FeverGauge / 100.0f, 0.0f, 1.0f); }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	bool IsFeverActive() const { return bIsFeverActive; }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	bool IsCounterCritReady() const { return bCounterCritReady; }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	float GetFeverRemainingTime() const { return FeverRemainingTime; }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	float GetScrollSpeedMultiplier() const { return ScrollSpeedMultiplier; }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	int32 GetStageWaveNumber() const { return StageWaveNumber; }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	bool IsBossWave() const { return (StageWaveNumber >= 3) && (StageWaveNumber % 3 == 0); }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	int32 GetUnlockedPerkLevel() const { return FMath::Max(0, StageWaveNumber - 1); }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	float GetStrikeReachMultiplier() const { return StrikeReachBonusMultiplier; }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	float GetFeverGainMultiplier() const { return FeverGainBonusMultiplier; }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	float GetChainScoreMultiplier() const { return ChainScoreBonusMultiplier; }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	FString GetActivePerkSummary() const;

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	float GetElapsedSurvivalTime() const { return ElapsedSurvivalTime; }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	bool IsGameOver() const { return bIsGameOver; }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	bool IsWaitingToStart() const { return bIsWaitingToStart; }

	UFUNCTION(BlueprintCallable, Category = "Physic|State")
	void SetWaitingToStart(bool bWaiting);

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	FString GetRankGrade() const;

	UFUNCTION(BlueprintPure, Category = "Physic|Options")
	bool IsChallengeMode() const { return bChallengeMode; }

	UFUNCTION(BlueprintCallable, Category = "Physic|Options")
	void SetChallengeMode(bool bEnabled);

	UFUNCTION(BlueprintPure, Category = "Physic|Options")
	bool IsTutorialPopupsEnabled() const { return bTutorialPopupsEnabled; }

	UFUNCTION(BlueprintCallable, Category = "Physic|Options")
	void SetTutorialPopupsEnabled(bool bEnabled);

	UFUNCTION(BlueprintPure, Category = "Physic|Options")
	bool IsBGMEnabled() const { return bBGMEnabled; }

	UFUNCTION(BlueprintCallable, Category = "Physic|Options")
	void SetBGMEnabled(bool bEnabled);

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	FText GetFeedbackText() const { return FeedbackDisplayTimer > 0.0f ? LastFeedbackText : FText::GetEmpty(); }

	UFUNCTION(BlueprintPure, Category = "Physic|State")
	FLinearColor GetFeedbackColor() const { return LastFeedbackColor; }

	UPROPERTY(BlueprintAssignable, Category = "Physic|Events")
	FOnPhysicStateChanged OnStateChanged;

	UPROPERTY(BlueprintAssignable, Category = "Physic|Events")
	FOnFeverModeChanged OnFeverModeChanged;

private:
	int32 CurrentScore = 0;
	int32 HighScore = 0;
	int32 CurrentCombo = 0;
	int32 MaxCombo = 0;
	int32 TotalChainHits = 0;
	int32 MaxChainRecord = 0;
	int32 TotalObjectsSmashed = 0;
	bool bCareerDataLoaded = false;
	bool bCareerSaveDirty = false;

	int32 PlayerHP = 6;
	int32 MaxPlayerHP = 6;

	float FeverGauge = 0.0f;
	bool bIsFeverActive = false;
	float FeverRemainingTime = 0.0f;
	float FeverTotalDuration = 6.5f;
	float FeverRefillCooldownTimer = 0.0f;

	// 저스트 회피 성공 시 다음 1타 점수 2배 반격 크리티컬 버프
	bool bCounterCritReady = false;
	float CounterCritTimer = 0.0f;

	float ScrollSpeedMultiplier = 1.0f;
	int32 StageWaveNumber = 1;
	int32 LastAnnouncedWave = 1;
	float ElapsedSurvivalTime = 0.0f;
	bool bIsWaitingToStart = true;
	bool bIsGameOver = false;
	bool bTutorialPopupsEnabled = true;
	bool bBGMEnabled = true;
	bool bChallengeMode = false;

	// 웨이브 돌파 시 누적 각성되는 GAS 패시브 특성(Perk) 배율
	float StrikeReachBonusMultiplier = 1.0f;
	float FeverGainBonusMultiplier = 1.0f;
	float ChainScoreBonusMultiplier = 1.0f;

	void HandleWaveAdvanced(int32 NewWave);

	FText LastFeedbackText;
	FLinearColor LastFeedbackColor = FLinearColor::White;
	float FeedbackDisplayTimer = 0.0f;
};

