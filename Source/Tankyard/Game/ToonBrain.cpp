#include "Game/ToonBrain.h"

#include "Arena/ToonArena.h"
#include "Arena/ToonPickup.h"
#include "Core/ToonSettings.h"
#include "Core/ToonTypes.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/ToonGameState.h"
#include "Tank/ToonAbility.h"
#include "Tank/ToonAim.h"
#include "Tank/ToonTank.h"

namespace
{
	EToonWay WayOf(const AToonTank& Tank)
	{
		return Tank.Has(EToonPassive::Amphibious) ? EToonWay::Swims : Tank.Has(EToonPassive::Crusher) ? EToonWay::Crushes : EToonWay::Normal;
	}
}

void FToonBrain::Reset(const UWorld* World, EToonBotLevel InLevel)
{
	*this = FToonBrain();
	Level = InLevel;
	ThinkDelay = FMath::FRandRange(0.f, 0.3f);
	AbilityDelay = FMath::FRandRange(1.f, 5.f); // not all at the very first moment
	Skill = Level == EToonBotLevel::Easy ? FMath::FRandRange(0.f, 0.2f) : Level == EToonBotLevel::Hard ? FMath::FRandRange(0.75f, 1.f) : FMath::FRandRange(0.1f, 0.7f);
	Arena = AToonArena::Find(World);
}

FToonBrain::FControls FToonBrain::Tick(const AToonTank& Tank, float DeltaTime)
{
	FControls Out;
	if (!Tank.IsInControl() || !Arena.IsValid())
	{
		return Out;
	}

	ThinkDelay -= DeltaTime;
	StrafeDelay -= DeltaTime;
	HideFor -= DeltaTime;
	if (ThinkDelay <= 0.f)
	{
		ThinkDelay = FMath::FRandRange(0.35f, 0.6f);
		Think(Tank);
	}
	Out.Drive = Drive(Tank, DeltaTime);
	Shoot(Tank, DeltaTime, Out);
	UseAbility(Tank, DeltaTime, Out);
	if (HideFor > 0.f && Tank.GetSecondsSinceHit() > 1.f && RunFrom(Tank).IsNearlyZero())
	{
		// A tree does not move, and it only fires when it cannot miss.
		Out.Drive = FVector2D::ZeroVector;
		Out.bTrigger &= SeenFor > 0.9f;
	}
	return Out;
}

FVector FToonBrain::RunFrom(const AToonTank& Tank)
{
	FVector Away = FVector::ZeroVector;
	for (TActorIterator<AToonTank> It(Tank.GetWorld()); It; ++It)
	{
		if (!It->IsDead() && It->CanCrush(Tank))
		{
			const FVector Between = (Tank.GetActorLocation() - It->GetActorLocation()) * FVector(1., 1., 0.);
			const double Gap = Between.Size() - Tank.GetSpec().Radius - It->GetSpec().Radius;
			Away += Between.GetSafeNormal() * FMath::Max(0., 1. - Gap / 330.);
		}
	}
	return Away;
}

void FToonBrain::GoTo(const AToonTank& Tank, const FVector& Goal)
{
	PathIndex = 0;
	Arena->FindPath(Tank.GetActorLocation(), Goal, Path, WayOf(Tank));
}

void FToonBrain::Wander(const AToonTank& Tank, float FromEnemy)
{
	const TArray<FIntPoint>& Spots = Arena->GetGrid().OpenSpots;
	const AToonGameState* State = Tank.GetWorld()->GetGameState<AToonGameState>();
	const float SafeRadius = State ? State->GetZoneRadius() - 400.f : MAX_flt;
	for (int32 Try = 0; Try < 12 && !Spots.IsEmpty(); ++Try)
	{
		const FVector Goal = Arena->GetGrid().ToWorld(Spots[FMath::RandRange(0, Spots.Num() - 1)]);
		const bool bFar = !Enemy.IsValid() || FVector::Dist2D(Goal, Enemy->GetActorLocation()) > FromEnemy;
		if (Goal.Size2D() < SafeRadius && bFar && FVector::Dist2D(Goal, Tank.GetActorLocation()) < 3600.)
		{
			GoTo(Tank, Goal);
			return;
		}
	}
}

void FToonBrain::Think(const AToonTank& Tank)
{
	const FVector Here = Tank.GetActorLocation();

	// Nearest enemy, with a strong preference for one that can be hit right now.
	AToonTank* Best = nullptr;
	double BestScore = MAX_dbl;
	for (TActorIterator<AToonTank> It(Tank.GetWorld()); It; ++It)
	{
		if (!Tank.IsEnemy(**It) || It->IsHiddenFrom(&Tank))
		{
			continue;
		}
		const double Score = FVector::Dist2D(Here, It->GetActorLocation()) * (ToonAim::HasLineOfFire(Tank, **It) ? 1. : 1.8) * (*It == Enemy ? 0.8 : 1.);
		if (Score < BestScore)
		{
			Best = *It;
			BestScore = Score;
		}
	}
	if (Best != Enemy)
	{
		SeenFor = 0.f;
	}
	Enemy = Best;

	// Safety first
	const AToonGameState* State = Tank.GetWorld()->GetGameState<AToonGameState>();
	const float SafeRadius = State ? State->GetZoneRadius() : MAX_flt;
	if (Here.Size2D() > SafeRadius - 350.f)
	{
		const FVector Inside = Here.GetSafeNormal2D() * FMath::Max(0.f, SafeRadius * 0.5f);
		GoTo(Tank, Inside);
		return;
	}

	// Then supplies
	const AToonPickup* Wanted = nullptr;
	double WantedScore = MAX_dbl;
	for (TActorIterator<AToonPickup> It(Tank.GetWorld()); It; ++It)
	{
		// A bot always knows where everybody is, so it leaves the radar to people.
		if (!It->IsAvailable() || It->GetType() == EToonPickupType::Radar || It->GetActorLocation().Size2D() > SafeRadius - 200.f)
		{
			continue;
		}
		double Reach = 850.;
		if (It->GetType() == EToonPickupType::Fuel)
		{
			Reach = Tank.GetFuelFraction() < 0.35f ? 9000. : Tank.GetFuelFraction() < 0.8f ? 700. : 0.;
		}
		else if (It->GetType() == EToonPickupType::Health)
		{
			Reach = Tank.GetHealthFraction() < 0.5f ? 9000. : Tank.GetHealthFraction() < 0.95f ? 800. : 0.;
		}
		else if (It->GetType() == EToonPickupType::Ammo)
		{
			Reach = Tank.GetAmmoFraction() < 0.25f ? 9000. : Tank.GetAmmoFraction() < 0.7f ? 800. : 0.;
		}
		const double Distance = FVector::Dist2D(Here, It->GetActorLocation());
		if (Distance < Reach && Distance < WantedScore)
		{
			Wanted = *It;
			WantedScore = Distance;
		}
	}
	if (Wanted)
	{
		GoTo(Tank, Wanted->GetActorLocation());
		return;
	}

	// Then the fight
	if (!Enemy.IsValid() || Tank.GetAmmo() == 0)
	{
		// Nobody in sight, or nothing to shoot with: move on, and hope for something useful on the way.
		if (PathIndex >= Path.Num() || StrafeDelay <= 0.f)
		{
			StrafeDelay = 3.f;
			Wander(Tank, Tank.GetAmmo() == 0 ? 2200.f : 0.f);
		}
		return;
	}
	const FVector There = Enemy->GetActorLocation();
	const double Distance = FVector::Dist2D(Here, There);
	const double Comfort = Tank.GetSpec().Range * 0.62;
	const bool bRollOver = Tank.CanCrush(*Enemy) && Distance < 900.;
	if (bRollOver || Distance > Tank.GetSpec().Range * 0.85 || !ToonAim::HasLineOfFire(Tank, *Enemy))
	{
		GoTo(Tank, There);
	}
	else if (StrafeDelay <= 0.f || PathIndex >= Path.Num())
	{
		// Circle around the enemy at a comfortable distance. A moving tank is hard to hit, and one on a hill shoots further.
		StrafeDelay = FMath::FRandRange(0.9f, 1.8f);
		FVector Goal = Here;
		float GoalHeight = -MAX_flt;
		for (int32 Try = 0; Try < 3; ++Try)
		{
			const float Angle = float((Here - There).Rotation().Yaw) + FMath::FRandRange(25.f, 65.f) * (FMath::RandBool() ? 1.f : -1.f);
			const FVector Place = There + FRotator(0.f, Angle, 0.f).Vector() * Comfort;
			const float Height = Arena->GroundHeight(Place) + FMath::FRandRange(0.f, 90.f);
			if (Height > GoalHeight)
			{
				Goal = Place;
				GoalHeight = Height;
			}
		}
		GoTo(Tank, Goal);
	}
}

FVector2D FToonBrain::Drive(const AToonTank& Tank, float DeltaTime)
{
	const FVector Here = Tank.GetActorLocation();
	while (Path.IsValidIndex(PathIndex) && FVector::DistSquared2D(Here, Path[PathIndex]) < FMath::Square(95.f))
	{
		++PathIndex;
	}
	const FVector Escape = RunFrom(Tank);
	if (!Path.IsValidIndex(PathIndex) && Escape.IsNearlyZero())
	{
		StuckFor = 0.f;
		return FVector2D::ZeroVector;
	}

	// Getting out from under a crusher matters more than any plan.
	const FVector Plan = Path.IsValidIndex(PathIndex) ? (Path[PathIndex] - Here).GetSafeNormal2D() : FVector::ZeroVector;
	FVector Direction = (Plan + Escape * 3.f).GetSafeNormal2D();

	// Pushing against another tank or a corner: slip sideways, then plan again.
	StuckFor = Tank.GetVelocity().Size2D() < 60.f ? StuckFor + DeltaTime : 0.f;
	if (StuckFor > 0.35f)
	{
		Direction = FRotator(0.f, 80.f, 0.f).RotateVector(Direction);
		if (StuckFor > 0.9f)
		{
			StuckFor = 0.f;
			ThinkDelay = 0.f;
			StrafeDelay = 0.f;
		}
	}
	return FVector2D(Direction.X, Direction.Y);
}

void FToonBrain::Shoot(const AToonTank& Tank, float DeltaTime, FControls& Out)
{
	const AToonTank* Target = Enemy.Get();
	if (!Target || Target->IsDead() || Target->IsHiddenFrom(&Tank))
	{
		SeenFor = 0.f;
		return;
	}

	const bool bEasy = Level == EToonBotLevel::Easy;
	AimErrorDelay -= DeltaTime;
	if (AimErrorDelay <= 0.f)
	{
		AimErrorDelay = FMath::FRandRange(0.5f, 1.3f);
		AimError = FMath::FRandRange(-1.f, 1.f) * FMath::Lerp(13.f, 3.f, Skill) * (bEasy ? 1.6f : 1.f);
	}

	const FVector Here = Tank.GetActorLocation();
	const double Distance = FVector::Dist2D(Here, Target->GetActorLocation());
	const FVector Lead = Target->GetVelocity() * (Distance / Tank.GetSpec().ShellSpeed) * (bEasy ? 0.f : FMath::Lerp(0.2f, 0.95f, Skill));
	const float Wanted = float((Target->GetActorLocation() + Lead - Here).Rotation().Yaw) + AimError;
	const float Error = FMath::FindDeltaAngleDegrees(Tank.GetGunYaw(), Wanted);
	Out.Aim = Wanted;
	Out.Gun = (FMath::Abs(Error) < 0.8f ? 0.f : FMath::Clamp(Error / 9.f, -1.f, 1.f));

	const bool bCanHit = Tank.CanReach(Target->GetActorLocation()) && ToonAim::HasLineOfFire(Tank, *Target);
	SeenFor = bCanHit ? SeenFor + DeltaTime : 0.f;

	// Fire when the shell would touch the target, after a human reaction time.
	const float Tolerance = FMath::RadiansToDegrees(FMath::Atan2(Target->GetSpec().Radius * 0.9f, FMath::Max(float(Distance), 1.f))) + Tank.GetSpec().SpreadDegrees * 0.4f + 2.f;
	const bool bWantsToFire = bCanHit && SeenFor > FMath::Lerp(1.f, 0.35f, Skill) + (bEasy ? 0.5f : 0.f) && FMath::Abs(Error) < Tolerance;

	if (bWantsToFire || Burst < 0.f)
	{
		Burst -= DeltaTime;
		if (Burst < FMath::Lerp(-1.4f, -0.5f, Skill) * (bEasy ? 1.7f : 1.f))
		{
			Burst = FMath::FRandRange(1.2f, 3.f) * (bEasy ? 0.7f : 1.f);
		}
	}
	Out.bTrigger = bWantsToFire && Burst > 0.f && Tank.GetHeat() < 0.85f;
}

void FToonBrain::UseAbility(const AToonTank& Tank, float DeltaTime, FControls& Out)
{
	const UToonAbility& Ability = Tank.GetAbility();
	const UToonSettings& Settings = UToonSettings::Get();
	if (Ability.IsOn(EToonActive::Trench))
	{
		// Out again when there is nobody left to shoot at.
		LonelyFor = SeenFor > 0.f ? 0.f : LonelyFor + DeltaTime;
		Out.bAbility = LonelyFor > 1.4f;
		return;
	}
	LonelyFor = 0.f;
	AbilityDelay -= DeltaTime;
	if (AbilityDelay > 0.f || !Ability.CanUse())
	{
		return;
	}
	AbilityDelay = FMath::FRandRange(0.25f, 0.7f) * (Level == EToonBotLevel::Easy ? 4.f : 1.f); // nobody reacts at once

	const bool bJustHit = Tank.GetSecondsSinceHit() < 1.3f;
	const AToonTank* Target = Enemy.IsValid() && !Enemy->IsDead() && !Enemy->IsHiddenFrom(&Tank) ? Enemy.Get() : nullptr;
	const FVector Between = Target ? (Target->GetActorLocation() - Tank.GetActorLocation()) * FVector(1., 1., 0.) : FVector::ZeroVector;
	const double Distance = Target ? Between.Size() : MAX_dbl;
	const float GunError = Target ? FMath::Abs(FMath::FindDeltaAngleDegrees(Tank.GetGunYaw(), float(Between.Rotation().Yaw))) : 180.f;

	switch (Ability.GetKind())
	{
	case EToonActive::Emp:
		Out.bAbility = Distance < Settings.EmpRadius * 0.85f;
		break;
	case EToonActive::Smoke:
		Out.bAbility = (bJustHit && Tank.GetHealthFraction() < 0.65f) || !RunFrom(Tank).IsNearlyZero();
		break;
	case EToonActive::Trench:
		Out.bAbility = bJustHit && SeenFor > 0.4f;
		break;
	case EToonActive::Disguise:
		if (!bJustHit && Distance > 1300. && Distance < 5000. && SeenFor <= 0.f)
		{
			Out.bAbility = true;
			HideFor = Settings.DisguiseSeconds * FMath::FRandRange(0.4f, 0.8f);
		}
		break;
	case EToonActive::Overdrive:
		Out.bAbility = SeenFor > 0.5f && Tank.GetAmmoFraction() > 0.3f;
		break;
	case EToonActive::Flamethrower:
		Out.bAbility = Distance < Settings.FlameRange * 0.85f && GunError < 24.f;
		break;
	case EToonActive::Artillery:
		if (Target && Distance > 700.)
		{
			// Where it will be when the shells come down, as far as anybody can tell.
			const float Miss = FMath::Lerp(420.f, 90.f, Skill);
			Out.bAbility = true;
			Out.Target = Target->GetActorLocation() + Target->GetVelocity() * Settings.ArtilleryDelay * 0.6f + FMath::VRand() * FVector(Miss, Miss, 0.);
		}
		break;
	case EToonActive::Mines:
		Out.bAbility = Distance < 2800. && Tank.GetVelocity().Size2D() > 150.;
		break;
	case EToonActive::Reflector:
		if (Target && Target->CanReach(Tank.GetActorLocation()))
		{
			const float Aim = FMath::Abs(FMath::FindDeltaAngleDegrees(Target->GetGunYaw(), float((-Between).Rotation().Yaw)));
			Out.bAbility = Aim < 12.f || bJustHit;
		}
		break;
	case EToonActive::Charge:
		if (Distance > 260. && Distance < 1000. && ToonAim::HasLineOfFire(Tank, *Target))
		{
			Out.bAbility = true;
			Out.Drive = FVector2D(Between.GetSafeNormal());
		}
		break;
	default:
		break;
	}
}
