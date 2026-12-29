// Paints a small map of an arena for the lobby, seen from above. It is made from the same layout as the
// battlefield, so an arena that was just edited shows up correctly without anybody drawing a thumbnail.

#pragma once

#include "CoreMinimal.h"

class UTexture2D;
struct FToonArenaRow;

namespace ToonArenaPicture
{
	/** Pixels per cell, in both directions. */
	constexpr int32 CellPixels = 12;

	/** Row by row from the top left. Empty when the layout cannot be played. */
	TArray<FColor> PaintPixels(const FToonArenaRow& Arena, FIntPoint& OutSize);

	/** The same as a texture. Null when the layout cannot be played. */
	UTexture2D* Paint(const FToonArenaRow& Arena);
}
