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
class TOONTANKS_API AToonGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	AToonGameState();

	/** Fires when the phase, the arena, a player or a score changes. The interface listens to this. */
	FSimpleMulticastDelegate OnChanged;
	FToonKillEvent OnKill;

	void NotifyChanged() { OnChanged.Broadcast(); }

	EToonPhase GetPhase() const { return Phase; }

	/** Seconds until the countdown or the results screen ends. */
	float GetPhaseSecondsLeft() const;

	/** Seconds since the fight started. Stops when it ends. */
	float GetFightSeconds() const;

	int32 GetArenaIndex() const { return ArenaIndex; }
	int32 CountAlive() const;
	int32 CountAlive(EToonTeam Team) const;
	bool IsDraw() const { return bDraw; }

	/** Two teams instead of everyone for themselves. */
	bool IsTeamMatch() const { return bTeams; }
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
	void SetTeamMatch(bool bValue);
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
	bool bTeams = false;

	UPROPERTY(Replicated)
	EToonTeam WinningTeam = EToonTeam::None;

	UPROPERTY(Replicated)
	bool bDraw = false;

	UPROPERTY(ReplicatedUsing = OnRep_Lobby)
	FString HostAddress;

	mutable TWeakObjectPtr<AToonArena> Arena;
	int32 LastCountdown = 0;
};
