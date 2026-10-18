#include "PhysicFragmentActor.h"
#include "FragmentPoolSubsystem.h"
#include "PhysicSpriteFactory.h"
#include "PhysicTypes.h"
#include "PaperSpriteComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"

APhysicFragmentActor::APhysicFragmentActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	PhysicsSphere = CreateDefaultSubobject<USphereComponent>(TEXT("PhysicsSphere"));
	PhysicsSphere->InitSphereRadius(11.0f);
	PhysicsSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// 2D 평면 구속 (Y축 이동 및 X/Z축 회전 잠금 -> XZ 평면 전용)
	PhysicsSphere->BodyInstance.bLockYTranslation = true;
	PhysicsSphere->BodyInstance.bLockXRotation = true;
	PhysicsSphere->BodyInstance.bLockZRotation = true;
	PhysicsSphere->SetConstraintMode(EDOFMode::XZPlane);
	RootComponent = PhysicsSphere;

	FragmentSprite = CreateDefaultSubobject<UPaperSpriteComponent>(TEXT("FragmentSprite"));
	FragmentSprite->SetupAttachment(PhysicsSphere);
	FragmentSprite->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FragmentSprite->SetCastShadow(false);

	SetActorHiddenInGame(true);
}

void APhysicFragmentActor::ActivateFragment(
	const FVector& SpawnLocation,
	const FVector& InitialVelocity,
	float InitialAngularVelocityDeg,
	const FLinearColor& FragmentColor,
	int32 SpriteVariant,
	float LifeTimeSeconds)
{
	bIsActive = true;
	TotalLife = FMath::Max(0.2f, LifeTimeSeconds);
	RemainingLife = TotalLife;

	// XZ 2D 평면 구속 강제 (Y = -8.0f로 전경에 표시)
	FVector ConstrainedLoc = SpawnLocation;
	ConstrainedLoc.Y = -8.0f;

	Velocity2D = InitialVelocity;
	Velocity2D.Y = 0.0f;

	AngularSpeedDeg = InitialAngularVelocityDeg;
	CurrentPitchDeg = FMath::FRandRange(0.0f, 360.0f);
	BaseTintColor = FragmentColor;

	if (FragmentSprite)
	{
		FragmentSprite->SetSprite(UPhysicSpriteFactory::GetFragmentSprite(SpriteVariant));
		FragmentSprite->SetSpriteColor(BaseTintColor);
	}

	const float RandomScale = FMath::FRandRange(0.75f, 1.35f);
	SetActorLocationAndRotation(ConstrainedLoc, FRotator(CurrentPitchDeg, 0.0f, 0.0f), false, nullptr, ETeleportType::TeleportPhysics);
	SetActorScale3D(FVector(RandomScale, 1.0f, RandomScale));
	SetActorHiddenInGame(false);
	SetActorTickEnabled(true);
}

void APhysicFragmentActor::DeactivateFragment()
{
	bIsActive = false;
	RemainingLife = 0.0f;
	Velocity2D = FVector::ZeroVector;
	SetActorHiddenInGame(true);
	SetActorTickEnabled(false);
}

void APhysicFragmentActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bIsActive)
	{
		return;
	}

	RemainingLife -= DeltaTime;
	if (RemainingLife <= 0.0f)
	{
		if (UWorld* World = GetWorld())
		{
			if (UFragmentPoolSubsystem* Pool = World->GetSubsystem<UFragmentPoolSubsystem>())
			{
				Pool->ReturnFragmentToPool(this);
				return;
			}
		}
		DeactivateFragment();
		return;
	}

	// 2D 중력 가속도 및 공기 저항 적용 (XZ 평면)
	constexpr float GravityZ = -1950.0f;
	Velocity2D.Z += GravityZ * DeltaTime;
	Velocity2D.X *= FMath::Clamp(1.0f - (0.6f * DeltaTime), 0.8f, 1.0f);

	FVector NewLoc = GetActorLocation() + (Velocity2D * DeltaTime);
	NewLoc.Y = -8.0f; // Y축 평면 구속 유지

	// 바닥(Z = GroundFloorZ + 12.f) 충돌 및 탄성 바운스(Restitution) 처리
	const float FloorLimitZ = PhysicConstants::GroundFloorZ + 12.0f;
	if (NewLoc.Z < FloorLimitZ)
	{
		NewLoc.Z = FloorLimitZ;
		if (Velocity2D.Z < 0.0f)
		{
			Velocity2D.Z = -Velocity2D.Z * 0.56f; // 탄성 계수 0.56 바운스
			// 바닥에 튀면서 스크롤 방향(좌측) 마찰 가속 부여
			Velocity2D.X -= 140.0f;
			AngularSpeedDeg *= -0.75f;
		}
	}

	CurrentPitchDeg += AngularSpeedDeg * DeltaTime;
	SetActorLocationAndRotation(NewLoc, FRotator(CurrentPitchDeg, 0.0f, 0.0f));

	// 수명 후반부 페이드 아웃 및 축소 연출
	if (FragmentSprite && TotalLife > 0.0f)
	{
		const float AlphaRatio = FMath::Clamp(RemainingLife / (TotalLife * 0.45f), 0.0f, 1.0f);
		FLinearColor FadedColor = BaseTintColor;
		FadedColor.A = AlphaRatio;
		FragmentSprite->SetSpriteColor(FadedColor);
	}
}

