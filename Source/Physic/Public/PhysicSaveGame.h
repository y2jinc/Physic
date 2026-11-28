#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "PhysicSaveGame.generated.h"

/**
 * Physic Smasher 영구 커리어 기록(최고 점수, 최대 콤보, 최장 볼링 연쇄, 누적 격파 수) 저장용 SaveGame 클래스.
 * Saved/SaveGames/PhysicSmasherCareer.sav 슬롯에 자동 저장 및 로드됩니다.
 */
UCLASS()
class PHYSIC_API UPhysicSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	static constexpr const TCHAR* SaveSlotName = TEXT("PhysicSmasherCareer");
	static constexpr int32 SaveUserIndex = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Physic|SaveData")
	int32 BestScore = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Physic|SaveData")
	int32 BestCombo = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Physic|SaveData")
	int32 BestBowlingChain = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Physic|SaveData")
	int32 TotalObjectsSmashed = 0;

	/** 초반 1회성 튜토리얼 팝업 표시 여부 (숙련자는 옵션 체크박스로 해제 가능) */
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Physic|Options")
	bool bTutorialPopupsEnabled = true;

	/** 아케이드 배경음악(BGM) 재생 여부 */
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Physic|Options")
	bool bBGMEnabled = true;
};

