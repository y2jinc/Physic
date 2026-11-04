#include "PhysicPlayerController.h"
#include "PhysicHUDWidget.h"
#include "PhysicGameMode.h"
#include "PhysicGameState.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "InputCoreTypes.h"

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

	FInputModeGameAndUI InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InputMode.SetHideCursorDuringCapture(false);
	SetInputMode(InputMode);
}

void APhysicPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	if (!InputComponent)
	{
		return;
	}

	// 언제든 [R] 키로 즉시 재시작 가능, 게임오버 시 [Enter] 키로도 재시작
	InputComponent->BindKey(EKeys::R, IE_Pressed, this, &APhysicPlayerController::RequestRestartRound);
	InputComponent->BindKey(EKeys::Enter, IE_Pressed, this, &APhysicPlayerController::RequestRestartRound);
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
		ConsoleCommand(TEXT("r.TranslucencySortPolicy 2"), false);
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
	UpdateCameraEffects(DeltaTime);

	if (HUDWidget)
	{
		HUDWidget->RefreshHUD();
	}

	if (UWorld* World = GetWorld())
	{
		if (APhysicGameState* GS = World->GetGameState<APhysicGameState>())
		{
			bShowMouseCursor = GS->IsGameOver();
		}
	}
}

void APhysicPlayerController::TriggerCameraImpact(float Intensity)
{
	CurrentShakeTrauma = FMath::Clamp(CurrentShakeTrauma + Intensity * 0.55f, 0.0f, 1.6f);
	CurrentZoomPunch = FMath::Clamp(CurrentZoomPunch + Intensity * 62.0f, 0.0f, 145.0f);
}

void APhysicPlayerController::UpdateCameraEffects(float DeltaTime)
{
	if (!IsValid(SideViewCamera) || !SideViewCamera->GetCameraComponent())
	{
		return;
	}

	CurrentShakeTrauma = FMath::Max(0.0f, CurrentShakeTrauma - DeltaTime * 3.8f);
	CurrentZoomPunch = FMath::FInterpTo(CurrentZoomPunch, 0.0f, DeltaTime, 14.0f);

	FVector ShakeOffset = FVector::ZeroVector;
	if (CurrentShakeTrauma > 0.01f)
	{
		const float ShakeMag = CurrentShakeTrauma * CurrentShakeTrauma * 22.0f;
		ShakeOffset.X = FMath::RoundToFloat(FMath::FRandRange(-ShakeMag, ShakeMag));
		ShakeOffset.Z = FMath::RoundToFloat(FMath::FRandRange(-ShakeMag, ShakeMag));
	}

	SideViewCamera->SetActorLocation(BaseCameraLocation + ShakeOffset);
	SideViewCamera->GetCameraComponent()->SetOrthoWidth(BaseOrthoWidth - CurrentZoomPunch);
}

void APhysicPlayerController::RequestRestartRound()
{
	if (UWorld* World = GetWorld())
	{
		if (APhysicGameMode* GM = World->GetAuthGameMode<APhysicGameMode>())
		{
			GM->RestartRound();
		}
	}
}

