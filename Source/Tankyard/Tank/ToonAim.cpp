#include "Tank/ToonAim.h"

#include "Core/ToonSettings.h"
#include "Core/ToonTypes.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerState.h"
#include "Tank/ToonTank.h"

float ToonAim::TurnTowards(float Yaw, float Wanted, float MaxStep)
{
	const float Rest = FMath::FindDeltaAngleDegrees(Yaw, Wanted);
	return FRotator::NormalizeAxis(FMath::Abs(Rest) <= MaxStep ? Wanted : Yaw + FMath::Sign(Rest) * MaxStep);
}

float ToonAim::LeadYaw(const FVector& From, const FVector& Target, const FVector& Velocity, float ShellSpeed, float Barrel, float Late)
{
	const FVector Way = (Target - From) * FVector(1., 1., 0.);
	const FVector Drive = Velocity * FVector(1., 1., 0.);
	FVector Meet = Way;
	for (int32 Try = 0; Try < 5; ++Try)
	{
		const double Seconds = Late + FMath::Max(0., Meet.Size() - Barrel) / FMath::Max(ShellSpeed, 1.f);
		Meet = Way + Drive * Seconds;
	}
	return float((Meet.IsNearlyZero() ? Way : Meet).Rotation().Yaw);
}

float ToonAim::LeadYaw(const AToonTank& Tank, const AToonTank& Target)
{
	// A guest sees the others a little late, and the host hears of the shot a little late.
	const APlayerState* Driver = Tank.HasAuthority() ? nullptr : Tank.GetPlayerState();
	const float Late = Driver ? FMath::Min(Driver->GetPingInMilliseconds() * 0.001f, 0.25f) : 0.f;
	return LeadYaw(Tank.GetActorLocation(), Target.GetActorLocation(), Target.GetVelocity(), Tank.GetSpec().ShellSpeed, Tank.GetSpec().MuzzleLength, Late);
}

bool ToonAim::HasLineOfFire(const AToonTank& Tank, const AToonTank& Target)
{
	FCollisionQueryParams Query(SCENE_QUERY_STAT(ToonLineOfFire), false, &Tank);
	Query.AddIgnoredActor(&Target);
	for (TActorIterator<AToonTank> It(Tank.GetWorld()); It; ++It)
	{
		if (Tank.IsFriend(**It))
		{
			Query.AddIgnoredActor(*It);
		}
	}
	FHitResult Hit;
	const FVector From(Tank.GetActorLocation().X, Tank.GetActorLocation().Y, ToonRules::PlaneZ);
	const FVector To(Target.GetActorLocation().X, Target.GetActorLocation().Y, ToonRules::PlaneZ);
	return !Tank.GetWorld()->SweepSingleByChannel(Hit, From, To, FQuat::Identity, ECC_ToonShell, FCollisionShape::MakeSphere(Tank.GetSpec().ShellRadius), Query);
}

bool ToonAim::CanHit(const AToonTank& Tank, const AToonTank& Target)
{
	return Tank.IsEnemy(Target) && !Target.IsHiddenFrom(&Tank) && Tank.CanReach(Target.GetActorLocation()) && HasLineOfFire(Tank, Target);
}

AToonTank* ToonAim::FindTarget(const AToonTank& Tank, float Yaw, const AToonTank* Before)
{
	const UToonSettings& Settings = UToonSettings::Get();
	const FVector Here = Tank.GetActorLocation();
	AToonTank* Best = nullptr;
	float BestScore = MAX_flt;
	for (TActorIterator<AToonTank> It(Tank.GetWorld()); It; ++It)
	{
		// Some players point at the tank, others already in front of it. Both mean this one.
		const FVector There = It->GetActorLocation();
		const float Off = FMath::Min(FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, float((There - Here).Rotation().Yaw))), FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, LeadYaw(Tank, **It))));
		const bool bBefore = *It == Before;
		const float Score = Off * (bBefore ? 0.5f : 1.f) + float(FVector::Dist2D(Here, There)) / FMath::Max(Tank.GetSpec().Range, 1.f) * 5.f;
		if (Off < (bBefore ? Settings.AimHelpKeepAngle : Settings.AimHelpAngle) && Score < BestScore && CanHit(Tank, **It))
		{
			Best = *It;
			BestScore = Score;
		}
	}
	return Best;
}

AToonTank* ToonAim::FindNearest(const AToonTank& Tank)
{
	AToonTank* Best = nullptr;
	double BestDistance = MAX_dbl;
	for (TActorIterator<AToonTank> It(Tank.GetWorld()); It; ++It)
	{
		const double Distance = FVector::Dist2D(Tank.GetActorLocation(), It->GetActorLocation());
		if (Distance < BestDistance && CanHit(Tank, **It))
		{
			Best = *It;
			BestDistance = Distance;
		}
	}
	return Best;
}

float ToonAim::GetTolerance(const AToonTank& Tank, const AToonTank& Target)
{
	const double Distance = FMath::Max(1., FVector::Dist2D(Tank.GetActorLocation(), Target.GetActorLocation()));
	return FMath::Clamp(FMath::RadiansToDegrees(float(FMath::Atan2(Target.GetSpec().Radius * 0.7, Distance))), 1.f, 20.f);
}
