// A mine. Only the side that laid it can see it, and tanks with the Scout ability, which also clear it by driving there.

#pragma once

#include "CoreMinimal.h"
#include "Core/ToonTypes.h"
#include "GameFramework/Actor.h"
#include "ToonMine.generated.h"

class AToonPlayerState;
class AToonTank;
class UStaticMeshComponent;

UCLASS()
class TANKYARD_API AToonMine : public AActor
{
	GENERATED_BODY()

public:
	AToonMine();

	/** Host: puts one down under a tank. */
	static AToonMine* Lay(AToonTank& By);

	/** Null means somebody who is out of the round: they see everything. */
	bool IsSeenBy(const AToonTank* Viewer) const;

	/** Belongs to somebody else's side. */
	bool IsHostileTo(const AToonTank& Tank) const;
	bool IsGone() const { return bGone; }

	/** Host: goes away without a bang. */
	void Vanish() { Go(EEnd::Vanished); }
	bool IsLaidBy(const AToonPlayerState& Player) const { return Layer == &Player; }

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	enum class EEnd : uint8 { Vanished, Cleared, Exploded };

	void Go(EEnd How);

	UFUNCTION(NetMulticast, Reliable)
	void MulticastGone(uint8 How);

	UPROPERTY(VisibleAnywhere, Category = "Mine")
	TObjectPtr<UStaticMeshComponent> Body;

	/** Shows friends and scouts how close is too close. */
	UPROPERTY(VisibleAnywhere, Category = "Mine")
	TObjectPtr<UStaticMeshComponent> Ring;

	UPROPERTY(Replicated)
	TObjectPtr<AToonPlayerState> Layer;

	TWeakObjectPtr<AController> LayerController;
	float Age = 0.f;
	bool bGone = false;
};
