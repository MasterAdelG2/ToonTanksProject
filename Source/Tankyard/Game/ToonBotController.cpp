#include "Game/ToonBotController.h"

#include "Engine/World.h"
#include "Game/ToonGameMode.h"
#include "Tank/ToonAbility.h"
#include "Tank/ToonTank.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonBotController)

AToonBotController::AToonBotController()
{
	bWantsPlayerState = true;
	bSetControlRotationFromPawnOrientation = false;
	PrimaryActorTick.bCanEverTick = true;
}

void AToonBotController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	StartThinking();
}

void AToonBotController::StartThinking()
{
	const AToonGameMode* Mode = GetWorld()->GetAuthGameMode<AToonGameMode>();
	Brain.Reset(GetWorld(), Mode ? Mode->GetBotLevel() : EToonBotLevel::Normal);
}

void AToonBotController::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (AToonTank* Tank = Cast<AToonTank>(GetPawn()))
	{
		if (Tank->GetTankIndex() != LastTank && LastTank != INDEX_NONE)
		{
			StartThinking(); // became another one in an arms race: the old way may lead through water
		}
		LastTank = Tank->GetTankIndex();
		const FToonBrain::FControls Controls = Brain.Tick(*Tank, DeltaTime);
		Tank->SetDriveInput(Controls.Drive);
		Tank->SetGunInput(Controls.Gun);
		Tank->SetTrigger(Controls.bTrigger);
		if (Controls.bAbility)
		{
			Tank->GetAbility().Press(Controls.Target);
		}
	}
}
