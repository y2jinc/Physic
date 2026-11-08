#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "PhysicPlayerController.generated.h"

class ACameraActor;
class UPhysicHUDWidget;

/**
 * 2D 직교(Orthographic) 사이드뷰 카메라 제어, 타격 시 카메라 쉐이크 & 줌 펀치(Zoom Punch),
 * 그리고 UMG HUD 위젯 갱신을 담당하는 플레이어 컨트롤러.
 */
UCLASS()
class PHYSIC_API APhysicPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	APhysicPlayerController();

	virtual void BeginPlay() override;
	virtual void PlayerTick(float DeltaTime) override;
	virtual void SetupInputComponent() override;

	/** 타격 및 연쇄 폭파 순간 카메라 쉐이크 및 직교 투영 줌 펀치 발생 */
	UFUNCTION(BlueprintCallable, Category = "Physic|Camera")
	void TriggerCameraImpact(float Intensity = 1.0f);

	/** 라운드 재시작 요청 ([R] 또는 [Enter] 키 및 UI 버튼) */
	UFUNCTION(BlueprintCallable, Category = "Physic|Game")
	void RequestRestartRound();

	/** [ESC] 일시정지 메뉴 열기/닫기 토글 */
	UFUNCTION(BlueprintCallable, Category = "Physic|Game")
	void TogglePauseMenu();

	/** 일시정지 메뉴 열림/닫힘 상태 및 게임 일시정지 제어 */
	UFUNCTION(BlueprintCallable, Category = "Physic|Game")
	void SetPauseMenuOpen(bool bOpen);

	UFUNCTION(BlueprintPure, Category = "Physic|Game")
	bool IsPauseMenuOpen() const { return bPauseMenuOpen; }

	/** 일시정지 메뉴에서 AI 자동 시연 모드 전환 */
	UFUNCTION(BlueprintCallable, Category = "Physic|Game")
	void ToggleAutoDemoFromMenu();

	/** 게임 종료 요청 (커리어 저장 후 안전 종료) */
	UFUNCTION(BlueprintCallable, Category = "Physic|Game")
	void RequestQuitGame();

	UPhysicHUDWidget* GetHUDWidget() const { return HUDWidget; }

protected:
	void EnsureSideViewOrthoCamera();
	void EnsureHUDCreated();
	void UpdateCameraEffects(float DeltaTime);
	void ApplyInputModeForMenuState();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Physic|UI")
	TSubclassOf<UPhysicHUDWidget> HUDWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UPhysicHUDWidget> HUDWidget;

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> SideViewCamera;

private:
	// 언리얼 좌수 좌표계(Left-Handed)에서 Y = +1100 위치에서 -Y 방향(Yaw = -90)을 바라봐야
	// 화면 좌측이 -X(플레이어 출발점), 화면 우측이 +X(진행 방향 & 스포너), 화면 상단이 +Z가 됩니다.
	FVector BaseCameraLocation = FVector(60.0f, 1100.0f, 185.0f);
	float BaseOrthoWidth = 1460.0f;
	float CurrentShakeTrauma = 0.0f;
	float CurrentZoomPunch = 0.0f;
	bool bPauseMenuOpen = false;
};

