#include "Game/ToonGameState.h"

#include "Arena/ToonArena.h"
#include "Core/ToonData.h"
#include "Core/ToonSettings.h"
#include "Engine/World.h"
#include "Game/ToonPlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundBase.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonGameState)

AToonGameState::AToonGameState()
{
	PrimaryActorTick.bCanEverTick = true;
	SetNetUpdateFrequency(20.f);
}

void AToonGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AToonGameState, Phase);
	DOREPLIFETIME(AToonGameState, PhaseEndsAt);
	DOREPLIFETIME(AToonGameState, FightStartedAt);
	DOREPLIFETIME(AToonGameState, FightEndedAt);
	DOREPLIFETIME(AToonGameState, ArenaIndex);
	DOREPLIFETIME(AToonGameState, Blocks);
	DOREPLIFETIME(AToonGameState, Mode);
	DOREPLIFETIME(AToonGameState, MatchSeconds);
	DOREPLIFETIME(AToonGameState, RespawnSeconds);
	DOREPLIFETIME(AToonGameState, Resources);
	DOREPLIFETIME(AToonGameState, KeptPointsBlue);
	DOREPLIFETIME(AToonGameState, KeptPointsRed);
	DOREPLIFETIME(AToonGameState, WinningTeam);
	DOREPLIFETIME(AToonGameState, bDraw);
	DOREPLIFETIME(AToonGameState, HostAddress);
}

AToonArena* AToonGameState::GetArena() const
{
	if (!Arena.IsValid())
	{
		Arena = AToonArena::Find(GetWorld());
	}
	return Arena.Get();
}

void AToonGameState::BeginPlay()
{
	Super::BeginPlay();
	OnRep_Arena();
}

void AToonGameState::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (AToonArena* Ground = GetArena(); Ground && GetNetMode() != NM_DedicatedServer)
	{
		// No red ground anywhere until the arena really starts to shrink.
		Ground->SetZoneRadius(GetSecondsUntilZone() > 0.f ? AToonArena::NoZone : GetZoneRadius());
	}

	// 3, 2, 1...
	if (Phase == EToonPhase::Countdown && GetNetMode() != NM_DedicatedServer)
	{
		const int32 Number = FMath::CeilToInt32(GetPhaseSecondsLeft());
		if (Number != LastCountdown && Number > 0)
		{
			LastCountdown = Number;
			if (USoundBase* Beep = UToonData::Get().Sound(TEXT("Beep")))
			{
				UGameplayStatics::PlaySound2D(this, Beep, 0.6f);
			}
		}
	}
}

void AToonGameState::SetPhase(EToonPhase NewPhase, float Duration)
{
	const float Now = float(GetServerWorldTimeSeconds());
	Phase = NewPhase;
	PhaseEndsAt = Now + Duration;
	if (NewPhase == EToonPhase::Fighting)
	{
		FightStartedAt = Now;
		FightEndedAt = 0.f;
	}
	else if (NewPhase == EToonPhase::Results)
	{
		FightEndedAt = Now;
	}
	ForceNetUpdate();
	OnRep_Phase();
}

void AToonGameState::OnRep_Phase()
{
	LastCountdown = 0;
	if (Phase == EToonPhase::Fighting && GetNetMode() != NM_DedicatedServer)
	{
		if (USoundBase* Go = UToonData::Get().Sound(TEXT("Go")))
		{
			UGameplayStatics::PlaySound2D(this, Go, 0.7f);
		}
	}
	NotifyChanged();
}

void AToonGameState::SetArenaIndex(int32 NewIndex)
{
	ArenaIndex = uint8(NewIndex);
	OnRep_Arena();
	RestoreBlocks();
}

void AToonGameState::OnRep_Arena()
{
	if (AToonArena* Ground = GetArena())
	{
		Ground->Build(ArenaIndex);
		Ground->ShowBlocks(Blocks, false); // someone who joins late sees what is already broken
	}
	NotifyChanged();
}

void AToonGameState::OnRep_Blocks()
{
	if (AToonArena* Ground = GetArena())
	{
		Ground->ShowBlocks(Blocks, true);
	}
}

void AToonGameState::RestoreBlocks()
{
	const AToonArena* Ground = GetArena();
	Blocks.Init(255, Ground ? Ground->GetGrid().Blocks.Num() : 0);
	ForceNetUpdate();
	OnRep_Blocks();
}

void AToonGameState::HurtBlocks(const FVector& Location, float Radius, float Damage)
{
	const AToonArena* Ground = GetArena();
	if (!HasAuthority() || !Ground || Damage <= 0.f)
	{
		return;
	}
	const UToonSettings& Settings = UToonSettings::Get();
	const FToonArenaGrid& Grid = Ground->GetGrid();
	const FIntPoint Middle = Grid.ToCell(Location);

	bool bChanged = false;
	for (int32 Block = 0; Block < Blocks.Num(); ++Block)
	{
		if (Grid.GetBlockType(Block) == EToonCell::Tree)
		{
			continue; // only falls when a tank drives over it
		}
		const FIntPoint Cell = Grid.Blocks[Block];
		const bool bReached = Radius > 0.f
			? FVector::Dist2D(Grid.ToWorld(Cell), Location) < Radius + FToonArenaGrid::CellSize * 0.5f
			: Cell == Middle;
		if (bReached && Blocks[Block] > 0)
		{
			const float Health = Grid.GetBlockType(Block) == EToonCell::Crate ? Settings.CrateHealth : Settings.CrackedWallHealth;
			const int32 Loss = FMath::Max(1, FMath::RoundToInt32(Damage / FMath::Max(Health, 1.f) * 255.f));
			Blocks[Block] = uint8(FMath::Max(0, Blocks[Block] - Loss));
			bChanged = true;
		}
	}
	if (bChanged)
	{
		ForceNetUpdate();
		OnRep_Blocks();
	}
}

void AToonGameState::FellTrees(const FVector& Location, float Radius)
{
	const AToonArena* Ground = GetArena();
	if (!HasAuthority() || !Ground)
	{
		return;
	}
	const FToonArenaGrid& Grid = Ground->GetGrid();
	bool bChanged = false;
	for (int32 Block = 0; Block < Blocks.Num(); ++Block)
	{
		if (Blocks[Block] > 0 && Grid.GetBlockType(Block) == EToonCell::Tree && FVector::Dist2D(Grid.ToWorld(Grid.Blocks[Block]), Location) < Radius)
		{
			Blocks[Block] = 0;
			bChanged = true;
		}
	}
	if (bChanged)
	{
		ForceNetUpdate();
		OnRep_Blocks();
	}
}

void AToonGameState::SetMode(EToonMode NewMode)
{
	Mode = NewMode;
	ForceNetUpdate();
	NotifyChanged();
}

void AToonGameState::SetMatchSeconds(int32 Seconds)
{
	MatchSeconds = uint16(Seconds);
	ForceNetUpdate();
	NotifyChanged();
}

void AToonGameState::SetRespawnSeconds(int32 Seconds)
{
	RespawnSeconds = uint8(Seconds);
	ForceNetUpdate();
	NotifyChanged();
}

void AToonGameState::SetResources(EToonResources Value)
{
	Resources = Value;
	ForceNetUpdate();
	NotifyChanged();
}

float AToonGameState::GetResourceShare() const
{
	const UToonSettings& Settings = UToonSettings::Get();
	return Resources == EToonResources::Low ? Settings.LowResources : Resources == EToonResources::Mid ? Settings.MidResources : 1.f;
}

void AToonGameState::KeepPoints(EToonTeam Team, int32 Points)
{
	(Team == EToonTeam::Red ? KeptPointsRed : KeptPointsBlue) += Points;
}

int32 AToonGameState::GetTeamPoints(EToonTeam Team) const
{
	int32 Points = Team == EToonTeam::Red ? KeptPointsRed : KeptPointsBlue;
	for (const AToonPlayerState* Player : GetPlayers())
	{
		Points += Player->IsInRound() && Player->GetTeam() == Team ? Player->GetPoints() : 0;
	}
	return Points;
}

float AToonGameState::GetSecondsUntilRespawn(const AToonPlayerState& Player) const
{
	return FMath::Max(0.f, Player.GetRespawnAt() - float(GetServerWorldTimeSeconds()));
}

bool AToonGameState::IsStillIn(const AToonPlayerState& Player) const
{
	return HasRespawns() ? Player.IsInRound() : Player.IsAlive();
}

int32 AToonGameState::GetArmsRaceGoal()
{
	return UToonData::Get().GetTanks().Num();
}

int32 AToonGameState::GetScore(const AToonPlayerState& Player) const
{
	return IsArmsRace() ? Player.GetKills() : Player.GetPoints();
}

int32 AToonGameState::GetPlaceByScore(const AToonPlayerState& Player) const
{
	int32 Place = 1;
	for (const AToonPlayerState* Other : GetPlayers())
	{
		Place += Other->IsInRound() && GetScore(*Other) > GetScore(Player) ? 1 : 0;
	}
	return Place;
}

bool AToonGameState::AreFriends(const APlayerState* A, const APlayerState* B) const
{
	const AToonPlayerState* First = Cast<AToonPlayerState>(A);
	const AToonPlayerState* Second = Cast<AToonPlayerState>(B);
	return IsTeamMatch() && First && Second && First != Second && First->GetTeam() == Second->GetTeam();
}

void AToonGameState::MulticastKill_Implementation(const FToonKill& Kill)
{
	OnKill.Broadcast(Kill);
}

void AToonGameState::AddPlayerState(APlayerState* PlayerState)
{
	Super::AddPlayerState(PlayerState);
	NotifyChanged();
}

void AToonGameState::RemovePlayerState(APlayerState* PlayerState)
{
	Super::RemovePlayerState(PlayerState);
	NotifyChanged();
}

float AToonGameState::GetPhaseSecondsLeft() const
{
	return FMath::Max(0.f, PhaseEndsAt - float(GetServerWorldTimeSeconds()));
}

float AToonGameState::GetFightSeconds() const
{
	if (Phase == EToonPhase::Fighting)
	{
		return FMath::Max(0.f, float(GetServerWorldTimeSeconds()) - FightStartedAt);
	}
	return Phase == EToonPhase::Results ? FMath::Max(0.f, FightEndedAt - FightStartedAt) : 0.f;
}

TArray<AToonPlayerState*> AToonGameState::GetPlayers() const
{
	TArray<AToonPlayerState*> Result;
	for (APlayerState* Player : PlayerArray)
	{
		if (AToonPlayerState* ToonPlayer = Cast<AToonPlayerState>(Player); ToonPlayer && !ToonPlayer->IsInactive())
		{
			Result.Add(ToonPlayer);
		}
	}
	Result.StableSort([](const AToonPlayerState& A, const AToonPlayerState& B)
	{
		return A.IsABot() != B.IsABot() ? !A.IsABot() : A.GetPlayerId() < B.GetPlayerId();
	});
	return Result;
}

TArray<AToonPlayerState*> AToonGameState::GetRanking() const
{
	TArray<AToonPlayerState*> Result = GetPlayers().FilterByPredicate([](const AToonPlayerState* Player) { return Player->IsInRound(); });
	Result.StableSort([this, bByScore = HasRespawns(), bTeams = IsTeamMatch()](const AToonPlayerState& A, const AToonPlayerState& B)
	{
		const int32 PlaceA = A.GetPlacement() ? A.GetPlacement() : 255;
		const int32 PlaceB = B.GetPlacement() ? B.GetPlacement() : 255;
		if (bByScore && bTeams && PlaceA != PlaceB)
		{
			return PlaceA < PlaceB; // the winning team first, then by points
		}
		if (bByScore && GetScore(A) != GetScore(B))
		{
			return GetScore(A) > GetScore(B);
		}
		return PlaceA != PlaceB ? PlaceA < PlaceB : A.GetKills() != B.GetKills() ? A.GetKills() > B.GetKills() : A.GetDamageDealt() > B.GetDamageDealt();
	});
	return Result;
}

int32 AToonGameState::CountAlive() const
{
	int32 Count = 0;
	for (const AToonPlayerState* Player : GetPlayers())
	{
		Count += Player->IsAlive() ? 1 : 0;
	}
	return Count;
}

int32 AToonGameState::CountAlive(EToonTeam Team) const
{
	int32 Count = 0;
	for (const AToonPlayerState* Player : GetPlayers())
	{
		Count += Player->IsAlive() && Player->GetTeam() == Team ? 1 : 0;
	}
	return Count;
}

float AToonGameState::GetSecondsUntilZone() const
{
	// Something else ends these matches, and whoever comes back needs room.
	const float Delay = HasRespawns() ? 0.f : UToonSettings::Get().ZoneDelaySeconds;
	return Delay > 0.f ? FMath::Max(0.f, Delay - GetFightSeconds()) : MAX_flt;
}

float AToonGameState::GetZoneRadius() const
{
	const UToonSettings& Settings = UToonSettings::Get();
	const AToonArena* Ground = GetArena();
	const float Open = Ground ? Ground->GetOpenZoneRadius() : 10000.f;
	if (HasRespawns() || Settings.ZoneDelaySeconds <= 0.f || (Phase != EToonPhase::Fighting && Phase != EToonPhase::Results))
	{
		return Open;
	}
	const float Closed = FMath::Clamp((GetFightSeconds() - Settings.ZoneDelaySeconds) / Settings.ZoneCloseSeconds, 0.f, 1.f);
	return FMath::Lerp(Open, FMath::Min(Settings.ZoneFinalRadius, Open), Closed);
}
