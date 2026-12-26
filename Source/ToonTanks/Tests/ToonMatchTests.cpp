// Plays the match rules in a real game world: who wins, what a draw is, what pickups do, what breaks and who gets flattened.

#include "Arena/ToonPickup.h"
#include "Game/ToonPlayerController.h"
#include "Tank/ToonShell.h"
#include "Tests/ToonTestMatch.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	constexpr float Lethal = 10000.f;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonLastOneStanding, "ToonTanks.Match.LastOneStandingWins", TestFlags)
bool FToonLastOneStanding::RunTest(const FString&)
{
	FToonTestMatch Match(4);
	TestEqual(TEXT("starts in the lobby"), Match.State->GetPhase(), EToonPhase::Lobby);
	TestTrue(TEXT("can start"), Match.Mode->CanStart());

	Match.Mode->StartRound();
	TestEqual(TEXT("counts down first"), Match.State->GetPhase(), EToonPhase::Countdown);
	TArray<AToonTank*> Tanks = Match.Tanks();
	if (!TestEqual(TEXT("one tank each"), Tanks.Num(), 4))
	{
		return false;
	}
	Tanks[0]->TakeHit(Lethal, nullptr);
	TestFalse(TEXT("nobody can be hurt during the countdown"), Tanks[0]->IsDead());

	TSet<int32> Colors;
	for (const AToonTank* Tank : Tanks)
	{
		Colors.Add(Tank->GetColorIndex());
		for (const AToonTank* Other : Tanks)
		{
			TestTrue(TEXT("tanks start apart"), Tank == Other || FVector::Dist2D(Tank->GetActorLocation(), Other->GetActorLocation()) > 1500.);
		}
	}
	TestEqual(TEXT("everyone has their own colour"), Colors.Num(), 4);

	Match.Run(UToonSettings::Get().CountdownSeconds + 0.1f);
	if (!TestEqual(TEXT("fight is on"), Match.State->GetPhase(), EToonPhase::Fighting))
	{
		return false;
	}

	AToonPlayerState* A = FToonTestMatch::Player(Tanks[0]);
	AToonPlayerState* B = FToonTestMatch::Player(Tanks[1]);
	AToonPlayerState* C = FToonTestMatch::Player(Tanks[2]);
	AToonPlayerState* D = FToonTestMatch::Player(Tanks[3]);
	AController* Shooter = Tanks[1]->GetController();

	Tanks[0]->TakeHit(Lethal, Shooter);
	Match.Run(0.05f);
	TestEqual(TEXT("three left"), Match.State->CountAlive(), 3);
	TestEqual(TEXT("still fighting"), Match.State->GetPhase(), EToonPhase::Fighting);

	Tanks[2]->TakeHit(Lethal, nullptr); // the zone
	Match.Run(0.05f);
	Tanks[3]->TakeHit(Lethal, Shooter);
	Match.Run(0.05f);

	TestEqual(TEXT("round over"), Match.State->GetPhase(), EToonPhase::Results);
	TestFalse(TEXT("not a draw"), Match.State->IsDraw());
	TestEqual(TEXT("winner"), B->GetPlacement(), 1);
	TestEqual(TEXT("second"), D->GetPlacement(), 2);
	TestEqual(TEXT("third"), C->GetPlacement(), 3);
	TestEqual(TEXT("fourth"), A->GetPlacement(), 4);
	TestEqual(TEXT("kills count, the zone's do not"), B->GetKills(), 2);
	TestEqual(TEXT("one win"), B->GetWins(), 1);
	TestTrue(TEXT("ranking is in order"), Match.State->GetRanking() == TArray<AToonPlayerState*>({ B, D, C, A }));

	Tanks[1]->TakeHit(Lethal, nullptr);
	TestFalse(TEXT("the winner is safe once it is decided"), Tanks[1]->IsDead());

	Match.Run(UToonSettings::Get().ResultsSeconds + 0.2f);
	TestEqual(TEXT("back in the lobby"), Match.State->GetPhase(), EToonPhase::Lobby);
	TestEqual(TEXT("field is empty"), Match.Tanks().Num(), 0);
	TestTrue(TEXT("ready for another round"), Match.Fight() && Match.Tanks().Num() == 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonDraw, "ToonTanks.Match.TogetherDownIsADraw", TestFlags)
bool FToonDraw::RunTest(const FString&)
{
	FToonTestMatch Match(3);
	if (!TestTrue(TEXT("fight"), Match.Fight()))
	{
		return false;
	}
	const TArray<AToonTank*> Tanks = Match.Tanks();
	AToonPlayerState* A = FToonTestMatch::Player(Tanks[0]);
	AToonPlayerState* B = FToonTestMatch::Player(Tanks[1]);
	AToonPlayerState* C = FToonTestMatch::Player(Tanks[2]);

	Tanks[0]->TakeHit(Lethal, Tanks[1]->GetController());
	Match.Run(0.05f);
	Tanks[1]->TakeHit(Lethal, Tanks[2]->GetController());
	Tanks[2]->TakeHit(Lethal, B->GetOwningController());
	Match.Run(0.05f);

	TestEqual(TEXT("round over"), Match.State->GetPhase(), EToonPhase::Results);
	TestTrue(TEXT("draw"), Match.State->IsDraw());
	TestEqual(TEXT("shared first"), B->GetPlacement(), 1);
	TestEqual(TEXT("shared first"), C->GetPlacement(), 1);
	TestEqual(TEXT("third stays third"), A->GetPlacement(), 3);
	TestEqual(TEXT("nobody gets the win"), B->GetWins() + C->GetWins(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonLeaver, "ToonTanks.Match.LeavingCountsAsLosing", TestFlags)
bool FToonLeaver::RunTest(const FString&)
{
	FToonTestMatch Match(2);
	if (!TestTrue(TEXT("fight"), Match.Fight()))
	{
		return false;
	}
	const TArray<AToonTank*> Tanks = Match.Tanks();
	AToonPlayerState* Stayer = FToonTestMatch::Player(Tanks[1]);
	Match.Mode->Logout(Tanks[0]->GetController());
	Match.Run(0.05f);
	TestEqual(TEXT("round over"), Match.State->GetPhase(), EToonPhase::Results);
	TestEqual(TEXT("whoever stayed wins"), Stayer->GetPlacement(), 1);
	TestEqual(TEXT("and gets the win"), Stayer->GetWins(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonZone, "ToonTanks.Match.TheZoneEndsEveryRound", TestFlags)
bool FToonZone::RunTest(const FString&)
{
	// Two tanks that never move must not be able to keep a round going for ever.
	UToonSettings* Settings = GetMutableDefault<UToonSettings>();
	const TGuardValue<float> Delay(Settings->ZoneDelaySeconds, 1.f);
	const TGuardValue<float> Close(Settings->ZoneCloseSeconds, 5.f);
	const TGuardValue<float> Final(Settings->ZoneFinalRadius, 0.f);
	const TGuardValue<float> Damage(Settings->ZoneDamagePerSecond, 60.f);

	FToonTestMatch Match(2);
	if (!TestTrue(TEXT("fight"), Match.Fight()))
	{
		return false;
	}
	const float Open = Match.State->GetZoneRadius();
	for (TActorIterator<AToonBotController> It(Match.World); It; ++It)
	{
		It->SetActorTickEnabled(false);
	}
	Match.Run(3.f);
	TestTrue(TEXT("the zone shrinks"), Match.State->GetZoneRadius() < Open * 0.8f);
	Match.Run(12.f);
	TestTrue(TEXT("and ends the round"), Match.State->GetPhase() != EToonPhase::Fighting);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonPickupEffects, "ToonTanks.Match.PickupsDoWhatTheySay", TestFlags)
bool FToonPickupEffects::RunTest(const FString&)
{
	FToonTestMatch Match(2);
	if (!TestTrue(TEXT("fight"), Match.Fight()))
	{
		return false;
	}

	int32 Pickups = 0;
	for (TActorIterator<AToonPickup> It(Match.World); It; ++It)
	{
		Pickups += It->IsAvailable() ? 1 : 0;
	}
	TestTrue(TEXT("pickups are lying around"), Pickups >= 5);

	const UToonSettings& Settings = UToonSettings::Get();
	AToonTank* Tank = Match.Tanks()[0];
	const float Full = Tank->GetSpec().MaxHealth;

	TestFalse(TEXT("health is left alone by a healthy tank"), Tank->ApplyPickup(EToonPickupType::Health));
	Tank->TakeHit(Full * 0.6f, nullptr);
	TestEqual(TEXT("hurt"), Tank->GetHealth(), Full * 0.4f, 0.1f);
	TestTrue(TEXT("health is taken"), Tank->ApplyPickup(EToonPickupType::Health));
	TestEqual(TEXT("healthier"), Tank->GetHealth(), Full * (0.4f + Settings.HealthAmount), 0.1f);

	const float Before = Tank->GetHealth();
	TestTrue(TEXT("shield is taken"), Tank->ApplyPickup(EToonPickupType::Shield));
	Tank->TakeHit(Settings.ShieldAmount * 0.5f, nullptr);
	TestEqual(TEXT("the shield takes the hit"), Tank->GetHealth(), Before, 0.1f);
	Tank->TakeHit(Settings.ShieldAmount * 0.5f + 7.f, nullptr);
	TestEqual(TEXT("what is left goes through"), Tank->GetHealth(), Before - 7.f, 0.1f);

	const float Speed = Tank->GetDriveSpeed();
	TestTrue(TEXT("speed up is taken"), Tank->ApplyPickup(EToonPickupType::Speed));
	TestEqual(TEXT("faster"), Tank->GetDriveSpeed(), Speed * Settings.SpeedBoost, 0.5f);

	TestTrue(TEXT("damage up is taken"), Tank->ApplyPickup(EToonPickupType::Damage));
	TestTrue(TEXT("and lasts"), Tank->GetBoostSeconds(EToonPickupType::Damage) > Settings.BoostSeconds - 0.2f);

	TestEqual(TEXT("nobody starts with a radar"), Tank->GetBoostSeconds(EToonPickupType::Radar), 0.f);
	TestTrue(TEXT("a radar is taken"), Tank->ApplyPickup(EToonPickupType::Radar));
	TestTrue(TEXT("and lasts a while"), Tank->GetBoostSeconds(EToonPickupType::Radar) > Settings.RadarSeconds - 0.2f);

	Match.Freeze();
	Match.Run(Settings.BoostSeconds + 0.2f);
	TestEqual(TEXT("boosts run out"), Tank->GetBoostSeconds(EToonPickupType::Damage) + Tank->GetBoostSeconds(EToonPickupType::Speed), 0.f);
	Match.Run(Settings.RadarSeconds - Settings.BoostSeconds);
	TestEqual(TEXT("so does the radar"), Tank->GetBoostSeconds(EToonPickupType::Radar), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonMapTest, "ToonTanks.Match.TheMapShowsOthersOnlyWithARadar", TestFlags)
bool FToonMapTest::RunTest(const FString&)
{
	const UToonSettings& Settings = UToonSettings::Get();
	{
		FToonTestMatch Match(4);
		if (!TestTrue(TEXT("fight"), Match.Fight()))
		{
			return false;
		}
		Match.Freeze();
		const TArray<AToonTank*> Tanks = Match.Tanks();
		AToonTank* Me = Tanks[0];
		TestTrue(TEXT("a player always finds themself"), Me->IsOnMapOf(*Me));
		TestFalse(TEXT("but nobody else"), Tanks[1]->IsOnMapOf(*Me) || Tanks[2]->IsOnMapOf(*Me) || Tanks[3]->IsOnMapOf(*Me));

		Me->ApplyPickup(EToonPickupType::Radar);
		TestTrue(TEXT("with a radar everybody is there"), Tanks[1]->IsOnMapOf(*Me) && Tanks[2]->IsOnMapOf(*Me) && Tanks[3]->IsOnMapOf(*Me));
		TestFalse(TEXT("the others do not see more because of it"), Me->IsOnMapOf(*Tanks[1]) || Tanks[2]->IsOnMapOf(*Tanks[1]));

		Tanks[1]->TakeHit(Lethal, Tanks[2]->GetController());
		TestFalse(TEXT("a wreck disappears"), Tanks[1]->IsOnMapOf(*Me));
		TestTrue(TEXT("who still drives stays"), Tanks[2]->IsOnMapOf(*Me));

		Match.Run(Settings.RadarSeconds + 0.2f);
		TestFalse(TEXT("without the radar they are gone again"), Tanks[2]->IsOnMapOf(*Me) || Tanks[3]->IsOnMapOf(*Me));
		TestTrue(TEXT("the player is not"), Me->IsOnMapOf(*Me));

		AToonPlayerController* Player = Match.World->SpawnActor<AToonPlayerController>();
		TestFalse(TEXT("the map starts closed"), Player->IsMapOpen());
		Player->ToggleMap();
		TestTrue(TEXT("the button opens it"), Player->IsMapOpen());
		Player->ToggleMap();
		TestFalse(TEXT("and closes it"), Player->IsMapOpen());
	}

	FToonTestMatch Match(4);
	Match.Mode->SetTeamMatch(true);
	if (!TestTrue(TEXT("team fight"), Match.Fight()))
	{
		return false;
	}
	Match.Freeze();
	AToonTank* Me = Match.Tanks()[0];
	for (const bool bRadar : { false, true })
	{
		if (bRadar)
		{
			Me->ApplyPickup(EToonPickupType::Radar);
		}
		for (const AToonTank* Tank : Match.Tanks())
		{
			const bool bFriend = Tank == Me || Tank->IsFriend(*Me);
			TestEqual(bFriend ? TEXT("friends are always on the map") : TEXT("enemies only with a radar"), Tank->IsOnMapOf(*Me), bFriend || bRadar);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonDriving, "ToonTanks.Match.TanksDriveEveryWayAndUseFuel", TestFlags)
bool FToonDriving::RunTest(const FString&)
{
	FToonTestMatch Match(2);
	if (!TestTrue(TEXT("fight"), Match.Fight()))
	{
		return false;
	}
	Match.Freeze();
	AToonTank* Tank = Match.Tanks()[0];
	FToonTestMatch::Place(Tank, Match.FindStrip(8) + FVector(0., 4. * FToonArenaGrid::CellSize, 0.), 0.f);

	for (const FVector2D Direction : { FVector2D(1, 0), FVector2D(-1, 0), FVector2D(0, 1), FVector2D(0, -1), FVector2D(1, 1).GetSafeNormal(), FVector2D(-1, 1).GetSafeNormal() })
	{
		const FVector Start = Tank->GetActorLocation();
		Tank->SetDriveInput(Direction);
		Match.Run(0.35f);
		const FVector Moved = Tank->GetActorLocation() - Start;
		TestTrue(FString::Printf(TEXT("drives towards (%.1f, %.1f): moved %.0f, %.0f"), Direction.X, Direction.Y, Moved.X, Moved.Y),
			(FVector2D(Moved) | Direction) > 40. && FMath::Abs(Moved.Z) < 1.);
		Tank->SetDriveInput(FVector2D::ZeroVector);
		Match.Run(0.4f);
		TestTrue(TEXT("and stops"), Tank->GetVelocity().Size() < 5.);
	}
	TestTrue(TEXT("that cost fuel"), Tank->GetFuelFraction() < 1.f);

	const float Yaw = Tank->GetGunYaw();
	Tank->SetGunInput(1.f);
	Match.Run(0.5f);
	Tank->SetGunInput(0.f);
	const float Turned = FMath::FindDeltaAngleDegrees(Yaw, Tank->GetGunYaw());
	TestTrue(FString::Printf(TEXT("gun turns right: %.0f degrees"), Turned), Turned > 10.f && Turned < Tank->GetSpec().GunTurnRate * 0.55f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonGunSpeeds, "ToonTanks.Match.EveryGunTurnsAtItsOwnSpeed", TestFlags)
bool FToonGunSpeeds::RunTest(const FString&)
{
	FToonTestMatch Match(2);
	Match.Give({ TEXT("Dash"), TEXT("Goliath") });
	if (!TestTrue(TEXT("fight"), Match.Fight()))
	{
		return false;
	}
	Match.Freeze();
	const TArray<AToonTank*> Tanks = Match.Tanks();
	float Turned[2] = {};
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const float Before = Tanks[Index]->GetGunYaw();
		Tanks[Index]->SetGunInput(5.f); // no option and no hacked phone gets more than full speed
		Match.Run(0.5f);
		Tanks[Index]->SetGunInput(0.f);
		Turned[Index] = FMath::FindDeltaAngleDegrees(Before, Tanks[Index]->GetGunYaw());
		TestTrue(TEXT("not faster than its turret allows"), Turned[Index] <= Tanks[Index]->GetSpec().GunTurnRate * 0.55f);
	}
	TestTrue(FString::Printf(TEXT("Dash turns its gun %.0f degrees while Goliath gets %.0f"), Turned[0], Turned[1]), Turned[0] > Turned[1] * 2.5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonTeams, "ToonTanks.Teams.TheLastTeamWins", TestFlags)
bool FToonTeams::RunTest(const FString&)
{
	FToonTestMatch Match(6);
	Match.Mode->SetTeamMatch(true);
	if (!TestTrue(TEXT("fight"), Match.Fight()))
	{
		return false;
	}
	Match.Freeze();

	TArray<AToonTank*> Blue, Red;
	for (AToonTank* Tank : Match.Tanks())
	{
		(Tank->GetTeam() == EToonTeam::Blue ? Blue : Red).Add(Tank);
	}
	if (!TestTrue(TEXT("three against three"), Blue.Num() == 3 && Red.Num() == 3))
	{
		return false;
	}
	for (const AToonTank* Left : Blue)
	{
		for (const AToonTank* Right : Red)
		{
			TestTrue(TEXT("the teams start on their own sides"), Left->GetActorLocation().Y < Right->GetActorLocation().Y);
		}
	}

	const float Before = Blue[0]->GetHealth();
	Blue[0]->TakeHit(30.f, Blue[1]->GetController());
	TestEqual(TEXT("friends cannot hurt each other"), Blue[0]->GetHealth(), Before);
	Blue[0]->TakeHit(30.f, Red[0]->GetController());
	TestTrue(TEXT("enemies can"), Blue[0]->GetHealth() < Before);

	Blue[0]->TakeHit(Lethal, Red[0]->GetController());
	Red[0]->TakeHit(Lethal, Blue[1]->GetController());
	Red[1]->TakeHit(Lethal, Blue[1]->GetController());
	Match.Run(0.05f);
	TestEqual(TEXT("goes on while both teams have a tank"), Match.State->GetPhase(), EToonPhase::Fighting);
	TestEqual(TEXT("two blue left"), Match.State->CountAlive(EToonTeam::Blue), 2);
	TestEqual(TEXT("one red left"), Match.State->CountAlive(EToonTeam::Red), 1);

	Red[2]->TakeHit(Lethal, Blue[1]->GetController());
	Match.Run(0.05f);
	TestEqual(TEXT("round over"), Match.State->GetPhase(), EToonPhase::Results);
	TestEqual(TEXT("blue wins"), Match.State->GetWinningTeam(), EToonTeam::Blue);
	TestFalse(TEXT("not a draw"), Match.State->IsDraw());
	for (const AToonPlayerState* Someone : Match.State->GetPlayers())
	{
		const bool bBlue = Someone->GetTeam() == EToonTeam::Blue;
		TestEqual(TEXT("the whole team shares the place"), Someone->GetPlacement(), bBlue ? 1 : 2);
		TestEqual(TEXT("and the win, also those who fell"), Someone->GetWins(), bBlue ? 1 : 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonTeamLobby, "ToonTanks.Teams.PlayersSwitchAndBotsMakeRoom", TestFlags)
bool FToonTeamLobby::RunTest(const FString&)
{
	FToonTestMatch Match(0);
	AToonPlayerController* First = Match.World->SpawnActor<AToonPlayerController>();
	AToonPlayerController* Second = Match.World->SpawnActor<AToonPlayerController>();
	Match.Mode->SetBotCount(8);
	TestEqual(TEXT("ten in total"), Match.State->GetPlayers().Num(), 10);
	Match.Mode->SetTeamMatch(true);

	const auto Count = [&Match](EToonTeam Team)
	{
		return Match.State->GetPlayers().FilterByPredicate([Team](const AToonPlayerState* Someone) { return Someone->GetTeam() == Team; }).Num();
	};
	TestTrue(TEXT("five against five"), Count(EToonTeam::Blue) == 5 && Count(EToonTeam::Red) == 5);

	const AToonPlayerState* One = First->GetPlayerState<AToonPlayerState>();
	const AToonPlayerState* Two = Second->GetPlayerState<AToonPlayerState>();
	TestTrue(TEXT("friends are dealt to different teams at first"), One->GetTeam() != Two->GetTeam());
	Match.Mode->SwitchTeam(Second);
	TestTrue(TEXT("and can get together"), One->GetTeam() == Two->GetTeam());
	TestTrue(TEXT("a bot takes the free seat"), Count(EToonTeam::Blue) == 5 && Count(EToonTeam::Red) == 5);

	Match.Mode->SetBotCount(0);
	Second->GetPlayerState<AToonPlayerState>()->SetReady(true);
	First->GetPlayerState<AToonPlayerState>()->SetReady(true);
	TestFalse(TEXT("cannot start without an enemy"), Match.Mode->CanStart());
	Match.Mode->SwitchTeam(First);
	TestTrue(TEXT("one against one is fine"), Match.Mode->CanStart());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonColors, "ToonTanks.Lobby.NobodySharesAColour", TestFlags)
bool FToonColors::RunTest(const FString&)
{
	FToonTestMatch Match(8);
	AToonPlayerController* First = Match.World->SpawnActor<AToonPlayerController>();
	AToonPlayerController* Second = Match.World->SpawnActor<AToonPlayerController>();
	const AToonPlayerState* One = First->GetPlayerState<AToonPlayerState>();
	const AToonPlayerState* Two = Second->GetPlayerState<AToonPlayerState>();
	Match.Mode->SetPlayerLook(First, 12, 3);
	Match.Mode->SetPlayerLook(Second, 13, 0);
	TestTrue(TEXT("colour and camouflage as chosen"), One->GetColorIndex() == 12 && One->GetSkinIndex() == 3);

	Match.Mode->SetPlayerLook(Second, 12, 5);
	TestEqual(TEXT("a colour that somebody has stays theirs"), Two->GetColorIndex(), 13);
	TestEqual(TEXT("the camouflage may be the same or not"), Two->GetSkinIndex(), 5);

	Match.Mode->SetPlayerLook(Second, 2, 5);
	TestEqual(TEXT("a bot gives its colour up"), Two->GetColorIndex(), 2);
	Match.Mode->SetPlayerLook(Second, 200, 200);
	TestTrue(TEXT("nonsense changes nothing"), Two->GetColorIndex() == 2 && Two->GetSkinIndex() == 5);

	TSet<int32> Colors;
	for (const AToonPlayerState* Someone : Match.State->GetPlayers())
	{
		Colors.Add(Someone->GetColorIndex());
	}
	TestEqual(TEXT("ten tanks, ten colours"), Colors.Num(), 10);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonLateGuests, "ToonTanks.Lobby.BotsMakeRoomForLateGuests", TestFlags)
bool FToonLateGuests::RunTest(const FString&)
{
	FToonTestMatch Match(9);
	if (!TestTrue(TEXT("fight"), Match.Fight()))
	{
		return false;
	}
	for (int32 Guest = 0; Guest < 3; ++Guest)
	{
		Match.World->SpawnActor<AToonPlayerController>();
	}
	TestEqual(TEXT("nobody is thrown out of a running round"), Match.Tanks().Num(), 9);
	Match.Mode->ReturnToLobby();
	Match.Run(0.1f);
	TestEqual(TEXT("ten afterwards, not twelve"), Match.State->GetPlayers().Num(), 10);
	TestEqual(TEXT("three of them people"), Match.State->GetPlayers().FilterByPredicate([](const AToonPlayerState* Someone) { return !Someone->IsABot(); }).Num(), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonCrush, "ToonTanks.Match.HeavyTanksRollOverLightOnes", TestFlags)
bool FToonCrush::RunTest(const FString&)
{
	FToonTestMatch Match(4);
	Match.Give({ TEXT("Goliath"), TEXT("Dash"), TEXT("Dash"), TEXT("Ranger") });
	if (!TestTrue(TEXT("fight"), Match.Fight()))
	{
		return false;
	}
	Match.Freeze();
	const TArray<AToonTank*> Tanks = Match.Tanks();
	AToonTank* Heavy = Tanks[0];
	AToonTank* Small = Tanks[1];
	AToonTank* Quick = Tanks[2];
	AToonTank* Medium = Tanks[3];
	const FVector Left = Match.FindStrip(10);
	const FVector Right(0., 1., 0.);
	const FVector Middle = Left + Right * 700.;

	FToonTestMatch::Place(Heavy, Middle, 90.f);
	FToonTestMatch::Place(Small, Middle + Right * 260., -90.f);
	Small->SetDriveInput(FVector2D(0., -1.));
	Match.Run(1.f);
	TestFalse(TEXT("bumping into a parked heavy tank is harmless"), Small->IsDead());

	FToonTestMatch::Place(Heavy, Left + Right * 200., 90.f);
	FToonTestMatch::Place(Medium, Left + Right * 480., -90.f);
	Heavy->SetDriveInput(FVector2D(0., 1.));
	Match.Run(1.5f);
	TestFalse(TEXT("a medium tank holds"), Medium->IsDead());
	FToonTestMatch::Place(Medium, Match.Arena->GetSpawnLocation(9), 0.f);

	FToonTestMatch::Place(Heavy, Left + Right * 200., 90.f);
	FToonTestMatch::Place(Quick, Left + Right * 420., 90.f);
	FToonTestMatch::Place(Small, Match.Arena->GetSpawnLocation(8), 0.f);
	Heavy->SetDriveInput(FVector2D(0., 1.));
	Quick->SetDriveInput(FVector2D(0., 1.));
	Match.Run(1.4f);
	TestFalse(TEXT("a light tank that drives off gets away"), Quick->IsDead());

	FToonTestMatch::Place(Heavy, Left + Right * 200., 90.f);
	FToonTestMatch::Place(Small, Left + Right * 420., -90.f);
	FToonTestMatch::Place(Quick, Match.Arena->GetSpawnLocation(8), 0.f);
	Heavy->SetDriveInput(FVector2D(0., 1.));
	Match.Run(1.4f);
	TestTrue(TEXT("one that stays is flattened"), Small->IsDead() && Small->IsCrushed());
	TestEqual(TEXT("that counts as a knock-out"), FToonTestMatch::Player(Heavy)->GetKills(), 1);
	TestTrue(TEXT("and the heavy tank rolls on"), Heavy->GetActorLocation().Y > Left.Y + 480.);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonBlocks, "ToonTanks.Match.StrongTanksBreakBlocks", TestFlags)
bool FToonBlocks::RunTest(const FString&)
{
	FToonTestMatch Match(3);
	Match.Mode->SetArena(3); // the one with the most crates
	Match.Give({ TEXT("Ranger"), TEXT("Goliath"), TEXT("Dozer") });
	if (!TestTrue(TEXT("fight"), Match.Fight()))
	{
		return false;
	}
	Match.Freeze();
	const TArray<AToonTank*> Tanks = Match.Tanks();
	const FToonArenaGrid& Grid = Match.Arena->GetGrid();

	// Crates with three free cells on their left
	TArray<FIntPoint> Crates;
	for (int32 Block = 0; Block < Grid.Blocks.Num(); ++Block)
	{
		const FIntPoint Cell = Grid.Blocks[Block];
		bool bFree = Grid.GetBlockType(Block) == EToonCell::Crate;
		for (int32 Step = 1; Step <= 4; ++Step)
		{
			bFree &= !Grid.BlocksTanks(Cell - FIntPoint(Step, 0)) && !Grid.BlocksTanks(Cell - FIntPoint(Step, 1)) && !Grid.BlocksTanks(Cell - FIntPoint(Step, -1));
		}
		if (bFree)
		{
			Crates.Add(Cell);
		}
	}
	if (!TestTrue(TEXT("two crates in the open"), Crates.Num() >= 2))
	{
		return false;
	}

	const auto Beside = [&Grid](const FIntPoint& Cell, double Distance) { return Grid.ToWorld(Cell) - FVector(0., Distance, 0.); };
	FToonTestMatch::Place(Tanks[0], Beside(Crates[0], 620.), 90.f);
	Match.Shoot(Tanks[0]);
	TestTrue(TEXT("a normal shell does not break a crate"), Grid.BlocksTanks(Crates[0]));
	FToonTestMatch::Place(Tanks[0], Match.Arena->GetSpawnLocation(9), 0.f);

	FToonTestMatch::Place(Tanks[1], Beside(Crates[0], 620.), 90.f);
	Match.Shoot(Tanks[1]);
	TestFalse(TEXT("a heavy one does"), Grid.BlocksTanks(Crates[0]));

	Tanks[1]->SetDriveInput(FVector2D(0., 1.));
	Match.Run(1.9f);
	TestTrue(TEXT("and the way is open"), Tanks[1]->GetActorLocation().Y > Grid.ToWorld(Crates[0]).Y - 60.);
	FToonTestMatch::Place(Tanks[1], Match.Arena->GetSpawnLocation(8), 0.f);

	FToonTestMatch::Place(Tanks[2], Beside(Crates[1], 620.), 90.f);
	Tanks[2]->SetDriveInput(FVector2D(0., 1.));
	Match.Run(2.6f);
	TestFalse(TEXT("a dozer drives right through"), Grid.BlocksTanks(Crates[1]));

	Match.Mode->ReturnToLobby();
	TestTrue(TEXT("everything stands again in the next round"), Grid.BlocksTanks(Crates[0]) && Grid.BlocksTanks(Crates[1]));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonHighGround, "ToonTanks.Match.ShellsFlyFurtherFromAHill", TestFlags)
bool FToonHighGround::RunTest(const FString&)
{
	FToonTestMatch Match(2);
	Match.Give({ TEXT("Ranger"), TEXT("Ranger") });
	if (!TestTrue(TEXT("fight"), Match.Fight()))
	{
		return false;
	}
	Match.Freeze();
	const AToonArena& Arena = *Match.Arena;
	const FToonArenaGrid& Grid = Arena.GetGrid();
	AToonTank* Tank = Match.Tanks()[0];
	const float Range = Tank->GetSpec().Range;

	// From every place on a hill, in every direction
	int32 HighPlaces = 0;
	int32 GoodPlaces = 0;
	for (const FIntPoint& Cell : Grid.OpenSpots)
	{
		const FVector Top = Grid.ToWorld(Cell);
		if (Arena.GroundHeight(Top) < FToonArenaGrid::LevelHeight * 0.9f)
		{
			continue;
		}
		++HighPlaces;
		FToonTestMatch::Place(Tank, Top, 0.f);
		TestTrue(TEXT("on a hill"), Tank->IsOnHighGround());
		bool bGood = false;
		for (int32 Side = 0; Side < 16; ++Side)
		{
			const FVector Direction = FRotator(0.f, Side * 22.5f, 0.f).Vector();
			float Budget = Range;
			const float Reach = Arena.Fly(Top, Direction, Arena.GroundHeight(Top), MAX_flt, Budget);
			if (Reach < Range - 1.f || Reach > Range * UToonSettings::Get().HighGroundRange + 1.f)
			{
				AddError(FString::Printf(TEXT("a shell flew %.0f cm"), Reach));
			}
			bGood |= Reach > Range * 1.2f && Tank->CanReach(Top + Direction * Range * 1.18f);
		}
		GoodPlaces += bGood ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("%d of %d places on hills reach a fifth further at least"), GoodPlaces, HighPlaces), HighPlaces > 20 && GoodPlaces > HighPlaces * 0.6f);

	const FVector Low = Match.FindStrip(6);
	FToonTestMatch::Place(Tank, Low, 0.f);
	TestFalse(TEXT("the plain is not high ground"), Tank->IsOnHighGround());
	TestFalse(TEXT("and gives nothing"), Tank->CanReach(Low + FVector(0., Range * 1.05, 0.)));
	TestTrue(TEXT("within range as always"), Tank->CanReach(Low + FVector(0., Range * 0.95, 0.)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonShellKinds, "ToonTanks.Match.ShellsPierceExplodeAndBounce", TestFlags)
bool FToonShellKinds::RunTest(const FString&)
{
	FToonTestMatch Match(6);
	Match.Give({ TEXT("Longshot"), TEXT("Boomer"), TEXT("Ranger"), TEXT("Dozer"), TEXT("Dozer"), TEXT("Ricochet") });
	if (!TestTrue(TEXT("fight"), Match.Fight()))
	{
		return false;
	}
	Match.Freeze();
	const TArray<AToonTank*> Tanks = Match.Tanks();
	AToonTank* Near = Tanks[3];
	AToonTank* Far = Tanks[4];
	const FVector Left = Match.FindStrip(9);
	const FVector Right(0., 1., 0.);
	const FVector Gun = Left;
	for (int32 Index = 0; Index < 6; ++Index)
	{
		FToonTestMatch::Place(Tanks[Index], Match.Arena->GetSpawnLocation(4 + Index), 0.f);
	}
	FToonTestMatch::Place(Near, Left + Right * 700., 0.f);
	FToonTestMatch::Place(Far, Left + Right * 1150., 0.f);

	// Shoots at the two tanks standing in a row and reports what each of them lost.
	const auto Try = [&](AToonTank* Shooter)
	{
		const FVector Back = Shooter->GetActorLocation();
		const FVector2D Before(Near->GetHealth(), Far->GetHealth());
		FToonTestMatch::Place(Shooter, Gun, 90.f);
		Match.Shoot(Shooter);
		FToonTestMatch::Place(Shooter, Back, 0.f);
		return Before - FVector2D(Near->GetHealth(), Far->GetHealth());
	};

	const FVector2D Normal = Try(Tanks[2]);
	TestTrue(FString::Printf(TEXT("a normal shell stops at the first tank (%.0f, %.0f)"), Normal.X, Normal.Y), Normal.X > 0. && Normal.Y == 0.);
	const FVector2D Piercing = Try(Tanks[0]);
	TestTrue(FString::Printf(TEXT("a piercing one goes through both (%.0f, %.0f)"), Piercing.X, Piercing.Y), Piercing.X > 0. && Piercing.Y > 0.);

	FToonTestMatch::Place(Far, Left + Right * 700. + FVector(-300., 0., 0.), 0.f);
	const FVector2D Exploding = Try(Tanks[1]);
	TestTrue(FString::Printf(TEXT("an explosion also hurts the one beside it, but less (%.0f, %.0f)"), Exploding.X, Exploding.Y), Exploding.X > 0. && Exploding.Y > 0. && Exploding.Y < Exploding.X);
	FToonTestMatch::Place(Far, Left + Right * 700. + FVector(-1300., 0., 0.), 0.f);
	TestEqual(TEXT("and not somebody far away"), Try(Tanks[1]).Y, 0.);

	// Straight at the outer wall: a normal shell ends there, a bouncing one comes back.
	FToonTestMatch::Place(Near, Match.Arena->GetSpawnLocation(7), 0.f);
	FToonTestMatch::Place(Far, Match.Arena->GetSpawnLocation(8), 0.f);
	const auto LivesAfterTheWall = [&](AToonTank* Shooter)
	{
		FToonTestMatch::Place(Shooter, Left, -90.f);
		const float Gap = float(Left.Y) + float(Match.Arena->GetGrid().GetHalfSize().Y);
		Match.Shoot(Shooter, Gap / Shooter->GetSpec().ShellSpeed + 0.1f);
		const bool bLives = bool(TActorIterator<AToonShell>(Match.World));
		Match.Run(2.f);
		FToonTestMatch::Place(Shooter, Match.Arena->GetSpawnLocation(9), 0.f);
		return bLives;
	};
	TestFalse(TEXT("a normal shell ends at a wall"), LivesAfterTheWall(Tanks[2]));
	TestTrue(TEXT("a ricochet jumps off"), LivesAfterTheWall(Tanks[5]));
	TestTrue(TEXT("at the angle it came"), AToonShell::Bounce(FVector(1., 1., 0.).GetSafeNormal(), FVector(-1., 0., 0.)).Equals(FVector(-1., 1., 0.).GetSafeNormal(), 0.001));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonPickupPlaces, "ToonTanks.Match.PickupsAppearAtRandomPlaces", TestFlags)
bool FToonPickupPlaces::RunTest(const FString&)
{
	UToonSettings* Settings = GetMutableDefault<UToonSettings>();
	const TGuardValue<float> Life(Settings->PickupLifeSeconds, 6.f);
	const TGuardValue<float> Delay(Settings->PickupDelaySeconds, 0.4f);

	FToonTestMatch Match(6);
	if (!TestTrue(TEXT("fight"), Match.Fight()))
	{
		return false;
	}
	const FToonArenaGrid& Grid = Match.Arena->GetGrid();
	const auto Find = [&]
	{
		TArray<FIntPoint> Result;
		for (TActorIterator<AToonPickup> It(Match.World); It; ++It)
		{
			if (It->IsAvailable())
			{
				Result.Add(Grid.ToCell(It->GetActorLocation()));
			}
		}
		return Result;
	};

	const TArray<FIntPoint> First = Find();
	TestEqual(TEXT("some for everyone"), First.Num(), FMath::RoundToInt32(Settings->PickupsAlways + Settings->PickupsPerTank * 6));
	TestEqual(TEXT("never two at the same place"), TSet<FIntPoint>(First).Num(), First.Num());
	for (const FIntPoint& Cell : First)
	{
		TestTrue(TEXT("only where there is room"), Grid.OpenSpots.Contains(Cell));
	}

	Match.Freeze();
	Match.Run(12.f);
	const TArray<FIntPoint> Later = Find();
	TestTrue(FString::Printf(TEXT("still %d of them"), Later.Num()), Later.Num() >= First.Num() - 3);
	const int32 Same = TSet<FIntPoint>(First).Intersect(TSet<FIntPoint>(Later)).Num();
	TestTrue(FString::Printf(TEXT("but at other places: %d are the same"), Same), Same <= 1);
	return true;
}

/** A connection that breaks takes the tank away before the match hears that somebody has left. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonLastOneLeaves, "ToonTanks.Match.WhoStaysWinsWhenTheOtherLeaves", TestFlags)
bool FToonLastOneLeaves::RunTest(const FString&)
{
	for (const bool bTeams : { false, true })
	{
		FToonTestMatch Match(1);
		AToonPlayerController* Guest = Match.SpawnPlayer();
		Match.Run(0.2f);
		Match.Mode->SetTeamMatch(bTeams);
		Guest->GetPlayerState<AToonPlayerState>()->SetReady(true);
		if (!TestTrue(TEXT("two tanks fight"), Match.Fight() && Match.State->CountAlive() == 2))
		{
			return false;
		}
		Match.Freeze();
		Guest->Destroy(); // what the engine does with a lost connection
		Match.Run(0.3f);
		TestEqual(TEXT("the round is over"), Match.State->GetPhase(), EToonPhase::Results);
		const TArray<AToonPlayerState*> Ranking = Match.State->GetRanking();
		if (TestTrue(TEXT("somebody is on the end screen"), Ranking.Num() > 0))
		{
			TestTrue(TEXT("and has won"), Ranking[0]->IsABot() && Ranking[0]->GetPlacement() == 1 && Ranking[0]->GetWins() == 1);
		}
		TestFalse(TEXT("no draw"), Match.State->IsDraw());
	}

	// Leaving while the end screen is up changes nothing any more
	FToonTestMatch Match(1);
	AToonPlayerController* Guest = Match.SpawnPlayer();
	Match.Run(0.2f);
	Guest->GetPlayerState<AToonPlayerState>()->SetReady(true);
	if (Match.Fight())
	{
		Match.Freeze();
		for (AToonTank* Tank : Match.Tanks())
		{
			if (Tank->GetController() != Guest)
			{
				Match.Mode->HandleTankDestroyed(Tank, Guest, EToonWeapon::Shell);
			}
		}
		Match.Run(0.3f);
		Guest->Destroy();
		Match.Run(0.3f);
		TestEqual(TEXT("the end screen stays"), Match.State->GetPhase(), EToonPhase::Results);
	}
	return true;
}

#endif
