// A cloud of smoke. Tanks inside are hidden from everybody but their friends.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ToonSmoke.generated.h"

class UInstancedStaticMeshComponent;

UCLASS()
class TOONTANKS_API AToonSmoke : public AActor
{
	GENERATED_BODY()

public:
	AToonSmoke();

	/** Host */
	static void Lay(UWorld& World, const FVector& Location);

	/** Is there smoke around this place? */
	static bool Covers(const UWorld* World, const FVector& Location);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	struct FPuff
	{
		FVector Place;
		float Size;
		float Phase;
	};

	/** 0 to 1: billows up, stays, and thins out. */
	float GetThickness() const;

	UPROPERTY(VisibleAnywhere, Category = "Smoke")
	TObjectPtr<UInstancedStaticMeshComponent> Cloud;

	/** Server time */
	UPROPERTY(Replicated)
	float EndsAt = 0.f;

	TArray<FPuff> Puffs;
	TArray<FTransform> Shown;

	/** How flat it is drawn, so players in it still see their own tank. */
	float Flat = 0.f;
};
