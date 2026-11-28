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
#include "Components/CheckBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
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
	LeftPanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("LeftPanelBorder"));
	LeftPanelBorder->SetBrushColor(FLinearColor(0.03f, 0.05f, 0.11f, 0.82f));
	LeftPanelBorder->SetPadding(FMargin(16.0f, 12.0f));
	if (UCanvasPanelSlot* LeftSlot = RootCanvas->AddChildToCanvas(LeftPanelBorder))
	{
		LeftSlot->SetAnchors(FAnchors(0.0f, 0.0f));
		LeftSlot->SetAlignment(FVector2D(0.0f, 0.0f));
		LeftSlot->SetPosition(FVector2D(28.0f, 24.0f));
		LeftSlot->SetSize(FVector2D(430.0f, 180.0f));
	}

	// 하트 회복 순간 좌측 상단 하트 바 옆에 떠오르는 플로팅 "+1 ♥ HP 회복!" 이펙트 배지
	HPHealBadgeText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("HPHealBadgeText"));
	HPHealBadgeText->SetText(FText::FromString(TEXT("+1 ♥ HP 회복!")));
	FSlateFontInfo HealBadgeFont = HPHealBadgeText->GetFont();
	HealBadgeFont.Size = 22;
	HPHealBadgeText->SetFont(HealBadgeFont);
	HPHealBadgeText->SetColorAndOpacity(FSlateColor(FLinearColor(0.35f, 1.0f, 0.62f, 1.0f)));
	HPHealBadgeText->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* HealSlot = RootCanvas->AddChildToCanvas(HPHealBadgeText))
	{
		HealSlot->SetAnchors(FAnchors(0.0f, 0.0f));
		HealSlot->SetAlignment(FVector2D(0.0f, 0.0f));
		HealSlot->SetPosition(FVector2D(468.0f, 34.0f));
		HealSlot->SetSize(FVector2D(240.0f, 40.0f));
		HealSlot->SetZOrder(20);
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
	// 3b. 화면 중앙 상단: 1회성 인터랙티브 튜토리얼 일시정지 팝업 카드
	// =========================================================================
	TutorialPopupBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("TutorialPopupBorder"));
	TutorialPopupBorder->SetBrushColor(FLinearColor(0.06f, 0.10f, 0.22f, 0.94f));
	TutorialPopupBorder->SetPadding(FMargin(26.0f, 16.0f));
	TutorialPopupBorder->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* TutSlot = RootCanvas->AddChildToCanvas(TutorialPopupBorder))
	{
		TutSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		TutSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		TutSlot->SetPosition(FVector2D(0.0f, -155.0f));
		TutSlot->SetSize(FVector2D(700.0f, 108.0f));
		TutSlot->SetZOrder(25);
	}

	UVerticalBox* TutVBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TutorialVBox"));
	TutorialPopupBorder->SetContent(TutVBox);

	TutorialTitleText = CreateStyledText(
		TutVBox,
		TEXT("TutorialTitleText"),
		FText::FromString(TEXT("")),
		18,
		FLinearColor(1.0f, 0.90f, 0.35f, 1.0f));
	if (TutorialTitleText)
	{
		TutorialTitleText->SetJustification(ETextJustify::Center);
	}

	TutorialKeyText = CreateStyledText(
		TutVBox,
		TEXT("TutorialKeyText"),
		FText::FromString(TEXT("")),
		20,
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
		PauseSlot->SetSize(FVector2D(560.0f, 580.0f));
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

	// [옵션] 초반 1회 튜토리얼 팝업 체크박스 (숙련자는 체크 해제 시 영구 저장되어 미출력)
	UBorder* TutorialOptionBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("TutorialOptionBorder"));
	TutorialOptionBorder->SetBrushColor(FLinearColor(0.08f, 0.12f, 0.24f, 0.92f));
	TutorialOptionBorder->SetPadding(FMargin(14.0f, 9.0f));
	if (UVerticalBoxSlot* OptSlot = PauseVBox->AddChildToVerticalBox(TutorialOptionBorder))
	{
		OptSlot->SetPadding(FMargin(0.0f, 10.0f, 0.0f, 0.0f));
	}

	UHorizontalBox* TutorialOptionRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("TutorialOptionRow"));
	TutorialOptionBorder->SetContent(TutorialOptionRow);

	TutorialOptionCheckBox = WidgetTree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass(), TEXT("TutorialOptionCheckBox"));
	TutorialOptionCheckBox->SetIsChecked(true);
	TutorialOptionCheckBox->OnCheckStateChanged.AddDynamic(this, &UPhysicHUDWidget::HandleTutorialCheckBoxChanged);
	if (UHorizontalBoxSlot* CbSlot = TutorialOptionRow->AddChildToHorizontalBox(TutorialOptionCheckBox))
	{
		CbSlot->SetPadding(FMargin(0.0f, 0.0f, 12.0f, 0.0f));
		CbSlot->SetVerticalAlignment(VAlign_Center);
	}

	UTextBlock* TutorialOptionLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TutorialOptionLabel"));
	TutorialOptionLabel->SetText(FText::FromString(TEXT("[옵션] 초반 1회 튜토리얼 팝업 표시 (숙련자는 체크 해제)")));
	FSlateFontInfo OptFont = TutorialOptionLabel->GetFont();
	OptFont.Size = 14;
	TutorialOptionLabel->SetFont(OptFont);
	TutorialOptionLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.92f, 0.96f, 1.0f, 1.0f)));
	if (UHorizontalBoxSlot* LabelSlot = TutorialOptionRow->AddChildToHorizontalBox(TutorialOptionLabel))
	{
		LabelSlot->SetVerticalAlignment(VAlign_Center);
	}

	// [옵션] 아케이드 챌린지 배경음악(BGM) ON/OFF 체크박스 (영구 저장)
	UBorder* BGMOptionBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("BGMOptionBorder"));
	BGMOptionBorder->SetBrushColor(FLinearColor(0.08f, 0.12f, 0.24f, 0.92f));
	BGMOptionBorder->SetPadding(FMargin(14.0f, 9.0f));
	if (UVerticalBoxSlot* BGMOptSlot = PauseVBox->AddChildToVerticalBox(BGMOptionBorder))
	{
		BGMOptSlot->SetPadding(FMargin(0.0f, 8.0f, 0.0f, 0.0f));
	}

	UHorizontalBox* BGMOptionRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("BGMOptionRow"));
	BGMOptionBorder->SetContent(BGMOptionRow);

	BGMOptionCheckBox = WidgetTree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass(), TEXT("BGMOptionCheckBox"));
	BGMOptionCheckBox->SetIsChecked(true);
	BGMOptionCheckBox->OnCheckStateChanged.AddDynamic(this, &UPhysicHUDWidget::HandleBGMCheckBoxChanged);
	if (UHorizontalBoxSlot* BGMCbSlot = BGMOptionRow->AddChildToHorizontalBox(BGMOptionCheckBox))
	{
		BGMCbSlot->SetPadding(FMargin(0.0f, 0.0f, 12.0f, 0.0f));
		BGMCbSlot->SetVerticalAlignment(VAlign_Center);
	}

	UTextBlock* BGMOptionLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("BGMOptionLabel"));
	BGMOptionLabel->SetText(FText::FromString(TEXT("[옵션] 아케이드 챌린지 BGM 재생 (도장의 투지 16마디 루프)")));
	FSlateFontInfo BGMOptFont = BGMOptionLabel->GetFont();
	BGMOptFont.Size = 14;
	BGMOptionLabel->SetFont(BGMOptFont);
	BGMOptionLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.92f, 0.96f, 1.0f, 1.0f)));
	if (UHorizontalBoxSlot* BGMLabelSlot = BGMOptionRow->AddChildToHorizontalBox(BGMOptionLabel))
	{
		BGMLabelSlot->SetVerticalAlignment(VAlign_Center);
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
	if (!InKeyEvent.IsRepeat())
	{
		if (APhysicPlayerController* PC = Cast<APhysicPlayerController>(GetOwningPlayer()))
		{
			if (InKeyEvent.GetKey() == EKeys::Escape && PC->IsPauseMenuOpen())
			{
				PC->SetPauseMenuOpen(false);
				return FReply::Handled();
			}
			if (PC->IsTutorialPopupActive() && !PC->IsPauseMenuOpen())
			{
				if (PC->HandleTutorialKeyInput(InKeyEvent.GetKey()))
				{
					return FReply::Handled();
				}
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

bool UPhysicHUDWidget::IsTutorialOptionChecked() const
{
	return TutorialOptionCheckBox && TutorialOptionCheckBox->IsChecked();
}

void UPhysicHUDWidget::SetTutorialOptionCheckedForTest(bool bChecked)
{
	if (TutorialOptionCheckBox)
	{
		TutorialOptionCheckBox->SetIsChecked(bChecked);
	}
	HandleTutorialCheckBoxChanged(bChecked);
}

bool UPhysicHUDWidget::IsBGMOptionChecked() const
{
	return BGMOptionCheckBox && BGMOptionCheckBox->IsChecked();
}

void UPhysicHUDWidget::SetBGMOptionCheckedForTest(bool bChecked)
{
	if (BGMOptionCheckBox)
	{
		BGMOptionCheckBox->SetIsChecked(bChecked);
	}
	HandleBGMCheckBoxChanged(bChecked);
}

void UPhysicHUDWidget::TriggerHealVisualEffect(int32 HealAmount)
{
	if (const UWorld* World = GetWorld())
	{
		HealEffectStartTime = World->GetRealTimeSeconds();
		LastHealedAmount = FMath::Max(1, HealAmount);
	}
}

bool UPhysicHUDWidget::IsHealEffectActive() const
{
	const UWorld* World = GetWorld();
	if (!World || HealEffectStartTime < 0.0)
	{
		return false;
	}
	const double Elapsed = World->GetRealTimeSeconds() - HealEffectStartTime;
	return (Elapsed >= 0.0 && Elapsed < 1.35);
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

	// 체력(하트)이 회복된 순간 자동 감지 (라운드 시작 직후 전체 초기화는 제외)
	if (LastObservedHP >= 0 && CurHP > LastObservedHP && !(CurHP == MaxHP && GS->GetElapsedSurvivalTime() < 0.35f && LastObservedHP == 0))
	{
		TriggerHealVisualEffect(CurHP - LastObservedHP);
	}
	LastObservedHP = CurHP;

	constexpr double HealEffectDuration = 1.35;
	const double HealElapsed = (HealEffectStartTime >= 0.0) ? (World->GetRealTimeSeconds() - HealEffectStartTime) : 99.0;
	const bool bHealActive = (HealElapsed >= 0.0 && HealElapsed < HealEffectDuration);
	const float HealAlpha = bHealActive ? static_cast<float>(1.0 - (HealElapsed / HealEffectDuration)) : 0.0f;
	const float HealPulse = bHealActive ? (0.5f + 0.5f * FMath::Sin(static_cast<float>(HealElapsed) * 18.0f)) : 0.0f;

	if (LeftPanelBorder)
	{
		const FLinearColor BaseBg(0.03f, 0.05f, 0.11f, 0.82f);
		const FLinearColor HealBg(0.08f, 0.34f, 0.22f, 0.95f);
		LeftPanelBorder->SetBrushColor(FMath::Lerp(BaseBg, HealBg, HealAlpha * (0.55f + 0.45f * HealPulse)));
	}

	if (HPText)
	{
		FString Hearts;
		for (int32 Index = 0; Index < MaxHP; ++Index)
		{
			Hearts += (Index < CurHP) ? TEXT("♥ ") : TEXT("♡ ");
		}
		const FString HealSuffix = bHealActive ? FString::Printf(TEXT("  +%d ♥!"), FMath::Max(1, LastHealedAmount)) : TEXT("");
		HPText->SetText(FText::FromString(FString::Printf(TEXT("HP: %s(%d / %d)%s"), *Hearts, CurHP, MaxHP, *HealSuffix)));

		const FLinearColor NormalHPColor(1.0f, 0.35f, 0.42f, 1.0f);
		const FLinearColor HealHPColor(0.38f, 1.0f, 0.65f, 1.0f);
		HPText->SetColorAndOpacity(FSlateColor(FMath::Lerp(NormalHPColor, HealHPColor, HealAlpha * (0.5f + 0.5f * HealPulse))));

		const float PopScale = bHealActive ? (1.0f + 0.15f * FMath::Sin(FMath::Min(static_cast<float>(HealElapsed) * 6.5f, PI))) : 1.0f;
		HPText->SetRenderScale(FVector2D(PopScale, PopScale));
	}

	if (HPBar)
	{
		HPBar->SetPercent(static_cast<float>(CurHP) / static_cast<float>(MaxHP));
		const FLinearColor NormalBarColor(0.95f, 0.22f, 0.32f, 1.0f);
		const FLinearColor HealBarColor(0.28f, 1.0f, 0.56f, 1.0f);
		HPBar->SetFillColorAndOpacity(FMath::Lerp(NormalBarColor, HealBarColor, HealAlpha));
	}

	if (HPHealBadgeText)
	{
		if (bHealActive)
		{
			HPHealBadgeText->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			HPHealBadgeText->SetText(FText::FromString(FString::Printf(TEXT("+%d ♥ HP 회복!"), FMath::Max(1, LastHealedAmount))));
			HPHealBadgeText->SetColorAndOpacity(FSlateColor(FLinearColor(0.38f, 1.0f, 0.65f, FMath::Clamp(HealAlpha * 1.4f, 0.0f, 1.0f))));
			if (UCanvasPanelSlot* HealSlot = Cast<UCanvasPanelSlot>(HPHealBadgeText->Slot))
			{
				const float FloatUp = static_cast<float>(HealElapsed / HealEffectDuration) * 26.0f;
				HealSlot->SetPosition(FVector2D(468.0f, 34.0f - FloatUp));
			}
		}
		else
		{
			HPHealBadgeText->SetVisibility(ESlateVisibility::Collapsed);
		}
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
	// 1회성 인터랙티브 튜토리얼 일시정지 팝업: 컨트롤러가 최초 조우로 일시정지했을 때만 표시 (평상시 숨김)
	// =========================================================================
	const APhysicPlayerController* PC = Cast<APhysicPlayerController>(GetOwningPlayer());
	const bool bPauseOpen = PC && PC->IsPauseMenuOpen();
	if (TutorialPopupBorder && TutorialTitleText && TutorialKeyText)
	{
		if (PC && PC->IsTutorialPopupActive() && !bPauseOpen && !GS->IsGameOver())
		{
			TutorialPopupBorder->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			TutorialPopupBorder->SetBrushColor(PC->GetActiveTutorialBgColor());
			TutorialTitleText->SetText(FText::FromString(PC->GetActiveTutorialTitle()));
			TutorialTitleText->SetColorAndOpacity(FSlateColor(PC->GetActiveTutorialTitleColor()));
			TutorialKeyText->SetText(FText::FromString(PC->GetActiveTutorialKeyPrompt()));
		}
		else
		{
			TutorialPopupBorder->SetVisibility(ESlateVisibility::Collapsed);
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
			if (TutorialOptionCheckBox)
			{
				const bool bWantChecked = GS->IsTutorialPopupsEnabled();
				if (TutorialOptionCheckBox->IsChecked() != bWantChecked)
				{
					TutorialOptionCheckBox->SetIsChecked(bWantChecked);
				}
			}
			if (BGMOptionCheckBox)
			{
				const bool bWantBGM = GS->IsBGMEnabled();
				if (BGMOptionCheckBox->IsChecked() != bWantBGM)
				{
					BGMOptionCheckBox->SetIsChecked(bWantBGM);
				}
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

void UPhysicHUDWidget::HandleTutorialCheckBoxChanged(bool bIsChecked)
{
	if (APhysicPlayerController* PC = Cast<APhysicPlayerController>(GetOwningPlayer()))
	{
		PC->SetTutorialPopupsEnabledFromMenu(bIsChecked);
	}
}

void UPhysicHUDWidget::HandleBGMCheckBoxChanged(bool bIsChecked)
{
	if (APhysicPlayerController* PC = Cast<APhysicPlayerController>(GetOwningPlayer()))
	{
		PC->SetBGMEnabledFromMenu(bIsChecked);
	}
}

void UPhysicHUDWidget::HandleQuitButtonClicked()
{
	if (APhysicPlayerController* PC = Cast<APhysicPlayerController>(GetOwningPlayer()))
	{
		PC->RequestQuitGame();
	}
}
