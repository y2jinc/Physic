#include "PhysicHUDWidget.h"
#include "PhysicGameState.h"
#include "PhysicPlayerCharacter.h"
#include "PhysicAbilitySystemComponent.h"
#include "PhysicPlayerController.h"
#include "FlyingObjectBase.h"
#include "EngineUtils.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/ProgressBar.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Engine/World.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"

void UPhysicHUDWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (!WidgetTree)
	{
		return;
	}

	UCanvasPanel* RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
	WidgetTree->RootWidget = RootCanvas;

	// =========================================================================
	// 1. 좌측 상단: 체력(HP), 현재 스탠스/고도, GAS 태그, 웨이브 속도 정보 패널
	// =========================================================================
	UBorder* LeftPanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("LeftPanelBorder"));
	LeftPanelBorder->SetBrushColor(FLinearColor(0.03f, 0.05f, 0.11f, 0.82f));
	LeftPanelBorder->SetPadding(FMargin(16.0f, 12.0f));
	if (UCanvasPanelSlot* LeftSlot = RootCanvas->AddChildToCanvas(LeftPanelBorder))
	{
		LeftSlot->SetAnchors(FAnchors(0.0f, 0.0f));
		LeftSlot->SetAlignment(FVector2D(0.0f, 0.0f));
		LeftSlot->SetPosition(FVector2D(28.0f, 24.0f));
		LeftSlot->SetSize(FVector2D(430.0f, 180.0f));
	}

	UVerticalBox* LeftVBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("LeftVBox"));
	LeftPanelBorder->SetContent(LeftVBox);

	HPText = CreateStyledText(LeftVBox, TEXT("HPText"), FText::FromString(TEXT("HP: ♥ ♥ ♥ ♥ ♥ (5 / 5)")), 20, FLinearColor(1.0f, 0.35f, 0.42f, 1.0f));

	HPBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("HPBar"));
	HPBar->SetPercent(1.0f);
	HPBar->SetFillColorAndOpacity(FLinearColor(0.95f, 0.22f, 0.32f, 1.0f));
	if (UVerticalBoxSlot* HPBarSlot = LeftVBox->AddChildToVerticalBox(HPBar))
	{
		HPBarSlot->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 8.0f));
	}

	StanceText = CreateStyledText(LeftVBox, TEXT("StanceText"), FText::FromString(TEXT("STANCE: STAND (MID LANE)")), 15, FLinearColor(0.45f, 0.92f, 1.0f, 1.0f));
	GASTagsText = CreateStyledText(LeftVBox, TEXT("GASTagsText"), FText::FromString(TEXT("GAS TAGS: State.Stance.Standing")), 12, FLinearColor(0.65f, 1.0f, 0.78f, 1.0f));
	WaveAndSpeedText = CreateStyledText(LeftVBox, TEXT("WaveAndSpeedText"), FText::FromString(TEXT("WAVE 1 | SPEED x1.00")), 14, FLinearColor(0.82f, 0.86f, 0.95f, 1.0f));

	// =========================================================================
	// 2. 우측 상단: 스코어, 최고점수, 콤보, 최장 연쇄(Chain) 패널
	// =========================================================================
	UBorder* RightPanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("RightPanelBorder"));
	RightPanelBorder->SetBrushColor(FLinearColor(0.03f, 0.05f, 0.11f, 0.82f));
	RightPanelBorder->SetPadding(FMargin(16.0f, 12.0f));
	if (UCanvasPanelSlot* RightSlot = RootCanvas->AddChildToCanvas(RightPanelBorder))
	{
		RightSlot->SetAnchors(FAnchors(1.0f, 0.0f));
		RightSlot->SetAlignment(FVector2D(1.0f, 0.0f));
		RightSlot->SetPosition(FVector2D(-28.0f, 24.0f));
		RightSlot->SetSize(FVector2D(390.0f, 165.0f));
	}

	UVerticalBox* RightVBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("RightVBox"));
	RightPanelBorder->SetContent(RightVBox);

	ScoreText = CreateStyledText(RightVBox, TEXT("ScoreText"), FText::FromString(TEXT("SCORE: 0")), 22, FLinearColor(1.0f, 0.92f, 0.30f, 1.0f));
	HighScoreText = CreateStyledText(RightVBox, TEXT("HighScoreText"), FText::FromString(TEXT("BEST: 0")), 14, FLinearColor(0.75f, 0.82f, 0.92f, 1.0f));
	ComboText = CreateStyledText(RightVBox, TEXT("ComboText"), FText::FromString(TEXT("COMBO: 0 HIT (MAX 0)")), 17, FLinearColor(0.30f, 1.0f, 0.65f, 1.0f));
	ChainRecordText = CreateStyledText(RightVBox, TEXT("ChainRecordText"), FText::FromString(TEXT("MAX BOWLING CHAIN: 0")), 14, FLinearColor(0.35f, 0.78f, 1.0f, 1.0f));

	// =========================================================================
	// 3. 상단 중앙: 실시간 타격 판정 & 연쇄 폭파 피드백 배너
	// =========================================================================
	FeedbackBannerBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("FeedbackBannerBorder"));
	FeedbackBannerBorder->SetBrushColor(FLinearColor(0.05f, 0.08f, 0.16f, 0.85f));
	FeedbackBannerBorder->SetPadding(FMargin(18.0f, 8.0f));
	if (UCanvasPanelSlot* BannerSlot = RootCanvas->AddChildToCanvas(FeedbackBannerBorder))
	{
		BannerSlot->SetAnchors(FAnchors(0.5f, 0.0f));
		BannerSlot->SetAlignment(FVector2D(0.5f, 0.0f));
		BannerSlot->SetPosition(FVector2D(0.0f, 28.0f));
		BannerSlot->SetSize(FVector2D(560.0f, 54.0f));
	}

	FeedbackBannerText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("FeedbackBannerText"));
	FeedbackBannerText->SetJustification(ETextJustify::Center);
	FSlateFontInfo BannerFont = FeedbackBannerText->GetFont();
	BannerFont.Size = 20;
	FeedbackBannerText->SetFont(BannerFont);
	FeedbackBannerText->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	FeedbackBannerBorder->SetContent(FeedbackBannerText);

	// =========================================================================
	// 3b. 상단 중앙 하부: 초반 플레이 튜토리얼 팝업 카드 (주먹/발/점프/숙이기/회피/보스 실시간 안내)
	// =========================================================================
	TutorialPopupBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("TutorialPopupBorder"));
	TutorialPopupBorder->SetBrushColor(FLinearColor(0.06f, 0.10f, 0.22f, 0.90f));
	TutorialPopupBorder->SetPadding(FMargin(20.0f, 10.0f));
	TutorialPopupBorder->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	if (UCanvasPanelSlot* TutSlot = RootCanvas->AddChildToCanvas(TutorialPopupBorder))
	{
		TutSlot->SetAnchors(FAnchors(0.5f, 0.0f));
		TutSlot->SetAlignment(FVector2D(0.5f, 0.0f));
		TutSlot->SetPosition(FVector2D(0.0f, 94.0f));
		TutSlot->SetSize(FVector2D(620.0f, 78.0f));
		TutSlot->SetZOrder(5);
	}

	UVerticalBox* TutVBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TutorialVBox"));
	TutorialPopupBorder->SetContent(TutVBox);

	TutorialTitleText = CreateStyledText(
		TutVBox,
		TEXT("TutorialTitleText"),
		FText::FromString(TEXT("TUTORIAL — WAVE 1 조작 가이드")),
		15,
		FLinearColor(1.0f, 0.90f, 0.35f, 1.0f));
	if (TutorialTitleText)
	{
		TutorialTitleText->SetJustification(ETextJustify::Center);
	}

	TutorialKeyText = CreateStyledText(
		TutVBox,
		TEXT("TutorialKeyText"),
		FText::FromString(TEXT("붉은 상자: 주먹 [J / 좌클릭]  |  푸른 드럼: 발차기 [K / 우클릭]")),
		18,
		FLinearColor(1.0f, 1.0f, 1.0f, 1.0f));
	if (TutorialKeyText)
	{
		TutorialKeyText->SetJustification(ETextJustify::Center);
	}

	// =========================================================================
	// 4. 하단 중앙: 피버 게이지 바 & 조작법 안내
	// =========================================================================
	UBorder* BottomBarBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("BottomBarBorder"));
	BottomBarBorder->SetBrushColor(FLinearColor(0.02f, 0.04f, 0.09f, 0.86f));
	BottomBarBorder->SetPadding(FMargin(20.0f, 10.0f));
	if (UCanvasPanelSlot* BottomSlot = RootCanvas->AddChildToCanvas(BottomBarBorder))
	{
		BottomSlot->SetAnchors(FAnchors(0.5f, 1.0f));
		BottomSlot->SetAlignment(FVector2D(0.5f, 1.0f));
		BottomSlot->SetPosition(FVector2D(0.0f, -20.0f));
		BottomSlot->SetSize(FVector2D(920.0f, 94.0f));
	}

	UVerticalBox* BottomVBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("BottomVBox"));
	BottomBarBorder->SetContent(BottomVBox);

	FeverLabelText = CreateStyledText(BottomVBox, TEXT("FeverLabelText"), FText::FromString(TEXT("FEVER GAUGE: 0%")), 15, FLinearColor(1.0f, 0.82f, 0.20f, 1.0f));

	FeverBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("FeverBar"));
	FeverBar->SetPercent(0.0f);
	FeverBar->SetFillColorAndOpacity(FLinearColor(1.0f, 0.78f, 0.12f, 1.0f));
	if (UVerticalBoxSlot* FeverSlot = BottomVBox->AddChildToVerticalBox(FeverBar))
	{
		FeverSlot->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 6.0f));
	}

	CreateStyledText(
		BottomVBox,
		TEXT("ControlsHintText"),
		FText::FromString(TEXT("[J/Z/좌클릭] 주먹  |  [K/X/우클릭] 발차기  |  [Q/L] 필살기  |  [W/Space] 점프  |  [S] 숙이기  |  [Shift/A] 회피  |  [Tab] AI 시연  |  [ESC] 메뉴")),
		11,
		FLinearColor(0.75f, 0.84f, 0.96f, 1.0f)
	);

	// =========================================================================
	// 5. 화면 정중앙: 게임오버 결과 및 재시작/종료 모달 창
	// =========================================================================
	GameOverPanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("GameOverPanel"));
	GameOverPanel->SetBrushColor(FLinearColor(0.04f, 0.02f, 0.08f, 0.94f));
	GameOverPanel->SetPadding(FMargin(28.0f, 24.0f));
	GameOverPanel->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* ModalSlot = RootCanvas->AddChildToCanvas(GameOverPanel))
	{
		ModalSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		ModalSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		ModalSlot->SetPosition(FVector2D(0.0f, -20.0f));
		ModalSlot->SetSize(FVector2D(540.0f, 345.0f));
		ModalSlot->SetZOrder(10);
	}

	UVerticalBox* ModalVBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ModalVBox"));
	GameOverPanel->SetContent(ModalVBox);

	CreateStyledText(ModalVBox, TEXT("GameOverTitle"), FText::FromString(TEXT("ROUND OVER — PHYSIC SMASHER")), 24, FLinearColor(1.0f, 0.32f, 0.40f, 1.0f));
	GameOverSummaryText = CreateStyledText(ModalVBox, TEXT("GameOverSummaryText"), FText::FromString(TEXT("")), 16, FLinearColor(0.92f, 0.95f, 1.0f, 1.0f));

	RestartButton = CreateMenuButton(
		ModalVBox,
		TEXT("RestartButton"),
		TEXT("BtnLabel"),
		FText::FromString(TEXT("PLAY AGAIN — 다시 시작 ([R] / [Enter])")),
		FLinearColor(0.15f, 0.68f, 1.0f, 1.0f),
		16.0f);
	if (RestartButton)
	{
		RestartButton->OnClicked.AddDynamic(this, &UPhysicHUDWidget::HandleRestartButtonClicked);
	}

	GameOverQuitButton = CreateMenuButton(
		ModalVBox,
		TEXT("GameOverQuitButton"),
		TEXT("GameOverQuitLabel"),
		FText::FromString(TEXT("QUIT GAME — 게임 종료")),
		FLinearColor(0.80f, 0.20f, 0.28f, 1.0f),
		10.0f);
	if (GameOverQuitButton)
	{
		GameOverQuitButton->OnClicked.AddDynamic(this, &UPhysicHUDWidget::HandleQuitButtonClicked);
	}

	// =========================================================================
	// 6. [ESC] 일시정지 메뉴 오버레이 (Resume / Restart / AI Demo / Quit)
	// =========================================================================
	PauseOverlay = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("PauseOverlay"));
	PauseOverlay->SetBrushColor(FLinearColor(0.01f, 0.02f, 0.05f, 0.72f));
	PauseOverlay->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* OverlaySlot = RootCanvas->AddChildToCanvas(PauseOverlay))
	{
		OverlaySlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		OverlaySlot->SetOffsets(FMargin(0.0f));
		OverlaySlot->SetZOrder(50);
	}

	PauseMenuPanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("PauseMenuPanel"));
	PauseMenuPanel->SetBrushColor(FLinearColor(0.04f, 0.06f, 0.14f, 0.96f));
	PauseMenuPanel->SetPadding(FMargin(32.0f, 26.0f));
	PauseMenuPanel->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* PauseSlot = RootCanvas->AddChildToCanvas(PauseMenuPanel))
	{
		PauseSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		PauseSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		PauseSlot->SetPosition(FVector2D(0.0f, 0.0f));
		PauseSlot->SetSize(FVector2D(540.0f, 470.0f));
		PauseSlot->SetZOrder(51);
	}

	UVerticalBox* PauseVBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("PauseVBox"));
	PauseMenuPanel->SetContent(PauseVBox);

	if (UTextBlock* PauseTitle = CreateStyledText(PauseVBox, TEXT("PauseTitleText"), FText::FromString(TEXT("PAUSED — PHYSIC SMASHER")), 25, FLinearColor(0.35f, 0.95f, 1.0f, 1.0f)))
	{
		PauseTitle->SetJustification(ETextJustify::Center);
	}

	PauseSummaryText = CreateStyledText(
		PauseVBox,
		TEXT("PauseSummaryText"),
		FText::FromString(TEXT("WAVE 1 | SCORE: 0 | HP: 6 / 6")),
		14,
		FLinearColor(0.86f, 0.91f, 0.98f, 1.0f));
	if (PauseSummaryText)
	{
		PauseSummaryText->SetJustification(ETextJustify::Center);
		if (UVerticalBoxSlot* SummarySlot = Cast<UVerticalBoxSlot>(PauseSummaryText->Slot))
		{
			SummarySlot->SetPadding(FMargin(0.0f, 8.0f, 0.0f, 10.0f));
		}
	}

	ResumeButton = CreateMenuButton(
		PauseVBox,
		TEXT("ResumeButton"),
		TEXT("ResumeButtonLabel"),
		FText::FromString(TEXT("▶  RESUME — 게임 계속하기 ([ESC])")),
		FLinearColor(0.10f, 0.72f, 0.55f, 1.0f),
		8.0f);
	if (ResumeButton)
	{
		ResumeButton->OnClicked.AddDynamic(this, &UPhysicHUDWidget::HandleResumeButtonClicked);
	}

	PauseRestartButton = CreateMenuButton(
		PauseVBox,
		TEXT("PauseRestartButton"),
		TEXT("PauseRestartLabel"),
		FText::FromString(TEXT("↻  RESTART — 게임 다시 시작")),
		FLinearColor(0.18f, 0.52f, 0.96f, 1.0f),
		10.0f);
	if (PauseRestartButton)
	{
		PauseRestartButton->OnClicked.AddDynamic(this, &UPhysicHUDWidget::HandleRestartButtonClicked);
	}

	PauseToggleDemoButton = CreateMenuButton(
		PauseVBox,
		TEXT("PauseToggleDemoButton"),
		TEXT("PauseToggleDemoLabel"),
		FText::FromString(TEXT("🤖 AI AUTO DEMO: OFF (클릭하여 AI 자동 시연)")),
		FLinearColor(0.45f, 0.34f, 0.88f, 1.0f),
		10.0f,
		&PauseToggleDemoLabel);
	if (PauseToggleDemoButton)
	{
		PauseToggleDemoButton->OnClicked.AddDynamic(this, &UPhysicHUDWidget::HandleToggleDemoButtonClicked);
	}

	QuitButton = CreateMenuButton(
		PauseVBox,
		TEXT("QuitButton"),
		TEXT("QuitButtonLabel"),
		FText::FromString(TEXT("✕  QUIT GAME — 게임 종료")),
		FLinearColor(0.84f, 0.20f, 0.28f, 1.0f),
		10.0f);
	if (QuitButton)
	{
		QuitButton->OnClicked.AddDynamic(this, &UPhysicHUDWidget::HandleQuitButtonClicked);
	}

	if (UTextBlock* PauseHint = CreateStyledText(
		PauseVBox,
		TEXT("PauseHintText"),
		FText::FromString(TEXT("[ESC] 계속하기   |   [방향키 / Tab] 메뉴 선택   |   [Enter] 실행")),
		11,
		FLinearColor(0.68f, 0.76f, 0.90f, 1.0f)))
	{
		PauseHint->SetJustification(ETextJustify::Center);
		if (UVerticalBoxSlot* HintSlot = Cast<UVerticalBoxSlot>(PauseHint->Slot))
		{
			HintSlot->SetPadding(FMargin(0.0f, 14.0f, 0.0f, 0.0f));
		}
	}
}

UTextBlock* UPhysicHUDWidget::CreateStyledText(UVerticalBox* Parent, FName WidgetName, const FText& DefaultText, int32 FontSize, const FLinearColor& Color)
{
	if (!WidgetTree || !Parent)
	{
		return nullptr;
	}

	UTextBlock* NewText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), WidgetName);
	NewText->SetText(DefaultText);
	FSlateFontInfo FontInfo = NewText->GetFont();
	FontInfo.Size = FontSize;
	NewText->SetFont(FontInfo);
	NewText->SetColorAndOpacity(FSlateColor(Color));

	if (UVerticalBoxSlot* VSlot = Parent->AddChildToVerticalBox(NewText))
	{
		VSlot->SetPadding(FMargin(0.0f, 2.0f));
	}
	return NewText;
}

UButton* UPhysicHUDWidget::CreateMenuButton(
	UVerticalBox* Parent,
	FName ButtonName,
	FName LabelName,
	const FText& DefaultLabel,
	const FLinearColor& BgColor,
	float TopPadding,
	TObjectPtr<UTextBlock>* OutLabel)
{
	if (!WidgetTree || !Parent)
	{
		return nullptr;
	}

	UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), ButtonName);
	Button->SetBackgroundColor(BgColor);
	if (UVerticalBoxSlot* BtnSlot = Parent->AddChildToVerticalBox(Button))
	{
		BtnSlot->SetPadding(FMargin(0.0f, TopPadding, 0.0f, 0.0f));
	}

	UTextBlock* BtnLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), LabelName);
	BtnLabel->SetText(DefaultLabel);
	BtnLabel->SetJustification(ETextJustify::Center);
	FSlateFontInfo BtnFont = BtnLabel->GetFont();
	BtnFont.Size = 16;
	BtnLabel->SetFont(BtnFont);
	BtnLabel->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	Button->SetContent(BtnLabel);

	if (UButtonSlot* ContentSlot = Cast<UButtonSlot>(Button->GetContentSlot()))
	{
		ContentSlot->SetPadding(FMargin(14.0f, 9.0f));
		ContentSlot->SetHorizontalAlignment(HAlign_Center);
		ContentSlot->SetVerticalAlignment(VAlign_Center);
	}

	if (OutLabel)
	{
		*OutLabel = BtnLabel;
	}
	return Button;
}

FReply UPhysicHUDWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape && !InKeyEvent.IsRepeat())
	{
		if (APhysicPlayerController* PC = Cast<APhysicPlayerController>(GetOwningPlayer()))
		{
			if (PC->IsPauseMenuOpen())
			{
				PC->SetPauseMenuOpen(false);
				return FReply::Handled();
			}
		}
	}
	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

UWidget* UPhysicHUDWidget::GetDefaultPauseFocusWidget() const
{
	return ResumeButton.Get();
}

bool UPhysicHUDWidget::IsPauseMenuVisible() const
{
	return PauseMenuPanel && PauseMenuPanel->GetVisibility() == ESlateVisibility::Visible;
}

bool UPhysicHUDWidget::IsTutorialPopupVisible() const
{
	return TutorialPopupBorder
		&& (TutorialPopupBorder->GetVisibility() == ESlateVisibility::Visible
			|| TutorialPopupBorder->GetVisibility() == ESlateVisibility::SelfHitTestInvisible
			|| TutorialPopupBorder->GetVisibility() == ESlateVisibility::HitTestInvisible);
}

FString UPhysicHUDWidget::GetTutorialPopupText() const
{
	const FString Title = TutorialTitleText ? TutorialTitleText->GetText().ToString() : FString();
	const FString Body = TutorialKeyText ? TutorialKeyText->GetText().ToString() : FString();
	return Title + TEXT(" | ") + Body;
}

void UPhysicHUDWidget::RefreshHUD()
{
	UWorld* World = GetWorld();
	APhysicGameState* GS = World ? World->GetGameState<APhysicGameState>() : nullptr;
	if (!GS)
	{
		return;
	}

	const int32 CurHP = GS->GetPlayerHP();
	const int32 MaxHP = FMath::Max(1, GS->GetMaxPlayerHP());

	if (HPText)
	{
		FString Hearts;
		for (int32 Index = 0; Index < MaxHP; ++Index)
		{
			Hearts += (Index < CurHP) ? TEXT("♥ ") : TEXT("♡ ");
		}
		HPText->SetText(FText::FromString(FString::Printf(TEXT("HP: %s(%d / %d)"), *Hearts, CurHP, MaxHP)));
	}

	if (HPBar)
	{
		HPBar->SetPercent(static_cast<float>(CurHP) / static_cast<float>(MaxHP));
	}

	if (StanceText)
	{
		APlayerController* PC = GetOwningPlayer();
		APhysicPlayerCharacter* PlayerChar = PC ? Cast<APhysicPlayerCharacter>(PC->GetPawn()) : nullptr;
		if (PlayerChar)
		{
			FString StanceLabel = TEXT("STAND (MID LANE)");
			switch (PlayerChar->GetCurrentStance())
			{
			case ECharacterStance::Jumping:
				StanceLabel = TEXT("JUMPING (HIGH LANE / LOW EVADE)");
				break;
			case ECharacterStance::Crouching:
				StanceLabel = TEXT("CROUCHING (LOW LANE / HIGH EVADE)");
				break;
			case ECharacterStance::Dodging:
				StanceLabel = TEXT("DODGING (I-FRAME INVINCIBLE!)");
				break;
			case ECharacterStance::Stunned:
				StanceLabel = TEXT("GUARD STUN! (WEAKNESS MISMATCH)");
				break;
			default:
				break;
			}
			const FString DemoPrefix = PlayerChar->IsAutoDemoMode() ? TEXT("[🤖 AI DEMO ON] ") : TEXT("");
			StanceText->SetText(FText::FromString(FString::Printf(TEXT("%sSTANCE: %s"), *DemoPrefix, *StanceLabel)));

			if (GASTagsText && PlayerChar->GetPhysicAbilitySystemComponent())
			{
				GASTagsText->SetText(FText::FromString(FString::Printf(
					TEXT("GAS TAGS: %s"),
					*PlayerChar->GetPhysicAbilitySystemComponent()->GetFormattedActiveTagsString()
				)));
			}
		}
	}

	if (WaveAndSpeedText)
	{
		const FString BossBadge = GS->IsBossWave() ? TEXT(" [🚨 BOSS WAVE]") : TEXT("");
		WaveAndSpeedText->SetText(FText::FromString(FString::Printf(
			TEXT("WAVE %d%s | x%.2f | %s"),
			GS->GetStageWaveNumber(),
			*BossBadge,
			GS->GetScrollSpeedMultiplier(),
			*GS->GetActivePerkSummary()
		)));
	}

	if (ScoreText)
	{
		ScoreText->SetText(FText::FromString(FString::Printf(TEXT("SCORE: %d"), GS->GetCurrentScore())));
	}

	if (HighScoreText)
	{
		HighScoreText->SetText(FText::FromString(FString::Printf(TEXT("BEST SCORE: %d"), GS->GetHighScore())));
	}

	if (ComboText)
	{
		ComboText->SetText(FText::FromString(FString::Printf(
			TEXT("COMBO: %d HIT  (MAX %d)"),
			GS->GetCurrentCombo(),
			GS->GetMaxCombo()
		)));
	}

	if (ChainRecordText)
	{
		ChainRecordText->SetText(FText::FromString(FString::Printf(
			TEXT("MAX CHAIN: %d  |  SMASHED: %d"),
			GS->GetMaxChainRecord(),
			GS->GetTotalObjectsSmashed()
		)));
	}

	if (FeverLabelText && FeverBar)
	{
		if (GS->IsFeverActive())
		{
			FeverLabelText->SetText(FText::FromString(FString::Printf(
				TEXT("* FEVER TIME ACTIVE! FREE SMASH ALL! (%.1fs) *"),
				GS->GetFeverRemainingTime()
			)));
			FeverBar->SetPercent(GS->GetFeverPercent());
			FeverBar->SetFillColorAndOpacity(FLinearColor(1.0f, 0.92f, 0.25f, 1.0f));
		}
		else
		{
			FeverLabelText->SetText(FText::FromString(FString::Printf(
				TEXT("FEVER GAUGE: %d%%"),
				FMath::RoundToInt(GS->GetFeverPercent() * 100.0f)
			)));
			FeverBar->SetPercent(GS->GetFeverPercent());
			FeverBar->SetFillColorAndOpacity(FLinearColor(0.95f, 0.65f, 0.12f, 1.0f));
		}
	}

	if (FeedbackBannerText)
	{
		FeedbackBannerText->SetText(GS->GetFeedbackText());
		FeedbackBannerText->SetColorAndOpacity(FSlateColor(GS->GetFeedbackColor()));
	}

	// =========================================================================
	// 초반 튜토리얼 팝업: 접근 중인 가장 가까운 물체의 약점·고도에 맞춰 실시간 키 안내 출력
	// (Wave 1~2 전 구간 + Wave 3 복합 장갑 보스 접근 시 자동 표시, 이후 자동 숨김)
	// =========================================================================
	const APhysicPlayerController* PC = Cast<APhysicPlayerController>(GetOwningPlayer());
	const bool bPauseOpen = PC && PC->IsPauseMenuOpen();
	if (TutorialPopupBorder && TutorialTitleText && TutorialKeyText)
	{
		const int32 WaveNum = GS->GetStageWaveNumber();
		if (GS->IsGameOver() || bPauseOpen || WaveNum >= 4)
		{
			TutorialPopupBorder->SetVisibility(ESlateVisibility::Collapsed);
		}
		else
		{
			const APhysicPlayerCharacter* PlayerChar = PC ? Cast<APhysicPlayerCharacter>(PC->GetPawn()) : nullptr;
			const float PlayerX = PlayerChar ? PlayerChar->GetActorLocation().X : PhysicConstants::PlayerRunnerX;

			AFlyingObjectBase* ClosestObj = nullptr;
			float ClosestDeltaX = TNumericLimits<float>::Max();
			for (TActorIterator<AFlyingObjectBase> It(World); It; ++It)
			{
				AFlyingObjectBase* Obj = *It;
				if (!IsValid(Obj) || !Obj->IsObjectActive() || Obj->IsReflectedProjectile())
				{
					continue;
				}
				const float DeltaX = Obj->GetActorLocation().X - PlayerX;
				if (DeltaX >= -10.0f && DeltaX <= 980.0f && DeltaX < ClosestDeltaX)
				{
					ClosestDeltaX = DeltaX;
					ClosestObj = Obj;
				}
			}

			bool bShowPopup = false;
			FString TutTitle;
			FString TutKey;
			FLinearColor BgColor(0.06f, 0.10f, 0.22f, 0.90f);
			FLinearColor TitleColor(1.0f, 0.90f, 0.35f, 1.0f);

			if (ClosestObj)
			{
				const EObjectWeakness Weak = ClosestObj->GetEffectiveWeakness();
				const EFlightLane Lane = ClosestObj->GetCurrentFlightLane();
				const FString LanePrefix = (Lane == EFlightLane::High)
					? TEXT("[W / Space] 점프 후 ")
					: ((Lane == EFlightLane::Low) ? TEXT("[S] 숙인 채 ") : TEXT(""));

				if (WaveNum <= 2 || Weak == EObjectWeakness::BossArmored)
				{
					bShowPopup = true;
					switch (Weak)
					{
					case EObjectWeakness::PunchOnly:
						TutTitle = TEXT("TUTORIAL | 붉은 목재 상자 접근! (주먹 약점)");
						TutKey = FString::Printf(TEXT("%s[J] 또는 [좌클릭] 으로 주먹 격파!"), *LanePrefix);
						BgColor = FLinearColor(0.24f, 0.06f, 0.05f, 0.92f);
						TitleColor = FLinearColor(1.0f, 0.52f, 0.32f, 1.0f);
						break;
					case EObjectWeakness::KickOnly:
						TutTitle = TEXT("TUTORIAL | 푸른 강철 드럼 접근! (발차기 반사)");
						TutKey = FString::Printf(TEXT("%s[K] 또는 [우클릭] 으로 차서 뒤쪽 물체 연쇄 폭파!"), *LanePrefix);
						BgColor = FLinearColor(0.04f, 0.16f, 0.26f, 0.92f);
						TitleColor = FLinearColor(0.32f, 0.90f, 1.0f, 1.0f);
						break;
					case EObjectWeakness::FreeHit:
						TutTitle = TEXT("TUTORIAL | 황금 크리스탈 접근! (만능 타격)");
						TutKey = FString::Printf(TEXT("%s[J] 주먹 또는 [K] 발차기 어느 키로나 격파!"), *LanePrefix);
						BgColor = FLinearColor(0.22f, 0.17f, 0.03f, 0.92f);
						TitleColor = FLinearColor(1.0f, 0.92f, 0.30f, 1.0f);
						break;
					case EObjectWeakness::BossArmored:
						TutTitle = TEXT("TUTORIAL | 2단 복합 장갑 보스 접근!");
						TutKey = FString::Printf(TEXT("%s1타 주먹 [J] 장갑 파쇄  ->  2타 발차기 [K] 반사!"), *LanePrefix);
						BgColor = FLinearColor(0.26f, 0.10f, 0.03f, 0.94f);
						TitleColor = FLinearColor(1.0f, 0.72f, 0.22f, 1.0f);
						break;
					case EObjectWeakness::HazardUnbreakable:
					default:
						TutTitle = TEXT("TUTORIAL | 파괴 불가 가시 기뢰 접근! (타격 금지)");
						if (Lane == EFlightLane::High)
						{
							TutKey = TEXT("[S] 숙이기로 머리 위로 흘려보내세요!");
						}
						else if (Lane == EFlightLane::Low)
						{
							TutKey = TEXT("[W / Space] 점프로 뛰어넘으세요!");
						}
						else
						{
							TutKey = TEXT("[Shift / A] 회피 무적으로 안전하게 통과하세요!");
						}
						BgColor = FLinearColor(0.20f, 0.04f, 0.24f, 0.94f);
						TitleColor = FLinearColor(0.95f, 0.45f, 1.0f, 1.0f);
						break;
					}
				}
			}
			else if (WaveNum == 1)
			{
				bShowPopup = true;
				TutTitle = TEXT("TUTORIAL — WAVE 1 기본 조작 안내");
				TutKey = TEXT("붉은 상자: 주먹 [J / 좌클릭]  |  푸른 드럼: 발차기 [K / 우클릭]");
			}

			if (bShowPopup)
			{
				TutorialPopupBorder->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
				TutorialPopupBorder->SetBrushColor(BgColor);
				TutorialTitleText->SetText(FText::FromString(TutTitle));
				TutorialTitleText->SetColorAndOpacity(FSlateColor(TitleColor));
				TutorialKeyText->SetText(FText::FromString(TutKey));
			}
			else
			{
				TutorialPopupBorder->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
	}

	if (GameOverPanel)
	{
		if (GS->IsGameOver())
		{
			GameOverPanel->SetVisibility(ESlateVisibility::Visible);
			if (GameOverSummaryText)
			{
				GameOverSummaryText->SetText(FText::FromString(FString::Printf(
					TEXT("Final Score: %d  (Saved Best: %d)\nMax Combo: %d HIT  |  Max Bowling Chain: %d\nReached Wave: %d  |  Career Smashed: %d"),
					GS->GetCurrentScore(),
					GS->GetHighScore(),
					GS->GetMaxCombo(),
					GS->GetMaxChainRecord(),
					GS->GetStageWaveNumber(),
					GS->GetTotalObjectsSmashed()
				)));
			}
		}
		else
		{
			GameOverPanel->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	const ESlateVisibility PauseVis = bPauseOpen ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
	if (PauseOverlay)
	{
		PauseOverlay->SetVisibility(PauseVis);
	}
	if (PauseMenuPanel)
	{
		PauseMenuPanel->SetVisibility(PauseVis);
		if (bPauseOpen)
		{
			const APhysicPlayerCharacter* PlayerChar = Cast<APhysicPlayerCharacter>(PC->GetPawn());
			const bool bDemoOn = PlayerChar && PlayerChar->IsAutoDemoMode();
			if (PauseSummaryText)
			{
				PauseSummaryText->SetText(FText::FromString(FString::Printf(
					TEXT("WAVE %d  |  SCORE: %d  |  HP: %d / %d  |  COMBO: %d (MAX %d)\n조작 모드: %s"),
					GS->GetStageWaveNumber(),
					GS->GetCurrentScore(),
					CurHP,
					MaxHP,
					GS->GetCurrentCombo(),
					GS->GetMaxCombo(),
					bDemoOn ? TEXT("AI 자동 시연 ON") : TEXT("직접 조작 플레이")
				)));
			}
			if (PauseToggleDemoLabel)
			{
				PauseToggleDemoLabel->SetText(FText::FromString(bDemoOn
					? TEXT("🤖 AI AUTO DEMO: ON  (클릭하여 수동 조작 전환)")
					: TEXT("🤖 AI AUTO DEMO: OFF (클릭하여 AI 자동 시연)")));
			}
		}
	}
}

void UPhysicHUDWidget::HandleRestartButtonClicked()
{
	if (APhysicPlayerController* PC = Cast<APhysicPlayerController>(GetOwningPlayer()))
	{
		PC->RequestRestartRound();
	}
}

void UPhysicHUDWidget::HandleResumeButtonClicked()
{
	if (APhysicPlayerController* PC = Cast<APhysicPlayerController>(GetOwningPlayer()))
	{
		PC->SetPauseMenuOpen(false);
	}
}

void UPhysicHUDWidget::HandleToggleDemoButtonClicked()
{
	if (APhysicPlayerController* PC = Cast<APhysicPlayerController>(GetOwningPlayer()))
	{
		PC->ToggleAutoDemoFromMenu();
	}
}

void UPhysicHUDWidget::HandleQuitButtonClicked()
{
	if (APhysicPlayerController* PC = Cast<APhysicPlayerController>(GetOwningPlayer()))
	{
		PC->RequestQuitGame();
	}
}
