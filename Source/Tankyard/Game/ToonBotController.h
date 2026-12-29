// Fills empty seats and makes practice possible on one phone. Uses the same controls a person has:
// a stick, two gun buttons and a trigger.

#pragma once

#include "AIController.h"
#include "CoreMinimal.h"
#include "Game/ToonBrain.h"
#include "ToonBotController.generated.h"

UCLASS()
class TANKYARD_API AToonBotController : public AAIController
{
	GENERATED_BODY()

public:
	AToonBotController();

	virtual void Tick(float DeltaTime) override;

	/** The tank turns the gun, not the AI framework. */
	virtual void UpdateControlRotation(float DeltaTime, bool bUpdatePawn = true) override {}

protected:
	virtual void OnPossess(APawn* InPawn) override;

private:
	/** Forgets all plans. */
	void StartThinking();

	FToonBrain Brain;

	/** The tank the plans were made for. */
	int32 LastTank = INDEX_NONE;
};
