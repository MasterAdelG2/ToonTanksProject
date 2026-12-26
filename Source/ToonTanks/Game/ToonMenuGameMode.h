// The main menu map: no match, only the showroom and the menu screens.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "ToonMenuGameMode.generated.h"

class UInputAction;
class UInputMappingContext;
class UToonMenuScreen;

UCLASS()
class TOONTANKS_API AToonMenuGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AToonMenuGameMode();

	virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override {}
};

UCLASS()
class TOONTANKS_API AToonMenuController : public APlayerController
{
	GENERATED_BODY()

public:
	AToonMenuController();

	virtual void BeginPlay() override;

protected:
	virtual void SetupInputComponent() override;

private:
	void HandleBack();

	UPROPERTY(Transient)
	TObjectPtr<UToonMenuScreen> Menu;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> BackAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> Mapping;
};
