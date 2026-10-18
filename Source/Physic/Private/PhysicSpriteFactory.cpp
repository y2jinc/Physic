#include "PhysicSpriteFactory.h"
#include "PaperSprite.h"
#include "PaperFlipbook.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInterface.h"
#include "TextureResource.h"
#include "UObject/Package.h"

namespace
{
	TMap<FName, TStrongObjectPtr<UPaperSprite>> CachedSprites;
	TMap<FName, TStrongObjectPtr<UPaperFlipbook>> CachedFlipbooks;
	TMap<FName, TStrongObjectPtr<UTexture2D>> CachedTextures;

	void SetPixelSafe(TArray<FColor>& Pixels, int32 W, int32 H, int32 X, int32 Y, const FColor& Color)
	{
		if (X >= 0 && X < W && Y >= 0 && Y < H)
		{
			Pixels[Y * W + X] = Color;
		}
	}

	void FillRect(TArray<FColor>& Pixels, int32 W, int32 H, int32 X0, int32 Y0, int32 X1, int32 Y1, const FColor& Color)
	{
		const int32 StartX = FMath::Clamp(FMath::Min(X0, X1), 0, W - 1);
		const int32 EndX = FMath::Clamp(FMath::Max(X0, X1), 0, W - 1);
		const int32 StartY = FMath::Clamp(FMath::Min(Y0, Y1), 0, H - 1);
		const int32 EndY = FMath::Clamp(FMath::Max(Y0, Y1), 0, H - 1);
		for (int32 Y = StartY; Y <= EndY; ++Y)
		{
			for (int32 X = StartX; X <= EndX; ++X)
			{
				Pixels[Y * W + X] = Color;
			}
		}
	}

	void DrawCircle(TArray<FColor>& Pixels, int32 W, int32 H, int32 CX, int32 CY, int32 Radius, const FColor& FillColor, const FColor& BorderColor, int32 BorderThickness = 2)
	{
		const int32 R2 = Radius * Radius;
		const int32 InnerR = FMath::Max(0, Radius - BorderThickness);
		const int32 InnerR2 = InnerR * InnerR;
		for (int32 Y = CY - Radius; Y <= CY + Radius; ++Y)
		{
			for (int32 X = CX - Radius; X <= CX + Radius; ++X)
			{
				const int32 Dist2 = (X - CX) * (X - CX) + (Y - CY) * (Y - CY);
				if (Dist2 <= R2)
				{
					SetPixelSafe(Pixels, W, H, X, Y, (Dist2 >= InnerR2) ? BorderColor : FillColor);
				}
			}
		}
	}

	UPaperSprite* BuildCharacterFrameSprite(FName FrameKey, ECharacterStance Stance, bool bIsAttacking, EAttackType AttackType, int32 FrameIdx)
	{
		if (const TStrongObjectPtr<UPaperSprite>* Existing = CachedSprites.Find(FrameKey))
		{
			return Existing->Get();
		}

		constexpr int32 W = 64;
		constexpr int32 H = 64;
		TArray<FColor> Pixels;
		Pixels.Init(FColor(0, 0, 0, 0), W * H);

		const FColor Outline(20, 24, 34, 255);
		FColor GiColor(240, 244, 255, 255);
		FColor SkinColor(255, 214, 175, 255);
		FColor HeadbandColor(255, 62, 48, 255);
		FColor BeltColor(35, 42, 62, 255);

		if (Stance == ECharacterStance::Dodging)
		{
			GiColor = FColor(80, 235, 255, 210);
			SkinColor = FColor(140, 245, 255, 210);
			HeadbandColor = FColor(0, 180, 255, 230);
		}
		else if (Stance == ECharacterStance::Stunned)
		{
			GiColor = FColor(255, 190, 90, 255);
			HeadbandColor = FColor(255, 230, 0, 255);
		}

		const int32 BobY = (FrameIdx % 2 == 1 && Stance == ECharacterStance::Standing && !bIsAttacking) ? -2 : 0;
		const int32 CrouchOffset = (Stance == ECharacterStance::Crouching) ? 14 : 0;

		// 머리 (Head) & 붉은 머리띠 (Headband)
		const int32 HeadY = 14 + BobY + CrouchOffset;
		FillRect(Pixels, W, H, 22, HeadY - 7, 39, HeadY + 7, Outline);
		FillRect(Pixels, W, H, 24, HeadY - 5, 37, HeadY + 5, SkinColor);
		// 머리띠 및 뒤로 휘날리는 꼬리
		FillRect(Pixels, W, H, 22, HeadY - 4, 39, HeadY - 1, HeadbandColor);
		FillRect(Pixels, W, H, 10 - (FrameIdx * 2), HeadY - 3, 22, HeadY + 1, HeadbandColor);
		// 눈 (우측 응시)
		FillRect(Pixels, W, H, 33, HeadY - 1, 36, HeadY + 1, Outline);

		// 몸통 도복 (Torso)
		const int32 TorsoTop = HeadY + 7;
		const int32 TorsoBottom = (Stance == ECharacterStance::Crouching) ? 49 : 43 + BobY;
		FillRect(Pixels, W, H, 19, TorsoTop, 41, TorsoBottom, Outline);
		FillRect(Pixels, W, H, 21, TorsoTop + 2, 39, TorsoBottom - 2, GiColor);
		// 검은 띠 (Belt)
		FillRect(Pixels, W, H, 20, TorsoBottom - 5, 40, TorsoBottom - 2, BeltColor);

		// 다리 및 공격 모션
		if (bIsAttacking && AttackType == EAttackType::Punch)
		{
			// 스트레이트 주먹 뻗기! (우측으로 강렬한 붉은/황금 글러브/주먹 돌출)
			FillRect(Pixels, W, H, 38, TorsoTop + 2, 54, TorsoTop + 11, Outline);
			FillRect(Pixels, W, H, 39, TorsoTop + 4, 48, TorsoTop + 9, SkinColor);
			DrawCircle(Pixels, W, H, 54, TorsoTop + 6, 8, FColor(255, 75, 35, 255), FColor(255, 225, 80, 255), 2);

			// 하체 지지
			FillRect(Pixels, W, H, 20, TorsoBottom, 28, 59, Outline);
			FillRect(Pixels, W, H, 22, TorsoBottom, 26, 57, GiColor);
			FillRect(Pixels, W, H, 33, TorsoBottom, 43, 59, Outline);
			FillRect(Pixels, W, H, 35, TorsoBottom, 41, 57, GiColor);
		}
		else if (bIsAttacking && AttackType == EAttackType::Kick)
		{
			// 날카로운 전방 발차기! (푸른/청록 오라를 두른 발이 우측으로 뻗음)
			FillRect(Pixels, W, H, 21, TorsoBottom, 29, 59, Outline);
			FillRect(Pixels, W, H, 23, TorsoBottom, 27, 57, GiColor);

			// 뻗은 다리 + 푸른 오라 임팩트
			FillRect(Pixels, W, H, 36, TorsoTop + 6, 59, TorsoTop + 17, FColor(20, 175, 255, 255));
			FillRect(Pixels, W, H, 38, TorsoTop + 8, 55, TorsoTop + 15, GiColor);
			DrawCircle(Pixels, W, H, 56, TorsoTop + 11, 6, FColor(60, 220, 255, 255), FColor(220, 250, 255, 255), 2);
		}
		else if (Stance == ECharacterStance::Crouching)
		{
			// 낮은 슬라이딩/숙이기 자세
			FillRect(Pixels, W, H, 18, 48, 48, 59, Outline);
			FillRect(Pixels, W, H, 20, 50, 46, 57, GiColor);
		}
		else if (Stance == ECharacterStance::Jumping)
		{
			// 공중 점프 자세 (무릎 접기)
			FillRect(Pixels, W, H, 20, TorsoBottom, 30, 54, Outline);
			FillRect(Pixels, W, H, 22, TorsoBottom, 28, 52, GiColor);
			FillRect(Pixels, W, H, 32, TorsoBottom - 2, 42, 51, Outline);
			FillRect(Pixels, W, H, 34, TorsoBottom, 40, 49, GiColor);
		}
		else
		{
			// 기본 달리기 다리 교차
			const int32 LegShift = (FrameIdx % 2 == 0) ? 5 : -5;
			FillRect(Pixels, W, H, 23 - LegShift, TorsoBottom, 31 - LegShift, 59, Outline);
			FillRect(Pixels, W, H, 25 - LegShift, TorsoBottom, 29 - LegShift, 57, GiColor);
			FillRect(Pixels, W, H, 31 + LegShift, TorsoBottom, 39 + LegShift, 59, Outline);
			FillRect(Pixels, W, H, 33 + LegShift, TorsoBottom, 37 + LegShift, 57, GiColor);
		}

		// 경직(Stunned) 상태일 때 머리 위 노란 별 표시
		if (Stance == ECharacterStance::Stunned)
		{
			DrawCircle(Pixels, W, H, 22, 5, 3, FColor(255, 240, 40, 255), Outline, 1);
			DrawCircle(Pixels, W, H, 38, 4, 3, FColor(255, 120, 30, 255), Outline, 1);
		}

		return UPhysicSpriteFactory::CreateSpriteFromPixels(FrameKey, W, H, 230.0f, 230.0f, Pixels);
	}
}

UMaterialInterface* UPhysicSpriteFactory::GetDefaultUnlitSpriteMaterial()
{
	static TWeakObjectPtr<UMaterialInterface> CachedMat;
	if (!CachedMat.IsValid())
	{
		UMaterialInterface* Loaded = LoadObject<UMaterialInterface>(nullptr, TEXT("/Paper2D/TranslucentUnlitSpriteMaterial.TranslucentUnlitSpriteMaterial"));
		if (!Loaded)
		{
			Loaded = LoadObject<UMaterialInterface>(nullptr, TEXT("/Paper2D/MaskedUnlitSpriteMaterial.MaskedUnlitSpriteMaterial"));
		}
		if (!Loaded)
		{
			Loaded = LoadObject<UMaterialInterface>(nullptr, TEXT("/Paper2D/DefaultSpriteMaterial.DefaultSpriteMaterial"));
		}
		CachedMat = Loaded;
	}
	return CachedMat.Get();
}

UPaperSprite* UPhysicSpriteFactory::CreateSpriteFromPixels(FName SpriteName, int32 TexWidth, int32 TexHeight, float WidthUU, float HeightUU, const TArray<FColor>& Pixels)
{
	if (const TStrongObjectPtr<UPaperSprite>* Existing = CachedSprites.Find(SpriteName))
	{
		return Existing->Get();
	}

	UTexture2D* RuntimeTex = UTexture2D::CreateTransient(TexWidth, TexHeight, PF_B8G8R8A8);
	if (RuntimeTex)
	{
		RuntimeTex->Filter = TF_Nearest;
		RuntimeTex->SRGB = true;
		RuntimeTex->NeverStream = true;

		if (FTexturePlatformData* PlatformData = RuntimeTex->GetPlatformData())
		{
			if (PlatformData->Mips.Num() > 0)
			{
				void* MipData = PlatformData->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
				if (MipData && Pixels.Num() == TexWidth * TexHeight)
				{
					FMemory::Memcpy(MipData, Pixels.GetData(), Pixels.Num() * sizeof(FColor));
				}
				PlatformData->Mips[0].BulkData.Unlock();
			}
		}
		RuntimeTex->UpdateResource();
		CachedTextures.Add(SpriteName, TStrongObjectPtr<UTexture2D>(RuntimeTex));
	}

	UPaperSprite* NewSprite = NewObject<UPaperSprite>(GetTransientPackage(), SpriteName, RF_Public | RF_Transient);
	if (!NewSprite)
	{
		return nullptr;
	}

#if WITH_EDITOR
	FSpriteAssetInitParameters InitParams;
	InitParams.Texture = RuntimeTex;
	InitParams.Offset = FIntPoint::ZeroValue;
	InitParams.Dimension = FIntPoint(TexWidth, TexHeight);
	InitParams.SetPixelsPerUnrealUnit(static_cast<float>(TexWidth) / FMath::Max(1.0f, WidthUU));
	InitParams.DefaultMaterialOverride = GetDefaultUnlitSpriteMaterial();
	// bRebuildData = false로 호출하고 BakedRenderData를 직접 채워 런타임/에디터 모두에서 안전하게 렌더링
	NewSprite->InitializeSprite(InitParams, false);
#endif

	NewSprite->AlternateMaterialSplitIndex = INDEX_NONE;
	const float HalfW = WidthUU * 0.5f;
	const float HalfH = HeightUU * 0.5f;

	// Paper2D BakedRenderData: XY = Pivot 기준 XZ 좌표, ZW = UV (0..1)
	NewSprite->BakedRenderData.Reset(6);
	NewSprite->BakedRenderData.Add(FVector4(-HalfW, -HalfH, 0.0f, 1.0f));
	NewSprite->BakedRenderData.Add(FVector4(HalfW, -HalfH, 1.0f, 1.0f));
	NewSprite->BakedRenderData.Add(FVector4(HalfW, HalfH, 1.0f, 0.0f));

	NewSprite->BakedRenderData.Add(FVector4(-HalfW, -HalfH, 0.0f, 1.0f));
	NewSprite->BakedRenderData.Add(FVector4(HalfW, HalfH, 1.0f, 0.0f));
	NewSprite->BakedRenderData.Add(FVector4(-HalfW, HalfH, 0.0f, 0.0f));

	CachedSprites.Add(SpriteName, TStrongObjectPtr<UPaperSprite>(NewSprite));
	return NewSprite;
}

UPaperFlipbook* UPhysicSpriteFactory::GetCharacterFlipbook(ECharacterStance Stance, bool bIsAttacking, EAttackType AttackType)
{
	const FString KeyStr = FString::Printf(TEXT("FB_Char_%d_%d_%d"),
		static_cast<int32>(Stance),
		bIsAttacking ? 1 : 0,
		static_cast<int32>(AttackType));
	const FName FlipbookKey(*KeyStr);

	if (const TStrongObjectPtr<UPaperFlipbook>* Existing = CachedFlipbooks.Find(FlipbookKey))
	{
		return Existing->Get();
	}

	UPaperFlipbook* Flipbook = NewObject<UPaperFlipbook>(GetTransientPackage(), FlipbookKey, RF_Public | RF_Transient);
	if (!Flipbook)
	{
		return nullptr;
	}

	const FName Frame0Key(*FString::Printf(TEXT("Spr_Char_%d_%d_%d_0"), static_cast<int32>(Stance), bIsAttacking ? 1 : 0, static_cast<int32>(AttackType)));
	const FName Frame1Key(*FString::Printf(TEXT("Spr_Char_%d_%d_%d_1"), static_cast<int32>(Stance), bIsAttacking ? 1 : 0, static_cast<int32>(AttackType)));

	UPaperSprite* Frame0 = BuildCharacterFrameSprite(Frame0Key, Stance, bIsAttacking, AttackType, 0);
	UPaperSprite* Frame1 = BuildCharacterFrameSprite(Frame1Key, Stance, bIsAttacking, AttackType, 1);

	{
		FScopedFlipbookMutator Mutator(Flipbook);
		Mutator.FramesPerSecond = bIsAttacking ? 14.0f : 8.0f;
		Mutator.KeyFrames.Reset();

		FPaperFlipbookKeyFrame KF0;
		KF0.Sprite = Frame0;
		KF0.FrameRun = 1;
		Mutator.KeyFrames.Add(KF0);

		FPaperFlipbookKeyFrame KF1;
		KF1.Sprite = Frame1;
		KF1.FrameRun = 1;
		Mutator.KeyFrames.Add(KF1);
	}

	CachedFlipbooks.Add(FlipbookKey, TStrongObjectPtr<UPaperFlipbook>(Flipbook));
	return Flipbook;
}

UPaperSprite* UPhysicSpriteFactory::GetAttackSlashSprite(EAttackType AttackType)
{
	const FName Key = (AttackType == EAttackType::Punch) ? TEXT("Spr_Attack_PunchImpact") : TEXT("Spr_Attack_KickArc");
	if (const TStrongObjectPtr<UPaperSprite>* Existing = CachedSprites.Find(Key))
	{
		return Existing->Get();
	}

	constexpr int32 W = 64;
	constexpr int32 H = 64;
	TArray<FColor> Pixels;
	Pixels.Init(FColor(0, 0, 0, 0), W * H);

	if (AttackType == EAttackType::Punch)
	{
		// 주먹 타격: 폭발형 붉은/황금 임팩트 스타
		DrawCircle(Pixels, W, H, 32, 32, 26, FColor(255, 95, 25, 220), FColor(255, 240, 110, 255), 4);
		DrawCircle(Pixels, W, H, 36, 32, 14, FColor(255, 245, 160, 255), FColor(255, 255, 255, 255), 2);
	}
	else
	{
		// 발차기 타격: 초승달 형태의 푸른/청록 쇼크웨이브 아크
		DrawCircle(Pixels, W, H, 28, 32, 28, FColor(30, 180, 255, 220), FColor(190, 250, 255, 255), 5);
		DrawCircle(Pixels, W, H, 18, 32, 22, FColor(0, 0, 0, 0), FColor(0, 0, 0, 0), 0);
	}

	return CreateSpriteFromPixels(Key, W, H, 145.0f, 145.0f, Pixels);
}

UPaperSprite* UPhysicSpriteFactory::GetFlyingObjectSprite(EObjectWeakness Weakness)
{
	const FName Key(*FString::Printf(TEXT("Spr_FlyingObj_%d"), static_cast<int32>(Weakness)));
	if (const TStrongObjectPtr<UPaperSprite>* Existing = CachedSprites.Find(Key))
	{
		return Existing->Get();
	}

	constexpr int32 W = 64;
	constexpr int32 H = 64;
	TArray<FColor> Pixels;
	Pixels.Init(FColor(0, 0, 0, 0), W * H);

	const FColor DarkOutline(20, 22, 30, 255);

	switch (Weakness)
	{
	case EObjectWeakness::PunchOnly:
	{
		// [주먹 약점] 붉은/주황 테두리 나무 상자 + 중앙 주먹/크랙 마크
		FillRect(Pixels, W, H, 6, 6, 57, 57, FColor(255, 68, 34, 255));
		FillRect(Pixels, W, H, 10, 10, 53, 53, FColor(185, 115, 52, 255));
		// 나무 판자 무늬 & 대각선 지지대
		FillRect(Pixels, W, H, 10, 23, 53, 25, FColor(120, 68, 24, 255));
		FillRect(Pixels, W, H, 10, 39, 53, 41, FColor(120, 68, 24, 255));
		DrawCircle(Pixels, W, H, 32, 32, 11, FColor(255, 80, 40, 255), FColor(255, 235, 120, 255), 2);
		break;
	}
	case EObjectWeakness::KickOnly:
	{
		// [발차기 약점] 푸른/청록 테두리 강철 드럼통/타이어 + 우측 반사 화살표 마크
		DrawCircle(Pixels, W, H, 32, 32, 27, FColor(48, 86, 128, 255), FColor(30, 195, 255, 255), 5);
		FillRect(Pixels, W, H, 14, 20, 50, 23, FColor(150, 215, 255, 255));
		FillRect(Pixels, W, H, 14, 41, 50, 44, FColor(150, 215, 255, 255));
		// 중앙 푸른 코어
		DrawCircle(Pixels, W, H, 32, 32, 9, FColor(40, 220, 255, 255), FColor(230, 255, 255, 255), 2);
		break;
	}
	case EObjectWeakness::FreeHit:
	{
		// [피버 만능 타격] 황금빛 크리스탈 타겟
		DrawCircle(Pixels, W, H, 32, 32, 27, FColor(255, 205, 35, 255), FColor(255, 250, 180, 255), 5);
		DrawCircle(Pixels, W, H, 32, 32, 14, FColor(255, 245, 130, 255), DarkOutline, 2);
		break;
	}
	case EObjectWeakness::BossArmored:
	{
		// [복합 장갑 코어] 외부 붉은/골드 중장갑 + 내부 푸른 발차기 반사 코어 (1타 주먹J -> 2타 발차기K)
		FillRect(Pixels, W, H, 3, 3, 60, 60, FColor(255, 180, 30, 255));
		FillRect(Pixels, W, H, 7, 7, 56, 56, FColor(220, 50, 25, 255));
		FillRect(Pixels, W, H, 12, 12, 51, 51, FColor(75, 38, 28, 255));
		// 내부에 빛나는 푸른 반사 코어
		DrawCircle(Pixels, W, H, 32, 32, 14, FColor(25, 185, 255, 255), FColor(220, 250, 255, 255), 3);
		break;
	}
	case EObjectWeakness::HazardUnbreakable:
	default:
	{
		// [파괴 불가 위험물] 보라/검은 가시 철구
		DrawCircle(Pixels, W, H, 32, 32, 22, FColor(38, 24, 52, 255), FColor(215, 45, 255, 255), 4);
		// 상하좌우 및 대각선 가시 돌기
		FillRect(Pixels, W, H, 29, 1, 35, 11, FColor(225, 60, 255, 255));
		FillRect(Pixels, W, H, 29, 53, 35, 63, FColor(225, 60, 255, 255));
		FillRect(Pixels, W, H, 1, 29, 11, 35, FColor(225, 60, 255, 255));
		FillRect(Pixels, W, H, 53, 29, 63, 35, FColor(225, 60, 255, 255));
		// 붉은 경고 코어
		DrawCircle(Pixels, W, H, 32, 32, 7, FColor(255, 30, 80, 255), FColor(255, 200, 220, 255), 2);
		break;
	}
	}

	return CreateSpriteFromPixels(Key, W, H, 96.0f, 96.0f, Pixels);
}

UPaperSprite* UPhysicSpriteFactory::GetAuraRingSprite(float RadiusUU)
{
	const FName Key(*FString::Printf(TEXT("Spr_AuraRing_%d"), FMath::RoundToInt(RadiusUU)));
	if (const TStrongObjectPtr<UPaperSprite>* Existing = CachedSprites.Find(Key))
	{
		return Existing->Get();
	}

	constexpr int32 W = 64;
	constexpr int32 H = 64;
	TArray<FColor> Pixels;
	Pixels.Init(FColor(0, 0, 0, 0), W * H);

	DrawCircle(Pixels, W, H, 32, 32, 30, FColor(255, 255, 255, 55), FColor(255, 255, 255, 235), 4);
	return CreateSpriteFromPixels(Key, W, H, RadiusUU * 2.0f, RadiusUU * 2.0f, Pixels);
}

UPaperSprite* UPhysicSpriteFactory::GetFragmentSprite(int32 VariantIndex)
{
	const int32 ClampedIdx = FMath::Abs(VariantIndex) % 4;
	const FName Key(*FString::Printf(TEXT("Spr_Fragment_%d"), ClampedIdx));
	if (const TStrongObjectPtr<UPaperSprite>* Existing = CachedSprites.Find(Key))
	{
		return Existing->Get();
	}

	constexpr int32 W = 32;
	constexpr int32 H = 32;
	TArray<FColor> Pixels;
	Pixels.Init(FColor(0, 0, 0, 0), W * H);

	// 날카로운 파편 조각 픽셀 형태 생성 (SetSpriteColor로 약점 색상이 곱해짐)
	for (int32 Y = 4; Y < 28; ++Y)
	{
		const int32 Span = (ClampedIdx % 2 == 0) ? FMath::Max(2, 14 - FMath::Abs(Y - 16)) : FMath::Max(3, 12 - (Y / 3));
		for (int32 X = 16 - Span; X <= 16 + Span; ++X)
		{
			const bool bBorder = (X == 16 - Span || X == 16 + Span || Y == 4 || Y == 27);
			SetPixelSafe(Pixels, W, H, X, Y, bBorder ? FColor(255, 255, 255, 255) : FColor(220, 225, 235, 255));
		}
	}

	return CreateSpriteFromPixels(Key, W, H, 28.0f, 22.0f, Pixels);
}

UPaperSprite* UPhysicSpriteFactory::GetQuadSprite(FName KeyName, float WidthUU, float HeightUU, FColor PrimaryColor, FColor SecondaryColor, bool bCheckerboard)
{
	if (const TStrongObjectPtr<UPaperSprite>* Existing = CachedSprites.Find(KeyName))
	{
		return Existing->Get();
	}

	constexpr int32 W = 32;
	constexpr int32 H = 32;
	TArray<FColor> Pixels;
	Pixels.SetNumUninitialized(W * H);

	for (int32 Y = 0; Y < H; ++Y)
	{
		for (int32 X = 0; X < W; ++X)
		{
			if (bCheckerboard)
			{
				const bool bAlt = ((X / 8) + (Y / 8)) % 2 == 0;
				Pixels[Y * W + X] = bAlt ? PrimaryColor : SecondaryColor;
			}
			else
			{
				const float Alpha = static_cast<float>(Y) / static_cast<float>(H - 1);
				Pixels[Y * W + X] = FColor(
					FMath::Lerp(PrimaryColor.R, SecondaryColor.R, Alpha),
					FMath::Lerp(PrimaryColor.G, SecondaryColor.G, Alpha),
					FMath::Lerp(PrimaryColor.B, SecondaryColor.B, Alpha),
					FMath::Lerp(PrimaryColor.A, SecondaryColor.A, Alpha));
			}
		}
	}

	return CreateSpriteFromPixels(KeyName, W, H, WidthUU, HeightUU, Pixels);
}

