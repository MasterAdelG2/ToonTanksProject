#include "Tank/ToonAbility.h"

#include "Components/StaticMeshComponent.h"
#include "Core/ToonData.h"
#include "Core/ToonSettings.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FX/ToonFx.h"
#include "GameFramework/Controller.h"
#include "Net/UnrealNetwork.h"
#include "Tank/ToonMine.h"
#include "Tank/ToonSmoke.h"
#include "Tank/ToonStrike.h"
#include "Tank/ToonTank.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonAbility)

namespace
{
	/** Messages arrive in clumps on Wi-Fi. A press may come this much early without being refused. */
	constexpr float PressTolerance = 0.3f;

	/** The flame burns in steps of this length. */
	constexpr float FlameStep = 0.15f;

	/** After a tank has become another one. A press that was still meant for the old one must not start the new ability. */
	constexpr float RenewPause = 0.6f;
}

UToonAbility::UToonAbility()
{
	PrimaryComponentTick.bCanEverTick = false; // the tank calls Advance at the right moment
	SetIsReplicatedByDefault(true);
}

void UToonAbility::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UToonAbility, OnUntil);
}

float UToonAbility::GetSeconds(EToonActive Kind)
{
	const UToonSettings& Settings = UToonSettings::Get();
	switch (Kind)
	{
	case EToonActive::Smoke:        return Settings.SmokeSeconds;
	case EToonActive::Trench:       return Settings.TrenchSeconds;
	case EToonActive::Disguise:     return Settings.DisguiseSeconds;
	case EToonActive::Overdrive:    return Settings.OverdriveSeconds;
	case EToonActive::Flamethrower: return Settings.FlameSeconds;
	case EToonActive::Reflector:    return Settings.ReflectorSeconds;
	case EToonActive::Charge:       return Settings.ChargeSeconds;
	default:                        return 0.f;
	}
}

AToonTank& UToonAbility::Tank() const
{
	return *CastChecked<AToonTank>(GetOwner());
}

EToonActive UToonAbility::GetKind() const
{
	return Tank().GetSpec().Active;
}

bool UToonAbility::IsGuest() const
{
	return !Tank().HasAuthority() && Tank().IsLocallyControlled();
}

float UToonAbility::ServerNow() const
{
	return float(Tank().GetServerTime());
}

// ---------------------------------------------------------------------------------------------
// Ready, on, off
// ---------------------------------------------------------------------------------------------

bool UToonAbility::IsOn() const
{
	if (Tank().IsDead())
	{
		return false;
	}
	return IsGuest() ? LocalOnUntil > GetWorld()->GetTimeSeconds() : OnUntil > ServerNow();
}

float UToonAbility::GetOnFraction() const
{
	const float Seconds = GetSeconds(GetKind());
	const float Left = IsGuest() ? float(LocalOnUntil - GetWorld()->GetTimeSeconds()) : OnUntil - ServerNow();
	return Seconds > 0.f && IsOn() ? FMath::Clamp(Left / Seconds, 0.f, 1.f) : 0.f;
}

float UToonAbility::GetSecondsUntilReady() const
{
	return FMath::Max(0.f, IsGuest() ? float(LocalReadyAt - GetWorld()->GetTimeSeconds()) : ReadyAt - ServerNow());
}

float UToonAbility::GetReadyFraction() const
{
	const float Cooldown = Tank().GetSpec().Cooldown;
	return Cooldown > 0.f ? FMath::Clamp(1.f - GetSecondsUntilReady() / Cooldown, 0.f, 1.f) : 1.f;
}

bool UToonAbility::CanUse() const
{
	return Tank().IsInControl() && !IsOn() && GetSecondsUntilReady() <= 0.f;
}

void UToonAbility::Press(const FVector& Target)
{
	if (IsOn(EToonActive::Trench))
	{
		LocalOnUntil = 0.;
		if (IsGuest())
		{
			ServerEnd();
		}
		else
		{
			End();
		}
		return;
	}
	if (!CanUse())
	{
		return;
	}

	const FVector Direction = Tank().GetDriveDirection();
	if (!IsGuest())
	{
		Begin(Target, Direction);
		return;
	}
	ChargeDirection = Direction;
	LocalOnUntil = GetWorld()->GetTimeSeconds() + GetSeconds(GetKind());
	LocalReadyAt = LocalOnUntil + Tank().GetSpec().Cooldown;
	ServerPress(Target, Direction);
}

void UToonAbility::ServerPress_Implementation(FVector_NetQuantize Target, FVector_NetQuantizeNormal Direction)
{
	const float Wait = ReadyAt - ServerNow();
	if (!Tank().IsInControl() || Wait > PressTolerance)
	{
		ClientRefuse(FMath::Max(0.f, Wait));
		return;
	}
	Begin(Target, FVector(Direction).GetSafeNormal2D());
}

void UToonAbility::ClientRefuse_Implementation(float ReadyIn)
{
	LocalOnUntil = 0.;
	LocalReadyAt = GetWorld()->GetTimeSeconds() + ReadyIn;
}

void UToonAbility::ServerEnd_Implementation()
{
	if (IsOn(EToonActive::Trench))
	{
		End();
	}
}

void UToonAbility::Begin(const FVector& Target, const FVector& Direction)
{
	const float Seconds = GetSeconds(GetKind());
	OnUntil = Seconds > 0.f ? ServerNow() + Seconds : 0.f;
	ReadyAt = ServerNow() + Seconds + Tank().GetSpec().Cooldown;
	ChargeDirection = Direction;
	Rammed.Reset();
	LastSmoke = FVector(1.e6);
	StepDelay = 0.f;

	switch (GetKind())
	{
	case EToonActive::Emp:       StunNeighbours(); break;
	case EToonActive::Mines:     LayMine(); break;
	case EToonActive::Artillery: AToonStrike::Call(Tank(), Target); break;
	default: break;
	}
	MulticastBegin();
	Tank().ForceNetUpdate();
}

void UToonAbility::End()
{
	OnUntil = 0.f;
	ReadyAt = ServerNow() + Tank().GetSpec().Cooldown;
	Tank().ForceNetUpdate();
}

void UToonAbility::Interrupt()
{
	// A trench and a mirror work without power.
	if (OnUntil > 0.f && GetKind() != EToonActive::Trench && GetKind() != EToonActive::Reflector)
	{
		End();
	}
}

void UToonAbility::Renew()
{
	if (Tank().HasAuthority())
	{
		OnUntil = 0.f;
		ReadyAt = ServerNow() + RenewPause;
	}
	LocalOnUntil = 0.;
	LocalReadyAt = GetWorld()->GetTimeSeconds() + RenewPause;
	QuietFor = 0.f;
	Rammed.Reset();
}

void UToonAbility::OnRep_OnUntil()
{
	if (OnUntil <= 0.f && IsGuest())
	{
		// Over, perhaps earlier than this phone thought.
		const double Now = GetWorld()->GetTimeSeconds();
		LocalOnUntil = FMath::Min(LocalOnUntil, Now);
		LocalReadyAt = FMath::Min(LocalReadyAt, Now + Tank().GetSpec().Cooldown);
	}
}

// ---------------------------------------------------------------------------------------------
// What it does. Host only.
// ---------------------------------------------------------------------------------------------

void UToonAbility::Advance(float DeltaTime)
{
	QuietFor = Tank().GetVelocity().SizeSquared2D() > FMath::Square(35.) ? 0.f : QuietFor + DeltaTime;
	if (Tank().HasAuthority())
	{
		StepDelay -= DeltaTime;
		TickHost();
	}
	if (GetNetMode() != NM_DedicatedServer)
	{
		TickVisuals(DeltaTime);
	}
}

void UToonAbility::TickHost()
{
	if (OnUntil <= 0.f)
	{
		return;
	}
	if (!IsOn() || !Tank().CanAct())
	{
		OnUntil = 0.f; // over. When it is ready again was decided at the start.
		return;
	}
	switch (GetKind())
	{
	case EToonActive::Smoke:
		if (FVector::Dist2D(LastSmoke, Tank().GetActorLocation()) > UToonSettings::Get().SmokeRadius * 0.85f)
		{
			LaySmoke();
		}
		break;
	case EToonActive::Flamethrower:
		if (StepDelay <= 0.f)
		{
			StepDelay = FlameStep;
			BurnInFront(FlameStep);
		}
		break;
	case EToonActive::Charge:
		Ram();
		break;
	default:
		break;
	}
}

void UToonAbility::StunNeighbours()
{
	const UToonSettings& Settings = UToonSettings::Get();
	for (TActorIterator<AToonTank> It(GetWorld()); It; ++It)
	{
		if (Tank().IsEnemy(**It) && FVector::Dist2D(It->GetActorLocation(), Tank().GetActorLocation()) < Settings.EmpRadius + It->GetSpec().Radius)
		{
			It->Stun(Settings.EmpSeconds);
		}
	}
}

void UToonAbility::LayMine()
{
	Mines.RemoveAll([](const TWeakObjectPtr<AToonMine>& Mine) { return !Mine.IsValid() || Mine->IsGone(); });
	while (Mines.Num() >= UToonSettings::Get().MinesPerTank)
	{
		Mines[0]->Vanish();
		Mines.RemoveAt(0);
	}
	Mines.Add(AToonMine::Lay(Tank()));
}

void UToonAbility::LaySmoke()
{
	LastSmoke = Tank().GetActorLocation();
	AToonSmoke::Lay(*GetWorld(), LastSmoke);
}

void UToonAbility::BurnInFront(float Seconds)
{
	const UToonSettings& Settings = UToonSettings::Get();
	const FVector Here = Tank().GetActorLocation();

	FCollisionQueryParams Query(SCENE_QUERY_STAT(ToonFlame), false);
	for (TActorIterator<AToonTank> It(GetWorld()); It; ++It)
	{
		Query.AddIgnoredActor(*It);
	}
	for (TActorIterator<AToonTank> It(GetWorld()); It; ++It)
	{
		if (!Tank().IsEnemy(**It) || It->GetAbility().IsOn(EToonActive::Reflector))
		{
			continue;
		}
		const FVector Between = It->GetActorLocation() - Here;
		const float Distance = float(Between.Size2D());
		const float Turn = FMath::Abs(FMath::FindDeltaAngleDegrees(Tank().GetGunYaw(), float(Between.Rotation().Yaw)));
		const float Width = FMath::RadiansToDegrees(FMath::Atan2(It->GetSpec().Radius, FMath::Max(Distance, 1.f)));
		if (Distance > Settings.FlameRange + It->GetSpec().Radius || Turn > Settings.FlameAngle * 0.5f + Width)
		{
			continue;
		}
		// Walls keep the fire out.
		const FVector From(Here.X, Here.Y, ToonRules::PlaneZ);
		const FVector To(It->GetActorLocation().X, It->GetActorLocation().Y, ToonRules::PlaneZ);
		FHitResult Hit;
		if (!GetWorld()->SweepSingleByChannel(Hit, From, To, FQuat::Identity, ECC_ToonShell, FCollisionShape::MakeSphere(14.f), Query))
		{
			It->TakeHit(Settings.FlameDamage * Seconds, Tank().GetController(), EToonWeapon::Fire);
			It->Ignite(Tank().GetController());
		}
	}
}

void UToonAbility::Ram()
{
	for (TActorIterator<AToonTank> It(GetWorld()); It; ++It)
	{
		if (!Tank().IsEnemy(**It) || Rammed.Contains(*It))
		{
			continue;
		}
		const FVector Between = It->GetActorLocation() - Tank().GetActorLocation();
		if (Between.Size2D() < Tank().GetSpec().Radius + It->GetSpec().Radius + 26.f && (Between.GetSafeNormal2D() | ChargeDirection) > 0.35)
		{
			Rammed.Add(*It);
			It->TakeHit(UToonSettings::Get().ChargeDamage, Tank().GetController(), EToonWeapon::Ram);
			It->Push(ChargeDirection * 1100.);
			It->Stun(UToonSettings::Get().ChargeStunSeconds);
		}
	}
}

// ---------------------------------------------------------------------------------------------
// What everyone sees
// ---------------------------------------------------------------------------------------------

void UToonAbility::MulticastBegin_Implementation()
{
	UToonFx* Fx = UToonFx::Get(this);
	if (!Fx)
	{
		return;
	}
	const FVector Here = Tank().GetActorLocation();
	const float Radius = Tank().GetSpec().Radius;
	switch (GetKind())
	{
	case EToonActive::Emp:
		Fx->EmpWave(Here, UToonSettings::Get().EmpRadius);
		Fx->PlaySound(TEXT("Emp"), Here, 0.9f);
		break;
	case EToonActive::Smoke:     Fx->PlaySound(TEXT("Smoke"), Here, 0.8f); break;
	case EToonActive::Trench:
		Fx->Dig(Here, Radius);
		Fx->PlaySound(TEXT("Dig"), Here, 0.9f);
		break;
	case EToonActive::Disguise:  Fx->PlaySound(TEXT("Rustle"), Here, 0.6f); break;
	case EToonActive::Overdrive: Fx->PlaySound(TEXT("Overdrive"), Here, 0.8f); break;
	case EToonActive::Artillery: Fx->PlaySound(TEXT("ShotHeavy"), Here, 0.7f); break;
	case EToonActive::Mines:     Fx->PlaySound(TEXT("Mine"), Here, 0.6f); break;
	case EToonActive::Reflector: Fx->PlaySound(TEXT("Reflector"), Here, 0.8f); break;
	case EToonActive::Charge:    Fx->PlaySound(TEXT("Charge"), Here, 0.9f); break;
	default: break;
	}
}

UStaticMeshComponent* UToonAbility::ShowPart(TObjectPtr<UStaticMeshComponent>& Part, const TCHAR* MeshName, bool bShow)
{
	if (!Part && bShow)
	{
		Part = NewObject<UStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
		Part->SetupAttachment(&Tank().GetVisual());
		Part->SetStaticMesh(UToonData::Get().Mesh(MeshName));
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		Part->RegisterComponent();
	}
	if (Part && Part->IsVisible() != bShow)
	{
		Part->SetVisibility(bShow);
	}
	return bShow ? Part.Get() : nullptr;
}

void UToonAbility::TickVisuals(float DeltaTime)
{
	const FToonTankRow& Spec = Tank().GetSpec();
	const bool bSeen = Tank().IsShown();
	const double Time = GetWorld()->GetTimeSeconds();

	TrenchDepth = FMath::FInterpTo(TrenchDepth, IsOn(EToonActive::Trench) ? 1.f : 0.f, DeltaTime, 9.f);
	if (UStaticMeshComponent* Wall = ShowPart(Trench, TEXT("SM_Trench"), bSeen && TrenchDepth > 0.03f))
	{
		// The tank sinks while the wall of earth around it rises.
		const float Size = Spec.Radius / 100.f;
		Wall->SetRelativeScale3D(FVector(Size, Size, Size * FMath::Max(TrenchDepth, 0.05f)));
		Wall->SetRelativeLocation(FVector(0., 0., Tank().GetSink()));
	}

	const bool bMirror = IsOn(EToonActive::Reflector);
	if (bMirror && !Mirror)
	{
		// Unmistakable: whoever shoots at this gets it back.
		const FLinearColor Glow(FColor(255, 236, 150));
		ShowPart(Mirror, TEXT("SM_Bubble"), true);
		Mirror->SetMaterial(0, UToonData::Get().MakeBubble(this, Glow, 2.2f));
		Mirror->SetCastShadow(false);
		ShowPart(MirrorRing, TEXT("SM_Ring"), true);
		MirrorRing->SetMaterial(0, UToonData::Get().MakeFlat(this, Glow));
		MirrorRing->SetCastShadow(false);
	}
	if (UStaticMeshComponent* Ring = ShowPart(MirrorRing, TEXT("SM_Ring"), bSeen && bMirror))
	{
		const float Size = (Spec.Radius * 1.32f + 5.f * FMath::Sin(float(Time) * 14.f)) / 100.f;
		Ring->SetRelativeScale3D(FVector(Size, Size, 1.f));
		Ring->SetRelativeLocation(FVector(0., 0., 9.));
	}
	if (UStaticMeshComponent* Ball = ShowPart(Mirror, TEXT("SM_Bubble"), bSeen && bMirror))
	{
		// Pulses, and shrinks a little when it is about to end.
		const float Breath = 1.f + 0.04f * FMath::Sin(float(Time) * 14.f);
		Ball->SetRelativeScale3D(FVector(Spec.Radius * (2.5f + 0.35f * FMath::Min(1.f, GetOnFraction() * 5.f)) * Breath / 100.f));
		Ball->SetRelativeLocation(FVector(0., 0., 45.));
		Ball->SetRelativeRotation(FRotator(0.f, float(Time) * -110.f, 0.f));
	}

	UToonFx* Fx = UToonFx::Get(this);
	if (!Fx || !IsOn() || !bSeen)
	{
		return;
	}
	const FVector Here(Tank().GetActorLocation().X, Tank().GetActorLocation().Y, ToonRules::PlaneZ);
	const FVector Gun = FRotator(0.f, Tank().GetGunYaw(), 0.f).Vector();
	PuffDelay -= DeltaTime;
	SoundDelay -= DeltaTime;
	switch (GetKind())
	{
	case EToonActive::Flamethrower:
		while (PuffDelay <= 0.f)
		{
			PuffDelay += 0.02f;
			Fx->Flame(Here + Gun * Spec.MuzzleLength, Gun, UToonSettings::Get().FlameRange - Spec.MuzzleLength, UToonSettings::Get().FlameAngle);
		}
		if (SoundDelay <= 0.f)
		{
			SoundDelay = 0.3f;
			Fx->PlaySound(TEXT("Flame"), Here, 0.55f);
		}
		break;
	case EToonActive::Charge:
		while (PuffDelay <= 0.f)
		{
			PuffDelay += 0.02f;
			Fx->Exhaust(Here - ChargeDirection * Spec.Radius * 0.9f, Tank().GetVelocity());
		}
		break;
	case EToonActive::Overdrive:
		while (PuffDelay <= 0.f)
		{
			PuffDelay += 0.05f;
			Fx->Sparkle(Here + Gun * Spec.MuzzleLength * 0.7f, EToonPuff::Spark, 22.f);
		}
		break;
	default:
		PuffDelay = 0.f;
		break;
	}
}
