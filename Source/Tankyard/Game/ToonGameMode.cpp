#include "Game/ToonGameMode.h"

#include "Arena/ToonArena.h"
#include "Arena/ToonPickup.h"
#include "Core/ToonData.h"
#include "Core/ToonGameInstance.h"
#include "Core/ToonSaveGame.h"
#include "Core/ToonSettings.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/ToonBotController.h"
#include "Game/ToonGameState.h"
#include "Game/ToonPlayerController.h"
#include "Game/ToonPlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Online/ToonSessionSubsystem.h"
#include "Tank/ToonMine.h"
#include "Tank/ToonShell.h"
#include "Tank/ToonSmoke.h"
#include "Tank/ToonStrike.h"
#include "Tank/ToonTank.h"
#include "Tankyard.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonGameMode)

#define LOCTEXT_NAMESPACE "Toon"

AToonGameMode::AToonGameMode()
{
	PrimaryActorTick.bCanEverTick = true;

	GameStateClass = AToonGameState::StaticClass();
	PlayerStateClass = AToonPlayerState::StaticClass();
	PlayerControllerClass = AToonPlayerController::StaticClass();
	DefaultPawnClass = nullptr;
	SpectatorClass = nullptr;

	TankClass = AToonTank::StaticClass();
	PickupClass = AToonPickup::StaticClass();
}

AToonGameState* AToonGameMode::State() const
{
	return GetGameState<AToonGameState>();
}

void AToonGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	StartingBots = UGameplayStatics::GetIntOption(Options, TEXT("Bots"), 0);
}

void AToonGameMode::StartPlay()
{
	Super::StartPlay();

	Arena = AToonArena::Find(GetWorld());
	if (!Arena)
	{
		UE_LOG(LogToon, Error, TEXT("This map has no ToonArena actor."));
		Arena = GetWorld()->SpawnActor<AToonArena>();
	}
	if (const UToonGameInstance* Game = GetGameInstance<UToonGameInstance>())
	{
		BotLevel = Game->GetProfile().BotLevel;
		SetMatchSeconds(Game->GetProfile().MatchSeconds);
		SetRespawnSeconds(Game->GetProfile().RespawnSeconds);
		SetResources(Game->GetProfile().Resources);
	}
	SetArena(FMath::RandRange(0, UToonData::Get().GetArenas().Num() - 1));
	SetBotCount(StartingBots);
}

// ---------------------------------------------------------------------------------------------
// People coming and going
// ---------------------------------------------------------------------------------------------

void AToonGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	if (ErrorMessage.IsEmpty() && GetNumPlayers() >= ToonRules::MaxPlayers)
	{
		ErrorMessage = LOCTEXT("MatchFull", "That match is full.").ToString();
	}
}

void AToonGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);

	if (AToonPlayerState* Player = NewPlayer->GetPlayerState<AToonPlayerState>())
	{
		// A person always gets a seat. Bots make room.
		if (GetNumPlayers() + Bots.Num() > ToonRules::MaxPlayers)
		{
			SetBotCount(Bots.Num() - 1);
		}
		// Unreal starts everybody off with a name made from the device's. Nobody else should see that.
		Player->SetPlayerName(MakeUniqueName(TEXT("Player"), Player));
		Player->SetColorIndex(FindFreeColor());
		Player->SetTeam(GetSmallerTeam(Player));
		Player->SetMatchHost(NewPlayer->IsLocalController());
		EvenOutTeams();
	}
	bPublishSoon = true;
}

void AToonGameMode::Logout(AController* Exiting)
{
	// When a connection breaks, the engine has already taken the tank away. So this asks the player and not the tank.
	const EToonPhase Phase = State() ? State()->GetPhase() : EToonPhase::Lobby;
	AToonPlayerState* Player = Exiting ? Exiting->GetPlayerState<AToonPlayerState>() : nullptr;
	if (Player && Player->IsInRound() && (Phase == EToonPhase::Countdown || Phase == EToonPhase::Fighting))
	{
		if (Player->IsAlive())
		{
			KnockOut(*Player, nullptr, EToonWeapon::Zone);
		}
		if (State()->HasRespawns())
		{
			State()->KeepPoints(Player->GetTeam(), Player->GetPoints());
			Player->LeaveRound(); // no new tank for somebody who is gone
			bCheckForWinner = true;
		}
	}
	if (AToonTank* Tank = Exiting ? Cast<AToonTank>(Exiting->GetPawn()) : nullptr; Tank && !Tank->IsDead())
	{
		Tank->Destroy();
	}
	Super::Logout(Exiting);
	bPublishSoon = true;
}

int32 AToonGameMode::FindFreeColor() const
{
	uint32 Taken = 0;
	for (const AToonPlayerState* Player : State()->GetPlayers())
	{
		Taken |= Player->HasColor() ? 1u << Player->GetColorIndex() : 0u;
	}
	for (int32 Index = 0; Index < UToonData::ColorCount; ++Index)
	{
		if (!(Taken & (1u << Index)))
		{
			return Index;
		}
	}
	return 0;
}

FString AToonGameMode::MakeUniqueName(const FString& Wanted, const APlayerState* For) const
{
	const FString Base = UToonGameInstance::CleanName(Wanted);
	FString Name = Base;
	for (int32 Number = 2; Number < 20; ++Number)
	{
		const bool bTaken = State()->GetPlayers().ContainsByPredicate([&Name, For](const AToonPlayerState* Player)
		{
			return Player != For && Player->GetPlayerName().Equals(Name, ESearchCase::IgnoreCase);
		});
		if (!bTaken)
		{
			break;
		}
		Name = FString::Printf(TEXT("%s %d"), *Base.Left(ToonRules::MaxNameLength - 3), Number);
	}
	return Name;
}

void AToonGameMode::SetPlayerProfile(AController* Player, const FString& Name, int32 TankIndex, int32 ColorIndex, int32 SkinIndex)
{
	if (AToonPlayerState* PlayerState = Player ? Player->GetPlayerState<AToonPlayerState>() : nullptr)
	{
		PlayerState->SetPlayerName(MakeUniqueName(Name, PlayerState));
		SetPlayerTank(Player, TankIndex);
		SetPlayerLook(Player, ColorIndex, SkinIndex);
		bPublishSoon = true;
	}
}

void AToonGameMode::SetPlayerTank(AController* Player, int32 TankIndex)
{
	AToonPlayerState* PlayerState = Player ? Player->GetPlayerState<AToonPlayerState>() : nullptr;
	if (PlayerState && !PlayerState->IsInRound() && UToonData::Get().GetTanks().IsValidIndex(TankIndex))
	{
		PlayerState->SetTankIndex(TankIndex);
	}
}

void AToonGameMode::SetPlayerLook(AController* Player, int32 ColorIndex, int32 SkinIndex)
{
	AToonPlayerState* PlayerState = Player ? Player->GetPlayerState<AToonPlayerState>() : nullptr;
	if (!PlayerState || PlayerState->IsInRound())
	{
		return;
	}
	if (SkinIndex >= 0 && SkinIndex < UToonData::SkinCount)
	{
		PlayerState->SetSkinIndex(SkinIndex);
	}

	const int32 Old = PlayerState->GetColorIndex();
	if (ColorIndex < 0 || ColorIndex >= UToonData::ColorCount || ColorIndex == Old)
	{
		return;
	}
	for (AToonPlayerState* Other : State()->GetPlayers())
	{
		if (Other != PlayerState && Other->HasColor() && Other->GetColorIndex() == ColorIndex)
		{
			if (!Other->IsABot() || Other->IsInRound())
			{
				return;
			}
			Other->SetColorIndex(Old);
		}
	}
	PlayerState->SetColorIndex(ColorIndex);
}

void AToonGameMode::SetPlayerReady(AController* Player, bool bReady)
{
	if (AToonPlayerState* PlayerState = Player ? Player->GetPlayerState<AToonPlayerState>() : nullptr)
	{
		PlayerState->SetReady(bReady);
	}
}

// ---------------------------------------------------------------------------------------------
// Lobby
// ---------------------------------------------------------------------------------------------

void AToonGameMode::SetArena(int32 ArenaIndex)
{
	if (State()->GetPhase() != EToonPhase::Lobby)
	{
		return;
	}
	const int32 Count = UToonData::Get().GetArenas().Num();
	State()->SetArenaIndex((ArenaIndex % Count + Count) % Count);
	bPublishSoon = true;
}

// ---------------------------------------------------------------------------------------------
// Teams
// ---------------------------------------------------------------------------------------------

void AToonGameMode::SetMode(EToonMode Mode)
{
	if (State()->GetPhase() != EToonPhase::Lobby || State()->GetMode() == Mode)
	{
		return;
	}
	int32 Next = 0;
	for (AToonPlayerState* Player : State()->GetPlayers())
	{
		Player->SetTeam(Next++ % 2 ? EToonTeam::Red : EToonTeam::Blue);
	}
	State()->SetMode(Mode);
	bPublishSoon = true;
}

void AToonGameMode::SetMatchSeconds(int32 Seconds)
{
	if (State()->GetPhase() != EToonPhase::Lobby)
	{
		return;
	}
	State()->SetMatchSeconds(FMath::Clamp(Seconds, 10, 3600));
	if (UToonGameInstance* Game = GetGameInstance<UToonGameInstance>(); Game && Game->GetProfile().MatchSeconds != State()->GetMatchSeconds())
	{
		Game->EditProfile().MatchSeconds = State()->GetMatchSeconds();
		Game->SaveProfile();
	}
}

void AToonGameMode::SetRespawnSeconds(int32 Seconds)
{
	if (State()->GetPhase() != EToonPhase::Lobby)
	{
		return;
	}
	State()->SetRespawnSeconds(FMath::Clamp(Seconds, 1, 60));
	if (UToonGameInstance* Game = GetGameInstance<UToonGameInstance>(); Game && Game->GetProfile().RespawnSeconds != State()->GetRespawnSeconds())
	{
		Game->EditProfile().RespawnSeconds = State()->GetRespawnSeconds();
		Game->SaveProfile();
	}
}

void AToonGameMode::SetResources(EToonResources Resources)
{
	if (State()->GetPhase() != EToonPhase::Lobby)
	{
		return;
	}
	State()->SetResources(Resources);
	if (UToonGameInstance* Game = GetGameInstance<UToonGameInstance>(); Game && Game->GetProfile().Resources != Resources)
	{
		Game->EditProfile().Resources = Resources;
		Game->SaveProfile();
	}
}

void AToonGameMode::SwitchTeam(AController* Player)
{
	AToonPlayerState* PlayerState = Player ? Player->GetPlayerState<AToonPlayerState>() : nullptr;
	if (!PlayerState || !State()->IsTeamMatch() || State()->GetPhase() != EToonPhase::Lobby)
	{
		return;
	}
	const EToonTeam Wanted = PlayerState->GetTeam() == EToonTeam::Blue ? EToonTeam::Red : EToonTeam::Blue;
	int32 People = 0;
	for (const AToonPlayerState* Other : State()->GetPlayers())
	{
		People += Other->GetTeam() == Wanted && !Other->IsABot() ? 1 : 0;
	}
	if (People < ToonRules::MaxPlayers / 2)
	{
		PlayerState->SetTeam(Wanted);
		EvenOutTeams(); // a bot takes the free seat
	}
}

EToonTeam AToonGameMode::GetSmallerTeam(const AToonPlayerState* NotCounting) const
{
	int32 Blue = 0;
	int32 Red = 0;
	for (const AToonPlayerState* Player : State()->GetPlayers())
	{
		Blue += Player != NotCounting && Player->GetTeam() == EToonTeam::Blue ? 1 : 0;
		Red += Player != NotCounting && Player->GetTeam() == EToonTeam::Red ? 1 : 0;
	}
	return Red < Blue ? EToonTeam::Red : EToonTeam::Blue;
}

void AToonGameMode::EvenOutTeams()
{
	if (State()->GetPhase() != EToonPhase::Lobby)
	{
		return;
	}
	for (const AToonBotController* Bot : Bots)
	{
		if (AToonPlayerState* Player = Bot ? Bot->GetPlayerState<AToonPlayerState>() : nullptr)
		{
			const EToonTeam Smaller = GetSmallerTeam(Player);
			if (Player->GetTeam() != Smaller)
			{
				Player->SetTeam(Smaller);
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Bots
// ---------------------------------------------------------------------------------------------

int32 AToonGameMode::PickBotTank(const AToonPlayerState* For) const
{
	TArray<int32> Drivers;
	Drivers.SetNumZeroed(UToonData::Get().GetTanks().Num());
	for (const AToonPlayerState* Player : State()->GetPlayers())
	{
		if (Player != For && Drivers.IsValidIndex(Player->GetTankIndex()))
		{
			++Drivers[Player->GetTankIndex()];
		}
	}
	const int32 Fewest = FMath::Min(Drivers);
	TArray<int32> Free;
	for (int32 Index = 0; Index < Drivers.Num(); ++Index)
	{
		if (Drivers[Index] == Fewest)
		{
			Free.Add(Index);
		}
	}
	return Free[FMath::RandRange(0, Free.Num() - 1)];
}

void AToonGameMode::SetBotLevel(EToonBotLevel Level)
{
	BotLevel = Level;
	if (UToonGameInstance* Game = GetGameInstance<UToonGameInstance>())
	{
		Game->EditProfile().BotLevel = Level;
		Game->SaveProfile();
	}
}

void AToonGameMode::SetBotCount(int32 Count)
{
	if (State()->GetPhase() != EToonPhase::Lobby)
	{
		return;
	}
	static const TCHAR* Names[] = { TEXT("Rusty"), TEXT("Pickles"), TEXT("Diesel"), TEXT("Waffles"), TEXT("Gizmo"), TEXT("Turbo"), TEXT("Biscuit"), TEXT("Sprocket"), TEXT("Noodle"), TEXT("Bolt") };

	Count = FMath::Clamp(Count, 0, ToonRules::MaxPlayers - FMath::Max(1, GetNumPlayers()));
	while (Bots.Num() > Count)
	{
		if (AToonBotController* Bot = Bots.Pop())
		{
			Bot->Destroy();
		}
	}
	while (Bots.Num() < Count)
	{
		AToonBotController* Bot = GetWorld()->SpawnActor<AToonBotController>();
		if (!Bot)
		{
			break;
		}
		if (AToonPlayerState* Player = Bot->GetPlayerState<AToonPlayerState>())
		{
			Player->SetIsABot(true);
			Player->SetPlayerName(MakeUniqueName(Names[Bots.Num() % UE_ARRAY_COUNT(Names)], Player));
			Player->SetTankIndex(PickBotTank(Player));
			Player->SetColorIndex(FindFreeColor());
			Player->SetSkinIndex(FMath::RandRange(0, UToonData::SkinCount - 1));
			Player->SetTeam(GetSmallerTeam(Player));
			Player->SetReady(true);
		}
		Bots.Add(Bot);
	}
	EvenOutTeams();
	bPublishSoon = true;
	State()->NotifyChanged();
}

bool AToonGameMode::CanStart(FText* OutReason) const
{
	const auto Refuse = [OutReason](const FText& Reason)
	{
		if (OutReason)
		{
			*OutReason = Reason;
		}
		return false;
	};

	if (State()->GetPhase() != EToonPhase::Lobby)
	{
		return Refuse(FText::GetEmpty());
	}

	int32 Total = 0;
	int32 Waiting = 0;
	int32 Blue = 0;
	for (const AToonPlayerState* Player : State()->GetPlayers())
	{
		++Total;
		Waiting += !Player->IsReady() && !Player->IsMatchHost() ? 1 : 0;
		Blue += Player->GetTeam() == EToonTeam::Blue ? 1 : 0;
	}
	if (Total < 2)
	{
		return Refuse(LOCTEXT("NeedPlayers", "Wait for a friend or add a bot"));
	}
	if (State()->IsTeamMatch() && (Blue == 0 || Blue == Total))
	{
		return Refuse(LOCTEXT("NeedTeams", "Both teams need a tank"));
	}
	if (Waiting > 0)
	{
		return Refuse(FText::Format(LOCTEXT("NeedReady", "Waiting for {0} {0}|plural(one=player,other=players)"), Waiting));
	}
	return true;
}

TArray<int32> AToonGameMode::PickSpawns(int32 Count) const
{
	const int32 Available = Arena->GetGrid().Spawns.Num();
	TArray<int32> Picked;
	Picked.Add(FMath::RandRange(0, FMath::Max(0, Available - 1)));
	while (Picked.Num() < Count)
	{
		int32 Best = INDEX_NONE;
		double BestGap = -1.;
		for (int32 Index = 0; Index < Available; ++Index)
		{
			double Gap = MAX_dbl;
			for (const int32 Other : Picked)
			{
				Gap = FMath::Min(Gap, FVector::DistSquared2D(Arena->GetSpawnLocation(Index), Arena->GetSpawnLocation(Other)));
			}
			if (!Picked.Contains(Index) && Gap > BestGap)
			{
				Best = Index;
				BestGap = Gap;
			}
		}
		Picked.Add(Best == INDEX_NONE ? Picked.Num() : Best);
	}
	// Nobody gets the "first pick" corner every time.
	for (int32 Index = Picked.Num() - 1; Index > 0; --Index)
	{
		Picked.Swap(Index, FMath::RandRange(0, Index));
	}
	return Picked;
}

TArray<int32> AToonGameMode::PickSpawns(const TArray<AController*>& Drivers) const
{
	if (!State()->IsTeamMatch())
	{
		return PickSpawns(Drivers.Num());
	}

	// From left to right. Blue fills up from the left, red from the right.
	TArray<int32> FromLeft;
	for (int32 Index = 0; Index < Arena->GetGrid().Spawns.Num(); ++Index)
	{
		FromLeft.Add(Index);
	}
	FromLeft.StableSort([this](int32 A, int32 B) { return Arena->GetSpawnLocation(A).Y < Arena->GetSpawnLocation(B).Y; });

	TArray<int32> Result;
	int32 Left = 0;
	int32 Right = FromLeft.Num() - 1;
	for (const AController* Driver : Drivers)
	{
		const bool bBlue = Driver->GetPlayerState<AToonPlayerState>()->GetTeam() == EToonTeam::Blue;
		const int32 Place = bBlue ? Left++ : Right--;
		Result.Add(FromLeft[FMath::Clamp(Place, 0, FromLeft.Num() - 1)]);
	}
	return Result;
}

void AToonGameMode::StartRound()
{
	if (!CanStart())
	{
		return;
	}
	ClearField();

	TArray<AController*> Drivers;
	for (FConstControllerIterator It = GetWorld()->GetControllerIterator(); It; ++It)
	{
		AController* Controller = It->Get();
		if (Controller && Controller->GetPlayerState<AToonPlayerState>())
		{
			Drivers.Add(Controller);
		}
	}

	for (int32 Index = Drivers.Num() - 1; Index > 0; --Index)
	{
		Drivers.Swap(Index, FMath::RandRange(0, Index)); // nobody starts in the same corner every time
	}
	const TArray<int32> Spawns = PickSpawns(Drivers);
	for (int32 Index = 0; Index < Drivers.Num(); ++Index)
	{
		AToonPlayerState* Player = Drivers[Index]->GetPlayerState<AToonPlayerState>();
		Player->StartRound();
		if (State()->IsArmsRace())
		{
			Player->SetTankOrder(ShuffleTanks());
		}
		SpawnTank(Drivers[Index], Spawns[Index]);
	}
	for (int32 Count = CountWantedPickups(); Count > 0; --Count)
	{
		DropPickup();
	}
	PickupDelay = UToonSettings::Get().PickupDelaySeconds;

	bCheckForWinner = false;
	State()->SetDraw(false);
	State()->SetWinningTeam(EToonTeam::None);
	State()->ForgetKeptPoints();
	State()->SetPhase(EToonPhase::Countdown, UToonSettings::Get().CountdownSeconds);
	Publish();
	UE_LOG(LogToon, Log, TEXT("Round started with %d tanks"), Drivers.Num());
}

void AToonGameMode::SpawnTank(AController* Driver, int32 SpawnIndex)
{
	const AToonPlayerState* Player = Driver->GetPlayerState<AToonPlayerState>();
	const FTransform Place(FRotator::ZeroRotator, Arena->GetSpawnLocation(SpawnIndex));

	AToonTank* Tank = GetWorld()->SpawnActorDeferred<AToonTank>(TankClass, Place, Driver, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Tank)
	{
		return;
	}
	Tank->Setup(Player->GetTankIndex(), Player->GetColorIndex(), Player->GetSkinIndex(), State()->IsTeamMatch() ? Player->GetTeam() : EToonTeam::None, State()->GetResourceShare());
	Tank->FinishSpawning(Place);
	Driver->Possess(Tank);

	const FRotator Aim(0.f, AToonArena::GetSpawnYaw(Place.GetLocation()), 0.f);
	Driver->SetControlRotation(Aim);
	if (APlayerController* Person = Cast<APlayerController>(Driver))
	{
		Person->ClientSetRotation(Aim);
	}
}

int32 AToonGameMode::PickRespawn(const AToonPlayerState& For) const
{
	constexpr double FriendCounts = 4.; // a friend may be four times as close as an enemy
	int32 Best = 0;
	double BestGap = -1.;
	for (int32 Index = 0; Index < Arena->GetGrid().Spawns.Num(); ++Index)
	{
		double Gap = 20000.;
		for (TActorIterator<AToonTank> It(GetWorld()); It; ++It)
		{
			if (!It->IsDead())
			{
				const double Away = FVector::Dist2D(Arena->GetSpawnLocation(Index), It->GetActorLocation());
				Gap = FMath::Min(Gap, State()->AreFriends(&For, It->GetPlayerState()) ? Away * FriendCounts : Away);
			}
		}
		// Not always the very best one. Otherwise people could guess it and wait there.
		Gap *= FMath::FRandRange(0.8, 1.);
		if (Gap > BestGap)
		{
			Best = Index;
			BestGap = Gap;
		}
	}
	return Best;
}

void AToonGameMode::RespawnTanks()
{
	for (AToonPlayerState* Player : State()->GetPlayers())
	{
		AController* Driver = Player->GetOwningController();
		if (!Driver || !Player->IsInRound() || Player->IsAlive() || State()->GetSecondsUntilRespawn(*Player) > 0.f)
		{
			continue;
		}
		// The new tank starts to count its mines from the beginning.
		for (TActorIterator<AToonMine> It(GetWorld()); It; ++It)
		{
			if (It->IsLaidBy(*Player))
			{
				It->Vanish();
			}
		}
		Player->Revive();
		SpawnTank(Driver, PickRespawn(*Player));
	}
}

TArray<uint8> AToonGameMode::ShuffleTanks()
{
	TArray<uint8> Order;
	for (int32 Index = 0; Index < UToonData::Get().GetTanks().Num(); ++Index)
	{
		Order.Insert(uint8(Index), FMath::RandRange(0, Order.Num()));
	}
	return Order;
}

void AToonGameMode::ChangeTanks()
{
	for (const AToonPlayerState* Player : State()->GetPlayers())
	{
		AToonTank* Tank = Player->IsAlive() ? Cast<AToonTank>(Player->GetPawn()) : nullptr;
		if (Tank && !Tank->IsDead() && Tank->GetTankIndex() != Player->GetTankIndex())
		{
			Tank->ChangeInto(Player->GetTankIndex(), State()->GetResourceShare());
		}
	}
}

void AToonGameMode::ClearField()
{
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->IsA<AToonTank>() || It->IsA<AToonPickup>() || It->IsA<AToonShell>() || It->IsA<AToonMine>() || It->IsA<AToonSmoke>() || It->IsA<AToonStrike>())
		{
			It->Destroy();
		}
	}
	State()->RestoreBlocks();
}

void AToonGameMode::ReturnToLobby()
{
	ClearField();
	for (AToonPlayerState* Player : State()->GetPlayers())
	{
		Player->LeaveRound();
		if (Player->IsABot())
		{
			// Something new to fight against every round
			Player->SetTankIndex(PickBotTank(Player));
			Player->SetReady(true);
		}
	}
	State()->SetPhase(EToonPhase::Lobby, 0.f);
	SetBotCount(Bots.Num()); // fewer when people joined during the round
	Publish();
}

// ---------------------------------------------------------------------------------------------
// Fight
// ---------------------------------------------------------------------------------------------

void AToonGameMode::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	switch (State()->GetPhase())
	{
	case EToonPhase::Countdown:
		if (State()->GetPhaseSecondsLeft() <= 0.f)
		{
			State()->SetPhase(EToonPhase::Fighting, State()->IsTimed() ? float(State()->GetMatchSeconds()) : 0.f);
			bCheckForWinner = true; // someone may have left during the countdown
		}
		break;
	case EToonPhase::Fighting:
		ZoneTimer += DeltaTime;
		if (ZoneTimer >= 0.5f)
		{
			ZoneTimer = 0.f;
			HurtTanksOutsideZone();
		}
		StockPickups(DeltaTime);
		if (State()->IsTimed() && State()->GetPhaseSecondsLeft() <= 0.f)
		{
			FinishRound();
			break;
		}
		if (State()->HasRespawns())
		{
			RespawnTanks();
		}
		if (bCheckForWinner)
		{
			// Checked once per frame, so two tanks that destroy each other at the same moment both count.
			bCheckForWinner = false;
			if (IsDecided())
			{
				FinishRound();
				break;
			}
		}
		if (State()->IsArmsRace())
		{
			ChangeTanks(); // here and not at the kill itself, which may be in the middle of an explosion
		}
		break;
	case EToonPhase::Results:
		if (State()->GetPhaseSecondsLeft() <= 0.f)
		{
			ReturnToLobby();
		}
		break;
	default:
		break;
	}

	if (bPublishSoon)
	{
		bPublishSoon = false;
		EvenOutTeams(); // by now somebody who left is really gone
		Publish();
	}
}

int32 AToonGameMode::CountWantedPickups() const
{
	const UToonSettings& Settings = UToonSettings::Get();
	return FMath::RoundToInt32(Settings.PickupsAlways + Settings.PickupsPerTank * State()->CountAlive());
}

void AToonGameMode::StockPickups(float DeltaTime)
{
	int32 Lying = 0;
	for (TActorIterator<AToonPickup> It(GetWorld()); It; ++It)
	{
		if (It->IsAvailable() && It->GetActorLocation().Size2D() > State()->GetZoneRadius())
		{
			It->Vanish(); // nobody could fetch it there
		}
		Lying += It->IsAvailable() ? 1 : 0;
	}

	if (Lying < CountWantedPickups())
	{
		PickupDelay -= DeltaTime;
		if (PickupDelay <= 0.f)
		{
			PickupDelay = UToonSettings::Get().PickupDelaySeconds * FMath::FRandRange(0.7f, 1.3f);
			DropPickup();
		}
	}
}

void AToonGameMode::DropPickup()
{
	const TArray<FIntPoint>& Spots = Arena->GetGrid().OpenSpots;
	const float Radius = State()->GetZoneRadius() - 300.f;
	if (Spots.IsEmpty() || Radius <= 0.f)
	{
		return;
	}

	// Asks for less room with every try, so a crowded arena still gets one.
	for (int32 Try = 0; Try < 40; ++Try)
	{
		const FVector Place = Arena->GetGrid().ToWorld(Spots[FMath::RandRange(0, Spots.Num() - 1)]) + FVector(0, 0, ToonRules::PlaneZ);
		const double Room = FMath::Lerp(1100., 250., Try / 39.);
		bool bFree = Place.Size2D() < Radius;
		for (TActorIterator<AToonPickup> It(GetWorld()); bFree && It; ++It)
		{
			bFree = FVector::Dist2D(It->GetActorLocation(), Place) > Room;
		}
		for (TActorIterator<AToonTank> It(GetWorld()); bFree && It; ++It)
		{
			bFree = It->IsDead() || FVector::Dist2D(It->GetActorLocation(), Place) > FMath::Max(Room * 0.7, 400.);
		}
		if (bFree)
		{
			GetWorld()->SpawnActor<AToonPickup>(PickupClass, Place, FRotator::ZeroRotator);
			return;
		}
	}
}

void AToonGameMode::HurtTanksOutsideZone()
{
	const float Radius = State()->GetZoneRadius();
	const float Damage = UToonSettings::Get().ZoneDamagePerSecond * 0.5f;

	TArray<AToonTank*> Outside;
	for (TActorIterator<AToonTank> It(GetWorld()); It; ++It)
	{
		if (!It->IsDead() && It->GetActorLocation().SizeSquared2D() > FMath::Square(Radius))
		{
			Outside.Add(*It);
		}
	}
	for (AToonTank* Tank : Outside)
	{
		Tank->TakeHit(Damage, nullptr, EToonWeapon::Zone);
	}
}

void AToonGameMode::HandleTankDestroyed(AToonTank* Tank, AController* Killer, EToonWeapon Weapon)
{
	if (AToonPlayerState* Victim = Tank ? Tank->GetPlayerState<AToonPlayerState>() : nullptr; Victim && Victim->IsAlive())
	{
		KnockOut(*Victim, Killer, Weapon);
	}
}

void AToonGameMode::KnockOut(AToonPlayerState& VictimState, AController* Killer, EToonWeapon Weapon)
{
	AToonPlayerState* Victim = &VictimState;
	Victim->KnockOut(State()->HasRespawns() ? 0 : State()->CountAlive(), GetWorld()->GetTimeSeconds());
	if (State()->HasRespawns())
	{
		Victim->SetRespawnAt(float(State()->GetServerWorldTimeSeconds()) + State()->GetRespawnSeconds());
	}

	const bool bTeams = State()->IsTeamMatch();
	FToonKill Kill;
	Kill.Victim = Victim->GetPlayerName();
	Kill.VictimColor = uint8(Victim->GetColorIndex());
	Kill.VictimTeam = bTeams ? Victim->GetTeam() : EToonTeam::None;
	Kill.Weapon = Weapon;

	AToonPlayerState* Shooter = Killer ? Killer->GetPlayerState<AToonPlayerState>() : nullptr;
	if (Shooter && Shooter != Victim)
	{
		if (State()->IsTimed())
		{
			Shooter->AddPoints(float(UToonSettings::Get().KnockOutScore));
		}
		Shooter->AddKill();
		Kill.Killer = Shooter->GetPlayerName();
		Kill.KillerColor = uint8(Shooter->GetColorIndex());
		Kill.KillerTeam = bTeams ? Shooter->GetTeam() : EToonTeam::None;

		AToonTank* Winner = Cast<AToonTank>(Killer->GetPawn());
		if (Winner && !Winner->IsDead() && Winner->Has(EToonPassive::Salvage))
		{
			Winner->Salvage();
		}
	}
	State()->MulticastKill(Kill);
	bCheckForWinner = true;
}

bool AToonGameMode::IsDecided() const
{
	if (State()->HasRespawns())
	{
		// Nobody is ever out. It only ends early when all the others have left.
		const TArray<AToonPlayerState*> Everyone = State()->GetRanking();
		if (State()->IsArmsRace() && !Everyone.IsEmpty() && State()->GetScore(*Everyone[0]) >= AToonGameState::GetArmsRaceGoal())
		{
			return true;
		}
		const auto HasNobody = [&Everyone](EToonTeam Team) { return !Everyone.ContainsByPredicate([Team](const AToonPlayerState* Player) { return Player->GetTeam() == Team; }); };
		return State()->IsTeamMatch() ? HasNobody(EToonTeam::Blue) || HasNobody(EToonTeam::Red) : Everyone.Num() <= 1;
	}
	return State()->IsTeamMatch()
		? State()->CountAlive(EToonTeam::Blue) == 0 || State()->CountAlive(EToonTeam::Red) == 0
		: State()->CountAlive() <= 1;
}

void AToonGameMode::FinishByScore()
{
	const TArray<AToonPlayerState*> Ranking = State()->GetRanking();
	int32 Winners = 0;
	for (AToonPlayerState* Player : Ranking)
	{
		Player->SetPlacement(State()->GetPlaceByScore(*Player));
		Winners += Player->GetPlacement() == 1 ? 1 : 0;
	}
	State()->SetDraw(Winners > 1);
	if (Winners == 1)
	{
		Ranking[0]->AddWin();
	}
	State()->SetPhase(EToonPhase::Results, UToonSettings::Get().ResultsSeconds);
	Publish();
	UE_LOG(LogToon, Log, TEXT("%s won by %s"), State()->IsArmsRace() ? TEXT("Arms race") : TEXT("Free for all"), Winners == 1 ? *Ranking[0]->GetPlayerName() : TEXT("nobody (draw)"));
}

void AToonGameMode::FinishTeamMatch(EToonTeam Winners)
{
	State()->SetWinningTeam(Winners);
	State()->SetDraw(Winners == EToonTeam::None);
	for (AToonPlayerState* Player : State()->GetRanking())
	{
		const bool bWon = Player->GetTeam() == Winners;
		Player->SetPlacement(bWon || Winners == EToonTeam::None ? 1 : 2);
		if (bWon)
		{
			Player->AddWin();
		}
	}
	State()->SetPhase(EToonPhase::Results, UToonSettings::Get().ResultsSeconds);
	Publish();
	UE_LOG(LogToon, Log, TEXT("Round won by team %s"), *UEnum::GetValueAsString(Winners));
}

void AToonGameMode::FinishRound()
{
	if (State()->GetMode() == EToonMode::FreeForAll || State()->IsArmsRace())
	{
		FinishByScore();
		return;
	}
	if (State()->GetMode() == EToonMode::TeamDeathmatch)
	{
		const TArray<AToonPlayerState*> Everyone = State()->GetRanking();
		const auto Stayed = [&Everyone](EToonTeam Team) { return Everyone.ContainsByPredicate([Team](const AToonPlayerState* Player) { return Player->GetTeam() == Team; }); };
		const bool bBlue = Stayed(EToonTeam::Blue);
		const bool bRed = Stayed(EToonTeam::Red);
		// A team that has left altogether has lost, whatever the score.
		const int32 Lead = bBlue && bRed ? State()->GetTeamPoints(EToonTeam::Blue) - State()->GetTeamPoints(EToonTeam::Red) : int32(bBlue) - int32(bRed);
		FinishTeamMatch(Lead > 0 ? EToonTeam::Blue : Lead < 0 ? EToonTeam::Red : EToonTeam::None);
		return;
	}
	if (State()->IsTeamMatch())
	{
		FinishTeamMatch(State()->CountAlive(EToonTeam::Blue) > 0 ? EToonTeam::Blue : State()->CountAlive(EToonTeam::Red) > 0 ? EToonTeam::Red : EToonTeam::None);
		return;
	}

	AToonPlayerState* Winner = nullptr;
	double LastKnockOut = 0.;
	for (AToonPlayerState* Player : State()->GetRanking())
	{
		Winner = Player->IsAlive() ? Player : Winner;
		LastKnockOut = FMath::Max(LastKnockOut, Player->KnockedOutAt);
	}

	if (Winner)
	{
		Winner->SetPlacement(1);
		Winner->AddWin();
	}
	else
	{
		// The last tanks went down together: they share first place.
		State()->SetDraw(true);
		for (AToonPlayerState* Player : State()->GetRanking())
		{
			if (Player->KnockedOutAt >= LastKnockOut - KINDA_SMALL_NUMBER)
			{
				Player->SetPlacement(1);
			}
		}
	}
	State()->SetPhase(EToonPhase::Results, UToonSettings::Get().ResultsSeconds);
	Publish();
	UE_LOG(LogToon, Log, TEXT("Round won by %s"), Winner ? *Winner->GetPlayerName() : TEXT("nobody (draw)"));
}

void AToonGameMode::Publish()
{
	UToonSessionSubsystem* Sessions = GetGameInstance()->GetSubsystem<UToonSessionSubsystem>();
	if (!Sessions)
	{
		return;
	}
	const FToonArenaRow& ArenaRow = UToonData::Get().GetArena(State()->GetArenaIndex());
	Sessions->PublishMatch(GetNumPlayers(), ToonRules::MaxPlayers, State()->GetPhase() != EToonPhase::Lobby, ArenaRow.DisplayName.ToString());
	State()->SetHostAddress(Sessions->GetHostAddress());
	State()->NotifyChanged();
}

#undef LOCTEXT_NAMESPACE
