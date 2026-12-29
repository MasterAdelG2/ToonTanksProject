#include "UI/ToonWidgets.h"

#include "Core/ToonData.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	/** Height of the dark edge below a button. */
	constexpr float ButtonDepth = 9.f;
}

// ---------------------------------------------------------------------------------------------
// Button
// ---------------------------------------------------------------------------------------------

void SToonButton::Construct(const FArguments& InArgs)
{
	Color = InArgs._Color;
	Radius = InArgs._Radius;
	Press = InArgs._OnPress;

	const TSharedRef<SVerticalBox> Lines = SNew(SVerticalBox);
	if (InArgs._Text.IsSet())
	{
		Lines->AddSlot().AutoHeight().HAlign(InArgs._Hint.IsSet() ? HAlign_Left : HAlign_Center)
		[
			ToonUI::Label(InArgs._Text, InArgs._FontSize, FSlateColor(ToonStyle::Text), 2)
		];
	}
	if (InArgs._Hint.IsSet())
	{
		Lines->AddSlot().AutoHeight().Padding(0, -2, 0, 0)
		[
			ToonUI::Label(InArgs._Hint, FMath::Max(16.f, InArgs._FontSize * 0.5f), FSlateColor(FLinearColor(1, 1, 1, 0.88f)))
		];
	}

	const TSharedRef<SHorizontalBox> Content = SNew(SHorizontalBox);
	if (!InArgs._Icon.IsEmpty())
	{
		Content->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, InArgs._Text.IsSet() ? 18.f : 0.f, 0)
		[
			ToonUI::Icon(InArgs._Icon, InArgs._Height * 0.52f)
		];
	}
	if (InArgs._Picture)
	{
		const float PictureHeight = InArgs._Height - ButtonDepth - 14.f;
		Content->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).HeightOverride(PictureHeight).WidthOverride(PictureHeight * InArgs._Picture->ImageSize.X / FMath::Max(InArgs._Picture->ImageSize.Y, 1.f))
			[
				SNew(SImage).Image(InArgs._Picture)
			]
		];
	}
	Content->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 1.5f, 0, 0) // an outline makes a line taller below the letters only
	[
		Lines
	];

	SButton::Construct(SButton::FArguments()
		.ButtonStyle(FCoreStyle::Get(), "NoBorder")
		.ContentPadding(FMargin(0.f))
		.HAlign(InArgs._Hint.IsSet() ? HAlign_Left : HAlign_Center)
		.VAlign(VAlign_Center)
		.IsFocusable(false) // focus stays with the game, so the keyboard and the phone's back button keep working
		.OnPressed_Static(&ToonUI::Click)
		.OnClicked_Lambda([this]()
		{
			Press.ExecuteIfBound();
			return FReply::Handled();
		})
		[
			// Centres the label on the face, not on the dark edge below it. Slate moves centred content by the whole margin, so half is right.
			SNew(SBox).MinDesiredWidth(InArgs._MinWidth).HeightOverride(InArgs._Height)
			.Padding(FMargin(InArgs._SidePadding, 0.f, InArgs._SidePadding, ButtonDepth * 0.5f))
			.HAlign(InArgs._Hint.IsSet() ? HAlign_Left : HAlign_Center).VAlign(VAlign_Center)
			[
				Content
			]
		]);
}

int32 SToonButton::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& PaintStyle, bool bParentEnabled) const
{
	const bool bUsable = ShouldBeEnabled(bParentEnabled);
	const bool bDown = bUsable && IsPressed();

	FLinearColor Face = bUsable ? Color.Get() : ToonStyle::Quiet;
	if (bUsable && !bDown && IsHovered())
	{
		Face = FMath::Lerp(Face, FLinearColor::White, 0.12f);
	}

	const FVector2f Full(Geometry.GetLocalSize());
	const FVector2f FaceSize(Full.X, Full.Y - ButtonDepth);
	const float Sink = bDown ? ButtonDepth * 0.7f : 0.f;
	const FLinearColor Tint(1.f, 1.f, 1.f, PaintStyle.GetColorAndOpacityTint().A);

	ToonUI::DrawBox(Out, Layer, Geometry, ToonStyle::Box(ToonStyle::Darker(Face), Radius, 5.f), FVector2f(0.f, ButtonDepth), FaceSize, Tint);
	ToonUI::DrawBox(Out, Layer + 1, Geometry, ToonStyle::Box(Face, Radius, 5.f), FVector2f(0.f, Sink), FaceSize, Tint);

	// The label sinks together with the face.
	const FGeometry Inner = Geometry.MakeChild(Geometry.GetLocalSize(), FSlateLayoutTransform(FVector2f(0.f, Sink)));
	return SCompoundWidget::OnPaint(Args, Inner, Culling, Out, Layer + 2, PaintStyle, bParentEnabled);
}

// ---------------------------------------------------------------------------------------------
// Swatch
// ---------------------------------------------------------------------------------------------

void SToonSwatch::Construct(const FArguments& InArgs)
{
	Color = InArgs._Color;
	Chosen = InArgs._Chosen;
	Taken = InArgs._Taken;
	Picture = InArgs._Picture;
	Press = InArgs._OnPress;

	SButton::Construct(SButton::FArguments()
		.ButtonStyle(FCoreStyle::Get(), "NoBorder")
		.ContentPadding(FMargin(0.f))
		.IsFocusable(false)
		.OnPressed_Static(&ToonUI::Click)
		.OnClicked_Lambda([this]()
		{
			if (!Taken.Get())
			{
				Press.ExecuteIfBound();
			}
			return FReply::Handled();
		})
		[
			SNew(SBox).HeightOverride(InArgs._Height)
		]);
}

int32 SToonSwatch::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& PaintStyle, bool bParentEnabled) const
{
	const FVector2f Full(Geometry.GetLocalSize());
	const float Round = 24.f;
	const bool bChosen = Chosen.Get();
	const bool bTaken = Taken.Get();
	const FLinearColor Tint(1.f, 1.f, 1.f, PaintStyle.GetColorAndOpacityTint().A);

	ToonUI::DrawBox(Out, Layer, Geometry, ToonStyle::Box(bChosen ? FLinearColor::White : ToonStyle::Ink, Round), FVector2f::ZeroVector, Full, Tint);
	const float Frame = bChosen ? 9.f : 5.f;
	const FVector2f Inner = Full - FVector2f(Frame * 2.f);
	const FLinearColor Face = bTaken ? Color.Get() * 0.35f : Color.Get();
	ToonUI::DrawBox(Out, Layer + 1, Geometry, Picture ? Picture : ToonStyle::Box(FLinearColor::White, Round - 5.f), FVector2f(Frame), Inner, Face.CopyWithNewOpacity(Tint.A));
	if (bChosen)
	{
		// A frame alone would get lost around a light colour.
		ToonUI::DrawCentered(Out, Layer + 3, Geometry, UToonData::Get().IconBrush(TEXT("Check")), Full - FVector2f(30.f, 28.f), FVector2f(46.f), Tint);
	}
	if (bTaken)
	{
		for (const float Turn : { UE_PI * 0.25f, UE_PI * -0.25f })
		{
			ToonUI::DrawCentered(Out, Layer + 3, Geometry, ToonStyle::Box(FLinearColor::White, 3.f), Full * 0.5f, FVector2f(Full.Y * 0.62f, 9.f), FLinearColor(1.f, 1.f, 1.f, 0.85f * Tint.A), Turn);
		}
	}
	return Layer + 3;
}

// ---------------------------------------------------------------------------------------------
// Drag area
// ---------------------------------------------------------------------------------------------

void SToonDragArea::Construct(const FArguments& InArgs)
{
	Drag = InArgs._OnDrag;
	SetCanTick(true);
}

void SToonDragArea::Tick(const FGeometry& Geometry, const double CurrentTime, const float DeltaTime)
{
	if (Finger != INDEX_NONE)
	{
		Drag.ExecuteIfBound(0.f);
	}
}

FReply SToonDragArea::Down(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Finger != INDEX_NONE)
	{
		return FReply::Handled();
	}
	Finger = Event.GetPointerIndex();
	LastX = float(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()).X);
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SToonDragArea::Move(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Finger == INDEX_NONE || Finger != int32(Event.GetPointerIndex()))
	{
		return FReply::Unhandled();
	}
	const float X = float(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()).X);
	Drag.ExecuteIfBound(X - LastX);
	LastX = X;
	return FReply::Handled();
}

FReply SToonDragArea::Up(const FPointerEvent& Event)
{
	if (Finger != int32(Event.GetPointerIndex()))
	{
		return FReply::Unhandled();
	}
	Finger = INDEX_NONE;
	return FReply::Handled().ReleaseMouseCapture();
}

// ---------------------------------------------------------------------------------------------
// Bar
// ---------------------------------------------------------------------------------------------

void SToonBar::Construct(const FArguments& InArgs)
{
	Fraction = InArgs._Fraction;
	Color = InArgs._Color;
	Size = FVector2D(InArgs._Width, InArgs._Height);
	Shown = Trail = FMath::Clamp(Fraction.Get(), 0.f, 1.f);
	SetCanTick(true);
}

void SToonBar::Tick(const FGeometry& Geometry, const double CurrentTime, const float DeltaTime)
{
	const float Target = FMath::Clamp(Fraction.Get(), 0.f, 1.f);
	Shown = FMath::FInterpTo(Shown, Target, DeltaTime, 16.f);
	Trail = Trail > Shown ? FMath::FInterpConstantTo(Trail, Shown, DeltaTime, 0.45f) : Shown;
}

int32 SToonBar::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
	const FVector2f Full(Geometry.GetLocalSize());
	const float Inset = FMath::Max(4.f, Full.Y * 0.16f);
	const FVector2f Inner(Full.X - Inset * 2.f, Full.Y - Inset * 2.f);
	const float Round = Inner.Y * 0.5f;
	const FLinearColor Tint(1.f, 1.f, 1.f, Style.GetColorAndOpacityTint().A);

	ToonUI::DrawBox(Out, Layer, Geometry, ToonStyle::Box(ToonStyle::Ink, Full.Y * 0.5f), FVector2f::ZeroVector, Full, Tint);
	if (Trail > Shown + 0.004f)
	{
		ToonUI::DrawBox(Out, Layer + 1, Geometry, ToonStyle::Box(FLinearColor::White, Round), FVector2f(Inset, Inset), FVector2f(FMath::Max(Inner.X * Trail, Inner.Y), Inner.Y), Tint);
	}
	if (Shown > 0.004f)
	{
		const FVector2f Fill(FMath::Max(Inner.X * Shown, Inner.Y), Inner.Y);
		ToonUI::DrawBox(Out, Layer + 2, Geometry, ToonStyle::Box(FLinearColor::White, Round), FVector2f(Inset, Inset), Fill, Color.Get() * Tint);
		// A soft highlight along the top
		ToonUI::DrawBox(Out, Layer + 3, Geometry, ToonStyle::Box(FLinearColor::White, Round), FVector2f(Inset + 5.f, Inset + 2.f), FVector2f(FMath::Max(Fill.X - 10.f, 1.f), Inner.Y * 0.3f), FLinearColor(1, 1, 1, 0.3f * Tint.A));
	}
	return Layer + 3;
}

// ---------------------------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------------------------

namespace ToonUI
{
	TSharedRef<SWidget> Label(const TAttribute<FText>& Text, float Size, const TAttribute<FSlateColor>& Color, int32 Outline)
	{
		return SNew(STextBlock)
			.Text(Text)
			.Font(ToonStyle::Font(Size, Outline))
			.ColorAndOpacity(Color);
	}

	TSharedRef<SWidget> Icon(const FString& Name, float Size, const FLinearColor& Tint)
	{
		return SNew(SBox).WidthOverride(Size).HeightOverride(Size)
		[
			SNew(SImage).Image(UToonData::Get().IconBrush(Name)).ColorAndOpacity(Tint)
		];
	}

	TSharedRef<SWidget> Panel(const TSharedRef<SWidget>& Content, const FMargin& Padding, const FLinearColor& Fill, float Radius, float Outline)
	{
		return SNew(SBorder)
			.BorderImage(ToonStyle::Box(Fill, Radius, Outline))
			.Padding(Padding)
			[
				Content
			];
	}

	void DrawBox(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FSlateBrush* Brush, const FVector2f& Position, const FVector2f& Size, const FLinearColor& Tint)
	{
		FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Position)), Brush, ESlateDrawEffect::None, Brush->GetTint(FWidgetStyle()) * Tint);
	}

	void DrawCentered(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FSlateBrush* Brush, const FVector2f& Center, const FVector2f& Size, const FLinearColor& Tint, float Angle)
	{
		const FPaintGeometry Paint = Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Center - Size * 0.5f));
		const FLinearColor Color = Brush->GetTint(FWidgetStyle()) * Tint;
		if (Angle != 0.f)
		{
			FSlateDrawElement::MakeRotatedBox(Out, Layer, Paint, Brush, ESlateDrawEffect::None, Angle, TOptional<FVector2f>(), FSlateDrawElement::RelativeToElement, Color);
		}
		else
		{
			FSlateDrawElement::MakeBox(Out, Layer, Paint, Brush, ESlateDrawEffect::None, Color);
		}
	}

	void DrawTextCentered(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FString& Text, const FSlateFontInfo& Font, const FVector2f& Center, const FLinearColor& Tint)
	{
		const FVector2f Size(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font));
		FSlateDrawElement::MakeText(Out, Layer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Center - Size * 0.5f)), Text, Font, ESlateDrawEffect::None, Tint);
	}
}

void ToonUI::Click()
{
	const UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	USoundBase* Sound = UToonData::Get().Sound(TEXT("Click"));
	if (World && Sound)
	{
		// A sound of the interface, so it can also be heard while the game is paused.
		UGameplayStatics::PlaySound2D(World, Sound, 1.f, FMath::FRandRange(0.97f, 1.03f), 0.f, nullptr, nullptr, true);
	}
}
