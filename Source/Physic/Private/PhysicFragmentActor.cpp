#include "PhysicFragmentActor.h"
#include "FragmentPoolSubsystem.h"
#include "PhysicSpriteFactory.h"
#include "PhysicTypes.h"
#include "PaperSpriteComponent.h"
#include "Components/SphereComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

APhysicFragmentActor::APhysicFragmentActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	PhysicsSphere = CreateDefaultSubobject<USphereComponent>(TEXT("PhysicsSphere"));
	PhysicsSphere->InitSphereRadius(11.0f);
	PhysicsSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// 2D 평면 구속 (비시뮬레이션 커스텀 2D 적분 전용이므로 불필요한 static DOF constraint 조인트 경고를 방지)
	PhysicsSphere->BodyInstance.bLockYTranslation = true;
	PhysicsSphere->BodyInstance.bLockXRotation = true;
	PhysicsSphere->BodyInstance.bLockZRotation = true;
	RootComponent = PhysicsSphere;

	FragmentSprite = CreateDefaultSubobject<UPaperSpriteComponent>(TEXT("FragmentSprite"));
	FragmentSprite->SetupAttachment(PhysicsSphere);
	FragmentSprite->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FragmentSprite->SetCastShadow(false);
	FragmentSprite->SetTranslucentSortPriority(30);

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

	// XZ 2D 평면 구속 강제 (Y = +8.0f로 카메라(Y=+1100) 쪽 전경에 표시)
	FVector ConstrainedLoc = SpawnLocation;
	ConstrainedLoc.Y = 8.0f;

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
	NewLoc.Y = 8.0f; // Y축 평면 구속 유지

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

// ============================================================================
// APhysicImpactRingActor (2D 충격파 링 + 월드 플로팅 텍스트 풀 액터)
// ============================================================================
APhysicImpactRingActor::APhysicImpactRingActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	RootComponent = RootScene;

	ShockwaveRingSprite = CreateDefaultSubobject<UPaperSpriteComponent>(TEXT("ShockwaveRingSprite"));
	ShockwaveRingSprite->SetupAttachment(RootScene);
	ShockwaveRingSprite->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ShockwaveRingSprite->SetCastShadow(false);
	ShockwaveRingSprite->SetTranslucentSortPriority(70);

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> UnlitTextMatFinder(TEXT("/Engine/EngineMaterials/UnlitText.UnlitText"));
	UMaterialInterface* UnlitTextMat = UnlitTextMatFinder.Succeeded() ? UnlitTextMatFinder.Object : nullptr;

	FloatingPopupShadowText = CreateDefaultSubobject<UTextRenderComponent>(TEXT("FloatingPopupShadowText"));
	FloatingPopupShadowText->SetupAttachment(RootScene);
	FloatingPopupShadowText->SetTranslucentSortPriority(79);
	FloatingPopupShadowText->SetHorizontalAlignment(EHTA_Center);
	FloatingPopupShadowText->SetVerticalAlignment(EVRTA_TextCenter);
	FloatingPopupShadowText->SetWorldSize(36.0f);
	FloatingPopupShadowText->SetRelativeRotation(FRotator(0.0f, 90.0f, 0.0f));
	FloatingPopupShadowText->SetRelativeLocation(FVector(2.5f, 5.2f, 35.5f));
	FloatingPopupShadowText->SetTextRenderColor(FColor(10, 12, 20, 255));
	if (UnlitTextMat)
	{
		FloatingPopupShadowText->SetTextMaterial(UnlitTextMat);
	}

	FloatingPopupText = CreateDefaultSubobject<UTextRenderComponent>(TEXT("FloatingPopupText"));
	FloatingPopupText->SetupAttachment(RootScene);
	FloatingPopupText->SetTranslucentSortPriority(80);
	FloatingPopupText->SetHorizontalAlignment(EHTA_Center);
	FloatingPopupText->SetVerticalAlignment(EVRTA_TextCenter);
	FloatingPopupText->SetWorldSize(36.0f);
	// 2D 사이드뷰 카메라(+Y 위치에서 -Y 방향을 바라봄)를 정면으로 향하도록 회전 설정
	FloatingPopupText->SetRelativeRotation(FRotator(0.0f, 90.0f, 0.0f));
	FloatingPopupText->SetRelativeLocation(FVector(0.0f, 6.0f, 38.0f));
	if (UnlitTextMat)
	{
		// 라이트 없는 2D 무대에서도 글씨가 검정으로 죽지 않도록 Unlit(Emissive) 텍스트 머티리얼 적용
		FloatingPopupText->SetTextMaterial(UnlitTextMat);
	}

	SetActorHiddenInGame(true);
}

void APhysicImpactRingActor::ActivateImpactRing(
	const FVector& SpawnLocation,
	const FLinearColor& RingColor,
	const FString& PopupLabel,
	float MaxRingScale,
	float DurationSeconds)
{
	bIsActive = true;
	TotalLife = FMath::Max(0.18f, DurationSeconds);
	RemainingLife = TotalLife;
	// 지나치게 거대하게 퍼지며 시야를 가리지 않도록 콤팩트한 격투 히트 스파크 크기(0.85~1.75배)로 압축
	TargetScale = FMath::Clamp(0.70f + (MaxRingScale * 0.24f), 0.85f, 1.75f);
	InitialPitchDeg = FMath::FRandRange(0.0f, 45.0f);
	BaseColor = RingColor;

	StartLocation = SpawnLocation;
	StartLocation.Y = 14.0f;
	SetActorLocation(StartLocation);

	if (ShockwaveRingSprite)
	{
		ShockwaveRingSprite->SetSprite(UPhysicSpriteFactory::GetImpactShockwaveSprite(64.0f));
		ShockwaveRingSprite->SetSpriteColor(FLinearColor::White);
		ShockwaveRingSprite->SetRelativeRotation(FRotator(InitialPitchDeg, 0.0f, 0.0f));
		ShockwaveRingSprite->SetRelativeScale3D(FVector(0.32f, 1.0f, 0.32f));
		ShockwaveRingSprite->SetVisibility(true);
	}

	const FLinearColor VividTextColor = FMath::Lerp(BaseColor, FLinearColor::White, 0.25f);
	if (FloatingPopupText)
	{
		FloatingPopupText->SetText(FText::FromString(PopupLabel));
		FloatingPopupText->SetTextRenderColor(VividTextColor.ToFColor(true));
		FloatingPopupText->SetRelativeLocation(FVector(0.0f, 6.0f, 36.0f));
		FloatingPopupText->SetVisibility(!PopupLabel.IsEmpty());
	}
	if (FloatingPopupShadowText)
	{
		FloatingPopupShadowText->SetText(FText::FromString(PopupLabel));
		FloatingPopupShadowText->SetTextRenderColor(FColor(10, 12, 22, 255));
		FloatingPopupShadowText->SetRelativeLocation(FVector(2.5f, 5.2f, 33.5f));
		FloatingPopupShadowText->SetVisibility(!PopupLabel.IsEmpty());
	}

	SetActorHiddenInGame(false);
	SetActorTickEnabled(true);
}

void APhysicImpactRingActor::DeactivateImpactRing()
{
	bIsActive = false;
	RemainingLife = 0.0f;
	SetActorHiddenInGame(true);
	SetActorTickEnabled(false);
}

void APhysicImpactRingActor::Tick(float DeltaTime)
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
				Pool->ReturnImpactRingToPool(this);
				return;
			}
		}
		DeactivateImpactRing();
		return;
	}

	const float Progress = FMath::Clamp(1.0f - (RemainingLife / TotalLife), 0.0f, 1.0f);
	const float EaseOut = 1.0f - FMath::Pow(1.0f - Progress, 2.5f);
	const float Alpha = FMath::Clamp(1.0f - FMath::Pow(Progress, 1.6f), 0.0f, 1.0f);

	if (ShockwaveRingSprite)
	{
		// 충격파는 초반 0.30초 내에 빠르고 날렵하게 번쩍였다가 사라져 화면을 깔끔하게 유지
		const float RingProgress = FMath::Clamp(Progress * 1.55f, 0.0f, 1.0f);
		if (RingProgress >= 1.0f)
		{
			ShockwaveRingSprite->SetVisibility(false);
		}
		else
		{
			const float RingEase = 1.0f - FMath::Pow(1.0f - RingProgress, 3.0f);
			const float CurScale = FMath::Lerp(0.32f, TargetScale, RingEase);
			ShockwaveRingSprite->SetRelativeScale3D(FVector(CurScale, 1.0f, CurScale));
			ShockwaveRingSprite->SetRelativeRotation(FRotator(InitialPitchDeg + RingEase * 18.0f, 0.0f, 0.0f));

			// 타격 직후 순백 히트 플래시 -> 속성 고유색으로 자연스럽게 전환하며 부드럽게 소멸
			const float ColorBlend = FMath::Clamp(RingProgress * 2.4f, 0.0f, 1.0f);
			FLinearColor Col = FMath::Lerp(FLinearColor::White, BaseColor, ColorBlend);
			Col.A = FMath::Clamp(1.0f - FMath::Pow(RingProgress, 1.5f), 0.0f, 1.0f) * 0.92f;
			ShockwaveRingSprite->SetSpriteColor(Col);
		}
	}

	if (FloatingPopupText && FloatingPopupText->IsVisible())
	{
		const float FloatZ = 36.0f + (EaseOut * 88.0f);
		const float PopScale = (Progress < 0.16f) ? FMath::Lerp(1.25f, 1.0f, Progress / 0.16f) : 1.0f;
		FloatingPopupText->SetRelativeLocation(FVector(0.0f, 6.0f, FloatZ));
		FloatingPopupText->SetRelativeScale3D(FVector(PopScale));
		FLinearColor TextCol = FMath::Lerp(BaseColor, FLinearColor::White, 0.25f);
		TextCol.A = Alpha;
		FloatingPopupText->SetTextRenderColor(TextCol.ToFColor(true));

		if (FloatingPopupShadowText)
		{
			FloatingPopupShadowText->SetRelativeLocation(FVector(2.5f, 5.2f, FloatZ - 2.5f));
			FloatingPopupShadowText->SetRelativeScale3D(FVector(PopScale));
		}
	}
}

