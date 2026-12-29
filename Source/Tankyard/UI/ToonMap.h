// The arena from above: where the player is, and with a radar everybody else who is still in the round.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

class AToonPlayerController;
class AToonTank;

class SToonMap : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SToonMap)
		: _Height(346.f)
	{}
		SLATE_ARGUMENT(TWeakObjectPtr<AToonPlayerController>, Player)

		/** As high as this, and as wide as the arena needs. */
		SLATE_ARGUMENT(float, Height)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual FVector2D ComputeDesiredSize(float) const override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;

	/** Between a place on this widget and one in the arena. */
	FVector ToWorld(const FVector2f& Size, const FVector2f& Place) const;
	FVector2f FromWorld(const FVector2f& Size, const FVector& Place) const;

protected:
	/** Arena, safe area and tanks. The own tank says "YOU" when asked to. Returns the next free layer. */
	int32 PaintMap(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, bool bSayYou) const;

	/** Half the arena in cm: X up the map, Y across it. */
	FVector2D GetHalfSize() const;

	TWeakObjectPtr<AToonPlayerController> Player;

private:
	float Height = 0.f;

	/** When the map was opened, to explain it for a moment. Painting is the only thing a widget does while it is visible, so it keeps the time. */
	mutable double OpenedAt = 0.;
	mutable double PaintedAt = -1.;
};
