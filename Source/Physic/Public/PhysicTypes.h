#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "PhysicTypes.generated.h"

/**
 * 상·중·하 3단 비행 고도 라인
 */
UENUM(BlueprintType)
enum class EFlightLane : uint8
{
	High	UMETA(DisplayName = "상단 (High)"),
	Mid		UMETA(DisplayName = "중단 (Mid)"),
	Low		UMETA(DisplayName = "하단 (Low)")
};

/**
 * 플레이어 캐릭터 자세/행동 상태
 */
UENUM(BlueprintType)
enum class ECharacterStance : uint8
{
	Standing	UMETA(DisplayName = "기본 (Standing)"),
	Jumping		UMETA(DisplayName = "점프 (Jumping)"),
	Crouching	UMETA(DisplayName = "숙이기 (Crouching)"),
	Dodging		UMETA(DisplayName = "회피 무적 (Dodging)"),
	Stunned		UMETA(DisplayName = "경직 (Stunned)")
};

/**
 * 공격 타입: 주먹(파편 격파) vs 발차기(물리 반사 연쇄)
 */
UENUM(BlueprintType)
enum class EAttackType : uint8
{
	Punch	UMETA(DisplayName = "주먹 (Punch)"),
	Kick	UMETA(DisplayName = "발차기 (Kick)")
};

/**
 * 날아오는 물체의 약점 속성
 */
UENUM(BlueprintType)
enum class EObjectWeakness : uint8
{
	PunchOnly			UMETA(DisplayName = "주먹 약점 (파편 파괴)"),
	KickOnly			UMETA(DisplayName = "발차기 약점 (물리 반사)"),
	FreeHit				UMETA(DisplayName = "만능 타격 (피버/보너스)"),
	HazardUnbreakable	UMETA(DisplayName = "위험물 (회피 필수)"),
	BossArmored			UMETA(DisplayName = "복합 장갑 코어 (주먹 파쇄 후 발차기 반사)")
};

/**
 * 날아오는 물체의 물리 궤적 타입
 */
UENUM(BlueprintType)
enum class EFlyingTrajectory : uint8
{
	Linear		UMETA(DisplayName = "직선 비행"),
	Parabolic	UMETA(DisplayName = "포물선 낙하"),
	Bouncing	UMETA(DisplayName = "바닥 바운스")
};

/**
 * 타격 타이밍 판정 등급
 */
UENUM(BlueprintType)
enum class EHitJudgement : uint8
{
	Miss	UMETA(DisplayName = "MISS"),
	Good	UMETA(DisplayName = "GOOD"),
	Great	UMETA(DisplayName = "GREAT"),
	Perfect	UMETA(DisplayName = "PERFECT")
};

/**
 * DataTable 기반 웨이브 스폰 데이터 구조체
 */
USTRUCT(BlueprintType)
struct PHYSIC_API FFlyingObjectWaveRow : public FTableRowBase
{
	GENERATED_BODY()

	/** 이전 스폰 이후 대기 시간(초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave", meta = (ClampMin = "0.05"))
	float SpawnDelay = 0.65f;

	/** 스폰 및 목표 고도 라인 (상/중/하) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave")
	EFlightLane FlightLane = EFlightLane::Mid;

	/** 약점 속성 (주먹 전용 / 발차기 전용 / 만능 / 위험물) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave")
	EObjectWeakness WeaknessType = EObjectWeakness::PunchOnly;

	/** 비행 물리 궤적 (직선 / 포물선 / 바운스) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave")
	EFlyingTrajectory TrajectoryType = EFlyingTrajectory::Linear;

	/** 기본 비행 속력 (cm/s) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave", meta = (ClampMin = "200.0"))
	float FlightSpeed = 780.0f;

	/** 스프라이트 스케일 배율 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave", meta = (ClampMin = "0.5", ClampMax = "2.5"))
	float VisualScale = 1.0f;

	/** 격파 시 기본 점수 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave")
	int32 BaseScore = 100;

	/** 격파 시 생성할 2D 물리 파편 수 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave", meta = (ClampMin = "3", ClampMax = "16"))
	int32 FragmentCount = 7;
};

namespace PhysicConstants
{
	/** 플레이어 고정 러닝 X 좌표 (좌측 화면 가장자리 약 7% 위치 — 예측 플레이용 광활한 우측 비행 시야 확보) */
	constexpr float PlayerRunnerX = -620.0f;

	/** 회피(백스텝) 시 후퇴 X 좌표 */
	constexpr float PlayerDodgeX = -705.0f;

	/** 우측 오브젝트 스폰 X 좌표 (우측 화면 경계 +1263 바깥에서 자연스럽게 진입) */
	constexpr float SpawnerStartX = 1320.0f;

	/** 화면 좌측 소멸 X 좌표 */
	constexpr float DespawnLeftX = -980.0f;

	/** 화면 우측 반사 소멸 X 좌표 */
	constexpr float DespawnRightX = 1480.0f;

	/** 지면(바닥) Z 높이 */
	constexpr float GroundFloorZ = 0.0f;

	/** 각 고도별 Z 좌표 (XZ 2D 평면 - 확대된 캐릭터의 하단/가슴/점프 높이와 1:1 매칭) */
	inline float GetLaneHeightZ(EFlightLane Lane)
	{
		switch (Lane)
		{
		case EFlightLane::High:
			return 290.0f;
		case EFlightLane::Mid:
			return 175.0f;
		case EFlightLane::Low:
		default:
			return 65.0f;
		}
	}

	/** 약점 속성별 대표 색상 (외곽선 및 파편 컬러) */
	inline FLinearColor GetWeaknessColor(EObjectWeakness Weakness)
	{
		switch (Weakness)
		{
		case EObjectWeakness::PunchOnly:
			// 주먹 약점: 선명한 붉은/주황 오라
			return FLinearColor(1.0f, 0.26f, 0.14f, 1.0f);
		case EObjectWeakness::KickOnly:
			// 발차기 약점: 강렬한 푸른/청록 오라
			return FLinearColor(0.12f, 0.65f, 1.0f, 1.0f);
		case EObjectWeakness::FreeHit:
			// 피버/만능 타격: 황금빛 오라
			return FLinearColor(1.0f, 0.84f, 0.12f, 1.0f);
		case EObjectWeakness::BossArmored:
			// 복합 장갑 코어: 진홍/골드 중장갑 오라
			return FLinearColor(1.0f, 0.45f, 0.08f, 1.0f);
		case EObjectWeakness::HazardUnbreakable:
		default:
			// 파괴 불가 위험물: 보라/마젠타 경고색
			return FLinearColor(0.82f, 0.15f, 0.95f, 1.0f);
		}
	}

	inline FText GetLaneDisplayName(EFlightLane Lane)
	{
		switch (Lane)
		{
		case EFlightLane::High:
			return FText::FromString(TEXT("상단 (HIGH)"));
		case EFlightLane::Mid:
			return FText::FromString(TEXT("중단 (MID)"));
		case EFlightLane::Low:
		default:
			return FText::FromString(TEXT("하단 (LOW)"));
		}
	}

	inline FText GetWeaknessDisplayName(EObjectWeakness Weakness)
	{
		switch (Weakness)
		{
		case EObjectWeakness::PunchOnly:
			return FText::FromString(TEXT("주먹 격파 [J]"));
		case EObjectWeakness::KickOnly:
			return FText::FromString(TEXT("발차기 반사 [K]"));
		case EObjectWeakness::FreeHit:
			return FText::FromString(TEXT("피버 만능 [J/K]"));
		case EObjectWeakness::BossArmored:
			return FText::FromString(TEXT("복합 장갑 [1타 주먹J -> 2타 발차기K]"));
		case EObjectWeakness::HazardUnbreakable:
		default:
			return FText::FromString(TEXT("위험! 회피 필수"));
		}
	}
}

