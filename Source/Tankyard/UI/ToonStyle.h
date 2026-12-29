// Colours, fonts and boxes used by every screen. Change the look of the whole interface here.
//
// Sizes are for a 1080 pixel high screen. Unreal scales them to the phone.

#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Styling/SlateBrush.h"


namespace ToonStyle
{
	// Named after their job, not their hue.
	inline const FLinearColor Ink = FLinearColor(FColor(22, 30, 58));         // outlines and shadows
	inline const FLinearColor Panel = FLinearColor(FColor(33, 46, 88));       // big surfaces
	inline const FLinearColor PanelRaised = FLinearColor(FColor(50, 68, 122)); // rows and fields on a panel
	inline const FLinearColor Text = FLinearColor::White;
	inline const FLinearColor TextSoft = FLinearColor(FColor(188, 202, 236));
	inline const FLinearColor Go = FLinearColor(FColor(72, 200, 98));         // the main action
	inline const FLinearColor Calm = FLinearColor(FColor(38, 150, 232));      // other actions
	inline const FLinearColor Highlight = FLinearColor(FColor(255, 196, 36)); // titles, own name
	inline const FLinearColor Danger = FLinearColor(FColor(236, 70, 70));     // leave, low health
	inline const FLinearColor Special = FLinearColor(FColor(146, 88, 232));   // abilities
	inline const FLinearColor Quiet = FLinearColor(FColor(82, 98, 146));      // disabled, secondary

	FSlateFontInfo Font(float Size, int32 Outline = 0);

	/** Rounded boxes, kept forever so widgets can point at them. */
	const FSlateBrush* Box(const FLinearColor& Fill, float Radius, float OutlineWidth = 0.f, const FLinearColor& Outline = Ink);

	/** A brush that is a full circle at any size. */
	const FSlateBrush* Circle(const FLinearColor& Fill, float OutlineWidth = 0.f, const FLinearColor& Outline = Ink);

	FLinearColor Darker(const FLinearColor& Color, float Amount = 0.62f);

}
