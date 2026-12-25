#include "PhysicPlayerController.h"
#include "PhysicHUDWidget.h"
#include "PhysicGameMode.h"
#include "PhysicGameState.h"
#include "PhysicPlayerCharacter.h"
#include "PhysicAudioSynth.h"
#include "FlyingObjectBase.h"
#include "EngineUtils.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/Widget.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Kismet/KismetSystemLibrary.h"

APhysicPlayerController::APhysicPlayerController()
{
	bShowMouseCursor = false;
	bEnableClickEvents = true;
	bAutoManageActiveCameraTarget = false;
	HUDWidgetClass = UPhysicHUDWidget::StaticClass();
}

void APhysicPlayerController::BeginPlay()
{
	Super::BeginPlay();

	EnsureSideViewOrthoCamera();
	EnsureHUDCreated();
	ApplyInputModeForMenuState();
}

void APhysicPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	if (!InputComponent)
	{
		return;
	}

	// 언제든 [R] 키로 즉시 재시작 가능, 게임오버 시 [Enter] 키로도 재시작 (일시정지 메뉴가 닫혀 있을 때만 작동)
	InputComponent->BindKey(EKeys::R, IE_Pressed, this, &APhysicPlayerController::RequestRestartRound);
	InputComponent->BindKey(EKeys::Enter, IE_Pressed, this, &APhysicPlayerController::RequestRestartRound);

	// [ESC] 일시정지 메뉴 열기/닫기 토글 (일시정지 상태에서도 다시 ESC로 재개할 수 있도록 bExecuteWhenPaused 활성화)
	FInputKeyBinding& EscapeBinding = InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &APhysicPlayerController::TogglePauseMenu);
	EscapeBinding.bExecuteWhenPaused = true;

	// 1회성 튜토리얼 일시정지 중 키 입력 즉시 해제를 위한 bExecuteWhenPaused + bConsumeInput=false 바인딩
	// (평상시에는 bConsumeInput=false로 캐릭터 입력에 전혀 간섭하지 않고, 튜토리얼 일시정지 중에만 즉시 해제·실행!)
	auto BindTutorialKey = [this](const FKey& Key, void (APhysicPlayerController::*Handler)())
	{
		FInputKeyBinding& Binding = InputComponent->BindKey(Key, IE_Pressed, this, Handler);
		Binding.bExecuteWhenPaused = true;
		Binding.bConsumeInput = false;
	};

	BindTutorialKey(EKeys::J, &APhysicPlayerController::OnTutorialPunchKeyPressed);
	BindTutorialKey(EKeys::Z, &APhysicPlayerController::OnTutorialPunchKeyPressed);
	BindTutorialKey(EKeys::LeftMouseButton, &APhysicPlayerController::OnTutorialPunchKeyPressed);

	BindTutorialKey(EKeys::K, &APhysicPlayerController::OnTutorialKickKeyPressed);
	BindTutorialKey(EKeys::X, &APhysicPlayerController::OnTutorialKickKeyPressed);
	BindTutorialKey(EKeys::RightMouseButton, &APhysicPlayerController::OnTutorialKickKeyPressed);

	BindTutorialKey(EKeys::W, &APhysicPlayerController::OnTutorialJumpKeyPressed);
	BindTutorialKey(EKeys::SpaceBar, &APhysicPlayerController::OnTutorialJumpKeyPressed);
	BindTutorialKey(EKeys::Up, &APhysicPlayerController::OnTutorialJumpKeyPressed);

	BindTutorialKey(EKeys::S, &APhysicPlayerController::OnTutorialCrouchKeyPressed);
	BindTutorialKey(EKeys::Down, &APhysicPlayerController::OnTutorialCrouchKeyPressed);

	BindTutorialKey(EKeys::LeftShift, &APhysicPlayerController::OnTutorialDodgeKeyPressed);
	BindTutorialKey(EKeys::RightShift, &APhysicPlayerController::OnTutorialDodgeKeyPressed);
	BindTutorialKey(EKeys::A, &APhysicPlayerController::OnTutorialDodgeKeyPressed);

	BindTutorialKey(EKeys::Enter, &APhysicPlayerController::OnTutorialSkipKeyPressed);
}

void APhysicPlayerController::EnsureSideViewOrthoCamera()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (!IsValid(SideViewCamera))
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		// 언리얼 좌수 좌표계 기준 Y = +1100에서 -Y 방향(FRotator(0, -90, 0))을 바라보면
		// 화면 좌측이 -X(플레이어), 화면 우측이 +X(진행 방향 & 오브젝트 스폰), 화면 상단이 +Z가 됩니다.
		SideViewCamera = World->SpawnActor<ACameraActor>(
			ACameraActor::StaticClass(),
			BaseCameraLocation,
			FRotator(0.0f, -90.0f, 0.0f),
			SpawnParams
		);

		if (SideViewCamera && SideViewCamera->GetCameraComponent())
		{
			UCameraComponent* CamComp = SideViewCamera->GetCameraComponent();
			CamComp->SetProjectionMode(ECameraProjectionMode::Orthographic);
			CamComp->SetOrthoWidth(BaseOrthoWidth);
			CamComp->SetAspectRatio(16.0f / 9.0f);
			CamComp->SetConstraintAspectRatio(false);
			CamComp->SetOrthoNearClipPlane(-2000.0f);
			CamComp->SetOrthoFarClipPlane(4000.0f);
		}

		// 2D 직교 카메라에서 TAA 서브픽셀 지터링 및 3D 유클리드 거리 기반 반투명 정렬 역전(바닥 플리커링) 방지
		ConsoleCommand(TEXT("r.AntiAliasingMethod 0"), false);
		ConsoleCommand(TEXT("r.TranslucentSortPolicy 2"), false);
	}

	if (SideViewCamera)
	{
		SetViewTarget(SideViewCamera);
	}
}

void APhysicPlayerController::EnsureHUDCreated()
{
	if (!IsLocalController() || IsValid(HUDWidget))
	{
		return;
	}

	TSubclassOf<UPhysicHUDWidget> WidgetClassToSpawn = HUDWidgetClass ? HUDWidgetClass.Get() : UPhysicHUDWidget::StaticClass();
	HUDWidget = CreateWidget<UPhysicHUDWidget>(this, WidgetClassToSpawn);
	if (HUDWidget)
	{
		HUDWidget->AddToViewport(0);
		HUDWidget->RefreshHUD();
	}
}

void APhysicPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);

	EnsureSideViewOrthoCamera();
	UpdateInteractiveTutorial();

	if (!IsPaused())
	{
		UpdateCameraEffects(DeltaTime);
	}

	if (HUDWidget)
	{
		HUDWidget->RefreshHUD();
	}

	if (UWorld* World = GetWorld())
	{
		const APhysicGameState* GS = World->GetGameState<APhysicGameState>();
		const bool bWaitingToStart = GS && GS->IsWaitingToStart();
		bShowMouseCursor = bWaitingToStart || bPauseMenuOpen || (GS && GS->IsGameOver());

		if (GS)
		{
			const bool bDuckBGM = bWaitingToStart || bPauseMenuOpen || bTutorialPaused || GS->IsGameOver();
			UPhysicAudioSynth::TickBGM(World, GS->IsBGMEnabled(), GS->IsFeverActive(), bDuckBGM);
		}
	}
}

void APhysicPlayerController::TriggerCameraImpact(float Intensity)
{
	// 콤보·연쇄 시 카메라가 과도하게 누적 흔들리지 않도록 상한을 낮추고(비누적 Max) 절제된 마이크로 임팩트만 부여
	const float TargetTrauma = FMath::Clamp(Intensity * 0.36f, 0.0f, 0.72f);
	CurrentShakeTrauma = FMath::Max(CurrentShakeTrauma, TargetTrauma);

	const float TargetZoom = FMath::Clamp(Intensity * 9.0f, 0.0f, 22.0f);
	CurrentZoomPunch = FMath::Max(CurrentZoomPunch, TargetZoom);
}

void APhysicPlayerController::UpdateCameraEffects(float DeltaTime)
{
	if (!IsValid(SideViewCamera) || !SideViewCamera->GetCameraComponent())
	{
		return;
	}

	CurrentShakeTrauma = FMath::Max(0.0f, CurrentShakeTrauma - DeltaTime * 6.8f);
	CurrentZoomPunch = FMath::FInterpTo(CurrentZoomPunch, 0.0f, DeltaTime, 22.0f);

	FVector ShakeOffset = FVector::ZeroVector;
	if (CurrentShakeTrauma > 0.01f)
	{
		// 일반 타격 시 최대 ~1~2 UU, 피격/필살기 시 최대 ~4 UU 수준의 미세한 진동으로 시야 안정성 유지
		const float ShakeMag = CurrentShakeTrauma * CurrentShakeTrauma * 7.5f;
		ShakeOffset.X = FMath::RoundToFloat(FMath::FRandRange(-ShakeMag, ShakeMag));
		ShakeOffset.Z = FMath::RoundToFloat(FMath::FRandRange(-ShakeMag * 0.65f, ShakeMag * 0.65f));
	}

	SideViewCamera->SetActorLocation(BaseCameraLocation + ShakeOffset);
	SideViewCamera->GetCameraComponent()->SetOrthoWidth(BaseOrthoWidth - CurrentZoomPunch);
}

void APhysicPlayerController::RequestStartGame()
{
	if (bTutorialPaused)
	{
		bTutorialPaused = false;
	}
	if (bPauseMenuOpen || IsPaused())
	{
		SetPauseMenuOpen(false);
	}

	if (UWorld* World = GetWorld())
	{
		if (APhysicGameMode* GM = World->GetAuthGameMode<APhysicGameMode>())
		{
			GM->RestartRound();
		}
	}

	UPhysicAudioSynth::PlaySynthSound(this, EPhysicSoundType::FeverStart, 1.1f);
	ApplyInputModeForMenuState();

	if (HUDWidget)
	{
		HUDWidget->RefreshHUD();
	}
}

void APhysicPlayerController::RequestRestartRound()
{
	if (const UWorld* World = GetWorld())
	{
		if (const APhysicGameState* GS = World->GetGameState<APhysicGameState>())
		{
			if (GS->IsWaitingToStart())
			{
				return;
			}
		}
	}

	if (bTutorialPaused)
	{
		bTutorialPaused = false;
	}
	if (bPauseMenuOpen || IsPaused())
	{
		SetPauseMenuOpen(false);
	}

	if (UWorld* World = GetWorld())
	{
		if (APhysicGameMode* GM = World->GetAuthGameMode<APhysicGameMode>())
		{
			GM->RestartRound();
		}
	}

	ApplyInputModeForMenuState();
}

void APhysicPlayerController::TogglePauseMenu()
{
	if (const UWorld* World = GetWorld())
	{
		if (const APhysicGameState* GS = World->GetGameState<APhysicGameState>())
		{
			if (GS->IsWaitingToStart())
			{
				return;
			}
		}
	}
	SetPauseMenuOpen(!bPauseMenuOpen);
}

void APhysicPlayerController::SetPauseMenuOpen(bool bOpen)
{
	bPauseMenuOpen = bOpen;
	SetPause(bOpen || bTutorialPaused);
	ApplyInputModeForMenuState();

	if (HUDWidget)
	{
		HUDWidget->RefreshHUD();
	}
}

bool APhysicPlayerController::HasShownTutorialForWeakness(EObjectWeakness Weakness) const
{
	const uint8 Bit = static_cast<uint8>(1u << static_cast<uint8>(Weakness));
	return (ShownTutorialMask & Bit) != 0;
}

bool APhysicPlayerController::TriggerTutorialPopupForWeakness(EObjectWeakness Weakness, EFlightLane Lane)
{
	const UWorld* World = GetWorld();
	const APhysicGameState* GS = World ? World->GetGameState<APhysicGameState>() : nullptr;
	if ((GS && !GS->IsTutorialPopupsEnabled()) || bTutorialPaused || HasShownTutorialForWeakness(Weakness))
	{
		return false;
	}

	const uint8 Bit = static_cast<uint8>(1u << static_cast<uint8>(Weakness));
	ShownTutorialMask |= Bit;

	bTutorialPaused = true;
	ActiveTutorialWeakness = Weakness;
	ActiveTutorialLane = Lane;

	const FString LanePrefix = (Lane == EFlightLane::High)
		? TEXT("[W/Space] 점프 후 ")
		: ((Lane == EFlightLane::Low) ? TEXT("[S] 숙인 채 ") : TEXT(""));

	switch (Weakness)
	{
	case EObjectWeakness::PunchOnly:
		ActiveTutorialTitle = TEXT("TUTORIAL (1회 안내) — 붉은 목재 상자 (주먹 약점)");
		ActiveTutorialKeyPrompt = FString::Printf(TEXT("지금 %s[J / 좌클릭] 을 눌러 격파하고 계속하세요!"), *LanePrefix);
		ActiveTutorialBgColor = FLinearColor(0.26f, 0.06f, 0.05f, 0.95f);
		ActiveTutorialTitleColor = FLinearColor(1.0f, 0.55f, 0.32f, 1.0f);
		break;
	case EObjectWeakness::KickOnly:
		ActiveTutorialTitle = TEXT("TUTORIAL (1회 안내) — 푸른 강철 드럼 (발차기 반사)");
		ActiveTutorialKeyPrompt = FString::Printf(TEXT("지금 %s[K / 우클릭] 을 눌러 차서 연쇄 폭파하세요!"), *LanePrefix);
		ActiveTutorialBgColor = FLinearColor(0.04f, 0.16f, 0.28f, 0.95f);
		ActiveTutorialTitleColor = FLinearColor(0.32f, 0.92f, 1.0f, 1.0f);
		break;
	case EObjectWeakness::FreeHit:
		ActiveTutorialTitle = TEXT("TUTORIAL (1회 안내) — 황금 크리스탈 (만능 보너스)");
		ActiveTutorialKeyPrompt = FString::Printf(TEXT("지금 %s[J] 주먹 또는 [K] 발차기 아무 키나 눌러 격파하세요!"), *LanePrefix);
		ActiveTutorialBgColor = FLinearColor(0.24f, 0.18f, 0.03f, 0.95f);
		ActiveTutorialTitleColor = FLinearColor(1.0f, 0.92f, 0.30f, 1.0f);
		break;
	case EObjectWeakness::BossArmored:
		ActiveTutorialTitle = TEXT("TUTORIAL (1회 안내) — 2단 복합 장갑 보스");
		ActiveTutorialKeyPrompt = TEXT("지금 [J / 좌클릭] 으로 붉은 장갑을 먼저 깬 뒤, 발차기 [K] 로 반사하세요!");
		ActiveTutorialBgColor = FLinearColor(0.28f, 0.11f, 0.03f, 0.95f);
		ActiveTutorialTitleColor = FLinearColor(1.0f, 0.72f, 0.22f, 1.0f);
		break;
	case EObjectWeakness::HazardUnbreakable:
	default:
		ActiveTutorialTitle = TEXT("TUTORIAL (1회 안내) — 보라 가시 기뢰 (타격 금지!)");
		if (Lane == EFlightLane::High)
		{
			ActiveTutorialKeyPrompt = TEXT("지금 [S] 숙이기(또는 [Shift] 회피)를 눌러 안전하게 피하세요!");
		}
		else if (Lane == EFlightLane::Low)
		{
			ActiveTutorialKeyPrompt = TEXT("지금 [W / Space] 점프(또는 [Shift] 회피)를 눌러 뛰어넘으세요!");
		}
		else
		{
			ActiveTutorialKeyPrompt = TEXT("지금 [Shift / A] 회피 무적을 눌러 안전하게 통과하세요!");
		}
		ActiveTutorialBgColor = FLinearColor(0.22f, 0.04f, 0.26f, 0.95f);
		ActiveTutorialTitleColor = FLinearColor(0.95f, 0.45f, 1.0f, 1.0f);
		break;
	}

	SetPause(true);
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}
	if (HUDWidget)
	{
		HUDWidget->RefreshHUD();
	}
	return true;
}

void APhysicPlayerController::DismissTutorialPopup(bool bExecutePromptedAction)
{
	if (!bTutorialPaused)
	{
		return;
	}

	bTutorialPaused = false;
	SetPause(bPauseMenuOpen);

	if (bExecutePromptedAction && !bPauseMenuOpen)
	{
		if (APhysicPlayerCharacter* PlayerChar = Cast<APhysicPlayerCharacter>(GetPawn()))
		{
			switch (ActiveTutorialWeakness)
			{
			case EObjectWeakness::PunchOnly:
			case EObjectWeakness::BossArmored:
				PlayerChar->ActionPunchPressed();
				break;
			case EObjectWeakness::KickOnly:
				PlayerChar->ActionKickPressed();
				break;
			case EObjectWeakness::FreeHit:
				PlayerChar->ActionPunchPressed();
				break;
			case EObjectWeakness::HazardUnbreakable:
			default:
				if (ActiveTutorialLane == EFlightLane::High)
				{
					PlayerChar->ActionCrouchPressed();
				}
				else if (ActiveTutorialLane == EFlightLane::Low)
				{
					PlayerChar->ActionJumpPressed();
				}
				else
				{
					PlayerChar->ActionDodgePressed();
				}
				break;
			}
		}
	}

	if (HUDWidget)
	{
		HUDWidget->RefreshHUD();
	}
}

bool APhysicPlayerController::HandleTutorialKeyInput(const FKey& Key)
{
	if (!bTutorialPaused || bPauseMenuOpen)
	{
		return false;
	}

	APhysicPlayerCharacter* PlayerChar = Cast<APhysicPlayerCharacter>(GetPawn());
	const bool bPunchKey = (Key == EKeys::J || Key == EKeys::Z || Key == EKeys::LeftMouseButton);
	const bool bKickKey = (Key == EKeys::K || Key == EKeys::X || Key == EKeys::RightMouseButton);
	const bool bJumpKey = (Key == EKeys::W || Key == EKeys::SpaceBar || Key == EKeys::Up);
	const bool bCrouchKey = (Key == EKeys::S || Key == EKeys::Down);
	const bool bDodgeKey = (Key == EKeys::LeftShift || Key == EKeys::RightShift || Key == EKeys::A);
	const bool bSkipKey = (Key == EKeys::Enter);

	if (ActiveTutorialWeakness == EObjectWeakness::PunchOnly || ActiveTutorialWeakness == EObjectWeakness::BossArmored)
	{
		if (bPunchKey || bSkipKey)
		{
			DismissTutorialPopup(bPunchKey);
			return true;
		}
		return false;
	}
	if (ActiveTutorialWeakness == EObjectWeakness::KickOnly)
	{
		if (bKickKey || bSkipKey)
		{
			DismissTutorialPopup(bKickKey);
			return true;
		}
		return false;
	}
	if (ActiveTutorialWeakness == EObjectWeakness::FreeHit)
	{
		if (bPunchKey)
		{
			DismissTutorialPopup(false);
			if (PlayerChar) { PlayerChar->ActionPunchPressed(); }
			return true;
		}
		if (bKickKey)
		{
			DismissTutorialPopup(false);
			if (PlayerChar) { PlayerChar->ActionKickPressed(); }
			return true;
		}
		if (bSkipKey)
		{
			DismissTutorialPopup(false);
			return true;
		}
		return false;
	}

	// HazardUnbreakable
	if (bDodgeKey)
	{
		DismissTutorialPopup(false);
		if (PlayerChar) { PlayerChar->ActionDodgePressed(); }
		return true;
	}
	if (bJumpKey)
	{
		DismissTutorialPopup(false);
		if (PlayerChar) { PlayerChar->ActionJumpPressed(); }
		return true;
	}
	if (bCrouchKey)
	{
		DismissTutorialPopup(false);
		if (PlayerChar) { PlayerChar->ActionCrouchPressed(); }
		return true;
	}
	if (bSkipKey)
	{
		DismissTutorialPopup(false);
		return true;
	}
	return false;
}

void APhysicPlayerController::OnTutorialPunchKeyPressed()  { HandleTutorialKeyInput(EKeys::J); }
void APhysicPlayerController::OnTutorialKickKeyPressed()   { HandleTutorialKeyInput(EKeys::K); }
void APhysicPlayerController::OnTutorialJumpKeyPressed()   { HandleTutorialKeyInput(EKeys::W); }
void APhysicPlayerController::OnTutorialCrouchKeyPressed() { HandleTutorialKeyInput(EKeys::S); }
void APhysicPlayerController::OnTutorialDodgeKeyPressed()  { HandleTutorialKeyInput(EKeys::LeftShift); }
void APhysicPlayerController::OnTutorialSkipKeyPressed()   { HandleTutorialKeyInput(EKeys::Enter); }

void APhysicPlayerController::UpdateInteractiveTutorial()
{
	UWorld* World = GetWorld();
	const APhysicGameState* GS = World ? World->GetGameState<APhysicGameState>() : nullptr;
	APhysicPlayerCharacter* PlayerChar = Cast<APhysicPlayerCharacter>(GetPawn());
	if (!World || !GS || GS->IsGameOver() || GS->IsWaitingToStart() || bPauseMenuOpen || !PlayerChar)
	{
		return;
	}

	// AI 자동 시연(-AutoDemo) 중이거나 사용자가 튜토리얼 옵션을 끈 경우 일시정지 튜토리얼을 건너뜀
	if (PlayerChar->IsAutoDemoMode() || !GS->IsTutorialPopupsEnabled())
	{
		if (bTutorialPaused)
		{
			DismissTutorialPopup(false);
		}
		return;
	}

	// 튜토리얼 일시정지 중에는 SetupInputComponent의 bExecuteWhenPaused 바인딩 및 HUD PreviewKeyDown이 즉시 처리
	if (bTutorialPaused)
	{
		return;
	}

	// 2. 아직 1회 안내하지 않은 물체 유형이 타격/회피 스윗스팟(DeltaX 75 ~ 240 UU)에 처음 진입하면 일시정지 팝업 발동!
	const float PlayerX = PlayerChar->GetActorLocation().X;
	for (TActorIterator<AFlyingObjectBase> It(World); It; ++It)
	{
		AFlyingObjectBase* Obj = *It;
		if (!IsValid(Obj) || !Obj->IsObjectActive() || Obj->IsReflectedProjectile())
		{
			continue;
		}

		const EObjectWeakness Weak = Obj->GetEffectiveWeakness();
		if (HasShownTutorialForWeakness(Weak))
		{
			continue;
		}

		const float DeltaX = Obj->GetActorLocation().X - PlayerX;
		if (DeltaX >= 75.0f && DeltaX <= 240.0f)
		{
			TriggerTutorialPopupForWeakness(Weak, Obj->GetCurrentFlightLane());
			break;
		}
	}
}

void APhysicPlayerController::ApplyInputModeForMenuState()
{
	const UWorld* World = GetWorld();
	const APhysicGameState* GS = World ? World->GetGameState<APhysicGameState>() : nullptr;
	const bool bGameOver = GS && GS->IsGameOver();
	const bool bWaitingToStart = GS && GS->IsWaitingToStart();

	bShowMouseCursor = bWaitingToStart || bPauseMenuOpen || bGameOver;

	FInputModeGameAndUI InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InputMode.SetHideCursorDuringCapture(false);

	if (bWaitingToStart && HUDWidget)
	{
		if (UWidget* DefaultStartWidget = HUDWidget->GetDefaultStartFocusWidget())
		{
			InputMode.SetWidgetToFocus(DefaultStartWidget->TakeWidget());
		}
	}
	else if (bPauseMenuOpen && HUDWidget)
	{
		if (UWidget* DefaultFocusWidget = HUDWidget->GetDefaultPauseFocusWidget())
		{
			InputMode.SetWidgetToFocus(DefaultFocusWidget->TakeWidget());
		}
	}

	SetInputMode(InputMode);

	if (!bWaitingToStart && !bPauseMenuOpen && !bGameOver && FSlateApplication::IsInitialized())
	{
		// 메뉴를 닫거나 재시작할 때 UI 버튼에 남아 있는 키보드 포커스를 뷰포트로 즉시 복원
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}
}

void APhysicPlayerController::ToggleAutoDemoFromMenu()
{
	if (APhysicPlayerCharacter* PlayerChar = Cast<APhysicPlayerCharacter>(GetPawn()))
	{
		PlayerChar->ToggleAutoDemoMode();
	}

	if (HUDWidget)
	{
		HUDWidget->RefreshHUD();
	}
}

void APhysicPlayerController::SetTutorialPopupsEnabledFromMenu(bool bEnabled)
{
	if (UWorld* World = GetWorld())
	{
		if (APhysicGameState* GS = World->GetGameState<APhysicGameState>())
		{
			GS->SetTutorialPopupsEnabled(bEnabled);
		}
	}

	if (!bEnabled && bTutorialPaused)
	{
		bTutorialPaused = false;
		SetPause(bPauseMenuOpen);
	}

	if (HUDWidget)
	{
		HUDWidget->RefreshHUD();
	}
}

void APhysicPlayerController::SetBGMEnabledFromMenu(bool bEnabled)
{
	if (UWorld* World = GetWorld())
	{
		if (APhysicGameState* GS = World->GetGameState<APhysicGameState>())
		{
			GS->SetBGMEnabled(bEnabled);
		}
	}

	if (!bEnabled)
	{
		UPhysicAudioSynth::StopBGM();
	}

	if (HUDWidget)
	{
		HUDWidget->RefreshHUD();
	}
}

void APhysicPlayerController::RequestQuitGame()
{
	if (UWorld* World = GetWorld())
	{
		if (APhysicGameState* GS = World->GetGameState<APhysicGameState>())
		{
			GS->SaveCareerData();
		}
		UKismetSystemLibrary::QuitGame(World, this, EQuitPreference::Quit, true);
	}
}

