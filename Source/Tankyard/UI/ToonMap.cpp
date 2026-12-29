#include "UI/ToonMap.h"

#include "Arena/ToonArena.h"
#include "Core/ToonData.h"
#include "EngineUtils.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/ToonGameState.h"
#include "Game/ToonPlayerController.h"
#include "Rendering/SlateRenderer.h"
#include "Tank/ToonTank.h"
#include "UI/ToonWidgets.h"

namespace
{
	constexpr double ExplainSeconds = 5.;
}

void SToonMap::Construct(const FArguments& InArgs)
{
	Player = InArgs._Player;
	Height = InArgs._Height;
}

FVector2D SToonMap::GetHalfSize() const
{
	const AToonArena* Arena = Player.IsValid() ? AToonArena::Find(Player->GetWorld()) : nullptr;
	const FVector2D Half = Arena ? Arena->GetGrid().GetHalfSize() : FVector2D::ZeroVector;
	return Half.X > 0. ? Half : FVector2D(3000., 5000.);
}

FVector2D SToonMap::ComputeDesiredSize(float) const
{
	const FVector2D Half = GetHalfSize();
	return FVector2D(Height * Half.Y / Half.X, Height);
}

FVector SToonMap::ToWorld(const FVector2f& Size, const FVector2f& Place) const
{
	const FVector2D Half = GetHalfSize();
	const FVector2D Share(FMath::Clamp(Place.X / FMath::Max(Size.X, 1.f), 0.f, 1.f), FMath::Clamp(Place.Y / FMath::Max(Size.Y, 1.f), 0.f, 1.f));
	return FVector((1. - 2. * Share.Y) * Half.X, (2. * Share.X - 1.) * Half.Y, 0.);
}

FVector2f SToonMap::FromWorld(const FVector2f& Size, const FVector& Place) const
{
	const FVector2D Half = GetHalfSize();
	return FVector2f(float(Place.Y / Half.Y * 0.5 + 0.5) * Size.X, float(0.5 - Place.X / Half.X * 0.5) * Size.Y);
}

int32 SToonMap::PaintMap(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, bool bSayYou) const
{
	const UWorld* World = Player.IsValid() ? Player->GetWorld() : nullptr;
	const AToonGameState* State = World ? World->GetGameState<AToonGameState>() : nullptr;
	if (!State)
	{
		return Layer;
	}
	UToonData& Data = UToonData::Get();
	const FVector2f Size(Geometry.GetLocalSize());
	const float Scale = Size.Y / float(GetHalfSize().X * 2.); // units per centimetre
	const double Now = World->GetRealTimeSeconds();

	ToonUI::DrawBox(Out, Layer, Geometry, ToonStyle::Box(ToonStyle::Ink, 20.f), FVector2f(-10.f), Size + FVector2f(20.f), FLinearColor(1, 1, 1, 0.92f));
	ToonUI::DrawBox(Out, Layer + 1, Geometry, Data.ArenaPicture(State->GetArenaIndex()), FVector2f::ZeroVector, Size, FLinearColor::White);

	Out.PushClip(FSlateClippingZone(Geometry));

	// When the arena shrinks, everything outside the safe area turns red.
	const float Zone = State->GetZoneRadius() * Scale;
	if (Zone < Size.Size() * 0.5f)
	{
		constexpr float Outside = 1000.f; // a ring this wide covers the rest of any map
		ToonUI::DrawCentered(Out, Layer + 2, Geometry, ToonStyle::Circle(FLinearColor::Transparent, Outside, FLinearColor(0.9f, 0.02f, 0.02f, 0.52f)), Size * 0.5f, FVector2f((Zone + Outside) * 2.f), FLinearColor::White);
		ToonUI::DrawCentered(Out, Layer + 3, Geometry, ToonStyle::Circle(FLinearColor::Transparent, 4.f, ToonStyle::Danger), Size * 0.5f, FVector2f(Zone * 2.f), FLinearColor::White);
	}

	const auto DrawRing = [&](const FVector2f& Middle, float Across, const FLinearColor& Color, float Strength, int32 At)
	{
		// Every colour becomes a brush that is kept, so a ring fades in ten steps
		const float Opacity = FMath::RoundToFloat(FMath::Clamp(Strength, 0.f, 1.f) * 10.f) * 0.1f;
		if (Opacity > 0.f)
		{
			ToonUI::DrawCentered(Out, At, Geometry, ToonStyle::Circle(FLinearColor::Transparent, 5.f, Color.CopyWithNewOpacity(Opacity)), Middle, FVector2f(Across), FLinearColor::White);
		}
	};

	const AToonTank* Own = Player->GetOwnTank();
	const AToonTank* Me = Player->GetWatchedTank(); // the own one, or the one a knocked out player is watching
	const FVector2f Here = Me ? FromWorld(Size, Me->GetActorLocation()) : FVector2f::ZeroVector;
	if (Me && Me == Own && !Me->IsDead() && Me->GetBoostSeconds(EToonPickupType::Radar) > 0.f)
	{
		// The radar looks around: rings run out from the own tank
		for (const double Late : { 0., 0.5 })
		{
			const float Age = float(FMath::Frac(Now / 2.2 + Late));
			DrawRing(Here, Size.X * 1.6f * Age, UToonData::PickupColor(EToonPickupType::Radar), 1.f - Age, Layer + 4);
		}
	}

	const FSlateBrush* Pointer = Data.IconBrush(TEXT("Pointer"));
	const float Mark = 15.f + Size.Y * 0.045f;
	const auto DrawTank = [&](const AToonTank& Tank, const FLinearColor& Color, int32 At)
	{
		const FVector2f Place = FromWorld(Size, Tank.GetActorLocation());
		const float Angle = FMath::DegreesToRadians(Tank.GetGunYaw()) - UE_HALF_PI;
		ToonUI::DrawCentered(Out, At, Geometry, Pointer, Place, FVector2f(Mark * 1.42f), ToonStyle::Ink, Angle);
		if (&Tank == Me)
		{
			// Bigger, and with a white rim: somebody else can have a yellow tank
			ToonUI::DrawCentered(Out, At, Geometry, Pointer, Place, FVector2f(Mark * 1.95f), ToonStyle::Ink, Angle);
			ToonUI::DrawCentered(Out, At + 1, Geometry, Pointer, Place, FVector2f(Mark * 1.6f), FLinearColor::White, Angle);
		}
		ToonUI::DrawCentered(Out, At + 2, Geometry, Pointer, Place, FVector2f(Mark * (&Tank == Me ? 1.12f : 1.f)), Color, Angle);
	};
	for (TActorIterator<AToonTank> It(World); It; ++It)
	{
		// Who is watching somebody else has no radar anymore.
		if (Me && *It != Me && It->IsOnMapOf(*Me) && (Me == Own || It->IsFriend(*Me)))
		{
			DrawTank(**It, It->GetTeam() != EToonTeam::None ? UToonData::TeamColor(It->GetTeam()) : UToonData::PlayerColor(It->GetColorIndex()), Layer + 5);
		}
	}
	if (Me && !Me->IsDead())
	{
		const float Beat = float(FMath::Frac(Now / 1.3));
		DrawRing(Here, Mark * (1.6f + 2.2f * Beat), ToonStyle::Highlight, 1.f - Beat, Layer + 8);
		DrawTank(*Me, ToonStyle::Highlight, Layer + 9);
		if (bSayYou && Me == Own)
		{
			const float Side = Here.Y < 54.f ? 1.f : -1.f;
			const FVector2f Label(FMath::Clamp(Here.X, 34.f, Size.X - 34.f), Here.Y + Side * (Mark + 16.f));
			ToonUI::DrawTextCentered(Out, Layer + 12, Geometry, NSLOCTEXT("Toon", "You", "YOU").ToString(), ToonStyle::Font(22, 4), Label, ToonStyle::Highlight);
		}
	}

	Out.PopClip();
	return Layer + 13;
}

int32 SToonMap::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
	const double Now = FSlateApplication::Get().GetCurrentTime();
	if (PaintedAt < 0. || Now - PaintedAt > 0.5)
	{
		OpenedAt = Now;
	}
	PaintedAt = Now;

	const float Explain = FMath::Clamp(float(OpenedAt + ExplainSeconds - Now) * 2.f, 0.f, 1.f);
	Layer = PaintMap(Geometry, Out, Layer, Explain > 0.f);

	const AToonTank* Own = Player.IsValid() ? Player->GetOwnTank() : nullptr;
	if (Explain > 0.f && Own && !Own->IsDead() && Own->GetBoostSeconds(EToonPickupType::Radar) <= 0.f)
	{
		const FString Text = NSLOCTEXT("Toon", "MapHint", "A radar shows the others").ToString();
		const FSlateFontInfo Font = ToonStyle::Font(20);
		const FVector2f Size(Geometry.GetLocalSize());
		const float Wide = float(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font).X);
		const FVector2f Middle(Size.X * 0.5f, Size.Y - 30.f);
		const FVector2f Sign(Wide + 74.f, 42.f);
		ToonUI::DrawBox(Out, Layer, Geometry, ToonStyle::Box(ToonStyle::Ink, 16.f), Middle - Sign * 0.5f, Sign, FLinearColor(1, 1, 1, 0.88f * Explain));
		ToonUI::DrawCentered(Out, Layer + 1, Geometry, UToonData::Get().IconBrush(TEXT("Radar")), Middle + FVector2f(24.f - Sign.X * 0.5f, 0.f), FVector2f(34.f), FLinearColor(1, 1, 1, Explain));
		ToonUI::DrawTextCentered(Out, Layer + 1, Geometry, Text, Font, Middle + FVector2f(18.f, 0.f), FLinearColor(1, 1, 1, Explain));
		Layer += 2;
	}
	return Layer;
}
