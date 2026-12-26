#include "Tank/ToonShell.h"

#include "Arena/ToonArena.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ToonData.h"
#include "Core/ToonTypes.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FX/ToonFx.h"
#include "Game/ToonGameState.h"
#include "GameFramework/Controller.h"
#include "Tank/ToonAbility.h"
#include "Tank/ToonTank.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonShell)

AToonShell::AToonShell()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(RootComponent);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

AToonShell* AToonShell::Launch(AToonTank& Shooter, const FVector& Muzzle, float Yaw, const FToonShellSettings& Settings)
{
	FActorSpawnParameters Params;
	Params.Owner = &Shooter;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// Start inside the tank and sweep out through the barrel, so a gun pushed through a wall hits that wall.
	const FVector Breech(Shooter.GetActorLocation().X, Shooter.GetActorLocation().Y, ToonRules::PlaneZ);
	const FRotator Rotation(0.f, Yaw, 0.f);
	AToonShell* Shell = Shooter.GetWorld()->SpawnActor<AToonShell>(AToonShell::StaticClass(), Breech, Rotation, Params);
	if (!Shell)
	{
		return nullptr;
	}

	Shell->Settings = Settings;
	Shell->Direction = Rotation.Vector();
	Shell->RangeLeft = Settings.Range;
	Shell->BelongTo(Shooter);

	Shell->Arena = AToonArena::Find(Shooter.GetWorld());
	Shell->GunHeight = Shell->Lift = Shell->Arena.IsValid() ? Shell->Arena->GroundHeight(Breech) : 0.f;
	Shell->Mesh->SetRelativeLocation(FVector(0, 0, Shell->Lift));

	UToonData& Data = UToonData::Get();
	Shell->Mesh->SetStaticMesh(Data.Mesh(Settings.SplashRadius > 0.f || Settings.Bounces > 0 ? TEXT("SM_Shell_Big") : TEXT("SM_Shell")));
	Shell->Mesh->SetRelativeScale3D(FVector(Settings.Radius / 12.f * (Settings.bPower ? 1.35f : 1.f)));

	// The barrel may point a little to the side of the tank's middle, so aim at the muzzle first and turn to the target there.
	const FVector Out = Muzzle - Breech;
	Shell->Direction = Out.GetSafeNormal2D();
	if (Shell->Advance(float(Out.Size2D())))
	{
		Shell->Direction = Shell->Settings.Bounces == Settings.Bounces ? Rotation.Vector() : Shell->Direction;
	}
	return Shell;
}

void AToonShell::BelongTo(AToonTank& Tank)
{
	Shooter = &Tank;
	ShooterController = Tank.GetController();
	Query = FCollisionQueryParams(SCENE_QUERY_STAT(ToonShell), false, this);
	Query.AddIgnoredActor(&Tank);
	for (TActorIterator<AToonTank> It(GetWorld()); It; ++It)
	{
		if (It->IsFriend(Tank))
		{
			Query.AddIgnoredActor(*It);
		}
	}
}

void AToonShell::Reflect(AToonTank& Mirror, const FVector& Location)
{
	// Off a round mirror: a hit in the middle goes straight back, one at the side flies off sideways.
	const FVector Out = (Location - Mirror.GetActorLocation()).GetSafeNormal2D();
	if ((Direction | Out) < 0.)
	{
		Direction = Bounce(Direction, Out);
	}
	SetActorLocationAndRotation(Location + Out, Direction.Rotation());
	RangeLeft = Settings.Range;
	BelongTo(Mirror);
	if (UToonFx* Fx = UToonFx::Get(this))
	{
		Fx->ShellHit(Location, Out, 0.8f);
		Fx->PlaySound(TEXT("Reflect"), Location, 0.8f);
	}
}

void AToonShell::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const float Cost = Arena.IsValid() ? Arena->GetRangeCost(GunHeight, GetActorLocation()) : 1.f;
	const float Step = FMath::Min(Settings.Speed * DeltaTime, RangeLeft / Cost);
	if (!Advance(Step))
	{
		return;
	}
	RangeLeft -= Step * Cost;
	FollowGround(Step);

	TrailGap -= Step;
	if (UToonFx* Fx = UToonFx::Get(this); Fx && TrailGap <= 0.f)
	{
		TrailGap = 62.f;
		const float Above = Arena.IsValid() ? Lift - Arena->SurfaceHeight(GetActorLocation()) : 0.f;
		Fx->ShellTrail(GetActorLocation() - Direction * 25.f + FVector(0, 0, Above), FMath::Clamp(Settings.Radius / 12.f, 0.6f, 1.8f), Settings.bPower);
	}

	if (RangeLeft <= 1.f)
	{
		// Out of range: artillery bursts where it lands, everything else just drops.
		if (Settings.SplashRadius > 0.f)
		{
			Explode(GetActorLocation(), nullptr);
		}
		else if (UToonFx* Fx = UToonFx::Get(this))
		{
			Fx->Puff(EToonPuff::Grey, GetActorLocation(), Direction * 60.f, 26.f, 14.f, 0.3f);
		}
		Destroy();
	}
}

void AToonShell::FollowGround(float Distance)
{
	if (Arena.IsValid())
	{
		// Climbs faster than it falls, so it never sinks into a slope.
		const float Ground = Arena->SurfaceHeight(GetActorLocation());
		Lift = Ground > Lift ? FMath::Min(Ground, Lift + Distance * 1.2f) : FMath::Max(Ground, Lift - Distance * 0.5f);
		Mesh->SetRelativeLocation(FVector(0, 0, Lift));
	}
}

FVector AToonShell::Bounce(const FVector& Direction, const FVector& Normal)
{
	const FVector Flat = Normal.GetSafeNormal2D();
	return (Direction - Flat * (2. * (Direction | Flat))).GetSafeNormal2D();
}

bool AToonShell::Advance(float Distance)
{
	// Usually one sweep. A shell that goes through a tank or jumps off a wall flies the rest of the way after that.
	for (int32 Leg = 0; Leg < 8 && Distance > KINDA_SMALL_NUMBER; ++Leg)
	{
		const FVector Start = GetActorLocation();
		const FVector End = Start + Direction * Distance;
		FHitResult Hit;
		if (!GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_ToonShell, FCollisionShape::MakeSphere(Settings.Radius), Query))
		{
			SetActorLocation(End);
			return true;
		}

		SetActorLocation(Hit.Location);
		AToonTank* Target = Cast<AToonTank>(Hit.GetActor());
		if (Target && Target->GetAbility().IsOn(EToonActive::Reflector))
		{
			Distance -= Hit.Distance;
			Reflect(*Target, Hit.Location);
			continue;
		}
		const bool bTank = Target != nullptr;
		if (bTank && Settings.Pierce > 0)
		{
			--Settings.Pierce;
			Impact(Hit);
			Query.AddIgnoredActor(Hit.GetActor()); // nobody is hit twice by the same shell
			Distance -= Hit.Distance;
			continue;
		}
		if (bTank || Settings.Bounces <= 0 || Hit.bStartPenetrating)
		{
			Impact(Hit);
			Destroy();
			return false;
		}

		--Settings.Bounces;
		Distance -= Hit.Distance;
		Direction = Bounce(Direction, Hit.ImpactNormal);
		SetActorLocationAndRotation(Hit.Location + Hit.ImpactNormal.GetSafeNormal2D(), Direction.Rotation());
		if (UToonFx* Fx = UToonFx::Get(this))
		{
			Fx->ShellHit(Hit.ImpactPoint, Hit.ImpactNormal, 0.6f);
			Fx->PlaySound(TEXT("Bounce"), Hit.Location, 0.6f);
		}
	}
	return true;
}

void AToonShell::Impact(const FHitResult& Hit)
{
	AToonTank* Target = Cast<AToonTank>(Hit.GetActor());

	if (Settings.SplashRadius > 0.f)
	{
		Explode(Hit.Location, Target);
		return;
	}

	if (UToonFx* Fx = UToonFx::Get(this))
	{
		Fx->ShellHit(Hit.ImpactPoint, Hit.ImpactNormal, FMath::Clamp(Settings.Radius / 12.f, 0.5f, 1.6f));
		Fx->PlaySound(Target ? TEXT("Hit") : TEXT("HitWall"), Hit.Location, Target ? 0.8f : 0.45f);
	}
	if (!Settings.bDealsDamage)
	{
		return;
	}
	if (Target)
	{
		Target->TakeHit(Settings.Damage, ShooterController.Get());
	}
	else if (AToonGameState* State = GetWorld()->GetGameState<AToonGameState>())
	{
		// Just behind the surface it hit
		State->HurtBlocks(Hit.ImpactPoint - Hit.ImpactNormal * 40.f, 0.f, Settings.BlockDamage);
	}
}

void AToonShell::Explode(const FVector& Location, const AToonTank* DirectHit)
{
	if (UToonFx* Fx = UToonFx::Get(this))
	{
		Fx->Explosion(Location, Settings.SplashRadius * 0.5f);
		Fx->BlastWave(Location, Settings.SplashRadius);
		Fx->PlaySound(TEXT("Boom"), Location, 0.8f);
	}
	if (Settings.bDealsDamage)
	{
		AToonTank::Blast(*GetWorld(), Location, Settings.SplashRadius, Settings.Damage, Settings.BlockDamage, ShooterController.Get(), EToonWeapon::Shell, DirectHit);
	}
}
