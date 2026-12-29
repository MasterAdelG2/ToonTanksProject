#include "UI/ToonNameplates.h"

#include "Core/ToonData.h"
#include "Core/ToonSettings.h"
#include "EngineUtils.h"
#include "FX/ToonFx.h"
#include "Game/ToonGameState.h"
#include "Game/ToonPlayerController.h"
#include "Game/ToonPlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Tank/ToonTank.h"
#include "UI/ToonWidgets.h"

bool SToonNameplates::ToScreen(const FGeometry& Geometry, const FVector& World, FVector2f& OutPosition) const
{
	FVector2D Pixels;
	if (!UGameplayStatics::ProjectWorldToScreen(Player.Get(), World, Pixels, true))
	{
		return false;
	}
	OutPosition = FVector2f(Pixels) / FMath::Max(Geometry.Scale, 0.01f);
	return true;
}

int32 SToonNameplates::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
	const UWorld* World = Player.IsValid() ? Player->GetWorld() : nullptr;
	if (!World)
	{
		return Layer;
	}

	const FVector2f Size(Geometry.GetLocalSize());
	const AToonTank* Own = Player->GetOwnTank();
	const bool bRadar = Own && Own->CanAct() && Own->GetBoostSeconds(EToonPickupType::Radar) > 0.f;
	const FSlateFontInfo NameFont = ToonStyle::Font(20, 2);
	const AToonGameState* State = World->GetGameState<AToonGameState>();
	const bool bCountdown = State && State->GetPhase() == EToonPhase::Countdown;
	const bool bFirstPerson = Player->IsFirstPerson();
	const AToonTank* Watched = Player->GetWatchedTank();

	for (TActorIterator<AToonTank> It(World); It; ++It)
	{
		const AToonTank* Tank = *It;
		if (Tank->IsDead() || (bFirstPerson && Tank == Watched))
		{
			continue;
		}
		const bool bTeams = Tank->GetTeam() != EToonTeam::None;
		const FLinearColor PlateColor = bTeams ? UToonData::TeamColor(Tank->GetTeam()) : UToonData::PlayerColor(Tank->GetColorIndex());
		const FVector Ground = Tank->GetGroundPoint();

		FVector2f Center;
		const bool bAhead = ToScreen(Geometry, Ground + FVector(0, 0, 60), Center);
		if (!bAhead && !bFirstPerson)
		{
			continue;
		}

		// Outside the picture. Only a radar shows where, with an arrow at the edge that is bigger when the tank is closer.
		const float Edge = 46.f;
		if (!bAhead || Center.X < -20.f || Center.Y < -20.f || Center.X > Size.X + 20.f || Center.Y > Size.Y + 20.f)
		{
			if (bRadar && Tank != Own && !Tank->IsFriend(*Own))
			{
				const FVector2f Middle = Size * 0.5f;
				// Seen from the turret, up is ahead and down is behind.
				const float Around = FMath::DegreesToRadians(float((Tank->GetActorLocation() - Own->GetActorLocation()).Rotation().Yaw) - Own->GetGunYaw());
				const FVector2f Direction = bFirstPerson ? FVector2f(FMath::Sin(Around), -FMath::Cos(Around)) : (Center - Middle).GetSafeNormal();
				const float Reach = FMath::Min(
					(Middle.X - Edge) / FMath::Max(FMath::Abs(Direction.X), 0.001f),
					(Middle.Y - Edge) / FMath::Max(FMath::Abs(Direction.Y), 0.001f));
				const float Distance = FVector::Dist2D(Tank->GetActorLocation(), Own->GetActorLocation());
				const float Scale = FMath::GetMappedRangeValueClamped(FVector2f(1600.f, 7500.f), FVector2f(1.f, 0.55f), Distance);
				const float Angle = FMath::Atan2(Direction.Y, Direction.X);
				const FSlateBrush* Pointer = UToonData::Get().IconBrush(TEXT("Pointer"));
				ToonUI::DrawCentered(Out, Layer, Geometry, Pointer, Middle + Direction * Reach, FVector2f(74.f * Scale), ToonStyle::Ink, Angle);
				ToonUI::DrawCentered(Out, Layer + 1, Geometry, Pointer, Middle + Direction * Reach, FVector2f(56.f * Scale), PlateColor, Angle);
			}
			continue;
		}

		// Nothing gives away a tank in smoke or in disguise.
		if (Tank->IsHiddenFrom(Own))
		{
			continue;
		}
		if (bFirstPerson && Watched)
		{
			// From above everybody sees everything. From the turret, walls are in the way.
			FCollisionQueryParams Query(SCENE_QUERY_STAT(ToonPlates), false, Watched);
			Query.AddIgnoredActor(Tank);
			const FVector From(Watched->GetActorLocation().X, Watched->GetActorLocation().Y, ToonRules::PlaneZ);
			const FVector To(Tank->GetActorLocation().X, Tank->GetActorLocation().Y, ToonRules::PlaneZ);
			if (World->LineTraceTestByChannel(From, To, ECC_ToonShell, Query))
			{
				continue;
			}
		}

		if (Tank == Player->GetAimTarget())
		{
			// The aim help holds on to this one
			FVector2f Rim;
			const FVector Aside = bFirstPerson && Watched ? FRotator(0.f, Watched->GetGunYaw() + 90.f, 0.f).Vector() : FVector(0., 1., 0.);
			if (ToScreen(Geometry, Ground + FVector(0, 0, 60) + Aside * (Tank->GetSpec().Radius + 42.f), Rim))
			{
				const float Across = FMath::Clamp(FVector2f::Distance(Rim, Center) * 2.f, 60.f, 520.f);
				ToonUI::DrawCentered(Out, Layer, Geometry, ToonStyle::Circle(FLinearColor::Transparent, 9.f, ToonStyle::Ink.CopyWithNewOpacity(0.6f)), Center, FVector2f(Across + 6.f), FLinearColor::White);
				ToonUI::DrawCentered(Out, Layer + 1, Geometry, ToonStyle::Circle(FLinearColor::Transparent, 4.f, FLinearColor::White), Center, FVector2f(Across), FLinearColor::White);
			}
		}

		FVector2f Above;
		if (!ToScreen(Geometry, Ground + (bFirstPerson ? FVector(0, 0, 215) : FVector(Tank->GetSpec().Radius + 75.f, 0, 100)), Above))
		{
			continue;
		}

		const bool bMine = Tank == Own;
		if (const AToonPlayerState* Owner = Tank->GetPlayerState<AToonPlayerState>(); Owner && !bMine)
		{
			ToonUI::DrawTextCentered(Out, Layer + 4, Geometry, Owner->IsAway() ? Owner->GetPlayerName() + TEXT(" (away)") : Owner->GetPlayerName(), NameFont, Above - FVector2f(0, 26), bTeams ? PlateColor : FLinearColor::White);
		}
		if (Tank->IsStunned())
		{
			ToonUI::DrawCentered(Out, Layer + 5, Geometry, UToonData::Get().IconBrush(TEXT("Emp")), Above - FVector2f(0, 66), FVector2f(44.f), FLinearColor::White);
		}
		else if (Own && !Own->IsDead() && Tank->CanCrush(*Own))
		{
			// This one could roll over me.
			ToonUI::DrawCentered(Out, Layer + 5, Geometry, UToonData::Get().IconBrush(TEXT("Crush")), Above - FVector2f(0, 66), FVector2f(48.f), FLinearColor::White);
		}
		if (bMine && bCountdown)
		{
			// Before anything else, everyone has to find their own tank. The marker sits below it near the top edge.
			const float Side = Center.Y < Size.Y * 0.5f ? 1.f : -1.f;
			const float Reach = Center.Y - Above.Y;
			const float Bounce = 16.f * FMath::Abs(FMath::Sin(float(World->GetTimeSeconds()) * 5.f));
			const FVector2f Hover = Center + FVector2f(0.f, Side * (Reach + 48.f + Bounce));
			const FSlateBrush* Pointer = UToonData::Get().IconBrush(TEXT("Pointer"));
			ToonUI::DrawCentered(Out, Layer, Geometry, Pointer, Hover, FVector2f(74.f), ToonStyle::Ink, -Side * UE_HALF_PI);
			ToonUI::DrawCentered(Out, Layer + 1, Geometry, Pointer, Hover, FVector2f(56.f), ToonStyle::Highlight, -Side * UE_HALF_PI);
			ToonUI::DrawTextCentered(Out, Layer + 4, Geometry, NSLOCTEXT("Toon", "You", "YOU").ToString(), ToonStyle::Font(30, 4), Hover + FVector2f(0.f, Side * 50.f), ToonStyle::Highlight);
		}

		// Longer bar for a tougher tank, so the bars can be compared.
		const FVector2f Bar(FMath::Clamp(Tank->GetSpec().MaxHealth * 0.38f, 60.f, 150.f), 15.f);
		const FVector2f Corner = Above - Bar * 0.5f;
		const float Health = Tank->GetHealthFraction();
		const FLinearColor HealthColor = bMine ? (Health > 0.35f ? ToonStyle::Go : ToonStyle::Danger) : PlateColor;
		ToonUI::DrawBox(Out, Layer, Geometry, ToonStyle::Box(ToonStyle::Ink, 9.f), Corner - FVector2f(4, 4), Bar + FVector2f(8, 8), FLinearColor(1, 1, 1, 0.9f));
		if (Health > 0.f)
		{
			ToonUI::DrawBox(Out, Layer + 1, Geometry, ToonStyle::Box(FLinearColor::White, 6.f), Corner, FVector2f(FMath::Max(Bar.X * Health, 8.f), Bar.Y), HealthColor);
		}
		if (Tank->GetShield() > 0.f)
		{
			const float Share = FMath::Clamp(Tank->GetShield() / UToonSettings::Get().ShieldAmount, 0.f, 1.f);
			ToonUI::DrawBox(Out, Layer + 2, Geometry, ToonStyle::Box(FLinearColor::White, 4.f), Corner, FVector2f(FMath::Max(Bar.X * Share, 6.f), Bar.Y * 0.5f), UToonData::PickupColor(EToonPickupType::Shield));
		}
	}

	if (bFirstPerson && Watched)
	{
		FVector2f Cross;
		const FVector Ahead = Watched->GetActorLocation() + FRotator(0.f, Watched->GetGunYaw(), 0.f).Vector() * 1500.;
		if (ToScreen(Geometry, FVector(Ahead.X, Ahead.Y, Watched->GetGroundPoint().Z + ToonRules::PlaneZ), Cross))
		{
			ToonUI::DrawCentered(Out, Layer + 5, Geometry, UToonData::Get().IconBrush(TEXT("Range")), Cross, FVector2f(58.f), FLinearColor(1, 1, 1, 0.85f));
		}
	}

	if (const UToonFx* Fx = World->GetSubsystem<UToonFx>())
	{
		for (const FToonPop& Pop : Fx->GetPops())
		{
			const float T = Pop.Age / FToonPop::Life;
			FVector2f Position;
			if (ToScreen(Geometry, Pop.Location, Position))
			{
				const float Rise = 95.f * FMath::InterpEaseOut(0.f, 1.f, T, 2.5f);
				const float PointSize = FMath::Lerp(34.f, 25.f, FMath::Min(1.f, T * 3.f));
				ToonUI::DrawTextCentered(Out, Layer + 6, Geometry, Pop.Text.ToString(), ToonStyle::Font(FMath::RoundToFloat(PointSize), 3), Position - FVector2f(0, 40.f + Rise),
					Pop.Color.CopyWithNewOpacity(FMath::Clamp((1.f - T) * 3.f, 0.f, 1.f)));
			}
		}
	}
	return Layer + 7;
}
