// Enums and data-table rows shared by the whole game.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Engine/EngineTypes.h"
#include "ToonTypes.generated.h"

class UStaticMesh;

/** Shells trace on their own channel, so they fly over water that stops tanks. Named "Shell" in DefaultEngine.ini. */
#define ECC_ToonShell ECC_GameTraceChannel1

/** What ponds and trees are made of. Tanks that swim or crush ignore it, everybody else stops there. Named "Water" and "Tree" in DefaultEngine.ini. */
#define ECC_ToonWater ECC_GameTraceChannel2
#define ECC_ToonTree ECC_GameTraceChannel3

namespace ToonRules
{
	constexpr int32 MaxPlayers = 10;
	constexpr int32 MaxNameLength = 14;

	/** Tanks, shells and pickups all move on this height. Hills only lift what is drawn, so the rules stay flat and simple. */
	constexpr float PlaneZ = 60.f;
}

/** The loop a session runs through without ever changing map: lobby, countdown, fight, results, lobby... */
UENUM(BlueprintType)
enum class EToonPhase : uint8
{
	Lobby,
	Countdown,
	Fighting,
	Results
};

/** What the match is about. The host chooses in the lobby. */
UENUM(BlueprintType)
enum class EToonMode : uint8
{
	/** Battle royale. Everyone for themselves, one life each. The last tank standing wins. */
	LastTank,
	/** Team battle royale. Two teams, one life each. The last team standing wins. */
	Teams,
	/** Everyone for themselves against the clock. Destroyed tanks come back, and the highest score wins. */
	FreeForAll,
	/** Two teams against the clock. Destroyed tanks come back, and the points of a team count together. */
	TeamDeathmatch,
	/** Everyone for themselves, no clock. Starts with a random tank, and every destroyed tank brings another one. The first to destroy a tank with each of them wins. */
	ArmsRace
};

/** How much fuel and ammo every tank starts with, also after it was destroyed. High is all it can carry. The host chooses in the lobby. */
UENUM(BlueprintType)
enum class EToonResources : uint8
{
	Low,
	Mid,
	High
};

/** How strong the bots are. The host chooses in the lobby. */
UENUM(BlueprintType)
enum class EToonBotLevel : uint8
{
	Easy,
	Normal,
	Hard,
	Count UMETA(Hidden)
};

/** None while everyone fights for themselves. */
UENUM(BlueprintType)
enum class EToonTeam : uint8
{
	None,
	Blue,
	Red
};

/** Light tanks can be rolled over by a tank with the Crusher ability. */
UENUM(BlueprintType)
enum class EToonWeight : uint8
{
	Light,
	Medium,
	Heavy
};

UENUM(BlueprintType)
enum class EToonPickupType : uint8
{
	Fuel,
	Health,
	Ammo,
	Speed,
	Shield,
	Radar,
	Damage,

	Count UMETA(Hidden)
};

/** Always on. Every tank has exactly one. */
UENUM(BlueprintType)
enum class EToonPassive : uint8
{
	/** Sees and clears mines, and sees through disguises nearby. */
	Scout,
	/** Drives on water. */
	Amphibious,
	/** Rolls over light tanks and trees. */
	Crusher,
	/** Shells go through tanks. How many: Pierce. */
	Piercing,
	/** No reloading, but the gun overheats. */
	Minigun,
	/** Gets health, fuel and ammo from every tank it destroys. */
	Salvage,
	/** Shells explode. How far: SplashRadius. */
	Explosive,
	/** Repairs itself when nobody has hit it for a while. */
	SelfRepair,
	/** Shells jump off walls. How often: Bounces. */
	Bouncing,

	Count UMETA(Hidden)
};

/** Used with a button, then it has to recover. Every tank has exactly one. */
UENUM(BlueprintType)
enum class EToonActive : uint8
{
	/** Stuns the tanks around it. */
	Emp,
	/** Lays clouds that hide everybody in them. */
	Smoke,
	/** Digs in: cannot drive, but hardly takes damage. */
	Trench,
	/** Looks like a tree or a crate while it stands still and holds its fire. */
	Disguise,
	/** Fires far faster and never overheats. */
	Overdrive,
	/** Sets tanks in front of the gun on fire. */
	Flamethrower,
	/** Shells rain down anywhere on the map. */
	Artillery,
	/** Leaves a mine behind that enemies cannot see. */
	Mines,
	/** Throws shells back. */
	Reflector,
	/** A short sprint that rams whatever is in the way. */
	Charge,

	Count UMETA(Hidden)
};

/** What a tank was hurt by. The kill feed shows it. */
UENUM()
enum class EToonWeapon : uint8
{
	Shell,
	Tracks,
	Ram,
	Mine,
	Fire,
	Artillery,
	Zone
};

/** One tank the player can choose. Edit these in DT_Tanks. */
USTRUCT(BlueprintType)
struct TANKYARD_API FToonTankRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look")
	FText DisplayName;

	/** One short line shown under the name in the lobby. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look")
	FText Tagline;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look")
	TSoftObjectPtr<UStaticMesh> Hull;

	/** Pivot is the turret ring, barrel along +X. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look")
	TSoftObjectPtr<UStaticMesh> Turret;

	/** Turret ring position on the hull, in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look")
	FVector TurretPivot = FVector(0, 0, 60);

	/** Distance from the turret pivot to the barrel tip. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look")
	float MuzzleLength = 110.f;

	/** Sideways position of each barrel. Several barrels fire in turn. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look")
	TArray<float> Barrels;

	/** Collision radius in cm. This is the "size" of the tank: bigger is easier to hit. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body", meta = (ClampMin = 30, ClampMax = 108))
	float Radius = 70.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body", meta = (ClampMin = 1))
	float MaxHealth = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Abilities")
	EToonPassive Passive = EToonPassive::SelfRepair;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Abilities")
	EToonActive Active = EToonActive::Emp;

	/** Seconds until the active ability can be used again, counted from the moment it ends. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Abilities", meta = (ClampMin = 0))
	float Cooldown = 12.f;

	/** Light tanks can be crushed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body")
	EToonWeight Weight = EToonWeight::Medium;

	/** Damage per second to a crate or cracked wall this tank pushes against. 0 for everyone without a dozer blade. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body", meta = (ClampMin = 0))
	float RamDamage = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Drive", meta = (ClampMin = 1))
	float MoveSpeed = 550.f;

	/** How quickly it reaches top speed and changes direction. Low values feel heavy. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Drive", meta = (ClampMin = 1))
	float Acceleration = 2000.f;

	/** Seconds of driving on a full tank of fuel. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Drive", meta = (ClampMin = 1))
	float FuelSeconds = 45.f;

	/** Top speed of the turret in degrees per second. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gun", meta = (ClampMin = 1))
	float GunTurnRate = 150.f;

	/** Damage of one shell. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gun", meta = (ClampMin = 0))
	float Damage = 25.f;

	/** Shots with a full load. One pull of the trigger takes one, however many shells it fires. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gun", meta = (ClampMin = 1, ClampMax = 999))
	int32 MaxAmmo = 30;

	/** Damage of one shell to crates and cracked walls. 0 means it cannot hurt them without a damage pickup. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gun", meta = (ClampMin = 0))
	float BlockDamage = 0.f;

	/** On level ground. Shells fly further from a hill down to lower ground. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gun", meta = (ClampMin = 100))
	float Range = 1500.f;

	/** Seconds between shots. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gun", meta = (ClampMin = 0.05))
	float FireInterval = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gun", meta = (ClampMin = 100))
	float ShellSpeed = 2300.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gun", meta = (ClampMin = 2))
	float ShellRadius = 12.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gun", meta = (ClampMin = 1, ClampMax = 12))
	int32 ShellsPerShot = 1;

	/** Full cone angle the shells are spread over. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gun", meta = (ClampMin = 0, ClampMax = 90))
	float SpreadDegrees = 0.f;

	/** Only for the Explosive ability: shells hurt everything this close. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gun", meta = (ClampMin = 0))
	float SplashRadius = 0.f;

	/** Only for the Piercing ability: how many tanks a shell goes through before the next one stops it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gun", meta = (ClampMin = 0, ClampMax = 9))
	int32 Pierce = 0;

	/** Only for the Bouncing ability: how many walls a shell jumps off before it stops. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gun", meta = (ClampMin = 0, ClampMax = 4))
	int32 Bounces = 0;

	/** Damage per second against a target that is hit by every shell. */
	float GetBurstDamagePerSecond() const { return Damage * ShellsPerShot / FMath::Max(FireInterval, 0.05f); }

	bool BreaksBlocks() const { return BlockDamage > 0.f || RamDamage > 0.f; }
};

/**
 * One arena, drawn as text. Edit these in DT_Arenas.
 *
 *   #  wall                       T  tree, falls when it is crushed
 *   B  cracked wall, breakable    R  rock        .  open ground
 *   C  crate, breakable           ~  water       S  tank start, at least 10
 *
 * Heights is a second drawing of the same size: 1 is a hill, 2 a higher one, anything else is low ground.
 * Pickups need no marks. They appear wherever there is room.
 */
USTRUCT(BlueprintType)
struct TANKYARD_API FToonArenaRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arena")
	FText DisplayName;

	/** Top row first. Every row must have the same length and the edge must be solid. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arena")
	TArray<FString> Layout;

	/** Same size as the layout, or empty for flat ground. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arena")
	TArray<FString> Heights;

	/** Picks the art set: Meadow, Desert, Snow or Yard. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look")
	FName Theme = TEXT("Meadow");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look")
	FLinearColor GroundLight = FLinearColor(0.45f, 0.72f, 0.28f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look")
	FLinearColor GroundDark = FLinearColor(0.38f, 0.64f, 0.24f);

	/** Bare earth on the sides of hills. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look")
	FLinearColor Slope = FLinearColor(0.42f, 0.27f, 0.13f);

	/** The beach around water. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look")
	FLinearColor Shore = FLinearColor(0.83f, 0.68f, 0.38f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look")
	FLinearColor Water = FLinearColor(0.16f, 0.55f, 0.85f);
};

/** One match shown in the LAN or online browser. */
USTRUCT(BlueprintType)
struct TANKYARD_API FToonGameListing
{
	GENERATED_BODY()

	/** Stable identity of the match, so a refreshed list keeps its rows. */
	UPROPERTY(BlueprintReadOnly, Category = "Listing")
	FString Id;

	UPROPERTY(BlueprintReadOnly, Category = "Listing")
	FString HostName;

	UPROPERTY(BlueprintReadOnly, Category = "Listing")
	FString ArenaName;

	/** "ip:port" for LAN matches. Empty for online ones. */
	UPROPERTY(BlueprintReadOnly, Category = "Listing")
	FString Address;

	UPROPERTY(BlueprintReadOnly, Category = "Listing")
	int32 Players = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Listing")
	int32 MaxPlayers = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Listing")
	bool bFighting = false;

	/** Round trip in milliseconds, or -1 when unknown. */
	UPROPERTY(BlueprintReadOnly, Category = "Listing")
	int32 PingMs = -1;

	bool IsFull() const { return MaxPlayers > 0 && Players >= MaxPlayers; }
	bool operator==(const FToonGameListing&) const = default;
};
