// One against one: every tank against every other one, two equal bots alone in an arena. It measures and never fails, and it takes
// minutes. So it is not one of the rule tests. Tools\test_balance.ps1 -Duels runs it and prints who beats whom.
//
//   -ToonRounds=10        how often each pair fights
//   -ToonBotLevel=hard    easy, normal or hard bots
//   -ToonTank=3           only the fights of this tank, counted from 0

#include "Tests/ToonTestMatch.h"
#include "ToonTanks.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FToonDuels, "ToonBalance.Duels", EAutomationTestFlags::EditorContext | EAutomationTestFlags::PerfFilter)

void FToonDuels::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	// Numbers instead of names: the editor asks for this list when it starts, long before anybody needs the table with the tanks.
	constexpr int32 TankCount = 10;
	for (int32 First = 0; First < TankCount; ++First)
	{
		for (int32 Second = First + 1; Second < TankCount; ++Second)
		{
			OutBeautifiedNames.Add(FString::Printf(TEXT("%d against %d"), First, Second));
			OutTestCommands.Add(FString::Printf(TEXT("%d %d"), First, Second));
		}
	}
}

bool FToonDuels::RunTest(const FString& Parameters)
{
	const TArray<FToonTankRow>& Tanks = UToonData::Get().GetTanks();
	FString First, Second;
	Parameters.Split(TEXT(" "), &First, &Second);
	const int32 Pair[2] = { FCString::Atoi(*First), FCString::Atoi(*Second) };
	if (!TestTrue(TEXT("both tanks exist"), Tanks.IsValidIndex(Pair[0]) && Tanks.IsValidIndex(Pair[1])))
	{
		return false;
	}
	int32 Only = INDEX_NONE;
	if (FParse::Value(FCommandLine::Get(), TEXT("ToonTank="), Only) && Only != Pair[0] && Only != Pair[1])
	{
		return true;
	}
	int32 Rounds = 5;
	FString Level;
	FParse::Value(FCommandLine::Get(), TEXT("ToonRounds="), Rounds);
	FParse::Value(FCommandLine::Get(), TEXT("ToonBotLevel="), Level);

	FMath::RandInit(int32(FPlatformTime::Cycles()));
	FToonTestMatch Match(2);
	Match.Mode->SetBotLevel(Level == TEXT("hard") ? EToonBotLevel::Hard : Level == TEXT("easy") ? EToonBotLevel::Easy : EToonBotLevel::Normal);

	int32 Wins[2] = {};
	int32 Draws = 0;
	float Seconds = 0.f;
	for (int32 Round = 0; Round < Rounds; ++Round)
	{
		// Another arena every time, and both take turns in being the first in the list.
		Match.Mode->SetArena(Round);
		const TArray<AToonPlayerState*> Bots = Match.State->GetPlayers();
		const int32 Swap = Round % 2;
		Bots[0]->SetTankIndex(Pair[Swap]);
		Bots[1]->SetTankIndex(Pair[1 - Swap]);
		if (!TestTrue(TEXT("fight"), Match.Fight()))
		{
			return false;
		}

		constexpr float Frame = 1.f / 30.f;
		float Time = 0.f;
		for (; Time < 300.f && Match.State->GetPhase() == EToonPhase::Fighting; Time += Frame)
		{
			++GFrameCounter;
			Match.World->Tick(LEVELTICK_All, Frame);
		}
		Seconds += Time / Rounds;

		if (Match.State->GetPhase() != EToonPhase::Results || Match.State->IsDraw())
		{
			++Draws;
		}
		else
		{
			++Wins[Bots[0]->GetPlacement() == 1 ? Swap : 1 - Swap];
		}
		Match.Mode->ReturnToLobby();
	}
	UE_LOG(LogToon, Display, TEXT("[Duel] %s %d - %d %s, draws %d, seconds %.0f"),
		*Tanks[Pair[0]].DisplayName.ToString(), Wins[0], Wins[1], *Tanks[Pair[1]].DisplayName.ToString(), Draws, Seconds);
	return true;
}

#endif
