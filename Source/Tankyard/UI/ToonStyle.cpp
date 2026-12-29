#include "UI/ToonStyle.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Core/ToonData.h"
#include "Styling/CoreStyle.h"

namespace ToonStyle
{
	FSlateFontInfo Font(float Size, int32 Outline)
	{
		// Roboto Black ships with every Unreal build.
		FSlateFontInfo Info = FCoreStyle::GetDefaultFontStyle("Black", Size);
		if (Outline > 0)
		{
			Info.OutlineSettings = FFontOutlineSettings(Outline, Ink);
			Info.OutlineSettings.bSeparateFillAlpha = true;
		}
		return Info;
	}

	namespace
	{
		/** Looked up many times per frame, so the key is plain numbers and never allocates. */
		struct FBoxKey
		{
			FLinearColor Fill;
			FLinearColor Outline;
			float Radius; // below zero for a circle
			float OutlineWidth;

			bool operator==(const FBoxKey& Other) const { return FMemory::Memcmp(this, &Other, sizeof(FBoxKey)) == 0; }
			friend uint32 GetTypeHash(const FBoxKey& Key) { return FCrc::MemCrc32(&Key, sizeof(FBoxKey)); }
		};

		const FSlateBrush* FindOrMake(const FBoxKey& Key)
		{
			static TMap<FBoxKey, TUniquePtr<FSlateBrush>> Brushes;
			TUniquePtr<FSlateBrush>& Brush = Brushes.FindOrAdd(Key);
			if (!Brush)
			{
				const bool bCircle = Key.Radius < 0.f;
				Brush = MakeUnique<FSlateBrush>(FSlateRoundedBoxBrush(Key.Fill, bCircle ? 1.f : Key.Radius, Key.Outline, Key.OutlineWidth));
				if (bCircle)
				{
					Brush->OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
				}
			}
			return Brush.Get();
		}
	}

	const FSlateBrush* Box(const FLinearColor& Fill, float Radius, float OutlineWidth, const FLinearColor& Outline)
	{
		return FindOrMake({ Fill, Outline, FMath::Max(0.f, Radius), OutlineWidth });
	}

	const FSlateBrush* Circle(const FLinearColor& Fill, float OutlineWidth, const FLinearColor& Outline)
	{
		return FindOrMake({ Fill, Outline, -1.f, OutlineWidth });
	}

	FLinearColor Darker(const FLinearColor& Color, float Amount)
	{
		return FLinearColor(Color.R * Amount * Amount, Color.G * Amount * Amount, Color.B * Amount * Amount, Color.A);
	}
}
