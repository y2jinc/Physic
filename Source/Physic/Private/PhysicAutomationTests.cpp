#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "PhysicPlayerController.h"
#include "PhysicHUDWidget.h"
#include "PhysicGameState.h"
#include "PhysicPlayerCharacter.h"
#include "PhysicSpriteFactory.h"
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

	// 1. 초기 상태: 일시정지 메뉴 닫힘 & 게임 진행 중 & Wave 1 튜토리얼 팝업 활성화
	HUD->RefreshHUD();
	Test->TestFalse(TEXT("Initial pause menu is closed"), PC->IsPauseMenuOpen());
	Test->TestFalse(TEXT("Initial world is unpaused"), PC->IsPaused());
	Test->TestFalse(TEXT("Initial HUD pause menu hidden"), HUD->IsPauseMenuVisible());
	Test->TestTrue(TEXT("Wave 1 tutorial popup is visible on start"), HUD->IsTutorialPopupVisible());
	const FString TutText = HUD->GetTutorialPopupText();
	Test->TestTrue(TEXT("Tutorial popup displays Punch/Kick guide"), TutText.Contains(TEXT("TUTORIAL")) && TutText.Contains(TEXT("J")) && TutText.Contains(TEXT("K")));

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

	// 6. 아케이드 골든 밸런스 검증: 1타 PERFECT(+8.5%) + 3연쇄(+19.5%) = 28% 피버 & 필살기(bGrantFever=false) 자가 충전 방지
	Test->TestEqual(TEXT("Initial Fever gauge is 0%"), GS->GetFeverPercent(), 0.0f);
	Test->TestFalse(TEXT("Initial Fever is not active"), GS->IsFeverActive());
	GS->RegisterSuccessfulHit(100, EHitJudgement::Perfect, EAttackType::Kick, true);
	GS->RegisterChainDestruction(1, 100);
	GS->RegisterChainDestruction(2, 100);
	GS->RegisterChainDestruction(3, 100);
	Test->TestFalse(TEXT("Fever does not instantly pop on single 3-chain kick"), GS->IsFeverActive());
	Test->TestTrue(TEXT("Fever gauge fills steadily (~28%)"), GS->GetFeverPercent() >= 0.25f && GS->GetFeverPercent() <= 0.31f);

	const float FeverBeforeUltHit = GS->GetFeverPercent();
	GS->RegisterSuccessfulHit(200, EHitJudgement::Perfect, EAttackType::Punch, false, false);
	Test->TestEqual(TEXT("Ultimate blast does not self-refill Fever gauge"), GS->GetFeverPercent(), FeverBeforeUltHit);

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

		TestTrue(TEXT("Flipbook uses V3 cache key"), FB->GetName().StartsWith(TEXT("FB_Char_V3_")));
		TestEqual(TEXT("Flipbook keyframe count is 4"), FB->GetNumKeyFrames(), 4);
		TestEqual(TEXT("Flipbook FPS matches spec"), FB->GetFramesPerSecond(), Spec.ExpectedFps);

		for (int32 FrameIdx = 0; FrameIdx < 4; ++FrameIdx)
		{
			UPaperSprite* FrameSprite = FB->GetSpriteAtFrame(FrameIdx);
			TestNotNull(TEXT("Flipbook frame sprite is valid"), FrameSprite);
			if (FrameSprite)
			{
				TestTrue(TEXT("Sprite uses V3 cache key"), FrameSprite->GetName().StartsWith(TEXT("Spr_Char_V3_")));
				TestEqual(TEXT("Sprite has 6 baked render vertices"), FrameSprite->BakedRenderData.Num(), 6);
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

#endif // WITH_DEV_AUTOMATION_TESTS
