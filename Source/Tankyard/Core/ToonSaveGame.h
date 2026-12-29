// What the phone remembers between launches: the player's name, last tank and its looks, and options.

#pragma once

#include "CoreMinimal.h"
#include "Core/ToonTypes.h"
#include "GameFramework/SaveGame.h"
#include "ToonSaveGame.generated.h"

UCLASS()
class TANKYARD_API UToonSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	/** Empty until the player has chosen one. */
	UPROPERTY()
	FString PlayerName;

	UPROPERTY()
	int32 TankIndex = 0;

	/** The colour the player likes best. They get another one when somebody was faster. */
	UPROPERTY()
	int32 ColorIndex = 0;

	/** Camouflage pattern, 0 for none. */
	UPROPERTY()
	int32 SkinIndex = 0;

	UPROPERTY()
	float Volume = 0.8f;

	/** Slows the gun down for finer aiming. Never makes it faster than the tank allows: that is what tells tanks apart. */
	UPROPERTY()
	float GunSensitivity = 1.f;

	/** Two buttons turn the gun, instead of a stick that points where it should go. */
	UPROPERTY()
	bool bAimButtons = false;

	/** The view along the gun has a bar instead: left and right turn, down fires. */
	UPROPERTY()
	bool bTurnBar = true;

	/** The gun locks on to an enemy near the direction the player aims in, and aims ahead of it. */
	UPROPERTY()
	bool bAimHelp = true;

	/** How fast the aim stick turns the gun. 1 is as fast as the tank allows, never faster: that is what tells tanks apart. */
	UPROPERTY()
	float AimSensitivity = 0.8f;

	/** Size of the aim stick, 1 is normal. Bigger means a longer way for the thumb, and finer aiming. */
	UPROPERTY()
	float AimStickSize = 1.f;

	/** Zoom of the view from above: 0 close, 1 normal, 2 far. */
	UPROPERTY()
	int32 TopZoom = 1;

	/** And of the view that turns with the gun: 0 out of the turret, 1 behind the tank, 2 further behind it. */
	UPROPERTY()
	int32 GunZoom = 0;

	/** How strong the bots are when this player hosts. */
	UPROPERTY()
	EToonBotLevel BotLevel = EToonBotLevel::Easy;

	/** Fuel and ammo at the start when this player hosts. */
	UPROPERTY()
	EToonResources Resources = EToonResources::High;

	/** Modes against the clock, when this player hosts: how long a match lasts, and how long a destroyed tank is out. */
	UPROPERTY()
	int32 MatchSeconds = 240;

	UPROPERTY()
	int32 RespawnSeconds = 3;

	/** Joystick on the right, aiming on the left. */
	UPROPERTY()
	bool bLeftHanded = false;

	UPROPERTY()
	bool bCameraShake = true;

	/** The controls are labelled during the first few rounds. */
	UPROPERTY()
	int32 RoundsPlayed = 0;

	/** And again when somebody who knows the game meets the aim stick for the first time. */
	UPROPERTY()
	int32 AimStickRounds = 0;

	/** Last address typed into "Join by IP". */
	UPROPERTY()
	FString LastAddress;
};
