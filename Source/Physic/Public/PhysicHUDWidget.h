#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PhysicHUDWidget.generated.h"

class UTextBlock;
class UProgressBar;
class UBorder;
class UButton;
class UCheckBox;
class UVerticalBox;
class UWidget;

/**
 * C++ 전용(NativeOnInitialized)으로 전체 위젯 트리를 구축하는 2D 물리 격파 액션 HUD 위젯.
 * 체력(HP), 점수/최고점수, 콤보, 연쇄 격파(Chain), 피버 게이지, 조작 가이드, 게임오버 창 및 ESC 일시정지 메뉴를 표시합니다.
 */
UCLASS()
class PHYSIC_API UPhysicHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual void NativeOnInitialized() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	/** 매 프레임 또는 상태 변경 시 HUD 텍스트와 프로그레스 바를 최신화합니다. */
	UFUNCTION(BlueprintCallable, Category = "Physic|UI")
	void RefreshHUD();

	/** 시작 대기 화면 상태 및 기본 포커스 버튼 반환 */
	UWidget* GetDefaultStartFocusWidget() const;
	bool IsStartScreenVisible() const;

	/** 일시정지 메뉴 열릴 때 포커스를 둘 기본 위젯 반환 */
	UWidget* GetDefaultPauseFocusWidget() const;
	bool IsPauseMenuVisible() const;

	/** 초반 튜토리얼 팝업 표시 상태 및 내용 조회 (자동화 테스트 검증용) */
	bool IsTutorialPopupVisible() const;
	FString GetTutorialPopupText() const;
	bool IsTutorialOptionChecked() const;
	void SetTutorialOptionCheckedForTest(bool bChecked);
	bool IsBGMOptionChecked() const;
	void SetBGMOptionCheckedForTest(bool bChecked);

	/** 체력(하트) 회복 시각 이펙트 상태 조회 및 수동 트리거 */
	void TriggerHealVisualEffect(int32 HealAmount = 1);
	bool IsHealEffectActive() const;

	/** 필살기 사용 가능 배지 표시 여부 조회 (자동화 테스트 검증용) */
	bool IsUltimateReadyBadgeVisible() const;

protected:
	UFUNCTION()
	void HandleStartGameButtonClicked();

	UFUNCTION()
	void HandleRestartButtonClicked();

	UFUNCTION()
	void HandleResumeButtonClicked();

	UFUNCTION()
	void HandleToggleDemoButtonClicked();

	UFUNCTION()
	void HandleTutorialCheckBoxChanged(bool bIsChecked);

	UFUNCTION()
	void HandleBGMCheckBoxChanged(bool bIsChecked);

	UFUNCTION()
	void HandleChallengeCheckBoxChanged(bool bIsChecked);

	UFUNCTION()
	void HandleQuitButtonClicked();

private:
	UTextBlock* CreateStyledText(UVerticalBox* Parent, FName WidgetName, const FText& DefaultText, int32 FontSize, const FLinearColor& Color);
	UButton* CreateMenuButton(UVerticalBox* Parent, FName ButtonName, FName LabelName, const FText& DefaultLabel, const FLinearColor& BgColor, float TopPadding, TObjectPtr<UTextBlock>* OutLabel = nullptr);

	UPROPERTY(Transient)
	TObjectPtr<UBorder> LeftPanelBorder;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> RightPanelBorder;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> BottomBarBorder;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> HPText;

	UPROPERTY(Transient)
	TObjectPtr<UProgressBar> HPBar;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> HPHealBadgeText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> StanceText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> GASTagsText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> WaveAndSpeedText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ScoreText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> HighScoreText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ComboText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ChainRecordText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> PlayTimeText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> FeverLabelText;

	UPROPERTY(Transient)
	TObjectPtr<UProgressBar> FeverBar;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> UltimateReadyBadgeBorder;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> UltimateReadyBadgeText;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> FeedbackBannerBorder;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> FeedbackBannerText;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> TutorialPopupBorder;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> TutorialTitleText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> TutorialKeyText;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> GameOverPanel;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> GameOverSummaryText;

	UPROPERTY(Transient)
	TObjectPtr<UButton> RestartButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> GameOverQuitButton;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> PauseOverlay;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> PauseMenuPanel;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> PauseSummaryText;

	UPROPERTY(Transient)
	TObjectPtr<UButton> ResumeButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> PauseRestartButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> PauseToggleDemoButton;

	UPROPERTY(Transient)
	TObjectPtr<UCheckBox> TutorialOptionCheckBox;

	UPROPERTY(Transient)
	TObjectPtr<UCheckBox> BGMOptionCheckBox;

	UPROPERTY(Transient)
	TObjectPtr<UCheckBox> ChallengeOptionCheckBox;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> PauseToggleDemoLabel;

	UPROPERTY(Transient)
	TObjectPtr<UButton> QuitButton;

	// 시작 대기 타이틀 화면 위젯
	UPROPERTY(Transient)
	TObjectPtr<UBorder> StartOverlay;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> StartMenuPanel;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> StartBestRecordText;

	UPROPERTY(Transient)
	TObjectPtr<UCheckBox> StartChallengeCheckBox;

	UPROPERTY(Transient)
	TObjectPtr<UButton> StartGameButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> StartQuitButton;

	// 하트(HP) 회복 시각 이펙트 추적 상태
	int32 LastObservedHP = -1;
	int32 LastHealedAmount = 0;
	double HealEffectStartTime = -10.0;
};

