// Every ability once, in a real match: it does what the lobby says, and nothing to those it should leave alone.

#include <algorithm>

#include "Arena/ToonPickup.h"
#include "Tank/ToonAbility.h"
#include "Tank/ToonMine.h"
#include "Tank/ToonShell.h"
#include "Tank/ToonSmoke.h"
#include "Tests/ToonTestMatch.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	const FVector Right(0., 1., 0.);

	/** The named tanks in a running fight, parked at their starts, and a free strip to try things on. */
	struct FTrial : FToonTestMatch
	{
		explicit FTrial(std::initializer_list<const TCHAR*> Names, int32 ArenaIndex = 0) : FToonTestMatch(int32(Names.size()))
		{
			Mode->SetArena(ArenaIndex);
			Give(Names);
			bReady = Fight();
			// Nothing may be picked up by accident.
			for (TActorIterator<AToonPickup> It(World); It; ++It)
			{
				It->Destroy();
			}
			Freeze();
			All = Tanks();
			Left = FindStrip(10);
		}

		/** Puts everybody but these far away from the strip. */
		void Clear(std::initializer_list<AToonTank*> Except)
		{
			for (int32 Index = 0; Index < All.Num(); ++Index)
			{
				if (std::find(Except.begin(), Except.end(), All[Index]) == Except.end() && !All[Index]->IsDead())
				{
					Place(All[Index], Arena->GetSpawnLocation(9 - Index), 0.f);
				}
			}
		}

		bool bReady = false;
		TArray<AToonTank*> All;
		FVector Left;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonAmmo, "ToonTanks.Limits.AmmoRunsOut", TestFlags)
bool FToonAmmo::RunTest(const FString&)
{
	FTrial Trial({ TEXT("Goliath"), TEXT("Longshot") });
	AToonTank* Tank = Trial.All[0];
	const int32 Full = Tank->GetSpec().MaxAmmo;
	TestEqual(TEXT("starts with a full load"), Tank->GetAmmo(), Full);
	TestFalse(TEXT("which nobody can add to"), Tank->ApplyPickup(EToonPickupType::Ammo));

	FToonTestMatch::Place(Tank, Trial.Left, 0.f);
	Trial.Shoot(Tank, 0.2f);
	TestEqual(TEXT("one shot, one less"), Tank->GetAmmo(), Full - 1);

	Tank->SetTrigger(true);
	Trial.Run((Full + 1) * Tank->GetSpec().FireInterval);
	TestEqual(TEXT("empty in the end"), Tank->GetAmmo(), 0);
	Trial.Run(3.f);
	TestFalse(TEXT("and silent"), bool(TActorIterator<AToonShell>(Trial.World)));

	TestTrue(TEXT("an ammo box is taken"), Tank->ApplyPickup(EToonPickupType::Ammo));
	TestEqual(TEXT("and gives a good part of a load"), Tank->GetAmmo(), FMath::CeilToInt32(Full * UToonSettings::Get().AmmoAmount));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonSwim, "ToonTanks.Passive.AmphibiousTanksCrossWater", TestFlags)
bool FToonSwim::RunTest(const FString&)
{
	FTrial Trial({ TEXT("Dash"), TEXT("Ranger") }, 2);
	const FToonArenaGrid& Grid = Trial.Arena->GetGrid();

	// Dry land with three cells of water to its right
	FIntPoint Shore(INDEX_NONE, 0);
	for (int32 Row = 1; Row < Grid.Height - 1 && Shore.X == INDEX_NONE; ++Row)
	{
		for (int32 Column = 2; Column < Grid.Width - 5; ++Column)
		{
			const auto Is = [&](int32 Step, EToonCell Type) { return Grid.At(FIntPoint(Column + Step, Row)) == Type; };
			if (Is(-1, EToonCell::Floor) && Is(0, EToonCell::Floor) && Is(1, EToonCell::Water) && Is(2, EToonCell::Water) && Is(3, EToonCell::Water))
			{
				Shore = FIntPoint(Column, Row);
				break;
			}
		}
	}
	if (!TestTrue(TEXT("a shore"), Shore.X != INDEX_NONE))
	{
		return false;
	}
	const auto Drive = [&](AToonTank* Tank)
	{
		Trial.Clear({ Tank });
		FToonTestMatch::Place(Tank, Grid.ToWorld(Shore), 90.f);
		Tank->SetDriveInput(FVector2D(0., 1.));
		Trial.Run(0.8f);
		return (Tank->GetActorLocation().Y - Grid.ToWorld(Shore).Y) / FToonArenaGrid::CellSize;
	};
	const double Dash = Drive(Trial.All[0]);
	TestTrue(FString::Printf(TEXT("Dash swims %.1f cells far"), Dash), Dash > 1.5);
	const double Ranger = Drive(Trial.All[1]);
	TestTrue(FString::Printf(TEXT("Ranger stops at the shore after %.1f"), Ranger), Ranger < 0.6);

	TArray<FIntPoint> Path;
	TestFalse(TEXT("nobody else finds a way into the water"), Grid.FindPath(Shore, Shore + FIntPoint(2, 0), Path));
	TestTrue(TEXT("a swimmer does"), Grid.FindPath(Shore, Shore + FIntPoint(2, 0), Path, EToonWay::Swims));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonTrees, "ToonTanks.Passive.CrushersFlattenTrees", TestFlags)
bool FToonTrees::RunTest(const FString&)
{
	FTrial Trial({ TEXT("Goliath"), TEXT("Ranger") });
	const FToonArenaGrid& Grid = Trial.Arena->GetGrid();
	const FIntPoint* Tree = nullptr;
	for (int32 Block = 0; Block < Grid.Blocks.Num() && !Tree; ++Block)
	{
		const FIntPoint& Cell = Grid.Blocks[Block];
		bool bFree = Grid.GetBlockType(Block) == EToonCell::Tree;
		for (int32 Step = 1; Step <= 3; ++Step)
		{
			for (int32 Side = -1; Side <= 1; ++Side)
			{
				bFree &= !Grid.BlocksTanks(Cell + FIntPoint(-Step, Side)) && !Grid.BlocksTanks(Cell + FIntPoint(Step == 3 ? 1 : 0, Side == 0 ? 1 : Side));
			}
		}
		Tree = bFree ? &Cell : nullptr;
	}
	if (!TestTrue(TEXT("a tree in the open"), Tree != nullptr))
	{
		return false;
	}
	const FVector Place = Grid.ToWorld(*Tree);
	const auto Drive = [&](AToonTank* Tank, float Seconds)
	{
		Trial.Clear({ Tank });
		FToonTestMatch::Place(Tank, Place - Right * 480., 90.f);
		Trial.Shoot(Tank, 1.f);
		TestTrue(TEXT("shells do not fell trees"), Grid.At(*Tree) == EToonCell::Tree);
		Tank->SetDriveInput(FVector2D(0., 1.));
		Trial.Run(Seconds);
		return Tank->GetActorLocation().Y - Place.Y;
	};
	TestTrue(TEXT("a tree stops a Ranger"), Drive(Trial.All[1], 2.f) < -60. && Grid.At(*Tree) == EToonCell::Tree);
	TestTrue(TEXT("Goliath drives on"), Drive(Trial.All[0], 2.4f) > 0.);
	TestTrue(TEXT("and the tree is gone"), Grid.At(*Tree) == EToonCell::Floor);
	Trial.Mode->ReturnToLobby();
	TestTrue(TEXT("until the next round"), Grid.At(*Tree) == EToonCell::Tree);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonHeat, "ToonTanks.Passive.TheMinigunOverheats", TestFlags)
bool FToonHeat::RunTest(const FString&)
{
	FTrial Trial({ TEXT("Hornet"), TEXT("Longshot") });
	const UToonSettings& Settings = UToonSettings::Get();
	AToonTank* Tank = Trial.All[0];
	const int32 Full = Tank->GetSpec().MaxAmmo;

	Tank->SetTrigger(true);
	Trial.Run(Settings.OverheatSeconds * 0.6f);
	TestTrue(TEXT("hot, but still firing"), Tank->GetHeat() > 0.4f && !Tank->IsOverheated());
	Trial.Run(Settings.OverheatSeconds * 0.6f);
	TestTrue(TEXT("then it is too hot"), Tank->IsOverheated());
	const int32 Before = Tank->GetAmmo();
	Trial.Run(0.5f);
	TestEqual(TEXT("and stops"), Tank->GetAmmo(), Before);
	Trial.Run(Settings.CoolSeconds);
	TestTrue(TEXT("until it has cooled down"), Tank->GetAmmo() < Before);
	Tank->SetTrigger(false);
	Trial.Run(Settings.CoolSeconds + 1.f);
	TestEqual(TEXT("cold again"), Tank->GetHeat(), 0.f);

	// Overdrive: much faster, and no heat at all
	const int32 Start = Tank->GetAmmo();
	Tank->SetTrigger(true);
	Trial.Run(1.f);
	const int32 Normal = Start - Tank->GetAmmo();
	Tank->GetAbility().Press();
	TestTrue(TEXT("overdrive is on"), Tank->GetAbility().IsOn(EToonActive::Overdrive));
	const int32 Middle = Tank->GetAmmo();
	Trial.Run(1.f);
	const int32 Fast = Middle - Tank->GetAmmo();
	TestTrue(FString::Printf(TEXT("%d shots a second instead of %d"), Fast, Normal), Fast > Normal * 1.8f);
	Trial.Run(Settings.OverdriveSeconds - 1.2f);
	TestTrue(TEXT("and stays cool"), Tank->GetHeat() < 0.05f || Tank->GetAmmo() == 0);
	TestTrue(TEXT("that costs ammo"), Tank->GetAmmo() < Full * 3 / 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonSalvage, "ToonTanks.Passive.WrecksFeedScatter", TestFlags)
bool FToonSalvage::RunTest(const FString&)
{
	FTrial Trial({ TEXT("Scatter"), TEXT("Ranger"), TEXT("Ranger"), TEXT("Ranger") });
	AToonTank* Tank = Trial.All[0];
	const float Full = Tank->GetSpec().MaxHealth;
	Tank->TakeHit(Full * 0.6f, nullptr);
	for (int32 Shot = 0; Shot < 10; ++Shot)
	{
		Trial.Shoot(Tank, 0.1f);
	}
	const float Health = Tank->GetHealth();
	const int32 Ammo = Tank->GetAmmo();
	Trial.All[1]->TakeHit(1.e5f, Trial.All[2]->GetController());
	TestEqual(TEXT("somebody else's victory gives nothing"), Tank->GetHealth(), Health);
	Trial.All[2]->TakeHit(1.e5f, Tank->GetController());
	TestEqual(TEXT("its own gives health"), Tank->GetHealth(), Health + Full * UToonSettings::Get().SalvageAmount, 0.5f);
	TestTrue(TEXT("and ammo"), Tank->GetAmmo() > Ammo);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonSelfRepair, "ToonTanks.Passive.GeminiRepairsItself", TestFlags)
bool FToonSelfRepair::RunTest(const FString&)
{
	FTrial Trial({ TEXT("Gemini"), TEXT("Ranger") });
	const UToonSettings& Settings = UToonSettings::Get();
	for (AToonTank* Tank : Trial.All)
	{
		Tank->TakeHit(100.f, nullptr);
	}
	const float Hurt[2] = { Trial.All[0]->GetHealth(), Trial.All[1]->GetHealth() };
	Trial.Run(Settings.SelfRepairDelay - 0.3f);
	TestEqual(TEXT("not right after a hit"), Trial.All[0]->GetHealth(), Hurt[0]);
	Trial.Run(3.3f);
	TestTrue(TEXT("then it does"), Trial.All[0]->GetHealth() > Hurt[0] + Trial.All[0]->GetSpec().MaxHealth * Settings.SelfRepairRate * 2.f);
	TestEqual(TEXT("the others do not"), Trial.All[1]->GetHealth(), Hurt[1]);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonMines, "ToonTanks.Active.MinesHurtEnemiesAndScoutsClearThem", TestFlags)
bool FToonMines::RunTest(const FString&)
{
	FTrial Trial({ TEXT("Gemini"), TEXT("Longshot"), TEXT("Ranger") });
	const UToonSettings& Settings = UToonSettings::Get();
	AToonTank* Layer = Trial.All[0];
	AToonTank* Victim = Trial.All[1];
	AToonTank* Scout = Trial.All[2];
	const FVector Spot = Trial.Left + Right * 1100.;
	const auto LayOne = [&]
	{
		Trial.Clear({ Layer });
		FToonTestMatch::Place(Layer, Spot, 0.f);
		Trial.Run(Layer->GetAbility().GetSecondsUntilReady() + 0.1f);
		Layer->GetAbility().Press();
		Trial.Run(Settings.MineArmSeconds + 0.2f);
		int32 Count = 0;
		for (TActorIterator<AToonMine> It(Trial.World); It; ++It)
		{
			Count += It->IsGone() ? 0 : 1;
		}
		return Count;
	};
	const float Own = Layer->GetHealth();
	TestEqual(TEXT("one mine"), LayOne(), 1);
	TestEqual(TEXT("harmless to its owner"), Layer->GetHealth(), Own);
	TestFalse(TEXT("needs a moment before the next"), Layer->GetAbility().CanUse());

	const AToonMine* Mine = *TActorIterator<AToonMine>(Trial.World);
	TestTrue(TEXT("its owner sees it"), Mine->IsSeenBy(Layer));
	TestFalse(TEXT("an enemy does not"), Mine->IsSeenBy(Victim));
	TestTrue(TEXT("a scout does"), Mine->IsSeenBy(Scout));

	Trial.Clear({ Victim });
	const float Before = Victim->GetHealth();
	FToonTestMatch::Place(Victim, Spot - Right * 500., 0.f);
	Victim->SetDriveInput(FVector2D(0., 1.));
	Trial.Run(1.6f);
	TestEqual(TEXT("it goes off under an enemy"), Victim->GetHealth(), Before - Settings.MineDamage, Settings.MineDamage * 0.2f);
	TestTrue(TEXT("to the credit of its owner"), FToonTestMatch::Player(Layer)->GetDamageDealt() > 0);

	LayOne();
	Trial.Clear({ Scout });
	const float Healthy = Scout->GetHealth();
	FToonTestMatch::Place(Scout, Spot - Right * 500., 0.f);
	Scout->SetDriveInput(FVector2D(0., 1.));
	Trial.Run(1.6f);
	TestEqual(TEXT("a scout is not hurt"), Scout->GetHealth(), Healthy);
	Trial.Run(1.2f);
	TestFalse(TEXT("and has cleared it"), bool(TActorIterator<AToonMine>(Trial.World)));

	int32 Lying = 0;
	for (int32 Index = 0; Index < Settings.MinesPerTank + 2; ++Index)
	{
		Lying = LayOne();
	}
	TestEqual(TEXT("not more than allowed at the same time"), Lying, Settings.MinesPerTank);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonEmp, "ToonTanks.Active.AnEmpStunsWhoeverIsNear", TestFlags)
bool FToonEmp::RunTest(const FString&)
{
	FTrial Trial({ TEXT("Ranger"), TEXT("Gemini"), TEXT("Longshot") });
	const UToonSettings& Settings = UToonSettings::Get();
	AToonTank* Tank = Trial.All[0];
	AToonTank* Near = Trial.All[1];
	AToonTank* Far = Trial.All[2];
	FToonTestMatch::Place(Tank, Trial.Left, 0.f);
	FToonTestMatch::Place(Near, Trial.Left + Right * 600., 0.f);
	FToonTestMatch::Place(Far, Trial.Left + Right * (Settings.EmpRadius + 400.), 0.f);
	Tank->GetAbility().Press();
	TestTrue(TEXT("near: stunned"), Near->IsStunned());
	TestFalse(TEXT("far: not"), Far->IsStunned());
	TestFalse(TEXT("nor the one who did it"), Tank->IsStunned());

	const FVector Before = Near->GetActorLocation();
	const float Gun = Near->GetGunYaw();
	const int32 Ammo = Near->GetAmmo();
	Near->SetDriveInput(FVector2D(0., 1.));
	Near->SetGunInput(1.f);
	Near->SetTrigger(true);
	Trial.Run(Settings.EmpSeconds - 0.3f);
	TestTrue(TEXT("cannot drive, turn or shoot"), FVector::Dist2D(Before, Near->GetActorLocation()) < 5. && FMath::IsNearlyEqual(Gun, Near->GetGunYaw(), 0.1f) && Near->GetAmmo() == Ammo);
	Trial.Run(1.f);
	TestTrue(TEXT("and recovers"), !Near->IsStunned() && Near->GetAmmo() < Ammo && FVector::Dist2D(Before, Near->GetActorLocation()) > 50.);
	TestFalse(TEXT("the EMP has to recharge"), Tank->GetAbility().CanUse());
	Trial.Run(Tank->GetAbility().GetSecondsUntilReady() + 0.1f);
	TestTrue(TEXT("then it is ready again"), Tank->GetAbility().CanUse());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonHiding, "ToonTanks.Active.SmokeAndDisguiseHide", TestFlags)
bool FToonHiding::RunTest(const FString&)
{
	FTrial Trial({ TEXT("Dash"), TEXT("Longshot"), TEXT("Gemini"), TEXT("Ranger") });
	const UToonSettings& Settings = UToonSettings::Get();
	AToonTank* Dash = Trial.All[0];
	AToonTank* Sniper = Trial.All[1];
	AToonTank* Other = Trial.All[2];
	AToonTank* Scout = Trial.All[3];
	FToonTestMatch::Place(Dash, Trial.Left, 0.f);
	FToonTestMatch::Place(Other, Trial.Left + Right * 1500., 0.f);
	FToonTestMatch::Place(Scout, Trial.Left + Right * 1900., 0.f);

	TestFalse(TEXT("in plain view"), Dash->IsHiddenFrom(Other));
	Dash->GetAbility().Press();
	Trial.Run(0.6f);
	TestTrue(TEXT("smoke hides"), Dash->GetCoverFrom(Other) == EToonCover::Smoke);
	TestFalse(TEXT("not from itself"), Dash->IsHiddenFrom(Dash));
	FToonTestMatch::Place(Dash, Trial.Left + Right * 1100., 0.f);
	Trial.Run(0.3f);
	int32 Clouds = 0;
	for (TActorIterator<AToonSmoke> It(Trial.World); It; ++It)
	{
		++Clouds;
	}
	TestTrue(TEXT("it leaves a trail"), Clouds >= 2);
	Trial.Run(Settings.SmokeSeconds + Settings.SmokeLifeSeconds + 0.6f);
	TestFalse(TEXT("smoke clears"), Dash->IsHiddenFrom(Other) || bool(TActorIterator<AToonSmoke>(Trial.World)));

	Trial.Clear({ Sniper, Other, Scout });
	FToonTestMatch::Place(Sniper, Trial.Left, 90.f);
	Sniper->GetAbility().Press();
	Trial.Run(0.8f);
	TestTrue(TEXT("a disguise hides a tank that stands still"), Sniper->GetCoverFrom(Other) == EToonCover::Disguise);
	Sniper->SetDriveInput(FVector2D(1., 0.));
	Trial.Run(0.2f);
	TestFalse(TEXT("not one that drives"), Sniper->IsHiddenFrom(Other));
	Sniper->SetDriveInput(FVector2D::ZeroVector);
	Trial.Run(1.2f);
	TestTrue(TEXT("again when it stops"), Sniper->IsHiddenFrom(Other));
	TestTrue(TEXT("also from a scout far away"), Sniper->IsHiddenFrom(Scout));
	FToonTestMatch::Place(Scout, Sniper->GetActorLocation() + Right * Settings.ScoutRange * 0.8f, 0.f);
	TestFalse(TEXT("but not from one close by"), Sniper->IsHiddenFrom(Scout));
	Sniper->SetTrigger(true);
	Trial.Run(0.1f);
	Sniper->SetTrigger(false);
	TestFalse(TEXT("a shot gives it away"), Sniper->IsHiddenFrom(Other));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonTrench, "ToonTanks.Active.ATrenchHoldsTankAndDamage", TestFlags)
bool FToonTrench::RunTest(const FString&)
{
	FTrial Trial({ TEXT("Goliath"), TEXT("Ranger") });
	AToonTank* Tank = Trial.All[0];
	FToonTestMatch::Place(Tank, Trial.Left + Right * 400., 90.f);
	Tank->GetAbility().Press();
	const FVector Before = Tank->GetActorLocation();
	const float Health = Tank->GetHealth();
	Tank->SetDriveInput(FVector2D(0., 1.));
	Trial.Run(0.6f);
	TestTrue(TEXT("cannot drive"), FVector::Dist2D(Before, Tank->GetActorLocation()) < 5.);
	Tank->TakeHit(100.f, Trial.All[1]->GetController());
	TestEqual(TEXT("hardly any damage"), Health - Tank->GetHealth(), 100.f * UToonSettings::Get().TrenchDamage, 0.1f);
	const int32 Ammo = Tank->GetAmmo();
	Tank->SetTrigger(true);
	Trial.Run(0.2f);
	Tank->SetTrigger(false);
	TestTrue(TEXT("but it can shoot"), Tank->GetAmmo() < Ammo);
	Tank->GetAbility().Press();
	TestFalse(TEXT("pressing again gets it out"), Tank->GetAbility().IsOn());
	Trial.Run(0.8f);
	TestTrue(TEXT("and driving"), FVector::Dist2D(Before, Tank->GetActorLocation()) > 60.);
	TestFalse(TEXT("not at once back in"), Tank->GetAbility().CanUse());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonFlames, "ToonTanks.Active.FlamesBurnOn", TestFlags)
bool FToonFlames::RunTest(const FString&)
{
	FTrial Trial({ TEXT("Scatter"), TEXT("Ranger"), TEXT("Gemini"), TEXT("Longshot") });
	const UToonSettings& Settings = UToonSettings::Get();
	AToonTank* Tank = Trial.All[0];
	AToonTank* Ahead = Trial.All[1];
	AToonTank* Behind = Trial.All[2];
	AToonTank* Far = Trial.All[3];
	FToonTestMatch::Place(Tank, Trial.Left + Right * 500., 90.f);
	FToonTestMatch::Place(Ahead, Trial.Left + Right * 900., 0.f);
	FToonTestMatch::Place(Behind, Trial.Left + Right * 120., 0.f);
	FToonTestMatch::Place(Far, Trial.Left + Right * (700. + Settings.FlameRange), 0.f);
	const float Health = Ahead->GetHealth();
	Trial.Run(0.05f);
	Tank->GetAbility().Press();
	Trial.Run(0.5f);
	TestTrue(TEXT("burns what is in front"), Ahead->GetHealth() < Health && Ahead->IsBurning());
	TestTrue(TEXT("not what is behind"), Behind->GetHealth() == Behind->GetSpec().MaxHealth && !Behind->IsBurning());
	TestTrue(TEXT("nor what is too far"), Far->GetHealth() == Far->GetSpec().MaxHealth);
	FToonTestMatch::Place(Ahead, Trial.Arena->GetSpawnLocation(8), 0.f);
	const float Away = Ahead->GetHealth();
	Trial.Run(1.6f);
	TestTrue(TEXT("and it keeps burning"), Ahead->GetHealth() < Away - Settings.BurnDamage);
	Trial.Run(Settings.BurnSeconds);
	const float Out = Ahead->GetHealth();
	Trial.Run(1.5f);
	TestTrue(TEXT("until the fire is out"), Ahead->GetHealth() == Out && !Ahead->IsBurning());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonArtillery, "ToonTanks.Active.ArtilleryReachesEveryPlace", TestFlags)
bool FToonArtillery::RunTest(const FString&)
{
	FTrial Trial({ TEXT("Boomer"), TEXT("Goliath"), TEXT("Ranger") });
	const UToonSettings& Settings = UToonSettings::Get();
	AToonTank* Tank = Trial.All[0];
	AToonTank* Target = Trial.All[1];
	AToonTank* Other = Trial.All[2];
	const float Health = Target->GetHealth();
	TestTrue(TEXT("far out of its gun's reach"), !Tank->CanReach(Target->GetActorLocation()));
	Tank->GetAbility().Press(Target->GetActorLocation());
	Trial.Run(Settings.ArtilleryDelay - 0.2f);
	TestEqual(TEXT("there is time to get away"), Target->GetHealth(), Health);
	Trial.Run(2.f);
	TestTrue(FString::Printf(TEXT("then the shells come down: %.0f damage"), Health - Target->GetHealth()), Target->GetHealth() < Health - Settings.ArtilleryDamage);
	TestEqual(TEXT("only there"), Other->GetHealth(), Other->GetSpec().MaxHealth);
	TestEqual(TEXT("and not on the one who called them"), Tank->GetHealth(), Tank->GetSpec().MaxHealth);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonReflector, "ToonTanks.Active.AReflectorThrowsShellsBack", TestFlags)
bool FToonReflector::RunTest(const FString&)
{
	FTrial Trial({ TEXT("Ricochet"), TEXT("Ranger") });
	AToonTank* Mirror = Trial.All[0];
	AToonTank* Shooter = Trial.All[1];
	FToonTestMatch::Place(Mirror, Trial.Left + Right * 1000., -90.f);
	FToonTestMatch::Place(Shooter, Trial.Left, 90.f);
	Trial.Run(1.f);
	const float Safe = Mirror->GetHealth();
	const float Sorry = Shooter->GetHealth();
	Mirror->GetAbility().Press();
	Shooter->SetTrigger(true);
	Trial.Run(0.05f);
	Shooter->SetTrigger(false);
	Trial.Run(1.6f);
	TestEqual(TEXT("not a scratch"), Mirror->GetHealth(), Safe);
	TestEqual(TEXT("the shooter gets their own shell"), Shooter->GetHealth(), Sorry - Shooter->GetSpec().Damage, 0.1f);
	TestTrue(TEXT("which counts for the mirror"), FToonTestMatch::Player(Mirror)->GetDamageDealt() > 0);
	Trial.Run(UToonSettings::Get().ReflectorSeconds);
	Trial.Shoot(Shooter);
	TestTrue(TEXT("afterwards shells hit as usual"), Mirror->GetHealth() < Safe);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonCharge, "ToonTanks.Active.AChargeRams", TestFlags)
bool FToonCharge::RunTest(const FString&)
{
	FTrial Trial({ TEXT("Dozer"), TEXT("Goliath"), TEXT("Hornet") });
	AToonTank* Tank = Trial.All[0];
	AToonTank* Big = Trial.All[1];
	AToonTank* Small = Trial.All[2];
	const auto Charge = [&]
	{
		Trial.Run(Tank->GetAbility().GetSecondsUntilReady() + 0.1f);
		const FVector Before = Tank->GetActorLocation();
		Tank->SetDriveInput(FVector2D(0., 1.));
		Tank->GetAbility().Press();
		Tank->SetDriveInput(FVector2D::ZeroVector);
		Trial.Run(UToonSettings::Get().ChargeSeconds);
		return FVector::Dist2D(Before, Tank->GetActorLocation());
	};
	Trial.Clear({ Tank });
	FToonTestMatch::Place(Tank, Trial.Left, 0.f);
	const double Distance = Charge();
	const double Usual = Tank->GetSpec().MoveSpeed * UToonSettings::Get().ChargeSeconds;
	TestTrue(FString::Printf(TEXT("%.0f cm instead of %.0f"), Distance, Usual), Distance > Usual * 1.8);

	const float Health = Big->GetHealth();
	FToonTestMatch::Place(Tank, Trial.Left, 0.f);
	FToonTestMatch::Place(Big, Trial.Left + Right * 700., 0.f);
	Charge();
	TestEqual(TEXT("rams a big tank once"), Health - Big->GetHealth(), UToonSettings::Get().ChargeDamage, 0.1f);

	Trial.Clear({ Tank });
	FToonTestMatch::Place(Tank, Trial.Left, 0.f);
	FToonTestMatch::Place(Small, Trial.Left + Right * 700., 0.f);
	Charge();
	TestTrue(TEXT("and runs a light one over"), Small->IsDead());
	return true;
}

#endif
