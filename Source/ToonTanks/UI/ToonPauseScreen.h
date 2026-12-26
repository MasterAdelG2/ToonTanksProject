// The menu during a match. The fight does not stop for it.

#pragma once

#include "CoreMinimal.h"
#include "UI/ToonScreen.h"
#include "ToonPauseScreen.generated.h"

UCLASS()
class TOONTANKS_API UToonPauseScreen : public UToonScreen
{
	GENERATED_BODY()

protected:
	virtual TSharedRef<SWidget> Build() override;
};
