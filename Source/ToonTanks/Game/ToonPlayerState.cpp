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
	DOREPLIFETIME(AToonPlayerState, bInRound);
	DOREPLIFETIME(AToonPlayerState, bAlive);
	DOREPLIFETIME(AToonPlayerState, Kills);
	DOREPLIFETIME(AToonPlayerState, Placement);
	DOREPLIFETIME(AToonPlayerState, Wins);
	DOREPLIFETIME(AToonPlayerState, DamageDealt);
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
	Changed();
}

void AToonPlayerState::LeaveRound()
{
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
