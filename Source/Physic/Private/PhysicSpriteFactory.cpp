#include "PhysicSpriteFactory.h"
#include "PaperSprite.h"
#include "PaperFlipbook.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInterface.h"
#include "TextureResource.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"

namespace
{
	TMap<FName, TStrongObjectPtr<UPaperSprite>> CachedSprites;
	TMap<FName, TStrongObjectPtr<UPaperFlipbook>> CachedFlipbooks;
	TMap<FName, TStrongObjectPtr<UTexture2D>> CachedTextures;

	struct FDecodedIllustration
	{
		int32 Width = 0;
		int32 Height = 0;
		TArray<FColor> Pixels;
		bool bValid = false;
	};
	TMap<FName, FDecodedIllustration> CachedIllustrations;

	const FDecodedIllustration* LoadIllustrationFromSubdir(const TCHAR* SubDir, const TCHAR* FileName)
	{
		const FName CacheKey(*FString::Printf(TEXT("%s/%s"), SubDir, FileName));
		if (const FDecodedIllustration* Existing = CachedIllustrations.Find(CacheKey))
		{
			return Existing->bValid ? Existing : nullptr;
		}

		FDecodedIllustration Decoded;
		const FString FullPath = FPaths::Combine(FPaths::ProjectContentDir(), SubDir, FileName);
		TArray<uint8> CompressedBytes;
		if (FFileHelper::LoadFileToArray(CompressedBytes, *FullPath))
		{
			IImageWrapperModule& ImageWrapperModule = FModuleManager::LoadModuleChecked<IImageWrapperModule>(FName("ImageWrapper"));
			TSharedPtr<IImageWrapper> ImageWrapper = ImageWrapperModule.CreateImageWrapper(EImageFormat::PNG);
			if (ImageWrapper.IsValid() && ImageWrapper->SetCompressed(CompressedBytes.GetData(), CompressedBytes.Num()))
			{
				TArray<uint8> RawBGRA;
				if (ImageWrapper->GetRaw(ERGBFormat::BGRA, 8, RawBGRA))
				{
					const int32 W = ImageWrapper->GetWidth();
					const int32 H = ImageWrapper->GetHeight();
					if (W > 0 && H > 0 && RawBGRA.Num() == W * H * 4)
					{
						Decoded.Width = W;
						Decoded.Height = H;
						Decoded.Pixels.SetNumUninitialized(W * H);
						FMemory::Memcpy(Decoded.Pixels.GetData(), RawBGRA.GetData(), RawBGRA.Num());
						Decoded.bValid = true;
					}
				}
			}
		}

		FDecodedIllustration& Stored = CachedIllustrations.Add(CacheKey, MoveTemp(Decoded));
		return Stored.bValid ? &Stored : nullptr;
	}

	const FDecodedIllustration* LoadCharacterIllustration(const TCHAR* FileName)
	{
		return LoadIllustrationFromSubdir(TEXT("Sprites/Character"), FileName);
	}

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
		OutSegs[2] = { CX - NX * 4.2f, CY - NY * 4.2f, 2.3f, CX - NX * 4.8f + UX * 3.0f, CY - NY * 4.8f + UY * 3.0f, 0.8f };
		OutSegs[3] = { CX, CY, 2.4f, CX + UX * 3.6f, CY + UY * 3.6f, 0.85f };
		OutSegs[4] = { CX + NX * 4.2f, CY + NY * 4.2f, 2.3f, CX + NX * 4.8f + UX * 2.8f, CY + NY * 4.8f + UY * 2.8f, 0.8f };
	}

	// 단일 패스 해부학적 맨발 렌더링 (평평한 발바닥·아치·경사진 발등·뒤꿈치·엄지발가락 실루엣)
	void DrawBareFoot(
		TArray<FColor>& Pixels, int32 W, int32 H,
		float AX, float AY, float FX, float FY,
		const FColor& SkinB, const FColor& SkinL, const FColor& SkinS, const FColor& Outline)
	{
		// 발뒤꿈치 바닥 기준점(HeelPt)과 발끝 바닥 기준점(ToePt)
		// 평발(AY=119.0, FY=120.5) 기준 HeelY=123.5, ToeY=123.5 로 정확히 수평 착지 (외곽선 포함 하단 Y=125)
		const float HeelX = AX - 2.6f;
		const float HeelY = AY + 4.5f;
		const float ToeX = FX + 2.4f;
		const float ToeY = FY + 3.0f;

		const float SoleDX = ToeX - HeelX;
		const float SoleDY = ToeY - HeelY;
		const float FootLen = FMath::Max(8.0f, FMath::Sqrt(SoleDX * SoleDX + SoleDY * SoleDY));
		const float UX = SoleDX / FootLen;
		const float UY = SoleDY / FootLen;
		// 발등 위쪽 법선 벡터 (화면 Y는 아래가 +이므로, +X 방향 발의 위쪽은 (UY, -UX))
		const float UpX = UY;
		const float UpY = -UX;

		// 발목 연결 축 (바지 밑단 안쪽까지 이어짐)
		const float ShaftX0 = AX;
		const float ShaftY0 = AY - 8.2f;
		const float ShaftX1 = AX + UX * 0.4f;
		const float ShaftY1 = AY + 1.0f;
		const float ShaftDX = ShaftX1 - ShaftX0;
		const float ShaftDY = ShaftY1 - ShaftY0;
		const float ShaftLenSq = FMath::Max(0.001f, ShaftDX * ShaftDX + ShaftDY * ShaftDY);

		// 발 윤곽의 국소 (u, v) 프로파일: u in [0, FootLen], v >= 0 (발바닥에서 위쪽 높이)
		auto EvalFootProfile = [FootLen](float U, float& OutVBot, float& OutVTop)
		{
			const float T = FMath::Clamp(U / FootLen, 0.0f, 1.0f);

			// 1. 발바닥(Sole): 평평한 뒤꿈치 -> 은은한 아치 -> 평평한 앞꿈치/발가락
			if (T < 0.11f)
			{
				const float K = 1.0f - (T / 0.11f);
				OutVBot = 1.25f * K * K;
			}
			else if (T < 0.34f)
			{
				OutVBot = 0.0f;
			}
			else if (T < 0.62f)
			{
				const float ArchT = (T - 0.34f) / 0.28f;
				OutVBot = 0.65f * FMath::Sin(ArchT * PI);
			}
			else if (T < 0.90f)
			{
				OutVBot = 0.0f;
			}
			else
			{
				const float K = (T - 0.90f) / 0.10f;
				OutVBot = 1.0f * K * K;
			}

			// 2. 발등(Instep) & 발가락: 둥근 뒤꿈치 -> 발목 연결 -> 자연스럽게 내려가는 발등 -> 엄지발가락 끝
			if (T < 0.14f)
			{
				const float K = T / 0.14f;
				OutVTop = FMath::Lerp(1.6f, 4.4f, FMath::Sqrt(K));
			}
			else if (T < 0.36f)
			{
				const float K = (T - 0.14f) / 0.22f;
				OutVTop = FMath::Lerp(4.4f, 5.2f, K);
			}
			else if (T < 0.76f)
			{
				const float K = (T - 0.36f) / 0.40f;
				OutVTop = FMath::Lerp(5.2f, 2.75f, K);
			}
			else
			{
				const float K = (T - 0.76f) / 0.24f;
				// 발가락 관절에서 부드럽게 둥글어지는 엄지발가락 실루엣
				OutVTop = FMath::Lerp(2.75f, 1.05f, K * K);
			}
		};

		const float MinX = FMath::Min3(HeelX, ToeX, ShaftX0) - 7.0f;
		const float MaxX = FMath::Max3(HeelX, ToeX, ShaftX0) + 7.0f;
		const float MinY = FMath::Min3(HeelY, ToeY, ShaftY0) - 7.0f;
		const float MaxY = FMath::Max3(HeelY, ToeY, ShaftY0) + 5.0f;

		const int32 StartX = FMath::Clamp(FMath::FloorToInt(MinX), 0, W - 1);
		const int32 EndX = FMath::Clamp(FMath::CeilToInt(MaxX), 0, W - 1);
		const int32 StartY = FMath::Clamp(FMath::FloorToInt(MinY), 0, H - 1);
		const int32 EndY = FMath::Clamp(FMath::CeilToInt(MaxY), 0, H - 1);

		constexpr float OutlineW = 1.45f;

		for (int32 Y = StartY; Y <= EndY; ++Y)
		{
			for (int32 X = StartX; X <= EndX; ++X)
			{
				const float PX = static_cast<float>(X) + 0.5f;
				const float PY = static_cast<float>(Y) + 0.5f;

				// (a) 발목 기둥 SDF
				const float ST = FMath::Clamp(((PX - ShaftX0) * ShaftDX + (PY - ShaftY0) * ShaftDY) / ShaftLenSq, 0.0f, 1.0f);
				const float SCX = ShaftX0 + ST * ShaftDX;
				const float SCY = ShaftY0 + ST * ShaftDY;
				const float SR = FMath::Lerp(3.3f, 2.95f, ST);
				const float DistShaft = FMath::Sqrt((PX - SCX) * (PX - SCX) + (PY - SCY) * (PY - SCY)) - SR;

				// (b) 발 본체 SDF (국소 u, v 기반)
				const float RelX = PX - HeelX;
				const float RelY = PY - HeelY;
				const float U = RelX * UX + RelY * UY;
				const float V = RelX * UpX + RelY * UpY;

				const float ClampedU = FMath::Clamp(U, 0.0f, FootLen);
				float VBot = 0.0f;
				float VTop = 0.0f;
				EvalFootProfile(ClampedU, VBot, VTop);

				const float OverU = (U < 0.0f) ? (-U) : ((U > FootLen) ? (U - FootLen) : 0.0f);
				float DistFoot = 0.0f;
				if (OverU > 0.0f)
				{
					const float ClampedV = FMath::Clamp(V, VBot, VTop);
					const float DV = V - ClampedV;
					DistFoot = FMath::Sqrt(OverU * OverU + DV * DV);
				}
				else if (V < VBot)
				{
					DistFoot = VBot - V;
				}
				else if (V > VTop)
				{
					DistFoot = V - VTop;
				}
				else
				{
					// 내부: 가장 가까운 경계까지의 음수 거리
					const float EdgeD = FMath::Min(FMath::Min(V - VBot, VTop - V), FMath::Min(U, FootLen - U));
					DistFoot = -EdgeD;
				}

				const float SignedDist = FMath::Min(DistShaft, DistFoot);
				if (SignedDist <= 0.0f)
				{
					FColor Picked = SkinB;
					if (DistFoot <= DistShaft)
					{
						// 발등 상단 하이라이트 / 발바닥·아치 하단 그림자
						if (V >= VTop - 1.35f && U >= 3.0f)
						{
							Picked = SkinL;
						}
						else if (V <= VBot + 1.05f || U <= 1.8f)
						{
							Picked = SkinS;
						}
					}
					else
					{
						// 발목 측면 음영
						const float LightDot = ((PX - SCX) * 0.65f - (PY - SCY) * 0.75f) / FMath::Max(1.0f, SR);
						Picked = (LightDot > 0.30f) ? SkinL : ((LightDot < -0.28f) ? SkinS : SkinB);
					}
					BlendPixelSafe(Pixels, W, H, X, Y, Picked);
				}
				else if (SignedDist <= OutlineW)
				{
					BlendPixelSafe(Pixels, W, H, X, Y, Outline);
				}
			}
		}

		// 복사뼈 하이라이트 & 발가락 마디 디테일 픽셀
		const float AnkleBoneX = HeelX + UX * 3.1f + UpX * 3.8f;
		const float AnkleBoneY = HeelY + UY * 3.1f + UpY * 3.8f;
		SetPixelSafe(Pixels, W, H, FMath::RoundToInt(AnkleBoneX), FMath::RoundToInt(AnkleBoneY), SkinL);

		const float ToeCreaseX = HeelX + UX * (FootLen - 3.0f) + UpX * 1.4f;
		const float ToeCreaseY = HeelY + UY * (FootLen - 3.0f) + UpY * 1.4f;
		SetPixelSafe(Pixels, W, H, FMath::RoundToInt(ToeCreaseX), FMath::RoundToInt(ToeCreaseY), SkinS);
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

	UPaperSprite* TryBuildIllustratedCharacterFrameSprite(FName FrameKey, ECharacterStance Stance, bool bIsAttacking, EAttackType AttackType, int32 FrameIdx)
	{
		const int32 Frame = ((FrameIdx % 4) + 4) % 4;
		const TCHAR* FileName = TEXT("Fighter_Walk1.png");
		if (bIsAttacking && AttackType == EAttackType::Punch)
		{
			FileName = (Stance == ECharacterStance::Crouching) ? TEXT("Fighter_PunchLow.png") : TEXT("Fighter_PunchMid.png");
		}
		else if (bIsAttacking && AttackType == EAttackType::Kick)
		{
			FileName = (Stance == ECharacterStance::Crouching) ? TEXT("Fighter_KickLow.png") : TEXT("Fighter_KickMid.png");
		}
		else if (Stance == ECharacterStance::Crouching)
		{
			FileName = TEXT("Fighter_Crouch.png");
		}
		else if (Stance == ECharacterStance::Jumping)
		{
			FileName = TEXT("Fighter_Jump.png");
		}
		else if (Stance == ECharacterStance::Dodging)
		{
			FileName = TEXT("Fighter_Dodge.png");
		}
		else if (Stance == ECharacterStance::Stunned)
		{
			FileName = TEXT("Fighter_Stun.png");
		}
		else
		{
			// 오리지널 길거리 파이터 4프레임 전진 워킹 풋워크 사이클
			static constexpr const TCHAR* FootworkFrames[4] = {
				TEXT("Fighter_Walk1.png"),
				TEXT("Fighter_Walk2.png"),
				TEXT("Fighter_Walk3.png"),
				TEXT("Fighter_Walk4.png")
			};
			FileName = FootworkFrames[Frame];
		}

		const FDecodedIllustration* BaseImg = LoadCharacterIllustration(FileName);
		if (!BaseImg)
		{
			return nullptr;
		}

		const int32 W = BaseImg->Width;
		const int32 H = BaseImg->Height;
		TArray<FColor> Pixels;
		Pixels.Init(FColor(0, 0, 0, 0), W * H);

		int32 ShiftX = 0;
		int32 ShiftY = 0;
		if (bIsAttacking)
		{
			static constexpr int32 LungeX[4] = { -2, 8, 4, 0 };
			ShiftX = LungeX[Frame];
		}
		else if (Stance == ECharacterStance::Standing)
		{
			// 상체가 흔들리지 않고 발만 경쾌하게 교차하는 정통 격투 게임 워킹 리듬
			static constexpr int32 StepY[4] = { 0, -1, 0, -1 };
			ShiftY = StepY[Frame];
		}
		else if (Stance == ECharacterStance::Crouching)
		{
			static constexpr int32 CrouchY[4] = { 0, 2, 1, 0 };
			ShiftY = CrouchY[Frame];
		}
		else if (Stance == ECharacterStance::Jumping)
		{
			static constexpr int32 JumpY[4] = { -4, 0, 4, 0 };
			ShiftY = JumpY[Frame];
		}
		else if (Stance == ECharacterStance::Dodging)
		{
			static constexpr int32 DodgeX[4] = { -5, -9, -7, -3 };
			ShiftX = DodgeX[Frame];
		}
		else if (Stance == ECharacterStance::Stunned)
		{
			static constexpr int32 StunX[4] = { -5, 5, -3, 3 };
			ShiftX = StunX[Frame];
		}

		const bool bDodgeTint = (Stance == ECharacterStance::Dodging);
		const bool bStunTint = (Stance == ECharacterStance::Stunned && (Frame % 2 == 0));

		for (int32 Y = 0; Y < H; ++Y)
		{
			const int32 SrcY = Y - ShiftY;
			if (SrcY < 0 || SrcY >= H)
			{
				continue;
			}
			for (int32 X = 0; X < W; ++X)
			{
				const int32 SrcX = X - ShiftX;
				if (SrcX < 0 || SrcX >= W)
				{
					continue;
				}
				FColor C = BaseImg->Pixels[SrcY * W + SrcX];
				if (C.A == 0)
				{
					continue;
				}
				if (bDodgeTint)
				{
					// 백스텝 무적(I-Frame) 시 청록빛 잔상 오라 틴트
					C.R = static_cast<uint8>(FMath::Clamp(static_cast<int32>(C.R) * 70 / 100, 0, 255));
					C.G = static_cast<uint8>(FMath::Clamp(static_cast<int32>(C.G) + 45, 0, 255));
					C.B = static_cast<uint8>(FMath::Clamp(static_cast<int32>(C.B) + 85, 0, 255));
					C.A = static_cast<uint8>(static_cast<int32>(C.A) * 215 / 255);
				}
				else if (bStunTint)
				{
					C.R = static_cast<uint8>(FMath::Clamp(static_cast<int32>(C.R) + 45, 0, 255));
					C.G = static_cast<uint8>(FMath::Clamp(static_cast<int32>(C.G) + 12, 0, 255));
				}
				Pixels[Y * W + X] = C;
			}
		}

		// 경직(Stunned) 시 머리 위를 도는 황금 별 이펙트
		if (Stance == ECharacterStance::Stunned)
		{
			const int32 StarShift = (Frame % 2 == 0) ? -10 : 10;
			const FColor GoldColor(255, 215, 60, 255);
			const FColor Outline(18, 20, 28, 255);
			DrawCircle(Pixels, W, H, W / 2 - 22 + StarShift, 22, 8, GoldColor, Outline, 2);
			DrawCircle(Pixels, W, H, W / 2 + 22 - StarShift, 18, 8, FColor(255, 120, 30, 255), Outline, 2);
		}

		return UPhysicSpriteFactory::CreateSpriteFromPixels(FrameKey, W, H, 238.0f, 238.0f, Pixels, true);
	}

	UPaperSprite* BuildCharacterFrameSprite(FName FrameKey, ECharacterStance Stance, bool bIsAttacking, EAttackType AttackType, int32 FrameIdx)
	{
		if (const TStrongObjectPtr<UPaperSprite>* Existing = CachedSprites.Find(FrameKey))
		{
			return Existing->Get();
		}

		if (UPaperSprite* Illustrated = TryBuildIllustratedCharacterFrameSprite(FrameKey, Stance, bIsAttacking, AttackType, FrameIdx))
		{
			return Illustrated;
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
			// [주먹 타격 자세] 서기=중단 정권 찌르기 / 숙이기=깊게 앉아 바닥 높이를 가르는 명확한 하단 스트레이트 펀치!
			const bool bLowPunch = (Stance == ECharacterStance::Crouching);
			const float Thrust = (Frame == 0) ? 0.84f : ((Frame == 1) ? 1.0f : 0.92f);

			HipX = bLowPunch ? 50.0f : 52.0f;
			HipY = bLowPunch ? 93.0f : 77.0f;
			ChestX = bLowPunch ? 61.0f : 62.0f;
			ChestY = bLowPunch ? 73.0f : 50.0f;
			HeadX = bLowPunch ? 67.0f : 66.0f;
			HeadY = bLowPunch ? 53.0f : 29.0f;

			// 넓게 디딘 맨발 런지 하체 (숙이기 시 무릎을 깊게 굽혀 상체와 확실히 구분)
			LKnX = bLowPunch ? 38.0f : 41.0f;
			LKnY = bLowPunch ? 106.0f : 98.0f;
			LAnkX = bLowPunch ? 30.0f : 32.0f; LAnkY = 119.0f; LFootX = LAnkX + 8.5f; LFootY = 120.5f;
			RKnX = bLowPunch ? 73.0f : 72.0f;
			RKnY = bLowPunch ? 99.0f : 96.0f;
			RAnkX = bLowPunch ? 70.0f : 75.0f; RAnkY = 119.0f; RFootX = RAnkX + 10.5f; RFootY = 120.5f;

			// 왼팔: 허리 옆에 강하게 당긴 히키테(Hikite) 자세
			LShX = ChestX - 6.0f; LShY = ChestY - 2.0f;
			LElbX = 41.0f; LElbY = ChestY + 9.0f;
			LWristX = 50.0f; LWristY = ChestY + 13.0f;
			LFistX = 54.0f; LFistY = ChestY + 13.0f;

			// 오른팔: 서기=중단(Y=47) 정권 / 숙이기=하단(Y=84) 바닥 높이 로우 스트레이트!
			RShX = ChestX + 4.0f; RShY = ChestY - 1.0f;
			const float TargetY = bLowPunch ? 84.0f : (ChestY - 3.0f);
			RElbX = RShX + 19.0f * Thrust; RElbY = FMath::Lerp(RShY, TargetY, 0.55f);
			RWristX = RShX + 39.0f * Thrust; RWristY = TargetY;
			RFistX = RShX + 48.0f * Thrust; RFistY = TargetY;
		}
		else if (bIsAttacking && AttackType == EAttackType::Kick)
		{
			// [발차기 타격 자세] 서기=중단 옆차기 / 숙이기=바닥을 스치는 하단 로우 스윕 킥 / 점프=공중 킥!
			const float KickExt = (Frame == 0) ? 0.85f : ((Frame == 1) ? 1.0f : 0.93f);
			const bool bLowKick = (Stance == ECharacterStance::Crouching);
			const bool bJumpKick = (Stance == ECharacterStance::Jumping);

			HipX = 50.0f; HipY = bLowKick ? 92.0f : (bJumpKick ? 68.0f : 74.0f);
			ChestX = bLowKick ? 46.0f : 44.0f; ChestY = HipY - 22.0f;
			HeadX = bLowKick ? 49.0f : 47.0f; HeadY = ChestY - 19.0f;

			// 지지하는 축발 (뒷다리 맨발 전방 정렬)
			LKnX = bLowKick ? 43.0f : 47.0f; LKnY = bLowKick ? 107.0f : (HipY + 22.0f);
			LAnkX = bLowKick ? 39.0f : 45.0f; LAnkY = bJumpKick ? 105.0f : 119.0f;
			LFootX = LAnkX + 8.5f; LFootY = bJumpKick ? 109.0f : 120.5f;

			// 전방으로 뻗어 차는 오른발 (숙이기 시 바닥 높이 Y=102 하단 스윕!)
			const float KickTargetY = bLowKick ? 102.0f : (bJumpKick ? 82.0f : 52.0f);
			RKnX = HipX + 24.0f * KickExt; RKnY = FMath::Lerp(HipY, KickTargetY, 0.55f);
			RAnkX = HipX + 52.0f * KickExt; RAnkY = KickTargetY;
			RFootX = RAnkX + 10.0f; RFootY = bLowKick ? (KickTargetY + 1.0f) : (KickTargetY - 3.0f);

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
			// [류 V3 기본 스텝] 양발 위치(+X 전방 정렬)는 고정한 채 발목만 앞뒤(뒤꿈치↑ <-> 발끝↑)로 자연스럽게 꺾는 4프레임 가라테 스탭
			static constexpr float BobYArr[4]   = {  0.4f,  1.0f,  0.0f, -0.5f };
			static constexpr float ShiftXArr[4] = { -0.7f,  0.2f,  0.9f,  0.0f };

			static constexpr float LKnXArr[4]   = { 45.5f, 46.2f, 46.5f, 45.8f };
			static constexpr float LAnkXArr[4]  = { 42.0f, 42.4f, 42.8f, 42.4f };
			static constexpr float LAnkYArr[4]  = {116.8f,119.0f,119.0f,119.0f };
			static constexpr float LFootXArr[4] = { 51.2f, 51.6f, 52.0f, 51.6f };
			static constexpr float LFootYArr[4] = {120.5f,120.5f,118.3f,120.5f };

			static constexpr float RKnXArr[4]   = { 73.5f, 74.5f, 75.2f, 74.2f };
			static constexpr float RAnkXArr[4]  = { 71.0f, 71.4f, 71.8f, 71.4f };
			static constexpr float RAnkYArr[4]  = {119.0f,119.0f,116.8f,119.0f };
			static constexpr float RFootXArr[4] = { 80.5f, 80.9f, 81.3f, 80.9f };
			static constexpr float RFootYArr[4] = {118.3f,120.5f,120.5f,120.5f };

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
			BuildTornPantChain(HipX - 2.5f, HipY + 1.5f, 8.2f, LKnX, LKnY, 8.5f, LAnkX, LAnkY, 7.8f, 6.8f, BackPantSegs);
			DrawArticulatedChain(Pixels, W, H, BackPantSegs, GiShadow, GiBase, GiShadow, Outline, 1.9f);
		}

		// [Layer 4 & 5] 도복 상체 + 앞다리 (발차기/점프만 앞다리를 위로, 지상 자세는 도복 밑단이 골반을 덮음)
		const float WaistX = FMath::Lerp(HipX, ChestX, 0.42f);
		const float WaistY = FMath::Lerp(HipY, ChestY, 0.42f);

		auto RenderFrontLeg = [&]()
		{
			DrawBareFoot(Pixels, W, H, RAnkX, RAnkY, RFootX, RFootY, SkinBase, SkinLight, SkinShadow, Outline);

			FSegment2D FrontPantSegs[5];
			BuildTornPantChain(HipX + 4.0f, HipY + 1.5f, 8.2f, RKnX, RKnY, 8.6f, RAnkX, RAnkY, 7.8f, 7.0f, FrontPantSegs);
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

UPaperSprite* UPhysicSpriteFactory::CreateSpriteFromPixels(FName SpriteName, int32 TexWidth, int32 TexHeight, float WidthUU, float HeightUU, const TArray<FColor>& Pixels, bool bSmoothFilter)
{
	if (const TStrongObjectPtr<UPaperSprite>* Existing = CachedSprites.Find(SpriteName))
	{
		return Existing->Get();
	}

	UTexture2D* RuntimeTex = UTexture2D::CreateTransient(TexWidth, TexHeight, PF_B8G8R8A8);
	if (RuntimeTex)
	{
		RuntimeTex->Filter = bSmoothFilter ? TF_Bilinear : TF_Nearest;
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
	const FString KeyStr = FString::Printf(TEXT("FB_Char_Illust_V4_%d_%d_%d"),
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
			const FName FrameKey(*FString::Printf(TEXT("Spr_Char_Illust_V4_%d_%d_%d_%d"),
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
	const FName Key = (AttackType == EAttackType::Punch) ? TEXT("Spr_Attack_PunchThrust_V3") : TEXT("Spr_Attack_KickArc_V3");
	if (const TStrongObjectPtr<UPaperSprite>* Existing = CachedSprites.Find(Key))
	{
		return Existing->Get();
	}

	constexpr int32 W = 256;
	constexpr int32 H = 160;
	constexpr float HalfH = 80.0f;
	TArray<FColor> Pixels;
	Pixels.Init(FColor(0, 0, 0, 0), W * H);

	if (AttackType == EAttackType::Punch)
	{
		// 주먹 타격 V3: 정권 지르기 전방 압력파(Mach Shock-Cone) + 테이퍼드 고속 스피드 라인 (256x160 안티에일리어싱)
		for (int32 Y = 0; Y < H; ++Y)
		{
			const float DY = (static_cast<float>(Y) + 0.5f) - HalfH;
			const float AbsDY = FMath::Abs(DY);
			if (AbsDY > 72.0f)
			{
				continue;
			}

			// 포물선형 전방 충격파 아크 중심 X (중앙이 가장 앞으로 돌출되고 상/하로 뒤로 휘어짐)
			const float NormY = DY / 62.0f;
			const float ConeFrontX = 224.0f - (NormY * NormY) * 112.0f;
			const float SecondaryConeX = 186.0f - (NormY * NormY) * 90.0f;

			for (int32 X = 0; X < W; ++X)
			{
				const float FX = static_cast<float>(X) + 0.5f;

				// 1) 메인 전방 압력파 곡선 (얇고 날렵한 가우시안 안티에일리어싱)
				const float DistFront = FX - ConeFrontX;
				const float FrontWidth = (DistFront > 0.0f) ? 4.2f : 14.0f;
				const float YEnvelope = FMath::Clamp(1.0f - FMath::Pow(AbsDY / 66.0f, 2.2f), 0.0f, 1.0f);
				const float MainWave = FMath::Exp(-(DistFront * DistFront) / (FrontWidth * FrontWidth)) * YEnvelope;

				// 2) 보조 후방 파동 곡선
				const float DistSub = FX - SecondaryConeX;
				const float SubWidth = (DistSub > 0.0f) ? 3.5f : 11.0f;
				const float SubEnvelope = FMath::Clamp(1.0f - FMath::Pow(AbsDY / 52.0f, 2.0f), 0.0f, 1.0f);
				const float SubWave = FMath::Exp(-(DistSub * DistSub) / (SubWidth * SubWidth)) * SubEnvelope * 0.42f;

				// 3) 주먹 궤적을 가르는 날카로운 수평 스피드 스트릭 5가닥
				float Streak = 0.0f;
				static const float StreakY[5] = { 0.0f, -20.0f, 20.0f, -38.0f, 38.0f };
				static const float StreakStartX[5] = { 18.0f, 34.0f, 34.0f, 54.0f, 54.0f };
				static const float StreakEndX[5] = { 218.0f, 198.0f, 198.0f, 168.0f, 168.0f };
				static const float StreakThick[5] = { 3.2f, 2.2f, 2.2f, 1.7f, 1.7f };
				for (int32 s = 0; s < 5; ++s)
				{
					if (FX >= StreakStartX[s] && FX <= StreakEndX[s])
					{
						const float U = (FX - StreakStartX[s]) / (StreakEndX[s] - StreakStartX[s]);
						const float TaperX = FMath::Sin(U * PI) * FMath::Pow(U, 0.55f);
						const float dY = DY - StreakY[s];
						const float ProfileY = FMath::Exp(-(dY * dY) / (StreakThick[s] * StreakThick[s]));
						Streak = FMath::Max(Streak, TaperX * ProfileY * (s == 0 ? 0.88f : 0.60f));
					}
				}

				// 4) 정권 타격점 코어 하이라이트 (전방 팁에만 살짝 집중)
				const float CoreDX = (FX - 210.0f) / 18.0f;
				const float CoreDY = DY / 11.0f;
				const float TipCore = FMath::Exp(-(CoreDX * CoreDX + CoreDY * CoreDY)) * 0.72f;

				const float Intensity = FMath::Clamp(MainWave + SubWave + Streak + TipCore, 0.0f, 1.0f);
				if (Intensity > 0.015f)
				{
					// 중심 순백 -> 밝은 황금 -> 외곽 선명한 오렌지 그라데이션
					const float Hot = FMath::Clamp((Intensity - 0.55f) / 0.45f, 0.0f, 1.0f);
					const uint8 R = 255;
					const uint8 G = static_cast<uint8>(FMath::Lerp(145.0f, 255.0f, FMath::Clamp(Intensity * 1.15f, 0.0f, 1.0f)));
					const uint8 B = static_cast<uint8>(FMath::Lerp(45.0f, 245.0f, Hot));
					const uint8 A = static_cast<uint8>(FMath::RoundToInt(FMath::Pow(Intensity, 0.85f) * 245.0f));
					SetPixelSafe(Pixels, W, H, X, Y, FColor(R, G, B, A));
				}
			}
		}
	}
	else
	{
		// 발차기 타격 V3: 매끈한 안티에일리어싱 청록/백색 소닉 초승달 아크 + 스피드 스트릭
		for (int32 Y = 0; Y < H; ++Y)
		{
			const float DY = (static_cast<float>(Y) + 0.5f) - HalfH;
			for (int32 X = 0; X < W; ++X)
			{
				const float FX = static_cast<float>(X) + 0.5f;
				const float DX1 = (FX - 118.0f) * 0.85f;
				const float D1 = FMath::Sqrt(DX1 * DX1 + DY * DY);
				const float DX2 = (FX - 82.0f) * 0.85f;
				const float D2 = FMath::Sqrt(DX2 * DX2 + DY * DY);

				float ArcIntensity = 0.0f;
				if (FX > 70.0f && D1 <= 76.0f && D2 >= 44.0f)
				{
					const float OuterAA = FMath::Clamp((75.0f - D1) / 3.5f, 0.0f, 1.0f);
					const float InnerAA = FMath::Clamp((D2 - 46.0f) / 10.0f, 0.0f, 1.0f);
					const float ForwardFade = FMath::Clamp((FX - 80.0f) / 48.0f, 0.0f, 1.0f);
					const float LeadGlow = FMath::Exp(-FMath::Square((D1 - 69.0f) / 4.5f));
					ArcIntensity = OuterAA * InnerAA * ForwardFade * (0.58f + 0.42f * LeadGlow);
				}

				float Streak = 0.0f;
				static const float KickY[3] = { -28.0f, 0.0f, 28.0f };
				for (int32 s = 0; s < 3; ++s)
				{
					if (FX >= 26.0f && FX <= 178.0f)
					{
						const float U = (FX - 26.0f) / 152.0f;
						const float dY = DY - KickY[s];
						Streak = FMath::Max(Streak, FMath::Sin(U * PI) * FMath::Exp(-(dY * dY) / 4.5f) * 0.52f);
					}
				}

				const float Intensity = FMath::Clamp(ArcIntensity + Streak, 0.0f, 1.0f);
				if (Intensity > 0.015f)
				{
					const float Hot = FMath::Clamp((Intensity - 0.55f) / 0.45f, 0.0f, 1.0f);
					const uint8 R = static_cast<uint8>(FMath::Lerp(45.0f, 245.0f, Hot));
					const uint8 G = static_cast<uint8>(FMath::Lerp(205.0f, 255.0f, FMath::Clamp(Intensity * 1.1f, 0.0f, 1.0f)));
					const uint8 B = 255;
					const uint8 A = static_cast<uint8>(FMath::RoundToInt(FMath::Pow(Intensity, 0.85f) * 245.0f));
					SetPixelSafe(Pixels, W, H, X, Y, FColor(R, G, B, A));
				}
			}
		}
	}

	return CreateSpriteFromPixels(Key, W, H, 134.0f, 84.0f, Pixels, true);
}

UPaperSprite* UPhysicSpriteFactory::GetHadoukenSprite()
{
	const FName Key = TEXT("Spr_Hadouken_Wave_V1");
	if (const TStrongObjectPtr<UPaperSprite>* Existing = CachedSprites.Find(Key))
	{
		return Existing->Get();
	}

	constexpr int32 W = 192;
	constexpr int32 H = 128;
	TArray<FColor> Pixels;
	Pixels.Init(FColor(0, 0, 0, 0), W * H);

	const float CoreX = 132.0f;
	const float CoreY = 64.0f;

	for (int32 Y = 0; Y < H; ++Y)
	{
		for (int32 X = 0; X < W; ++X)
		{
			const float DX = static_cast<float>(X) - CoreX;
			const float DY = static_cast<float>(Y) - CoreY;

			// 앞쪽은 둥근 에너지 구체, 뒤쪽(-X)으로는 길게 뻗은 푸른 기공파 꼬리
			const float ScaledDX = (DX < 0.0f) ? (DX * 0.42f) : (DX * 1.08f);
			const float WaveRipple = (DX < 0.0f) ? (FMath::Sin(static_cast<float>(X) * 0.16f) * 6.5f) : 0.0f;
			const float Dist = FMath::Sqrt(ScaledDX * ScaledDX + (DY + WaveRipple * 0.35f) * (DY + WaveRipple * 0.35f));

			if (Dist <= 56.0f)
			{
				const float T = Dist / 56.0f;
				if (T < 0.32f)
				{
					SetPixelSafe(Pixels, W, H, X, Y, FColor(255, 255, 255, 255));
				}
				else if (T < 0.58f)
				{
					SetPixelSafe(Pixels, W, H, X, Y, FColor(165, 245, 255, 245));
				}
				else if (T < 0.82f)
				{
					SetPixelSafe(Pixels, W, H, X, Y, FColor(40, 175, 255, 215));
				}
				else
				{
					const uint8 EdgeA = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt((1.0f - (T - 0.82f) / 0.18f) * 185.0f), 0, 255));
					SetPixelSafe(Pixels, W, H, X, Y, FColor(18, 95, 240, EdgeA));
				}
			}
		}
	}

	return CreateSpriteFromPixels(Key, W, H, 320.0f, 220.0f, Pixels, true);
}

UPaperSprite* UPhysicSpriteFactory::GetFlyingObjectSprite(EObjectWeakness Weakness)
{
	const FName Key(*FString::Printf(TEXT("Spr_FlyingObj_V2_%d"), static_cast<int32>(Weakness)));
	if (const TStrongObjectPtr<UPaperSprite>* Existing = CachedSprites.Find(Key))
	{
		return Existing->Get();
	}

	// 캡콤 2D 셀쉐이딩 일러스트 오브젝트 5종 로드 (월드 크기 68x68 UU로 날렵하게 다듬어 레인 가독성 향상)
	const TCHAR* ObjFileName = TEXT("Obj_PunchCrate.png");
	switch (Weakness)
	{
	case EObjectWeakness::PunchOnly:        ObjFileName = TEXT("Obj_PunchCrate.png"); break;
	case EObjectWeakness::KickOnly:         ObjFileName = TEXT("Obj_KickDrum.png"); break;
	case EObjectWeakness::FreeHit:          ObjFileName = TEXT("Obj_FreeCrystal.png"); break;
	case EObjectWeakness::BossArmored:      ObjFileName = TEXT("Obj_BossCore.png"); break;
	case EObjectWeakness::HazardUnbreakable: ObjFileName = TEXT("Obj_HazardMine.png"); break;
	}
	if (const FDecodedIllustration* ObjImg = LoadIllustrationFromSubdir(TEXT("Sprites/Objects"), ObjFileName))
	{
		return CreateSpriteFromPixels(Key, ObjImg->Width, ObjImg->Height, 68.0f, 68.0f, ObjImg->Pixels, true);
	}

	// 폴백: 128x128 프로시저럴 3톤 셀쉐이딩 (월드 크기 68x68 UU)
	constexpr int32 W = 128;
	constexpr int32 H = 128;
	TArray<FColor> Pixels;
	Pixels.Init(FColor(0, 0, 0, 0), W * H);

	const FColor DarkOutline(16, 18, 26, 255);
	const FColor WhiteSpec(255, 255, 255, 255);

	auto DrawRivet = [&](int32 RX, int32 RY, int32 R, const FColor& LightC, const FColor& DarkC)
	{
		DrawCircle(Pixels, W, H, RX, RY, R, DarkC, DarkOutline, 1);
		SetPixelSafe(Pixels, W, H, RX - 1, RY - 1, LightC);
		SetPixelSafe(Pixels, W, H, RX, RY - 1, LightC);
	};

	auto DrawThickLine = [&](float X0, float Y0, float X1, float Y1, float HalfW, const FColor& FillC, const FColor& LightC, const FColor& DarkC, bool bOutline)
	{
		const float DX = X1 - X0;
		const float DY = Y1 - Y0;
		const float LenSq = FMath::Max(0.001f, DX * DX + DY * DY);
		const float Pad = HalfW + (bOutline ? 2.5f : 1.0f);
		const int32 MinX = FMath::Clamp(FMath::FloorToInt(FMath::Min(X0, X1) - Pad), 0, W - 1);
		const int32 MaxX = FMath::Clamp(FMath::CeilToInt(FMath::Max(X0, X1) + Pad), 0, W - 1);
		const int32 MinY = FMath::Clamp(FMath::FloorToInt(FMath::Min(Y0, Y1) - Pad), 0, H - 1);
		const int32 MaxY = FMath::Clamp(FMath::CeilToInt(FMath::Max(Y0, Y1) + Pad), 0, H - 1);

		for (int32 Y = MinY; Y <= MaxY; ++Y)
		{
			for (int32 X = MinX; X <= MaxX; ++X)
			{
				const float PX = static_cast<float>(X) + 0.5f;
				const float PY = static_cast<float>(Y) + 0.5f;
				const float T = FMath::Clamp(((PX - X0) * DX + (PY - Y0) * DY) / LenSq, 0.0f, 1.0f);
				const float CX = X0 + T * DX;
				const float CY = Y0 + T * DY;
				const float Dist = FMath::Sqrt((PX - CX) * (PX - CX) + (PY - CY) * (PY - CY));
				if (Dist <= HalfW)
				{
					const float Side = (PX - CX) * 0.6f - (PY - CY) * 0.8f;
					const FColor& C = (Side > HalfW * 0.35f) ? LightC : ((Side < -HalfW * 0.35f) ? DarkC : FillC);
					SetPixelSafe(Pixels, W, H, X, Y, C);
				}
				else if (bOutline && Dist <= HalfW + 1.6f)
				{
					SetPixelSafe(Pixels, W, H, X, Y, DarkOutline);
				}
			}
		}
	};

	switch (Weakness)
	{
	case EObjectWeakness::PunchOnly:
	{
		// [주먹 약점: 도장 강화 격파 목재 상자]
		// 1) 외곽선 + 불꽃 붉은/주황 에너지 프레임
		const FColor WoodLight(226, 158, 86, 255);
		const FColor WoodBase(182, 114, 52, 255);
		const FColor WoodShadow(124, 70, 28, 255);
		const FColor WoodDeep(82, 42, 16, 255);
		const FColor RimBright(255, 110, 48, 255);
		const FColor RimDeep(195, 36, 20, 255);
		const FColor IronLight(175, 184, 198, 255);
		const FColor IronBase(96, 104, 118, 255);
		const FColor IronDark(52, 58, 70, 255);

		// 둥근 모서리 외곽 박스 + 베벨드 붉은 프레임
		FillRect(Pixels, W, H, 10, 10, 117, 117, DarkOutline);
		FillRect(Pixels, W, H, 13, 13, 114, 114, RimDeep);
		FillRect(Pixels, W, H, 13, 13, 114, 19, RimBright);
		FillRect(Pixels, W, H, 13, 13, 19, 114, RimBright);
		// 모서리 2px 라운딩 컷
		FillRect(Pixels, W, H, 10, 10, 12, 12, FColor(0, 0, 0, 0));
		FillRect(Pixels, W, H, 115, 10, 117, 12, FColor(0, 0, 0, 0));
		FillRect(Pixels, W, H, 10, 115, 12, 117, FColor(0, 0, 0, 0));
		FillRect(Pixels, W, H, 115, 115, 117, 117, FColor(0, 0, 0, 0));

		// 내부 목재 판자 (4단 가로 판자 + 나뭇결 음영)
		FillRect(Pixels, W, H, 20, 20, 107, 107, WoodBase);
		for (int32 Y = 20; Y <= 107; ++Y)
		{
			const int32 PlankIdx = (Y - 20) / 22;
			const int32 LocalY = (Y - 20) % 22;
			for (int32 X = 20; X <= 107; ++X)
			{
				FColor C = WoodBase;
				if (LocalY == 0 || LocalY == 1)
				{
					C = WoodDeep;
				}
				else if (LocalY == 2 || LocalY == 3)
				{
					C = WoodLight;
				}
				else if (LocalY >= 19)
				{
					C = WoodShadow;
				}
				else
				{
					// 자연스러운 가로 나뭇결 스트릭
					const int32 Grain = ((X * 3 + PlankIdx * 19 + LocalY * 7) % 29);
					if (Grain == 0 || Grain == 1)
					{
						C = WoodShadow;
					}
					else if (Grain == 14)
					{
						C = WoodLight;
					}
				}
				SetPixelSafe(Pixels, W, H, X, Y, C);
			}
		}

		// 대각선 X자 목재 보강 프레임 (입체 베벨)
		DrawThickLine(24.0f, 24.0f, 103.0f, 103.0f, 5.5f, WoodBase, WoodLight, WoodShadow, true);
		DrawThickLine(103.0f, 24.0f, 24.0f, 103.0f, 5.5f, WoodBase, WoodLight, WoodShadow, true);

		// 4개 모서리 강철 브래킷 & 리벳
		auto DrawCornerBracket = [&](int32 BX, int32 BY)
		{
			FillRect(Pixels, W, H, BX, BY, BX + 15, BY + 15, DarkOutline);
			FillRect(Pixels, W, H, BX + 2, BY + 2, BX + 13, BY + 13, IronBase);
			FillRect(Pixels, W, H, BX + 2, BY + 2, BX + 13, BY + 4, IronLight);
			FillRect(Pixels, W, H, BX + 2, BY + 11, BX + 13, BY + 13, IronDark);
			DrawRivet(BX + 7, BY + 7, 3, WhiteSpec, IronDark);
		};
		DrawCornerBracket(14, 14);
		DrawCornerBracket(98, 14);
		DrawCornerBracket(14, 98);
		DrawCornerBracket(98, 98);

		// 중앙 빛나는 붉은/황금 격파 인장 (주먹 약점 시인성 극대화!)
		DrawCircle(Pixels, W, H, 64, 64, 24, DarkOutline, DarkOutline, 2);
		DrawCircle(Pixels, W, H, 64, 64, 21, FColor(232, 46, 26, 255), FColor(255, 224, 96, 255), 3);
		DrawCircle(Pixels, W, H, 64, 64, 14, FColor(255, 96, 36, 255), FColor(168, 22, 16, 255), 2);
		// 중앙 격파 크랙/너클 심볼
		FillRect(Pixels, W, H, 54, 57, 74, 70, FColor(255, 245, 195, 255));
		FillRect(Pixels, W, H, 56, 55, 60, 62, FColor(255, 255, 240, 255));
		FillRect(Pixels, W, H, 62, 54, 66, 62, FColor(255, 255, 240, 255));
		FillRect(Pixels, W, H, 68, 55, 72, 62, FColor(255, 255, 240, 255));
		FillRect(Pixels, W, H, 58, 70, 70, 74, FColor(255, 210, 120, 255));
		// 너클 마디 구분선
		FillRect(Pixels, W, H, 61, 56, 61, 63, FColor(185, 42, 22, 255));
		FillRect(Pixels, W, H, 67, 56, 67, 63, FColor(185, 42, 22, 255));
		break;
	}
	case EObjectWeakness::KickOnly:
	{
		// [발차기 약점: 푸른 강철 키네틱 터빈 휠 / 반사 코어 드럼]
		const FColor SteelLight(178, 218, 245, 255);
		const FColor SteelBase(72, 118, 162, 255);
		const FColor SteelDark(32, 54, 86, 255);
		const FColor SteelDeep(18, 30, 50, 255);
		const FColor CyanBright(165, 252, 255, 255);
		const FColor CyanCore(26, 206, 255, 255);
		const FColor CyanDeep(14, 124, 212, 255);

		// 1) 외곽 8방향 강철 트레드/돌기 (회전 시 박진감 극대화)
		for (int32 i = 0; i < 8; ++i)
		{
			const float Ang = static_cast<float>(i) * (PI * 0.25f);
			const float LX = 64.0f + FMath::Cos(Ang) * 51.0f;
			const float LY = 64.0f + FMath::Sin(Ang) * 51.0f;
			DrawCircle(Pixels, W, H, FMath::RoundToInt(LX), FMath::RoundToInt(LY), 9, SteelBase, DarkOutline, 2);
			DrawCircle(Pixels, W, H, FMath::RoundToInt(LX - 1.5f), FMath::RoundToInt(LY - 1.5f), 4, SteelLight, SteelBase, 1);
		}

		// 2) 메인 강철 휠 림 (3톤 금속 쉐이딩)
		for (int32 Y = 8; Y < 120; ++Y)
		{
			for (int32 X = 8; X < 120; ++X)
			{
				const float DX = static_cast<float>(X) - 64.0f;
				const float DY = static_cast<float>(Y) - 64.0f;
				const float Dist = FMath::Sqrt(DX * DX + DY * DY);
				if (Dist <= 51.5f)
				{
					if (Dist >= 48.5f)
					{
						SetPixelSafe(Pixels, W, H, X, Y, DarkOutline);
					}
					else if (Dist >= 43.0f)
					{
						// 외곽 청록 에너지 림
						const float Light = (DX * 0.6f - DY * 0.8f) / 48.0f;
						SetPixelSafe(Pixels, W, H, X, Y, (Light > 0.25f) ? CyanBright : ((Light < -0.30f) ? CyanDeep : CyanCore));
					}
					else if (Dist >= 33.0f)
					{
						// 브러시드 스틸 베벨 링
						const float Light = (DX * 0.6f - DY * 0.8f) / 40.0f;
						SetPixelSafe(Pixels, W, H, X, Y, (Light > 0.30f) ? SteelLight : ((Light < -0.25f) ? SteelDark : SteelBase));
					}
					else
					{
						// 내부 터빈 챔버
						SetPixelSafe(Pixels, W, H, X, Y, SteelDeep);
					}
				}
			}
		}

		// 3) 내부 4방향 강철 터빈 스포크 & 볼트
		DrawThickLine(64.0f, 24.0f, 64.0f, 104.0f, 4.5f, SteelBase, SteelLight, SteelDark, true);
		DrawThickLine(24.0f, 64.0f, 104.0f, 64.0f, 4.5f, SteelBase, SteelLight, SteelDark, true);
		for (int32 i = 0; i < 8; ++i)
		{
			const float Ang = static_cast<float>(i) * (PI * 0.25f) + (PI * 0.125f);
			DrawRivet(
				FMath::RoundToInt(64.0f + FMath::Cos(Ang) * 38.0f),
				FMath::RoundToInt(64.0f + FMath::Sin(Ang) * 38.0f),
				3, CyanBright, SteelDeep);
		}

		// 4) 중앙 발광 키네틱 플라즈마 코어 + 반사 방향 쉐브론(>>)
		DrawCircle(Pixels, W, H, 64, 64, 21, CyanDeep, DarkOutline, 3);
		DrawCircle(Pixels, W, H, 64, 64, 17, CyanCore, CyanBright, 3);
		DrawCircle(Pixels, W, H, 61, 61, 9, CyanBright, CyanBright, 1);
		// 반사 화살표(>>)
		DrawThickLine(55.0f, 56.0f, 63.0f, 64.0f, 2.2f, WhiteSpec, WhiteSpec, CyanBright, false);
		DrawThickLine(63.0f, 64.0f, 55.0f, 72.0f, 2.2f, WhiteSpec, WhiteSpec, CyanBright, false);
		DrawThickLine(66.0f, 56.0f, 74.0f, 64.0f, 2.2f, WhiteSpec, WhiteSpec, CyanBright, false);
		DrawThickLine(74.0f, 64.0f, 66.0f, 72.0f, 2.2f, WhiteSpec, WhiteSpec, CyanBright, false);
		break;
	}
	case EObjectWeakness::FreeHit:
	{
		// [피버 만능 타격: 황금 기공 크리스탈 스타 코어]
		const FColor GoldWhite(255, 254, 224, 255);
		const FColor GoldLight(255, 236, 118, 255);
		const FColor GoldBase(248, 186, 26, 255);
		const FColor GoldShadow(194, 118, 12, 255);
		const FColor AmberDeep(128, 62, 8, 255);

		// 1) 외곽 광휘 링
		DrawCircle(Pixels, W, H, 64, 64, 48, FColor(255, 215, 65, 65), FColor(255, 245, 165, 190), 3);

		// 2) 8각 다면체 황금 크리스탈 스타 (상/하/좌/우 대가시 + 4대각 보조 가시)
		auto DrawFacetStar = [&](float OuterR, float InnerR, float AngleOffset, const FColor& LightC, const FColor& BaseC, const FColor& DarkC)
		{
			for (int32 i = 0; i < 4; ++i)
			{
				const float A0 = AngleOffset + static_cast<float>(i) * (PI * 0.5f);
				const float ALeft = A0 - PI * 0.25f;
				const float ARight = A0 + PI * 0.25f;
				const float TipX = 64.0f + FMath::Cos(A0) * OuterR;
				const float TipY = 64.0f + FMath::Sin(A0) * OuterR;
				const float LX = 64.0f + FMath::Cos(ALeft) * InnerR;
				const float LY = 64.0f + FMath::Sin(ALeft) * InnerR;
				const float RX = 64.0f + FMath::Cos(ARight) * InnerR;
				const float RY = 64.0f + FMath::Sin(ARight) * InnerR;

				// 좌/우 명암 2면 커팅으로 크리스탈 입체감 구현
				DrawTriangleFilled(Pixels, W, H, 64.0f, 64.0f, TipX, TipY, LX, LY, (i == 0 || i == 3) ? LightC : BaseC, DarkOutline, 1.5f);
				DrawTriangleFilled(Pixels, W, H, 64.0f, 64.0f, TipX, TipY, RX, RY, (i == 1 || i == 2) ? DarkC : BaseC, DarkOutline, 1.5f);
			}
		};

		// 보조 45도 대각 크리스탈 먼저
		DrawFacetStar(46.0f, 18.0f, PI * 0.25f, GoldBase, GoldShadow, AmberDeep);
		// 주 4방향(상하좌우) 대형 황금 스타 크리스탈
		DrawFacetStar(57.0f, 21.0f, 0.0f, GoldLight, GoldBase, GoldShadow);

		// 3) 중앙 다이아몬드 광원 코어
		DrawTriangleFilled(Pixels, W, H, 64.0f, 44.0f, 84.0f, 64.0f, 64.0f, 84.0f, GoldLight, DarkOutline, 1.4f);
		DrawTriangleFilled(Pixels, W, H, 64.0f, 44.0f, 44.0f, 64.0f, 64.0f, 84.0f, GoldWhite, DarkOutline, 1.4f);
		DrawCircle(Pixels, W, H, 64, 64, 9, WhiteSpec, GoldLight, 2);
		break;
	}
	case EObjectWeakness::BossArmored:
	{
		// [2단 복합 중장갑 보스 코어: 외부 4분할 붉은/골드 강철 장갑 + 내부 푸른 플라즈마 코어]
		const FColor ArmorLight(255, 118, 68, 255);
		const FColor ArmorBase(208, 42, 28, 255);
		const FColor ArmorDark(122, 20, 18, 255);
		const FColor GoldTrim(255, 204, 48, 255);
		const FColor GoldDark(176, 112, 16, 255);
		const FColor DarkSteel(42, 46, 58, 255);
		const FColor CyanGlow(32, 212, 255, 255);
		const FColor CyanSpec(215, 252, 255, 255);

		// 1) 팔각형 중장갑 외피 베이스
		for (int32 Y = 6; Y < 122; ++Y)
		{
			for (int32 X = 6; X < 122; ++X)
			{
				const float AX = FMath::Abs(static_cast<float>(X) - 64.0f);
				const float AY = FMath::Abs(static_cast<float>(Y) - 64.0f);
				const float OctDist = FMath::Max(FMath::Max(AX, AY), (AX + AY) * 0.7071f);
				if (OctDist <= 56.0f)
				{
					if (OctDist >= 52.5f)
					{
						SetPixelSafe(Pixels, W, H, X, Y, DarkOutline);
					}
					else if (OctDist >= 46.5f)
					{
						// 외곽 황금/블랙 해저드 경계 트림
						const bool bStripe = ((X + Y) / 10) % 2 == 0;
						SetPixelSafe(Pixels, W, H, X, Y, bStripe ? GoldTrim : DarkSteel);
					}
					else if (OctDist >= 28.0f)
					{
						// 4분할 장갑 플레이트 + 빛나는 균열 이음새
						const bool bSeam = (AX < 3.5f || AY < 3.5f);
						if (bSeam)
						{
							SetPixelSafe(Pixels, W, H, X, Y, (AX < 1.5f || AY < 1.5f) ? GoldTrim : DarkOutline);
						}
						else
						{
							const float Light = ((static_cast<float>(X) - 64.0f) * 0.55f - (static_cast<float>(Y) - 64.0f) * 0.83f) / 45.0f;
							SetPixelSafe(Pixels, W, H, X, Y, (Light > 0.28f) ? ArmorLight : ((Light < -0.22f) ? ArmorDark : ArmorBase));
						}
					}
					else
					{
						SetPixelSafe(Pixels, W, H, X, Y, DarkSteel);
					}
				}
			}
		}

		// 2) 4개 장갑 플레이트 볼트 & 골드 코너 리벳
		DrawRivet(32, 32, 4, GoldTrim, GoldDark);
		DrawRivet(96, 32, 4, GoldTrim, GoldDark);
		DrawRivet(32, 96, 4, GoldTrim, GoldDark);
		DrawRivet(96, 96, 4, GoldTrim, GoldDark);

		// 3) 중앙 노출된 푸른 발차기 반사 코어 (2타 기믹 직관적 암시!)
		DrawCircle(Pixels, W, H, 64, 64, 27, DarkSteel, DarkOutline, 3);
		DrawCircle(Pixels, W, H, 64, 64, 22, FColor(16, 128, 225, 255), CyanGlow, 4);
		DrawCircle(Pixels, W, H, 64, 64, 15, CyanGlow, CyanSpec, 3);
		DrawCircle(Pixels, W, H, 59, 59, 6, WhiteSpec, CyanSpec, 1);
		break;
	}
	case EObjectWeakness::HazardUnbreakable:
	default:
	{
		// [파괴 불가 위험물: 8방향 날카로운 금속 가시 플라즈마 기뢰]
		const FColor BodyLight(96, 62, 132, 255);
		const FColor BodyBase(46, 28, 68, 255);
		const FColor BodyDark(22, 14, 34, 255);
		const FColor SpikeLight(248, 124, 255, 255);
		const FColor SpikeBase(192, 42, 232, 255);
		const FColor SpikeDark(108, 22, 142, 255);
		const FColor DangerRed(255, 34, 86, 255);
		const FColor DangerBright(255, 198, 218, 255);

		// 1) 8방향 날카로운 입체 삼각 가시 돌기 (상하좌우 + 4대각선)
		for (int32 i = 0; i < 8; ++i)
		{
			const float Ang = static_cast<float>(i) * (PI * 0.25f);
			const float CosA = FMath::Cos(Ang);
			const float SinA = FMath::Sin(Ang);
			const float PerpX = -SinA;
			const float PerpY = CosA;

			const float BaseR = 33.0f;
			const float TipR = (i % 2 == 0) ? 61.0f : 56.0f;
			const float HalfBase = (i % 2 == 0) ? 9.5f : 8.0f;

			const float TipX = 64.0f + CosA * TipR;
			const float TipY = 64.0f + SinA * TipR;
			const float BaseCX = 64.0f + CosA * BaseR;
			const float BaseCY = 64.0f + SinA * BaseR;

			const float BLX = BaseCX + PerpX * HalfBase;
			const float BLY = BaseCY + PerpY * HalfBase;
			const float BRX = BaseCX - PerpX * HalfBase;
			const float BRY = BaseCY - PerpY * HalfBase;

			DrawTriangleFilled(Pixels, W, H, BaseCX, BaseCY, TipX, TipY, BLX, BLY, SpikeLight, DarkOutline, 1.5f);
			DrawTriangleFilled(Pixels, W, H, BaseCX, BaseCY, TipX, TipY, BRX, BRY, SpikeDark, DarkOutline, 1.5f);
		}

		// 2) 중앙 구체 기뢰 본체 (3톤 구면 음영 + 네온 퍼플 림)
		for (int32 Y = 22; Y < 106; ++Y)
		{
			for (int32 X = 22; X < 106; ++X)
			{
				const float DX = static_cast<float>(X) - 64.0f;
				const float DY = static_cast<float>(Y) - 64.0f;
				const float Dist = FMath::Sqrt(DX * DX + DY * DY);
				if (Dist <= 40.5f)
				{
					if (Dist >= 37.5f)
					{
						SetPixelSafe(Pixels, W, H, X, Y, DarkOutline);
					}
					else if (Dist >= 33.5f)
					{
						SetPixelSafe(Pixels, W, H, X, Y, SpikeBase);
					}
					else
					{
						const float Light = (DX * 0.58f - DY * 0.81f) / 34.0f;
						SetPixelSafe(Pixels, W, H, X, Y, (Light > 0.34f) ? BodyLight : ((Light < -0.24f) ? BodyDark : BodyBase));
					}
				}
			}
		}

		// 3) 적도 리벳 밴드
		for (int32 i = 0; i < 8; ++i)
		{
			const float Ang = static_cast<float>(i) * (PI * 0.25f) + (PI * 0.125f);
			DrawRivet(
				FMath::RoundToInt(64.0f + FMath::Cos(Ang) * 26.5f),
				FMath::RoundToInt(64.0f + FMath::Sin(Ang) * 26.5f),
				3, SpikeLight, BodyDark);
		}

		// 4) 중앙 맥동하는 적색 위험 코어 & X 경고 마크
		DrawCircle(Pixels, W, H, 64, 64, 16, DarkOutline, SpikeBase, 2);
		DrawCircle(Pixels, W, H, 64, 64, 13, DangerRed, DangerBright, 3);
		DrawThickLine(58.0f, 58.0f, 70.0f, 70.0f, 1.8f, WhiteSpec, WhiteSpec, DangerBright, false);
		DrawThickLine(70.0f, 58.0f, 58.0f, 70.0f, 1.8f, WhiteSpec, WhiteSpec, DangerBright, false);
		break;
	}
	}

	return CreateSpriteFromPixels(Key, W, H, 96.0f, 96.0f, Pixels);
}

UPaperSprite* UPhysicSpriteFactory::GetAuraRingSprite(float RadiusUU)
{
	const FName Key(*FString::Printf(TEXT("Spr_AuraRing_V3_%d"), FMath::RoundToInt(RadiusUU)));
	if (const TStrongObjectPtr<UPaperSprite>* Existing = CachedSprites.Find(Key))
	{
		return Existing->Get();
	}

	constexpr int32 W = 192;
	constexpr int32 H = 192;
	constexpr float Half = 96.0f;
	TArray<FColor> Pixels;
	Pixels.Init(FColor(0, 0, 0, 0), W * H);

	// 고해상도(192x192) 안티에일리어싱 방사형 글로우 + 부드러운 에너지 림 (픽셀 깨짐 제거)
	for (int32 Y = 0; Y < H; ++Y)
	{
		for (int32 X = 0; X < W; ++X)
		{
			const float DX = (static_cast<float>(X) + 0.5f) - Half;
			const float DY = (static_cast<float>(Y) + 0.5f) - Half;
			const float Dist = FMath::Sqrt(DX * DX + DY * DY);
			if (Dist > 93.0f)
			{
				continue;
			}

			// 부드러운 외곽 링 (가우시안 프로파일)
			const float RimDelta = (Dist - 83.0f) / 4.2f;
			const float RimGlow = FMath::Exp(-RimDelta * RimDelta) * 0.82f;

			// 은은한 내부 방사형 글로우
			const float InnerRatio = FMath::Clamp(Dist / 83.0f, 0.0f, 1.0f);
			const float InnerGlow = (Dist <= 83.0f) ? (0.06f + 0.24f * FMath::Pow(InnerRatio, 2.2f)) : 0.0f;

			// 최외곽 소프트 페이드
			const float OuterFade = FMath::Clamp((93.0f - Dist) / 6.0f, 0.0f, 1.0f);
			const float AlphaF = FMath::Clamp((RimGlow + InnerGlow) * OuterFade, 0.0f, 1.0f);
			const uint8 Alpha = static_cast<uint8>(FMath::RoundToInt(AlphaF * 255.0f));
			if (Alpha > 0)
			{
				SetPixelSafe(Pixels, W, H, X, Y, FColor(255, 255, 255, Alpha));
			}
		}
	}

	return CreateSpriteFromPixels(Key, W, H, RadiusUU * 2.0f, RadiusUU * 2.0f, Pixels, true);
}

UPaperSprite* UPhysicSpriteFactory::GetImpactShockwaveSprite(float RadiusUU)
{
	const FName Key(*FString::Printf(TEXT("Spr_ImpactShockwave_V1_%d"), FMath::RoundToInt(RadiusUU)));
	if (const TStrongObjectPtr<UPaperSprite>* Existing = CachedSprites.Find(Key))
	{
		return Existing->Get();
	}

	constexpr int32 W = 256;
	constexpr int32 H = 256;
	constexpr float Half = 128.0f;
	TArray<FColor> Pixels;
	Pixels.Init(FColor(0, 0, 0, 0), W * H);

	// 256x256 고해상도 격투 아케이드 충격파 링 + 8방향 날카로운 히트 스파크 광선 (안티에일리어싱 + Smooth 필터)
	for (int32 Y = 0; Y < H; ++Y)
	{
		for (int32 X = 0; X < W; ++X)
		{
			const float DX = (static_cast<float>(X) + 0.5f) - Half;
			const float DY = (static_cast<float>(Y) + 0.5f) - Half;
			const float Dist = FMath::Sqrt(DX * DX + DY * DY);
			if (Dist > 124.0f)
			{
				continue;
			}

			const float Angle = FMath::Atan2(DY, DX);

			// 1) 메인 외곽 얇고 날카로운 충격파 링 (R = 104px, 가우시안 안티에일리어싱)
			const float OuterDelta = (Dist - 104.0f) / 3.4f;
			const float OuterRing = FMath::Exp(-OuterDelta * OuterDelta);
			const float OuterHaloDelta = (Dist - 104.0f) / 10.5f;
			const float OuterHalo = FMath::Exp(-OuterHaloDelta * OuterHaloDelta) * 0.34f;

			// 2) 보조 내부 미세 파동 링 (R = 80px)
			const float InnerDelta = (Dist - 80.0f) / 2.2f;
			const float InnerRing = FMath::Exp(-InnerDelta * InnerDelta) * 0.38f;

			// 3) 8방향 격투 히트 스파크 광선 (주 4방향 길고 선명, 보조 4방향 짧고 날렵)
			const float MainStar = FMath::Pow(FMath::Abs(FMath::Cos(Angle * 2.0f)), 18.0f);
			const float SubStar = FMath::Pow(FMath::Abs(FMath::Cos((Angle + PI * 0.25f) * 2.0f)), 24.0f) * 0.65f;
			const float RadialEnvelope = FMath::Clamp(1.0f - (Dist / 96.0f), 0.0f, 1.0f);
			const float CoreFlash = FMath::Exp(-(Dist * Dist) / (22.0f * 22.0f)) * 0.55f;
			const float SparkRays = (MainStar + SubStar) * FMath::Pow(RadialEnvelope, 1.35f) * 0.85f;

			const float OuterFade = FMath::Clamp((124.0f - Dist) / 8.0f, 0.0f, 1.0f);
			const float TotalAlpha = FMath::Clamp((OuterRing + OuterHalo + InnerRing + SparkRays + CoreFlash) * OuterFade, 0.0f, 1.0f);
			const uint8 Alpha = static_cast<uint8>(FMath::RoundToInt(TotalAlpha * 255.0f));
			if (Alpha > 0)
			{
				SetPixelSafe(Pixels, W, H, X, Y, FColor(255, 255, 255, Alpha));
			}
		}
	}

	return CreateSpriteFromPixels(Key, W, H, RadiusUU * 2.0f, RadiusUU * 2.0f, Pixels, true);
}

UPaperSprite* UPhysicSpriteFactory::GetBossArmorBadgeSprite(int32 RemainingPunchHits)
{
	const int32 Mode = FMath::Clamp(RemainingPunchHits, 0, 2);
	const FName Key(*FString::Printf(TEXT("Spr_BossArmorBadge_V1_%d"), Mode));
	if (const TStrongObjectPtr<UPaperSprite>* Existing = CachedSprites.Find(Key))
	{
		return Existing->Get();
	}

	constexpr int32 W = 96;
	constexpr int32 H = 32;
	TArray<FColor> Pixels;
	Pixels.Init(FColor(0, 0, 0, 0), W * H);

	const FColor BgColor = (Mode == 2)
		? FColor(36, 10, 14, 235)
		: ((Mode == 1) ? FColor(34, 18, 8, 230) : FColor(8, 28, 44, 235));
	const FColor BorderColor = (Mode == 2)
		? FColor(255, 200, 55, 255)
		: ((Mode == 1) ? FColor(255, 145, 45, 255) : FColor(65, 235, 255, 255));
	const FColor InnerDark(16, 18, 26, 255);
	const FColor RedPipFill(255, 62, 42, 255);
	const FColor RedPipHi(255, 180, 120, 255);
	const FColor CyanPipFill(45, 215, 255, 255);
	const FColor CyanPipHi(210, 252, 255, 255);
	const FColor ArrowColor(255, 238, 120, 255);

	// 둥근 모서리 배지 본체 + 테두리
	const int32 PadX = (Mode == 2) ? 4 : ((Mode == 1) ? 14 : 22);
	for (int32 Y = 3; Y <= H - 4; ++Y)
	{
		for (int32 X = PadX; X <= W - 1 - PadX; ++X)
		{
			const bool bCorner = ((X == PadX || X == W - 1 - PadX) && (Y == 3 || Y == H - 4));
			if (bCorner)
			{
				continue;
			}
			const bool bBorder = (X <= PadX + 1 || X >= W - 2 - PadX || Y <= 4 || Y >= H - 5);
			SetPixelSafe(Pixels, W, H, X, Y, bBorder ? BorderColor : BgColor);
		}
	}

	auto DrawPip = [&](int32 CX, int32 CY, int32 HalfW, int32 HalfH, const FColor& FillC, const FColor& HiC)
	{
		FillRect(Pixels, W, H, CX - HalfW - 1, CY - HalfH - 1, CX + HalfW + 1, CY + HalfH + 1, InnerDark);
		FillRect(Pixels, W, H, CX - HalfW, CY - HalfH, CX + HalfW, CY + HalfH, FillC);
		FillRect(Pixels, W, H, CX - HalfW + 1, CY - HalfH + 1, CX + HalfW - 1, CY - HalfH + 3, HiC);
	};

	auto DrawArrowRight = [&](int32 X0, int32 CY)
	{
		FillRect(Pixels, W, H, X0, CY - 1, X0 + 5, CY + 1, ArrowColor);
		FillRect(Pixels, W, H, X0 + 4, CY - 3, X0 + 5, CY + 3, ArrowColor);
		FillRect(Pixels, W, H, X0 + 6, CY - 2, X0 + 6, CY + 2, ArrowColor);
		SetPixelSafe(Pixels, W, H, X0 + 7, CY, ArrowColor);
	};

	if (Mode == 2)
	{
		// [주먹 2회] + 화살표 + [발차기 1회] : [■][■] -> [■]
		DrawPip(20, 16, 7, 7, RedPipFill, RedPipHi);
		DrawPip(40, 16, 7, 7, RedPipFill, RedPipHi);
		DrawArrowRight(53, 16);
		DrawPip(74, 16, 7, 7, CyanPipFill, CyanPipHi);
	}
	else if (Mode == 1)
	{
		// [주먹 1회] + 화살표 + [발차기 1회] : [■] -> [■]
		DrawPip(30, 16, 7, 7, RedPipFill, RedPipHi);
		DrawArrowRight(44, 16);
		DrawPip(65, 16, 7, 7, CyanPipFill, CyanPipHi);
	}
	else
	{
		// 코어 노출 완료: [발차기!] 강조 대형 푸른 다이아몬드/화살표
		DrawPip(40, 16, 8, 8, CyanPipFill, CyanPipHi);
		DrawArrowRight(54, 16);
	}

	return CreateSpriteFromPixels(Key, W, H, 78.0f, 26.0f, Pixels, false);
}

UPaperSprite* UPhysicSpriteFactory::GetFragmentSprite(int32 VariantIndex)
{
	const int32 ClampedIdx = FMath::Abs(VariantIndex) % 4;
	const FName Key(*FString::Printf(TEXT("Spr_Fragment_V2_%d"), ClampedIdx));
	if (const TStrongObjectPtr<UPaperSprite>* Existing = CachedSprites.Find(Key))
	{
		return Existing->Get();
	}

	constexpr int32 W = 32;
	constexpr int32 H = 32;
	TArray<FColor> Pixels;
	Pixels.Init(FColor(0, 0, 0, 0), W * H);

	const FColor DarkEdge(38, 42, 54, 255);
	const FColor LightFacet(255, 255, 255, 255);
	const FColor BaseFacet(226, 232, 242, 255);
	const FColor ShadowFacet(156, 166, 184, 255);

	// 4종 비대칭 입체 파편(목재/강철/크리스탈 조각) - SetSpriteColor로 약점 색상이 곱해짐
	if (ClampedIdx == 0)
	{
		DrawTriangleFilled(Pixels, W, H, 5.0f, 8.0f, 27.0f, 13.0f, 14.0f, 26.0f, BaseFacet, DarkEdge, 1.5f);
		DrawTriangleFilled(Pixels, W, H, 5.0f, 8.0f, 27.0f, 13.0f, 16.0f, 16.0f, LightFacet, DarkEdge, 0.8f);
	}
	else if (ClampedIdx == 1)
	{
		DrawTriangleFilled(Pixels, W, H, 4.0f, 17.0f, 22.0f, 5.0f, 28.0f, 23.0f, BaseFacet, DarkEdge, 1.5f);
		DrawTriangleFilled(Pixels, W, H, 4.0f, 17.0f, 18.0f, 18.0f, 28.0f, 23.0f, ShadowFacet, DarkEdge, 0.8f);
	}
	else if (ClampedIdx == 2)
	{
		DrawTriangleFilled(Pixels, W, H, 8.0f, 4.0f, 26.0f, 9.0f, 19.0f, 28.0f, LightFacet, DarkEdge, 1.5f);
		DrawTriangleFilled(Pixels, W, H, 8.0f, 4.0f, 15.0f, 18.0f, 19.0f, 28.0f, ShadowFacet, DarkEdge, 0.8f);
	}
	else
	{
		DrawTriangleFilled(Pixels, W, H, 3.0f, 13.0f, 28.0f, 9.0f, 24.0f, 24.0f, BaseFacet, DarkEdge, 1.5f);
		DrawTriangleFilled(Pixels, W, H, 3.0f, 13.0f, 28.0f, 9.0f, 15.0f, 16.0f, LightFacet, DarkEdge, 0.8f);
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

void UPhysicSpriteFactory::PrewarmAllAssets()
{
	// 1) 캐릭터 전 자세·공격 플립북 사전 디코딩 및 GPU 텍스처 업로드
	const ECharacterStance AllStances[] = {
		ECharacterStance::Standing,
		ECharacterStance::Jumping,
		ECharacterStance::Crouching,
		ECharacterStance::Dodging,
		ECharacterStance::Stunned
	};
	for (ECharacterStance Stance : AllStances)
	{
		GetCharacterFlipbook(Stance, false, EAttackType::Punch);
		GetCharacterFlipbook(Stance, true, EAttackType::Punch);
		GetCharacterFlipbook(Stance, true, EAttackType::Kick);
	}

	// 2) 공격 궤적, 파동권, 충격파, 오라 링, 보스 배지 사전 생성
	GetAttackSlashSprite(EAttackType::Punch);
	GetAttackSlashSprite(EAttackType::Kick);
	GetHadoukenSprite();
	GetImpactShockwaveSprite(64.0f);
	GetAuraRingSprite(38.0f);
	GetAuraRingSprite(44.0f);
	GetAuraRingSprite(95.0f);
	GetBossArmorBadgeSprite(0);
	GetBossArmorBadgeSprite(1);
	GetBossArmorBadgeSprite(2);

	// 3) 날아오는 오브젝트 5종 및 파편 4종 사전 로드
	const EObjectWeakness AllWeaknesses[] = {
		EObjectWeakness::PunchOnly,
		EObjectWeakness::KickOnly,
		EObjectWeakness::FreeHit,
		EObjectWeakness::BossArmored,
		EObjectWeakness::HazardUnbreakable
	};
	for (EObjectWeakness W : AllWeaknesses)
	{
		GetFlyingObjectSprite(W);
	}
	for (int32 i = 0; i < 4; ++i)
	{
		GetFragmentSprite(i);
	}
}


