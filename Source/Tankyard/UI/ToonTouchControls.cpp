#include "UI/ToonTouchControls.h"

#include "Core/ToonData.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/ToonPlayerController.h"
#include "Rendering/DrawElements.h"
#include "Tank/ToonAbility.h"
#include "Tank/ToonTank.h"
#include "UI/ToonWidgets.h"

namespace
{
	// About 9 mm is the smallest comfortable touch target. On a 6.5" phone that is 145 of these units.
	constexpr float StickRadius = 150.f;
	constexpr float KnobRadius = 68.f;
	constexpr float FireRadius = 116.f;
	constexpr float GunRadius = 92.f;
	constexpr float AbilityRadius = 86.f;
	constexpr float DriveFull = 0.8f; // share of the radius that is full speed
	constexpr float DeadZone = 0.2f;  // share of that way that does nothing

	/** Small movements of the thumb drive finely, the full way is still full speed. */
	constexpr float DriveCurve = 1.5f;

	// The aim stick. From the red edge on it fires, and it goes on until the thumb is clearly back inside.
	constexpr float NormalAimRadius = 215.f;
	constexpr float AimFireFrom = 0.8f; // share of the radius where the red edge begins. All the way to it is room to aim
	constexpr float AimFireUntil = 0.83f; // share of that way
	constexpr float AimDeadZone = 0.2f;
	constexpr float TapSlip = 34.f; // a tapping thumb rolls a little
	// The turn bar. Its dark part only turns, the red strip below it also fires. Up does nothing. Both work at the same time.
	constexpr float BarHalf = 235.f;
	constexpr float BarFull = 190.f; // as far as this is full speed
	constexpr float BarHeight = 112.f;
	constexpr float BarFireFrom = 78.f;
	constexpr float BarFireUntil = 0.6f; // share of that way
	constexpr float BarDeadZone = 0.12f;
	constexpr float BarUp = 60.f; // a thumb that slides sideways drifts upwards, and must not need long to get back down

	constexpr double TapSeconds = 0.25;
	constexpr double FlickSeconds = 0.4;

	/** A thumb cannot push further than to the edge of the glass, and never quite reaches it. */
	constexpr float EdgeMargin = 26.f;
	constexpr float ShortestPush = 55.f;

	/** How far a thumb pushes for everything a stick can do. Less than Full where the screen ends before that. */
	float GetReach(const FVector2f& From, const FVector2f& Offset, const FVector2f& Screen, float Full)
	{
		const FVector2f Direction = Offset.GetSafeNormal();
		float Room = Full + EdgeMargin;
		for (int32 Axis = 0; Axis < 2; ++Axis)
		{
			if (FMath::Abs(Direction[Axis]) > 0.05f)
			{
				Room = FMath::Min(Room, (Direction[Axis] > 0.f ? Screen[Axis] - From[Axis] : From[Axis]) / FMath::Abs(Direction[Axis]));
			}
		}
		return FMath::Clamp(Room - EdgeMargin, ShortestPush, Full);
	}

	/** How far a thumb slides off the middle of FIRE before the gun turns. */
	constexpr float FireSlide = 78.f;

	void DrawArc(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& Center, float Radius, float Fraction, float Thickness, const FLinearColor& Color)
	{
		const int32 Steps = FMath::Max(2, FMath::CeilToInt32(40.f * Fraction));
		TArray<FVector2f> Points;
		Points.Reserve(Steps + 1);
		for (int32 Index = 0; Index <= Steps; ++Index)
		{
			const float Angle = UE_TWO_PI * Fraction * Index / Steps - UE_HALF_PI;
			Points.Add(Center + FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
		}
		FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), MoveTemp(Points), ESlateDrawEffect::None, Color, true, Thickness);
	}
}

void SToonTouchControls::Construct(const FArguments& InArgs)
{
	Player = InArgs._Player;
	LeftHanded = InArgs._LeftHanded;
	AimStick = InArgs._AimStick;
	AimSize = InArgs._AimSize;
	TurnBar = InArgs._TurnBar;
	HintAlpha = InArgs._HintAlpha;
}

float SToonTouchControls::GetAimSize() const
{
	return FMath::Clamp(AimSize.Get(), 0.6f, 1.3f);
}

SToonTouchControls::FLayout SToonTouchControls::GetLayout(const FGeometry& Geometry) const
{
	const FVector2f Size(Geometry.GetLocalSize());

	// Keep clear of notches and rounded corners.
	FMargin Safe;
	FSlateApplication::Get().GetSafeZoneSize(Safe, Geometry.GetAbsoluteSize());
	const float Scale = FMath::Max(Geometry.Scale, 0.01f);
	const float Left = Safe.Left / Scale;
	const float Right = Size.X - Safe.Right / Scale;
	const float Bottom = Size.Y - Safe.Bottom / Scale;

	const bool bSwap = LeftHanded.Get();
	const auto Place = [&](float FromEdge, float FromBottom, bool bLeftSide)
	{
		return FVector2f(bLeftSide != bSwap ? Left + FromEdge : Right - FromEdge, Bottom - FromBottom);
	};

	FLayout Layout;
	Layout.bStickOnLeft = !bSwap;
	Layout.StickSide = Size.X * (bSwap ? 0.55f : 0.45f);
	Layout.Stick = Place(270.f, 260.f, true);
	Layout.Fire = Place(400.f, 226.f, false);
	// The stick grows around its place, and the ability button makes room or follows
	Layout.Ability = AimStick.Get() ? Place(440.f + NormalAimRadius * GetAimSize(), 186.f, false) : Place(216.f, 436.f, false);
	Layout.Aim = Place(306.f, FMath::Max(272.f, NormalAimRadius * GetAimSize() + 14.f), false);
	Layout.Bar = Place(FMath::Max(306.f, BarHalf * GetAimSize() + 34.f), 272.f, false);
	if (TurnBar.Get())
	{
		Layout.Ability = Place(FMath::Max(306.f, BarHalf * GetAimSize() + 34.f) + BarHalf * GetAimSize() + 114.f, 186.f, false);
	}
	Layout.AimSide = Size.X * (bSwap ? 0.45f : 0.55f);
	Layout.AimTop = Size.Y * 0.46f;
	const FVector2f Outer = Place(168.f, 196.f, false);
	const FVector2f Inner = Place(632.f, 196.f, false);
	Layout.GunLeft = bSwap ? Outer : Inner;
	Layout.GunRight = bSwap ? Inner : Outer;
	return Layout;
}

FReply SToonTouchControls::PointerDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	const FVector2f At(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()));
	const FLayout Layout = GetLayout(Geometry);

	FFinger Finger;
	Finger.Now = At;
	Finger.Since = FPlatformTime::Seconds();

	const bool bBar = TurnBar.Get();
	const bool bAimStick = AimStick.Get() || bBar;
	const float ToFire = bAimStick ? MAX_flt : FVector2f::Distance(At, Layout.Fire) - FireRadius;
	const float ToGun = bAimStick ? MAX_flt : FMath::Min(FVector2f::Distance(At, Layout.GunLeft), FVector2f::Distance(At, Layout.GunRight)) - GunRadius;
	const float ToAbility = FVector2f::Distance(At, Layout.Ability) - AbilityRadius;
	const bool bAimSide = bAimStick && (At.X > Layout.AimSide) == Layout.bStickOnLeft && At.Y > Layout.AimTop;
	const bool bStickSide = (At.X < Layout.StickSide) == Layout.bStickOnLeft;

	if (ToAbility < 26.f && ToAbility < FMath::Min(ToFire, ToGun))
	{
		// Works at the touch, not when the finger leaves: it is often about a split second.
		Finger.Part = EPart::Ability;
		Finger.Start = At;
		if (Player.IsValid())
		{
			Player->PressAbility();
		}
	}
	else if (FMath::Min(ToFire, ToGun) < 34.f)
	{
		Finger.Part = ToFire <= ToGun ? EPart::Fire : EPart::Gun;
		Finger.Start = At;
	}
	else if (bStickSide || bAimSide)
	{
		// One thumb for each stick. A second finger on the same side does nothing.
		Finger.Part = bStickSide ? EPart::Stick : bBar ? EPart::Bar : EPart::Aim;
		Finger.Start = At;
		for (const TPair<uint32, FFinger>& Other : Fingers)
		{
			if (Other.Value.Part == Finger.Part)
			{
				return FReply::Handled();
			}
		}
	}
	else
	{
		return FReply::Unhandled();
	}

	Fingers.Add(Event.GetPointerIndex(), Finger);
	Apply(Geometry);
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SToonTouchControls::PointerMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	FFinger* Finger = Fingers.Find(Event.GetPointerIndex());
	if (!Finger)
	{
		return FReply::Unhandled();
	}
	Finger->Now = FVector2f(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()));

	// The sticks follow a thumb that wanders off, so turning back always works at once.
	if (Finger->Part == EPart::Stick || Finger->Part == EPart::Aim)
	{
		const float Leash = Finger->Part == EPart::Stick ? StickRadius * 1.35f : NormalAimRadius * GetAimSize() * 1.15f;
		const FVector2f Offset = Finger->Now - Finger->Start;
		Finger->bMoved |= Offset.Size() > TapSlip;
		if (Offset.Size() > Leash)
		{
			Finger->Start = Finger->Now - Offset.GetSafeNormal() * Leash;
		}
	}
	else if (Finger->Part == EPart::Bar)
	{
		const FVector2f Offset = Finger->Now - Finger->Start;
		const FVector2f Leash = FVector2f(BarFull, BarFireFrom) * GetAimSize() * 1.2f;
		Finger->bMoved |= Offset.Size() > TapSlip;
		Finger->Start = Finger->Now - FVector2f(FMath::Clamp(Offset.X, -Leash.X, Leash.X), FMath::Clamp(Offset.Y, -BarUp * GetAimSize(), Leash.Y));
	}
	Apply(Geometry);
	return FReply::Handled();
}

FReply SToonTouchControls::PointerUp(const FPointerEvent& Event)
{
	FFinger Finger;
	if (!Fingers.RemoveAndCopyValue(Event.GetPointerIndex(), Finger))
	{
		return FReply::Unhandled();
	}
	const bool bWasFiring = bAimFire;
	const bool bWasBarFiring = bBarFire;
	const FVector2D Pointed(-Aim.Y, Aim.X);
	Apply(GetCachedGeometry());
	if (Finger.Part == EPart::Bar && Player.IsValid())
	{
		const double Held = FPlatformTime::Seconds() - Finger.Since;
		if ((!Finger.bMoved && Held < TapSeconds) || (bWasBarFiring && Held < FlickSeconds))
		{
			Player->QuickShotAhead(bWasBarFiring);
		}
	}
	if (Finger.Part == EPart::Aim && Player.IsValid())
	{
		const double Held = FPlatformTime::Seconds() - Finger.Since;
		if (!Finger.bMoved && Held < TapSeconds)
		{
			Player->QuickShot();
		}
		else if (bWasFiring && Held < FlickSeconds)
		{
			Player->QuickShot(Pointed);
		}
	}
	return FReply::Handled().ReleaseMouseCapture();
}

void SToonTouchControls::OnMouseCaptureLost(const FCaptureLostEvent& Event)
{
	if (Fingers.Remove(Event.PointerIndex) > 0)
	{
		Apply(GetCachedGeometry());
	}
}

void SToonTouchControls::ReleaseAll()
{
	if (!Fingers.IsEmpty() || bFire || bAbility || bAimFire || bBarFire || Bar != 0.f || Gun != 0.f || !Stick.IsNearlyZero() || !Aim.IsNearlyZero())
	{
		Fingers.Reset();
		Apply(GetCachedGeometry());
	}
}

void SToonTouchControls::Apply(const FGeometry& Geometry)
{
	const FLayout Layout = GetLayout(Geometry);
	const FVector2f Screen(Geometry.GetLocalSize());

	Stick = FVector2f::ZeroVector;
	Gun = 0.f;
	bFire = false;
	bAbility = false;
	const bool bWasFiring = bAimFire;
	const bool bWasBarFiring = bBarFire;
	Aim = FVector2f::ZeroVector;
	bAimFire = false;
	Bar = 0.f;
	bBarFire = false;

	for (const TPair<uint32, FFinger>& Entry : Fingers)
	{
		const FFinger& Finger = Entry.Value;
		switch (Finger.Part)
		{
		case EPart::Stick:
			{
				const FVector2f Offset = Finger.Now - Finger.Start;
				const float Push = Offset.Size() / GetReach(Finger.Start, Offset, Screen, StickRadius * DriveFull);
				if (Push > DeadZone)
				{
					Stick = Offset.GetSafeNormal() * FMath::Pow(FMath::Min(1.f, (Push - DeadZone) / (1.f - DeadZone)), DriveCurve);
				}
			}
			break;
		case EPart::Aim:
			{
				// 1 is where the red edge begins
				const FVector2f Offset = Finger.Now - Finger.Start;
				const float Push = Offset.Size() / GetReach(Finger.Start, Offset, Screen, NormalAimRadius * GetAimSize() * AimFireFrom);
				if (Push > AimDeadZone)
				{
					Aim = Offset.GetSafeNormal() * FMath::Min(1.f, Push);
					bAimFire = Push >= (bWasFiring ? AimFireUntil : 1.f);
				}
			}
			break;
		case EPart::Bar:
			{
				const FVector2f Offset = Finger.Now - Finger.Start;
				const float Side = FMath::Abs(Offset.X) / GetReach(Finger.Start, FVector2f(Offset.X, 0.f), Screen, BarFull * GetAimSize());
				const float Off = Offset.Y <= 0.f ? 0.f : Offset.Y / GetReach(Finger.Start, FVector2f(0.f, Offset.Y), Screen, BarFireFrom * GetAimSize());
				Bar = Side > BarDeadZone ? FMath::Sign(Offset.X) * FMath::Min(1.f, (Side - BarDeadZone) / (1.f - BarDeadZone)) : 0.f;
				bBarFire = Off >= (bWasBarFiring ? BarFireUntil : 1.f);
			}
			break;
		case EPart::Gun:
			// Sliding from one gun button to the other switches direction.
			Gun = FVector2f::DistSquared(Finger.Now, Layout.GunLeft) < FVector2f::DistSquared(Finger.Now, Layout.GunRight) ? -1.f : 1.f;
			break;
		case EPart::Fire:
			bFire = true;
			if (const float Slide = Finger.Now.X - Finger.Start.X; FMath::Abs(Slide) > FireSlide && Gun == 0.f)
			{
				Gun = FMath::Sign(Slide);
			}
			break;
		case EPart::Ability:
			bAbility = true;
			break;
		}
	}

	if (AToonPlayerController* Target = Player.Get())
	{
		// Right on the screen is +Y in the world, down is -X.
		Target->SetTouchDrive(FVector2D(-Stick.Y, Stick.X));
		Target->SetTouchGun(Gun);
		Target->SetTouchTrigger(bFire);
		Target->SetTouchAim(FVector2D(-Aim.Y, Aim.X), bAimFire);
		Target->SetTouchBar(Bar, bBarFire);
	}
}

int32 SToonTouchControls::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
	const FLayout Layout = GetLayout(Geometry);
	UToonData& Data = UToonData::Get();

	// Joystick
	FVector2f Base = Layout.Stick;
	FVector2f Knob = Layout.Stick;
	bool bDriving = false;
	for (const TPair<uint32, FFinger>& Entry : Fingers)
	{
		if (Entry.Value.Part == EPart::Stick)
		{
			bDriving = true;
			Base = Entry.Value.Start;
			const FVector2f Offset = Entry.Value.Now - Entry.Value.Start;
			Knob = Base + Offset.GetSafeNormal() * FMath::Min(Offset.Size(), StickRadius);
		}
	}
	const float StickAlpha = bDriving ? 1.f : 0.62f;
	const FSlateBrush* Ring = ToonStyle::Circle(FLinearColor(0.02f, 0.03f, 0.08f, 0.32f), 6.f, FLinearColor(1, 1, 1, 0.55f));
	const FSlateBrush* KnobBrush = ToonStyle::Circle(FLinearColor(1, 1, 1, 0.92f), 6.f, ToonStyle::Ink);
	ToonUI::DrawCentered(Out, Layer, Geometry, Ring, Base, FVector2f(StickRadius * 2.f), FLinearColor(1, 1, 1, StickAlpha));
	for (int32 Side = 0; Side < 4; ++Side)
	{
		const float Angle = UE_HALF_PI * Side;
		const FVector2f Direction(FMath::Cos(Angle), FMath::Sin(Angle));
		ToonUI::DrawCentered(Out, Layer + 1, Geometry, Data.IconBrush(TEXT("Chevron")), Base + Direction * (StickRadius - 30.f), FVector2f(34.f), FLinearColor(1, 1, 1, 0.75f * StickAlpha), Angle);
	}
	ToonUI::DrawCentered(Out, Layer + 2, Geometry, KnobBrush, Knob, FVector2f(KnobRadius * 2.f), FLinearColor(1, 1, 1, StickAlpha));

	// Gun buttons
	const auto DrawGun = [&](const FVector2f& Center, const TCHAR* IconName, bool bDown)
	{
		const FSlateBrush* Face = ToonStyle::Circle(ToonStyle::Calm, 6.f);
		const FSlateBrush* Edge = ToonStyle::Circle(ToonStyle::Darker(ToonStyle::Calm), 6.f);
		const float Sink = bDown ? 7.f : 0.f;
		const float Alpha = bDown ? 1.f : 0.86f;
		ToonUI::DrawCentered(Out, Layer, Geometry, Edge, Center + FVector2f(0, 10), FVector2f(GunRadius * 2.f), FLinearColor(1, 1, 1, Alpha));
		ToonUI::DrawCentered(Out, Layer + 1, Geometry, Face, Center + FVector2f(0, Sink), FVector2f(GunRadius * 2.f), FLinearColor(1, 1, 1, Alpha));
		ToonUI::DrawCentered(Out, Layer + 2, Geometry, Data.IconBrush(IconName), Center + FVector2f(0, Sink), FVector2f(GunRadius * 1.2f), FLinearColor(1, 1, 1, 1));
	};
	const bool bAimStick = AimStick.Get();
	const bool bBar = TurnBar.Get();
	if (bBar)
	{
		PaintBar(Geometry, Out, Layer, Layout.Bar);
	}
	else if (bAimStick)
	{
		PaintAim(Geometry, Out, Layer, Layout.Aim);
	}
	else
	{
		DrawGun(Layout.GunLeft, TEXT("GunLeft"), Gun < 0.f);
		DrawGun(Layout.GunRight, TEXT("GunRight"), Gun > 0.f);
		PaintFire(Geometry, Out, Layer, Layout.Fire);
	}
	PaintAbility(Geometry, Out, Layer, Layout.Ability);

	if (const float Alpha = HintAlpha.Get(); Alpha > 0.f)
	{
		const FSlateFontInfo Font = ToonStyle::Font(26, 4);
		const FLinearColor Tint = ToonStyle::Highlight.CopyWithNewOpacity(Alpha);
		const auto Hint = [&](const FText& Text, const FVector2f& Center, float Radius)
		{
			ToonUI::DrawTextCentered(Out, Layer + 4, Geometry, Text.ToString(), Font, Center - FVector2f(0.f, Radius + 34.f), Tint);
		};
		Hint(NSLOCTEXT("Toon", "HintDrive", "DRIVE"), Layout.Stick, StickRadius);
		if (bBar)
		{
			Hint(NSLOCTEXT("Toon", "HintBar", "TURN  -  PULL DOWN TO FIRE"), Layout.Bar, BarFireFrom * GetAimSize());
		}
		else if (bAimStick)
		{
			Hint(NSLOCTEXT("Toon", "HintAim", "AIM  -  PUSH FAR TO FIRE"), Layout.Aim, NormalAimRadius * GetAimSize());
		}
		else
		{
			Hint(NSLOCTEXT("Toon", "HintGun", "TURN GUN"), Layout.GunLeft, GunRadius);
			Hint(NSLOCTEXT("Toon", "HintGun", "TURN GUN"), Layout.GunRight, GunRadius);
			Hint(NSLOCTEXT("Toon", "HintFire", "FIRE"), Layout.Fire, FireRadius);
		}
	}
	return Layer + 7;
}

int32 SToonTouchControls::PaintAim(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, const FVector2f& Resting) const
{
	const float AimRadius = NormalAimRadius * GetAimSize();
	FVector2f Base = Resting;
	FVector2f Knob = Resting;
	bool bAiming = false;
	for (const TPair<uint32, FFinger>& Entry : Fingers)
	{
		if (Entry.Value.Part == EPart::Aim)
		{
			bAiming = true;
			Base = Entry.Value.Start;
			const FVector2f Offset = Entry.Value.Now - Entry.Value.Start;
			Knob = Base + Offset.GetSafeNormal() * FMath::Min(Offset.Size(), AimRadius);
		}
	}

	const bool bBlocked = IsBlocked();

	// The red edge fires, the dark middle only aims.
	const FLinearColor Edge = bBlocked ? ToonStyle::Quiet : ToonStyle::Danger;
	const float Width = AimRadius * (1.f - AimFireFrom);
	const float Strength = bAimFire ? 0.95f : bAiming ? 0.62f : 0.5f;
	ToonUI::DrawCentered(Out, Layer, Geometry, ToonStyle::Circle(FLinearColor(0.02f, 0.03f, 0.08f, 0.3f), Width, Edge.CopyWithNewOpacity(Strength)), Base, FVector2f(AimRadius * 2.f), FLinearColor::White);
	ToonUI::DrawCentered(Out, Layer + 1, Geometry, ToonStyle::Circle(FLinearColor::Transparent, 5.f, FLinearColor(1, 1, 1, 0.55f)), Base, FVector2f(AimRadius * 2.f), FLinearColor::White);

	return PaintKnob(Geometry, Out, Layer + 2, Knob, bAiming, bAimFire);
}

bool SToonTouchControls::IsBlocked() const
{
	const AToonTank* Tank = Player.IsValid() ? Player->GetOwnTank() : nullptr;
	return Tank && (Tank->GetAmmo() == 0 || Tank->IsOverheated());
}

int32 SToonTouchControls::PaintBar(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, const FVector2f& Resting) const
{
	const float Size = GetAimSize();
	FVector2f Base = Resting;
	FVector2f Knob = Resting;
	bool bHeld = false;
	for (const TPair<uint32, FFinger>& Entry : Fingers)
	{
		if (Entry.Value.Part == EPart::Bar)
		{
			bHeld = true;
			Base = Entry.Value.Start;
			const FVector2f Offset = Entry.Value.Now - Entry.Value.Start;
			Knob = Base + FVector2f(FMath::Clamp(Offset.X, -BarFull * Size, BarFull * Size), FMath::Clamp(Offset.Y, -20.f * Size, BarHeight * Size));
		}
	}
	// See-through, because the battle goes on behind it
	const FVector2f Inner = FVector2f(BarHalf - 6.f, BarFireFrom - 14.f) * Size;
	const FVector2f Corner = Base - FVector2f(BarHalf, BarFireFrom - 8.f) * Size;
	const FVector2f Whole = FVector2f(BarHalf * 2.f, BarFireFrom - 8.f + BarHeight) * Size;
	const FLinearColor Red = (IsBlocked() ? ToonStyle::Quiet : ToonStyle::Danger).CopyWithNewOpacity(bBarFire ? 0.6f : bHeld ? 0.36f : 0.26f);
	ToonUI::DrawBox(Out, Layer, Geometry, ToonStyle::Box(Red, 54.f, 4.f, FLinearColor(1, 1, 1, 0.3f)), Corner, Whole, FLinearColor::White);
	ToonUI::DrawBox(Out, Layer + 1, Geometry, ToonStyle::Box(FLinearColor(0.02f, 0.03f, 0.08f, 0.34f), 40.f), Base - Inner, Inner * 2.f, FLinearColor::White);
	for (const float Side : { -1.f, 1.f })
	{
		const bool bThisWay = Bar * Side > 0.f;
		ToonUI::DrawCentered(Out, Layer + 2, Geometry, UToonData::Get().IconBrush(TEXT("Chevron")), Base + FVector2f(Side * (BarHalf - 44.f) * Size, 0.f), FVector2f(52.f * Size), FLinearColor(1, 1, 1, bThisWay ? 0.9f : 0.45f), Side > 0.f ? 0.f : UE_PI);
	}
	return PaintKnob(Geometry, Out, Layer + 3, Knob, bHeld, bBarFire, bHeld ? 0.8f : 0.55f);
}

int32 SToonTouchControls::PaintKnob(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, const FVector2f& Center, bool bHeld, bool bFiring, float Opacity) const
{
	const float AimKnob = KnobRadius * GetAimSize();
	const AToonTank* Tank = Player.IsValid() ? Player->GetOwnTank() : nullptr;
	const float Loaded = Tank ? Tank->GetReloadFraction() : 1.f;
	const bool bSlow = Tank && Tank->GetFireInterval() > 0.3f;
	const bool bEmpty = Tank && Tank->GetAmmo() == 0;
	const bool bHot = Tank && Tank->IsOverheated();
	const bool bBlocked = bEmpty || bHot;

	const FLinearColor Face = bBlocked ? ToonStyle::Quiet : ToonStyle::Danger;
	ToonUI::DrawCentered(Out, Layer, Geometry, ToonStyle::Circle(FLinearColor::White, 6.f), Center, FVector2f(AimKnob * 2.f), Face.CopyWithNewOpacity(Opacity));
	ToonUI::DrawCentered(Out, Layer + 1, Geometry, UToonData::Get().IconBrush(bEmpty ? TEXT("Ammo") : bHeld && !bFiring ? TEXT("Range") : TEXT("Fire")), Center, FVector2f(AimKnob * 1.25f), FLinearColor(1, 1, 1, bBlocked ? 0.45f : 1.f));
	if (Tank && Tank->GetHeat() > 0.02f)
	{
		DrawArc(Out, Layer + 2, Geometry, Center, AimKnob - 9.f, Tank->GetHeat(), 11.f, FMath::Lerp(ToonStyle::Highlight, FLinearColor(1.f, 0.05f, 0.02f), Tank->GetHeat()));
	}
	else if (Loaded < 1.f && bSlow && !bEmpty)
	{
		DrawArc(Out, Layer + 2, Geometry, Center, AimKnob - 9.f, Loaded, 10.f, ToonStyle::Highlight);
	}
	if (bBlocked)
	{
		const FText Why = bEmpty ? NSLOCTEXT("Toon", "Empty", "EMPTY") : NSLOCTEXT("Toon", "TooHot", "TOO HOT");
		ToonUI::DrawTextCentered(Out, Layer + 3, Geometry, Why.ToString(), ToonStyle::Font(27, 5), Center, ToonStyle::Highlight);
	}
	return Layer + 4;
}

int32 SToonTouchControls::PaintFire(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, const FVector2f& Center) const
{
	const AToonTank* Tank = Player.IsValid() ? Player->GetOwnTank() : nullptr;
	const float Loaded = Tank ? Tank->GetReloadFraction() : 1.f;
	const bool bSlow = Tank && Tank->GetFireInterval() > 0.3f; // a ring that flickers four times a second helps nobody
	const bool bEmpty = Tank && Tank->GetAmmo() == 0;
	const bool bHot = Tank && Tank->IsOverheated();
	const FVector2f Middle = Center + FVector2f(0.f, bFire ? 8.f : 0.f);

	const FLinearColor Face = bEmpty || bHot ? ToonStyle::Quiet : Loaded < 1.f && bSlow ? FMath::Lerp(ToonStyle::Danger, ToonStyle::Quiet, 0.45f) : ToonStyle::Danger;
	ToonUI::DrawCentered(Out, Layer, Geometry, ToonStyle::Circle(ToonStyle::Darker(ToonStyle::Danger), 7.f), Center + FVector2f(0, 12), FVector2f(FireRadius * 2.f), FLinearColor::White);
	ToonUI::DrawCentered(Out, Layer + 1, Geometry, ToonStyle::Circle(FLinearColor::White, 7.f), Middle, FVector2f(FireRadius * 2.f), Face);
	ToonUI::DrawCentered(Out, Layer + 2, Geometry, UToonData::Get().IconBrush(bEmpty ? TEXT("Ammo") : TEXT("Fire")), Middle, FVector2f(FireRadius * 1.2f), FLinearColor(1, 1, 1, bEmpty || bHot ? 0.45f : 1.f));
	if (Tank && Tank->GetHeat() > 0.02f)
	{
		// The mini-gun's thermometer
		DrawArc(Out, Layer + 3, Geometry, Middle, FireRadius - 17.f, Tank->GetHeat(), 13.f, FMath::Lerp(ToonStyle::Highlight, FLinearColor(1.f, 0.05f, 0.02f), Tank->GetHeat()));
	}
	else if (Loaded < 1.f && bSlow && !bEmpty)
	{
		DrawArc(Out, Layer + 3, Geometry, Middle, FireRadius - 17.f, Loaded, 11.f, ToonStyle::Highlight);
	}
	if (bEmpty || bHot)
	{
		const FText Why = bEmpty ? NSLOCTEXT("Toon", "Empty", "EMPTY") : NSLOCTEXT("Toon", "TooHot", "TOO HOT");
		ToonUI::DrawTextCentered(Out, Layer + 4, Geometry, Why.ToString(), ToonStyle::Font(27, 5), Middle, ToonStyle::Highlight);
	}
	return Layer + 5;
}

int32 SToonTouchControls::PaintAbility(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, const FVector2f& Center) const
{
	const AToonTank* Tank = Player.IsValid() ? Player->GetOwnTank() : nullptr;
	if (!Tank)
	{
		return Layer;
	}
	const UToonAbility& Ability = Tank->GetAbility();
	const FToonAbilityInfo Info = UToonData::Describe(Ability.GetKind());
	const bool bOn = Ability.IsOn() || Player->IsTargeting();
	const float Ready = Ability.GetReadyFraction();
	const bool bReady = Ready >= 1.f && !bOn;
	const FVector2f Middle = Center + FVector2f(0.f, bAbility ? 7.f : 0.f);

	const FLinearColor Face = bOn ? ToonStyle::Highlight : bReady ? ToonStyle::Special : ToonStyle::Quiet;
	ToonUI::DrawCentered(Out, Layer, Geometry, ToonStyle::Circle(FLinearColor::White, 6.f), Center + FVector2f(0, 10), FVector2f(AbilityRadius * 2.f), ToonStyle::Darker(Face));
	ToonUI::DrawCentered(Out, Layer + 1, Geometry, ToonStyle::Circle(FLinearColor::White, 6.f), Middle, FVector2f(AbilityRadius * 2.f), Face);
	ToonUI::DrawCentered(Out, Layer + 2, Geometry, UToonData::Get().IconBrush(Info.Icon), Middle, FVector2f(AbilityRadius * 1.25f), FLinearColor(1, 1, 1, bOn || bReady ? 1.f : 0.4f));
	if (Ability.IsOn())
	{
		DrawArc(Out, Layer + 3, Geometry, Middle, AbilityRadius - 13.f, Ability.GetOnFraction(), 10.f, ToonStyle::Special);
	}
	else if (!bReady && !bOn)
	{
		DrawArc(Out, Layer + 3, Geometry, Middle, AbilityRadius - 13.f, Ready, 10.f, ToonStyle::Highlight);
		ToonUI::DrawTextCentered(Out, Layer + 4, Geometry, FString::FromInt(FMath::CeilToInt32(Ability.GetSecondsUntilReady())), ToonStyle::Font(38, 5), Middle, FLinearColor::White);
	}
	ToonUI::DrawTextCentered(Out, Layer + 4, Geometry, Info.Name.ToString().ToUpper(), ToonStyle::Font(22, 4), Center - FVector2f(0.f, AbilityRadius + 22.f), bReady || bOn ? ToonStyle::Highlight : ToonStyle::TextSoft);
	return Layer + 5;
}
