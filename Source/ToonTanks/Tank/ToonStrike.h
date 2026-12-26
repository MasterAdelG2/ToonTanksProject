// An artillery strike: a circle on the ground as a warning, then shells that fall into it.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ToonStrike.generated.h"

class AToonTank;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;

UCLASS()
class TOONTANKS_API AToonStrike : public AActor
{
	GENERATED_BODY()

public:
	AToonStrike();

	/** Host */
	static void Call(AToonTank& By, const FVector& Target);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	void Land(int32 Shell);

	UPROPERTY(VisibleAnywhere, Category = "Strike")
	TObjectPtr<UStaticMeshComponent> Circle;

	UPROPERTY(VisibleAnywhere, Category = "Strike")
	TObjectPtr<UInstancedStaticMeshComponent> Falling;

	/** Every machine works out the same places from this. */
	UPROPERTY(Replicated)
	uint8 Seed = 0;

	/** Server time at which it was called. */
	UPROPERTY(Replicated)
	float CalledAt = 0.f;

	TWeakObjectPtr<AController> Caller;
	TArray<FVector> Places;
	int32 Landed = 0;
};
