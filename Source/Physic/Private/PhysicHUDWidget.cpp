#include "PhysicHUDWidget.h"
#include "PhysicGameState.h"
#include "PhysicPlayerCharacter.h"
#include "PhysicAbilitySystemComponent.h"
#include "PhysicPlayerController.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/ProgressBar.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Engine/World.h"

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
		FText::FromString(TEXT("[J/Z/좌클릭] 주먹(상자·보스외피)  |  [K/X/우클릭] 발차기(드럼통·코어 볼링반사!)  |  [Q/L/휠클릭] 필살기  |  [W/Space] 점프  |  [S] 숙이기  |  [Shift/A] 회피  |  [Tab/F1] AI 자동시연")),
		11,
		FLinearColor(0.75f, 0.84f, 0.96f, 1.0f)
	);

	// =========================================================================
	// 5. 화면 정중앙: 게임오버 결과 및 즉시 재시작 모달 창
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
		ModalSlot->SetSize(FVector2D(520.0f, 270.0f));
	}

	UVerticalBox* ModalVBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ModalVBox"));
	GameOverPanel->SetContent(ModalVBox);

	CreateStyledText(ModalVBox, TEXT("GameOverTitle"), FText::FromString(TEXT("ROUND OVER — PHYSIC SMASHER")), 24, FLinearColor(1.0f, 0.32f, 0.40f, 1.0f));
	GameOverSummaryText = CreateStyledText(ModalVBox, TEXT("GameOverSummaryText"), FText::FromString(TEXT("")), 16, FLinearColor(0.92f, 0.95f, 1.0f, 1.0f));

	RestartButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("RestartButton"));
	RestartButton->SetBackgroundColor(FLinearColor(0.15f, 0.68f, 1.0f, 1.0f));
	RestartButton->OnClicked.AddDynamic(this, &UPhysicHUDWidget::HandleRestartButtonClicked);
	if (UVerticalBoxSlot* BtnSlot = ModalVBox->AddChildToVerticalBox(RestartButton))
	{
		BtnSlot->SetPadding(FMargin(0.0f, 16.0f, 0.0f, 0.0f));
	}

	UTextBlock* BtnLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("BtnLabel"));
	BtnLabel->SetText(FText::FromString(TEXT("PLAY AGAIN ([R] 또는 [Enter] 키)")));
	BtnLabel->SetJustification(ETextJustify::Center);
	FSlateFontInfo BtnFont = BtnLabel->GetFont();
	BtnFont.Size = 17;
	BtnLabel->SetFont(BtnFont);
	BtnLabel->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	RestartButton->SetContent(BtnLabel);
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
}

void UPhysicHUDWidget::HandleRestartButtonClicked()
{
	if (APhysicPlayerController* PC = Cast<APhysicPlayerController>(GetOwningPlayer()))
	{
		PC->RequestRestartRound();
	}
}
