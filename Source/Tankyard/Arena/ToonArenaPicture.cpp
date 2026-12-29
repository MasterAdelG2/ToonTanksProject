#include "Arena/ToonArenaPicture.h"

#include "Arena/ToonArenaGrid.h"
#include "Async/ParallelFor.h"
#include "Core/ToonTypes.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"

namespace
{
	/** Colours of the things that stand on the ground. */
	struct FPalette
	{
		FLinearColor Border;
		FLinearColor Wall;
		FLinearColor Tree;
		FLinearColor Rock;
	};

	FPalette GetPalette(FName Theme)
	{
		if (Theme == TEXT("Desert"))
		{
			return { FColor(196, 108, 60), FColor(238, 196, 128), FColor(86, 170, 92), FColor(204, 146, 90) };
		}
		if (Theme == TEXT("Snow"))
		{
			return { FColor(222, 234, 246), FColor(150, 210, 240), FColor(50, 128, 98), FColor(150, 170, 196) };
		}
		return { FColor(64, 156, 66), FColor(196, 188, 180), FColor(88, 182, 80), FColor(150, 154, 168) };
	}

	const FLinearColor Ink = FColor(22, 26, 46);

	/** 1 inside a shape, 0 outside, with a soft edge one pixel wide. Distance is below zero inside. */
	float Cover(float Distance)
	{
		return FMath::Clamp(0.5f - Distance * ToonArenaPicture::CellPixels, 0.f, 1.f);
	}

	/** Distance to a square with round corners around the origin. */
	float Box(const FVector2f& P, float Half, float Round)
	{
		const FVector2f Q(FMath::Abs(P.X) - Half + Round, FMath::Abs(P.Y) - Half + Round);
		return FVector2f(FMath::Max(Q.X, 0.f), FMath::Max(Q.Y, 0.f)).Size() + FMath::Min(FMath::Max(Q.X, Q.Y), 0.f) - Round;
	}
}

TArray<FColor> ToonArenaPicture::PaintPixels(const FToonArenaRow& Arena, FIntPoint& OutSize)
{
	FToonArenaGrid Grid;
	OutSize = FIntPoint::ZeroValue;
	if (!Grid.Parse(Arena.Layout, Arena.Heights))
	{
		return {};
	}
	const FPalette Palette = GetPalette(Arena.Theme);
	OutSize = FIntPoint(Grid.Width, Grid.Height) * CellPixels;

	TArray<FColor> Pixels;
	Pixels.SetNumUninitialized(OutSize.X * OutSize.Y);
	// Every row by itself, so all cores of a phone can help. The lobby would stutter otherwise.
	ParallelFor(OutSize.Y, [&](int32 Y)
	{
		for (int32 X = 0; X < OutSize.X; ++X)
		{
			const FVector2f At((X + 0.5f) / CellPixels, (Y + 0.5f) / CellPixels); // in cells from the top left corner
			const FVector Place = FVector(Grid.Height * 0.5 - At.Y, At.X - Grid.Width * 0.5, 0.) * FToonArenaGrid::CellSize;

			// Ground: patches of two greens, bare slopes, lit from the top left like the real thing
			constexpr float Near = 60.f;
			const float Height = Grid.HeightAt(Place);
			const float Up = Grid.HeightAt(Place + FVector(Near, 0, 0)) - Grid.HeightAt(Place - FVector(Near, 0, 0));
			const float Across = Grid.HeightAt(Place + FVector(0, Near, 0)) - Grid.HeightAt(Place - FVector(0, Near, 0));
			const float Steep = FVector2f(Up, Across).Size() / (Near * 2.f);
			const float Patch = FMath::PerlinNoise2D(FVector2D(Place) / 900.) + 0.5f * FMath::PerlinNoise2D(FVector2D(Place) / 330.);

			FLinearColor Color = FMath::Lerp(Arena.GroundLight, Arena.GroundDark, FMath::SmoothStep(0.f, 0.08f, Patch));
			Color *= 1.f + 0.16f * FMath::Clamp(Height / FToonArenaGrid::LevelHeight, 0.f, 2.f);
			Color = FMath::Lerp(Color, Arena.Slope, FMath::SmoothStep(0.2f, 0.34f, Steep));
			Color *= FMath::Clamp(1.f + (Across - Up) * 0.006f, 0.6f, 1.45f);
			Color = FMath::Lerp(Color, Arena.Shore, FMath::SmoothStep(0.30f, 0.42f, Grid.WaterAt(Place)));
			Color = FMath::Lerp(Color, Arena.Water, 1.f - FMath::SmoothStep(-21.f, -14.f, Height));

			// What stands on it, from this cell and the ones around it
			const FIntPoint Here(FMath::FloorToInt32(At.X), FMath::FloorToInt32(At.Y));
			for (const bool bShadow : { true, false })
			{
				for (int32 Offset = 0; Offset < 9; ++Offset)
				{
					const FIntPoint Cell = Here + FIntPoint(Offset % 3 - 1, Offset / 3 - 1);
					if (!Grid.IsInside(Cell))
					{
						continue;
					}
					const FVector2f P = At - FVector2f(Cell.X + 0.5f, Cell.Y + 0.5f) - (bShadow ? FVector2f(0.14f, 0.16f) : FVector2f::ZeroVector);
					const bool bEdge = Cell.X == 0 || Cell.Y == 0 || Cell.X == Grid.Width - 1 || Cell.Y == Grid.Height - 1;

					float Shape = 1.f;
					FLinearColor Fill = FLinearColor::White;
					switch (Grid.At(Cell))
					{
					case EToonCell::Wall:
						Shape = Box(P, 0.5f, bEdge ? 0.2f : 0.08f);
						Fill = bEdge ? Palette.Border : Palette.Wall;
						break;
					case EToonCell::CrackedWall:
						Shape = Box(P, 0.47f, 0.14f);
						Fill = Palette.Wall * (FMath::Abs(P.X + 0.35f * FMath::Sin(P.Y * 9.f)) < 0.07f ? 0.2f : 0.82f);
						break;
					case EToonCell::Crate:
						Shape = Box(P, 0.4f, 0.03f);
						Fill = FLinearColor(FMath::Abs(P.X + P.Y) < 0.1f || Box(P, 0.28f, 0.f) > 0.f ? FColor(142, 92, 46) : FColor(206, 146, 82));
						break;
					case EToonCell::Tree:
						Shape = P.Size() - 0.42f;
						Fill = Palette.Tree * ((P + FVector2f(0.1f, 0.12f)).Size() < 0.2f ? 1.35f : 1.f);
						break;
					case EToonCell::Rock:
						Shape = P.Size() - 0.42f + 0.05f * FMath::Sin(FMath::Atan2(P.Y, P.X) * 5.f);
						Fill = Palette.Rock * (P.Y < -0.06f ? 1.15f : 0.85f);
						break;
					default:
						continue;
					}
					if (bShadow)
					{
						Color = FMath::Lerp(Color, Color * 0.55f, Cover(Shape));
					}
					else
					{
						Color = FMath::Lerp(Color, Ink, Cover(Shape - 0.07f));
						Color = FMath::Lerp(Color, Fill, Cover(Shape));
					}
				}
			}
			Color.A = 1.f;
			Pixels[Y * OutSize.X + X] = Color.GetClamped().ToFColor(true);
		}
	});
	return Pixels;
}

UTexture2D* ToonArenaPicture::Paint(const FToonArenaRow& Arena)
{
	FIntPoint Size;
	const TArray<FColor> Pixels = PaintPixels(Arena, Size);
	UTexture2D* Texture = Pixels.IsEmpty() ? nullptr : UTexture2D::CreateTransient(Size.X, Size.Y, PF_B8G8R8A8);
	if (Texture)
	{
		Texture->SRGB = true;
		Texture->Filter = TF_Bilinear;
		FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
		FMemory::Memcpy(Mip.BulkData.Lock(LOCK_READ_WRITE), Pixels.GetData(), Pixels.Num() * sizeof(FColor));
		Mip.BulkData.Unlock();
		Texture->UpdateResource();
	}
	return Texture;
}
