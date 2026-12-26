#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "PhysicPlayerController.h"
#include "PhysicHUDWidget.h"
#include "PhysicGameState.h"
#include "PhysicPlayerCharacter.h"
#include "PhysicSpriteFactory.h"
#include "PhysicAudioSynth.h"
#include "PaperFlipbook.h"
#include "PaperFlipbookComponent.h"
#include "PaperSprite.h"
#include "Engine/World.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"

#if WITH_DEV_AUTOMATION_TESTS

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FVerifyPhysicPauseMenuCommand, FAutomationTestBase*, Test);

bool FVerifyPhysicPauseMenuCommand::Update()
{
	UWorld* World = AutomationCommon::GetAnyGameWorld();
	if (!World)
	{
		if (Test)
		{
			Test->AddError(TEXT("Game world was not available after opening /Engine/Maps/Entry."));
		}
		return true;
	}

	APhysicPlayerController* PC = Cast<APhysicPlayerController>(UGameplayStatics::GetPlayerController(World, 0));
	if (!PC)
	{
		if (Test)
		{
			Test->AddError(TEXT("APhysicPlayerController not found in world."));
		}
		return true;
	}

	UPhysicHUDWidget* HUD = PC->GetHUDWidget();
	APhysicGameState* GS = World->GetGameState<APhysicGameState>();
	APhysicPlayerCharacter* PlayerChar = Cast<APhysicPlayerCharacter>(PC->GetPawn());

	if (!Test)
	{
		return true;
	}

	Test->TestNotNull(TEXT("HUDWidget created"), HUD);
	Test->TestNotNull(TEXT("PhysicGameState present"), GS);
	Test->TestNotNull(TEXT("PhysicPlayerCharacter possessed"), PlayerChar);
	if (!HUD || !GS || !PlayerChar)
	{
		return true;
	}

	if (UPaperFlipbookComponent* SpriteComp = PlayerChar->GetSprite())
	{
		const float SpriteCenterWorldZ = SpriteComp->GetComponentLocation().Z;
		const float FootOutlineBottomWorldZ = SpriteCenterWorldZ + 115.0f - (125.0f / 128.0f) * 230.0f;
		Test->TestTrue(TEXT("Grounded character feet touch floor top rail (World Z ~ 0)"),
			FootOutlineBottomWorldZ <= 0.5f && FootOutlineBottomWorldZ >= -2.5f);
	}

	// 0. 실행 직후 시작 대기 화면(타이틀) 검증: 바로 게임이 시작되지 않고 [게임 시작] 버튼을 눌러야 시작
	HUD->RefreshHUD();
	Test->TestTrue(TEXT("Game launches in waiting-to-start title screen"), GS->IsWaitingToStart());
	Test->TestTrue(TEXT("Start screen overlay is visible on launch"), HUD->IsStartScreenVisible());
	Test->TestNotNull(TEXT("StartGameButton available as default focus target"), HUD->GetDefaultStartFocusWidget());
	Test->TestEqual(TEXT("PlayTime remains 0 while waiting on start screen"), GS->GetElapsedSurvivalTime(), 0.0f);

	// [게임 시작] 버튼 클릭 시뮬레이션 -> 타이틀 닫히고 게임 시작
	PC->RequestStartGame();
	HUD->RefreshHUD();
	Test->TestFalse(TEXT("Game exits waiting-to-start after pressing Start"), GS->IsWaitingToStart());
	Test->TestFalse(TEXT("Start screen hides after pressing Start"), HUD->IsStartScreenVisible());

	// 1. 초기 상태: 일시정지 메뉴 닫힘 & 평상시 튜토리얼 팝업 미노출 (단독 실행 부팅 중 먼저 발동된 경우 정리 후 검증)
	if (PC->IsTutorialPopupActive())
	{
		PC->DismissTutorialPopup(false);
	}
	PC->ResetTutorialHistory();
	HUD->RefreshHUD();
	Test->TestFalse(TEXT("Initial pause menu is closed"), PC->IsPauseMenuOpen());
	Test->TestFalse(TEXT("Initial world is unpaused"), PC->IsPaused());
	Test->TestFalse(TEXT("Initial HUD pause menu hidden"), HUD->IsPauseMenuVisible());
	Test->TestFalse(TEXT("Tutorial popup is hidden by default until first encounter"), HUD->IsTutorialPopupVisible());

	// 1b. 1회성 인터랙티브 튜토리얼 팝업 + 숙련자 옵션 체크박스 검증
	const bool bOrigTutorialEnabled = GS->IsTutorialPopupsEnabled();
	HUD->SetTutorialOptionCheckedForTest(true);
	PC->ResetTutorialHistory();
	Test->TestTrue(TEXT("Tutorial checkbox is checked when enabled"), HUD->IsTutorialOptionChecked());
	Test->TestTrue(TEXT("First PunchOnly tutorial triggers pause popup"),
		PC->TriggerTutorialPopupForWeakness(EObjectWeakness::PunchOnly, EFlightLane::Mid));
	Test->TestTrue(TEXT("Controller reports tutorial paused"), PC->IsTutorialPopupActive());
	Test->TestTrue(TEXT("World pauses during tutorial popup"), PC->IsPaused());
	Test->TestTrue(TEXT("HUD displays tutorial popup while paused"), HUD->IsTutorialPopupVisible());
	Test->TestTrue(TEXT("Tutorial popup displays Punch key prompt"), HUD->GetTutorialPopupText().Contains(TEXT("[J")));

	Test->TestTrue(TEXT("Pressing J key dismisses PunchOnly tutorial while paused"), PC->HandleTutorialKeyInput(EKeys::J));
	Test->TestFalse(TEXT("Tutorial popup closes on J key"), PC->IsTutorialPopupActive());
	Test->TestFalse(TEXT("World resumes after J key"), PC->IsPaused());
	Test->TestFalse(TEXT("HUD hides tutorial popup after J key"), HUD->IsTutorialPopupVisible());
	Test->TestFalse(TEXT("Same tutorial type does NOT trigger a second time"),
		PC->TriggerTutorialPopupForWeakness(EObjectWeakness::PunchOnly, EFlightLane::Mid));

	// 숙련자 체크박스 해제 시 아직 안 본 유형(KickOnly)도 팝업이 뜨지 않음
	HUD->SetTutorialOptionCheckedForTest(false);
	Test->TestFalse(TEXT("Tutorial option disabled via checkbox"), GS->IsTutorialPopupsEnabled());
	Test->TestFalse(TEXT("Disabled tutorial option blocks unseen KickOnly popup"),
		PC->TriggerTutorialPopupForWeakness(EObjectWeakness::KickOnly, EFlightLane::Mid));
	HUD->SetTutorialOptionCheckedForTest(bOrigTutorialEnabled);

	// 2. [ESC] 입력(TogglePauseMenu) -> 일시정지 메뉴 열림 & 월드 일시정지 & 커서/포커스 위젯 활성화
	PC->TogglePauseMenu();
	Test->TestTrue(TEXT("Pause menu opens on TogglePauseMenu"), PC->IsPauseMenuOpen());
	Test->TestTrue(TEXT("World is paused while pause menu open"), PC->IsPaused());
	Test->TestTrue(TEXT("Mouse cursor is shown while paused"), PC->ShouldShowMouseCursor());
	Test->TestTrue(TEXT("HUD pause menu becomes visible"), HUD->IsPauseMenuVisible());
	Test->TestNotNull(TEXT("ResumeButton available as default focus target"), HUD->GetDefaultPauseFocusWidget());

	// 3. 메뉴 내 AI 자동 시연 토글 검증 후 원상 복구
	const bool bInitialDemo = PlayerChar->IsAutoDemoMode();
	PC->ToggleAutoDemoFromMenu();
	Test->TestEqual(TEXT("AI Demo toggled from pause menu"), PlayerChar->IsAutoDemoMode(), !bInitialDemo);
	PC->ToggleAutoDemoFromMenu();
	Test->TestEqual(TEXT("AI Demo restored from pause menu"), PlayerChar->IsAutoDemoMode(), bInitialDemo);

	// 4. [ESC] UI PreviewKeyDown으로 Resume (일시정지 해제) 검증
	const FKeyEvent EscapeKeyEvent(EKeys::Escape, FModifierKeysState(), 0, false, 0, 0);
	const FReply EscReply = HUD->NativeOnPreviewKeyDown(FGeometry(), EscapeKeyEvent);
	Test->TestTrue(TEXT("HUD handles ESC key to resume when pause menu open"), EscReply.IsEventHandled());
	Test->TestFalse(TEXT("Pause menu closes after ESC resume"), PC->IsPauseMenuOpen());
	Test->TestFalse(TEXT("World unpauses after ESC resume"), PC->IsPaused());
	Test->TestFalse(TEXT("HUD pause menu collapses after ESC resume"), HUD->IsPauseMenuVisible());

	// 5. 일시정지 메뉴에서 [다시 시작(Restart)] 시 점수/웨이브 초기화 및 일시정지 자동 해제 검증
	GS->RegisterSuccessfulHit(250, EHitJudgement::Perfect, EAttackType::Punch, false);
	Test->TestTrue(TEXT("Score incremented before restart test"), GS->GetCurrentScore() > 0);
	PC->TogglePauseMenu();
	Test->TestTrue(TEXT("Pause menu reopened before restart test"), PC->IsPauseMenuOpen());
	PC->RequestRestartRound();
	Test->TestFalse(TEXT("Pause menu closes cleanly on Restart"), PC->IsPauseMenuOpen());
	Test->TestFalse(TEXT("World unpauses cleanly on Restart"), PC->IsPaused());
	Test->TestEqual(TEXT("Score resets to 0 on Restart"), GS->GetCurrentScore(), 0);
	Test->TestEqual(TEXT("Wave resets to 1 on Restart"), GS->GetStageWaveNumber(), 1);
	Test->TestEqual(TEXT("Player HP resets to balanced 6"), GS->GetPlayerHP(), 6);
	Test->TestEqual(TEXT("Player Max HP is balanced 6"), GS->GetMaxPlayerHP(), 6);

	// 6. 아케이드 골든 밸런스 검증: 1타 PERFECT(+7.5%) + 3연쇄 점감(+13.05%) = ~20.5% 피버 & 필살기(bGrantFever=false) 자가 충전 방지
	Test->TestEqual(TEXT("Initial Fever gauge is 0%"), GS->GetFeverPercent(), 0.0f);
	Test->TestFalse(TEXT("Initial Fever is not active"), GS->IsFeverActive());
	GS->RegisterSuccessfulHit(100, EHitJudgement::Perfect, EAttackType::Kick, true);
	GS->RegisterChainDestruction(1, 100);
	GS->RegisterChainDestruction(2, 100);
	GS->RegisterChainDestruction(3, 100);
	Test->TestFalse(TEXT("Fever does not instantly pop on single 3-chain kick"), GS->IsFeverActive());
	Test->TestTrue(TEXT("Fever gauge fills steadily with diminishing chain returns (~20.5%)"), GS->GetFeverPercent() >= 0.17f && GS->GetFeverPercent() <= 0.24f);

	// 6a. 저스트 회피 -> 반격 크리티컬 2배 버프 검증
	GS->RegisterJustDodge();
	Test->TestTrue(TEXT("Just Dodge activates Counter Crit 2x buff"), GS->IsCounterCritReady());
	GS->RegisterSuccessfulHit(100, EHitJudgement::Good, EAttackType::Punch, false, false);
	Test->TestFalse(TEXT("Counter Crit 2x buff is consumed on next hit"), GS->IsCounterCritReady());

	const float FeverBeforeUltHit = GS->GetFeverPercent();
	GS->RegisterSuccessfulHit(200, EHitJudgement::Perfect, EAttackType::Punch, false, false);
	Test->TestEqual(TEXT("Ultimate blast does not self-refill Fever gauge"), GS->GetFeverPercent(), FeverBeforeUltHit);

	// 6b. 필살기 사용 가능(피버 50% 이상) 시각 배지 활성화 검증
	HUD->RefreshHUD();
	Test->TestFalse(TEXT("Ultimate ready badge hidden below 50% fever"), HUD->IsUltimateReadyBadgeVisible());
	GS->AddFeverGauge(30.0f); // ~31.5% + 30% = ~61.5% (>= 50%)
	HUD->RefreshHUD();
	Test->TestTrue(TEXT("Character reports ultimate ready at >= 50% fever"), PlayerChar->IsUltimateReady());
	Test->TestTrue(TEXT("Ultimate ready HUD badge displays at >= 50% fever"), HUD->IsUltimateReadyBadgeVisible());

	// 7. 하트(HP) 회복 시각 이펙트 검증: 피격 후 회복 시 하트 회복 글로우/배지 이펙트 자동 활성화
	GS->ApplyPlayerDamage(1, FText::FromString(TEXT("Test Damage")));
	HUD->RefreshHUD();
	GS->RestorePlayerHealth(1);
	HUD->RefreshHUD();
	Test->TestTrue(TEXT("Heart heal visual effect activates when HP increases"), HUD->IsHealEffectActive());

	// 8. 일시정지 메뉴 BGM ON/OFF 체크박스 옵션 동기화 검증 후 원상 복구
	const bool bOrigBGMEnabled = GS->IsBGMEnabled();
	HUD->SetBGMOptionCheckedForTest(false);
	Test->TestFalse(TEXT("BGM disabled via pause menu checkbox"), GS->IsBGMEnabled());
	HUD->SetBGMOptionCheckedForTest(true);
	Test->TestTrue(TEXT("BGM re-enabled via pause menu checkbox"), GS->IsBGMEnabled());
	HUD->SetBGMOptionCheckedForTest(bOrigBGMEnabled);

	// 9. 점수 K / M / B 축약 포맷터 검증
	Test->TestEqual(TEXT("Score < 1000 stays integer"), APhysicGameState::FormatCompactScore(950), FString(TEXT("950")));
	Test->TestEqual(TEXT("Score 1000 formats as 1K"), APhysicGameState::FormatCompactScore(1000), FString(TEXT("1K")));
	Test->TestEqual(TEXT("Score 1500 formats as 1.5K"), APhysicGameState::FormatCompactScore(1500), FString(TEXT("1.5K")));
	Test->TestEqual(TEXT("Score 12340 formats as 12.3K"), APhysicGameState::FormatCompactScore(12340), FString(TEXT("12.3K")));
	Test->TestEqual(TEXT("Score 999950 promotes to 1M"), APhysicGameState::FormatCompactScore(999950), FString(TEXT("1M")));
	Test->TestEqual(TEXT("Score 2350000 formats as 2.35M"), APhysicGameState::FormatCompactScore(2350000), FString(TEXT("2.35M")));
	Test->TestEqual(TEXT("Score 12400000 formats as 12.4M"), APhysicGameState::FormatCompactScore(12400000), FString(TEXT("12.4M")));

	// 10. 플레이 타임 포맷터 검증
	Test->TestEqual(TEXT("PlayTime 0s formats as 00:00"), APhysicGameState::FormatPlayTime(0.0f), FString(TEXT("00:00")));
	Test->TestEqual(TEXT("PlayTime 5.9s formats as 00:05"), APhysicGameState::FormatPlayTime(5.9f), FString(TEXT("00:05")));
	Test->TestEqual(TEXT("PlayTime 65s formats as 01:05"), APhysicGameState::FormatPlayTime(65.0f), FString(TEXT("01:05")));
	Test->TestEqual(TEXT("PlayTime 3661s formats as 1:01:01"), APhysicGameState::FormatPlayTime(3661.0f), FString(TEXT("1:01:01")));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPhysicPauseMenuFlowTest,
	"Physic.UI.PauseMenuFlow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPhysicPauseMenuFlowTest::RunTest(const FString& Parameters)
{
	if (!AutomationOpenMap(TEXT("/Engine/Maps/Entry")))
	{
		AddError(TEXT("Failed to open /Engine/Maps/Entry for pause menu verification."));
		return false;
	}

	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.25f));
	ADD_LATENT_AUTOMATION_COMMAND(FVerifyPhysicPauseMenuCommand(this));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPhysicCharacterSpriteV3Test,
	"Physic.Art.CharacterSpriteV3",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPhysicCharacterSpriteV3Test::RunTest(const FString& Parameters)
{
	struct FFlipbookSpec
	{
		ECharacterStance Stance;
		bool bIsAttacking;
		EAttackType AttackType;
		float ExpectedFps;
	};

	const FFlipbookSpec Specs[] = {
		{ ECharacterStance::Standing,  false, EAttackType::Punch, 10.0f },
		{ ECharacterStance::Jumping,   false, EAttackType::Punch, 11.0f },
		{ ECharacterStance::Crouching, false, EAttackType::Punch, 11.0f },
		{ ECharacterStance::Dodging,   false, EAttackType::Punch, 11.0f },
		{ ECharacterStance::Stunned,   false, EAttackType::Punch, 11.0f },
		{ ECharacterStance::Standing,  true,  EAttackType::Punch, 16.0f },
		{ ECharacterStance::Standing,  true,  EAttackType::Kick,  16.0f },
		{ ECharacterStance::Crouching, true,  EAttackType::Punch, 16.0f },
		{ ECharacterStance::Jumping,   true,  EAttackType::Kick,  16.0f }
	};

	for (const FFlipbookSpec& Spec : Specs)
	{
		UPaperFlipbook* FB = UPhysicSpriteFactory::GetCharacterFlipbook(Spec.Stance, Spec.bIsAttacking, Spec.AttackType);
		TestNotNull(TEXT("Character V3 flipbook created"), FB);
		if (!FB)
		{
			continue;
		}

		TestTrue(TEXT("Flipbook uses V4 Illustrated cache key"), FB->GetName().StartsWith(TEXT("FB_Char_Illust_V4_")));
		TestEqual(TEXT("Flipbook keyframe count is 4"), FB->GetNumKeyFrames(), 4);
		TestEqual(TEXT("Flipbook FPS matches spec"), FB->GetFramesPerSecond(), Spec.ExpectedFps);

		for (int32 FrameIdx = 0; FrameIdx < 4; ++FrameIdx)
		{
			UPaperSprite* FrameSprite = FB->GetSpriteAtFrame(FrameIdx);
			TestNotNull(TEXT("Flipbook frame sprite is valid"), FrameSprite);
			if (FrameSprite)
			{
				TestTrue(TEXT("Sprite uses V4 Illustrated cache key"), FrameSprite->GetName().StartsWith(TEXT("Spr_Char_Illust_V4_")));
				TestEqual(TEXT("Sprite has 6 baked render vertices"), FrameSprite->BakedRenderData.Num(), 6);
				TestTrue(TEXT("Illustrated sprite loaded at 256x256 HD resolution"),
					FrameSprite->GetSourceSize().X >= 256.0f && FrameSprite->GetSourceSize().Y >= 256.0f);
			}
		}
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPhysicFlyingObjectSpritesV2Test,
	"Physic.Art.FlyingObjectSpritesV2",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPhysicFlyingObjectSpritesV2Test::RunTest(const FString& Parameters)
{
	const EObjectWeakness Weaknesses[] = {
		EObjectWeakness::PunchOnly,
		EObjectWeakness::KickOnly,
		EObjectWeakness::FreeHit,
		EObjectWeakness::BossArmored,
		EObjectWeakness::HazardUnbreakable
	};

	for (EObjectWeakness Weakness : Weaknesses)
	{
		UPaperSprite* ObjSprite = UPhysicSpriteFactory::GetFlyingObjectSprite(Weakness);
		TestNotNull(TEXT("Flying object V2 sprite created"), ObjSprite);
		if (ObjSprite)
		{
			TestTrue(TEXT("Flying object uses V2 cache key"), ObjSprite->GetName().StartsWith(TEXT("Spr_FlyingObj_V2_")));
			TestEqual(TEXT("Flying object has 6 baked render vertices"), ObjSprite->BakedRenderData.Num(), 6);
		}
	}

	UPaperSprite* PunchSlash = UPhysicSpriteFactory::GetAttackSlashSprite(EAttackType::Punch);
	UPaperSprite* KickSlash = UPhysicSpriteFactory::GetAttackSlashSprite(EAttackType::Kick);
	UPaperSprite* AuraRing = UPhysicSpriteFactory::GetAuraRingSprite(54.0f);
	TestNotNull(TEXT("Punch slash V2 sprite created"), PunchSlash);
	TestNotNull(TEXT("Kick slash V2 sprite created"), KickSlash);
	TestNotNull(TEXT("Aura ring V2 sprite created"), AuraRing);

	for (int32 Variant = 0; Variant < 4; ++Variant)
	{
		UPaperSprite* Frag = UPhysicSpriteFactory::GetFragmentSprite(Variant);
		TestNotNull(TEXT("Fragment V2 sprite created"), Frag);
		if (Frag)
		{
			TestEqual(TEXT("Fragment has 6 baked render vertices"), Frag->BakedRenderData.Num(), 6);
		}
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPhysicBGMProceduralSynthTest,
	"Physic.Audio.BGMProceduralSynth",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPhysicBGMProceduralSynthTest::RunTest(const FString& Parameters)
{
	int32 SampleRate = 0;
	const TArray<int16>& PCM = UPhysicAudioSynth::GetOrBuildBGMLoopPCM(SampleRate);

	TestEqual(TEXT("BGM sample rate is 22050 Hz"), SampleRate, 22050);
	TestEqual(TEXT("BGM 32-bar 132 BPM loop has exact integer-step sample count (1283072 samples)"), PCM.Num(), 1283072);

	if (PCM.Num() > 0)
	{
		double SumSq = 0.0;
		int32 MaxAbs = 0;
		for (int16 Sample : PCM)
		{
			const double Norm = static_cast<double>(Sample) / 32768.0;
			SumSq += Norm * Norm;
			MaxAbs = FMath::Max(MaxAbs, FMath::Abs(static_cast<int32>(Sample)));
		}
		const double RMS = FMath::Sqrt(SumSq / static_cast<double>(PCM.Num()));
		const int32 LoopSeamDelta = FMath::Abs(static_cast<int32>(PCM[0]) - static_cast<int32>(PCM.Last()));
		TestTrue(TEXT("BGM RMS energy is musical and non-fatiguing (0.04 ~ 0.45)"), RMS >= 0.04 && RMS <= 0.45);
		TestTrue(TEXT("BGM peak avoids digital hard clipping (< 32000)"), MaxAbs > 3000 && MaxAbs < 32000);
		TestTrue(TEXT("BGM loop seam is continuous without click/pop (< 2500)"), LoopSeamDelta < 2500);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
