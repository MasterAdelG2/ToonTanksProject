#include "UI/ToonTargetMap.h"

#include "Core/ToonData.h"
#include "Core/ToonSettings.h"
#include "Game/ToonPlayerController.h"
#include "UI/ToonWidgets.h"

FReply SToonTargetMap::Down(const FGeometry& Geometry, const FPointerEvent& Event)
{
	Finger = Event.GetPointerIndex();
	Aim = FVector2f(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()));
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SToonTargetMap::Move(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Finger != int32(Event.GetPointerIndex()))
	{
		return FReply::Unhandled();
	}
	Aim = FVector2f(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()));
	return FReply::Handled();
}

FReply SToonTargetMap::Up(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Finger != int32(Event.GetPointerIndex()))
	{
		return FReply::Unhandled();
	}
	Finger = INDEX_NONE;
	const FVector2f Size(Geometry.GetLocalSize());
	const FVector2f Place(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()));
	const bool bOnMap = Place.X > -30.f && Place.Y > -30.f && Place.X < Size.X + 30.f && Place.Y < Size.Y + 30.f; // sliding off calls it off
	if (bOnMap && Player.IsValid())
	{
		Player->UseAbilityAt(ToWorld(Size, Place));
	}
	return FReply::Handled().ReleaseMouseCapture();
}

int32 SToonTargetMap::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
	Layer = PaintMap(Geometry, Out, Layer, true);

	const FVector2f Size(Geometry.GetLocalSize());
	if (Finger != INDEX_NONE)
	{
		// The thumb hides the place it points at, these lines still show it.
		const FSlateBrush* Line = ToonStyle::Box(FLinearColor(1.f, 0.1f, 0.08f, 0.75f), 1.f, 0.f);
		const FVector2f Spot(FMath::Clamp(Aim.X, 0.f, Size.X), FMath::Clamp(Aim.Y, 0.f, Size.Y));
		ToonUI::DrawBox(Out, Layer, Geometry, Line, FVector2f(0.f, Spot.Y - 2.f), FVector2f(Size.X, 4.f), FLinearColor::White);
		ToonUI::DrawBox(Out, Layer, Geometry, Line, FVector2f(Spot.X - 2.f, 0.f), FVector2f(4.f, Size.Y), FLinearColor::White);
		const float Radius = UToonSettings::Get().ArtilleryRadius * Size.Y / float(GetHalfSize().X * 2.);
		ToonUI::DrawCentered(Out, Layer, Geometry, ToonStyle::Circle(FLinearColor(1.f, 0.1f, 0.08f, 0.35f), 5.f, ToonStyle::Danger), Aim, FVector2f(Radius * 2.f), FLinearColor::White);
		ToonUI::DrawCentered(Out, Layer + 1, Geometry, UToonData::Get().IconBrush(TEXT("Artillery")), Aim, FVector2f(44.f), FLinearColor::White);
	}
	ToonUI::DrawTextCentered(Out, Layer + 2, Geometry, NSLOCTEXT("Toon", "TapTarget", "TAP WHERE THE SHELLS SHOULD FALL").ToString(), ToonStyle::Font(32, 6), FVector2f(Size.X * 0.5f, Size.Y - 40.f), ToonStyle::Highlight);
	return Layer + 3;
}
