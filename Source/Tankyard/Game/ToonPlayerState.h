// One person (or bot) in the session: their choices in the lobby and their score in the round.

#pragma once

#include "Core/ToonTypes.h"
#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "ToonPlayerState.generated.h"

UCLASS()
class TANKYARD_API AToonPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	int32 GetTankIndex() const { return TankIndex; }
	int32 GetColorIndex() const { return HasColor() ? ColorIndex : 0; }
	bool HasColor() const { return ColorIndex != NoColor; }

	/** Camouflage pattern. 0 is plain paint. */
	int32 GetSkinIndex() const { return SkinIndex; }

	/** Only means something in a team match. */
	EToonTeam GetTeam() const { return Team; }
	bool IsReady() const { return bReady; }
	bool IsMatchHost() const { return bMatchHost; }

	/** Has switched to another app and is expected back. */
	bool IsAway() const { return bAway; }

	/** Took part in the current round. False for someone who joined halfway. */
	bool IsInRound() const { return bInRound; }
	bool IsAlive() const { return bInRound && bAlive; }

	int32 GetKills() const { return Kills; }
	int32 GetDamageDealt() const { return DamageDealt; }
	int32 GetPlacement() const { return Placement; }
	int32 GetWins() const { return Wins; }

	/** Points in a match against the clock. */
	int32 GetPoints() const { return Points; }

	/** Free for all: server time at which the tank comes back. Only means something while it is destroyed. */
	float GetRespawnAt() const { return RespawnAt; }

	// ---- Host only ----

	void SetTankIndex(int32 Value);
	void SetColorIndex(int32 Value);
	void SetSkinIndex(int32 Value);
	void SetTeam(EToonTeam Value);
	void SetReady(bool bValue);
	void SetMatchHost(bool bValue);
	void SetAway(bool bValue);

	void StartRound();

	/** Arms race: the tanks of this round, one after the other. The one from the lobby comes back when the round is over. */
	void SetTankOrder(const TArray<uint8>& Order);

	void LeaveRound();
	void KnockOut(int32 InPlacement, double Now);
	void SetPlacement(int32 Value);
	void AddKill();
	void AddDamage(float Amount);
	void AddWin();
	void AddPoints(float Amount);
	void SetRespawnAt(float ServerTime);

	/** Back in the fight with a new tank. */
	void Revive();

	/** Host only: when this player was knocked out. */
	double KnockedOutAt = 0.;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnRep_PlayerName() override;

private:
	static constexpr uint8 NoColor = 255;

	void Changed();

	UFUNCTION()
	void OnRep_Any() { Changed(); }

	UPROPERTY(ReplicatedUsing = OnRep_Any)
	uint8 TankIndex = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Any)
	uint8 ColorIndex = NoColor;

	UPROPERTY(ReplicatedUsing = OnRep_Any)
	uint8 SkinIndex = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Any)
	EToonTeam Team = EToonTeam::None;

	UPROPERTY(ReplicatedUsing = OnRep_Any)
	bool bReady = false;

	UPROPERTY(ReplicatedUsing = OnRep_Any)
	bool bMatchHost = false;

	UPROPERTY(ReplicatedUsing = OnRep_Any)
	bool bAway = false;

	UPROPERTY(ReplicatedUsing = OnRep_Any)
	bool bInRound = false;

	UPROPERTY(ReplicatedUsing = OnRep_Any)
	bool bAlive = false;

	UPROPERTY(ReplicatedUsing = OnRep_Any)
	uint8 Kills = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Any)
	uint8 Placement = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Any)
	uint8 Wins = 0;

	UPROPERTY(Replicated)
	int32 DamageDealt = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Any)
	int32 Points = 0;

	UPROPERTY(Replicated)
	float RespawnAt = 0.f;

	/** Host only, in an arms race: which tank comes after how many kills. */
	TArray<uint8> TankOrder;

	/** Host only: what the player chose in the lobby, while an arms race hands out others. */
	TOptional<uint8> LobbyTank;

	/** Host only: small hits are worth less than a point, but they add up. */
	float ExactPoints = 0.f;
};
