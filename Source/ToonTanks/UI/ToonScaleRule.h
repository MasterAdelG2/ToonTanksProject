// Decides how big the interface is drawn. Set in DefaultEngine.ini.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DPICustomScalingRule.h"
#include "ToonScaleRule.generated.h"

/**
 * Every screen is laid out for at least 1920 x 1080. Wide phones get extra room at the sides,
 * tablets and open foldables get it above and below.
 */
UCLASS()
class TOONTANKS_API UToonScaleRule : public UDPICustomScalingRule
{
	GENERATED_BODY()

public:
	virtual float GetDPIScaleBasedOnSize(FIntPoint Size) const override
	{
		return FMath::Max(0.1f, FMath::Min(Size.X / 1920.f, Size.Y / 1080.f));
	}
};
