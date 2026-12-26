// Something useful lying in the arena. Drive over it to take it. The game mode puts them down at random places.

#pragma once

#include "CoreMinimal.h"
#include "Core/ToonTypes.h"
#include "GameFramework/Actor.h"
#include "ToonPickup.generated.h"

class AToonTank;
class USphereComponent;
class UStaticMeshComponent;

UCLASS()
class TOONTANKS_API AToonPickup : public AActor
{
	GENERATED_BODY()

public:
	AToonPickup();

	EToonPickupType GetType() const { return Type; }

	/** False once somebody has it, while it is only here to say goodbye. */
	bool IsAvailable() const { return bAvailable; }

	/** Host: goes away without anybody getting it. */
	void Vanish();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	/** What the tanks in the fight are running out of comes up more often. */
	static EToonPickupType PickType(const UWorld* World);

	/** Host: hands the item to a tank that is standing on it. */
	void TryGive(AToonTank* Tank);

	UFUNCTION(NetMulticast, Reliable)
	void MulticastTaken(EToonPickupType Taken, AToonTank* By);

	UPROPERTY(VisibleAnywhere, Category = "Pickup")
	TObjectPtr<USphereComponent> Trigger;

	UPROPERTY(VisibleAnywhere, Category = "Pickup")
	TObjectPtr<UStaticMeshComponent> Item;

	UPROPERTY(Replicated)
	EToonPickupType Type = EToonPickupType::Fuel;

	UPROPERTY(Replicated)
	bool bAvailable = true;

	float Age = 0.f;
	float Phase = 0.f;

	/** 0 to 1: pops up when it appears, shrinks away when it leaves. */
	float Size = 0.f;

	/** Height of the ground here. */
	float Ground = 0.f;
};
