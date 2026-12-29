// The tank everyone drives. What makes the ten types different is all in their DT_Tanks row.
//
//   Hull    follows the direction of travel. Cosmetic, worked out on each machine.
//   Gun     points where the player's rotate buttons left it, whatever the hull does.
//   Height  the tank moves on a flat plane. Only what is drawn climbs the hills.
//   Health, fuel, ammo and boosts belong to the host, and so does who rolls over whom.
//   What a tank can do beyond driving and shooting is in ToonAbility.

#pragma once

#include "CoreMinimal.h"
#include "Core/ToonTypes.h"
#include "GameFramework/Character.h"
#include "ToonTank.generated.h"

class AToonArena;
class UAudioComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class UToonAbility;

/** Why somebody cannot see a tank. */
enum class EToonCover : uint8
{
	None,
	Smoke,
	Disguise
};

UCLASS()
class TANKYARD_API AToonTank : public ACharacter
{
	GENERATED_BODY()

public:
	explicit AToonTank(const FObjectInitializer& ObjectInitializer);

	/** Host only, before the actor finishes spawning. Supplies is the share of its fuel and ammo it starts with. */
	void Setup(int32 InTankIndex, int32 InColorIndex, int32 InSkinIndex, EToonTeam InTeam, float Supplies = 1.f);

	/** Host only. The same driver in the same place goes on in another tank: whole, loaded, and with Supplies like in Setup. */
	void ChangeInto(int32 NewTankIndex, float Supplies);

	// ---- Controls: the player's own controller or a bot ----

	/** X is up the screen, Y is across it. Length 0 to 1. */
	void SetDriveInput(const FVector2D& Direction) { DriveInput = Direction.GetClampedToMaxSize(1.); }

	/** -1 turns the gun left, 1 turns it right, both as fast as this tank can. */
	void SetGunInput(float Turn) { GunInput = FMath::Clamp(Turn, -1.f, 1.f); }

	/** Goes up with every shot. For whoever has to know whether one has really left the barrel. */
	uint8 GetShotCounter() const { return ShotCounter; }

	/** Turns the gun to this direction in the world, as fast as this tank can, and stops there. Without one, SetGunInput decides. */
	void SetAimInput(const TOptional<float>& Yaw, float MostDegreesPerSecond = MAX_flt) { AimInput = Yaw; AimRate = MostDegreesPerSecond; }
	void SetTrigger(bool bHeld) { bTriggerHeld = bHeld; }

	// ---- State ----

	const FToonTankRow& GetSpec() const { return Spec; }
	int32 GetTankIndex() const { return TankIndex; }
	int32 GetColorIndex() const { return ColorIndex; }
	bool Has(EToonPassive Passive) const { return Spec.Passive == Passive; }
	UToonAbility& GetAbility() const { return *Ability; }

	bool IsDead() const { return bDead; }

	/** Dead, and flat. */
	bool IsCrushed() const { return bCrushed; }

	/** None unless this is a team match. */
	EToonTeam GetTeam() const { return Team; }
	bool IsFriend(const AToonTank& Other) const { return Team != EToonTeam::None && Team == Other.Team && &Other != this; }

	/** Alive and on another side. */
	bool IsEnemy(const AToonTank& Other) const { return &Other != this && !Other.IsDead() && !IsFriend(Other); }

	/** Crushers roll over light tanks. */
	bool CanCrush(const AToonTank& Other) const { return Has(EToonPassive::Crusher) && Other.Spec.Weight == EToonWeight::Light && !IsFriend(Other); }

	/** Where it is drawn: the ground below its middle, with hills. */
	FVector GetGroundPoint() const;
	bool IsOnHighGround() const;

	/** True when a shell would get as far as this place. Shells fly further down from a hill. */
	bool CanReach(const FVector& Target) const;

	/** Alive while the fight is on. */
	bool CanAct() const;

	/** A stunned tank can neither drive, turn its gun nor shoot. */
	bool IsStunned() const;
	bool IsInControl() const { return CanAct() && !IsStunned(); }
	bool IsBurning() const;

	/** On a pond, where only amphibious tanks can go. */
	bool IsSwimming() const;

	/** Where the driver steers to, or where the gun points while it stands. */
	FVector GetDriveDirection() const;

	// ---- Who sees it ----

	/** What hides this tank from another one. Friends always see it, and so does everybody who is out of the round. */
	EToonCover GetCoverFrom(const AToonTank* Viewer) const;
	bool IsHiddenFrom(const AToonTank* Viewer) const { return GetCoverFrom(Viewer) != EToonCover::None; }

	/** Whether a player finds this tank on the map: the own one and friends always, everybody else only while the player's radar works. */
	bool IsOnMapOf(const AToonTank& Viewer) const;

	/** The tank of the player at this screen. Null when they have none. */
	static const AToonTank* GetLocalViewer(const UWorld* World);

	/** Drawn on this screen as the tank it is. */
	bool IsShown() const { return bShown; }

	/** Everything that is drawn hangs on this. */
	USceneComponent& GetVisual() const { return *Visual; }

	/** How deep it sits in its trench, in cm. */
	float GetSink() const;

	float GetHealth() const { return Health; }
	float GetHealthFraction() const { return Spec.MaxHealth > 0.f ? FMath::Clamp(Health / Spec.MaxHealth, 0.f, 1.f) : 0.f; }
	float GetShield() const { return Shield; }
	float GetFuelFraction() const { return Fuel / 255.f; }

	/** Shots left. Only the host and the driver know. */
	int32 GetAmmo() const;
	float GetAmmoFraction() const { return float(GetAmmo()) / FMath::Max(Spec.MaxAmmo, 1); }

	/** How hot a mini-gun is, 0 to 1. At 1 it stops until it has cooled down. */
	float GetHeat() const { return Heat; }
	bool IsOverheated() const { return bOverheated; }

	/** Loaded, cool, and nothing else is using the barrel. */
	bool CanFire() const;

	/** Seconds left of a timed boost. */
	float GetBoostSeconds(EToonPickupType Type) const;

	/** 0 right after a shot, 1 when the next shell is loaded. */
	float GetReloadFraction() const;
	float GetFireInterval() const;

	float GetDriveSpeed() const;

	/** World direction of the gun. */
	float GetGunYaw() const { return GunYaw; }

	// ---- Host only ----

	/** Friends cannot hurt each other. */
	void TakeHit(float Damage, AController* From, EToonWeapon Weapon = EToonWeapon::Shell);

	/** A crusher has driven over this one. */
	void Crush(AController* By);

	/** Everything stops for a moment. A tank that has just been stunned cannot be stunned again at once. */
	void Stun(float Seconds);

	/** Burns for a while, and whoever lit it gets the credit. */
	void Ignite(AController* By);

	/** Something shoves it away. */
	void Push(const FVector& Velocity);

	/** Health, fuel and ammo from a wreck. */
	void Salvage();

	/** Full damage in the middle of an explosion, a third at the edge. Whoever caused it is safe. */
	static void Blast(UWorld& World, const FVector& Location, float Radius, float Damage, float BlockDamage, AController* From, EToonWeapon Weapon, const AToonTank* DirectHit = nullptr);

	/** Seconds since the last hit. */
	float GetSecondsSinceHit() const { return SinceHit; }

	/** False when it would do nothing, so the pickup stays for someone who needs it. */
	bool ApplyPickup(EToonPickupType Type);

	// ---- Engine ----

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	double GetServerTime() const;

private:
	void ApplyLook();

	/** Every machine: a gun that is cool and loaded, and a puff to notice it by. */
	void StartAsNewTank();

	/** Host: the closest place where a tank of this size and kind fits, for one that has just grown or can no longer swim. */
	void FindRoom();
	void TickDriver(float DeltaTime);
	void TickHost(float DeltaTime);
	void TickVisuals(float DeltaTime);
	void UpdateAimLine();

	/** Decides what this screen shows: the tank, a tree, or nothing at all. */
	void UpdateCover();
	void TickHeat(float DeltaTime);

	/** Lets crushers drive onto light tanks instead of stopping at them. Every machine does this for itself. */
	void MakeWay();

	void RollOverLightTanks();
	void RollOverTrees();
	void RamBlocks(float DeltaTime);
	void TickBurning(float DeltaTime);
	void TickSelfRepair(float DeltaTime);
	void SetFuel(float Fraction);
	void Heal(float Amount);

	const AToonArena* GetArena() const;

	void PullTrigger();
	void LaunchShells(uint16 PackedYaw, uint8 Shot, bool bDealsDamage);
	void Die(AController* Killer, EToonWeapon Weapon);

	UFUNCTION(Server, Reliable)
	void ServerFire(uint16 PackedYaw, uint8 Shot);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastFire(uint16 PackedYaw, uint8 Shot);

	UFUNCTION()
	void OnRep_Look() { ApplyLook(); }

	UFUNCTION()
	void OnRep_TankIndex(uint8 OldIndex);

	UFUNCTION()
	void OnRep_Health(float OldHealth);

	UFUNCTION()
	void OnRep_Shield(float OldShield);

	UFUNCTION()
	void OnRep_Dead();

	// ---- Parts ----

	/** Hangs below the network-smoothed mesh component, so the art glides while collision snaps. */
	UPROPERTY(VisibleAnywhere, Category = "Tank")
	TObjectPtr<USceneComponent> Visual;

	UPROPERTY(VisibleAnywhere, Category = "Tank")
	TObjectPtr<UStaticMeshComponent> Hull;

	UPROPERTY(VisibleAnywhere, Category = "Tank")
	TObjectPtr<UStaticMeshComponent> Turret;

	UPROPERTY(VisibleAnywhere, Category = "Tank")
	TObjectPtr<UStaticMeshComponent> Bubble;

	/** In the colour of the team, on the ground around the tank. */
	UPROPERTY(VisibleAnywhere, Category = "Tank")
	TObjectPtr<UStaticMeshComponent> TeamRing;

	/** Shown instead of the tank while it is disguised. */
	UPROPERTY(VisibleAnywhere, Category = "Tank")
	TObjectPtr<UStaticMeshComponent> Prop;

	UPROPERTY(VisibleAnywhere, Category = "Tank")
	TObjectPtr<UToonAbility> Ability;

	/** Dots that show where the next shell will go. Only on the player's own tank. */
	UPROPERTY(VisibleAnywhere, Category = "Tank")
	TObjectPtr<UInstancedStaticMeshComponent> AimDots;

	/** How far the next shell's explosion will reach. Also only for the player, and only for guns that fire bombs. */
	UPROPERTY(VisibleAnywhere, Category = "Tank")
	TObjectPtr<UStaticMeshComponent> BlastRing;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Paint;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Engine;

	// ---- Replicated ----

	/** Changes during an arms race. Stays above Health, so a phone knows about the new tank before its health. */
	UPROPERTY(ReplicatedUsing = OnRep_TankIndex)
	uint8 TankIndex = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Look)
	uint8 ColorIndex = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Look)
	uint8 SkinIndex = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Look)
	EToonTeam Team = EToonTeam::None;

	UPROPERTY(ReplicatedUsing = OnRep_Health)
	float Health = 100.f;

	UPROPERTY(ReplicatedUsing = OnRep_Shield)
	float Shield = 0.f;

	/** 0 to 255, for the driver only. */
	UPROPERTY(Replicated)
	uint8 Fuel = 255;

	/** For the driver only. Shots left after the one in HandledShot. */
	UPROPERTY(Replicated)
	uint16 Ammo = 1;

	/** The last shot the host has heard of. The driver's phone may already be a few further. */
	UPROPERTY(Replicated)
	uint8 HandledShot = 0;

	// Server times at which the boosts end.
	UPROPERTY(Replicated)
	float SpeedUntil = 0.f;

	UPROPERTY(Replicated)
	float DamageUntil = 0.f;

	// And at which the trouble ends.
	UPROPERTY(Replicated)
	float StunnedUntil = 0.f;

	UPROPERTY(Replicated)
	float BurningUntil = 0.f;

	/** For the driver only. Nobody else should know who can see them. */
	UPROPERTY(Replicated)
	float RadarUntil = 0.f;

	UPROPERTY(Replicated)
	uint16 PackedGunYaw = 0;

	UPROPERTY(Replicated)
	bool bCrushed = false;

	UPROPERTY(ReplicatedUsing = OnRep_Dead)
	bool bDead = false;

	// ---- Local ----

	FToonTankRow Spec;

	FVector2D DriveInput = FVector2D::ZeroVector;
	float GunInput = 0.f;
	TOptional<float> AimInput;
	float AimRate = MAX_flt;
	float GunHeldFor = 0.f;
	bool bTriggerHeld = false;

	float GunYaw = 0.f;
	float HullYaw = 0.f;
	double LastShotTime = -100.;
	double LastClickTime = -100.;
	uint8 ShotCounter = 0;

	/** Every machine works this out from the shots it sees. */
	float Heat = 0.f;
	bool bOverheated = false;

	/** Host: earliest moment the next shot counts. Stops a hacked client from firing faster. */
	double NextAllowedShot = 0.;
	float ExactFuel = 1.f;

	/** Host: how long a crusher has been on top of this one. */
	float SqueezedFor = 0.f;
	bool bSqueezed = false;

	float SinceHit = 100.f;
	float BurnDelay = 0.f;
	float RepairDelay = 0.f;
	TWeakObjectPtr<AController> BurntBy;

	mutable TWeakObjectPtr<const AToonArena> Arena;

	bool bShown = true;

	/** The frame in which it became another tank. A different health is no hit then. */
	uint64 ChangedInFrame = 0;

	// Animation
	float Recoil = 0.f;
	float Flash = 0.f;
	float Lean = 0.f;
	float LastSpeed = 0.f;
	float DustGap = 0.f;
	float SmokeDelay = 0.f;
	float SparkleDelay = 0.f;
	float DeadFor = 0.f;
	FQuat GroundTilt = FQuat::Identity;
};
