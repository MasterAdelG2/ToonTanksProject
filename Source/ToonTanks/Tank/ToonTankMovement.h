// Drives a tank on a flat plane. Built on the character movement component because that already
// handles prediction on the player's phone, correction from the host and smoothing for everyone else.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ToonTankMovement.generated.h"

UCLASS()
class TOONTANKS_API UToonTankMovement : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UToonTankMovement();

	virtual float GetMaxSpeed() const override;
	virtual float GetMaxAcceleration() const override;
	virtual float GetMaxBrakingDeceleration() const override;
	virtual void CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration) override;

	/** The collision shape is round, so the actor never needs to turn. Hull and gun turn on their own. */
	virtual void PhysicsRotation(float DeltaTime) override {}

	// When a packet gets lost, the host and a guest disagree about where the guest's tank is, and the host is right.
	// The tank itself goes there at once. What its driver sees glides there, a jump would feel like a bump.
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual bool ClientUpdatePositionAfterServerUpdate() override;

private:
	FVector Slip = FVector::ZeroVector;
	FVector LastPlace = FVector::ZeroVector;
};
