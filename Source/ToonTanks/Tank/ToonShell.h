// A flying shell. Not replicated: every machine launches its own copy from the same shot message,
// and only the host's copy hurts anyone.

#pragma once

#include "CoreMinimal.h"
#include "CollisionQueryParams.h"
#include "GameFramework/Actor.h"
#include "ToonShell.generated.h"

class AToonArena;
class AToonTank;
class UStaticMeshComponent;

struct FToonShellSettings
{
	float Damage = 0.f;

	/** Damage to crates and cracked walls. */
	float BlockDamage = 0.f;

	/** How far it flies over level ground. */
	float Range = 1500.f;
	float Speed = 2300.f;
	float Radius = 12.f;
	float SplashRadius = 0.f;

	/** Tanks it may still go through. */
	int32 Pierce = 0;

	/** Walls it may still jump off. */
	int32 Bounces = 0;
	bool bPower = false;

	/** True only for the copy that decides about hits. */
	bool bDealsDamage = false;
};

UCLASS()
class TOONTANKS_API AToonShell : public AActor
{
	GENERATED_BODY()

public:
	AToonShell();

	static AToonShell* Launch(AToonTank& Shooter, const FVector& Muzzle, float Yaw, const FToonShellSettings& Settings);

	/** New direction after jumping off a wall. The aiming dots use it too. */
	static FVector Bounce(const FVector& Direction, const FVector& Normal);

	virtual void Tick(float DeltaTime) override;

private:
	/** Moves along the sweep, through tanks and off walls if it can. Returns false when the shell is gone. */
	bool Advance(float Distance);
	void Impact(const FHitResult& Hit);
	void Explode(const FVector& Location, const AToonTank* DirectHit);

	/** Whose shell this is now. It flies past them and their friends. */
	void BelongTo(AToonTank& Tank);

	/** A reflector throws it back, and it can hit whoever fired it. */
	void Reflect(AToonTank& Mirror, const FVector& Location);

	/** Glides down from a hill, or up onto one. */
	void FollowGround(float Distance);

	UPROPERTY(VisibleAnywhere, Category = "Shell")
	TObjectPtr<UStaticMeshComponent> Mesh;

	TWeakObjectPtr<AToonTank> Shooter;
	TWeakObjectPtr<AController> ShooterController;
	TWeakObjectPtr<const AToonArena> Arena;

	/** Leaves out the owner and their team. */
	FCollisionQueryParams Query;

	FToonShellSettings Settings;
	FVector Direction = FVector::ForwardVector;
	float RangeLeft = 0.f;
	float TrailGap = 0.f;

	/** Height of the ground below the gun when it was fired. */
	float GunHeight = 0.f;

	/** Height it is drawn at, above the plane. */
	float Lift = 0.f;
};
