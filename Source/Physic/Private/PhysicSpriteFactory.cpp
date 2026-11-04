#include "PhysicSpriteFactory.h"
#include "PaperSprite.h"
#include "PaperFlipbook.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInterface.h"
#include "TextureResource.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"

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

	struct FSegment2D
	{
		float X0, Y0, R0;
		float X1, Y1, R1;
	};

	void BlendPixelSafe(TArray<FColor>& Pixels, int32 W, int32 H, int32 X, int32 Y, const FColor& Src)
	{
		if (X < 0 || X >= W || Y < 0 || Y >= H || Src.A == 0)
		{
			return;
		}
		if (Src.A == 255)
		{
			Pixels[Y * W + X] = Src;
			return;
		}
		FColor& Dst = Pixels[Y * W + X];
		const float Alpha = static_cast<float>(Src.A) / 255.0f;
		const float InvA = 1.0f - Alpha;
		Dst.R = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Src.R * Alpha + Dst.R * InvA), 0, 255));
		Dst.G = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Src.G * Alpha + Dst.G * InvA), 0, 255));
		Dst.B = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Src.B * Alpha + Dst.B * InvA), 0, 255));
		Dst.A = static_cast<uint8>(FMath::Clamp(FMath::Max<int32>(Dst.A, Src.A), 0, 255));
	}

	// 관절이 매끄럽게 이어지는 2-Pass(외곽선 -> 3톤 셀쉐이딩 내부 채우기) 다관절 인체 부위 렌더러
	void DrawArticulatedChain(
		TArray<FColor>& Pixels, int32 W, int32 H,
		TArrayView<const FSegment2D> Segments,
		const FColor& BaseColor,
		const FColor& HighlightColor,
		const FColor& ShadowColor,
		const FColor& OutlineColor,
		float OutlineWidth = 2.0f)
	{
		if (Segments.Num() == 0)
		{
			return;
		}

		float MinX = static_cast<float>(W), MinY = static_cast<float>(H);
		float MaxX = 0.0f, MaxY = 0.0f;
		for (const FSegment2D& Seg : Segments)
		{
			const float MaxR = FMath::Max(Seg.R0, Seg.R1) + OutlineWidth + 2.0f;
			MinX = FMath::Min(MinX, FMath::Min(Seg.X0, Seg.X1) - MaxR);
			MinY = FMath::Min(MinY, FMath::Min(Seg.Y0, Seg.Y1) - MaxR);
			MaxX = FMath::Max(MaxX, FMath::Max(Seg.X0, Seg.X1) + MaxR);
			MaxY = FMath::Max(MaxY, FMath::Max(Seg.Y0, Seg.Y1) + MaxR);
		}

		const int32 StartX = FMath::Clamp(FMath::FloorToInt(MinX), 0, W - 1);
		const int32 EndX = FMath::Clamp(FMath::CeilToInt(MaxX), 0, W - 1);
		const int32 StartY = FMath::Clamp(FMath::FloorToInt(MinY), 0, H - 1);
		const int32 EndY = FMath::Clamp(FMath::CeilToInt(MaxY), 0, H - 1);

		for (int32 Y = StartY; Y <= EndY; ++Y)
		{
			for (int32 X = StartX; X <= EndX; ++X)
			{
				const float PX = static_cast<float>(X) + 0.5f;
				const float PY = static_cast<float>(Y) + 0.5f;

				float BestSignedDist = 9999.0f;
				float BestLightDot = 0.0f;

				for (const FSegment2D& Seg : Segments)
				{
					const float DX = Seg.X1 - Seg.X0;
					const float DY = Seg.Y1 - Seg.Y0;
					const float LenSq = DX * DX + DY * DY;
					const float T = (LenSq > 0.0001f)
						? FMath::Clamp(((PX - Seg.X0) * DX + (PY - Seg.Y0) * DY) / LenSq, 0.0f, 1.0f)
						: 0.0f;
					const float CX = Seg.X0 + T * DX;
					const float CY = Seg.Y0 + T * DY;
					const float Radius = FMath::Lerp(Seg.R0, Seg.R1, T);
					const float Dist = FMath::Sqrt((PX - CX) * (PX - CX) + (PY - CY) * (PY - CY));
					const float SignedDist = Dist - Radius;

					if (SignedDist < BestSignedDist)
					{
						BestSignedDist = SignedDist;
						const float InvR = 1.0f / FMath::Max(1.0f, Radius);
						// 우상단 조명 기준 노멀 내적
						BestLightDot = ((PX - CX) * 0.58f - (PY - CY) * 0.81f) * InvR;
					}
				}

				if (BestSignedDist <= 0.0f)
				{
					const FColor& Picked = (BestLightDot > 0.34f)
						? HighlightColor
						: ((BestLightDot < -0.26f) ? ShadowColor : BaseColor);
					BlendPixelSafe(Pixels, W, H, X, Y, Picked);
				}
				else if (BestSignedDist <= OutlineWidth)
				{
					BlendPixelSafe(Pixels, W, H, X, Y, OutlineColor);
				}
			}
		}
	}

	void DrawSingleCapsule(
		TArray<FColor>& Pixels, int32 W, int32 H,
		float X0, float Y0, float R0, float X1, float Y1, float R1,
		const FColor& BaseColor, const FColor& HighlightColor, const FColor& ShadowColor, const FColor& OutlineColor,
		float OutlineWidth = 2.0f)
	{
		const FSegment2D Seg{ X0, Y0, R0, X1, Y1, R1 };
		DrawArticulatedChain(Pixels, W, H, MakeArrayView(&Seg, 1), BaseColor, HighlightColor, ShadowColor, OutlineColor, OutlineWidth);
	}

	void DrawTriangleFilled(
		TArray<FColor>& Pixels, int32 W, int32 H,
		float X0, float Y0, float X1, float Y1, float X2, float Y2,
		const FColor& FillColor, const FColor& OutlineColor)
	{
		const int32 MinX = FMath::Clamp(FMath::FloorToInt(FMath::Min3(X0, X1, X2) - 1.0f), 0, W - 1);
		const int32 MaxX = FMath::Clamp(FMath::CeilToInt(FMath::Max3(X0, X1, X2) + 1.0f), 0, W - 1);
		const int32 MinY = FMath::Clamp(FMath::FloorToInt(FMath::Min3(Y0, Y1, Y2) - 1.0f), 0, H - 1);
		const int32 MaxY = FMath::Clamp(FMath::CeilToInt(FMath::Max3(Y0, Y1, Y2) + 1.0f), 0, H - 1);

		auto EdgeFn = [](float AX, float AY, float BX, float BY, float PX, float PY)
		{
			return (PX - AX) * (BY - AY) - (PY - AY) * (BX - AX);
		};

		const float Area = EdgeFn(X0, Y0, X1, Y1, X2, Y2);
		if (FMath::Abs(Area) < 0.001f)
		{
			return;
		}
		const float Sign = (Area > 0.0f) ? 1.0f : -1.0f;

		for (int32 Y = MinY; Y <= MaxY; ++Y)
		{
			for (int32 X = MinX; X <= MaxX; ++X)
			{
				const float PX = static_cast<float>(X) + 0.5f;
				const float PY = static_cast<float>(Y) + 0.5f;
				const float E0 = EdgeFn(X0, Y0, X1, Y1, PX, PY) * Sign;
				const float E1 = EdgeFn(X1, Y1, X2, Y2, PX, PY) * Sign;
				const float E2 = EdgeFn(X2, Y2, X0, Y0, PX, PY) * Sign;
				if (E0 >= 0.0f && E1 >= 0.0f && E2 >= 0.0f)
				{
					const bool bNearEdge = (E0 < 18.0f || E1 < 18.0f || E2 < 18.0f);
					BlendPixelSafe(Pixels, W, H, X, Y, bNearEdge ? OutlineColor : FillColor);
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

		// 128x128 고해상도 다관절 인체 도트/셀쉐이딩 캔버스
		constexpr int32 W = 128;
		constexpr int32 H = 128;
		TArray<FColor> Pixels;
		Pixels.Init(FColor(0, 0, 0, 0), W * H);

		const uint8 Alpha = (Stance == ECharacterStance::Dodging) ? 225 : 255;
		const FColor Outline(18, 20, 30, Alpha);

		// 피부 3톤
		FColor SkinBase(255, 206, 168, Alpha);
		FColor SkinLight(255, 232, 206, Alpha);
		FColor SkinShadow(214, 148, 108, Alpha);

		// 민소매 무술 도복(Gi) 3톤
		FColor GiBase(240, 245, 255, Alpha);
		FColor GiLight(255, 255, 255, Alpha);
		FColor GiShadow(176, 192, 220, Alpha);

		// 붉은 머리띠 & 파이터 글러브 3톤
		FColor RedBase(235, 42, 38, Alpha);
		FColor RedLight(255, 110, 90, Alpha);
		FColor RedShadow(155, 18, 22, Alpha);

		// 머리카락 & 검은 띠/무술화
		const FColor HairBase(28, 34, 52, Alpha);
		const FColor HairLight(72, 86, 124, Alpha);
		const FColor BeltBase(36, 40, 56, Alpha);
		const FColor BeltLight(76, 84, 112, Alpha);
		const FColor GoldColor(255, 215, 60, Alpha);

		if (Stance == ECharacterStance::Dodging)
		{
			// 백스텝 무적(I-Frame) 시 청록빛 잔상 림라이트 가미
			GiLight = FColor(160, 248, 255, Alpha);
			RedBase = FColor(20, 195, 255, Alpha);
			RedLight = FColor(165, 245, 255, Alpha);
		}
		else if (Stance == ECharacterStance::Stunned)
		{
			GiBase = FColor(255, 220, 155, Alpha);
			SkinBase = FColor(255, 190, 150, Alpha);
		}

		// --- 1. 자세 및 4프레임 애니메이션별 인체 관절 좌표 계산 ---
		const float Phase = static_cast<float>(FrameIdx % 4) * (PI * 0.5f);
		const float SinP = FMath::Sin(Phase);
		const float CosP = FMath::Cos(Phase);

		// 기본(서서 달리기/전투 스탠스) 관절 좌표 (바닥 Y = 120)
		float HipX = 56.0f, HipY = 74.0f;
		float ChestX = 60.0f, ChestY = 48.0f;
		float HeadX = 63.0f, HeadY = 27.0f;

		// 뒷다리 (Left Leg) & 앞다리 (Right Leg)
		float LKnX = 48.0f, LKnY = 96.0f, LAnkX = 42.0f, LAnkY = 117.0f, LFootX = 50.0f, LFootY = 120.0f;
		float RKnX = 66.0f, RKnY = 95.0f, RAnkX = 64.0f, RAnkY = 117.0f, RFootX = 74.0f, RFootY = 120.0f;

		// 뒷팔 (Left Arm) & 앞팔 (Right Arm)
		float LShX = ChestX - 4.0f, LShY = ChestY - 4.0f;
		float LElbX = 52.0f, LElbY = 58.0f, LWristX = 68.0f, LWristY = 50.0f, LFistX = 73.0f, LFistY = 47.0f;

		float RShX = ChestX + 2.0f, RShY = ChestY - 3.0f;
		float RElbX = 48.0f, RElbY = 60.0f, RWristX = 64.0f, RWristY = 53.0f, RFistX = 70.0f, RFistY = 50.0f;

		if (bIsAttacking && AttackType == EAttackType::Punch)
		{
			// [주먹 타격 자세] 허리를 회전하며 우측 전방으로 정권 찌르기 / 숙인 상태면 어퍼컷!
			const bool bUppercut = (Stance == ECharacterStance::Crouching);
			const float Thrust = (FrameIdx == 0) ? 0.82f : ((FrameIdx == 1) ? 1.0f : 0.92f);

			HipX = 52.0f; HipY = bUppercut ? 84.0f : 77.0f;
			ChestX = 62.0f; ChestY = bUppercut ? 60.0f : 50.0f;
			HeadX = 66.0f; HeadY = bUppercut ? 39.0f : 29.0f;

			// 넓게 디딘 무술 런지 하체
			LKnX = 41.0f; LKnY = 98.0f; LAnkX = 32.0f; LAnkY = 117.0f; LFootX = 40.0f; LFootY = 120.0f;
			RKnX = 72.0f; RKnY = 96.0f; RAnkX = 74.0f; RAnkY = 117.0f; RFootX = 84.0f; RFootY = 120.0f;

			// 왼팔: 허리 옆에 강하게 당긴 히키테(Hikite) 자세
			LShX = ChestX - 6.0f; LShY = ChestY - 3.0f;
			LElbX = 40.0f; LElbY = ChestY + 9.0f;
			LWristX = 49.0f; LWristY = ChestY + 14.0f;
			LFistX = 53.0f; LFistY = ChestY + 14.0f;

			// 오른팔: 전방으로 쭉 뻗은 스트레이트 / 어퍼컷!
			RShX = ChestX + 4.0f; RShY = ChestY - 3.0f;
			const float TargetY = bUppercut ? (ChestY - 16.0f) : (ChestY - 3.0f);
			RElbX = RShX + 18.0f * Thrust; RElbY = FMath::Lerp(RShY, TargetY, 0.5f);
			RWristX = RShX + 38.0f * Thrust; RWristY = TargetY;
			RFistX = RShX + 47.0f * Thrust; RFistY = TargetY;
		}
		else if (bIsAttacking && AttackType == EAttackType::Kick)
		{
			// [발차기 타격 자세] 왼발을 축으로 삼고 오른발을 전방으로 강력하게 옆차기/돌려차기!
			const float KickExt = (FrameIdx == 0) ? 0.85f : ((FrameIdx == 1) ? 1.0f : 0.93f);
			const bool bLowKick = (Stance == ECharacterStance::Crouching);
			const bool bJumpKick = (Stance == ECharacterStance::Jumping);

			HipX = 50.0f; HipY = bLowKick ? 84.0f : (bJumpKick ? 68.0f : 74.0f);
			ChestX = 44.0f; ChestY = HipY - 25.0f;
			HeadX = 47.0f; HeadY = ChestY - 20.0f;

			// 지지하는 축발 (뒷다리)
			LKnX = 47.0f; LKnY = HipY + 22.0f;
			LAnkX = 45.0f; LAnkY = bJumpKick ? 104.0f : 117.0f;
			LFootX = 53.0f; LFootY = bJumpKick ? 108.0f : 120.0f;

			// 전방으로 뻗어 차는 오른발!
			const float KickTargetY = bLowKick ? 78.0f : (bJumpKick ? 82.0f : 52.0f);
			RKnX = HipX + 24.0f * KickExt; RKnY = FMath::Lerp(HipY, KickTargetY, 0.55f);
			RAnkX = HipX + 52.0f * KickExt; RAnkY = KickTargetY;
			RFootX = RAnkX + 11.0f; RFootY = KickTargetY - 4.0f;

			// 상체 균형을 잡는 가드 양팔
			LShX = ChestX - 3.0f; LShY = ChestY - 3.0f;
			LElbX = 33.0f; LElbY = ChestY + 8.0f; LWristX = 42.0f; LWristY = ChestY + 2.0f; LFistX = 46.0f; LFistY = ChestY;
			RShX = ChestX + 4.0f; RShY = ChestY - 2.0f;
			RElbX = 55.0f; RElbY = ChestY + 10.0f; RWristX = 66.0f; RWristY = ChestY + 4.0f; RFistX = 70.0f; RFistY = ChestY + 2.0f;
		}
		else if (Stance == ECharacterStance::Crouching)
		{
			// [숙이기 자세] 상·중단 장애물을 피하며 하단 타격을 준비하는 낮은 무술 기마/호권 자세
			const float Breathe = (FrameIdx % 2 == 0) ? 0.0f : 2.0f;
			HipX = 50.0f; HipY = 92.0f + Breathe;
			ChestX = 60.0f; ChestY = 70.0f + Breathe;
			HeadX = 66.0f; HeadY = 50.0f + Breathe;

			LKnX = 38.0f; LKnY = 106.0f; LAnkX = 30.0f; LAnkY = 117.0f; LFootX = 38.0f; LFootY = 120.0f;
			RKnX = 72.0f; RKnY = 98.0f; RAnkX = 68.0f; RAnkY = 117.0f; RFootX = 78.0f; RFootY = 120.0f;

			LShX = ChestX - 4.0f; LShY = ChestY - 3.0f;
			LElbX = 46.0f; LElbY = 82.0f; LWristX = 56.0f; LWristY = 84.0f; LFistX = 61.0f; LFistY = 83.0f;

			RShX = ChestX + 3.0f; RShY = ChestY - 2.0f;
			RElbX = 66.0f; RElbY = 82.0f; RWristX = 79.0f; RWristY = 76.0f; RFistX = 84.0f; RFistY = 74.0f;
		}
		else if (Stance == ECharacterStance::Jumping)
		{
			// [점프 자세] 한쪽 무릎을 가슴 높이로 역동적으로 끌어올린 공중 체공 무술 자세
			const float FloatOffset = (FrameIdx % 2 == 0) ? -2.0f : 1.0f;
			HipX = 54.0f; HipY = 70.0f + FloatOffset;
			ChestX = 58.0f; ChestY = 45.0f + FloatOffset;
			HeadX = 62.0f; HeadY = 24.0f + FloatOffset;

			LKnX = 44.0f; LKnY = 88.0f; LAnkX = 36.0f; LAnkY = 105.0f; LFootX = 43.0f; LFootY = 110.0f;
			RKnX = 73.0f; RKnY = 66.0f; RAnkX = 63.0f; RAnkY = 86.0f; RFootX = 72.0f; RFootY = 90.0f;

			LShX = ChestX - 4.0f; LShY = ChestY - 3.0f;
			LElbX = 44.0f; LElbY = 52.0f; LWristX = 54.0f; LWristY = 42.0f; LFistX = 58.0f; LFistY = 39.0f;

			RShX = ChestX + 3.0f; RShY = ChestY - 3.0f;
			RElbX = 66.0f; RElbY = 54.0f; RWristX = 78.0f; RWristY = 45.0f; RFistX = 82.0f; RFistY = 42.0f;
		}
		else if (Stance == ECharacterStance::Dodging)
		{
			// [회피/백스텝 자세] 상체를 뒤로 날렵하게 젖히며 흘려보내는 잔상 회피 동작
			HipX = 54.0f; HipY = 76.0f;
			ChestX = 43.0f; ChestY = 50.0f;
			HeadX = 39.0f; HeadY = 29.0f;

			LKnX = 40.0f; LKnY = 97.0f; LAnkX = 34.0f; LAnkY = 117.0f; LFootX = 43.0f; LFootY = 120.0f;
			RKnX = 66.0f; RKnY = 96.0f; RAnkX = 72.0f; RAnkY = 117.0f; RFootX = 82.0f; RFootY = 120.0f;

			LShX = ChestX - 3.0f; LShY = ChestY - 3.0f;
			LElbX = 31.0f; LElbY = 60.0f; LWristX = 42.0f; LWristY = 48.0f; LFistX = 46.0f; LFistY = 45.0f;

			RShX = ChestX + 3.0f; RShY = ChestY - 2.0f;
			RElbX = 52.0f; RElbY = 60.0f; RWristX = 65.0f; RWristY = 50.0f; RFistX = 70.0f; RFistY = 47.0f;
		}
		else if (Stance == ECharacterStance::Stunned)
		{
			// [가드 경직 자세] 충격으로 상체가 뒤로 젖혀지고 양팔이 벌어진 피격/경직 모션
			const float ShakeX = (FrameIdx % 2 == 0) ? -2.0f : 2.0f;
			HipX = 54.0f + ShakeX; HipY = 77.0f;
			ChestX = 46.0f + ShakeX; ChestY = 52.0f;
			HeadX = 42.0f + ShakeX; HeadY = 31.0f;

			LKnX = 42.0f; LKnY = 98.0f; LAnkX = 38.0f; LAnkY = 117.0f; LFootX = 46.0f; LFootY = 120.0f;
			RKnX = 64.0f; RKnY = 98.0f; RAnkX = 66.0f; RAnkY = 117.0f; RFootX = 75.0f; RFootY = 120.0f;

			LShX = ChestX - 4.0f; LShY = ChestY - 2.0f;
			LElbX = 30.0f; LElbY = 48.0f; LWristX = 22.0f; LWristY = 38.0f; LFistX = 20.0f; LFistY = 34.0f;

			RShX = ChestX + 4.0f; RShY = ChestY - 2.0f;
			RElbX = 62.0f; RElbY = 54.0f; RWristX = 74.0f; RWristY = 44.0f; RFistX = 78.0f; RFistY = 40.0f;
		}
		else
		{
			// [기본 4프레임 러닝 & 파이팅 스텝] 자연스러운 양다리 교차 질주 + 가드 팔 리듬
			const float BobY = (FrameIdx % 2 == 0) ? -2.5f : 1.5f;
			HipX = 54.0f; HipY = 74.0f + BobY;
			ChestX = 59.0f; ChestY = 48.0f + BobY;
			HeadX = 62.0f; HeadY = 27.0f + BobY;

			// 다리 4프레임 러닝 사이클 (SinP / CosP 위상차로 무릎 굽힘과 발 착지 표현)
			LKnX = HipX - 2.0f - SinP * 12.0f;
			LKnY = 95.0f + CosP * 3.0f;
			LAnkX = LKnX - 4.0f - SinP * 10.0f;
			LAnkY = 116.0f - FMath::Max(0.0f, -SinP) * 9.0f;
			LFootX = LAnkX + 9.0f;
			LFootY = LAnkY + 3.0f;

			RKnX = HipX + 4.0f + SinP * 12.0f;
			RKnY = 95.0f - CosP * 3.0f;
			RAnkX = RKnX - 2.0f + SinP * 10.0f;
			RAnkY = 116.0f - FMath::Max(0.0f, SinP) * 9.0f;
			RFootX = RAnkX + 9.0f;
			RFootY = RAnkY + 3.0f;

			// 양팔: 복서/무도가 가드 자세로 다리와 반박자 리듬
			LShX = ChestX - 3.0f; LShY = ChestY - 3.0f;
			LElbX = 52.0f + SinP * 4.0f; LElbY = 58.0f + BobY;
			LWristX = 69.0f + SinP * 4.0f; LWristY = 47.0f + BobY;
			LFistX = LWristX + 4.0f; LFistY = LWristY - 2.0f;

			RShX = ChestX + 2.0f; RShY = ChestY - 2.0f;
			RElbX = 47.0f - SinP * 5.0f; RElbY = 61.0f + BobY;
			RWristX = 63.0f - SinP * 5.0f; RWristY = 53.0f + BobY;
			RFistX = RWristX + 5.0f; RFistY = RWristY - 2.0f;
		}

		// --- 2. 레이어 순서대로 인체 렌더링 (Back -> Front) ---

		// [Layer 1] 바람에 휘날리는 붉은 머리띠 리본 두 가닥 (머리 뒤쪽)
		{
			const float KnotX = HeadX - 10.0f;
			const float KnotY = HeadY - 4.0f;
			const float Wave1 = FMath::Sin(Phase) * 4.0f;
			const float Wave2 = FMath::Cos(Phase) * 4.0f;
			const FSegment2D UpperTail[2] = {
				{ KnotX, KnotY, 3.2f, KnotX - 13.0f, KnotY + 1.0f + Wave1, 2.8f },
				{ KnotX - 13.0f, KnotY + 1.0f + Wave1, 2.8f, KnotX - 26.0f, KnotY + 4.0f - Wave2, 1.8f }
			};
			const FSegment2D LowerTail[2] = {
				{ KnotX, KnotY + 2.0f, 3.0f, KnotX - 11.0f, KnotY + 7.0f - Wave1, 2.5f },
				{ KnotX - 11.0f, KnotY + 7.0f - Wave1, 2.5f, KnotX - 22.0f, KnotY + 12.0f + Wave2, 1.6f }
			};
			DrawArticulatedChain(Pixels, W, H, UpperTail, RedBase, RedLight, RedShadow, Outline, 1.8f);
			DrawArticulatedChain(Pixels, W, H, LowerTail, RedShadow, RedBase, RedShadow, Outline, 1.8f);
		}

		// [Layer 2] 뒷팔 (Left Arm: 어깨 -> 팔꿈치 -> 손목 -> 글러브 주먹)
		{
			const FSegment2D BackArm[2] = {
				{ LShX, LShY, 5.8f, LElbX, LElbY, 4.8f },
				{ LElbX, LElbY, 4.8f, LWristX, LWristY, 4.0f }
			};
			DrawArticulatedChain(Pixels, W, H, BackArm, SkinShadow, SkinBase, SkinShadow, Outline, 2.0f);
			DrawSingleCapsule(Pixels, W, H, LWristX, LWristY, 4.8f, LFistX, LFistY, 5.6f, RedShadow, RedBase, RedShadow, Outline, 2.0f);
		}

		// [Layer 3] 뒷다리 (Left Leg: 골반 -> 무릎 -> 발목 도복 바지 + 무술화)
		{
			const FSegment2D BackLeg[2] = {
				{ HipX - 2.0f, HipY, 8.2f, LKnX, LKnY, 6.8f },
				{ LKnX, LKnY, 7.2f, LAnkX, LAnkY - 4.0f, 5.2f }
			};
			DrawArticulatedChain(Pixels, W, H, BackLeg, GiShadow, GiBase, GiShadow, Outline, 2.0f);
			// 발목 붕대 & 검은 무술화
			DrawSingleCapsule(Pixels, W, H, LAnkX, LAnkY - 5.0f, 3.8f, LAnkX, LAnkY, 3.6f, GiBase, GiLight, GiShadow, Outline, 1.8f);
			DrawSingleCapsule(Pixels, W, H, LAnkX - 1.0f, LAnkY, 4.2f, LFootX, LFootY, 3.6f, BeltBase, BeltLight, Outline, Outline, 1.8f);
		}

		// [Layer 4] 목(Neck) & 역삼각형 무술 도복 상체(Torso) & 검은 띠(Obi)
		{
			// 근육질 목
			DrawSingleCapsule(Pixels, W, H, ChestX, ChestY - 6.0f, 5.8f, HeadX - 1.0f, HeadY + 7.0f, 5.0f, SkinBase, SkinLight, SkinShadow, Outline, 2.0f);

			// 역삼각형 상체 도복 (골반 -> 허리 -> 가슴/어깨)
			const float WaistX = FMath::Lerp(HipX, ChestX, 0.42f);
			const float WaistY = FMath::Lerp(HipY, ChestY, 0.42f);
			const FSegment2D TorsoSegs[2] = {
				{ HipX, HipY, 9.8f, WaistX, WaistY, 9.2f },
				{ WaistX, WaistY, 9.2f, ChestX, ChestY, 12.2f }
			};
			DrawArticulatedChain(Pixels, W, H, TorsoSegs, GiBase, GiLight, GiShadow, Outline, 2.2f);

			// 도복 V넥 앞섶 & 노출된 가슴 근육 (인체 디테일)
			DrawTriangleFilled(Pixels, W, H,
				ChestX - 1.0f, ChestY - 9.0f,
				ChestX + 9.0f, ChestY - 8.0f,
				ChestX + 4.0f, ChestY + 5.0f,
				SkinBase, RedBase);

			// 허리 검은 띠(Black Belt) & 매듭/늘어진 띠 자락
			DrawSingleCapsule(Pixels, W, H, WaistX - 9.0f, WaistY + 4.0f, 3.2f, WaistX + 9.0f, WaistY + 4.0f, 3.2f, BeltBase, BeltLight, Outline, Outline, 1.8f);
			DrawSingleCapsule(Pixels, W, H, WaistX + 3.0f, WaistY + 5.0f, 2.8f, WaistX + 6.0f - SinP * 3.0f, WaistY + 17.0f, 2.2f, BeltBase, BeltLight, Outline, Outline, 1.5f);
		}

		// [Layer 5] 앞다리 (Right Leg: 골반 -> 무릎 -> 발목 도복 바지 + 무술화/발차기 오라)
		{
			const FSegment2D FrontLeg[2] = {
				{ HipX + 2.0f, HipY, 8.6f, RKnX, RKnY, 7.0f },
				{ RKnX, RKnY, 7.5f, RAnkX, RAnkY - 4.0f, 5.4f }
			};
			DrawArticulatedChain(Pixels, W, H, FrontLeg, GiBase, GiLight, GiShadow, Outline, 2.0f);
			DrawSingleCapsule(Pixels, W, H, RAnkX, RAnkY - 5.0f, 4.0f, RAnkX, RAnkY, 3.8f, GiLight, GiLight, GiBase, Outline, 1.8f);
			DrawSingleCapsule(Pixels, W, H, RAnkX - 1.0f, RAnkY, 4.4f, RFootX, RFootY, 3.8f, BeltBase, BeltLight, Outline, Outline, 1.8f);

			if (bIsAttacking && AttackType == EAttackType::Kick)
			{
				// 발차기 타격 시 발끝에 푸른 소닉 붐 충격파 오라 표시
				DrawCircle(Pixels, W, H, FMath::RoundToInt(RFootX), FMath::RoundToInt(RFootY), 11, FColor(40, 210, 255, 190), FColor(220, 252, 255, 255), 3);
			}
		}

		// [Layer 6] 사람 머리(두상/턱선), 귀, 눈/눈썹/코/입, 붉은 머리띠 & 뾰족한 무도가 헤어스타일
		{
			// 두상(Cranium)에서 턱(Jaw/Chin)으로 이어지는 입체적인 사람 얼굴 윤곽
			const FSegment2D HeadShape[2] = {
				{ HeadX - 1.0f, HeadY - 3.0f, 9.8f, HeadX + 2.5f, HeadY + 4.5f, 8.2f },
				{ HeadX - 3.5f, HeadY + 1.0f, 4.0f, HeadX - 7.5f, HeadY + 1.5f, 3.2f } // 사람 귀(Ear)
			};
			DrawArticulatedChain(Pixels, W, H, HeadShape, SkinBase, SkinLight, SkinShadow, Outline, 2.0f);

			// 오똑한 코(Nose) & 턱 라인 강조
			DrawSingleCapsule(Pixels, W, H, HeadX + 7.0f, HeadY - 1.0f, 1.8f, HeadX + 10.5f, HeadY + 1.8f, 1.6f, SkinLight, SkinLight, SkinShadow, Outline, 1.2f);

			// 눈(Eye) & 날카로운 눈썹(Eyebrow) & 입(Mouth)
			const int32 EyeX = FMath::RoundToInt(HeadX + 4.0f);
			const int32 EyeY = FMath::RoundToInt(HeadY);
			// 흰자위 & 눈동자 & 하이라이트
			FillRect(Pixels, W, H, EyeX - 1, EyeY - 1, EyeX + 3, EyeY + 1, FColor(255, 255, 255, Alpha));
			FillRect(Pixels, W, H, EyeX + 1, EyeY - 1, EyeX + 3, EyeY + 1, Outline);
			SetPixelSafe(Pixels, W, H, EyeX + 1, EyeY - 1, FColor(255, 255, 255, Alpha));
			// 짙은 눈썹
			FillRect(Pixels, W, H, EyeX - 2, EyeY - 3, EyeX + 4, EyeY - 2, HairBase);
			// 입 (공격 시 기합을 외치는 입, 평상시 다부진 입매)
			if (bIsAttacking || Stance == ECharacterStance::Stunned)
			{
				FillRect(Pixels, W, H, EyeX, EyeY + 4, EyeX + 3, EyeY + 6, FColor(160, 40, 45, Alpha));
			}
			else
			{
				FillRect(Pixels, W, H, EyeX, EyeY + 5, EyeX + 3, EyeY + 5, Outline);
			}

			// 이마를 감싸는 붉은 머리띠 (Headband)
			DrawSingleCapsule(Pixels, W, H, HeadX - 9.0f, HeadY - 5.0f, 3.0f, HeadX + 8.5f, HeadY - 4.5f, 2.8f, RedBase, RedLight, RedShadow, Outline, 1.6f);

			// 역동적인 뾰족 머리(Spiky Martial Artist Hair)
			DrawSingleCapsule(Pixels, W, H, HeadX - 6.0f, HeadY - 9.0f, 5.5f, HeadX + 5.0f, HeadY - 9.5f, 4.8f, HairBase, HairLight, HairBase, Outline, 1.8f);
			DrawTriangleFilled(Pixels, W, H, HeadX - 9.0f, HeadY - 7.0f, HeadX - 1.0f, HeadY - 8.0f, HeadX - 14.0f, HeadY - 16.0f, HairBase, Outline);
			DrawTriangleFilled(Pixels, W, H, HeadX - 4.0f, HeadY - 9.0f, HeadX + 4.0f, HeadY - 9.0f, HeadX - 5.0f, HeadY - 19.0f, HairLight, Outline);
			DrawTriangleFilled(Pixels, W, H, HeadX + 1.0f, HeadY - 9.0f, HeadX + 9.0f, HeadY - 7.0f, HeadX + 6.0f, HeadY - 18.0f, HairBase, Outline);
		}

		// [Layer 7] 앞팔 (Right Arm: 삼각근 어깨 -> 상완 이두근 -> 팔꿈치 -> 전완근 -> 손목 붕대 -> 오픈핑거 파이터 글러브)
		{
			const FSegment2D FrontArm[2] = {
				{ RShX, RShY, 6.4f, RElbX, RElbY, 5.2f },
				{ RElbX, RElbY, 5.4f, RWristX, RWristY, 4.4f }
			};
			DrawArticulatedChain(Pixels, W, H, FrontArm, SkinBase, SkinLight, SkinShadow, Outline, 2.0f);

			// 손목 흰색 테이핑 & 붉은/황금 무술 글러브
			DrawSingleCapsule(Pixels, W, H, RWristX - 2.0f, RWristY, 4.5f, RWristX + 1.0f, RWristY, 4.5f, GiLight, GiLight, GiShadow, Outline, 1.6f);
			const float GloveR = (bIsAttacking && AttackType == EAttackType::Punch) ? 8.5f : 5.8f;
			DrawSingleCapsule(Pixels, W, H, RWristX + 1.0f, RWristY, GloveR * 0.85f, RFistX, RFistY, GloveR, RedBase, RedLight, RedShadow, Outline, 2.0f);

			if (bIsAttacking && AttackType == EAttackType::Punch)
			{
				// 주먹 타격 시 강렬한 황금/화염 너클 오라 링
				DrawCircle(Pixels, W, H, FMath::RoundToInt(RFistX + 4.0f), FMath::RoundToInt(RFistY), 12, FColor(255, 95, 25, 195), GoldColor, 3);
			}
		}

		// 경직(Stunned) 상태일 때 머리 위를 도는 황금 별 표시
		if (Stance == ECharacterStance::Stunned)
		{
			const int32 StarShift = (FrameIdx % 2 == 0) ? -4 : 4;
			DrawCircle(Pixels, W, H, FMath::RoundToInt(HeadX - 10.0f) + StarShift, FMath::RoundToInt(HeadY - 21.0f), 4, GoldColor, Outline, 1);
			DrawCircle(Pixels, W, H, FMath::RoundToInt(HeadX + 10.0f) - StarShift, FMath::RoundToInt(HeadY - 23.0f), 4, FColor(255, 120, 30, 255), Outline, 1);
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
		RuntimeTex->AddressX = TA_Clamp;
		RuntimeTex->AddressY = TA_Clamp;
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

	// 패키징된 독립 실행 빌드(!WITH_EDITOR)에서도 BakedSourceTexture와 DefaultMaterial이 정상 바인딩되도록 리플렉션으로 주입
	if (FObjectPropertyBase* BakedTexProp = FindFProperty<FObjectPropertyBase>(UPaperSprite::StaticClass(), TEXT("BakedSourceTexture")))
	{
		BakedTexProp->SetObjectPropertyValue_InContainer(NewSprite, RuntimeTex);
	}
	if (FObjectPropertyBase* DefaultMatProp = FindFProperty<FObjectPropertyBase>(UPaperSprite::StaticClass(), TEXT("DefaultMaterial")))
	{
		DefaultMatProp->SetObjectPropertyValue_InContainer(NewSprite, GetDefaultUnlitSpriteMaterial());
	}
	if (FStructProperty* BakedDimProp = FindFProperty<FStructProperty>(UPaperSprite::StaticClass(), TEXT("BakedSourceDimension")))
	{
		if (FVector2D* DimPtr = BakedDimProp->ContainerPtrToValuePtr<FVector2D>(NewSprite))
		{
			*DimPtr = FVector2D(static_cast<float>(TexWidth), static_cast<float>(TexHeight));
		}
	}
	if (FFloatProperty* PpuProp = FindFProperty<FFloatProperty>(UPaperSprite::StaticClass(), TEXT("PixelsPerUnrealUnit")))
	{
		PpuProp->SetPropertyValue_InContainer(NewSprite, static_cast<float>(TexWidth) / FMath::Max(1.0f, WidthUU));
	}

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
	const FString KeyStr = FString::Printf(TEXT("FB_Char_V2_%d_%d_%d"),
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

	{
		FScopedFlipbookMutator Mutator(Flipbook);
		Mutator.FramesPerSecond = bIsAttacking ? 16.0f : 11.0f;
		Mutator.KeyFrames.Reset();

		for (int32 FrameIdx = 0; FrameIdx < 4; ++FrameIdx)
		{
			const FName FrameKey(*FString::Printf(TEXT("Spr_Char_V2_%d_%d_%d_%d"),
				static_cast<int32>(Stance),
				bIsAttacking ? 1 : 0,
				static_cast<int32>(AttackType),
				FrameIdx));
			UPaperSprite* FrameSprite = BuildCharacterFrameSprite(FrameKey, Stance, bIsAttacking, AttackType, FrameIdx);

			FPaperFlipbookKeyFrame KF;
			KF.Sprite = FrameSprite;
			KF.FrameRun = 1;
			Mutator.KeyFrames.Add(KF);
		}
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

UPaperSprite* UPhysicSpriteFactory::GetFloorTileSprite(float WidthUU, float HeightUU)
{
	const FName KeyName(TEXT("Stage_FloorTileDeck_V2"));
	if (const TStrongObjectPtr<UPaperSprite>* Existing = CachedSprites.Find(KeyName))
	{
		return Existing->Get();
	}

	constexpr int32 W = 128;
	constexpr int32 H = 64;
	TArray<FColor> Pixels;
	Pixels.SetNumUninitialized(W * H);

	for (int32 Y = 0; Y < H; ++Y)
	{
		// 수직 레이어 구성 (가로 방향 연속 띠 구조로 고속 횡스크롤 시 체커보드 스트로브/플리커링 원천 차단)
		FColor RowColor;
		if (Y <= 2)
		{
			// 최상단 표면 하이라이트 엣지 (캐릭터 착지/파편 바운스 표면)
			RowColor = FColor(88, 118, 165, 255);
		}
		else if (Y <= 5)
		{
			// 상단 강철 커브 베벨
			RowColor = FColor(58, 74, 108, 255);
		}
		else if (Y <= 20)
		{
			// 메인 주행 트랙 상판 (은은한 수직 그라데이션)
			const float T = static_cast<float>(Y - 6) / 14.0f;
			RowColor = FColor(
				FMath::Lerp(44, 36, T),
				FMath::Lerp(54, 45, T),
				FMath::Lerp(78, 66, T),
				255);
		}
		else if (Y <= 23)
		{
			// 중간 보강 빔 가이드 라인
			RowColor = FColor(28, 35, 52, 255);
		}
		else
		{
			// 하부 콘크리트/강철 지지대 그라데이션
			const float T = static_cast<float>(Y - 24) / static_cast<float>(H - 25);
			RowColor = FColor(
				FMath::Lerp(34, 20, T),
				FMath::Lerp(41, 25, T),
				FMath::Lerp(60, 38, T),
				255);
		}

		for (int32 X = 0; X < W; ++X)
		{
			FColor Pixel = RowColor;

			// 주행 속도감을 전달하되 눈이 피로하지 않은 부드러운 저대비 사선/수직 이음매 (타일당 2개 간격: 64px 주기)
			if (Y >= 6 && Y <= 20)
			{
				const int32 SlantX = (X + (Y - 6) / 2) % 64;
				if (SlantX >= 0 && SlantX <= 3)
				{
					Pixel = FColor(52, 64, 92, 255);
				}
				else if (SlantX == 4)
				{
					Pixel = FColor(31, 39, 57, 255);
				}
			}
			else if (Y >= 25)
			{
				// 하부 기둥 패널의 은은한 세로 홈 (64px 간격, 타일 경계 X=0/127을 피해 내부 X=32, 96에 배치하여 이음매 플리커링 제거)
				const int32 ModX = (X + 32) % 64;
				if (ModX == 0 || ModX == 1)
				{
					Pixel.R = static_cast<uint8>(FMath::Max(0, static_cast<int32>(Pixel.R) - 6));
					Pixel.G = static_cast<uint8>(FMath::Max(0, static_cast<int32>(Pixel.G) - 7));
					Pixel.B = static_cast<uint8>(FMath::Max(0, static_cast<int32>(Pixel.B) - 9));
				}
			}

			Pixels[Y * W + X] = Pixel;
		}
	}

	return CreateSpriteFromPixels(KeyName, W, H, WidthUU, HeightUU, Pixels);
}


