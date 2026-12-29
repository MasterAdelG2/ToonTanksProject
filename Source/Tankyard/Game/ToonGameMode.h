// The host's rules. Runs the lobby, starts the round, keeps the arena stocked, decides who is left standing.

#pragma once

#include "CoreMinimal.h"
#include "Core/ToonTypes.h"
#include "GameFramework/GameModeBase.h"
#include "ToonGameMode.generated.h"

class AToonArena;
class AToonBotController;
class AToonGameState;
class AToonPickup;
class AToonPlayerState;
class AToonTank;

UCLASS()
class TANKYARD_API AToonGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AToonGameMode();

	/** Swap in a Blueprint child here to change the tank without touching C++. */
	UPROPERTY(EditDefaultsOnly, Category = "Classes")
	TSubclassOf<AToonTank> TankClass;

	UPROPERTY(EditDefaultsOnly, Category = "Classes")
	TSubclassOf<AToonPickup> PickupClass;

	// ---- Lobby. Called for the host's own buttons and for requests from the other phones. ----

	void SetPlayerProfile(AController* Player, const FString& Name, int32 TankIndex, int32 ColorIndex, int32 SkinIndex);
	void SetPlayerTank(AController* Player, int32 TankIndex);

	/** A colour that belongs to another person stays theirs. Bots give theirs up. */
	void SetPlayerLook(AController* Player, int32 ColorIndex, int32 SkinIndex);
	void SetPlayerReady(AController* Player, bool bReady);
	void SwitchTeam(AController* Player);

	void SetArena(int32 ArenaIndex);

	void SetMode(EToonMode Mode);

	/** Team battle royale, or everyone for themselves. */
	void SetTeamMatch(bool bTeams) { SetMode(bTeams ? EToonMode::Teams : EToonMode::LastTank); }

	/** Against the clock: how long a match lasts, and how long a destroyed tank is out. Remembered for the next match of this host. */
	void SetMatchSeconds(int32 Seconds);
	void SetRespawnSeconds(int32 Seconds);

	/** Fuel and ammo at the start. Remembered, too. */
	void SetResources(EToonResources Resources);

	void SetBotCount(int32 Count);
	int32 GetBotCount() const { return Bots.Num(); }

	/** Counts from the next round on, and is remembered for the next match of this host. */
	void SetBotLevel(EToonBotLevel Level);
	EToonBotLevel GetBotLevel() const { return BotLevel; }

	/** True when the start button should work. Otherwise explains what is missing. */
	bool CanStart(FText* OutReason = nullptr) const;
	void StartRound();
	void ReturnToLobby();

	// ---- Fight ----

	void HandleTankDestroyed(AToonTank* Tank, AController* Killer, EToonWeapon Weapon);

	// ---- Engine ----

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void StartPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;
	virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override {}

private:
	AToonGameState* State() const;

	int32 FindFreeColor() const;
	FString MakeUniqueName(const FString& Wanted, const APlayerState* For) const;

	/** Any tank that as few others as possible drive already, so a match shows many different ones. */
	int32 PickBotTank(const AToonPlayerState* For) const;

	EToonTeam GetSmallerTeam(const AToonPlayerState* NotCounting) const;

	/** Moves bots until both teams are as even as the people in them allow. */
	void EvenOutTeams();

	/** Spreads the players out: every pick is the free spot furthest from the ones already taken. */
	TArray<int32> PickSpawns(int32 Count) const;

	/** One start for every driver. Teams begin on opposite sides. */
	TArray<int32> PickSpawns(const TArray<AController*>& Drivers) const;

	void SpawnTank(AController* Driver, int32 SpawnIndex);

	/** Where tanks come back: a new one for everybody who has waited long enough. */
	void RespawnTanks();

	/** Arms race: every tank once, in a different random order for every player. */
	static TArray<uint8> ShuffleTanks();

	/** Arms race: whoever has destroyed a tank goes on in their next one, right where they are. */
	void ChangeTanks();

	/** The start that is furthest from all enemies that are still driving, and not on top of a friend. */
	int32 PickRespawn(const AToonPlayerState& For) const;

	int32 CountWantedPickups() const;
	void StockPickups(float DeltaTime);

	/** Puts something useful at a random open place, away from tanks and other pickups. */
	void DropPickup();

	/** Out of the round, by whatever it was. The tank itself is somebody else's business. */
	void KnockOut(AToonPlayerState& Victim, AController* Killer, EToonWeapon Weapon);

	void ClearField();
	bool IsDecided() const;
	void FinishRound();

	/** Everyone for themselves with a score: a free for all or an arms race. */
	void FinishByScore();

	/** The whole team wins, also those who did not make it to the end. */
	void FinishTeamMatch(EToonTeam Winners);
	void HurtTanksOutsideZone();
	void Publish();

	UPROPERTY(Transient)
	TObjectPtr<AToonArena> Arena;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AToonBotController>> Bots;

	int32 StartingBots = 0;
	EToonBotLevel BotLevel = EToonBotLevel::Easy;
	bool bCheckForWinner = false;
	bool bPublishSoon = false;
	float ZoneTimer = 0.f;
	float PickupDelay = 0.f;
};
