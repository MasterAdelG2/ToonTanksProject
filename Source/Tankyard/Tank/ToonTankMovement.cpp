#include "Tank/ToonTankMovement.h"

#include "Components/SkeletalMeshComponent.h"
#include "Core/ToonSettings.h"
#include "GameFramework/Character.h"
#include "Tank/ToonAbility.h"
#include "Tank/ToonTank.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonTankMovement)

UToonTankMovement::UToonTankMovement()
{
	// "Flying" on a horizontal plane: no gravity and no floor checks, which keeps ten tanks cheap on a phone.
	DefaultLandMovementMode = MOVE_Flying;
	GravityScale = 0.f;
	MaxStepHeight = 0.f;
	bConstrainToPlane = true;
	SetPlaneConstraintNormal(FVector::UpVector);

	bOrientRotationToMovement = false;
	bUseControllerDesiredRotation = false;
	bEnablePhysicsInteraction = false;

	// Roll to a stop at a steady rate instead of snapping to a halt.
	bUseSeparateBrakingFriction = true;
	BrakingFriction = 0.6f;

	NetworkSmoothingMode = ENetworkSmoothingMode::Exponential;
	NetworkSimulatedSmoothLocationTime = 0.08f;
	ListenServerNetworkSimulatedSmoothLocationTime = 0.05f;
}

float UToonTankMovement::GetMaxSpeed() const
{
	const AToonTank* Tank = Cast<AToonTank>(CharacterOwner);
	return Tank ? Tank->GetDriveSpeed() : 0.f;
}

float UToonTankMovement::GetMaxAcceleration() const
{
	const AToonTank* Tank = Cast<AToonTank>(CharacterOwner);
	const float Kick = Tank && Tank->GetAbility().IsOn(EToonActive::Charge) ? 6.f : 1.f;
	return Tank ? Tank->GetSpec().Acceleration * Kick : 0.f;
}

float UToonTankMovement::GetMaxBrakingDeceleration() const
{
	return GetMaxAcceleration() * UToonSettings::Get().DriveBrakes;
}

void UToonTankMovement::CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration)
{
	// Friction decides how fast the direction of travel follows the stick. Quick tanks grip, heavy ones drift a little.
	const AToonTank* Tank = Cast<AToonTank>(CharacterOwner);
	const float Grip = Tank ? UToonSettings::Get().DriveGrip * Tank->GetSpec().Acceleration / FMath::Max(Tank->GetSpec().MoveSpeed, 1.f) : 6.f;
	Super::CalcVelocity(DeltaTime, Grip, false, BrakingDeceleration);
}

bool UToonTankMovement::ClientUpdatePositionAfterServerUpdate()
{
	const FNetworkPredictionData_Client_Character* Data = GetPredictionData_Client_Character();
	const bool bCorrected = Data && Data->bUpdatePosition;
	const bool bReplayed = Super::ClientUpdatePositionAfterServerUpdate();
	if (bCorrected && UpdatedComponent && !LastPlace.IsZero())
	{
		Slip += LastPlace - UpdatedComponent->GetComponentLocation();
		if (Slip.Size2D() > 300.)
		{
			Slip = FVector::ZeroVector; // put somewhere else on purpose
		}
	}
	return bReplayed;
}

void UToonTankMovement::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (CharacterOwner && UpdatedComponent && CharacterOwner->GetLocalRole() == ROLE_AutonomousProxy)
	{
		LastPlace = UpdatedComponent->GetComponentLocation();
		if (!Slip.IsZero())
		{
			Slip = FMath::VInterpTo(Slip, FVector::ZeroVector, DeltaTime, 10.f);
			Slip = Slip.IsNearlyZero(0.5) ? FVector::ZeroVector : Slip;
			CharacterOwner->GetMesh()->SetRelativeLocation(CharacterOwner->GetBaseTranslationOffset() + UpdatedComponent->GetComponentRotation().UnrotateVector(Slip));
		}
	}
}
