// What everybody knows about the match: phase, arena and what is broken in it, teams, clock, zone and result.

#pragma once

#include "CoreMinimal.h"
#include "Core/ToonTypes.h"
#include "GameFramework/GameStateBase.h"
#include "ToonGameState.generated.h"

class AToonArena;
class AToonPlayerState;

/** One line of the kill feed. An empty killer means the zone did it. */
USTRUCT()
struct FToonKill
{
	GENERATED_BODY()

	UPROPERTY()
	FString Killer;

	UPROPERTY()
	FString Victim;

	UPROPERTY()
	uint8 KillerColor = 0;

	UPROPERTY()
	uint8 VictimColor = 0;

	UPROPERTY()
	EToonTeam KillerTeam = EToonTeam::None;

	UPROPERTY()
	EToonTeam VictimTeam = EToonTeam::None;

	UPROPERTY()
	EToonWeapon Weapon = EToonWeapon::Shell;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FToonKillEvent, const FToonKill&);

UCLASS()
class TANKYARD_API AToonGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	AToonGameState();

	/** Fires when the phase, the arena, a player or a score changes. The interface listens to this. */
	FSimpleMulticastDelegate OnChanged;
	FToonKillEvent OnKill;

	void NotifyChanged() { OnChanged.Broadcast(); }

	EToonPhase GetPhase() const { return Phase; }

	/** Seconds until the countdown, the results screen or a match against the clock ends. */
	float GetPhaseSecondsLeft() const;

	/** Seconds since the fight started. Stops when it ends. */
	float GetFightSeconds() const;

	int32 GetArenaIndex() const { return ArenaIndex; }
	int32 CountAlive() const;
	int32 CountAlive(EToonTeam Team) const;
	bool IsDraw() const { return bDraw; }

	/** Two teams instead of everyone for themselves. */
	bool IsTeamMatch() const { return Mode == EToonMode::Teams || Mode == EToonMode::TeamDeathmatch; }

	/** Against the clock, and points decide. */
	bool IsTimed() const { return Mode == EToonMode::FreeForAll || Mode == EToonMode::TeamDeathmatch; }

	/** Every destroyed tank brings another one, until somebody has used them all. */
	bool IsArmsRace() const { return Mode == EToonMode::ArmsRace; }

	/** Destroyed tanks come back, so nobody is ever out and the arena stays open. */
	bool HasRespawns() const { return IsTimed() || IsArmsRace(); }

	/** Arms race: how many tanks a player has to destroy, one with each tank there is. */
	static int32 GetArmsRaceGoal();
	EToonMode GetMode() const { return Mode; }

	/** What tanks start with, and which share of a full tank that is. */
	EToonResources GetResources() const { return Resources; }
	float GetResourceShare() const;

	/** Against the clock: how long the match lasts, and how long a destroyed tank is out. */
	int32 GetMatchSeconds() const { return MatchSeconds; }
	int32 GetRespawnSeconds() const { return RespawnSeconds; }

	/** Seconds until this player's destroyed tank comes back. */
	float GetSecondsUntilRespawn(const AToonPlayerState& Player) const;

	/** Can still win: alive, or where tanks come back also waiting for a new tank. */
	bool IsStillIn(const AToonPlayerState& Player) const;

	/** What decides where tanks come back: points, or in an arms race the destroyed tanks. */
	int32 GetScore(const AToonPlayerState& Player) const;

	/** Free for all and arms race: 1 for whoever has the highest score right now. The same score shares a place. */
	int32 GetPlaceByScore(const AToonPlayerState& Player) const;

	/** Team deathmatch: the points of everybody in it, also of those who have left. */
	int32 GetTeamPoints(EToonTeam Team) const;

	EToonTeam GetWinningTeam() const { return WinningTeam; }

	/** On the same side in a team match. Nobody is their own friend. */
	bool AreFriends(const APlayerState* A, const APlayerState* B) const;

	/** Best first. Only players who took part in the round. */
	TArray<AToonPlayerState*> GetRanking() const;

	/** Everyone, in the order they joined. */
	TArray<AToonPlayerState*> GetPlayers() const;

	/** Radius of the safe circle around the middle of the arena, right now. */
	float GetZoneRadius() const;
	float GetSecondsUntilZone() const;

	/** Shown in the lobby for "Join by IP". Empty when not on LAN. */
	const FString& GetHostAddress() const { return HostAddress; }

	// ---- Host only ----

	void SetPhase(EToonPhase NewPhase, float Duration);
	void SetArenaIndex(int32 NewIndex);
	void SetHostAddress(const FString& Address) { HostAddress = Address; }
	void SetDraw(bool bValue) { bDraw = bValue; }
	void SetMode(EToonMode NewMode);
	void SetMatchSeconds(int32 Seconds);
	void SetRespawnSeconds(int32 Seconds);
	void SetResources(EToonResources Value);

	/** Points stay with the team when the player who made them leaves. */
	void KeepPoints(EToonTeam Team, int32 Points);
	void ForgetKeptPoints() { KeptPointsBlue = KeptPointsRed = 0; }
	void SetWinningTeam(EToonTeam Team) { WinningTeam = Team; }

	/** Damages the crate or cracked wall at a place, or all of them in a circle. */
	void HurtBlocks(const FVector& Location, float Radius, float Damage);

	/** Every tree that close falls. */
	void FellTrees(const FVector& Location, float Radius);
	void RestoreBlocks();

	UFUNCTION(NetMulticast, Reliable)
	void MulticastKill(const FToonKill& Kill);

	// ---- Engine ----

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void AddPlayerState(APlayerState* PlayerState) override;
	virtual void RemovePlayerState(APlayerState* PlayerState) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	AToonArena* GetArena() const;

	UFUNCTION()
	void OnRep_Phase();

	UFUNCTION()
	void OnRep_Arena();

	UFUNCTION()
	void OnRep_Blocks();

	UFUNCTION()
	void OnRep_Lobby() { NotifyChanged(); }

	UPROPERTY(ReplicatedUsing = OnRep_Phase)
	EToonPhase Phase = EToonPhase::Lobby;

	UPROPERTY(Replicated)
	float PhaseEndsAt = 0.f;

	UPROPERTY(Replicated)
	float FightStartedAt = 0.f;

	UPROPERTY(Replicated)
	float FightEndedAt = 0.f;

	UPROPERTY(ReplicatedUsing = OnRep_Arena)
	uint8 ArenaIndex = 0;

	/** What is left of every crate, cracked wall and tree, 0 to 255, in the order of the arena grid. */
	UPROPERTY(ReplicatedUsing = OnRep_Blocks)
	TArray<uint8> Blocks;

	UPROPERTY(ReplicatedUsing = OnRep_Lobby)
	EToonMode Mode = EToonMode::LastTank;

	UPROPERTY(ReplicatedUsing = OnRep_Lobby)
	uint16 MatchSeconds = 240;

	UPROPERTY(ReplicatedUsing = OnRep_Lobby)
	uint8 RespawnSeconds = 3;

	UPROPERTY(ReplicatedUsing = OnRep_Lobby)
	EToonResources Resources = EToonResources::High;

	UPROPERTY(Replicated)
	int32 KeptPointsBlue = 0;

	UPROPERTY(Replicated)
	int32 KeptPointsRed = 0;

	UPROPERTY(Replicated)
	EToonTeam WinningTeam = EToonTeam::None;

	UPROPERTY(Replicated)
	bool bDraw = false;

	UPROPERTY(ReplicatedUsing = OnRep_Lobby)
	FString HostAddress;

	mutable TWeakObjectPtr<AToonArena> Arena;
	int32 LastCountdown = 0;
};
