// The menu during a match. The fight does not stop for it.

#pragma once

#include "CoreMinimal.h"
#include "UI/ToonScreen.h"
#include "ToonPauseScreen.generated.h"

UCLASS()
class TANKYARD_API UToonPauseScreen : public UToonScreen
{
	GENERATED_BODY()

protected:
	virtual TSharedRef<SWidget> Build() override;
};

/** For the guests while the host is in another app: the match stands still. */
UCLASS()
class TANKYARD_API UToonHostAwayScreen : public UToonScreen
{
	GENERATED_BODY()

protected:
	virtual TSharedRef<SWidget> Build() override;
};
