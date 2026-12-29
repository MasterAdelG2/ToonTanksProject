#include "Game/ToonPlayerState.h"

#include "Engine/World.h"
#include "Game/ToonGameState.h"
#include "Net/UnrealNetwork.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonPlayerState)

void AToonPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AToonPlayerState, TankIndex);
	DOREPLIFETIME(AToonPlayerState, ColorIndex);
	DOREPLIFETIME(AToonPlayerState, SkinIndex);
	DOREPLIFETIME(AToonPlayerState, Team);
	DOREPLIFETIME(AToonPlayerState, bReady);
	DOREPLIFETIME(AToonPlayerState, bMatchHost);
	DOREPLIFETIME(AToonPlayerState, bAway);
	DOREPLIFETIME(AToonPlayerState, bInRound);
	DOREPLIFETIME(AToonPlayerState, bAlive);
	DOREPLIFETIME(AToonPlayerState, Kills);
	DOREPLIFETIME(AToonPlayerState, Placement);
	DOREPLIFETIME(AToonPlayerState, Wins);
	DOREPLIFETIME(AToonPlayerState, DamageDealt);
	DOREPLIFETIME(AToonPlayerState, Points);
	DOREPLIFETIME(AToonPlayerState, RespawnAt);
}

void AToonPlayerState::OnRep_PlayerName()
{
	Super::OnRep_PlayerName();
	Changed();
}

void AToonPlayerState::Changed()
{
	if (HasAuthority())
	{
		ForceNetUpdate();
	}
	if (AToonGameState* State = GetWorld() ? GetWorld()->GetGameState<AToonGameState>() : nullptr)
	{
		State->NotifyChanged();
	}
}

void AToonPlayerState::SetTankIndex(int32 Value)
{
	TankIndex = uint8(Value);
	Changed();
}

void AToonPlayerState::SetColorIndex(int32 Value)
{
	ColorIndex = uint8(Value);
	Changed();
}

void AToonPlayerState::SetSkinIndex(int32 Value)
{
	SkinIndex = uint8(Value);
	Changed();
}

void AToonPlayerState::SetTeam(EToonTeam Value)
{
	Team = Value;
	Changed();
}

void AToonPlayerState::SetReady(bool bValue)
{
	bReady = bValue;
	Changed();
}

void AToonPlayerState::SetAway(bool bValue)
{
	if (bAway != bValue)
	{
		bAway = bValue;
		Changed();
	}
}

void AToonPlayerState::SetMatchHost(bool bValue)
{
	bMatchHost = bValue;
	Changed();
}

void AToonPlayerState::StartRound()
{
	bInRound = true;
	bAlive = true;
	Kills = 0;
	Placement = 0;
	DamageDealt = 0;
	KnockedOutAt = 0.;
	Points = 0;
	ExactPoints = 0.f;
	RespawnAt = 0.f;
	TankOrder.Reset();
	Changed();
}

void AToonPlayerState::SetTankOrder(const TArray<uint8>& Order)
{
	if (Order.IsEmpty())
	{
		return;
	}
	LobbyTank = TankIndex;
	TankOrder = Order;
	TankIndex = Order[0];
	Changed();
}

void AToonPlayerState::LeaveRound()
{
	TankIndex = LobbyTank.Get(TankIndex);
	LobbyTank.Reset();
	TankOrder.Reset();
	bInRound = false;
	bAlive = false;
	bReady = false;
	Changed();
}

void AToonPlayerState::KnockOut(int32 InPlacement, double Now)
{
	bAlive = false;
	Placement = uint8(InPlacement);
	KnockedOutAt = Now;
	Changed();
}

void AToonPlayerState::SetPlacement(int32 Value)
{
	Placement = uint8(Value);
	Changed();
}

void AToonPlayerState::AddKill()
{
	++Kills;
	if (TankOrder.IsValidIndex(Kills))
	{
		TankIndex = TankOrder[Kills]; // the game mode puts the player into it
	}
	Changed();
}

void AToonPlayerState::AddDamage(float Amount)
{
	DamageDealt += FMath::RoundToInt32(Amount);
}

void AToonPlayerState::AddWin()
{
	++Wins;
	Changed();
}

void AToonPlayerState::AddPoints(float Amount)
{
	ExactPoints += Amount;
	Points = FMath::RoundToInt32(ExactPoints);
}

void AToonPlayerState::SetRespawnAt(float ServerTime)
{
	RespawnAt = ServerTime;
	Changed();
}

void AToonPlayerState::Revive()
{
	bAlive = true;
	Placement = 0;
	Changed();
}
