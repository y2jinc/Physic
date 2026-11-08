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
		const FColor& FillColor, const FColor& OutlineColor, float BorderPx = 1.2f)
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
		const float L0 = FMath::Max(1.0f, FMath::Sqrt((X1 - X0) * (X1 - X0) + (Y1 - Y0) * (Y1 - Y0)));
		const float L1 = FMath::Max(1.0f, FMath::Sqrt((X2 - X1) * (X2 - X1) + (Y2 - Y1) * (Y2 - Y1)));
		const float L2 = FMath::Max(1.0f, FMath::Sqrt((X0 - X2) * (X0 - X2) + (Y0 - Y2) * (Y0 - Y2)));

		for (int32 Y = MinY; Y <= MaxY; ++Y)
		{
			for (int32 X = MinX; X <= MaxX; ++X)
			{
				const float PX = static_cast<float>(X) + 0.5f;
				const float PY = static_cast<float>(Y) + 0.5f;
				const float D0 = (EdgeFn(X0, Y0, X1, Y1, PX, PY) * Sign) / L0;
				const float D1 = (EdgeFn(X1, Y1, X2, Y2, PX, PY) * Sign) / L1;
				const float D2 = (EdgeFn(X2, Y2, X0, Y0, PX, PY) * Sign) / L2;
				if (D0 >= 0.0f && D1 >= 0.0f && D2 >= 0.0f)
				{
					const bool bNearEdge = (D0 < BorderPx || D1 < BorderPx || D2 < BorderPx);
					BlendPixelSafe(Pixels, W, H, X, Y, bNearEdge ? OutlineColor : FillColor);
				}
			}
		}
	}

	// 찢어진 도복 바지 밑단(3단 돌기 포함) 단일 패스 체인 생성
	void BuildTornPantChain(
		float HipX, float HipY, float HipR,
		float KnX, float KnY, float KnR,
		float AnkX, float AnkY,
		float CuffDist, float AnkR,
		FSegment2D (&OutSegs)[5])
	{
		const float DX = AnkX - KnX;
		const float DY = AnkY - KnY;
		const float Len = FMath::Max(1.0f, FMath::Sqrt(DX * DX + DY * DY));
		const float UX = DX / Len;
		const float UY = DY / Len;
		const float NX = -UY;
		const float NY = UX;
		const float CX = AnkX - UX * CuffDist;
		const float CY = AnkY - UY * CuffDist;

		OutSegs[0] = { HipX, HipY, HipR, KnX, KnY, KnR };
		OutSegs[1] = { KnX, KnY, KnR + 0.2f, CX, CY, AnkR };
		OutSegs[2] = { CX - NX * 4.4f, CY - NY * 4.4f, 2.5f, CX - NX * 5.2f + UX * 3.8f, CY - NY * 5.2f + UY * 3.8f, 0.85f };
		OutSegs[3] = { CX, CY, 2.6f, CX + UX * 4.6f, CY + UY * 4.6f, 0.9f };
		OutSegs[4] = { CX + NX * 4.4f, CY + NY * 4.4f, 2.5f, CX + NX * 5.2f + UX * 3.4f, CY + NY * 5.2f + UY * 3.4f, 0.85f };
	}

	// 단일 패스 맨발 렌더링 (발목 경계 이음새 없이 뒤꿈치·아치·앞꿈치·엄지발가락 연결)
	void DrawBareFoot(
		TArray<FColor>& Pixels, int32 W, int32 H,
		float AX, float AY, float FX, float FY,
		const FColor& SkinB, const FColor& SkinL, const FColor& SkinS, const FColor& Outline)
	{
		const float DX = FX - AX;
		const float DY = FY - AY;
		const float Len = FMath::Max(1.0f, FMath::Sqrt(DX * DX + DY * DY));
		const float UX = DX / Len;
		const float UY = DY / Len;
		const float HeelX = AX - UX * 1.6f;
		const float HeelY = AY + 1.1f;
		const float MidX = FMath::Lerp(HeelX, FX, 0.52f);
		const float MidY = FMath::Lerp(HeelY, FY, 0.52f) - 0.3f;
		const float ToeX = FX + UX * 2.6f;
		const float ToeY = FY + UY * 2.0f;

		const FSegment2D FootSegs[5] = {
			{ AX, AY - 7.5f, 3.3f, AX, AY - 0.2f, 3.1f },
			{ AX, AY - 0.2f, 3.1f, HeelX, HeelY, 3.0f },
			{ HeelX, HeelY, 2.95f, MidX, MidY, 2.8f },
			{ MidX, MidY, 2.8f, FX, FY, 2.6f },
			{ FX, FY, 2.25f, ToeX, ToeY, 1.65f }
		};
		DrawArticulatedChain(Pixels, W, H, FootSegs, SkinB, SkinL, SkinS, Outline, 1.5f);
		SetPixelSafe(Pixels, W, H, FMath::RoundToInt(FX + UX * 0.5f), FMath::RoundToInt(FY - 1.2f), SkinS);
	}

	// 류 스타일 붉은 오픈핑거 파이터 글러브 (손바닥/엄지 피부 노출 + 등쪽 붉은 패드 쉘)
	void DrawRyuGlove(
		TArray<FColor>& Pixels, int32 W, int32 H,
		float WX, float WY, float FX, float FY,
		float RPad, bool bIsBackArm,
		const FColor& SkinBase, const FColor& SkinLight, const FColor& SkinShadow,
		const FColor& RedBase, const FColor& RedLight, const FColor& RedShadow,
		const FColor& Outline)
	{
		const FColor& SkC = bIsBackArm ? SkinShadow : SkinBase;
		const FColor& RdB = bIsBackArm ? RedShadow : RedBase;
		const FColor& RdL = bIsBackArm ? RedBase : RedLight;
		DrawSingleCapsule(Pixels, W, H, WX + 1.0f, WY + 2.2f, RPad * 0.56f, FX + 0.5f, FY + 2.6f, RPad * 0.58f, SkC, SkinLight, SkinShadow, Outline, 1.4f);
		DrawSingleCapsule(Pixels, W, H, WX - 0.5f, WY - 0.8f, RPad * 0.84f, FX, FY - 0.6f, RPad * 0.94f, RdB, RdL, RedShadow, Outline, 1.8f);
	}

	UPaperSprite* BuildCharacterFrameSprite(FName FrameKey, ECharacterStance Stance, bool bIsAttacking, EAttackType AttackType, int32 FrameIdx)
	{
		if (const TStrongObjectPtr<UPaperSprite>* Existing = CachedSprites.Find(FrameKey))
		{
			return Existing->Get();
		}

		// 128x128 고해상도 다관절 류 V3 무도가 도트/셀쉐이딩 캔버스
		constexpr int32 W = 128;
		constexpr int32 H = 128;
		constexpr int32 NumFrames = 4;
		const int32 Frame = ((FrameIdx % NumFrames) + NumFrames) % NumFrames;
		TArray<FColor> Pixels;
		Pixels.Init(FColor(0, 0, 0, 0), W * H);

		const uint8 Alpha = (Stance == ECharacterStance::Dodging) ? 225 : 255;
		const FColor Outline(18, 20, 28, Alpha);

		// 클래식 류 웜 태닝 피부 & 민소매 미표백 무술 도복(Gi)
		FColor SkinBase(236, 180, 138, Alpha);
		FColor SkinLight(252, 210, 174, Alpha);
		FColor SkinShadow(176, 114, 78, Alpha);

		FColor GiBase(236, 234, 226, Alpha);
		FColor GiLight(254, 252, 246, Alpha);
		FColor GiShadow(168, 166, 162, Alpha);

		// 붉은 머리띠 & 오픈핑거 글러브 3톤
		FColor RedBase(218, 36, 32, Alpha);
		FColor RedLight(250, 92, 74, Alpha);
		FColor RedShadow(142, 16, 18, Alpha);

		// 머리카락 & 검은 띠(Obi)
		const FColor HairBase(26, 26, 32, Alpha);
		const FColor HairLight(66, 68, 82, Alpha);
		const FColor BeltBase(28, 30, 36, Alpha);
		const FColor BeltLight(72, 76, 88, Alpha);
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
			SkinBase = FColor(245, 175, 138, Alpha);
		}

		// --- 1. 자세 및 4프레임 애니메이션별 인체 관절 좌표 계산 ---
		const float Phase = static_cast<float>(Frame) * (PI * 2.0f / static_cast<float>(NumFrames));
		const float SinP = FMath::Sin(Phase);
		const float CosP = FMath::Cos(Phase);

		float HipX = 54.0f, HipY = 74.0f;
		float ChestX = 60.0f, ChestY = 48.0f;
		float HeadX = 65.0f, HeadY = 27.0f;

		float LKnX = 45.5f, LKnY = 95.0f, LAnkX = 42.0f, LAnkY = 114.2f, LFootX = 51.0f, LFootY = 120.5f;
		float RKnX = 73.0f, RKnY = 95.0f, RAnkX = 71.0f, RAnkY = 119.2f, RFootX = 80.5f, RFootY = 115.6f;

		float LShX = 0.0f, LShY = 0.0f, LElbX = 0.0f, LElbY = 0.0f, LWristX = 0.0f, LWristY = 0.0f, LFistX = 0.0f, LFistY = 0.0f;
		float RShX = 0.0f, RShY = 0.0f, RElbX = 0.0f, RElbY = 0.0f, RWristX = 0.0f, RWristY = 0.0f, RFistX = 0.0f, RFistY = 0.0f;

		if (bIsAttacking && AttackType == EAttackType::Punch)
		{
			// [주먹 타격 자세] 허리를 회전하며 우측 전방으로 정권 찌르기 / 숙인 상태면 어퍼컷!
			const bool bUppercut = (Stance == ECharacterStance::Crouching);
			const float Thrust = (Frame == 0) ? 0.82f : ((Frame == 1) ? 1.0f : 0.92f);

			HipX = 52.0f; HipY = bUppercut ? 84.0f : 77.0f;
			ChestX = 62.0f; ChestY = bUppercut ? 60.0f : 50.0f;
			HeadX = 66.0f; HeadY = bUppercut ? 39.0f : 29.0f;

			// 넓게 디딘 맨발 런지 하체 (양발 전방 +X 정렬, 발뒤꿈치·앞꿈치 바닥 평행 착지)
			LKnX = 41.0f; LKnY = 98.0f; LAnkX = 32.0f; LAnkY = 119.0f; LFootX = 40.5f; LFootY = 120.5f;
			RKnX = 72.0f; RKnY = 96.0f; RAnkX = 75.0f; RAnkY = 119.0f; RFootX = 86.0f; RFootY = 120.5f;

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
			const float KickExt = (Frame == 0) ? 0.85f : ((Frame == 1) ? 1.0f : 0.93f);
			const bool bLowKick = (Stance == ECharacterStance::Crouching);
			const bool bJumpKick = (Stance == ECharacterStance::Jumping);

			HipX = 50.0f; HipY = bLowKick ? 84.0f : (bJumpKick ? 68.0f : 74.0f);
			ChestX = 44.0f; ChestY = HipY - 25.0f;
			HeadX = 47.0f; HeadY = ChestY - 20.0f;

			// 지지하는 축발 (뒷다리 맨발 전방 정렬)
			LKnX = 47.0f; LKnY = HipY + 22.0f;
			LAnkX = 45.0f; LAnkY = bJumpKick ? 105.0f : 119.0f;
			LFootX = 53.0f; LFootY = bJumpKick ? 109.0f : 120.5f;

			// 전방으로 뻗어 차는 오른발!
			const float KickTargetY = bLowKick ? 78.0f : (bJumpKick ? 82.0f : 52.0f);
			RKnX = HipX + 24.0f * KickExt; RKnY = FMath::Lerp(HipY, KickTargetY, 0.55f);
			RAnkX = HipX + 52.0f * KickExt; RAnkY = KickTargetY;
			RFootX = RAnkX + 10.0f; RFootY = KickTargetY - 3.0f;

			// 상체 균형을 잡는 가드 양팔
			LShX = ChestX - 3.0f; LShY = ChestY - 3.0f;
			LElbX = 33.0f; LElbY = ChestY + 8.0f; LWristX = 42.0f; LWristY = ChestY + 2.0f; LFistX = 46.0f; LFistY = ChestY;
			RShX = ChestX + 4.0f; RShY = ChestY - 2.0f;
			RElbX = 55.0f; RElbY = ChestY + 10.0f; RWristX = 66.0f; RWristY = ChestY + 4.0f; RFistX = 70.0f; RFistY = ChestY + 2.0f;
		}
		else if (Stance == ECharacterStance::Crouching)
		{
			// [숙이기 자세] 상·중단 장애물을 피하며 하단 타격을 준비하는 낮은 무술 자세
			const float Breathe = (Frame % 2 == 0) ? 0.0f : 2.0f;
			HipX = 50.0f; HipY = 92.0f + Breathe;
			ChestX = 60.0f; ChestY = 70.0f + Breathe;
			HeadX = 66.0f; HeadY = 50.0f + Breathe;

			LKnX = 39.0f; LKnY = 106.0f; LAnkX = 31.0f; LAnkY = 119.0f; LFootX = 39.5f; LFootY = 120.5f;
			RKnX = 72.0f; RKnY = 98.0f; RAnkX = 68.0f; RAnkY = 119.0f; RFootX = 78.5f; RFootY = 120.5f;

			LShX = ChestX - 4.0f; LShY = ChestY - 3.0f;
			LElbX = 46.0f; LElbY = 82.0f; LWristX = 57.0f; LWristY = 83.0f; LFistX = 62.0f; LFistY = 82.0f;

			RShX = ChestX + 3.0f; RShY = ChestY - 2.0f;
			RElbX = 65.0f; RElbY = 83.0f; RWristX = 78.0f; RWristY = 76.0f; RFistX = 83.0f; RFistY = 74.0f;
		}
		else if (Stance == ECharacterStance::Jumping)
		{
			// [점프 자세] 한쪽 무릎을 가슴 높이로 끌어올린 공중 체공 무술 자세
			const float FloatOffset = (Frame % 2 == 0) ? -2.0f : 1.0f;
			HipX = 54.0f; HipY = 70.0f + FloatOffset;
			ChestX = 58.0f; ChestY = 45.0f + FloatOffset;
			HeadX = 62.0f; HeadY = 24.0f + FloatOffset;

			LKnX = 44.0f; LKnY = 88.0f; LAnkX = 36.0f; LAnkY = 105.0f; LFootX = 43.5f; LFootY = 110.5f;
			RKnX = 73.0f; RKnY = 66.0f; RAnkX = 63.0f; RAnkY = 86.0f; RFootX = 72.0f; RFootY = 91.0f;

			LShX = ChestX - 4.0f; LShY = ChestY - 3.0f;
			LElbX = 44.0f; LElbY = 52.0f; LWristX = 55.0f; LWristY = 42.0f; LFistX = 60.0f; LFistY = 40.0f;

			RShX = ChestX + 3.0f; RShY = ChestY - 3.0f;
			RElbX = 64.0f; RElbY = 56.0f; RWristX = 77.0f; RWristY = 47.0f; RFistX = 82.0f; RFistY = 45.0f;
		}
		else if (Stance == ECharacterStance::Dodging)
		{
			// [회피/백스텝 자세] 상체를 뒤로 날렵하게 젖히며 흘려보내는 잔상 회피 동작
			HipX = 54.0f; HipY = 76.0f;
			ChestX = 43.0f; ChestY = 50.0f;
			HeadX = 39.0f; HeadY = 29.0f;

			LKnX = 40.0f; LKnY = 97.0f; LAnkX = 34.0f; LAnkY = 119.0f; LFootX = 43.0f; LFootY = 120.5f;
			RKnX = 66.0f; RKnY = 96.0f; RAnkX = 72.0f; RAnkY = 119.0f; RFootX = 83.0f; RFootY = 120.5f;

			LShX = ChestX - 3.0f; LShY = ChestY - 3.0f;
			LElbX = 31.0f; LElbY = 60.0f; LWristX = 42.0f; LWristY = 48.0f; LFistX = 46.0f; LFistY = 45.0f;

			RShX = ChestX + 3.0f; RShY = ChestY - 2.0f;
			RElbX = 52.0f; RElbY = 60.0f; RWristX = 65.0f; RWristY = 50.0f; RFistX = 70.0f; RFistY = 47.0f;
		}
		else if (Stance == ECharacterStance::Stunned)
		{
			// [가드 경직 자세] 충격으로 상체가 뒤로 젖혀지고 양팔이 벌어진 피격/경직 모션
			const float ShakeX = (Frame % 2 == 0) ? -2.0f : 2.0f;
			HipX = 54.0f + ShakeX; HipY = 77.0f;
			ChestX = 46.0f + ShakeX; ChestY = 52.0f;
			HeadX = 42.0f + ShakeX; HeadY = 31.0f;

			LKnX = 42.0f; LKnY = 98.0f; LAnkX = 37.0f; LAnkY = 119.0f; LFootX = 45.5f; LFootY = 120.5f;
			RKnX = 64.0f; RKnY = 98.0f; RAnkX = 66.0f; RAnkY = 119.0f; RFootX = 76.0f; RFootY = 120.5f;

			LShX = ChestX - 4.0f; LShY = ChestY - 2.0f;
			LElbX = 30.0f; LElbY = 48.0f; LWristX = 22.0f; LWristY = 38.0f; LFistX = 20.0f; LFistY = 34.0f;

			RShX = ChestX + 4.0f; RShY = ChestY - 2.0f;
			RElbX = 62.0f; RElbY = 54.0f; RWristX = 74.0f; RWristY = 44.0f; RFistX = 78.0f; RFistY = 40.0f;
		}
		else
		{
			// [류 V3 기본 스텝] 양발 위치(+X 전방 정렬)는 고정한 채 발목만 앞뒤(뒤꿈치↑ <-> 발끝↑)로 꺾는 4프레임 가라테 스탭
			static constexpr float BobYArr[4]   = {  0.4f,  1.2f,  0.0f, -0.6f };
			static constexpr float ShiftXArr[4] = { -0.8f,  0.2f,  1.0f,  0.0f };

			static constexpr float LKnXArr[4]   = { 45.5f, 46.5f, 46.5f, 45.5f };
			static constexpr float LAnkXArr[4]  = { 42.0f, 42.5f, 43.0f, 42.5f };
			static constexpr float LAnkYArr[4]  = {114.2f,119.0f,119.2f,119.0f };
			static constexpr float LFootXArr[4] = { 51.0f, 51.5f, 52.0f, 51.5f };
			static constexpr float LFootYArr[4] = {120.5f,120.5f,115.6f,120.5f };

			static constexpr float RKnXArr[4]   = { 73.0f, 74.5f, 75.5f, 74.0f };
			static constexpr float RAnkXArr[4]  = { 71.0f, 71.5f, 72.0f, 71.5f };
			static constexpr float RAnkYArr[4]  = {119.2f,119.0f,114.2f,119.0f };
			static constexpr float RFootXArr[4] = { 80.5f, 81.0f, 81.5f, 81.0f };
			static constexpr float RFootYArr[4] = {115.6f,120.5f,120.5f,120.5f };

			static constexpr float NearPumpY[4] = { -1.2f,  0.4f,  1.0f, -0.2f };
			static constexpr float LeadPumpX[4] = { -1.2f,  0.5f,  1.4f,  0.0f };

			const float BY = BobYArr[Frame];
			const float SX = ShiftXArr[Frame];
			const float NP = NearPumpY[Frame];
			const float LP = LeadPumpX[Frame];

			HipX = 54.0f + SX; HipY = 74.0f + BY;
			ChestX = 60.0f + SX; ChestY = 48.0f + BY;
			HeadX = 65.0f + SX; HeadY = 27.0f + BY;

			LKnX = LKnXArr[Frame]; LKnY = 95.0f + BY * 0.4f;
			LAnkX = LAnkXArr[Frame]; LAnkY = LAnkYArr[Frame];
			LFootX = LFootXArr[Frame]; LFootY = LFootYArr[Frame];

			RKnX = RKnXArr[Frame]; RKnY = 95.0f + BY * 0.4f;
			RAnkX = RAnkXArr[Frame]; RAnkY = RAnkYArr[Frame];
			RFootX = RFootXArr[Frame]; RFootY = RFootYArr[Frame];

			// 원위(앞쪽) 리드 가드 팔: 코~가슴 앞 콤팩트 가드
			LShX = ChestX + 9.0f; LShY = ChestY - 2.0f;
			LElbX = ChestX + 14.0f + LP * 0.5f; LElbY = ChestY + 8.0f + BY * 0.5f;
			LWristX = ChestX + 19.0f + LP; LWristY = ChestY + 2.0f - NP * 0.5f;
			LFistX = LWristX + 4.0f; LFistY = LWristY - 1.0f;

			// 근위(카메라쪽) 두꺼운 어깨·이두·팔뚝: 가슴~턱 앞 가드 (검은 띠 완전히 노출)
			RShX = ChestX - 10.0f; RShY = ChestY - 1.0f;
			RElbX = ChestX - 7.0f - LP * 0.4f; RElbY = ChestY + 12.0f + NP * 0.4f;
			RWristX = ChestX + 6.0f + LP * 0.5f; RWristY = ChestY + 1.0f + NP;
			RFistX = RWristX + 4.5f; RFistY = RWristY - 2.0f;
		}

		// --- 2. 레이어 순서대로 인체 렌더링 (Back -> Front) ---

		// [Layer 1] 바람에 휘날리는 붉은 머리띠 리본 두 가닥 (머리 뒤쪽)
		{
			const float KnotX = HeadX - 9.0f;
			const float KnotY = HeadY - 4.0f;
			const float Wave1 = SinP * 3.8f;
			const float Wave2 = CosP * 3.8f;
			const FSegment2D UpperTail[2] = {
				{ KnotX, KnotY, 3.0f, KnotX - 13.0f, KnotY + 2.0f + Wave1, 2.5f },
				{ KnotX - 13.0f, KnotY + 2.0f + Wave1, 2.5f, KnotX - 25.0f, KnotY + 6.0f - Wave2, 1.5f }
			};
			const FSegment2D LowerTail[2] = {
				{ KnotX, KnotY + 2.0f, 2.8f, KnotX - 11.0f, KnotY + 8.0f - Wave1, 2.2f },
				{ KnotX - 11.0f, KnotY + 8.0f - Wave1, 2.2f, KnotX - 21.0f, KnotY + 14.0f + Wave2, 1.4f }
			};
			DrawArticulatedChain(Pixels, W, H, UpperTail, RedBase, RedLight, RedShadow, Outline, 1.6f);
			DrawArticulatedChain(Pixels, W, H, LowerTail, RedShadow, RedBase, RedShadow, Outline, 1.6f);
		}

		// [Layer 2] 뒷팔 (Left Arm: 맨팔 전완근 + 붉은 류 글러브)
		{
			const FSegment2D BackArm[2] = {
				{ LShX, LShY, 5.8f, LElbX, LElbY, 4.8f },
				{ LElbX, LElbY, 4.8f, LWristX, LWristY, 4.1f }
			};
			DrawArticulatedChain(Pixels, W, H, BackArm, SkinShadow, SkinBase, SkinShadow, Outline, 1.9f);
			DrawRyuGlove(Pixels, W, H, LWristX, LWristY, LFistX, LFistY, 5.4f, true,
				SkinBase, SkinLight, SkinShadow, RedBase, RedLight, RedShadow, Outline);
		}

		// [Layer 3] 뒷다리 (맨발 선행 + 찢어진 도복 바지 밑단 단일 패스)
		{
			const FColor BackFootBase(
				static_cast<uint8>(FMath::RoundToInt(FMath::Lerp(static_cast<float>(SkinBase.R), static_cast<float>(SkinShadow.R), 0.35f))),
				static_cast<uint8>(FMath::RoundToInt(FMath::Lerp(static_cast<float>(SkinBase.G), static_cast<float>(SkinShadow.G), 0.35f))),
				static_cast<uint8>(FMath::RoundToInt(FMath::Lerp(static_cast<float>(SkinBase.B), static_cast<float>(SkinShadow.B), 0.35f))),
				Alpha);
			DrawBareFoot(Pixels, W, H, LAnkX, LAnkY, LFootX, LFootY, BackFootBase, SkinBase, SkinShadow, Outline);

			FSegment2D BackPantSegs[5];
			BuildTornPantChain(HipX - 2.5f, HipY + 1.5f, 8.2f, LKnX, LKnY, 8.6f, LAnkX, LAnkY, 6.4f, 7.2f, BackPantSegs);
			DrawArticulatedChain(Pixels, W, H, BackPantSegs, GiShadow, GiBase, GiShadow, Outline, 1.9f);
		}

		// [Layer 4 & 5] 도복 상체 + 앞다리 (발차기/점프만 앞다리를 위로, 지상 자세는 도복 밑단이 골반을 덮음)
		const float WaistX = FMath::Lerp(HipX, ChestX, 0.42f);
		const float WaistY = FMath::Lerp(HipY, ChestY, 0.42f);

		auto RenderFrontLeg = [&]()
		{
			DrawBareFoot(Pixels, W, H, RAnkX, RAnkY, RFootX, RFootY, SkinBase, SkinLight, SkinShadow, Outline);

			FSegment2D FrontPantSegs[5];
			BuildTornPantChain(HipX + 4.0f, HipY + 1.5f, 8.2f, RKnX, RKnY, 8.8f, RAnkX, RAnkY, 6.4f, 7.4f, FrontPantSegs);
			DrawArticulatedChain(Pixels, W, H, FrontPantSegs, GiBase, GiLight, GiShadow, Outline, 1.9f);

			if (bIsAttacking && AttackType == EAttackType::Kick)
			{
				// 발차기 타격 시 발끝에 푸른 소닉 붐 충격파 오라 표시
				DrawCircle(Pixels, W, H, FMath::RoundToInt(RFootX), FMath::RoundToInt(RFootY), 11, FColor(40, 210, 255, 190), FColor(220, 252, 255, 255), 3);
			}
		};

		auto RenderGiTorso = [&]()
		{
			// 근육질 목
			DrawSingleCapsule(Pixels, W, H, ChestX, ChestY - 6.0f, 6.0f, HeadX - 1.0f, HeadY + 7.0f, 5.0f, SkinBase, SkinLight, SkinShadow, Outline, 1.9f);

			// 도복 상의 밑단(Skirt) + 골반/허리/가슴 일체형 단일 패스 렌더링
			const float SkirtX = FMath::Lerp(HipX, WaistX, 0.35f);
			const float SkirtY = WaistY + 6.5f;
			const FSegment2D TorsoSegs[3] = {
				{ SkirtX - 6.0f, SkirtY, 5.4f, SkirtX + 7.2f, SkirtY, 5.4f },
				{ HipX, HipY - 2.0f, 10.6f, WaistX, WaistY, 9.6f },
				{ WaistX, WaistY, 9.6f, ChestX, ChestY, 13.2f }
			};
			DrawArticulatedChain(Pixels, W, H, TorsoSegs, GiBase, GiLight, GiShadow, Outline, 2.0f);

			// 깔끔한 V넥 노출 가슴 근육 & 흉골 라인
			DrawTriangleFilled(Pixels, W, H,
				ChestX, ChestY - 9.0f,
				ChestX + 10.5f, ChestY - 8.5f,
				ChestX + 4.5f, ChestY + 6.5f,
				SkinBase, Outline, 1.1f);
			FillRect(Pixels, W, H,
				FMath::RoundToInt(ChestX + 4.5f), FMath::RoundToInt(ChestY - 5.0f),
				FMath::RoundToInt(ChestX + 4.5f), FMath::RoundToInt(ChestY + 2.0f),
				SkinShadow);

			// 두꺼운 흰 도복 깃(Lapels)
			DrawSingleCapsule(Pixels, W, H, ChestX - 0.5f, ChestY - 9.0f, 2.3f, ChestX + 4.5f, ChestY + 6.5f, 1.8f, GiLight, GiLight, GiShadow, Outline, 1.2f);
			DrawSingleCapsule(Pixels, W, H, ChestX + 10.2f, ChestY - 8.5f, 2.1f, ChestX + 4.8f, ChestY + 6.5f, 1.7f, GiBase, GiLight, GiShadow, Outline, 1.2f);
		};

		const bool bFrontLegOverTorso = (bIsAttacking && AttackType == EAttackType::Kick) || Stance == ECharacterStance::Jumping;
		if (bFrontLegOverTorso)
		{
			RenderGiTorso();
			RenderFrontLeg();
		}
		else
		{
			RenderFrontLeg();
			RenderGiTorso();
		}

		// [Layer 5b] 두꺼운 검은 띠(Obi) + 매듭 + 양 갈래 띠 자락
		{
			DrawSingleCapsule(Pixels, W, H, WaistX - 9.8f, WaistY + 3.5f, 3.3f, WaistX + 9.8f, WaistY + 3.5f, 3.3f, BeltBase, BeltLight, Outline, Outline, 1.7f);
			DrawSingleCapsule(Pixels, W, H, WaistX + 2.0f, WaistY + 4.2f, 3.4f, WaistX + 5.0f, WaistY + 4.6f, 3.3f, BeltBase, BeltLight, Outline, Outline, 1.5f);
			DrawSingleCapsule(Pixels, W, H, WaistX + 2.4f, WaistY + 5.2f, 2.4f, WaistX + 1.0f - SinP * 2.2f, WaistY + 19.5f, 1.8f, BeltBase, BeltLight, Outline, Outline, 1.4f);
			DrawSingleCapsule(Pixels, W, H, WaistX + 4.8f, WaistY + 5.2f, 2.5f, WaistX + 8.5f - CosP * 2.2f, WaistY + 17.5f, 1.8f, BeltBase, BeltLight, Outline, Outline, 1.4f);
		}

		// [Layer 6] 사람 머리(두상/턱선), 귀, 눈/눈썹/코/입, 뾰족 머리 먼저 -> 붉은 하치마키 머리띠
		{
			const FSegment2D HeadShape[2] = {
				{ HeadX - 1.0f, HeadY - 3.0f, 9.8f, HeadX + 2.8f, HeadY + 4.8f, 8.4f },
				{ HeadX - 3.5f, HeadY + 1.0f, 3.9f, HeadX - 7.5f, HeadY + 1.5f, 3.1f }
			};
			DrawArticulatedChain(Pixels, W, H, HeadShape, SkinBase, SkinLight, SkinShadow, Outline, 1.9f);

			// 오똑한 코(Nose)
			DrawSingleCapsule(Pixels, W, H, HeadX + 7.2f, HeadY - 1.0f, 1.8f, HeadX + 10.6f, HeadY + 1.8f, 1.6f, SkinLight, SkinLight, SkinShadow, Outline, 1.2f);

			// 눈(Eye) & 강렬한 류 각진 눈썹(Eyebrow) & 입(Mouth)
			const int32 EyeX = FMath::RoundToInt(HeadX + 4.0f);
			const int32 EyeY = FMath::RoundToInt(HeadY);
			FillRect(Pixels, W, H, EyeX - 1, EyeY - 1, EyeX + 3, EyeY + 1, FColor(255, 255, 255, Alpha));
			FillRect(Pixels, W, H, EyeX + 1, EyeY - 1, EyeX + 3, EyeY + 1, Outline);
			SetPixelSafe(Pixels, W, H, EyeX + 1, EyeY - 1, FColor(255, 255, 255, Alpha));
			FillRect(Pixels, W, H, EyeX - 2, EyeY - 3, EyeX + 1, EyeY - 2, HairBase);
			FillRect(Pixels, W, H, EyeX + 1, EyeY - 2, EyeX + 4, EyeY - 2, HairBase);
			if (bIsAttacking || Stance == ECharacterStance::Stunned)
			{
				FillRect(Pixels, W, H, EyeX, EyeY + 4, EyeX + 3, EyeY + 6, FColor(155, 38, 42, Alpha));
			}
			else
			{
				FillRect(Pixels, W, H, EyeX, EyeY + 5, EyeX + 3, EyeY + 5, Outline);
			}

			// 뾰족한 검은 무도가 헤어 & 구레나룻을 머리띠보다 먼저 렌더링
			const FSegment2D HairSegs[5] = {
				{ HeadX - 8.5f, HeadY - 9.0f, 4.5f, HeadX + 5.5f, HeadY - 9.8f, 4.4f },
				{ HeadX - 8.0f, HeadY - 8.0f, 3.2f, HeadX - 6.0f, HeadY - 1.0f, 2.2f },
				{ HeadX - 7.0f, HeadY - 10.0f, 2.8f, HeadX - 12.0f, HeadY - 14.0f, 1.0f },
				{ HeadX - 1.5f, HeadY - 10.5f, 3.0f, HeadX - 2.0f, HeadY - 16.5f, 1.0f },
				{ HeadX + 3.0f, HeadY - 10.0f, 2.8f, HeadX + 7.5f, HeadY - 15.0f, 1.0f }
			};
			DrawArticulatedChain(Pixels, W, H, HairSegs, HairBase, HairLight, HairBase, Outline, 1.6f);

			// 이마를 감싸는 붉은 하치마키 머리띠 (헤어 위로 깔끔하게 둘러짐)
			DrawSingleCapsule(Pixels, W, H, HeadX - 9.5f, HeadY - 5.4f, 3.0f, HeadX + 8.6f, HeadY - 4.8f, 2.7f, RedBase, RedLight, RedShadow, Outline, 1.5f);
		}

		// [Layer 7] 앞팔 (근육질 민소매 삼각근/전완근 + 붉은 류 오픈핑거 글러브)
		{
			const FSegment2D FrontArm[2] = {
				{ RShX, RShY, 7.4f, RElbX, RElbY, 5.7f },
				{ RElbX, RElbY, 5.7f, RWristX, RWristY, 4.5f }
			};
			DrawArticulatedChain(Pixels, W, H, FrontArm, SkinBase, SkinLight, SkinShadow, Outline, 1.9f);

			const float GloveR = (bIsAttacking && AttackType == EAttackType::Punch) ? 8.4f : 5.6f;
			DrawRyuGlove(Pixels, W, H, RWristX, RWristY, RFistX, RFistY, GloveR, false,
				SkinBase, SkinLight, SkinShadow, RedBase, RedLight, RedShadow, Outline);

			if (bIsAttacking && AttackType == EAttackType::Punch)
			{
				// 주먹 타격 시 강렬한 황금/화염 너클 오라 링
				DrawCircle(Pixels, W, H, FMath::RoundToInt(RFistX + 4.0f), FMath::RoundToInt(RFistY), 12, FColor(255, 95, 25, 195), GoldColor, 3);
			}
		}

		// 경직(Stunned) 상태일 때 머리 위를 도는 황금 별 표시
		if (Stance == ECharacterStance::Stunned)
		{
			const int32 StarShift = (Frame % 2 == 0) ? -4 : 4;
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
	const FString KeyStr = FString::Printf(TEXT("FB_Char_V3_%d_%d_%d"),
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
		Mutator.FramesPerSecond = bIsAttacking ? 16.0f : (Stance == ECharacterStance::Standing ? 10.0f : 11.0f);
		Mutator.KeyFrames.Reset();

		for (int32 FrameIdx = 0; FrameIdx < 4; ++FrameIdx)
		{
			const FName FrameKey(*FString::Printf(TEXT("Spr_Char_V3_%d_%d_%d_%d"),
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


