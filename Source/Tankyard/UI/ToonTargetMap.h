// The map that opens for an artillery strike. Put a finger on it, slide to the right place, let go: the shells are on their way.

#pragma once

#include "CoreMinimal.h"
#include "UI/ToonMap.h"

class SToonTargetMap : public SToonMap
{
public:
	SLATE_BEGIN_ARGS(SToonTargetMap) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AToonPlayerController>, Player)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs) { SToonMap::Construct(SToonMap::FArguments().Player(InArgs._Player).Height(900.f)); }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;

	virtual FReply OnTouchStarted(const FGeometry& Geometry, const FPointerEvent& Event) override { return Down(Geometry, Event); }
	virtual FReply OnTouchMoved(const FGeometry& Geometry, const FPointerEvent& Event) override { return Move(Geometry, Event); }
	virtual FReply OnTouchEnded(const FGeometry& Geometry, const FPointerEvent& Event) override { return Up(Geometry, Event); }
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override { return Down(Geometry, Event); }
	virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override { return Move(Geometry, Event); }
	virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override { return Up(Geometry, Event); }
	virtual void OnMouseCaptureLost(const FCaptureLostEvent&) override { Finger = INDEX_NONE; }

private:
	FReply Down(const FGeometry& Geometry, const FPointerEvent& Event);
	FReply Move(const FGeometry& Geometry, const FPointerEvent& Event);
	FReply Up(const FGeometry& Geometry, const FPointerEvent& Event);

	int32 Finger = INDEX_NONE;
	FVector2f Aim = FVector2f::ZeroVector;
};
