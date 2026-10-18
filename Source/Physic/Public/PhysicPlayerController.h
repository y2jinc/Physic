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

protected:
	void EnsureSideViewOrthoCamera();
	void EnsureHUDCreated();
	void UpdateCameraEffects(float DeltaTime);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Physic|UI")
	TSubclassOf<UPhysicHUDWidget> HUDWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UPhysicHUDWidget> HUDWidget;

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> SideViewCamera;

private:
	FVector BaseCameraLocation = FVector(120.0f, -1100.0f, 165.0f);
	float BaseOrthoWidth = 1920.0f;
	float CurrentShakeTrauma = 0.0f;
	float CurrentZoomPunch = 0.0f;
};

