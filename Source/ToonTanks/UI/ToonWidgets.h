// The small building blocks every screen is made of.

#pragma once

#include "CoreMinimal.h"
#include "UI/ToonStyle.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"

/** A chunky button that sinks when pressed. */
class SToonButton : public SButton
{
public:
	SLATE_BEGIN_ARGS(SToonButton)
		: _Picture(nullptr)
		, _Color(ToonStyle::Calm)
		, _FontSize(30.f)
		, _MinWidth(0.f)
		, _Height(104.f)
		, _Radius(26.f)
		, _SidePadding(26.f)
	{}
		SLATE_ATTRIBUTE(FText, Text)

		/** A smaller second line. */
		SLATE_ATTRIBUTE(FText, Hint)

		/** Name of a texture in UI/Icons, without the T_ prefix. */
		SLATE_ARGUMENT(FString, Icon)

		/** Shown instead of an icon, as big as the button allows. */
		SLATE_ARGUMENT(const FSlateBrush*, Picture)

		SLATE_ATTRIBUTE(FLinearColor, Color)
		SLATE_ARGUMENT(float, FontSize)
		SLATE_ARGUMENT(float, MinWidth)
		SLATE_ARGUMENT(float, Height)
		SLATE_ARGUMENT(float, Radius)
		SLATE_ARGUMENT(float, SidePadding)
		SLATE_EVENT(FSimpleDelegate, OnPress)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;

private:
	TAttribute<FLinearColor> Color;
	float Radius = 26.f;
	FSimpleDelegate Press;
};

/** A patch to pick a colour or a pattern with. The chosen one has a bright frame, a taken one is crossed out. */
class SToonSwatch : public SButton
{
public:
	SLATE_BEGIN_ARGS(SToonSwatch)
		: _Color(FLinearColor::White)
		, _Picture(nullptr)
		, _Height(100.f)
		, _Chosen(false)
		, _Taken(false)
	{}
		SLATE_ATTRIBUTE(FLinearColor, Color)

		/** Drawn in the colour. A plain square without it. */
		SLATE_ARGUMENT(const FSlateBrush*, Picture)
		SLATE_ARGUMENT(float, Height)
		SLATE_ATTRIBUTE(bool, Chosen)
		SLATE_ATTRIBUTE(bool, Taken)
		SLATE_EVENT(FSimpleDelegate, OnPress)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& PaintStyle, bool bParentEnabled) const override;

private:
	TAttribute<FLinearColor> Color;
	TAttribute<bool> Chosen;
	TAttribute<bool> Taken;
	const FSlateBrush* Picture = nullptr;
	FSimpleDelegate Press;
};

/** An empty area that reports how far a finger or the mouse moves on it. */
class SToonDragArea : public SLeafWidget
{
public:
	DECLARE_DELEGATE_OneParam(FOnDrag, float);

	SLATE_BEGIN_ARGS(SToonDragArea) {}
		/** Sideways, in units of the layout. Also called with 0 while the finger rests. */
		SLATE_EVENT(FOnDrag, OnDrag)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual void Tick(const FGeometry& Geometry, const double CurrentTime, const float DeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override { return Layer; }
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

	virtual FReply OnTouchStarted(const FGeometry& Geometry, const FPointerEvent& Event) override { return Down(Geometry, Event); }
	virtual FReply OnTouchMoved(const FGeometry& Geometry, const FPointerEvent& Event) override { return Move(Geometry, Event); }
	virtual FReply OnTouchEnded(const FGeometry& Geometry, const FPointerEvent& Event) override { return Up(Event); }
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override { return Down(Geometry, Event); }
	virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override { return Move(Geometry, Event); }
	virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override { return Up(Event); }
	virtual void OnMouseCaptureLost(const FCaptureLostEvent&) override { Finger = INDEX_NONE; }

private:
	FReply Down(const FGeometry& Geometry, const FPointerEvent& Event);
	FReply Move(const FGeometry& Geometry, const FPointerEvent& Event);
	FReply Up(const FPointerEvent& Event);

	FOnDrag Drag;
	int32 Finger = INDEX_NONE;
	float LastX = 0.f;
};

/** A bar that fills up: health, fuel, tank stats. Follows its value smoothly and leaves a trail when it drops. */
class SToonBar : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SToonBar)
		: _Fraction(1.f)
		, _Color(ToonStyle::Go)
		, _Width(300.f)
		, _Height(28.f)
	{}
		SLATE_ATTRIBUTE(float, Fraction)
		SLATE_ATTRIBUTE(FLinearColor, Color)
		SLATE_ARGUMENT(float, Width)
		SLATE_ARGUMENT(float, Height)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual void Tick(const FGeometry& Geometry, const double CurrentTime, const float DeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return Size; }

private:
	TAttribute<float> Fraction;
	TAttribute<FLinearColor> Color;
	FVector2D Size = FVector2D::ZeroVector;
	float Shown = 0.f;
	float Trail = 0.f;
};

namespace ToonUI
{
	/** The sound of a pressed button. */
	void Click();

	/** Outlined text. */
	TSharedRef<SWidget> Label(const TAttribute<FText>& Text, float Size, const TAttribute<FSlateColor>& Color = FSlateColor(ToonStyle::Text), int32 Outline = 0);

	TSharedRef<SWidget> Icon(const FString& Name, float Size, const FLinearColor& Tint = FLinearColor::White);

	/** A rounded panel with a dark outline. */
	TSharedRef<SWidget> Panel(const TSharedRef<SWidget>& Content, const FMargin& Padding, const FLinearColor& Fill = ToonStyle::Panel, float Radius = 34.f, float Outline = 6.f);

	/** Paints a box anywhere inside a widget. */
	void DrawBox(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FSlateBrush* Brush, const FVector2f& Position, const FVector2f& Size, const FLinearColor& Tint);

	/** Same, centred on a point. Turns it when an angle in radians is given. */
	void DrawCentered(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FSlateBrush* Brush, const FVector2f& Center, const FVector2f& Size, const FLinearColor& Tint, float Angle = 0.f);

	void DrawTextCentered(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FString& Text, const FSlateFontInfo& Font, const FVector2f& Center, const FLinearColor& Tint);
}
