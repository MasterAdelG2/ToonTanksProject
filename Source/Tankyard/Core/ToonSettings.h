// Project Settings > Game > Tankyard. Match rules, pickups and network ports in one place.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "ToonSettings.generated.h"

class UDataTable;
class UWorld;

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Tankyard"))
class TANKYARD_API UToonSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UToonSettings& Get() { return *GetDefault<UToonSettings>(); }

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	// ---- Data ----

	UPROPERTY(Config, EditAnywhere, Category = "Data", meta = (RequiredAssetDataTags = "RowStructure=/Script/Tankyard.ToonTankRow"))
	TSoftObjectPtr<UDataTable> TankTable;

	UPROPERTY(Config, EditAnywhere, Category = "Data", meta = (RequiredAssetDataTags = "RowStructure=/Script/Tankyard.ToonArenaRow"))
	TSoftObjectPtr<UDataTable> ArenaTable;

	UPROPERTY(Config, EditAnywhere, Category = "Data")
	TSoftObjectPtr<UWorld> MenuMap;

	UPROPERTY(Config, EditAnywhere, Category = "Data")
	TSoftObjectPtr<UWorld> BattleMap;

	// ---- Match ----

	UPROPERTY(Config, EditAnywhere, Category = "Match", meta = (ClampMin = 1))
	float CountdownSeconds = 3.f;

	UPROPERTY(Config, EditAnywhere, Category = "Match", meta = (ClampMin = 2))
	float ResultsSeconds = 9.f;

	/** The safe zone starts closing after this long, so the last two tanks cannot hide forever. 0 turns it off. */
	UPROPERTY(Config, EditAnywhere, Category = "Match", meta = (ClampMin = 0))
	float ZoneDelaySeconds = 100.f;

	/** How long the zone takes to close completely. */
	UPROPERTY(Config, EditAnywhere, Category = "Match", meta = (ClampMin = 5))
	float ZoneCloseSeconds = 80.f;

	/** Radius left once the zone has closed. */
	UPROPERTY(Config, EditAnywhere, Category = "Match", meta = (ClampMin = 0))
	float ZoneFinalRadius = 450.f;

	UPROPERTY(Config, EditAnywhere, Category = "Match", meta = (ClampMin = 0))
	float ZoneDamagePerSecond = 14.f;

	/** Top speed left when the fuel tank is empty. */
	UPROPERTY(Config, EditAnywhere, Category = "Match", meta = (ClampMin = 0, ClampMax = 1))
	float EmptyTankSpeed = 0.4f;

	/** How much further shells fly from a hill down to lower ground. 1 turns it off. */
	UPROPERTY(Config, EditAnywhere, Category = "Match", meta = (ClampMin = 1, ClampMax = 3))
	float HighGroundRange = 1.4f;

	/** How long a light tank survives under the tracks of a crusher. Just enough to get away. */
	UPROPERTY(Config, EditAnywhere, Category = "Match", meta = (ClampMin = 0))
	float CrushSeconds = 0.2f;

	/** Damage a crate takes before it breaks. */
	UPROPERTY(Config, EditAnywhere, Category = "Match", meta = (ClampMin = 1))
	float CrateHealth = 100.f;

	UPROPERTY(Config, EditAnywhere, Category = "Match", meta = (ClampMin = 1))
	float CrackedWallHealth = 200.f;

	/** Fuel and ammo at the start when the host chooses LOW, as a share of what the tank can carry. */
	UPROPERTY(Config, EditAnywhere, Category = "Match", meta = (ClampMin = 0.05, ClampMax = 1))
	float LowResources = 0.35f;

	/** And with MID. HIGH is always full. */
	UPROPERTY(Config, EditAnywhere, Category = "Match", meta = (ClampMin = 0.05, ClampMax = 1))
	float MidResources = 0.65f;

	// ---- Points, in a free for all and a team deathmatch. The host chooses the length and the respawn time in the lobby. ----

	/** Points for destroying a tank. */
	UPROPERTY(Config, EditAnywhere, Category = "Points", meta = (ClampMin = 0))
	int32 KnockOutScore = 100;

	/** Points for shooting away the whole health of a tank, whoever destroys it. Half of its health gives half of this, so big tanks are not worth more. */
	UPROPERTY(Config, EditAnywhere, Category = "Points", meta = (ClampMin = 0))
	int32 DamageScore = 50;

	// ---- Controls ----

	/** Aim help: an enemy this close to where the player aims is locked, in degrees. */
	UPROPERTY(Config, EditAnywhere, Category = "Controls", meta = (ClampMin = 0, ClampMax = 60))
	float AimHelpAngle = 12.f;

	/** And it stays locked until the player aims this far away from it. */
	UPROPERTY(Config, EditAnywhere, Category = "Controls", meta = (ClampMin = 0, ClampMax = 60))
	float AimHelpKeepAngle = 18.f;

	/** The aim stick only fires when the barrel is this close to where the player aims, so no shell is wasted while the gun still turns. */
	UPROPERTY(Config, EditAnywhere, Category = "Controls", meta = (ClampMin = 0.5, ClampMax = 45))
	float AimFireAngle = 4.f;

	/** The view along the gun turns at most this fast, in degrees per second. The whole picture turns with it, so what is fine from above makes dizzy here. */
	UPROPERTY(Config, EditAnywhere, Category = "Controls", meta = (ClampMin = 20, ClampMax = 400))
	float FirstPersonTurnRate = 120.f;

	/** A light push on the aim stick turns fast turrets no faster than this. Slower turrets always turn at their own speed. */
	UPROPERTY(Config, EditAnywhere, Category = "Controls", meta = (ClampMin = 20, ClampMax = 400))
	float GentleTurnRate = 90.f;

	/** Share of the speed in DT_Tanks that tanks really drive. Slows everybody down or speeds everybody up. */
	UPROPERTY(Config, EditAnywhere, Category = "Controls", meta = (ClampMin = 0.3, ClampMax = 2))
	float DriveSpeed = 0.9f;

	/** How well tanks follow the joystick in a curve. Lower ones drift. */
	UPROPERTY(Config, EditAnywhere, Category = "Controls", meta = (ClampMin = 0.5, ClampMax = 10))
	float DriveGrip = 3.f;

	/** How hard they brake when the joystick is let go. */
	UPROPERTY(Config, EditAnywhere, Category = "Controls", meta = (ClampMin = 0.3, ClampMax = 5))
	float DriveBrakes = 1.7f;

	// ---- Pickups ----

	/** Pickups lying around at the same time: this many, plus some for every tank that is still in the fight. */
	UPROPERTY(Config, EditAnywhere, Category = "Pickups", meta = (ClampMin = 0))
	float PickupsAlways = 5.f;

	UPROPERTY(Config, EditAnywhere, Category = "Pickups", meta = (ClampMin = 0))
	float PickupsPerTank = 1.f;

	/** Pause before a new one appears somewhere else. */
	UPROPERTY(Config, EditAnywhere, Category = "Pickups", meta = (ClampMin = 0))
	float PickupDelaySeconds = 4.f;

	/** One that nobody wants goes away after this long and makes room for another. */
	UPROPERTY(Config, EditAnywhere, Category = "Pickups", meta = (ClampMin = 5))
	float PickupLifeSeconds = 45.f;

	/** Share of a full tank restored by a fuel can. */
	UPROPERTY(Config, EditAnywhere, Category = "Pickups", meta = (ClampMin = 0, ClampMax = 1))
	float FuelAmount = 0.65f;

	/** Share of full health restored by a health kit. */
	UPROPERTY(Config, EditAnywhere, Category = "Pickups", meta = (ClampMin = 0, ClampMax = 1))
	float HealthAmount = 0.4f;

	/** Share of a full load restored by an ammo box. */
	UPROPERTY(Config, EditAnywhere, Category = "Pickups", meta = (ClampMin = 0, ClampMax = 1))
	float AmmoAmount = 0.5f;

	/** Damage a shield soaks up before it breaks. */
	UPROPERTY(Config, EditAnywhere, Category = "Pickups", meta = (ClampMin = 0))
	float ShieldAmount = 90.f;

	/** Shield lost per second, so it cannot be saved up. */
	UPROPERTY(Config, EditAnywhere, Category = "Pickups", meta = (ClampMin = 0))
	float ShieldDecay = 5.f;

	UPROPERTY(Config, EditAnywhere, Category = "Pickups", meta = (ClampMin = 1))
	float BoostSeconds = 8.f;

	/** How long the radar shows where everyone else is. */
	UPROPERTY(Config, EditAnywhere, Category = "Pickups", meta = (ClampMin = 1))
	float RadarSeconds = 15.f;

	UPROPERTY(Config, EditAnywhere, Category = "Pickups", meta = (ClampMin = 1))
	float SpeedBoost = 1.45f;

	UPROPERTY(Config, EditAnywhere, Category = "Pickups", meta = (ClampMin = 1))
	float DamageBoost = 1.6f;

	/** With a damage pickup every tank can break crates and cracked walls: each shot does at least this much damage to them. */
	UPROPERTY(Config, EditAnywhere, Category = "Pickups", meta = (ClampMin = 0))
	float BoostedBlockDamage = 50.f;

	// ---- Passive abilities ----

	/** Scout: how close it has to be to see through a disguise. */
	UPROPERTY(Config, EditAnywhere, Category = "Passive abilities", meta = (ClampMin = 0))
	float ScoutRange = 950.f;

	/** Minigun: seconds of firing until the gun overheats. */
	UPROPERTY(Config, EditAnywhere, Category = "Passive abilities", meta = (ClampMin = 0.5))
	float OverheatSeconds = 4.2f;

	/** Minigun: seconds a red-hot gun needs to cool down completely. */
	UPROPERTY(Config, EditAnywhere, Category = "Passive abilities", meta = (ClampMin = 0.5))
	float CoolSeconds = 2.6f;

	/** Salvage: share of full health, fuel and ammo it gets for every tank it destroys. */
	UPROPERTY(Config, EditAnywhere, Category = "Passive abilities", meta = (ClampMin = 0, ClampMax = 1))
	float SalvageAmount = 0.25f;

	/** Self-repair: seconds without a hit before it starts. */
	UPROPERTY(Config, EditAnywhere, Category = "Passive abilities", meta = (ClampMin = 0))
	float SelfRepairDelay = 4.f;

	/** Self-repair: share of full health per second. */
	UPROPERTY(Config, EditAnywhere, Category = "Passive abilities", meta = (ClampMin = 0, ClampMax = 1))
	float SelfRepairRate = 0.035f;

	// ---- Active abilities. How long each tank has to wait in between is in DT_Tanks. ----

	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|EMP", meta = (ClampMin = 0))
	float EmpRadius = 800.f;

	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|EMP", meta = (ClampMin = 0))
	float EmpSeconds = 2.5f;

	/** How long the tank keeps laying smoke while it drives. */
	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Smoke", meta = (ClampMin = 0.1))
	float SmokeSeconds = 2.4f;

	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Smoke", meta = (ClampMin = 100))
	float SmokeRadius = 340.f;

	/** How long one cloud stays. */
	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Smoke", meta = (ClampMin = 1))
	float SmokeLifeSeconds = 6.f;

	/** At most this long. Pressing the button again gets the tank out earlier. */
	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Trench", meta = (ClampMin = 0.5))
	float TrenchSeconds = 5.f;

	/** Share of the damage that still gets through. */
	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Trench", meta = (ClampMin = 0, ClampMax = 1))
	float TrenchDamage = 0.25f;

	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Disguise", meta = (ClampMin = 1))
	float DisguiseSeconds = 7.f;

	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Overdrive", meta = (ClampMin = 0.5))
	float OverdriveSeconds = 4.f;

	/** How many times faster it fires. */
	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Overdrive", meta = (ClampMin = 1, ClampMax = 4))
	float OverdriveRate = 2.1f;

	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Flamethrower", meta = (ClampMin = 0.5))
	float FlameSeconds = 3.5f;

	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Flamethrower", meta = (ClampMin = 100))
	float FlameRange = 700.f;

	/** Full angle of the flame in degrees. */
	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Flamethrower", meta = (ClampMin = 5, ClampMax = 120))
	float FlameAngle = 34.f;

	/** Damage per second in the flame. */
	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Flamethrower", meta = (ClampMin = 0))
	float FlameDamage = 22.f;

	/** Damage per second while a tank keeps burning afterwards. */
	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Flamethrower", meta = (ClampMin = 0))
	float BurnDamage = 10.f;

	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Flamethrower", meta = (ClampMin = 0))
	float BurnSeconds = 3.5f;

	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Artillery", meta = (ClampMin = 1, ClampMax = 20))
	int32 ArtilleryShells = 7;

	/** Everybody sees the target circle this long before the first shell lands. */
	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Artillery", meta = (ClampMin = 0))
	float ArtilleryDelay = 1.5f;

	/** Size of the target circle. */
	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Artillery", meta = (ClampMin = 50))
	float ArtilleryRadius = 390.f;

	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Artillery", meta = (ClampMin = 0))
	float ArtilleryDamage = 46.f;

	/** How far one of the shells reaches. */
	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Artillery", meta = (ClampMin = 50))
	float ArtillerySplash = 240.f;

	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Mines", meta = (ClampMin = 0))
	float MineDamage = 80.f;

	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Mines", meta = (ClampMin = 50))
	float MineSplash = 230.f;

	/** The oldest one goes when a tank lays more than this. */
	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Mines", meta = (ClampMin = 1, ClampMax = 20))
	int32 MinesPerTank = 4;

	/** Seconds before a new mine is armed. */
	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Mines", meta = (ClampMin = 0))
	float MineArmSeconds = 0.8f;

	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Reflector", meta = (ClampMin = 0.5))
	float ReflectorSeconds = 3.f;

	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Charge", meta = (ClampMin = 0.1))
	float ChargeSeconds = 0.75f;

	/** Times its normal speed. */
	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Charge", meta = (ClampMin = 1))
	float ChargeSpeed = 2.7f;

	/** To every tank it runs into. */
	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Charge", meta = (ClampMin = 0))
	float ChargeDamage = 38.f;

	/** How long such a tank sees stars. */
	UPROPERTY(Config, EditAnywhere, Category = "Active abilities|Charge", meta = (ClampMin = 0))
	float ChargeStunSeconds = 0.75f;

	// ---- Network ----

	/** UDP port phones use to find matches on the same Wi-Fi. */
	UPROPERTY(Config, EditAnywhere, Category = "Network", meta = (ClampMin = 1024, ClampMax = 65000))
	int32 LanDiscoveryPort = 7787;
};
