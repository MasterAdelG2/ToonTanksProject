// Rules that can be checked without playing. Run with Tools/test_rules.ps1 or from Tools > Session Frontend.

#include "Arena/ToonArenaGrid.h"
#include "Arena/ToonArenaPicture.h"
#include "Core/ToonData.h"
#include "Core/ToonGameInstance.h"
#include "Core/ToonLocalPlayer.h"
#include "Core/ToonTypes.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Online/ToonLanBeacon.h"
#include "Sound/SoundBase.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	TArray<FString> MakeRoom()
	{
		return {
			TEXT("############"),
			TEXT("#S...S...S.#"),
			TEXT("#....#.....#"),
			TEXT("#.S..#..S..#"),
			TEXT("#....#.....#"),
			TEXT("#S...#..C.S#"),
			TEXT("#....~.B..S#"),
			TEXT("#.S..S.....#"),
			TEXT("############"),
		};
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonArenasPlayable, "ToonTanks.Arenas.EveryArenaCanBePlayed", TestFlags)
bool FToonArenasPlayable::RunTest(const FString&)
{
	const TArray<FToonArenaRow>& Arenas = UToonData::Get().GetArenas();
	TestTrue(TEXT("several arenas"), Arenas.Num() >= 4);

	for (const FToonArenaRow& Arena : Arenas)
	{
		const FString Name = Arena.DisplayName.ToString();
		FToonArenaGrid Grid;
		FString Error;
		if (!TestTrue(Name + TEXT(" is valid"), Grid.Parse(Arena.Layout, Arena.Heights, &Error)))
		{
			AddError(Error);
			continue;
		}
		TestTrue(FString::Printf(TEXT("%s is large enough for ten: %d x %d"), *Name, Grid.Width, Grid.Height), Grid.Width * Grid.Height >= 1400);
		TestTrue(FString::Printf(TEXT("%s has %d places for pickups"), *Name, Grid.OpenSpots.Num()), Grid.OpenSpots.Num() >= 250);
		TestTrue(FString::Printf(TEXT("%s has %d blocks to break"), *Name, Grid.Blocks.Num()), Grid.Blocks.Num() >= 8);

		// Nobody may start within easy reach of someone else.
		double Closest = MAX_dbl;
		TArray<double> Across;
		for (int32 A = 0; A < Grid.Spawns.Num(); ++A)
		{
			Across.Add(Grid.ToWorld(Grid.Spawns[A]).Y);
			for (int32 B = A + 1; B < Grid.Spawns.Num(); ++B)
			{
				Closest = FMath::Min(Closest, FVector::Dist(Grid.ToWorld(Grid.Spawns[A]), Grid.ToWorld(Grid.Spawns[B])));
			}
		}
		TestTrue(FString::Printf(TEXT("%s: closest starts are %.0f cm apart"), *Name, Closest), Closest > 1400.);

		// Teams start on the two sides, so five starts on the left and five on the right have to lie well apart.
		Across.Sort();
		const double Between = Across[Across.Num() - 5] - Across[4];
		TestTrue(FString::Printf(TEXT("%s: %.0f cm between the teams"), *Name, Between), Between > 1500.);

		// Real hills, and nothing with a flat bottom on their sides.
		int32 High = 0;
		int32 Tilted = 0;
		for (int32 Row = 0; Row < Grid.Height; ++Row)
		{
			for (int32 Column = 0; Column < Grid.Width; ++Column)
			{
				const FIntPoint Cell(Column, Row);
				const FVector Middle = Grid.ToWorld(Cell);
				High += Grid.HeightAt(Middle) > FToonArenaGrid::LevelHeight * 0.8f ? 1 : 0;
				const EToonCell Type = Grid.At(Cell);
				if (Type == EToonCell::Wall || Type == EToonCell::CrackedWall || Type == EToonCell::Crate)
				{
					float Lowest = MAX_flt;
					float Highest = -MAX_flt;
					for (const FVector2D Corner : { FVector2D(-1, -1), FVector2D(-1, 1), FVector2D(1, -1), FVector2D(1, 1) })
					{
						const float Height = Grid.HeightAt(Middle + FVector(Corner * 95., 0.));
						Lowest = FMath::Min(Lowest, Height);
						Highest = FMath::Max(Highest, Height);
					}
					if (Highest - Lowest > 34.f)
					{
						++Tilted;
						AddInfo(FString::Printf(TEXT("%s: row %d, column %d leans by %.0f cm"), *Name, Row + 1, Column + 1, Highest - Lowest));
					}
				}
			}
		}
		TestTrue(FString::Printf(TEXT("%s has %d cells of high ground"), *Name, High), High >= 40);
		TestEqual(Name + TEXT(": blocks that hang in the air"), Tilted, 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonArenaRejects, "ToonTanks.Arenas.BrokenLayoutsAreRefused", TestFlags)
bool FToonArenaRejects::RunTest(const FString&)
{
	FToonArenaGrid Grid;
	FString Error;
	TestTrue(TEXT("the untouched room is fine"), Grid.Parse(MakeRoom(), {}, &Error));
	TestEqual(TEXT("two blocks can be broken"), Grid.Blocks.Num(), 2);

	TArray<FString> Open = MakeRoom();
	Open[0][4] = TEXT('.');
	TestFalse(TEXT("hole in the edge"), Grid.Parse(Open, {}));
	Open[0][4] = TEXT('C');
	TestFalse(TEXT("an edge that can be shot open"), Grid.Parse(Open, {}));

	TArray<FString> Ragged = MakeRoom();
	Ragged[3].LeftChopInline(1);
	TestFalse(TEXT("rows of different length"), Grid.Parse(Ragged, {}));

	TArray<FString> Unknown = MakeRoom();
	Unknown[2][2] = TEXT('?');
	TestFalse(TEXT("unknown character"), Grid.Parse(Unknown, {}));

	TArray<FString> FewStarts = MakeRoom();
	FewStarts[1][1] = TEXT('.');
	TestFalse(TEXT("nine starts"), Grid.Parse(FewStarts, {}));

	TArray<FString> Split = MakeRoom();
	Split[1][5] = Split[6][5] = Split[7][5] = TEXT('#');
	Split[1][3] = Split[7][4] = TEXT('S');
	TestFalse(TEXT("two halves that never meet"), Grid.Parse(Split, {}));
	Split[4][5] = TEXT('C');
	TestFalse(TEXT("nor is a crate in between enough"), Grid.Parse(Split, {}));

	TArray<FString> Heights;
	Heights.Init(TEXT("............"), 8);
	TestFalse(TEXT("heights of another size"), Grid.Parse(MakeRoom(), Heights));
	TestFalse(TEXT("empty"), Grid.Parse({}, {}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonHills, "ToonTanks.Arenas.HillsAreHighAndPondsAreLow", TestFlags)
bool FToonHills::RunTest(const FString&)
{
	TArray<FString> Rows;
	TArray<FString> Heights;
	Rows.Init(FString::ChrN(30, TEXT('.')), 20);
	Heights.Init(FString::ChrN(30, TEXT('.')), 20);
	for (int32 Row = 0; Row < 20; ++Row)
	{
		Rows[Row][0] = Rows[Row][29] = TEXT('#');
		for (int32 Column = 0; Column < 30; ++Column)
		{
			Rows[Row][Column] = Row == 0 || Row == 19 ? TEXT('#') : Rows[Row][Column];
			Rows[Row][Column] = Row >= 7 && Row <= 12 && Column >= 20 && Column <= 25 ? TEXT('~') : Rows[Row][Column];
			Heights[Row][Column] = Row >= 6 && Row <= 13 && Column >= 5 && Column <= 13 ? TEXT('1') : TEXT('.');
		}
	}
	for (int32 Start = 0; Start < 10; ++Start)
	{
		Rows[2][2 + Start * 2] = TEXT('S');
	}
	FToonArenaGrid Grid;
	FString Error;
	if (!TestTrue(TEXT("valid"), Grid.Parse(Rows, Heights, &Error)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("the top of a hill"), Grid.HeightAt(Grid.ToWorld(FIntPoint(9, 9))), FToonArenaGrid::LevelHeight, 12.f);
	TestEqual(TEXT("the plain"), Grid.HeightAt(Grid.ToWorld(FIntPoint(16, 16))), 0.f, 12.f);
	TestTrue(TEXT("a pond is below the ground"), Grid.HeightAt(Grid.ToWorld(FIntPoint(22, 9))) < -60.f);
	TestTrue(TEXT("and wet"), Grid.WaterAt(Grid.ToWorld(FIntPoint(22, 9))) > 0.9f && Grid.WaterAt(Grid.ToWorld(FIntPoint(16, 16))) < 0.05f);

	float Steepest = 0.f;
	for (float Y = -3000.f; Y < 3000.f; Y += 20.f)
	{
		Steepest = FMath::Max(Steepest, FMath::Abs(Grid.HeightAt(FVector(110., Y + 20., 0.)) - Grid.HeightAt(FVector(110., Y, 0.))));
	}
	TestTrue(FString::Printf(TEXT("no cliffs: at most %.0f cm up on 20 cm"), Steepest), Steepest > 4.f && Steepest < 25.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonArenaPaths, "ToonTanks.Arenas.PathsGoAroundWalls", TestFlags)
bool FToonArenaPaths::RunTest(const FString&)
{
	FToonArenaGrid Grid;
	if (!TestTrue(TEXT("room"), Grid.Parse(MakeRoom(), {})))
	{
		return false;
	}

	TArray<FIntPoint> Path;
	TestTrue(TEXT("found"), Grid.FindPath(FIntPoint(4, 4), FIntPoint(6, 4), Path));
	TestTrue(TEXT("goes the long way round"), Path.Num() > 5);
	for (int32 Index = 0; Index < Path.Num(); ++Index)
	{
		TestFalse(TEXT("never through something solid"), Grid.BlocksTanks(Path[Index]));
		if (Index > 0)
		{
			const FIntPoint Step = Path[Index] - Path[Index - 1];
			TestTrue(TEXT("one cell at a time"), FMath::Abs(Step.X) <= 1 && FMath::Abs(Step.Y) <= 1);
			TestFalse(TEXT("never across a corner"), Grid.BlocksTanks(Path[Index - 1] + FIntPoint(Step.X, 0)) || Grid.BlocksTanks(Path[Index - 1] + FIntPoint(0, Step.Y)));
		}
	}
	TestFalse(TEXT("no path into a wall"), Grid.FindPath(FIntPoint(1, 1), FIntPoint(5, 3), Path));

	const FIntPoint Crate(8, 5);
	const int32 Block = Grid.Blocks.IndexOfByKey(Crate);
	TestFalse(TEXT("a crate is in the way"), Grid.FindPath(FIntPoint(1, 1), Crate, Path));
	Grid.SetBroken(Block, true);
	TestTrue(TEXT("until it is broken"), Grid.FindPath(FIntPoint(1, 1), Crate, Path));
	Grid.SetBroken(Block, false);
	TestTrue(TEXT("and again when it is back"), Grid.BlocksTanks(Crate));

	const FIntPoint Cell(7, 2);
	TestTrue(TEXT("cell to world and back"), Grid.ToCell(Grid.ToWorld(Cell)) == Cell);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonTanksDiffer, "ToonTanks.Tanks.TenDifferentTanks", TestFlags)
bool FToonTanksDiffer::RunTest(const FString&)
{
	const TArray<FToonTankRow>& Tanks = UToonData::Get().GetTanks();
	TestEqual(TEXT("ten tanks"), Tanks.Num(), 10);

	TSet<FString> Names;
	TSet<int32> Sizes, Speeds, Damages, Ranges, Rates, TurnRates, ShellSpeeds;
	TSet<int32> Healths, Fuels, Loads;
	TSet<EToonPassive> Passives;
	TSet<EToonActive> Actives;
	int32 Light = 0, Heavy = 0, Breaking = 0;
	float SlowestLight = MAX_flt, FastestHeavy = 0.f, BiggestLight = 0.f, SmallestHeavy = MAX_flt;
	for (const FToonTankRow& Tank : Tanks)
	{
		const FString Name = Tank.DisplayName.ToString();
		Names.Add(Name);
		Sizes.Add(FMath::RoundToInt32(Tank.Radius));
		Speeds.Add(FMath::RoundToInt32(Tank.MoveSpeed));
		Damages.Add(FMath::RoundToInt32(Tank.Damage * Tank.ShellsPerShot * 10.f));
		Ranges.Add(FMath::RoundToInt32(Tank.Range));
		Rates.Add(FMath::RoundToInt32(Tank.FireInterval * 1000.f));
		TurnRates.Add(FMath::RoundToInt32(Tank.GunTurnRate));
		ShellSpeeds.Add(FMath::RoundToInt32(Tank.ShellSpeed));
		Breaking += Tank.BreaksBlocks() ? 1 : 0;

		Healths.Add(FMath::RoundToInt32(Tank.MaxHealth));
		Fuels.Add(FMath::RoundToInt32(Tank.FuelSeconds * 10.f));
		Loads.Add(Tank.MaxAmmo);
		Passives.Add(Tank.Passive);
		Actives.Add(Tank.Active);
		TestEqual(Name + TEXT(": only exploding shells have a blast"), Tank.SplashRadius > 0.f, Tank.Passive == EToonPassive::Explosive);
		TestEqual(Name + TEXT(": only piercing shells pierce"), Tank.Pierce > 0, Tank.Passive == EToonPassive::Piercing);
		TestEqual(Name + TEXT(": only bouncing shells bounce"), Tank.Bounces > 0, Tank.Passive == EToonPassive::Bouncing);
		TestEqual(Name + TEXT(": mini-gun and overdrive belong together"), Tank.Passive == EToonPassive::Minigun, Tank.Active == EToonActive::Overdrive);
		TestTrue(Name + TEXT(" needs some time between two uses"), Tank.Cooldown >= 5.f);
		TestTrue(FString::Printf(TEXT("%s has enough shells for four to six tanks: %.0f damage"), *Name, Tank.MaxAmmo * Tank.Damage * Tank.ShellsPerShot),
			Tank.MaxAmmo * Tank.Damage * Tank.ShellsPerShot > 1000.f && Tank.MaxAmmo * Tank.Damage * Tank.ShellsPerShot < 2400.f);
		if (Tank.Weight == EToonWeight::Light)
		{
			++Light;
			SlowestLight = FMath::Min(SlowestLight, Tank.MoveSpeed);
			BiggestLight = FMath::Max(BiggestLight, Tank.Radius);
		}
		if (Tank.Weight == EToonWeight::Heavy)
		{
			++Heavy;
			FastestHeavy = FMath::Max(FastestHeavy, Tank.MoveSpeed);
			SmallestHeavy = FMath::Min(SmallestHeavy, Tank.Radius);
			TestTrue(Name + TEXT(" is heavy and breaks blocks"), Tank.BreaksBlocks());
		}

		TestNotNull(Name + TEXT(" has a hull"), Tank.Hull.LoadSynchronous());
		TestNotNull(Name + TEXT(" has a turret"), Tank.Turret.LoadSynchronous());
		TestTrue(Name + TEXT(" fits through a one-cell gap"), Tank.Radius * 2.f < FToonArenaGrid::CellSize);

		// Balance: fighting an average 120-health tank takes 2 to 6 seconds of hits, whatever you drive.
		const float Seconds = 120.f / Tank.GetBurstDamagePerSecond();
		TestTrue(FString::Printf(TEXT("%s needs %.1f s for 120 health"), *Name, Seconds), Seconds > 2.f && Seconds < 6.f);
	}
	TestEqual(TEXT("unique names"), Names.Num(), 10);
	TestEqual(TEXT("all differ in size"), Sizes.Num(), 10);
	TestEqual(TEXT("all differ in speed"), Speeds.Num(), 10);
	TestTrue(TEXT("damage varies"), Damages.Num() >= 9);
	TestEqual(TEXT("all differ in range"), Ranges.Num(), 10);
	TestEqual(TEXT("all differ in fire rate"), Rates.Num(), 10);
	TestEqual(TEXT("all differ in gun turning speed"), TurnRates.Num(), 10);
	TestEqual(TEXT("all differ in shell speed"), ShellSpeeds.Num(), 10);
	TestEqual(TEXT("all differ in health"), Healths.Num(), 10);
	TestEqual(TEXT("all differ in fuel"), Fuels.Num(), 10);
	TestEqual(TEXT("all differ in ammo"), Loads.Num(), 10);
	TestEqual(TEXT("every passive ability is on some tank"), Passives.Num(), int32(EToonPassive::Count));
	TestEqual(TEXT("every active ability is on some tank"), Actives.Num(), int32(EToonActive::Count));
	TestTrue(TEXT("some break blocks"), Breaking >= 3);
	TestTrue(TEXT("there are light and heavy tanks"), Light >= 2 && Heavy >= 2);
	TestTrue(TEXT("heavy ones are bigger than light ones"), SmallestHeavy > BiggestLight * 1.2f);
	TestTrue(FString::Printf(TEXT("light tanks can get away: %.0f against %.0f"), SlowestLight, FastestHeavy), SlowestLight > FastestHeavy * 1.2f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonAssetsPresent, "ToonTanks.Content.NothingIsMissing", TestFlags)
bool FToonAssetsPresent::RunTest(const FString&)
{
	UToonData& Data = UToonData::Get();
	for (const TCHAR* Name : { TEXT("SM_Mine"), TEXT("SM_Trench"), TEXT("SM_Sky"), TEXT("SM_Tree_Round_Down"), TEXT("SM_Tree_Pine_Down"), TEXT("SM_Cactus_Down"), TEXT("SM_Plane"), TEXT("SM_Ring"), TEXT("SM_Crate"), TEXT("SM_Crate_Hit"), TEXT("SM_Puff"), TEXT("SM_Bubble"), TEXT("SM_AimDot"),
		TEXT("SM_Podium"), TEXT("SM_Shell"), TEXT("SM_Shell_Big"),
		TEXT("SM_Wall_Brick"), TEXT("SM_Cracked_Brick"), TEXT("SM_Cracked_Brick_Hit"), TEXT("SM_Wall_Hedge"), TEXT("SM_Tree_Round"), TEXT("SM_Rock_Grey"),
		TEXT("SM_Wall_Sand"), TEXT("SM_Cracked_Sand"), TEXT("SM_Cracked_Sand_Hit"), TEXT("SM_Wall_Mesa"), TEXT("SM_Cactus"), TEXT("SM_Rock_Sand"),
		TEXT("SM_Wall_Ice"), TEXT("SM_Cracked_Ice"), TEXT("SM_Cracked_Ice_Hit"), TEXT("SM_Wall_Snow"), TEXT("SM_Tree_Pine"), TEXT("SM_Rock_Snow"),
		TEXT("SM_Grass"), TEXT("SM_Flowers"), TEXT("SM_Pebbles_Grey"), TEXT("SM_DryGrass"), TEXT("SM_Pebbles_Sand"), TEXT("SM_SnowLumps"), TEXT("SM_Pebbles_Snow") })
	{
		TestNotNull(Name, Data.Mesh(Name));
	}
	for (const TCHAR* Name : { TEXT("M_Toon"), TEXT("M_Tank"), TEXT("M_Flat"), TEXT("M_Floor"), TEXT("M_Ground"), TEXT("M_Water"), TEXT("M_Puff"), TEXT("M_Shield"), TEXT("M_Sky") })
	{
		TestNotNull(Name, Data.Material(Name));
	}
	for (const TCHAR* Name : { TEXT("Shot"), TEXT("ShotHeavy"), TEXT("ShotLight"), TEXT("Hit"), TEXT("HitWall"), TEXT("Boom"), TEXT("TankDestroyed"), TEXT("ShieldHit"),
		TEXT("Emp"), TEXT("Smoke"), TEXT("Dig"), TEXT("Rustle"), TEXT("Overdrive"), TEXT("Mine"), TEXT("Defuse"), TEXT("Reflector"), TEXT("Reflect"), TEXT("Charge"),
		TEXT("Flame"), TEXT("Whistle"), TEXT("Overheat"), TEXT("Empty"), TEXT("Crush"), TEXT("Break"), TEXT("Bounce"), TEXT("Pickup"), TEXT("Engine"), TEXT("Beep"), TEXT("Go"), TEXT("Click"), TEXT("Victory"), TEXT("RoundOver") })
	{
		TestNotNull(Name, Data.Sound(Name));
	}
	for (const TCHAR* Name : { TEXT("Back"), TEXT("Check"), TEXT("Chevron"), TEXT("Crown"), TEXT("Dots"), TEXT("Fire"), TEXT("Flag"), TEXT("Gear"), TEXT("Globe"),
		TEXT("GunLeft"), TEXT("GunRight"), TEXT("Left"), TEXT("Menu"), TEXT("Pencil"), TEXT("Pointer"), TEXT("Range"), TEXT("Refresh"), TEXT("Right"), TEXT("Robot"),
		TEXT("Size"), TEXT("Skull"), TEXT("Tank"), TEXT("Wifi"), TEXT("Crush"), TEXT("Feather"), TEXT("Hammer"), TEXT("Blast"), TEXT("Pierce"), TEXT("Bounce"),
		TEXT("Hill"), TEXT("ShellSpeed"), TEXT("Spin"), TEXT("Swap"), TEXT("Paint"), TEXT("Eye"), TEXT("FireRate") })
	{
		TestNotNull(Name, Data.Icon(Name));
	}
	for (const TCHAR* Name : { TEXT("Title"), TEXT("Logo"), TEXT("Wheel") })
	{
		TestNotNull(Name, Data.BrandPicture(Name)->GetResourceObject());
	}
	const auto CheckAbility = [&](const FToonAbilityInfo& Info)
	{
		TestNotNull(Info.Icon, Data.Icon(Info.Icon));
		TestFalse(FString(Info.Icon) + TEXT(" has a name"), Info.Name.IsEmpty());
		TestTrue(FString(Info.Icon) + TEXT(" is explained in two short lines"), Info.Hint.ToString().Len() > 10 && Info.Hint.ToString().Len() < 58);
	};
	for (int32 Index = 0; Index < int32(EToonPassive::Count); ++Index)
	{
		CheckAbility(UToonData::Describe(EToonPassive(Index)));
	}
	for (int32 Index = 0; Index < int32(EToonActive::Count); ++Index)
	{
		CheckAbility(UToonData::Describe(EToonActive(Index)));
	}
	for (int32 Index = 0; Index < UToonData::SkinCount; ++Index)
	{
		TestNotNull(TEXT("camouflage"), Data.SkinPicture(Index)->GetResourceObject());
	}
	for (int32 Index = 0; Index < Data.GetTanks().Num(); ++Index)
	{
		TestNotNull(TEXT("tank picture"), Data.TankPicture(Index)->GetResourceObject());
	}
	TSet<FColor> Colors;
	for (int32 Index = 0; Index < UToonData::ColorCount; ++Index)
	{
		Colors.Add(UToonData::PlayerColor(Index).ToFColor(true));
	}
	TestTrue(TEXT("more colours than players, all different"), Colors.Num() == UToonData::ColorCount && Colors.Num() > ToonRules::MaxPlayers);
	for (int32 Index = 0; Index < int32(EToonPickupType::Count); ++Index)
	{
		const EToonPickupType Type = EToonPickupType(Index);
		TestNotNull(UToonData::PickupKey(Type), Data.Mesh(FString::Printf(TEXT("SM_Pickup_%s"), UToonData::PickupKey(Type))));
		TestNotNull(UToonData::PickupKey(Type), Data.Icon(UToonData::PickupKey(Type)));
		TestFalse(TEXT("pickup has a name"), UToonData::PickupName(Type).IsEmpty());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonPictures, "ToonTanks.Content.EveryArenaHasAPicture", TestFlags)
bool FToonPictures::RunTest(const FString&)
{
	for (const FToonArenaRow& Arena : UToonData::Get().GetArenas())
	{
		FIntPoint Size;
		const TArray<FColor> Pixels = ToonArenaPicture::PaintPixels(Arena, Size);
		TestEqual(Arena.DisplayName.ToString() + TEXT(": twelve pixels per cell"), Size, FIntPoint(Arena.Layout.IsEmpty() ? 0 : Arena.Layout[0].Len(), Arena.Layout.Num()) * ToonArenaPicture::CellPixels);
		TSet<FColor> Colors(Pixels);
		TestTrue(FString::Printf(TEXT("%s: %d colours, so there is something on it"), *Arena.DisplayName.ToString(), Colors.Num()), Colors.Num() > 100);
	}
	FIntPoint Size;
	TestTrue(TEXT("no picture of an arena that cannot be played"), ToonArenaPicture::PaintPixels(FToonArenaRow(), Size).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonNames, "ToonTanks.Profile.NamesAreCleaned", TestFlags)
bool FToonNames::RunTest(const FString&)
{
	TestEqual(TEXT("trimmed"), UToonGameInstance::CleanName(TEXT("  Ahmed  ")), FString(TEXT("Ahmed")));
	TestEqual(TEXT("inner spaces collapse"), UToonGameInstance::CleanName(TEXT("Tank \t\n  Boss")), FString(TEXT("Tank Boss")));
	TestEqual(TEXT("empty gets a default"), UToonGameInstance::CleanName(TEXT(" \n ")), FString(TEXT("Player")));
	TestTrue(TEXT("long names are cut"), UToonGameInstance::CleanName(TEXT("ABCDEFGHIJKLMNOPQRSTUVWXYZ")).Len() == ToonRules::MaxNameLength);
	TestEqual(TEXT("a phone's name fits"), UToonGameInstance::ShortenName(TEXT("Redmi Note 13 Pro")), FString(TEXT("Redmi Note 13")));
	TestEqual(TEXT("no half words"), UToonGameInstance::ShortenName(TEXT("Samsung Galaxy S24")), FString(TEXT("Samsung Galaxy")));
	TestEqual(TEXT("nor here"), UToonGameInstance::ShortenName(TEXT("Omar's Xperia Phone")), FString(TEXT("Omar's Xperia")));
	TestEqual(TEXT("a short one stays"), UToonGameInstance::ShortenName(TEXT("Pixel 8")), FString(TEXT("Pixel 8")));
	TestTrue(TEXT("no name, no default"), UToonGameInstance::ShortenName(TEXT("  ")).IsEmpty());
	TestEqual(TEXT("Arabic is kept"), UToonGameInstance::CleanName(TEXT("\u0623\u062D\u0645\u062F")), FString(TEXT("\u0623\u062D\u0645\u062F")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonLanPackets, "ToonTanks.Lan.PacketsSurviveTheTrip", TestFlags)
bool FToonLanPackets::RunTest(const FString&)
{
	FToonLanAdvert Sent;
	Sent.MatchId = 0xDEADBEEF;
	Sent.GamePort = 7779;
	Sent.Players = 3;
	Sent.MaxPlayers = 10;
	Sent.bFighting = true;
	Sent.HostName = TEXT("\u0623\u062D\u0645\u062F & friends");
	Sent.ArenaName = TEXT("Frosty Lake");

	uint32 Nonce = 0;
	TestTrue(TEXT("query"), ToonLanProtocol::ReadQuery(ToonLanProtocol::MakeQuery(77), Nonce));
	TestEqual(TEXT("query nonce"), Nonce, 77u);

	const TArray<uint8> Packet = ToonLanProtocol::MakeReply(78, Sent);
	TestTrue(TEXT("small enough for one packet"), Packet.Num() <= ToonLanProtocol::MaxPacketSize);

	FToonLanAdvert Got;
	TestTrue(TEXT("reply"), ToonLanProtocol::ReadReply(Packet, Nonce, Got));
	TestEqual(TEXT("reply nonce"), Nonce, 78u);
	TestEqual(TEXT("match id"), Got.MatchId, Sent.MatchId);
	TestEqual(TEXT("port"), int32(Got.GamePort), 7779);
	TestEqual(TEXT("players"), int32(Got.Players), 3);
	TestEqual(TEXT("max players"), int32(Got.MaxPlayers), 10);
	TestTrue(TEXT("fighting"), Got.bFighting);
	TestEqual(TEXT("host"), Got.HostName, Sent.HostName);
	TestEqual(TEXT("arena"), Got.ArenaName, Sent.ArenaName);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonPcName, "ToonTanks.Online.PcNameStaysPrivate", TestFlags)
bool FToonPcName::RunTest(const FString&)
{
	// Unreal would send the name of the PC to everyone in a match
	if (TestTrue(TEXT("LocalPlayerClassName in DefaultEngine.ini"), GEngine->LocalPlayerClass && GEngine->LocalPlayerClass->IsChildOf<UToonLocalPlayer>()))
	{
		const ULocalPlayer* Player = NewObject<ULocalPlayer>(GEngine, GEngine->LocalPlayerClass);
		TestTrue(TEXT("no name"), Player->GetNickname().IsEmpty());
		TestFalse(TEXT("no id"), Player->GetPreferredUniqueNetId().IsValid());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonLanGarbage, "ToonTanks.Lan.GarbageIsIgnored", TestFlags)
bool FToonLanGarbage::RunTest(const FString&)
{
	FToonLanAdvert Advert;
	Advert.HostName = TEXT("Somebody with a long name");
	const TArray<uint8> Good = ToonLanProtocol::MakeReply(5, Advert);

	uint32 Nonce = 0;
	FToonLanAdvert Out;
	for (int32 Length = 0; Length < Good.Num(); ++Length)
	{
		TestFalse(TEXT("cut-off packet"), ToonLanProtocol::ReadReply(MakeArrayView(Good.GetData(), Length), Nonce, Out));
	}
	TestFalse(TEXT("a query is not a reply"), ToonLanProtocol::ReadReply(ToonLanProtocol::MakeQuery(5), Nonce, Out));

	// Random bytes must never crash or read past the end.
	FRandomStream Random(12345);
	int32 Accepted = 0;
	for (int32 Round = 0; Round < 20000; ++Round)
	{
		TArray<uint8> Junk;
		Junk.SetNumUninitialized(Random.RandRange(0, ToonLanProtocol::MaxPacketSize));
		for (uint8& Byte : Junk)
		{
			Byte = uint8(Random.RandRange(0, 255));
		}
		if (Round % 2)
		{
			// Same again with a correct start, so the later fields are reached too.
			for (int32 Index = 0; Index < FMath::Min(6, Junk.Num()); ++Index)
			{
				Junk[Index] = Good[Index];
			}
		}
		Accepted += ToonLanProtocol::ReadReply(Junk, Nonce, Out) && (Round % 2) == 0 ? 1 : 0;
	}
	TestEqual(TEXT("random packets accepted"), Accepted, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonLanDiscovery, "ToonTanks.Lan.AHostIsFoundAndForgotten", TestFlags)
bool FToonLanDiscovery::RunTest(const FString&)
{
	// Real sockets, on ports the game itself does not use.
	constexpr int32 Port = 27787;
	FToonLanBeacon Host, Phone;
	Host.Advert.GamePort = 7777;
	Host.Advert.MaxPlayers = 10;
	Host.Advert.Players = 1;
	Host.Advert.HostName = TEXT("Test Host");
	if (!TestTrue(TEXT("host opens a port"), Host.StartHosting(Port)) || !TestTrue(TEXT("phone starts looking"), Phone.StartSearching(Port)))
	{
		return false;
	}

	const auto RunFor = [&](double Seconds, TFunctionRef<bool()> Done)
	{
		const double End = FPlatformTime::Seconds() + Seconds;
		while (FPlatformTime::Seconds() < End && !Done())
		{
			Host.Tick(FPlatformTime::Seconds());
			Phone.Tick(FPlatformTime::Seconds());
			FPlatformProcess::Sleep(0.01f);
		}
	};

	RunFor(3., [&] { return Phone.GetListings().Num() > 0; });
	if (TestEqual(TEXT("found once"), Phone.GetListings().Num(), 1))
	{
		TestEqual(TEXT("name"), Phone.GetListings()[0].HostName, FString(TEXT("Test Host")));
		TestTrue(TEXT("address has the game port"), Phone.GetListings()[0].Address.EndsWith(TEXT(":7777")));
	}

	Host.Advert.Players = 5;
	RunFor(3., [&] { return Phone.GetListings().Num() > 0 && Phone.GetListings()[0].Players == 5; });
	TestTrue(TEXT("changes arrive, still one row"), Phone.GetListings().Num() == 1 && Phone.GetListings()[0].Players == 5);

	Host.StopHosting();
	RunFor(8., [&] { return Phone.GetListings().IsEmpty(); });
	TestTrue(TEXT("gone when the host is gone"), Phone.GetListings().IsEmpty());
	return true;
}

#endif
