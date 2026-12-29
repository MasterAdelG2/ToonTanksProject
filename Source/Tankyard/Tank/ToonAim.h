// The maths of aiming: where to point a gun, and at whom. Shared by the aim help of the players and by the bots.

#pragma once

#include "CoreMinimal.h"

class AToonTank;

namespace ToonAim
{
	/** One step of a gun on its way to a direction, the short way round. It stops exactly there. Degrees. */
	float TurnTowards(float Yaw, float Wanted, float MaxStep);

	/**
	 * The direction in which a shell meets something that moves. The shell starts at the end of the barrel.
	 * Late is the time until it is really on its way, which is the ping for a guest.
	 */
	float LeadYaw(const FVector& From, const FVector& Target, const FVector& Velocity, float ShellSpeed, float Barrel = 0.f, float Late = 0.f);

	/** The same for a tank that shoots at another one. */
	float LeadYaw(const AToonTank& Tank, const AToonTank& Target);

	/** Nothing is in the way of a shell. Friends are not, shells fly past them. */
	bool HasLineOfFire(const AToonTank& Tank, const AToonTank& Target);

	/** An enemy the tank sees and could hit right now. */
	bool CanHit(const AToonTank& Tank, const AToonTank& Target);

	/** The enemy a player means who aims in this direction. The one from before is kept a little longer. Null when there is none. */
	AToonTank* FindTarget(const AToonTank& Tank, float Yaw, const AToonTank* Before);

	/** The closest enemy that can be hit. */
	AToonTank* FindNearest(const AToonTank& Tank);

	/** How far off the gun may be to still hit this tank well, in degrees. */
	float GetTolerance(const AToonTank& Tank, const AToonTank& Target);
}
