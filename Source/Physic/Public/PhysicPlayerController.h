#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "PhysicTypes.h"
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

	/** 타이틀 시작 화면에서 [게임 시작] 버튼을 눌렀을 때 라운드를 시작합니다. */
	UFUNCTION(BlueprintCallable, Category = "Physic|Game")
	void RequestStartGame();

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

	/** 일시정지 메뉴 체크박스에서 튜토리얼 팝업 옵션 ON/OFF 전환 (SaveGame 영구 저장) */
	UFUNCTION(BlueprintCallable, Category = "Physic|Options")
	void SetTutorialPopupsEnabledFromMenu(bool bEnabled);

	/** 일시정지 메뉴 체크박스에서 BGM 재생 ON/OFF 전환 (SaveGame 영구 저장) */
	UFUNCTION(BlueprintCallable, Category = "Physic|Options")
	void SetBGMEnabledFromMenu(bool bEnabled);

	/** 게임 종료 요청 (커리어 저장 후 안전 종료) */
	UFUNCTION(BlueprintCallable, Category = "Physic|Game")
	void RequestQuitGame();

	/** 1회성 인터랙티브 튜토리얼 팝업 제어 (최초 등장 시 일시정지 -> 키 입력 시 즉시 실행 & 재출력 방지) */
	bool TriggerTutorialPopupForWeakness(EObjectWeakness Weakness, EFlightLane Lane);
	void DismissTutorialPopup(bool bExecutePromptedAction = false);
	bool HandleTutorialKeyInput(const FKey& Key);
	void ResetTutorialHistory() { ShownTutorialMask = 0; }
	bool IsTutorialPopupActive() const { return bTutorialPaused; }
	bool HasShownTutorialForWeakness(EObjectWeakness Weakness) const;
	FString GetActiveTutorialTitle() const { return ActiveTutorialTitle; }
	FString GetActiveTutorialKeyPrompt() const { return ActiveTutorialKeyPrompt; }
	FLinearColor GetActiveTutorialBgColor() const { return ActiveTutorialBgColor; }
	FLinearColor GetActiveTutorialTitleColor() const { return ActiveTutorialTitleColor; }

	UPhysicHUDWidget* GetHUDWidget() const { return HUDWidget; }

protected:
	void EnsureSideViewOrthoCamera();
	void EnsureHUDCreated();
	void UpdateCameraEffects(float DeltaTime);
	void UpdateInteractiveTutorial();
	void ApplyInputModeForMenuState();

	void OnTutorialPunchKeyPressed();
	void OnTutorialKickKeyPressed();
	void OnTutorialJumpKeyPressed();
	void OnTutorialCrouchKeyPressed();
	void OnTutorialDodgeKeyPressed();
	void OnTutorialSkipKeyPressed();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Physic|UI")
	TSubclassOf<UPhysicHUDWidget> HUDWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UPhysicHUDWidget> HUDWidget;

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> SideViewCamera;

private:
	// 언리얼 좌수 좌표계(Left-Handed)에서 Y = +1100 위치에서 -Y 방향(Yaw = -90)을 바라봄.
	// 16:9 뷰포트에서 가시 폭 약 2027 UU(X: -763 ~ +1263), 가시 높이 약 1140 UU로 예측 플레이에 충분한 비행 시야 확보
	FVector BaseCameraLocation = FVector(250.0f, 1100.0f, 275.0f);
	float BaseOrthoWidth = 1140.0f;
	float CurrentShakeTrauma = 0.0f;
	float CurrentZoomPunch = 0.0f;
	bool bPauseMenuOpen = false;

	// 1회성 튜토리얼 일시정지 상태
	bool bTutorialPaused = false;
	uint8 ShownTutorialMask = 0;
	EObjectWeakness ActiveTutorialWeakness = EObjectWeakness::PunchOnly;
	EFlightLane ActiveTutorialLane = EFlightLane::Mid;
	FString ActiveTutorialTitle;
	FString ActiveTutorialKeyPrompt;
	FLinearColor ActiveTutorialBgColor = FLinearColor(0.06f, 0.10f, 0.22f, 0.94f);
	FLinearColor ActiveTutorialTitleColor = FLinearColor(1.0f, 0.90f, 0.35f, 1.0f);
};

