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
#include "Components/SizeBox.h"
#include "Styling/SlateBrush.h"
#include "Engine/World.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"

namespace
{
	void ApplyArcadeCardStyle(
		UBorder* Border,
		const FLinearColor& FillColor,
		const FLinearColor& OutlineColor,
		float CornerRadius = 10.0f,
		float OutlineWidth = 2.0f)
	{
		if (!Border)
		{
			return;
		}
		FSlateBrush CardBrush;
		CardBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
		CardBrush.TintColor = FSlateColor(FillColor);
		CardBrush.OutlineSettings.CornerRadii = FVector4(CornerRadius, CornerRadius, CornerRadius, CornerRadius);
		CardBrush.OutlineSettings.Color = FSlateColor(OutlineColor);
		CardBrush.OutlineSettings.Width = OutlineWidth;
		CardBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		Border->SetBrush(CardBrush);
		Border->SetBrushColor(FLinearColor::White);
	}
}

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
	// 1. 좌측 상단: 체력(HP), 현재 스탠스/고도, GAS 태그, 웨이브 속도 정보 카드 (AutoSize + ClipToBounds)
	// =========================================================================
	USizeBox* LeftSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("LeftSizeBox"));
	LeftSizeBox->SetMinDesiredWidth(430.0f);
	LeftSizeBox->SetMaxDesiredWidth(470.0f);
	if (UCanvasPanelSlot* LeftSlot = RootCanvas->AddChildToCanvas(LeftSizeBox))
	{
		LeftSlot->SetAnchors(FAnchors(0.0f, 0.0f));
		LeftSlot->SetAlignment(FVector2D(0.0f, 0.0f));
		LeftSlot->SetPosition(FVector2D(24.0f, 20.0f));
		LeftSlot->SetAutoSize(true);
	}

	LeftPanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("LeftPanelBorder"));
	ApplyArcadeCardStyle(LeftPanelBorder, FLinearColor(0.04f, 0.06f, 0.14f, 0.88f), FLinearColor(0.95f, 0.30f, 0.42f, 0.80f), 12.0f, 2.0f);
	LeftPanelBorder->SetPadding(FMargin(16.0f, 12.0f));
	LeftPanelBorder->SetClipping(EWidgetClipping::ClipToBounds);
	LeftSizeBox->AddChild(LeftPanelBorder);

	// 하트 회복 순간 좌측 상단 하트 바 옆에 떠오르는 플로팅 "+1 ♥ HP 회복!" 이펙트 배지
	HPHealBadgeText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("HPHealBadgeText"));
	HPHealBadgeText->SetText(FText::FromString(TEXT("+1 ♥ HP 회복!")));
	FSlateFontInfo HealBadgeFont = HPHealBadgeText->GetFont();
	HealBadgeFont.Size = 22;
	HealBadgeFont.OutlineSettings.OutlineSize = 2;
	HealBadgeFont.OutlineSettings.OutlineColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.90f);
	HPHealBadgeText->SetFont(HealBadgeFont);
	HPHealBadgeText->SetColorAndOpacity(FSlateColor(FLinearColor(0.35f, 1.0f, 0.62f, 1.0f)));
	HPHealBadgeText->SetShadowOffset(FVector2D(1.5f, 1.5f));
	HPHealBadgeText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f));
	HPHealBadgeText->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* HealSlot = RootCanvas->AddChildToCanvas(HPHealBadgeText))
	{
		HealSlot->SetAnchors(FAnchors(0.0f, 0.0f));
		HealSlot->SetAlignment(FVector2D(0.0f, 0.0f));
		HealSlot->SetPosition(FVector2D(506.0f, 30.0f));
		HealSlot->SetAutoSize(true);
		HealSlot->SetZOrder(20);
	}

	UVerticalBox* LeftVBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("LeftVBox"));
	LeftPanelBorder->SetContent(LeftVBox);

	HPText = CreateStyledText(LeftVBox, TEXT("HPText"), FText::FromString(TEXT("HP ♥ ♥ ♥ ♥ ♥ ♥  6/6")), 20, FLinearColor(1.0f, 0.38f, 0.46f, 1.0f));

	USizeBox* HPBarSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("HPBarSizeBox"));
	HPBarSizeBox->SetHeightOverride(12.0f);
	if (UVerticalBoxSlot* HPBarSlot = LeftVBox->AddChildToVerticalBox(HPBarSizeBox))
	{
		HPBarSlot->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 8.0f));
	}
	HPBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("HPBar"));
	HPBar->SetPercent(1.0f);
	HPBar->SetFillColorAndOpacity(FLinearColor(0.95f, 0.24f, 0.34f, 1.0f));
	HPBarSizeBox->AddChild(HPBar);

	StanceText = CreateStyledText(LeftVBox, TEXT("StanceText"), FText::FromString(TEXT("STANCE: STAND (MID LANE)")), 14, FLinearColor(0.45f, 0.94f, 1.0f, 1.0f));
	WaveAndSpeedText = CreateStyledText(LeftVBox, TEXT("WaveAndSpeedText"), FText::FromString(TEXT("WAVE 1 | x1.00")), 13, FLinearColor(0.92f, 0.94f, 1.0f, 1.0f));
	GASTagsText = CreateStyledText(LeftVBox, TEXT("GASTagsText"), FText::FromString(TEXT("GAS: State.Stance.Standing")), 11, FLinearColor(0.62f, 0.96f, 0.78f, 0.92f));

	// =========================================================================
	// 2. 우측 상단: 스코어(K/M 축약 대형 표시), 최고점수, 콤보, 최장 연쇄 카드
	// =========================================================================
	USizeBox* RightSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("RightSizeBox"));
	RightSizeBox->SetMinDesiredWidth(300.0f);
	RightSizeBox->SetMaxDesiredWidth(380.0f);
	if (UCanvasPanelSlot* RightSlot = RootCanvas->AddChildToCanvas(RightSizeBox))
	{
		RightSlot->SetAnchors(FAnchors(1.0f, 0.0f));
		RightSlot->SetAlignment(FVector2D(1.0f, 0.0f));
		RightSlot->SetPosition(FVector2D(-24.0f, 20.0f));
		RightSlot->SetAutoSize(true);
	}

	RightPanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("RightPanelBorder"));
	ApplyArcadeCardStyle(RightPanelBorder, FLinearColor(0.04f, 0.06f, 0.14f, 0.88f), FLinearColor(1.0f, 0.82f, 0.24f, 0.82f), 12.0f, 2.0f);
	RightPanelBorder->SetPadding(FMargin(18.0f, 12.0f));
	RightPanelBorder->SetClipping(EWidgetClipping::ClipToBounds);
	RightSizeBox->AddChild(RightPanelBorder);

	UVerticalBox* RightVBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("RightVBox"));
	RightPanelBorder->SetContent(RightVBox);

	UHorizontalBox* ScoreHeaderRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("ScoreHeaderRow"));
	RightVBox->AddChildToVerticalBox(ScoreHeaderRow);

	UTextBlock* ScoreCaption = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ScoreCaption"));
	ScoreCaption->SetText(FText::FromString(TEXT("SCORE")));
	FSlateFontInfo CaptionFont = ScoreCaption->GetFont();
	CaptionFont.Size = 12;
	CaptionFont.OutlineSettings.OutlineSize = 1;
	CaptionFont.OutlineSettings.OutlineColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.85f);
	ScoreCaption->SetFont(CaptionFont);
	ScoreCaption->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.85f, 0.35f, 0.88f)));
	if (UHorizontalBoxSlot* CapSlot = ScoreHeaderRow->AddChildToHorizontalBox(ScoreCaption))
	{
		CapSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		CapSlot->SetVerticalAlignment(VAlign_Center);
	}

	HighScoreText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("HighScoreText"));
	HighScoreText->SetText(FText::FromString(TEXT("BEST 0")));
	FSlateFontInfo BestFont = HighScoreText->GetFont();
	BestFont.Size = 13;
	BestFont.OutlineSettings.OutlineSize = 1;
	BestFont.OutlineSettings.OutlineColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.85f);
	HighScoreText->SetFont(BestFont);
	HighScoreText->SetColorAndOpacity(FSlateColor(FLinearColor(0.76f, 0.86f, 0.98f, 1.0f)));
	if (UHorizontalBoxSlot* BestSlot = ScoreHeaderRow->AddChildToHorizontalBox(HighScoreText))
	{
		BestSlot->SetHorizontalAlignment(HAlign_Right);
		BestSlot->SetVerticalAlignment(VAlign_Center);
	}

	ScoreText = CreateStyledText(RightVBox, TEXT("ScoreText"), FText::FromString(TEXT("0")), 34, FLinearColor(1.0f, 0.93f, 0.30f, 1.0f));
	if (ScoreText)
	{
		FSlateFontInfo HeroScoreFont = ScoreText->GetFont();
		HeroScoreFont.OutlineSettings.OutlineSize = 2;
		ScoreText->SetFont(HeroScoreFont);
		ScoreText->SetJustification(ETextJustify::Right);
	}

	USizeBox* RightDividerBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("RightDividerBox"));
	RightDividerBox->SetHeightOverride(2.0f);
	if (UVerticalBoxSlot* DivSlot = RightVBox->AddChildToVerticalBox(RightDividerBox))
	{
		DivSlot->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 6.0f));
	}
	UBorder* RightDivider = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("RightDivider"));
	RightDivider->SetBrushColor(FLinearColor(1.0f, 0.82f, 0.24f, 0.32f));
	RightDividerBox->AddChild(RightDivider);

	ComboText = CreateStyledText(RightVBox, TEXT("ComboText"), FText::FromString(TEXT("COMBO 0 HIT (MAX 0)")), 17, FLinearColor(0.32f, 1.0f, 0.66f, 1.0f));
	ChainRecordText = CreateStyledText(RightVBox, TEXT("ChainRecordText"), FText::FromString(TEXT("MAX CHAIN 0  •  SMASHED 0")), 13, FLinearColor(0.38f, 0.84f, 1.0f, 1.0f));
	PlayTimeText = CreateStyledText(RightVBox, TEXT("PlayTimeText"), FText::FromString(TEXT("TIME 00:00")), 14, FLinearColor(0.92f, 0.94f, 1.0f, 1.0f));

	// =========================================================================
	// 3. 상단 중앙: 실시간 타격 판정 & 연쇄 폭파 피드백 배너 (AutoSize + AutoWrap)
	// =========================================================================
	USizeBox* BannerSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("BannerSizeBox"));
	BannerSizeBox->SetMinDesiredWidth(320.0f);
	BannerSizeBox->SetMaxDesiredWidth(740.0f);
	if (UCanvasPanelSlot* BannerSlot = RootCanvas->AddChildToCanvas(BannerSizeBox))
	{
		BannerSlot->SetAnchors(FAnchors(0.5f, 0.0f));
		BannerSlot->SetAlignment(FVector2D(0.5f, 0.0f));
		BannerSlot->SetPosition(FVector2D(0.0f, 22.0f));
		BannerSlot->SetAutoSize(true);
	}

	FeedbackBannerBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("FeedbackBannerBorder"));
	ApplyArcadeCardStyle(FeedbackBannerBorder, FLinearColor(0.04f, 0.07f, 0.16f, 0.90f), FLinearColor(0.45f, 0.88f, 1.0f, 0.78f), 14.0f, 2.0f);
	FeedbackBannerBorder->SetPadding(FMargin(20.0f, 9.0f));
	FeedbackBannerBorder->SetClipping(EWidgetClipping::ClipToBounds);
	BannerSizeBox->AddChild(FeedbackBannerBorder);

	FeedbackBannerText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("FeedbackBannerText"));
	FeedbackBannerText->SetJustification(ETextJustify::Center);
	FeedbackBannerText->SetAutoWrapText(true);
	FSlateFontInfo BannerFont = FeedbackBannerText->GetFont();
	BannerFont.Size = 17;
	BannerFont.OutlineSettings.OutlineSize = 1;
	BannerFont.OutlineSettings.OutlineColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.90f);
	FeedbackBannerText->SetFont(BannerFont);
	FeedbackBannerText->SetShadowOffset(FVector2D(1.5f, 1.5f));
	FeedbackBannerText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f));
	FeedbackBannerText->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	FeedbackBannerBorder->SetContent(FeedbackBannerText);

	// =========================================================================
	// 3b. 화면 중앙 상단: 1회성 인터랙티브 튜토리얼 일시정지 팝업 카드 (AutoSize + AutoWrap)
	// =========================================================================
	USizeBox* TutSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("TutSizeBox"));
	TutSizeBox->SetMinDesiredWidth(540.0f);
	TutSizeBox->SetMaxDesiredWidth(780.0f);
	if (UCanvasPanelSlot* TutSlot = RootCanvas->AddChildToCanvas(TutSizeBox))
	{
		TutSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		TutSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		TutSlot->SetPosition(FVector2D(0.0f, -160.0f));
		TutSlot->SetAutoSize(true);
		TutSlot->SetZOrder(25);
	}

	TutorialPopupBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("TutorialPopupBorder"));
	ApplyArcadeCardStyle(TutorialPopupBorder, FLinearColor(0.06f, 0.10f, 0.22f, 0.95f), FLinearColor(1.0f, 0.88f, 0.30f, 0.92f), 14.0f, 2.5f);
	TutorialPopupBorder->SetPadding(FMargin(26.0f, 16.0f));
	TutorialPopupBorder->SetClipping(EWidgetClipping::ClipToBounds);
	TutorialPopupBorder->SetVisibility(ESlateVisibility::Collapsed);
	TutSizeBox->AddChild(TutorialPopupBorder);

	UVerticalBox* TutVBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TutorialVBox"));
	TutorialPopupBorder->SetContent(TutVBox);

	TutorialTitleText = CreateStyledText(
		TutVBox,
		TEXT("TutorialTitleText"),
		FText::FromString(TEXT("")),
		17,
		FLinearColor(1.0f, 0.90f, 0.35f, 1.0f));
	if (TutorialTitleText)
	{
		TutorialTitleText->SetJustification(ETextJustify::Center);
	}

	TutorialKeyText = CreateStyledText(
		TutVBox,
		TEXT("TutorialKeyText"),
		FText::FromString(TEXT("")),
		18,
		FLinearColor(1.0f, 1.0f, 1.0f, 1.0f));
	if (TutorialKeyText)
	{
		TutorialKeyText->SetJustification(ETextJustify::Center);
	}

	// =========================================================================
	// 4. 하단 중앙: 피버 게이지 바 & 조작법 안내 카드 + 필살기 사용 가능 맥동 배지
	// =========================================================================
	UltimateReadyBadgeBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("UltimateReadyBadgeBorder"));
	ApplyArcadeCardStyle(UltimateReadyBadgeBorder, FLinearColor(0.04f, 0.16f, 0.28f, 0.95f), FLinearColor(0.24f, 0.95f, 1.0f, 0.98f), 14.0f, 2.5f);
	UltimateReadyBadgeBorder->SetPadding(FMargin(22.0f, 7.0f));
	UltimateReadyBadgeBorder->SetClipping(EWidgetClipping::ClipToBounds);
	UltimateReadyBadgeBorder->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* UltBadgeSlot = RootCanvas->AddChildToCanvas(UltimateReadyBadgeBorder))
	{
		UltBadgeSlot->SetAnchors(FAnchors(0.5f, 1.0f));
		UltBadgeSlot->SetAlignment(FVector2D(0.5f, 1.0f));
		UltBadgeSlot->SetPosition(FVector2D(0.0f, -112.0f));
		UltBadgeSlot->SetAutoSize(true);
		UltBadgeSlot->SetZOrder(18);
	}

	UltimateReadyBadgeText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("UltimateReadyBadgeText"));
	UltimateReadyBadgeText->SetText(FText::FromString(TEXT("⚡ 파동권 필살기 준비 완료!  [Q / L]  발사! ⚡")));
	UltimateReadyBadgeText->SetJustification(ETextJustify::Center);
	FSlateFontInfo UltBadgeFont = UltimateReadyBadgeText->GetFont();
	UltBadgeFont.Size = 18;
	UltBadgeFont.OutlineSettings.OutlineSize = 2;
	UltBadgeFont.OutlineSettings.OutlineColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.92f);
	UltimateReadyBadgeText->SetFont(UltBadgeFont);
	UltimateReadyBadgeText->SetColorAndOpacity(FSlateColor(FLinearColor(0.42f, 0.98f, 1.0f, 1.0f)));
	UltimateReadyBadgeText->SetShadowOffset(FVector2D(1.5f, 1.5f));
	UltimateReadyBadgeText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f));
	UltimateReadyBadgeBorder->SetContent(UltimateReadyBadgeText);

	USizeBox* BottomSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("BottomSizeBox"));
	BottomSizeBox->SetMinDesiredWidth(840.0f);
	BottomSizeBox->SetMaxDesiredWidth(1040.0f);
	if (UCanvasPanelSlot* BottomSlot = RootCanvas->AddChildToCanvas(BottomSizeBox))
	{
		BottomSlot->SetAnchors(FAnchors(0.5f, 1.0f));
		BottomSlot->SetAlignment(FVector2D(0.5f, 1.0f));
		BottomSlot->SetPosition(FVector2D(0.0f, -18.0f));
		BottomSlot->SetAutoSize(true);
	}

	BottomBarBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("BottomBarBorder"));
	ApplyArcadeCardStyle(BottomBarBorder, FLinearColor(0.03f, 0.05f, 0.12f, 0.88f), FLinearColor(0.95f, 0.68f, 0.16f, 0.75f), 12.0f, 2.0f);
	BottomBarBorder->SetPadding(FMargin(20.0f, 10.0f));
	BottomBarBorder->SetClipping(EWidgetClipping::ClipToBounds);
	BottomSizeBox->AddChild(BottomBarBorder);

	UVerticalBox* BottomVBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("BottomVBox"));
	BottomBarBorder->SetContent(BottomVBox);

	FeverLabelText = CreateStyledText(BottomVBox, TEXT("FeverLabelText"), FText::FromString(TEXT("FEVER GAUGE: 0%")), 14, FLinearColor(1.0f, 0.84f, 0.24f, 1.0f));

	USizeBox* FeverBarSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("FeverBarSizeBox"));
	FeverBarSizeBox->SetHeightOverride(14.0f);
	if (UVerticalBoxSlot* FeverSlot = BottomVBox->AddChildToVerticalBox(FeverBarSizeBox))
	{
		FeverSlot->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 6.0f));
	}
	FeverBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("FeverBar"));
	FeverBar->SetPercent(0.0f);
	FeverBar->SetFillColorAndOpacity(FLinearColor(1.0f, 0.78f, 0.12f, 1.0f));
	FeverBarSizeBox->AddChild(FeverBar);

	if (UTextBlock* ControlsHint = CreateStyledText(
		BottomVBox,
		TEXT("ControlsHintText"),
		FText::FromString(TEXT("[J/Z/좌클릭] 주먹  |  [K/X/우클릭] 발차기  |  [Q/L] 필살기  |  [W/Space] 점프  |  [S] 숙이기  |  [Shift/A] 회피  |  [Tab] AI 시연  |  [ESC] 메뉴")),
		11,
		FLinearColor(0.78f, 0.86f, 0.98f, 0.95f)))
	{
		ControlsHint->SetJustification(ETextJustify::Center);
	}

	// =========================================================================
	// 5. 화면 정중앙: 게임오버 결과 및 재시작/종료 모달 창
	// =========================================================================
	GameOverPanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("GameOverPanel"));
	ApplyArcadeCardStyle(GameOverPanel, FLinearColor(0.05f, 0.02f, 0.09f, 0.95f), FLinearColor(1.0f, 0.30f, 0.40f, 0.90f), 16.0f, 2.5f);
	GameOverPanel->SetPadding(FMargin(28.0f, 24.0f));
	GameOverPanel->SetClipping(EWidgetClipping::ClipToBounds);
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
	// 5b. 시작 대기 타이틀 화면 오버레이 (실행 시 [게임 시작] 버튼을 눌러야 시작)
	// =========================================================================
	StartOverlay = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("StartOverlay"));
	StartOverlay->SetBrushColor(FLinearColor(0.01f, 0.02f, 0.06f, 0.56f));
	StartOverlay->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* StartOverlaySlot = RootCanvas->AddChildToCanvas(StartOverlay))
	{
		StartOverlaySlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		StartOverlaySlot->SetOffsets(FMargin(0.0f));
		StartOverlaySlot->SetZOrder(40);
	}

	StartMenuPanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("StartMenuPanel"));
	ApplyArcadeCardStyle(StartMenuPanel, FLinearColor(0.04f, 0.06f, 0.14f, 0.95f), FLinearColor(1.0f, 0.82f, 0.24f, 0.94f), 18.0f, 3.0f);
	StartMenuPanel->SetPadding(FMargin(36.0f, 30.0f));
	StartMenuPanel->SetClipping(EWidgetClipping::ClipToBounds);
	StartMenuPanel->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* StartPanelSlot = RootCanvas->AddChildToCanvas(StartMenuPanel))
	{
		StartPanelSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		StartPanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		StartPanelSlot->SetPosition(FVector2D(0.0f, -10.0f));
		StartPanelSlot->SetSize(FVector2D(580.0f, 430.0f));
		StartPanelSlot->SetZOrder(41);
	}

	UVerticalBox* StartVBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("StartVBox"));
	StartMenuPanel->SetContent(StartVBox);

	if (UTextBlock* StartTitle = CreateStyledText(StartVBox, TEXT("StartTitleText"), FText::FromString(TEXT("PHYSIC SMASHER")), 36, FLinearColor(1.0f, 0.90f, 0.28f, 1.0f)))
	{
		FSlateFontInfo TitleFont = StartTitle->GetFont();
		TitleFont.OutlineSettings.OutlineSize = 2;
		StartTitle->SetFont(TitleFont);
		StartTitle->SetJustification(ETextJustify::Center);
	}

	if (UTextBlock* StartSubtitle = CreateStyledText(StartVBox, TEXT("StartSubtitleText"), FText::FromString(TEXT("2D PHYSICS BREAK ACTION  •  ARCADE EDITION")), 14, FLinearColor(0.38f, 0.92f, 1.0f, 1.0f)))
	{
		StartSubtitle->SetJustification(ETextJustify::Center);
		if (UVerticalBoxSlot* SubSlot = Cast<UVerticalBoxSlot>(StartSubtitle->Slot))
		{
			SubSlot->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 12.0f));
		}
	}

	StartBestRecordText = CreateStyledText(
		StartVBox,
		TEXT("StartBestRecordText"),
		FText::FromString(TEXT("BEST SCORE: 0  |  MAX COMBO: 0  |  MAX CHAIN: 0")),
		14,
		FLinearColor(0.88f, 0.93f, 1.0f, 0.95f));
	if (StartBestRecordText)
	{
		StartBestRecordText->SetJustification(ETextJustify::Center);
		if (UVerticalBoxSlot* RecSlot = Cast<UVerticalBoxSlot>(StartBestRecordText->Slot))
		{
			RecSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 14.0f));
		}
	}

	UHorizontalBox* StartModeRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("StartModeRow"));
	if (UVerticalBoxSlot* ModeRowSlot = StartVBox->AddChildToVerticalBox(StartModeRow))
	{
		ModeRowSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 16.0f));
		ModeRowSlot->SetHorizontalAlignment(HAlign_Center);
	}
	StartChallengeCheckBox = WidgetTree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass(), TEXT("StartChallengeCheckBox"));
	StartChallengeCheckBox->SetIsChecked(false);
	StartChallengeCheckBox->OnCheckStateChanged.AddDynamic(this, &UPhysicHUDWidget::HandleChallengeCheckBoxChanged);
	if (UHorizontalBoxSlot* CheckSlot = StartModeRow->AddChildToHorizontalBox(StartChallengeCheckBox))
	{
		CheckSlot->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));
		CheckSlot->SetVerticalAlignment(VAlign_Center);
	}
	UTextBlock* StartChallengeLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("StartChallengeLabel"));
	StartChallengeLabel->SetText(FText::FromString(TEXT("🔥 챌린지 모드 (고속 변칙 패턴 + 점수 1.5배)")));
	FSlateFontInfo StartChallengeFont = StartChallengeLabel->GetFont();
	StartChallengeFont.Size = 14;
	StartChallengeLabel->SetFont(StartChallengeFont);
	StartChallengeLabel->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.72f, 0.34f, 1.0f)));
	if (UHorizontalBoxSlot* LabelSlot = StartModeRow->AddChildToHorizontalBox(StartChallengeLabel))
	{
		LabelSlot->SetVerticalAlignment(VAlign_Center);
	}

	StartGameButton = CreateMenuButton(
		StartVBox,
		TEXT("StartGameButton"),
		TEXT("StartGameButtonLabel"),
		FText::FromString(TEXT("▶  GAME START — 게임 시작")),
		FLinearColor(0.10f, 0.76f, 0.52f, 1.0f),
		4.0f);
	if (StartGameButton)
	{
		StartGameButton->OnClicked.AddDynamic(this, &UPhysicHUDWidget::HandleStartGameButtonClicked);
	}

	StartQuitButton = CreateMenuButton(
		StartVBox,
		TEXT("StartQuitButton"),
		TEXT("StartQuitButtonLabel"),
		FText::FromString(TEXT("QUIT GAME — 게임 종료")),
		FLinearColor(0.76f, 0.20f, 0.28f, 1.0f),
		12.0f);
	if (StartQuitButton)
	{
		StartQuitButton->OnClicked.AddDynamic(this, &UPhysicHUDWidget::HandleQuitButtonClicked);
	}

	if (UTextBlock* StartHintText = CreateStyledText(
		StartVBox,
		TEXT("StartHintText"),
		FText::FromString(TEXT("[J] 주먹 격파  |  [K] 발차기 반사  |  [W/Space] 점프  |  [S] 숙이기  |  [Shift] 회피")),
		11,
		FLinearColor(0.72f, 0.82f, 0.96f, 0.90f)))
	{
		StartHintText->SetJustification(ETextJustify::Center);
		if (UVerticalBoxSlot* HintSlot = Cast<UVerticalBoxSlot>(StartHintText->Slot))
		{
			HintSlot->SetPadding(FMargin(0.0f, 16.0f, 0.0f, 0.0f));
		}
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
	ApplyArcadeCardStyle(PauseMenuPanel, FLinearColor(0.04f, 0.06f, 0.14f, 0.96f), FLinearColor(0.32f, 0.92f, 1.0f, 0.88f), 16.0f, 2.5f);
	PauseMenuPanel->SetPadding(FMargin(32.0f, 26.0f));
	PauseMenuPanel->SetClipping(EWidgetClipping::ClipToBounds);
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
	BGMOptionLabel->SetText(FText::FromString(TEXT("[옵션] 아케이드 격투 BGM 재생 (Warrior's Stride)")));
	FSlateFontInfo BGMOptFont = BGMOptionLabel->GetFont();
	BGMOptFont.Size = 14;
	BGMOptionLabel->SetFont(BGMOptFont);
	BGMOptionLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.92f, 0.96f, 1.0f, 1.0f)));
	if (UHorizontalBoxSlot* BGMLabelSlot = BGMOptionRow->AddChildToHorizontalBox(BGMOptionLabel))
	{
		BGMLabelSlot->SetVerticalAlignment(VAlign_Center);
	}

	// [모드] 챌린지 모드 (랜덤 고속 변칙 패턴 + 점수 1.5x 보너스) 체크박스
	UBorder* ChallengeOptionBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ChallengeOptionBorder"));
	ChallengeOptionBorder->SetBrushColor(FLinearColor(0.14f, 0.08f, 0.18f, 0.92f));
	ChallengeOptionBorder->SetPadding(FMargin(14.0f, 9.0f));
	if (UVerticalBoxSlot* ChOptSlot = PauseVBox->AddChildToVerticalBox(ChallengeOptionBorder))
	{
		ChOptSlot->SetPadding(FMargin(0.0f, 8.0f, 0.0f, 0.0f));
	}

	UHorizontalBox* ChallengeOptionRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("ChallengeOptionRow"));
	ChallengeOptionBorder->SetContent(ChallengeOptionRow);

	ChallengeOptionCheckBox = WidgetTree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass(), TEXT("ChallengeOptionCheckBox"));
	ChallengeOptionCheckBox->SetIsChecked(false);
	ChallengeOptionCheckBox->OnCheckStateChanged.AddDynamic(this, &UPhysicHUDWidget::HandleChallengeCheckBoxChanged);
	if (UHorizontalBoxSlot* ChCbSlot = ChallengeOptionRow->AddChildToHorizontalBox(ChallengeOptionCheckBox))
	{
		ChCbSlot->SetPadding(FMargin(0.0f, 0.0f, 12.0f, 0.0f));
		ChCbSlot->SetVerticalAlignment(VAlign_Center);
	}

	UTextBlock* ChallengeOptionLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ChallengeOptionLabel"));
	ChallengeOptionLabel->SetText(FText::FromString(TEXT("[모드] 챌린지 모드 (랜덤 고속 변칙 패턴 + 점수 1.5배)")));
	FSlateFontInfo ChOptFont = ChallengeOptionLabel->GetFont();
	ChOptFont.Size = 14;
	ChallengeOptionLabel->SetFont(ChOptFont);
	ChallengeOptionLabel->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.84f, 0.45f, 1.0f)));
	if (UHorizontalBoxSlot* ChLabelSlot = ChallengeOptionRow->AddChildToHorizontalBox(ChallengeOptionLabel))
	{
		ChLabelSlot->SetVerticalAlignment(VAlign_Center);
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
	NewText->SetAutoWrapText(true);
	FSlateFontInfo FontInfo = NewText->GetFont();
	FontInfo.Size = FontSize;
	FontInfo.OutlineSettings.OutlineSize = 1;
	FontInfo.OutlineSettings.OutlineColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.85f);
	NewText->SetFont(FontInfo);
	NewText->SetShadowOffset(FVector2D(1.5f, 1.5f));
	NewText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.80f));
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

UWidget* UPhysicHUDWidget::GetDefaultStartFocusWidget() const
{
	return StartGameButton.Get();
}

bool UPhysicHUDWidget::IsStartScreenVisible() const
{
	return StartMenuPanel && StartMenuPanel->GetVisibility() == ESlateVisibility::Visible;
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

bool UPhysicHUDWidget::IsUltimateReadyBadgeVisible() const
{
	return UltimateReadyBadgeBorder
		&& (UltimateReadyBadgeBorder->GetVisibility() == ESlateVisibility::Visible
			|| UltimateReadyBadgeBorder->GetVisibility() == ESlateVisibility::SelfHitTestInvisible
			|| UltimateReadyBadgeBorder->GetVisibility() == ESlateVisibility::HitTestInvisible);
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
		const FLinearColor BaseBg(0.04f, 0.06f, 0.14f, 0.88f);
		const FLinearColor HealBg(0.08f, 0.34f, 0.22f, 0.95f);
		const FLinearColor BaseOutline(0.95f, 0.30f, 0.42f, 0.80f);
		const FLinearColor HealOutline(0.32f, 1.0f, 0.62f, 0.98f);
		const float Blend = HealAlpha * (0.55f + 0.45f * HealPulse);
		ApplyArcadeCardStyle(LeftPanelBorder, FMath::Lerp(BaseBg, HealBg, Blend), FMath::Lerp(BaseOutline, HealOutline, Blend), 12.0f, 2.0f);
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
				HealSlot->SetPosition(FVector2D(506.0f, 30.0f - FloatUp));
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
		const FString ModeBadge = GS->IsChallengeMode() ? TEXT(" [🔥 CHALLENGE 1.5x]") : TEXT("");
		const FString BossBadge = GS->IsBossWave() ? TEXT(" [🚨 BOSS WAVE]") : TEXT("");
		WaveAndSpeedText->SetText(FText::FromString(FString::Printf(
			TEXT("WAVE %d%s%s | x%.2f | %s"),
			GS->GetStageWaveNumber(),
			*ModeBadge,
			*BossBadge,
			GS->GetScrollSpeedMultiplier(),
			*GS->GetActivePerkSummary()
		)));
	}

	if (ScoreText)
	{
		ScoreText->SetText(FText::FromString(APhysicGameState::FormatCompactScore(GS->GetCurrentScore())));
	}

	if (HighScoreText)
	{
		HighScoreText->SetText(FText::FromString(FString::Printf(TEXT("BEST %s"), *APhysicGameState::FormatCompactScore(GS->GetHighScore()))));
	}

	if (ComboText)
	{
		ComboText->SetText(FText::FromString(FString::Printf(
			TEXT("COMBO %d HIT  (MAX %d)"),
			GS->GetCurrentCombo(),
			GS->GetMaxCombo()
		)));
	}

	if (ChainRecordText)
	{
		ChainRecordText->SetText(FText::FromString(FString::Printf(
			TEXT("MAX CHAIN %d  •  SMASHED %d"),
			GS->GetMaxChainRecord(),
			GS->GetTotalObjectsSmashed()
		)));
	}

	if (PlayTimeText)
	{
		PlayTimeText->SetText(FText::FromString(FString::Printf(
			TEXT("TIME %s"),
			*APhysicGameState::FormatPlayTime(GS->GetElapsedSurvivalTime())
		)));
	}

	const APhysicPlayerCharacter* UltPlayerChar = GetOwningPlayer() ? Cast<APhysicPlayerCharacter>(GetOwningPlayer()->GetPawn()) : nullptr;
	const bool bUltReady = UltPlayerChar && UltPlayerChar->IsUltimateReady();
	const float UltCooldownRem = UltPlayerChar ? UltPlayerChar->GetUltimateCooldownRemaining() : 0.0f;
	const float RealPulse = 0.5f + 0.5f * FMath::Sin(static_cast<float>(World->GetRealTimeSeconds()) * 9.0f);

	if (UltimateReadyBadgeBorder && UltimateReadyBadgeText)
	{
		if (bUltReady)
		{
			UltimateReadyBadgeBorder->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			const FLinearColor BgA(0.03f, 0.14f, 0.26f, 0.94f);
			const FLinearColor BgB(0.08f, 0.28f, 0.46f, 0.98f);
			const FLinearColor OutA(0.20f, 0.88f, 1.0f, 0.85f);
			const FLinearColor OutB(1.0f, 0.94f, 0.35f, 1.0f);
			ApplyArcadeCardStyle(
				UltimateReadyBadgeBorder,
				FMath::Lerp(BgA, BgB, RealPulse),
				FMath::Lerp(OutA, OutB, RealPulse),
				14.0f,
				2.5f);
			UltimateReadyBadgeText->SetColorAndOpacity(FSlateColor(FMath::Lerp(
				FLinearColor(0.45f, 0.96f, 1.0f, 1.0f),
				FLinearColor(1.0f, 0.98f, 0.72f, 1.0f),
				RealPulse)));
			const float BadgeScale = 1.0f + 0.045f * RealPulse;
			UltimateReadyBadgeBorder->SetRenderScale(FVector2D(BadgeScale, BadgeScale));
		}
		else
		{
			UltimateReadyBadgeBorder->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	if (FeverLabelText && FeverBar)
	{
		if (GS->IsFeverActive())
		{
			FeverLabelText->SetText(FText::FromString(FString::Printf(
				TEXT("★ FEVER TIME ACTIVE! FREE SMASH ALL! (%.1fs)  |  ⚡ 필살기 [Q/L] 무료 발사! ★"),
				GS->GetFeverRemainingTime()
			)));
			FeverBar->SetPercent(GS->GetFeverPercent());
			FeverBar->SetFillColorAndOpacity(FLinearColor(1.0f, 0.92f, 0.25f, 1.0f));
			if (BottomBarBorder)
			{
				ApplyArcadeCardStyle(BottomBarBorder, FLinearColor(0.14f, 0.09f, 0.02f, 0.94f), FLinearColor(1.0f, 0.92f, 0.28f, 0.98f), 12.0f, 2.5f);
			}
		}
		else if (bUltReady)
		{
			FeverLabelText->SetText(FText::FromString(FString::Printf(
				TEXT("FEVER GAUGE: %d%%  |  ⚡ 필살기(파동권) [Q / L] 사용 가능! ⚡"),
				FMath::RoundToInt(GS->GetFeverPercent() * 100.0f)
			)));
			FeverBar->SetPercent(GS->GetFeverPercent());
			FeverBar->SetFillColorAndOpacity(FMath::Lerp(
				FLinearColor(0.18f, 0.88f, 1.0f, 1.0f),
				FLinearColor(0.68f, 0.98f, 1.0f, 1.0f),
				RealPulse));
			if (BottomBarBorder)
			{
				ApplyArcadeCardStyle(
					BottomBarBorder,
					FLinearColor(0.03f, 0.09f, 0.18f, 0.92f),
					FMath::Lerp(FLinearColor(0.22f, 0.86f, 1.0f, 0.88f), FLinearColor(1.0f, 0.92f, 0.35f, 0.96f), RealPulse),
					12.0f,
					2.5f);
			}
		}
		else
		{
			const FString CooldownSuffix = (UltCooldownRem > 0.05f && GS->GetFeverPercent() >= 0.50f)
				? FString::Printf(TEXT("  |  ⏳ 필살기 쿨다운 (%.1fs)"), UltCooldownRem)
				: TEXT("  (50% 이상 시 필살기 [Q/L] 활성화)");
			FeverLabelText->SetText(FText::FromString(FString::Printf(
				TEXT("FEVER GAUGE: %d%%%s"),
				FMath::RoundToInt(GS->GetFeverPercent() * 100.0f),
				*CooldownSuffix
			)));
			FeverBar->SetPercent(GS->GetFeverPercent());
			FeverBar->SetFillColorAndOpacity(FLinearColor(0.95f, 0.65f, 0.12f, 1.0f));
			if (BottomBarBorder)
			{
				ApplyArcadeCardStyle(BottomBarBorder, FLinearColor(0.03f, 0.05f, 0.12f, 0.88f), FLinearColor(0.95f, 0.68f, 0.16f, 0.75f), 12.0f, 2.0f);
			}
		}
	}

	if (FeedbackBannerBorder && FeedbackBannerText)
	{
		const FText FeedbackTxt = GS->GetFeedbackText();
		if (FeedbackTxt.IsEmpty())
		{
			FeedbackBannerBorder->SetVisibility(ESlateVisibility::Collapsed);
		}
		else
		{
			FeedbackBannerBorder->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			FeedbackBannerText->SetText(FeedbackTxt);
			const FLinearColor BannerColor = GS->GetFeedbackColor();
			FeedbackBannerText->SetColorAndOpacity(FSlateColor(BannerColor));
			ApplyArcadeCardStyle(
				FeedbackBannerBorder,
				FLinearColor(0.04f, 0.07f, 0.16f, 0.92f),
				FLinearColor(BannerColor.R, BannerColor.G, BannerColor.B, 0.85f),
				14.0f,
				2.0f);
		}
	}

	// =========================================================================
	// 시작 대기 타이틀 화면 표시 (실행 직후 [게임 시작] 버튼을 누르기 전까지 노출)
	// =========================================================================
	const bool bWaitingToStart = GS->IsWaitingToStart();
	const ESlateVisibility StartVis = bWaitingToStart ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
	if (StartOverlay)
	{
		StartOverlay->SetVisibility(StartVis);
	}
	if (StartMenuPanel)
	{
		StartMenuPanel->SetVisibility(StartVis);
		if (bWaitingToStart)
		{
			if (StartBestRecordText)
			{
				StartBestRecordText->SetText(FText::FromString(FString::Printf(
					TEXT("BEST SCORE: %s  |  MAX COMBO: %d  |  MAX CHAIN: %d"),
					*APhysicGameState::FormatCompactScore(GS->GetHighScore()),
					GS->GetMaxCombo(),
					GS->GetMaxChainRecord()
				)));
			}
			if (StartChallengeCheckBox)
			{
				const bool bWantChallenge = GS->IsChallengeMode();
				if (StartChallengeCheckBox->IsChecked() != bWantChallenge)
				{
					StartChallengeCheckBox->SetIsChecked(bWantChallenge);
				}
			}
		}
	}

	// =========================================================================
	// 1회성 인터랙티브 튜토리얼 일시정지 팝업: 컨트롤러가 최초 조우로 일시정지했을 때만 표시 (평상시 숨김)
	// =========================================================================
	const APhysicPlayerController* PC = Cast<APhysicPlayerController>(GetOwningPlayer());
	const bool bPauseOpen = PC && PC->IsPauseMenuOpen();
	if (TutorialPopupBorder && TutorialTitleText && TutorialKeyText)
	{
		if (PC && PC->IsTutorialPopupActive() && !bWaitingToStart && !bPauseOpen && !GS->IsGameOver())
		{
			TutorialPopupBorder->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			ApplyArcadeCardStyle(
				TutorialPopupBorder,
				PC->GetActiveTutorialBgColor(),
				PC->GetActiveTutorialTitleColor(),
				14.0f,
				2.5f);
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
					TEXT("RANK [ %s ]  |  Final Score: %s  (Saved Best: %s)\nMode: %s  |  Play Time: %s  |  Reached Wave: %d\nMax Combo: %d HIT  |  Max Bowling Chain: %d\nCareer Smashed: %d"),
					*GS->GetRankGrade(),
					*APhysicGameState::FormatCompactScore(GS->GetCurrentScore()),
					*APhysicGameState::FormatCompactScore(GS->GetHighScore()),
					GS->IsChallengeMode() ? TEXT("CHALLENGE (1.5x)") : TEXT("STANDARD"),
					*APhysicGameState::FormatPlayTime(GS->GetElapsedSurvivalTime()),
					GS->GetStageWaveNumber(),
					GS->GetMaxCombo(),
					GS->GetMaxChainRecord(),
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
					TEXT("WAVE %d  |  SCORE: %s  |  TIME: %s\nHP: %d / %d  |  COMBO: %d (MAX %d)  |  %s"),
					GS->GetStageWaveNumber(),
					*APhysicGameState::FormatCompactScore(GS->GetCurrentScore()),
					*APhysicGameState::FormatPlayTime(GS->GetElapsedSurvivalTime()),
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
			if (ChallengeOptionCheckBox)
			{
				const bool bWantChallenge = GS->IsChallengeMode();
				if (ChallengeOptionCheckBox->IsChecked() != bWantChallenge)
				{
					ChallengeOptionCheckBox->SetIsChecked(bWantChallenge);
				}
			}
		}
	}
}

void UPhysicHUDWidget::HandleStartGameButtonClicked()
{
	if (APhysicPlayerController* PC = Cast<APhysicPlayerController>(GetOwningPlayer()))
	{
		PC->RequestStartGame();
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

void UPhysicHUDWidget::HandleChallengeCheckBoxChanged(bool bIsChecked)
{
	if (UWorld* World = GetWorld())
	{
		if (APhysicGameState* GS = World->GetGameState<APhysicGameState>())
		{
			GS->SetChallengeMode(bIsChecked);
			RefreshHUD();
		}
	}
}

void UPhysicHUDWidget::HandleQuitButtonClicked()
{
	if (APhysicPlayerController* PC = Cast<APhysicPlayerController>(GetOwningPlayer()))
	{
		PC->RequestQuitGame();
	}
}
