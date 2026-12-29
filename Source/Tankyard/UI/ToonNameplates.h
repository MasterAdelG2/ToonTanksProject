// Names and health bars above the tanks and damage numbers. With a radar, also arrows towards opponents outside the picture.
// Painted by one widget, which is much cheaper on a phone than a widget per tank.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

class AToonPlayerController;

class SToonNameplates : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SToonNameplates) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AToonPlayerController>, Player)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs) { Player = InArgs._Player; }

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;

private:
	/** False when the point is behind the camera. */
	bool ToScreen(const FGeometry& Geometry, const FVector& World, FVector2f& OutPosition) const;

	TWeakObjectPtr<AToonPlayerController> Player;
};
