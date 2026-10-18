#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PhysicHUDWidget.generated.h"

class UTextBlock;
class UProgressBar;
class UBorder;
class UButton;
class UVerticalBox;

/**
 * C++ 전용(NativeOnInitialized)으로 전체 위젯 트리를 구축하는 2D 물리 격파 액션 HUD 위젯.
 * 체력(HP), 점수/최고점수, 콤보, 연쇄 격파(Chain), 피버 게이지, 조작 가이드 및 게임오버 창을 표시합니다.
 */
UCLASS()
class PHYSIC_API UPhysicHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual void NativeOnInitialized() override;

	/** 매 프레임 또는 상태 변경 시 HUD 텍스트와 프로그레스 바를 최신화합니다. */
	UFUNCTION(BlueprintCallable, Category = "Physic|UI")
	void RefreshHUD();

protected:
	UFUNCTION()
	void HandleRestartButtonClicked();

private:
	UTextBlock* CreateStyledText(UVerticalBox* Parent, FName WidgetName, const FText& DefaultText, int32 FontSize, const FLinearColor& Color);

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> HPText;

	UPROPERTY(Transient)
	TObjectPtr<UProgressBar> HPBar;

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
	TObjectPtr<UTextBlock> FeverLabelText;

	UPROPERTY(Transient)
	TObjectPtr<UProgressBar> FeverBar;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> FeedbackBannerBorder;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> FeedbackBannerText;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> GameOverPanel;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> GameOverSummaryText;

	UPROPERTY(Transient)
	TObjectPtr<UButton> RestartButton;
};

