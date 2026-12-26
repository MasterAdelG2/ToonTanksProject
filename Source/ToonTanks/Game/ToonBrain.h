// How a bot thinks: watch a tank, answer with the controls a person would press.
// Bots use it on the host. Automated tests use it to play through the real touch controls of a phone.

#pragma once

#include "CoreMinimal.h"
#include "Core/ToonTypes.h"
#include "UObject/WeakObjectPtrTemplates.h"

class AToonArena;
class AToonTank;
class UWorld;

class FToonBrain
{
public:
	struct FControls
	{
		FVector2D Drive = FVector2D::ZeroVector;
		float Gun = 0.f;
		bool bTrigger = false;

		/** Where it wants the gun to point. A person says this with the aim stick. */
		TOptional<float> Aim;

		/** Press the ability button. The target is for artillery. */
		bool bAbility = false;
		FVector Target = FVector::ZeroVector;
	};

	/** Call for every new tank. */
	void Reset(const UWorld* World, EToonBotLevel InLevel = EToonBotLevel::Normal);

	FControls Tick(const AToonTank& Tank, float DeltaTime);

private:
	void Think(const AToonTank& Tank);
	FVector2D Drive(const AToonTank& Tank, float DeltaTime);
	void Shoot(const AToonTank& Tank, float DeltaTime, FControls& Out);
	void UseAbility(const AToonTank& Tank, float DeltaTime, FControls& Out);

	/** The way out when a tank that could roll over this one comes close. Zero while there is no danger. */
	static FVector RunFrom(const AToonTank& Tank);
	void GoTo(const AToonTank& Tank, const FVector& Goal);

	/** Somewhere else, at least this far from the enemy. */
	void Wander(const AToonTank& Tank, float FromEnemy);

	TWeakObjectPtr<AToonTank> Enemy;
	TWeakObjectPtr<const AToonArena> Arena;

	TArray<FVector> Path;
	int32 PathIndex = 0;

	float ThinkDelay = 0.f;
	float StrafeDelay = 0.f;
	float StuckFor = 0.f;
	float SeenFor = 0.f;

	float AbilityDelay = 0.f;

	/** Waits in disguise while above zero. */
	float HideFor = 0.f;

	/** Dug in with nobody to shoot at. */
	float LonelyFor = 0.f;

	/** Counts down a burst of fire while above zero, then a pause while below. Nobody holds the trigger all the time. */
	float Burst = 1.f;

	/** Aim error in degrees. Wanders, so bots miss like people do. */
	float AimError = 0.f;
	float AimErrorDelay = 0.f;

	EToonBotLevel Level = EToonBotLevel::Normal;

	/** 0 is clumsy, 1 is sharp. Different for every bot, within what its level allows. */
	float Skill = 0.5f;
};
