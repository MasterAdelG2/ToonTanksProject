// Aiming: the maths, the aim help, the aim stick, and how well a person with a shaky thumb hits with all of it.

#include "Core/ToonSaveGame.h"
#include "Game/ToonBrain.h"
#include "Game/ToonPlayerController.h"
#include "Tank/ToonAbility.h"
#include "Tank/ToonAim.h"
#include "Tank/ToonShell.h"
#include "Tests/ToonTestMatch.h"
#include "UI/ToonTouchControls.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags AimFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	void Tick(FToonTestMatch& Match, float DeltaTime)
	{
		++GFrameCounter;
		Match.World->Tick(LEVELTICK_All, DeltaTime);
	}

	/** A thumb on the aim stick, for a while. */
	void Hold(FToonTestMatch& Match, AToonPlayerController& Player, const FVector2D& Aim, bool bFire, float Seconds)
	{
		Player.SetTouchAim(Aim, bFire);
		for (float Time = 0.f; Time < Seconds; Time += 1.f / 60.f)
		{
			Tick(Match, 1.f / 60.f);
		}
	}

	/** An open field: nothing in the arena is in the way any more. */
	void ClearField(const FToonTestMatch& Match)
	{
		TInlineComponentArray<UPrimitiveComponent*> Shapes(Match.Arena);
		for (UPrimitiveComponent* Shape : Shapes)
		{
			Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}

	/** Everybody else goes to the far corner, so nobody is in the way or gets locked by accident. Not outside, or they would not live long. */
	void KeepOnly(FToonTestMatch& Match, std::initializer_list<AToonTank*> Keep)
	{
		int32 Slot = 0;
		for (AToonTank* Tank : Match.Tanks())
		{
			if (!TArray<AToonTank*>(Keep).Contains(Tank))
			{
				const FVector2D Half = Match.Arena->GetGrid().GetHalfSize();
				FToonTestMatch::Place(Tank, FVector(500. - Half.X, Half.Y - 500. - 300. * Slot++, 0.), 0.f);
			}
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonAimMaths, "Tankyard.Aim.TheMathsIsRight", AimFlags)
bool FToonAimMaths::RunTest(const FString&)
{
	TestEqual(TEXT("a step"), ToonAim::TurnTowards(10.f, 60.f, 5.f), 15.f, 0.01f);
	TestEqual(TEXT("stops exactly there"), ToonAim::TurnTowards(58.f, 60.f, 5.f), 60.f, 0.001f);
	TestEqual(TEXT("the short way round"), ToonAim::TurnTowards(175.f, -170.f, 10.f), -175.f, 0.01f);

	TestEqual(TEXT("something that stands still"), ToonAim::LeadYaw(FVector::ZeroVector, FVector(0., 1000., 0.), FVector::ZeroVector, 2000.f), 90.f, 0.01f);

	// Fly the shell and see whether both are at the same place at the same time.
	for (const FVector& Velocity : { FVector(500., 0., 0.), FVector(-300., 400., 0.), FVector(200., -600., 0.) })
	{
		const FVector Target(300., 1400., 0.);
		const float Yaw = ToonAim::LeadYaw(FVector::ZeroVector, Target, Velocity, 2300.f, 106.f);
		double Closest = MAX_dbl;
		for (double Time = 0.; Time < 2.; Time += 0.001)
		{
			Closest = FMath::Min(Closest, FVector::Dist2D(FRotator(0.f, Yaw, 0.f).Vector() * (106. + 2300. * Time), Target + Velocity * Time));
		}
		TestTrue(FString::Printf(TEXT("a shell meets a moving tank, %.0f cm apart"), Closest), Closest < 12.);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonAimStick, "Tankyard.Aim.TheStickPointsAndFiresOnTarget", AimFlags)
bool FToonAimStick::RunTest(const FString&)
{
	FToonTestMatch Match(3);
	Match.Give({ TEXT("Goliath"), TEXT("Ranger"), TEXT("Ranger") });
	if (!TestTrue(TEXT("fight"), Match.Fight()))
	{
		return false;
	}
	Match.Freeze();
	Match.Game->EditProfile().bAimButtons = false;
	Match.Game->EditProfile().bAimHelp = false;
	Match.Game->EditProfile().AimSensitivity = 1.f;
	AToonTank* Mine = Match.Tanks()[0];
	KeepOnly(Match, { Mine });
	AToonPlayerController* Player = Match.SpawnPlayer();
	Player->Possess(Mine);
	Mine->GetController()->SetControlRotation(FRotator(0.f, 0.f, 0.f));
	const FVector2D Right(0., 1.);

	// Goliath turns 70 degrees a second
	const int32 Full = Mine->GetAmmo();
	Hold(Match, *Player, Right, true, 0.5f);
	TestTrue(FString::Printf(TEXT("turns at its own speed, %.0f degrees"), Mine->GetGunYaw()), Mine->GetGunYaw() > 30.f && Mine->GetGunYaw() < Mine->GetSpec().GunTurnRate * 0.55f);
	TestEqual(TEXT("and wastes no shell on the way"), Mine->GetAmmo(), Full);
	Hold(Match, *Player, Right, true, 1.1f);
	TestEqual(TEXT("stops exactly there"), Mine->GetGunYaw(), 90.f, 0.1f);
	TestEqual(TEXT("and fires"), Mine->GetAmmo(), Full - 1);

	Hold(Match, *Player, FVector2D::ZeroVector, false, 0.3f);
	TestEqual(TEXT("letting go leaves the gun alone"), Mine->GetGunYaw(), 90.f, 0.1f);
	Match.Run(2.f);
	Hold(Match, *Player, Right, false, 0.5f);
	TestEqual(TEXT("a small push only aims"), Mine->GetAmmo(), Full - 1);

	Hold(Match, *Player, FVector2D::ZeroVector, false, 0.1f);
	Player->QuickShot();
	Hold(Match, *Player, FVector2D::ZeroVector, false, 2.5f);
	TestEqual(TEXT("a tap with nobody around fires once, straight on"), Mine->GetAmmo(), Full - 2);
	TestEqual(TEXT("without turning"), Mine->GetGunYaw(), 90.f, 0.1f);

	// A flick is over long before the gun has turned
	const FVector2D Up(1., 0.);
	Hold(Match, *Player, Up, true, 0.1f);
	Player->SetTouchAim(FVector2D::ZeroVector, false);
	Player->QuickShot(Up);
	Hold(Match, *Player, FVector2D::ZeroVector, false, 3.5f);
	TestEqual(TEXT("a flick turns the gun there"), Mine->GetGunYaw(), 0.f, 0.1f);
	TestEqual(TEXT("and fires once"), Mine->GetAmmo(), Full - 3);
	Match.Run(1.f);
	Hold(Match, *Player, Up, true, 0.1f);
	Player->SetTouchAim(FVector2D::ZeroVector, false);
	Player->QuickShot(Up);
	Hold(Match, *Player, FVector2D::ZeroVector, false, 3.5f);
	TestEqual(TEXT("not twice when the gun was there already"), Mine->GetAmmo(), Full - 4);

	Player->QuickShot(Right);
	Hold(Match, *Player, FVector2D::ZeroVector, false, 0.2f);
	Hold(Match, *Player, Up, false, 1.f);
	Hold(Match, *Player, FVector2D::ZeroVector, false, 2.f);
	TestEqual(TEXT("aiming again calls it off"), Mine->GetAmmo(), Full - 4);

	// Out of the turret, sideways says how fast
	Player->ToggleFirstPerson();
	TestTrue(TEXT("turret view"), Player->IsFirstPerson());
	Hold(Match, *Player, FVector2D(0., 0.5), false, 0.5f);
	const float Slowly = Mine->GetGunYaw();
	TestEqual(TEXT("still fighting"), Match.State->GetPhase(), EToonPhase::Fighting);
	Hold(Match, *Player, FVector2D(0., 1.), true, 0.5f);
	const float Fast = Mine->GetGunYaw() - Slowly;
	TestTrue(FString::Printf(TEXT("a small push turns slowly, %.0f and %.0f degrees"), Slowly, Fast), Slowly > 3.f && Fast > Slowly * 2.f);
	TestEqual(TEXT("and the edge fires at once"), Mine->GetAmmo(), Full - 5);
	Player->ToggleFirstPerson();

	Match.Game->EditProfile().bAimButtons = true;
	Mine->GetController()->SetControlRotation(FRotator(0.f, 90.f, 0.f));
	Hold(Match, *Player, FVector2D::ZeroVector, false, 0.1f);
	Player->SetTouchGun(-1.f);
	Hold(Match, *Player, FVector2D::ZeroVector, false, 0.5f);
	TestTrue(TEXT("the gun buttons still work"), Mine->GetGunYaw() < 75.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonAimGently, "Tankyard.Aim.FastTurretsCanBeAimedCalmly", AimFlags)
bool FToonAimGently::RunTest(const FString&)
{
	FToonTestMatch Match(3);
	Match.Give({ TEXT("Dash"), TEXT("Ranger"), TEXT("Goliath") });
	if (!TestTrue(TEXT("fight"), Match.Fight()))
	{
		return false;
	}
	Match.Freeze();
	AToonTank* Mine = Match.Tanks()[0];
	AToonTank* Enemy = Match.Tanks()[1];
	KeepOnly(Match, { Mine });
	AToonPlayerController* Player = Match.SpawnPlayer();
	Player->Possess(Mine);
	Match.Game->EditProfile().AimSensitivity = 1.f;
	const auto Turned = [&](const FVector2D& Aim, float Seconds)
	{
		Player->SetTouchAim(FVector2D::ZeroVector, false);
		Mine->GetController()->SetControlRotation(FRotator(0.f, 0.f, 0.f));
		Match.Run(0.1f);
		Hold(Match, *Player, Aim, false, Seconds);
		return FMath::Abs(Mine->GetGunYaw()) / Seconds;
	};

	const FVector2D Right(0., 1.);
	const float Light = Turned(Right * 0.4, 0.3f);
	const float Full = Turned(Right, 0.3f);
	TestTrue(FString::Printf(TEXT("from above: light push %.0f, full push %.0f degrees a second"), Light, Full), Light < 110.f && Full > 230.f);
	Match.Game->EditProfile().AimSensitivity = 0.5f;
	const float Half = Turned(Right, 0.3f);
	TestTrue(FString::Printf(TEXT("half the sensitivity: %.0f"), Half), Half < Full * 0.6f);

	Match.Game->EditProfile().AimSensitivity = 1.f;
	Player->ToggleFirstPerson();
	const float Along = Turned(Right, 0.8f);
	TestTrue(FString::Printf(TEXT("along the gun: %.0f degrees a second instead of %.0f"), Along, Mine->GetSpec().GunTurnRate), Along > 70.f && Along <= 121.f);
	const FVector Left = Match.FindStrip(10);
	FToonTestMatch::Place(Mine, Left, 0.f);
	FToonTestMatch::Place(Enemy, Left + FVector(0., 900., 0.), 0.f);
	Mine->GetController()->SetControlRotation(FRotator(0.f, 85.f, 0.f));
	Match.Run(0.1f);
	const float From = Mine->GetGunYaw();
	Hold(Match, *Player, Right, false, 0.15f);
	const float Near = FMath::Abs(Mine->GetGunYaw() - From) / 0.15f;
	TestTrue(FString::Printf(TEXT("near an enemy it is calmer still: %.0f"), Near), Near > 5.f && Near < Along * 0.6f);
	Player->ToggleFirstPerson();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonTurnBar, "Tankyard.Aim.TheTurnBarTurnsAndFiresApart", AimFlags)
bool FToonTurnBar::RunTest(const FString&)
{
	FToonTestMatch Match(3);
	Match.Give({ TEXT("Dash"), TEXT("Ranger"), TEXT("Goliath") });
	if (!TestTrue(TEXT("fight"), Match.Fight()))
	{
		return false;
	}
	Match.Freeze();
	AToonTank* Mine = Match.Tanks()[0];
	KeepOnly(Match, { Mine });
	AToonPlayerController* Player = Match.SpawnPlayer();
	Player->Possess(Mine);
	Match.Game->EditProfile().bTurnBar = true;
	TestFalse(TEXT("not in the view from above"), Player->UsesTurnBar());
	Player->ToggleFirstPerson();
	TestTrue(TEXT("but along the gun"), Player->UsesTurnBar());

	const TSharedRef<SToonTouchControls> Controls = SNew(SToonTouchControls).Player(Player).AimStick(true).TurnBar_Lambda([Player] { return Player->UsesTurnBar(); });
	const FVector2f Screen(2340.f, 1080.f);
	const FGeometry Geometry = FGeometry::MakeRoot(Screen, FSlateLayoutTransform());
	const auto Touch = [](const FVector2f& At) { return FPointerEvent(0u, 1u, At, At, 1.f, true); };
	const FVector2f Thumb(Screen.X - 400.f, 780.f);
	const auto Slide = [&](const FVector2f& Way, float Seconds)
	{
		Mine->GetController()->SetControlRotation(FRotator(0.f, 0.f, 0.f));
		Match.Run(1.f); // loaded for sure
		Controls->OnTouchStarted(Geometry, Touch(Thumb));
		Controls->OnTouchMoved(Geometry, Touch(Thumb + Way));
		Match.Run(Seconds);
	};
	const auto Lift = [&](const FVector2f& Way) { Controls->OnTouchEnded(Geometry, Touch(Thumb + Way)); };

	int32 Ammo = Mine->GetAmmo();
	Slide(FVector2f(190.f, 20.f), 0.5f);
	TestTrue(FString::Printf(TEXT("right turns right, %.0f degrees"), Mine->GetGunYaw()), Mine->GetGunYaw() > 15.f && Mine->GetGunYaw() < 61.f);
	TestEqual(TEXT("without firing"), Mine->GetAmmo(), Ammo);
	const float Far = Mine->GetGunYaw();
	Lift(FVector2f(190.f, 20.f));
	Slide(FVector2f(-80.f, 0.f), 0.5f);
	TestTrue(TEXT("a little to the left turns slowly to the left"), Mine->GetGunYaw() < -1.f && Mine->GetGunYaw() > -Far * 0.5f);
	Lift(FVector2f(-80.f, 0.f));
	for (const float Down : { -160.f, 95.f })
	{
		Ammo = Mine->GetAmmo();
		Slide(FVector2f(8.f, Down), 0.6f);
		TestEqual(TEXT("down fires, up does not"), Mine->GetAmmo() < Ammo, Down > 0.f);
		TestEqual(TEXT("without turning"), Mine->GetGunYaw(), 0.f, 0.01f);
		Lift(FVector2f(8.f, Down));
	}
	Ammo = Mine->GetAmmo();
	Slide(FVector2f(190.f, 95.f), 0.6f);
	TestTrue(TEXT("both at once"), Mine->GetAmmo() < Ammo && Mine->GetGunYaw() > 15.f);
	Controls->ReleaseAll();
	TestTrue(TEXT("nothing sticks"), Player->GetTouchBar() == 0.f && !Player->GetTouchBarFire());

	Match.Run(1.f);
	Ammo = Mine->GetAmmo();
	Controls->OnTouchStarted(Geometry, Touch(Thumb));
	Lift(FVector2f::ZeroVector);
	Match.Run(1.5f);
	TestEqual(TEXT("a tap fires one shot"), Mine->GetAmmo(), Ammo - 1);
	Controls->OnTouchStarted(Geometry, Touch(Thumb));
	Controls->OnTouchMoved(Geometry, Touch(Thumb + FVector2f(0.f, 95.f)));
	Lift(FVector2f(0.f, 95.f));
	Match.Run(1.5f);
	TestEqual(TEXT("so does a flick"), Mine->GetAmmo(), Ammo - 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonAimHelp, "Tankyard.Aim.TheHelpLocksOnlyWhatCanBeHit", AimFlags)
bool FToonAimHelp::RunTest(const FString&)
{
	FToonTestMatch Match(4);
	Match.Give({ TEXT("Ranger"), TEXT("Goliath"), TEXT("Longshot"), TEXT("Ranger") });
	if (!TestTrue(TEXT("fight"), Match.Fight()))
	{
		return false;
	}
	Match.Freeze();
	Match.Game->EditProfile().bAimButtons = false;
	Match.Game->EditProfile().bAimHelp = true;
	AToonTank* Mine = Match.Tanks()[0];
	AToonTank* Big = Match.Tanks()[1];
	KeepOnly(Match, { Mine, Big });
	AToonPlayerController* Player = Match.SpawnPlayer();
	Player->Possess(Mine);

	const FVector Left = Match.FindStrip(10);
	const auto Aim = [](float Yaw) { return FVector2D(FRotator(0.f, Yaw, 0.f).Vector()); };
	FToonTestMatch::Place(Mine, Left, 90.f);
	FToonTestMatch::Place(Big, Left + FVector(0., 900., 0.), 0.f);
	Match.Run(0.1f);

	Hold(Match, *Player, Aim(100.f), false, 0.4f);
	TestTrue(TEXT("locks an enemy near the aim"), Player->GetAimTarget() == Big);
	TestEqual(TEXT("and points straight at it"), Mine->GetGunYaw(), 90.f, 1.f);
	Hold(Match, *Player, Aim(106.f), false, 0.3f);
	TestTrue(TEXT("holds on for a little longer"), Player->GetAimTarget() == Big);
	Hold(Match, *Player, Aim(115.f), false, 0.5f);
	TestNull(TEXT("lets go when the player means something else"), Player->GetAimTarget());
	TestEqual(TEXT("and follows the thumb again"), Mine->GetGunYaw(), 115.f, 0.5f);

	const float Health = Big->GetHealth();
	Hold(Match, *Player, FVector2D::ZeroVector, false, 0.1f);
	Player->QuickShot();
	Hold(Match, *Player, FVector2D::ZeroVector, false, 1.8f);
	TestTrue(TEXT("a tap turns the gun and hits the closest enemy"), Big->GetHealth() < Health);

	Player->ToggleFirstPerson();
	Mine->GetController()->SetControlRotation(FRotator(0.f, -90.f, 0.f));
	Match.Run(0.1f);
	Player->QuickShot();
	Hold(Match, *Player, FVector2D::ZeroVector, false, 1.8f);
	TestEqual(TEXT("out of the turret a tap does not swing the picture round to somebody behind"), Mine->GetGunYaw(), -90.f, 0.1f);
	Player->ToggleFirstPerson();
	Mine->GetController()->SetControlRotation(FRotator(0.f, 90.f, 0.f));

	Match.Game->EditProfile().bAimHelp = false;
	Hold(Match, *Player, Aim(100.f), false, 0.4f);
	TestTrue(TEXT("switched off, nothing is locked"), !Player->GetAimTarget() && FMath::IsNearlyEqual(Mine->GetGunYaw(), 100.f, 0.5f));

	TestTrue(TEXT("can be hit"), ToonAim::CanHit(*Mine, *Big));
	FToonTestMatch::Place(Big, Left + FVector(0., Mine->GetSpec().Range + 900., 0.), 0.f);
	TestFalse(TEXT("not from too far away"), ToonAim::CanHit(*Mine, *Big));

	// Find any wall and stand on both sides of it
	const FToonArenaGrid& Grid = Match.Arena->GetGrid();
	bool bTried = false;
	for (int32 Row = 2; Row < Grid.Height - 2 && !bTried; ++Row)
	{
		for (int32 Column = 3; Column < Grid.Width - 3 && !bTried; ++Column)
		{
			const auto Free = [&](int32 C) { return !Grid.BlocksTanks(FIntPoint(C, Row)); };
			const FVector A = Grid.ToWorld(FIntPoint(Column - 2, Row));
			const FVector B = Grid.ToWorld(FIntPoint(Column + 2, Row));
			FHitResult Hit;
			if (Free(Column - 2) && Free(Column + 2) && !Free(Column) && Match.World->LineTraceSingleByChannel(Hit, A + FVector(0, 0, ToonRules::PlaneZ), B + FVector(0, 0, ToonRules::PlaneZ), ECC_ToonShell))
			{
				if (!Cast<AToonTank>(Hit.GetActor()))
				{
					bTried = true;
					FToonTestMatch::Place(Mine, A, 90.f);
					FToonTestMatch::Place(Big, B, 0.f);
					TestFalse(TEXT("not through a wall"), ToonAim::CanHit(*Mine, *Big));
				}
			}
		}
	}
	TestTrue(TEXT("found a wall"), bTried);

	// Longshot dresses up as a tree
	AToonTank* Sneaky = Match.Tanks()[2];
	KeepOnly(Match, { Mine, Sneaky });
	FToonTestMatch::Place(Mine, Left, 90.f);
	FToonTestMatch::Place(Sneaky, Left + FVector(0., 1100., 0.), 0.f);
	Match.Run(0.1f);
	TestTrue(TEXT("sees it first"), ToonAim::CanHit(*Match.Tanks()[0], *Sneaky));
	Sneaky->GetAbility().Press();
	Match.Run(1.5f);
	TestEqual(TEXT("a disguise fools the aim help as well"), ToonAim::CanHit(*Mine, *Sneaky), !Sneaky->IsHiddenFrom(Mine));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonAimTouch, "Tankyard.Aim.TheThumbWorksTheStick", AimFlags)
bool FToonAimTouch::RunTest(const FString&)
{
	FToonTestMatch Match(2);
	Match.Give({ TEXT("Ranger"), TEXT("Boomer") });
	Match.Fight();
	Match.Freeze();
	AToonPlayerController* Player = Match.SpawnPlayer();
	bool bLeftHanded = false;
	float Size = 1.f;
	const TSharedRef<SToonTouchControls> Controls = SNew(SToonTouchControls).Player(Player).AimStick(true).AimSize_Lambda([&Size] { return Size; }).LeftHanded_Lambda([&bLeftHanded] { return bLeftHanded; });
	const FVector2f Screen(2340.f, 1080.f);
	const FGeometry Geometry = FGeometry::MakeRoot(Screen, FSlateLayoutTransform());
	const auto Touch = [](uint32 Finger, const FVector2f& At) { return FPointerEvent(0u, Finger, At, At, 1.f, true); };
	const auto Down = [&](uint32 Finger, const FVector2f& At) { return Controls->OnTouchStarted(Geometry, Touch(Finger, At)).IsEventHandled(); };
	const auto Move = [&](uint32 Finger, const FVector2f& At) { return Controls->OnTouchMoved(Geometry, Touch(Finger, At)).IsEventHandled(); };
	const auto Up = [&](uint32 Finger, const FVector2f& At) { return Controls->OnTouchEnded(Geometry, Touch(Finger, At)).IsEventHandled(); };

	const FVector2f Left(420.f, 640.f);
	const FVector2f Right(Screen.X - 420.f, 760.f);
	Down(0, Left);
	Move(0, Left + FVector2f(150.f, 0.f));
	TestTrue(TEXT("the aim stick takes the other thumb, wherever it lands"), Down(1, Right));
	TestTrue(TEXT("a resting thumb does nothing"), Player->GetTouchAim().IsNearlyZero() && !Player->GetTouchAimFire());
	Move(1, Right + FVector2f(0.f, -125.f));
	TestTrue(TEXT("up aims up"), Player->GetTouchAim().X > 0.6 && FMath::Abs(Player->GetTouchAim().Y) < 0.01);
	TestFalse(TEXT("without firing"), Player->GetTouchAimFire());
	Move(1, Right + FVector2f(210.f, 0.f));
	TestTrue(TEXT("far to the right aims right and fires"), Player->GetTouchAim().Equals(FVector2D(0., 1.), 0.01) && Player->GetTouchAimFire());
	Move(1, Right + FVector2f(155.f, 0.f));
	TestTrue(TEXT("a trembling thumb does not stop it"), Player->GetTouchAimFire());
	Move(1, Right + FVector2f(110.f, 0.f));
	TestTrue(TEXT("back inside only aims"), !Player->GetTouchAimFire() && !Player->GetTouchAim().IsNearlyZero());
	TestTrue(TEXT("still driving"), Player->GetTouchDrive().Size() > 0.9);
	Up(1, Right);
	TestTrue(TEXT("letting go stops aiming, not driving"), Player->GetTouchAim().IsNearlyZero() && Player->GetTouchDrive().Size() > 0.9);

	TestFalse(TEXT("the top right corner is free for the map and the menu"), Down(4, FVector2f(Screen.X - 60.f, 60.f)));

	Player->Possess(Match.Tanks()[0]);
	TestTrue(TEXT("the ability button takes a finger"), Down(3, FVector2f(Screen.X - 655.f, Screen.Y - 186.f)));
	TestTrue(TEXT("and uses the ability, without aiming"), !Match.Tanks()[0]->GetAbility().CanUse() && Player->GetTouchAim().IsNearlyZero());
	Up(3, FVector2f(Screen.X - 655.f, Screen.Y - 186.f));

	const int32 Ammo = Match.Tanks()[0]->GetAmmo();
	Down(1, Right);
	Up(1, Right);
	Match.Run(3.f);
	TestEqual(TEXT("a tap fires one shot"), Match.Tanks()[0]->GetAmmo(), Ammo - 1);
	Down(1, Right);
	Move(1, Right + FVector2f(-210.f, 0.f));
	Up(1, Right + FVector2f(-210.f, 0.f));
	TestTrue(TEXT("the thumb is off the glass"), Player->GetTouchAim().IsNearlyZero());
	Match.Run(3.f);
	TestEqual(TEXT("a flick fires one, too"), Match.Tanks()[0]->GetAmmo(), Ammo - 2);

	// Small movements drive slowly
	Move(0, Left + FVector2f(60.f, 0.f));
	TestTrue(FString::Printf(TEXT("a small push drives gently, %.2f"), Player->GetTouchDrive().Size()), Player->GetTouchDrive().Size() > 0.05 && Player->GetTouchDrive().Size() < 0.32);

	Down(1, Right);
	Move(1, Right + FVector2f(210.f, 0.f));
	Controls->ReleaseAll();
	TestTrue(TEXT("knocked out: nothing sticks"), Player->GetTouchDrive().IsNearlyZero() && Player->GetTouchAim().IsNearlyZero() && !Player->GetTouchAimFire());

	// A thumb that lands close to the edge of the glass has less room, and must still get there
	const FVector2f Corner(Screen.X - 95.f, Screen.Y - 90.f);
	Down(1, Corner);
	Move(1, FVector2f(Screen.X - 18.f, Corner.Y));
	TestTrue(TEXT("fires to the right from the corner"), Player->GetTouchAim().Equals(FVector2D(0., 1.), 0.01) && Player->GetTouchAimFire());
	Move(1, FVector2f(Corner.X, Screen.Y - 14.f));
	TestTrue(TEXT("and down"), Player->GetTouchAim().Equals(FVector2D(-1., 0.), 0.01) && Player->GetTouchAimFire());
	Move(1, Corner + FVector2f(-110.f, 0.f));
	TestTrue(TEXT("while there is room on the other side"), !Player->GetTouchAimFire() && Player->GetTouchAim().Y < -0.5);
	Down(0, FVector2f(80.f, 700.f));
	Move(0, FVector2f(20.f, 700.f));
	TestTrue(TEXT("full speed to the left from the left edge"), Player->GetTouchDrive().Equals(FVector2D(0., -1.), 0.01));
	Controls->ReleaseAll();

	// The size from the options changes the way of the thumb, not only the picture
	for (const float Wanted : { 0.6f, 1.3f })
	{
		Size = Wanted;
		Down(1, Right);
		Move(1, Right + FVector2f(0.f, -160.f * Wanted));
		TestTrue(FString::Printf(TEXT("size %.1f: aims"), Wanted), !Player->GetTouchAimFire() && Player->GetTouchAim().X > 0.8);
		Move(1, Right + FVector2f(0.f, -180.f * Wanted));
		TestTrue(FString::Printf(TEXT("size %.1f: fires at the red edge"), Wanted), Player->GetTouchAimFire());
		Controls->ReleaseAll();
	}
	Size = 1.f;

	bLeftHanded = true;
	Down(5, FVector2f(420.f, 760.f));
	Move(5, FVector2f(420.f + 210.f, 760.f));
	TestTrue(TEXT("mirrored for left-handed players, right is still right"), Player->GetTouchAim().Equals(FVector2D(0., 1.), 0.01) && Player->GetTouchAimFire());
	Controls->ReleaseAll();
	return true;
}

/**
 * The reason for all of this. A person sees everything 0.2 seconds late, guesses roughly how far to aim ahead, and has to hit a tank that
 * keeps changing its direction. The same person plays with the gun buttons, with the stick, and with the stick and the aim help, against
 * a target that drives exactly the same way every time.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonAimHuman, "Tankyard.Aim.AShakyThumbHitsMoreThanBefore", AimFlags)
bool FToonAimHuman::RunTest(const FString&)
{
	enum class EWay { Buttons, Stick, Help };
	struct FScore
	{
		int32 Shots = 0;
		int32 Hits = 0;
		float Damage = 0.f;
		float Share() const { return Shots > 0 ? 100.f * Hits / Shots : 0.f; }
	};
	constexpr float Seconds = 30.f;
	const auto Play = [](EWay Way, const TCHAR* TankName)
	{
		FScore Score;
		FToonTestMatch Match(2);
		Match.Give({ TankName, TEXT("Ranger") });
		if (!Match.Fight())
		{
			return Score;
		}
		Match.Freeze();
		ClearField(Match);
		AToonTank* Mine = Match.Tanks()[0];
		AToonTank* Target = Match.Tanks()[1];
		UToonSaveGame& Profile = Match.Game->EditProfile();
		Profile.bAimButtons = Way == EWay::Buttons;
		Profile.bAimHelp = Way == EWay::Help;
		Profile.GunSensitivity = 1.f;
		AToonPlayerController* Player = Match.SpawnPlayer();
		Player->Possess(Mine);

		// The target drives about in a box to the right, from close by to almost out of range.
		const float Range = Mine->GetSpec().Range;
		const FBox2D Box(FVector2D(-600., Range * 0.35), FVector2D(600., Range * 0.85));
		FToonTestMatch::Place(Mine, FVector::ZeroVector, 0.f);
		FToonTestMatch::Place(Target, FVector(0., Range * 0.6, 0.), 0.f);

		constexpr float Frame = 1.f / 60.f;
		FRandomStream Road(99);
		FRandomStream Person(4711);
		FVector2D Way2D(1., 0.);
		float NewWay = 0.f;
		float NewThumb = 0.f;
		float NewGuess = 0.f;
		float NewPress = 0.f;
		float Tremble = 0.f; // the thumb on the stick, degrees
		float Misjudge = 0.f; // the eye on the barrel, degrees
		float Ahead = 1.f; // how well the person guesses the way of the target
		TArray<FVector> Seen; // one entry per frame
		for (float Time = 0.f; Time < Seconds; Time += Frame)
		{
			const FVector2D There(Target->GetActorLocation());
			NewWay -= Frame;
			if (NewWay <= 0.f || !Box.IsInside(There))
			{
				const bool bBack = !Box.IsInside(There);
				NewWay = bBack ? 0.4f : Road.FRandRange(0.5f, 1.7f);
				Way2D = bBack ? (FVector2D(Road.FRandRange(-300.f, 300.f), Range * 0.6) - There).GetSafeNormal() : FVector2D(Road.GetUnitVector()).GetSafeNormal();
			}
			Target->SetDriveInput(Way2D);
			Mine->ApplyPickup(EToonPickupType::Ammo);
			Target->ApplyPickup(EToonPickupType::Fuel);
			if (Target->GetHealthFraction() < 0.7f)
			{
				Target->ApplyPickup(EToonPickupType::Health);
			}

			if ((NewThumb -= Frame) <= 0.f)
			{
				NewThumb = Person.FRandRange(0.15f, 0.4f);
				Tremble = Person.FRandRange(-8.f, 8.f);
				Misjudge = Person.FRandRange(-3.f, 3.f);
			}
			if ((NewGuess -= Frame) <= 0.f)
			{
				NewGuess = 1.f;
				Ahead = Person.FRandRange(0.4f, 1.2f);
			}

			// What the person sees is 0.2 seconds old. From the way the target drove they guess where it will be when a shell gets there.
			Seen.Add(Target->GetActorLocation());
			const FVector Old = Seen[FMath::Max(0, Seen.Num() - 1 - 12)];
			const FVector Older = Seen[FMath::Max(0, Seen.Num() - 1 - 18)];
			const FVector Here = Mine->GetActorLocation();
			const FVector Guess = Old + (Old - Older) / 0.1 * (0.2 + Ahead * FVector::Dist2D(Old, Here) / Mine->GetSpec().ShellSpeed);
			const float Wanted = float((Guess - Here).Rotation().Yaw);
			if (Way != EWay::Buttons)
			{
				Player->SetTouchAim(FVector2D(FRotator(0.f, Wanted + Tremble, 0.f).Vector()), true);
			}
			else if ((NewPress -= Frame) <= 0.f)
			{
				// A practised player: knows without looking what the last press has done, and presses as short as a thumb can.
				NewPress = 0.08f;
				const float Off = FMath::FindDeltaAngleDegrees(Mine->GetGunYaw() + Misjudge, Wanted);
				Player->SetTouchGun(FMath::Abs(Off) > 2.5f ? FMath::Sign(Off) : 0.f);
				Player->SetTouchTrigger(FMath::Abs(Off) < 5.f);
			}

			const uint8 Shots = Mine->GetShotCounter();
			const float Before = FToonTestMatch::Player(Mine)->GetDamageDealt();
			Tick(Match, Frame);
			const float Damage = FToonTestMatch::Player(Mine)->GetDamageDealt() - Before;
			Score.Shots += uint8(Mine->GetShotCounter() - Shots);
			Score.Hits += Damage > 0.5f ? 1 : 0;
			Score.Damage += Damage;
		}
		return Score;
	};

	float Share[3] = {};
	float Damage[3] = {};
	const TArray<const TCHAR*> Names = { TEXT("Ranger"), TEXT("Goliath"), TEXT("Longshot"), TEXT("Dash"), TEXT("Boomer") };
	for (const TCHAR* Name : Names)
	{
		FScore Scores[3];
		for (int32 Way = 0; Way < 3; ++Way)
		{
			Scores[Way] = Play(EWay(Way), Name);
			Share[Way] += Scores[Way].Share() / Names.Num();
			Damage[Way] += Scores[Way].Damage / Names.Num() * 60.f / Seconds;
		}
		AddInfo(FString::Printf(TEXT("%s hits: buttons %d of %d, stick %d of %d, stick and help %d of %d"), Name,
			Scores[0].Hits, Scores[0].Shots, Scores[1].Hits, Scores[1].Shots, Scores[2].Hits, Scores[2].Shots));
	}
	AddInfo(FString::Printf(TEXT("all tanks hits: buttons %.0f%%, stick %.0f%%, stick and help %.0f%%"), Share[0], Share[1], Share[2]));
	AddInfo(FString::Printf(TEXT("all tanks damage per minute: buttons %.0f, stick %.0f, stick and help %.0f"), Damage[0], Damage[1], Damage[2]));
	// How well the buttons work depends on the tanks: a turret that turns slowly is hard to point with them.
	TestTrue(TEXT("clearly more hits than with the buttons"), Share[2] > Share[0] + 15.f);
	TestTrue(TEXT("and more damage"), Damage[2] > Damage[0] * 1.33f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonBotLevels, "Tankyard.Aim.EasyBotsAimWorse", AimFlags)
bool FToonBotLevels::RunTest(const FString&)
{
	const auto Damage = [](EToonBotLevel Level)
	{
		float Sum = 0.f;
		for (int32 Round = 0; Round < 3; ++Round)
		{
			FMath::RandInit(100 + Round);
			FToonTestMatch Match(2);
			Match.Give({ TEXT("Ranger"), TEXT("Goliath") });
			Match.Mode->SetBotLevel(Level);
			if (!Match.Fight())
			{
				continue;
			}
			const TArray<AToonTank*> Tanks = Match.Tanks();
			Tanks[1]->GetController()->SetActorTickEnabled(false);
			FToonTestMatch::Stop(Tanks[1]);
			const FVector Left = Match.FindStrip(10);
			FToonTestMatch::Place(Tanks[0], Left, 90.f);
			FToonTestMatch::Place(Tanks[1], Left + FVector(0., 1000., 0.), 0.f);
			float Before = Tanks[1]->GetHealth();
			for (int32 Step = 0; Step < 200 && !Tanks[1]->IsDead(); ++Step)
			{
				Match.Run(0.05f);
				Sum += FMath::Max(0.f, Before - Tanks[1]->GetHealth());
				Before = Tanks[1]->GetHealth();
			}
		}
		return Sum;
	};
	const float Easy = Damage(EToonBotLevel::Easy);
	const float Normal = Damage(EToonBotLevel::Normal);
	const float Hard = Damage(EToonBotLevel::Hard);
	AddInfo(FString::Printf(TEXT("damage to a standing tank in 30 seconds: easy %.0f, normal %.0f, hard %.0f"), Easy, Normal, Hard));
	TestTrue(TEXT("normal bots do more damage than easy ones"), Normal > Easy * 1.15f);
	TestTrue(TEXT("hard bots do much more"), Hard > Easy * 1.6f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonBrakes, "Tankyard.Aim.TanksStopAndTurnWithoutDrifting", AimFlags)
bool FToonBrakes::RunTest(const FString&)
{
	FToonTestMatch Match(2);
	Match.Give({ TEXT("Ranger"), TEXT("Goliath") });
	if (!TestTrue(TEXT("fight"), Match.Fight()))
	{
		return false;
	}
	Match.Freeze();
	const FVector Left = Match.FindStrip(12);
	AToonTank* Mine = Match.Tanks()[0];
	KeepOnly(Match, { Mine });
	FToonTestMatch::Place(Mine, Left, 0.f);
	const auto Drive = [&](const FVector2D& Way, float Seconds)
	{
		Mine->SetDriveInput(Way);
		for (float Time = 0.f; Time < Seconds; Time += 1.f / 60.f)
		{
			Tick(Match, 1.f / 60.f);
		}
	};
	Drive(FVector2D(0., 1.), 1.f);
	const double Speed = Mine->GetVelocity().Size2D();
	TestEqual(TEXT("full speed"), Speed, double(Mine->GetSpec().MoveSpeed * UToonSettings::Get().DriveSpeed), 5.);
	const FVector Before = Mine->GetActorLocation();
	Drive(FVector2D::ZeroVector, 1.f);
	const double Rolled = FVector::Dist2D(Before, Mine->GetActorLocation());
	AddInfo(FString::Printf(TEXT("rolls on for %.0f cm"), Rolled));
	TestTrue(TEXT("stops within its own length"), Rolled < Mine->GetSpec().Radius);
	return true;
}

#endif
