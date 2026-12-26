// Puts several fingers on the touch controls at once, the way a player holds a phone.

#include "Framework/Application/SlateApplication.h"
#include "Game/ToonPlayerController.h"
#include "Input/Events.h"
#include "Tests/ToonTestMatch.h"
#include "Tank/ToonAbility.h"
#include "Tank/ToonStrike.h"
#include "UI/ToonTargetMap.h"
#include "UI/ToonTouchControls.h"
#include "Widgets/SWidget.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonTouch, "ToonTanks.Touch.TwoThumbsDoEverythingAtOnce", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FToonTouch::RunTest(const FString&)
{
	FToonTestMatch Match(2);
	Match.Give({ TEXT("Ranger"), TEXT("Boomer") });
	Match.Fight();
	Match.Freeze();
	AToonPlayerController* Player = Match.World->SpawnActor<AToonPlayerController>();

	bool bLeftHanded = false;
	const TSharedRef<SToonTouchControls> Controls = SNew(SToonTouchControls).Player(Player).LeftHanded_Lambda([&bLeftHanded] { return bLeftHanded; });

	// A phone screen in landscape. The layout measures from the edges, so ask for positions the same way.
	const FVector2f Screen(2340.f, 1080.f);
	const FGeometry Geometry = FGeometry::MakeRoot(Screen, FSlateLayoutTransform());
	const FVector2f Fire(Screen.X - 400.f, Screen.Y - 226.f);
	const FVector2f GunLeft(Screen.X - 632.f, Screen.Y - 196.f);
	const FVector2f GunRight(Screen.X - 168.f, Screen.Y - 196.f);

	const auto Touch = [](uint32 Finger, const FVector2f& At)
	{
		return FPointerEvent(0u, Finger, At, At, 1.f, true);
	};
	const auto Down = [&](uint32 Finger, const FVector2f& At) { return Controls->OnTouchStarted(Geometry, Touch(Finger, At)).IsEventHandled(); };
	const auto Move = [&](uint32 Finger, const FVector2f& At) { return Controls->OnTouchMoved(Geometry, Touch(Finger, At)).IsEventHandled(); };
	const auto Up = [&](uint32 Finger, const FVector2f& At) { return Controls->OnTouchEnded(Geometry, Touch(Finger, At)).IsEventHandled(); };

	// Left thumb: the joystick appears wherever it lands.
	const FVector2f Thumb(420.f, 640.f);
	TestTrue(TEXT("joystick takes the thumb"), Down(0, Thumb));
	TestTrue(TEXT("resting thumb does not drive"), Player->GetTouchDrive().IsNearlyZero());
	Move(0, Thumb + FVector2f(150.f, 0.f));
	TestTrue(TEXT("right on the screen is +Y"), Player->GetTouchDrive().Equals(FVector2D(0., 1.), 0.01));
	Move(0, Thumb + FVector2f(0.f, -150.f));
	TestTrue(TEXT("up the screen is +X"), Player->GetTouchDrive().Equals(FVector2D(1., 0.), 0.01));
	Move(0, Thumb + FVector2f(-120.f, 120.f));
	TestTrue(TEXT("down and left at full speed"), Player->GetTouchDrive().X < -0.65 && Player->GetTouchDrive().Y < -0.65);

	// Right thumb fires while the left one keeps driving.
	TestTrue(TEXT("FIRE takes the other thumb"), Down(1, Fire));
	TestTrue(TEXT("fires"), Player->GetTouchTrigger());
	TestTrue(TEXT("still driving"), Player->GetTouchDrive().Size() > 0.9);
	TestEqual(TEXT("gun holds still"), Player->GetTouchGun(), 0.f);

	Move(1, Fire + FVector2f(100.f, 0.f));
	TestTrue(TEXT("sliding right turns the gun right and keeps firing"), Player->GetTouchTrigger() && Player->GetTouchGun() == 1.f);
	Move(1, Fire + FVector2f(-100.f, 0.f));
	TestTrue(TEXT("sliding left turns it left"), Player->GetTouchTrigger() && Player->GetTouchGun() == -1.f);
	Up(1, Fire);
	TestTrue(TEXT("letting go stops both"), !Player->GetTouchTrigger() && Player->GetTouchGun() == 0.f);
	TestTrue(TEXT("and does not stop the tank"), Player->GetTouchDrive().Size() > 0.9);

	// The gun buttons
	Down(2, GunLeft);
	TestEqual(TEXT("gun left"), Player->GetTouchGun(), -1.f);
	TestFalse(TEXT("does not fire"), Player->GetTouchTrigger());
	Down(3, Fire);
	TestTrue(TEXT("a third finger fires at the same time"), Player->GetTouchTrigger() && Player->GetTouchGun() == -1.f);
	Move(2, GunRight);
	TestEqual(TEXT("sliding across switches direction"), Player->GetTouchGun(), 1.f);
	Up(2, GunRight);
	Up(3, Fire);
	Up(0, Thumb);
	TestTrue(TEXT("everything released"), Player->GetTouchDrive().IsNearlyZero() && Player->GetTouchGun() == 0.f && !Player->GetTouchTrigger());

	// The ability button works at the touch and leaves everything else alone.
	AToonTank* Mine = Match.Tanks()[0];
	Player->Possess(Mine);
	Down(0, Thumb);
	Move(0, Thumb + FVector2f(150.f, 0.f));
	TestTrue(TEXT("the ability button takes a finger"), Down(3, FVector2f(Screen.X - 216.f, Screen.Y - 436.f)));
	TestTrue(TEXT("without firing, turning the gun or letting go of the joystick"), !Player->GetTouchTrigger() && Player->GetTouchGun() == 0.f && Player->GetTouchDrive().Size() > 0.9);
	TestFalse(TEXT("and uses the ability"), Mine->GetAbility().CanUse());
	Up(3, FVector2f(Screen.X - 216.f, Screen.Y - 436.f));
	Up(0, Thumb);

	// Touches that are not for the controls pass through to the buttons below.
	TestFalse(TEXT("top right corner is free"), Down(4, FVector2f(Screen.X - 60.f, 60.f)));

	// Mirrored for left-handed players
	bLeftHanded = true;
	TestTrue(TEXT("joystick is on the right now"), Down(5, FVector2f(Screen.X - 420.f, 640.f)));
	Move(5, FVector2f(Screen.X - 420.f + 150.f, 640.f));
	TestTrue(TEXT("and right is still right"), Player->GetTouchDrive().Equals(FVector2D(0., 1.), 0.01));
	TestTrue(TEXT("FIRE is on the left"), Down(6, FVector2f(400.f, Screen.Y - 226.f)) && Player->GetTouchTrigger());
	TestTrue(TEXT("the inner button still turns right"), Down(7, FVector2f(632.f, Screen.Y - 196.f)) && Player->GetTouchGun() == 1.f);

	// Knocked out with every finger down: nothing may stay pressed.
	Controls->ReleaseAll();
	TestTrue(TEXT("nothing sticks"), Player->GetTouchDrive().IsNearlyZero() && Player->GetTouchGun() == 0.f && !Player->GetTouchTrigger());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonTargetMapTest, "ToonTanks.Touch.TheArtilleryMapHitsTheRightPlace", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FToonTargetMapTest::RunTest(const FString&)
{
	FToonTestMatch Match(2);
	Match.Give({ TEXT("Boomer"), TEXT("Ranger") });
	if (!TestTrue(TEXT("fight"), Match.Fight()))
	{
		return false;
	}
	Match.Freeze();
	AToonPlayerController* Player = Match.World->SpawnActor<AToonPlayerController>();
	AToonTank* Mine = Match.Tanks()[0];
	Player->Possess(Mine);

	const TSharedRef<SToonTargetMap> Map = SNew(SToonTargetMap).Player(Player);
	const FVector2f Size(Map->ComputeDesiredSize(1.f));
	const FGeometry Geometry = FGeometry::MakeRoot(Size, FSlateLayoutTransform());
	const FVector2D Half = Match.Arena->GetGrid().GetHalfSize();
	TestTrue(TEXT("the top left corner is far ahead on the left"), Map->ToWorld(Size, FVector2f::ZeroVector).Equals(FVector(Half.X, -Half.Y, 0.), 1.));
	TestTrue(TEXT("the middle is the middle"), Map->ToWorld(Size, Size * 0.5f).IsNearlyZero(1.));
	const FVector Place(700., -1500., 0.);
	TestTrue(TEXT("there and back"), Map->ToWorld(Size, Map->FromWorld(Size, Place)).Equals(Place, 1.));

	Player->PressAbility();
	TestTrue(TEXT("the button opens the map"), Player->IsTargeting() && Mine->GetAbility().CanUse());
	Player->PressAbility();
	TestFalse(TEXT("and closes it"), Player->IsTargeting());
	Player->PressAbility();

	const auto Touch = [](const FVector2f& At) { return FPointerEvent(0u, 5u, At, At, 1.f, true); };
	Map->OnTouchStarted(Geometry, Touch(Size * 0.5f));
	Map->OnTouchMoved(Geometry, Touch(Size * 0.5f + FVector2f(0.f, 900.f)));
	Map->OnTouchEnded(Geometry, Touch(Size * 0.5f + FVector2f(0.f, 900.f)));
	TestTrue(TEXT("sliding off the map calls it off"), Player->IsTargeting() && Mine->GetAbility().CanUse());

	const FVector2f Finger = Map->FromWorld(Size, Place);
	Map->OnTouchStarted(Geometry, Touch(Size * 0.5f));
	Map->OnTouchMoved(Geometry, Touch(Finger));
	TestTrue(TEXT("nothing falls while the finger looks for the place"), Mine->GetAbility().CanUse());
	Map->OnTouchEnded(Geometry, Touch(Finger));
	TestFalse(TEXT("letting go closes the map"), Player->IsTargeting());
	const TActorIterator<AToonStrike> Strike(Match.World);
	if (TestTrue(TEXT("and calls the strike"), bool(Strike)))
	{
		TestTrue(TEXT("to exactly there"), FVector::Dist2D(Strike->GetActorLocation(), Place) < 5.);
	}
	return true;
}

#endif
