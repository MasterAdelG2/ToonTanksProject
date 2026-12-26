// What other players' games learn about this device when it joins a match.

#pragma once

#include "CoreMinimal.h"
#include "Engine/LocalPlayer.h"
#include "ToonLocalPlayer.generated.h"

/**
 * By default Unreal sends the name of the PC, and an ID made from it, to everyone in the match. This game needs neither: the name
 * a player chose follows with AToonPlayerController::ServerSetProfile. DefaultEngine.ini names this class as LocalPlayerClassName.
 */
UCLASS()
class TOONTANKS_API UToonLocalPlayer : public ULocalPlayer
{
	GENERATED_BODY()

public:
	virtual FString GetNickname() const override { return FString(); }
	virtual FUniqueNetIdRepl GetPreferredUniqueNetId() const override { return FUniqueNetIdRepl(); }
};
