// The thumbs' part of the screen.
//
//   One side    a joystick that appears where the thumb lands and drives in any direction
//   Other side  the aim stick: it points where the gun should go, pushed to its red edge it also fires,
//               and a quick tap shoots at the closest enemy. Next to it the tank's ability.
//               Or, chosen in the options: gun left, FIRE, gun right. Sliding off FIRE while holding
//               it also turns the gun, so one thumb can aim and shoot at the same time.
//
// One widget handles every finger, so any combination works at once. A mouse counts as one more finger.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

class AToonPlayerController;

class SToonTouchControls : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SToonTouchControls) : _LeftHanded(false), _AimStick(false), _TurnBar(false), _AimSize(1.f), _HintAlpha(0.f) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AToonPlayerController>, Player)

		/** Swaps the two sides. */
		SLATE_ATTRIBUTE(bool, LeftHanded)

		/** The aim stick instead of FIRE and two gun buttons. */
		SLATE_ATTRIBUTE(bool, AimStick)

		/** The turn bar instead of whatever else aims. */
		SLATE_ATTRIBUTE(bool, TurnBar)

		/** 1 is normal */
		SLATE_ATTRIBUTE(float, AimSize)

		/** Above zero, every control is labelled. */
		SLATE_ATTRIBUTE(float, HintAlpha)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;

	virtual FReply OnTouchStarted(const FGeometry& Geometry, const FPointerEvent& Event) override { return PointerDown(Geometry, Event); }
	virtual FReply OnTouchMoved(const FGeometry& Geometry, const FPointerEvent& Event) override { return PointerMove(Geometry, Event); }
	virtual FReply OnTouchEnded(const FGeometry& Geometry, const FPointerEvent& Event) override { return PointerUp(Event); }
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override { return PointerDown(Geometry, Event); }
	virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override { return PointerMove(Geometry, Event); }
	virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override { return PointerUp(Event); }
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& Event) override;

	/** Lets go of everything, for example when the tank is destroyed. */
	void ReleaseAll();

private:
	enum class EPart : uint8 { Stick, Gun, Fire, Ability, Aim, Bar };

	struct FFinger
	{
		EPart Part = EPart::Stick;
		FVector2f Start = FVector2f::ZeroVector;
		FVector2f Now = FVector2f::ZeroVector;
		double Since = 0.;
		bool bMoved = false; // too far for a tap
	};

	struct FLayout
	{
		FVector2f Stick, Fire, GunLeft, GunRight, Ability, Aim, Bar;
		float StickSide = 0.f; // the joystick owns the screen on this side of the line
		float AimSide = 0.f;   // and the aim stick the other one, but only the lower part
		float AimTop = 0.f;
		bool bStickOnLeft = true;
	};

	FLayout GetLayout(const FGeometry& Geometry) const;

	FReply PointerDown(const FGeometry& Geometry, const FPointerEvent& Event);
	FReply PointerMove(const FGeometry& Geometry, const FPointerEvent& Event);
	FReply PointerUp(const FPointerEvent& Event);

	/** Turns fingers into stick, gun and trigger values and hands them to the player. */
	void Apply(const FGeometry& Geometry);

	int32 PaintAbility(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, const FVector2f& Center) const;
	/** How big the player wants the aim stick, compared to the normal one. */
	float GetAimSize() const;

	/** The thumb's part of the aim stick and of the turn bar. Shows whether the gun is loaded, hot or empty. */
	int32 PaintKnob(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, const FVector2f& Center, bool bHeld, bool bFiring, float Opacity = 1.f) const;
	int32 PaintBar(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, const FVector2f& Resting) const;
	bool IsBlocked() const;
	int32 PaintAim(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, const FVector2f& Resting) const;
	int32 PaintFire(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, const FVector2f& Center) const;

	TWeakObjectPtr<AToonPlayerController> Player;
	TAttribute<bool> LeftHanded;
	TAttribute<bool> AimStick;
	TAttribute<bool> TurnBar;
	TAttribute<float> AimSize;
	TAttribute<float> HintAlpha;

	TMap<uint32, FFinger> Fingers;
	FVector2f Stick = FVector2f::ZeroVector; // -1 to 1
	float Gun = 0.f;
	bool bFire = false;
	bool bAbility = false;
	FVector2f Aim = FVector2f::ZeroVector; // -1 to 1
	bool bAimFire = false;
	float Bar = 0.f; // -1 to 1
	bool bBarFire = false;
};
