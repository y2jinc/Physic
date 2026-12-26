#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "PhysicTypes.h"
#include "PhysicSpriteFactory.generated.h"

class UPaperSprite;
class UPaperFlipbook;
class UTexture2D;
class UMaterialInterface;

/**
 * Paper2D 런타임/에디터 픽셀아트 스프라이트 및 플립북 생성 팩토리
 * 별도의 외부 바이너리 텍스처 임포트 없이도 즉시 플레이 및 시각적 구분이 가능하도록
 * 프로시저럴 2D 픽셀아트 텍스처와 UPaperSprite / UPaperFlipbook을 생성 및 캐싱합니다.
 */
UCLASS()
class PHYSIC_API UPhysicSpriteFactory : public UObject
{
	GENERATED_BODY()

public:
	/** 게임 시작 전(타이틀 화면) 모든 캐릭터·오브젝트·이펙트·파편 텍스처를 사전 예열해 플레이 중 프레임 튐(Hitch) 방지 */
	static void PrewarmAllAssets();

	/** 캐릭터 자세 및 공격 상태에 맞는 PaperFlipbook 반환 */
	static UPaperFlipbook* GetCharacterFlipbook(ECharacterStance Stance, bool bIsAttacking, EAttackType AttackType);

	/** 공격 이펙트(주먹 임팩트 / 발차기 슬래시) 스프라이트 반환 */
	static UPaperSprite* GetAttackSlashSprite(EAttackType AttackType);

	/** 파동권(Hadouken) 필살기 기공파 에너지탄 스프라이트 반환 */
	static UPaperSprite* GetHadoukenSprite();

	/** 날아오는 물체의 약점 속성별 메인 스프라이트 반환 */
	static UPaperSprite* GetFlyingObjectSprite(EObjectWeakness Weakness);

	/** 약점 외곽선(오라/글로우) 스프라이트 반환 */
	static UPaperSprite* GetAuraRingSprite(float RadiusUU = 54.0f);

	/** 타격/연쇄 폭발용 고해상도(256x256) 안티에일리어싱 충격파 + 히트 스파크 스프라이트 반환 */
	static UPaperSprite* GetImpactShockwaveSprite(float RadiusUU = 64.0f);

	/** 복합 장갑 보스 상단 타격 단계 표시 배지 (2=주먹2+발1, 1=주먹1+발1, 0=발차기 코어 노출) */
	static UPaperSprite* GetBossArmorBadgeSprite(int32 RemainingPunchHits);

	/** 파편(Fragment) 스프라이트 반환 (Variant 0 ~ 3) */
	static UPaperSprite* GetFragmentSprite(int32 VariantIndex);

	/** 단색/그라데이션 직사각형 PaperSprite 반환 (배경, 레인 가이드라인, 바닥 타일용) */
	static UPaperSprite* GetQuadSprite(FName KeyName, float WidthUU, float HeightUU, FColor PrimaryColor, FColor SecondaryColor, bool bCheckerboard = false);

	/** 고속 스크롤 시 플리커링(Strobe/Seam)이 발생하지 않는 고해상도(128x64) 무대 바닥 타일 PaperSprite 반환 */
	static UPaperSprite* GetFloorTileSprite(float WidthUU = 256.0f, float HeightUU = 96.0f);

	/** 픽셀 배열로부터 PaperSprite를 생성 및 캐싱합니다. */
	static UPaperSprite* CreateSpriteFromPixels(FName SpriteName, int32 TexWidth, int32 TexHeight, float WidthUU, float HeightUU, const TArray<FColor>& Pixels, bool bSmoothFilter = false);

private:
	static UMaterialInterface* GetDefaultUnlitSpriteMaterial();
};

