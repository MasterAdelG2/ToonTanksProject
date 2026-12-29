#include "Tank/ToonTank.h"

#include "Arena/ToonArena.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ToonData.h"
#include "Core/ToonSettings.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FX/ToonFx.h"
#include "Game/ToonCameraManager.h"
#include "Game/ToonGameMode.h"
#include "Game/ToonGameState.h"
#include "Game/ToonPlayerController.h"
#include "Game/ToonPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Tank/ToonAbility.h"
#include "Tank/ToonAim.h"
#include "Tank/ToonShell.h"
#include "Tank/ToonSmoke.h"
#include "Tank/ToonTankMovement.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonTank)

namespace
{
	/** Messages arrive in clumps on Wi-Fi. Shots may come this much early without being refused. */
	constexpr double FireTolerance = 0.25;

	constexpr int32 AimDotCount = 20;

	/** Closer than this, two tanks count as touching. */
	constexpr float TouchGap = 14.f;

	/** After a stun a tank is safe from the next one for this long. */
	constexpr float StunPause = 3.f;

	/** An overheated gun works again once it is this cool. */
	constexpr float CoolEnough = 0.3f;

	/** Burning and self-repair happen in steps, so they do not keep the network busy. */
	constexpr float SlowStep = 0.5f;

	AToonCameraManager* GetLocalCamera(const UWorld* World)
	{
		const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
		return Player ? Cast<AToonCameraManager>(Player->PlayerCameraManager) : nullptr;
	}
}

AToonTank::AToonTank(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UToonTankMovement>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;
	bUseControllerRotationYaw = false;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(60.f);
	SetMinNetUpdateFrequency(30.f);
	AutoPossessAI = EAutoPossessAI::Disabled;

	GetCapsuleComponent()->InitCapsuleSize(70.f, 90.f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_ToonShell, ECR_Block);
	GetCapsuleComponent()->SetGenerateOverlapEvents(true); // pickups
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	const auto AddMesh = [this](const TCHAR* Name, USceneComponent* Parent)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Parent);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		return Part;
	};

	Visual = CreateDefaultSubobject<USceneComponent>(TEXT("Visual"));
	Visual->SetupAttachment(GetMesh());
	Visual->SetRelativeLocation(FVector(0, 0, -ToonRules::PlaneZ));

	Hull = AddMesh(TEXT("Hull"), Visual);
	Turret = AddMesh(TEXT("Turret"), Visual);

	Bubble = AddMesh(TEXT("Bubble"), Visual);
	Bubble->SetCastShadow(false);
	Bubble->SetVisibility(false);

	TeamRing = AddMesh(TEXT("TeamRing"), Visual);
	TeamRing->SetCastShadow(false);
	TeamRing->SetVisibility(false);

	Prop = AddMesh(TEXT("Prop"), Visual);
	Prop->SetVisibility(false);

	Ability = CreateDefaultSubobject<UToonAbility>(TEXT("Ability"));

	BlastRing = AddMesh(TEXT("BlastRing"), RootComponent);
	BlastRing->SetUsingAbsoluteLocation(true);
	BlastRing->SetUsingAbsoluteRotation(true);
	BlastRing->SetCastShadow(false);
	BlastRing->SetVisibility(false);

	AimDots = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("AimDots"));
	AimDots->SetupAttachment(RootComponent);
	AimDots->SetUsingAbsoluteLocation(true);
	AimDots->SetUsingAbsoluteRotation(true);
	AimDots->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AimDots->SetCanEverAffectNavigation(false);
	AimDots->SetCastShadow(false);
	AimDots->SetVisibility(false);
}

void AToonTank::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AToonTank, TankIndex);
	DOREPLIFETIME_CONDITION(AToonTank, ColorIndex, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(AToonTank, SkinIndex, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(AToonTank, Team, COND_InitialOnly);
	DOREPLIFETIME(AToonTank, Health);
	DOREPLIFETIME(AToonTank, Shield);
	DOREPLIFETIME_CONDITION(AToonTank, Fuel, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AToonTank, Ammo, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AToonTank, HandledShot, COND_OwnerOnly);
	DOREPLIFETIME(AToonTank, SpeedUntil);
	DOREPLIFETIME(AToonTank, DamageUntil);
	DOREPLIFETIME(AToonTank, StunnedUntil);
	DOREPLIFETIME(AToonTank, BurningUntil);
	DOREPLIFETIME_CONDITION(AToonTank, RadarUntil, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AToonTank, PackedGunYaw, COND_SkipOwner);
	DOREPLIFETIME(AToonTank, bCrushed);
	DOREPLIFETIME(AToonTank, bDead);
}

void AToonTank::Setup(int32 InTankIndex, int32 InColorIndex, int32 InSkinIndex, EToonTeam InTeam, float Supplies)
{
	TankIndex = uint8(InTankIndex);
	ColorIndex = uint8(InColorIndex);
	SkinIndex = uint8(InSkinIndex);
	Team = InTeam;
	Health = UToonData::Get().GetTank(InTankIndex).MaxHealth;
	Ammo = uint16(FMath::CeilToInt32(UToonData::Get().GetTank(InTankIndex).MaxAmmo * FMath::Clamp(Supplies, 0.f, 1.f)));
	SetFuel(Supplies);
}

void AToonTank::ChangeInto(int32 NewTankIndex, float Supplies)
{
	if (!HasAuthority() || bDead)
	{
		return;
	}
	Setup(NewTankIndex, ColorIndex, SkinIndex, Team, Supplies);
	StunnedUntil = 0.f;
	BurningUntil = 0.f;
	BurntBy.Reset();
	SqueezedFor = 0.f;
	bSqueezed = false;
	NextAllowedShot = 0.;
	ApplyLook();
	FindRoom();
	StartAsNewTank();
	ForceNetUpdate();
}

void AToonTank::OnRep_TankIndex(uint8 OldIndex)
{
	ApplyLook();
	if (HasActorBegunPlay() && OldIndex != TankIndex)
	{
		StartAsNewTank();
	}
}

void AToonTank::StartAsNewTank()
{
	ChangedInFrame = GFrameCounter;
	Heat = 0.f;
	bOverheated = false;
	LastShotTime = -100.;
	Ability->Renew();
	if (UToonFx* Fx = UToonFx::Get(this); Fx && GetNetMode() != NM_DedicatedServer)
	{
		Flash = 1.f;
		Fx->Dig(GetActorLocation(), Spec.Radius);
		for (int32 Count = 0; Count < 8; ++Count)
		{
			Fx->Sparkle(GetActorLocation(), EToonPuff::Spark, Spec.Radius);
		}
		Fx->PlaySound(TEXT("Pickup"), GetActorLocation(), IsLocallyControlled() && IsPlayerControlled() ? 1.f : 0.5f);
	}
}

void AToonTank::FindRoom()
{
	const AToonArena* Ground = GetArena();
	if (!Ground)
	{
		return;
	}
	const FToonArenaGrid& Grid = Ground->GetGrid();
	const UCapsuleComponent& Body = *GetCapsuleComponent();
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Body.GetScaledCapsuleRadius() + 1.f, Body.GetScaledCapsuleHalfHeight());
	const FCollisionResponseParams Responses(Body.GetCollisionResponseToChannels());
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(ToonRoom), false, this);
	const auto Fits = [&](const FVector& Place)
	{
		const FIntPoint Cell = Grid.ToCell(Place);
		return Grid.IsInside(Cell) && !Grid.IsEdge(Cell) && !GetWorld()->OverlapBlockingTestByChannel(Place, FQuat::Identity, Body.GetCollisionObjectType(), Shape, Query, Responses);
	};

	const FVector Here = GetActorLocation();
	if (Fits(Here))
	{
		return;
	}
	TOptional<FVector> Best;
	for (float Away = 15.f; Away < FToonArenaGrid::CellSize * 0.6f && !Best; Away += 15.f)
	{
		for (int32 Side = 0; Side < 16 && !Best; ++Side)
		{
			const FVector Place = Here + FRotator(0.f, Side * 22.5f, 0.f).Vector() * Away;
			if (Fits(Place))
			{
				Best = Place;
			}
		}
	}
	if (!Best)
	{
		// In a narrow lane or out on a pond. Every tank fits into the middle of an open cell.
		double Closest = MAX_dbl;
		for (int32 Row = 0; Row < Grid.Height; ++Row)
		{
			for (int32 Column = 0; Column < Grid.Width; ++Column)
			{
				const FVector Middle = Grid.ToWorld(FIntPoint(Column, Row));
				const FVector Place(Middle.X, Middle.Y, Here.Z);
				const double Away = FVector::DistSquared2D(Here, Place);
				if (Away < Closest && Fits(Place))
				{
					Closest = Away;
					Best = Place;
				}
			}
		}
	}
	if (Best)
	{
		SetActorLocation(*Best, false, nullptr, ETeleportType::TeleportPhysics);
	}
}

void AToonTank::BeginPlay()
{
	Super::BeginPlay();
	ApplyLook();

	GunYaw = HullYaw = PackedGunYaw != 0 ? FRotator::DecompressAxisFromShort(PackedGunYaw) : (-GetActorLocation().GetSafeNormal2D()).Rotation().Yaw;
}

void AToonTank::ApplyLook()
{
	UToonData& Data = UToonData::Get();
	Spec = Data.GetTank(TankIndex);

	GetCapsuleComponent()->SetCapsuleSize(Spec.Radius, FMath::Max(Spec.Radius, 90.f));
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_ToonWater, Has(EToonPassive::Amphibious) ? ECR_Ignore : ECR_Block);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_ToonTree, Has(EToonPassive::Crusher) ? ECR_Ignore : ECR_Block);

	Hull->SetStaticMesh(Spec.Hull.LoadSynchronous());
	Turret->SetStaticMesh(Spec.Turret.LoadSynchronous());

	Paint = Data.MakePaint(this, ColorIndex, SkinIndex);
	Hull->SetMaterial(0, Paint);
	Turret->SetMaterial(0, Paint);

	Bubble->SetStaticMesh(Data.Mesh(TEXT("SM_Bubble")));
	Bubble->SetRelativeScale3D(FVector(Spec.Radius * 2.6f / 100.f));
	Bubble->SetRelativeLocation(FVector(0, 0, 45));

	TeamRing->SetStaticMesh(Data.Mesh(TEXT("SM_Ring")));
	TeamRing->SetRelativeScale3D(FVector((Spec.Radius + 34.f) / 100.f, (Spec.Radius + 34.f) / 100.f, 1.f));
	TeamRing->SetRelativeLocation(FVector(0, 0, 7));
	TeamRing->SetMaterial(0, Data.MakeFlat(this, UToonData::TeamColor(Team)));
	TeamRing->SetVisibility(Team != EToonTeam::None);

	BlastRing->SetVisibility(false); // only comes back for a gun that fires bombs
	BlastRing->SetWorldScale3D(FVector(Spec.SplashRadius / 100.f, Spec.SplashRadius / 100.f, 1.f));

	MakeWay();
}

void AToonTank::MakeWay()
{
	for (TActorIterator<AToonTank> It(GetWorld()); It; ++It)
	{
		if (*It != this)
		{
			// Also switches it off again, for a tank that has become another one.
			GetCapsuleComponent()->IgnoreActorWhenMoving(*It, CanCrush(**It));
			It->GetCapsuleComponent()->IgnoreActorWhenMoving(this, It->CanCrush(*this));
		}
	}
}

const AToonArena* AToonTank::GetArena() const
{
	if (!Arena.IsValid())
	{
		Arena = AToonArena::Find(GetWorld());
	}
	return Arena.Get();
}

FVector AToonTank::GetGroundPoint() const
{
	return Visual->GetComponentLocation();
}

bool AToonTank::IsOnHighGround() const
{
	return GetArena() && GetArena()->GroundHeight(GetActorLocation()) > FToonArenaGrid::LevelHeight * 0.6f;
}

bool AToonTank::CanReach(const FVector& Target) const
{
	const FVector Here = GetActorLocation();
	const float Distance = float(FVector::Dist2D(Here, Target));
	if (Distance < Spec.Range || !GetArena())
	{
		return Distance < Spec.Range;
	}
	float Budget = Spec.Range;
	return GetArena()->Fly(Here, (Target - Here).GetSafeNormal2D(), GetArena()->GroundHeight(Here), Distance, Budget) >= Distance - 1.f;
}

bool AToonTank::IsStunned() const
{
	return StunnedUntil > 0.f && StunnedUntil > GetServerTime();
}

bool AToonTank::IsBurning() const
{
	return !bDead && BurningUntil > 0.f && BurningUntil > GetServerTime();
}

bool AToonTank::IsSwimming() const
{
	return Has(EToonPassive::Amphibious) && GetArena() && GetArena()->IsWater(GetActorLocation());
}

float AToonTank::GetSink() const
{
	return 26.f * Ability->GetTrenchDepth();
}

FVector AToonTank::GetDriveDirection() const
{
	return DriveInput.Size() > 0.2 ? FVector(DriveInput.X, DriveInput.Y, 0.).GetSafeNormal() : FRotator(0.f, GunYaw, 0.f).Vector();
}

const AToonTank* AToonTank::GetLocalViewer(const UWorld* World)
{
	const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
	return Player ? Cast<AToonTank>(Player->GetPawn()) : nullptr;
}

EToonCover AToonTank::GetCoverFrom(const AToonTank* Viewer) const
{
	if (!Viewer || Viewer == this || Viewer->IsDead() || bDead || IsFriend(*Viewer))
	{
		return EToonCover::None;
	}
	const double Distance = FVector::Dist2D(GetActorLocation(), Viewer->GetActorLocation());
	if (Ability->IsDisguised() && !(Viewer->Has(EToonPassive::Scout) && Distance < UToonSettings::Get().ScoutRange))
	{
		return EToonCover::Disguise;
	}
	// Bumper to bumper, smoke hides nobody.
	if (Distance > Spec.Radius + Viewer->Spec.Radius + 110. && AToonSmoke::Covers(GetWorld(), GetActorLocation()))
	{
		return EToonCover::Smoke;
	}
	return EToonCover::None;
}

double AToonTank::GetServerTime() const
{
	const AGameStateBase* State = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	return State ? State->GetServerWorldTimeSeconds() : 0.;
}

bool AToonTank::IsOnMapOf(const AToonTank& Viewer) const
{
	const bool bRadar = !Viewer.IsDead() && Viewer.GetBoostSeconds(EToonPickupType::Radar) > 0.f;
	return !bDead && (&Viewer == this || IsFriend(Viewer) || bRadar);
}

bool AToonTank::CanAct() const
{
	const AToonGameState* State = GetWorld() ? GetWorld()->GetGameState<AToonGameState>() : nullptr;
	return !bDead && State && State->GetPhase() == EToonPhase::Fighting;
}

float AToonTank::GetBoostSeconds(EToonPickupType Type) const
{
	const float Until = Type == EToonPickupType::Speed ? SpeedUntil
		: Type == EToonPickupType::Damage ? DamageUntil
		: Type == EToonPickupType::Radar ? RadarUntil : 0.f;
	return Until > 0.f ? FMath::Max(0.f, float(Until - GetServerTime())) : 0.f;
}

float AToonTank::GetFireInterval() const
{
	return Ability->IsOn(EToonActive::Overdrive) ? Spec.FireInterval / UToonSettings::Get().OverdriveRate : Spec.FireInterval;
}

int32 AToonTank::GetAmmo() const
{
	// The driver's phone counts the shots that are still on their way to the host.
	const int32 OnTheWay = HasAuthority() ? 0 : uint8(ShotCounter - HandledShot);
	return FMath::Max(0, int32(Ammo) - OnTheWay);
}

bool AToonTank::CanFire() const
{
	return GetAmmo() > 0 && !bOverheated && !Ability->IsOn(EToonActive::Flamethrower);
}

float AToonTank::GetReloadFraction() const
{
	return FMath::Clamp(float(GetWorld()->GetTimeSeconds() - LastShotTime) / GetFireInterval(), 0.f, 1.f);
}

float AToonTank::GetDriveSpeed() const
{
	if (!IsInControl() || Ability->IsOn(EToonActive::Trench))
	{
		return 0.f;
	}
	const UToonSettings& Settings = UToonSettings::Get();
	if (Ability->IsOn(EToonActive::Charge))
	{
		return Spec.MoveSpeed * Settings.ChargeSpeed; // whatever is left in the tank
	}
	float Speed = Spec.MoveSpeed * Settings.DriveSpeed;
	if (GetBoostSeconds(EToonPickupType::Speed) > 0.f)
	{
		Speed *= Settings.SpeedBoost;
	}
	if (Fuel == 0)
	{
		Speed *= Settings.EmptyTankSpeed;
	}
	return Speed;
}

void AToonTank::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	SinceHit += DeltaTime;
	TickHeat(DeltaTime);
	if (IsLocallyControlled())
	{
		TickDriver(DeltaTime);
	}
	if (HasAuthority())
	{
		TickHost(DeltaTime);
	}
	Ability->Advance(DeltaTime);
	if (GetNetMode() != NM_DedicatedServer)
	{
		TickVisuals(DeltaTime);
	}
}

// ---------------------------------------------------------------------------------------------
// Driving and shooting
// ---------------------------------------------------------------------------------------------

void AToonTank::TickDriver(float DeltaTime)
{
	if (!IsInControl() || !GetController())
	{
		GunHeldFor = 0.f;
		return;
	}

	if (Ability->IsOn(EToonActive::Charge))
	{
		AddMovementInput(Ability->GetChargeDirection());
	}
	else if (!DriveInput.IsNearlyZero())
	{
		AddMovementInput(FVector(DriveInput.X, DriveInput.Y, 0.));
	}

	if (AimInput.IsSet())
	{
		GunHeldFor = 0.f;
		FRotator Aim = GetControlRotation();
		Aim.Yaw = ToonAim::TurnTowards(Aim.Yaw, AimInput.GetValue(), FMath::Min(Spec.GunTurnRate, AimRate) * DeltaTime);
		GetController()->SetControlRotation(Aim);
	}
	else if (!FMath::IsNearlyZero(GunInput))
	{
		// A tap nudges the gun, holding the button swings it at full speed.
		GunHeldFor += DeltaTime;
		const float Ramp = FMath::GetMappedRangeValueClamped(FVector2f(0.04f, 0.3f), FVector2f(0.3f, 1.f), GunHeldFor);
		FRotator Aim = GetControlRotation();
		Aim.Yaw = FRotator::NormalizeAxis(Aim.Yaw + GunInput * Ramp * Spec.GunTurnRate * DeltaTime);
		// The controller's rotation travels to the host with every move, so the gun needs no message of its own.
		GetController()->SetControlRotation(Aim);
	}
	else
	{
		GunHeldFor = 0.f;
	}
	GunYaw = GetControlRotation().Yaw;

	if (bTriggerHeld && CanFire() && GetReloadFraction() >= 1.f)
	{
		PullTrigger();
	}
	else if (bTriggerHeld && GetAmmo() == 0 && IsPlayerControlled() && GetWorld()->GetTimeSeconds() - LastClickTime > 0.55)
	{
		LastClickTime = GetWorld()->GetTimeSeconds();
		if (UToonFx* Fx = UToonFx::Get(this))
		{
			Fx->PlaySound(TEXT("Empty"), GetActorLocation(), 0.7f);
		}
	}
}

void AToonTank::PullTrigger()
{
	const uint16 Packed = FRotator::CompressAxisToShort(GunYaw);
	++ShotCounter;

	// Frames never line up with the fire rate. Counting from the moment the shot was due lets a slow phone fire as often as a fast one.
	const double Now = GetWorld()->GetTimeSeconds();
	const double Due = LastShotTime + GetFireInterval();
	LastShotTime = Now - Due < 0.05 ? Due : Now;

	LaunchShells(Packed, ShotCounter, HasAuthority());
	if (HasAuthority())
	{
		--Ammo;
		MulticastFire(Packed, ShotCounter);
	}
	else
	{
		ServerFire(Packed, ShotCounter);
	}
}

void AToonTank::ServerFire_Implementation(uint16 PackedYaw, uint8 Shot)
{
	// Counts as handled even when it is refused. The driver's phone gets that round back then.
	HandledShot = Shot;

	// A gun may be a little cooler on the phone than here.
	const bool bTooHot = bOverheated && Heat > CoolEnough + 0.25f;
	const double Now = GetWorld()->GetTimeSeconds();
	if (!IsInControl() || Now + FireTolerance < NextAllowedShot || Ammo == 0 || bTooHot)
	{
		return;
	}
	--Ammo;
	NextAllowedShot = FMath::Max(NextAllowedShot, Now - FireTolerance) + GetFireInterval();
	LastShotTime = Now;

	LaunchShells(PackedYaw, Shot, true);
	MulticastFire(PackedYaw, Shot);
}

void AToonTank::MulticastFire_Implementation(uint16 PackedYaw, uint8 Shot)
{
	// The host and the shooter have already launched their copies.
	if (!HasAuthority() && !IsLocallyControlled())
	{
		LaunchShells(PackedYaw, Shot, false);
	}
}

void AToonTank::LaunchShells(uint16 PackedYaw, uint8 Shot, bool bDealsDamage)
{
	const float Yaw = FRotator::DecompressAxisFromShort(PackedYaw);
	const FRotator Aim(0.f, Yaw, 0.f);
	const FVector Forward = Aim.Vector();
	const float Side = Spec.Barrels.IsEmpty() ? 0.f : Spec.Barrels[Shot % Spec.Barrels.Num()];
	const FVector Muzzle = FVector(GetActorLocation().X, GetActorLocation().Y, ToonRules::PlaneZ)
		+ Forward * Spec.MuzzleLength + FRotationMatrix(Aim).GetUnitAxis(EAxis::Y) * Side;

	const bool bPower = GetBoostSeconds(EToonPickupType::Damage) > 0.f;
	const UToonSettings& Rules = UToonSettings::Get();

	FToonShellSettings Settings;
	Settings.Damage = Spec.Damage * (bPower ? Rules.DamageBoost : 1.f);
	Settings.BlockDamage = bPower ? FMath::Max(Spec.BlockDamage * Rules.DamageBoost, Rules.BoostedBlockDamage / Spec.ShellsPerShot) : Spec.BlockDamage;
	Settings.Pierce = Spec.Pierce;
	Settings.Bounces = Spec.Bounces;
	Settings.Range = FMath::Max(Spec.Range - Spec.MuzzleLength, 50.f);
	Settings.Speed = Spec.ShellSpeed;
	Settings.Radius = Spec.ShellRadius;
	Settings.SplashRadius = Spec.SplashRadius;
	Settings.bPower = bPower;
	Settings.bDealsDamage = bDealsDamage;

	// Seeded by the shot number, so every screen shows the same spread the host uses.
	FRandomStream Random(Shot * 7919 + TankIndex);
	for (int32 Index = 0; Index < Spec.ShellsPerShot; ++Index)
	{
		float Offset = Random.FRandRange(-0.5f, 0.5f) * Spec.SpreadDegrees;
		if (Spec.ShellsPerShot > 1)
		{
			// Pellets fan out evenly with a little noise, so a shotgun never misses by bad luck.
			Offset = (float(Index) / (Spec.ShellsPerShot - 1) - 0.5f) * Spec.SpreadDegrees + Offset * 0.15f;
		}
		AToonShell::Launch(*this, Muzzle, Yaw + Offset, Settings);
	}

	LastShotTime = IsLocallyControlled() ? LastShotTime : GetWorld()->GetTimeSeconds();
	Ability->MakeNoise();
	if (Has(EToonPassive::Minigun) && !Ability->IsOn(EToonActive::Overdrive))
	{
		Heat = FMath::Min(1.f, Heat + Spec.FireInterval / Rules.OverheatSeconds);
		if (Heat >= 1.f && !bOverheated)
		{
			bOverheated = true;
			if (UToonFx* Fx = UToonFx::Get(this))
			{
				Fx->PlaySound(TEXT("Overheat"), GetActorLocation(), 0.8f);
			}
		}
	}

	Recoil = 1.f;
	if (UToonFx* Fx = UToonFx::Get(this))
	{
		const float Weight = FMath::Clamp(Spec.Damage * Spec.ShellsPerShot / 28.f, 0.45f, 1.6f);
		// At the height of the barrel, also when the muzzle sticks out over the edge of a hill.
		const float Above = GetArena() ? GetArena()->GroundHeight(GetActorLocation()) - GetArena()->GroundHeight(Muzzle) : 0.f;
		Fx->MuzzleFlash(Muzzle + FVector(0, 0, Above), Forward, Weight);
		Fx->PlaySound(Weight > 1.25f ? TEXT("ShotHeavy") : Weight < 0.6f ? TEXT("ShotLight") : TEXT("Shot"), Muzzle, IsLocallyControlled() ? 0.75f : 0.55f);
		if (IsLocallyControlled() && IsPlayerControlled())
		{
			if (AToonCameraManager* Camera = GetLocalCamera(GetWorld()))
			{
				Camera->AddShake(0.12f * Weight);
			}
		}
	}
}

void AToonTank::TickHeat(float DeltaTime)
{
	if (Heat <= 0.f && !bOverheated)
	{
		return;
	}
	if (Ability->IsOn(EToonActive::Overdrive))
	{
		Heat = 0.f;
	}
	else if (bOverheated || GetWorld()->GetTimeSeconds() - LastShotTime > Spec.FireInterval * 1.7f)
	{
		Heat = FMath::Max(0.f, Heat - DeltaTime / UToonSettings::Get().CoolSeconds);
	}
	bOverheated &= Heat > CoolEnough;
}

// ---------------------------------------------------------------------------------------------
// Host
// ---------------------------------------------------------------------------------------------

void AToonTank::TickHost(float DeltaTime)
{
	const UToonSettings& Settings = UToonSettings::Get();

	if (!IsLocallyControlled() && GetController())
	{
		GunYaw = GetControlRotation().Yaw;
	}
	PackedGunYaw = FRotator::CompressAxisToShort(GunYaw);

	if (!CanAct())
	{
		return;
	}

	if (Fuel > 0)
	{
		const float Throttle = FMath::Clamp(float(GetVelocity().Size2D()) / FMath::Max(Spec.MoveSpeed * Settings.DriveSpeed, 1.f), 0.f, 1.f);
		SetFuel(ExactFuel - Throttle * DeltaTime / Spec.FuelSeconds);
	}

	if (Shield > 0.f)
	{
		Shield = FMath::Max(0.f, Shield - Settings.ShieldDecay * DeltaTime);
	}

	SqueezedFor = bSqueezed ? SqueezedFor + DeltaTime : 0.f;
	bSqueezed = false;
	RollOverLightTanks();
	RollOverTrees();
	RamBlocks(DeltaTime);
	TickBurning(DeltaTime);
	TickSelfRepair(DeltaTime);
}

void AToonTank::SetFuel(float Fraction)
{
	ExactFuel = FMath::Clamp(Fraction, 0.f, 1.f);
	Fuel = uint8(FMath::CeilToInt32(ExactFuel * 255.f));
}

void AToonTank::Heal(float Amount)
{
	const float OldHealth = Health;
	Health = FMath::Min(Spec.MaxHealth, Health + Amount);
	OnRep_Health(OldHealth);
}

void AToonTank::TickBurning(float DeltaTime)
{
	BurnDelay -= DeltaTime;
	if (!IsBurning() || BurnDelay > 0.f)
	{
		return;
	}
	if (IsSwimming())
	{
		BurningUntil = 0.f; // that helps
		return;
	}
	BurnDelay = SlowStep;
	TakeHit(UToonSettings::Get().BurnDamage * SlowStep, BurntBy.Get(), EToonWeapon::Fire);
}

void AToonTank::TickSelfRepair(float DeltaTime)
{
	const UToonSettings& Settings = UToonSettings::Get();
	RepairDelay -= DeltaTime;
	if (Has(EToonPassive::SelfRepair) && SinceHit > Settings.SelfRepairDelay && Health < Spec.MaxHealth && RepairDelay <= 0.f)
	{
		RepairDelay = SlowStep;
		Heal(Spec.MaxHealth * Settings.SelfRepairRate * SlowStep);
	}
}

void AToonTank::Salvage()
{
	const float Share = UToonSettings::Get().SalvageAmount;
	SetFuel(ExactFuel + Share);
	Ammo = uint16(FMath::Min(Spec.MaxAmmo, Ammo + FMath::CeilToInt32(Spec.MaxAmmo * Share)));
	Heal(Spec.MaxHealth * Share);
}

void AToonTank::Stun(float Seconds)
{
	const float Now = float(GetServerTime());
	if (HasAuthority() && CanAct() && (StunnedUntil <= 0.f || Now > StunnedUntil + StunPause))
	{
		StunnedUntil = Now + Seconds;
		Ability->Interrupt();
		ForceNetUpdate();
	}
}

void AToonTank::Ignite(AController* By)
{
	if (HasAuthority() && CanAct() && !IsSwimming())
	{
		BurnDelay = IsBurning() ? BurnDelay : SlowStep;
		BurningUntil = float(GetServerTime()) + UToonSettings::Get().BurnSeconds;
		BurntBy = By;
	}
}

void AToonTank::Push(const FVector& Velocity)
{
	if (CanAct() && !Ability->IsOn(EToonActive::Trench))
	{
		GetCharacterMovement()->AddImpulse(Velocity, true);
	}
}

void AToonTank::Blast(UWorld& World, const FVector& Location, float Radius, float Damage, float BlockDamage, AController* From, EToonWeapon Weapon, const AToonTank* DirectHit)
{
	// Collected first: a hit may end the round and clear the field.
	TArray<TPair<AToonTank*, float>> Victims;
	for (TActorIterator<AToonTank> It(&World); It; ++It)
	{
		if (It->IsDead() || (From && From->GetPawn() == *It))
		{
			continue;
		}
		const float Gap = *It == DirectHit ? 0.f : FMath::Max(0.f, float(FVector::Dist2D(Location, It->GetActorLocation())) - It->Spec.Radius);
		if (Gap < Radius)
		{
			Victims.Emplace(*It, Damage * FMath::Lerp(1.f, 0.33f, Gap / Radius));
		}
	}
	for (const TPair<AToonTank*, float>& Victim : Victims)
	{
		Victim.Key->TakeHit(Victim.Value, From, Weapon);
	}
	if (AToonGameState* State = World.GetGameState<AToonGameState>())
	{
		State->HurtBlocks(Location, Radius * 0.7f, BlockDamage);
	}
}

void AToonTank::RollOverTrees()
{
	AToonGameState* State = GetWorld()->GetGameState<AToonGameState>();
	if (Has(EToonPassive::Crusher) && State && GetVelocity().Size2D() > 60.)
	{
		State->FellTrees(GetActorLocation(), Spec.Radius + 48.f);
	}
}

void AToonTank::RollOverLightTanks()
{
	if (!Has(EToonPassive::Crusher))
	{
		return;
	}
	for (TActorIterator<AToonTank> It(GetWorld()); It; ++It)
	{
		if (It->IsDead() || !CanCrush(**It))
		{
			continue;
		}
		const FVector Between = It->GetActorLocation() - GetActorLocation();
		const bool bTouching = Between.Size2D() < Spec.Radius + It->Spec.Radius + TouchGap;

		// Only by really driving over it. A small tank that bumps into a parked big one is fine.
		if (bTouching && (GetVelocity() | Between.GetSafeNormal2D()) > Spec.MoveSpeed * 0.3f)
		{
			It->bSqueezed = true;
			if (It->SqueezedFor >= UToonSettings::Get().CrushSeconds || Ability->IsOn(EToonActive::Charge))
			{
				It->Crush(GetController());
			}
		}
	}
}

void AToonTank::RamBlocks(float DeltaTime)
{
	const FVector Push = GetCharacterMovement()->GetCurrentAcceleration().GetSafeNormal2D();
	AToonGameState* State = GetWorld()->GetGameState<AToonGameState>();
	if (Spec.RamDamage <= 0.f || Push.IsZero() || !State || !GetArena())
	{
		return;
	}
	// The blade is as wide as the tank, so it also catches a block with its corner. One block at a time.
	for (const float Angle : { 0.f, -38.f, 38.f })
	{
		const FVector Blade = GetActorLocation() + Push.RotateAngleAxis(Angle, FVector::UpVector) * (Spec.Radius + 30.f);
		const EToonCell Cell = GetArena()->GetGrid().At(GetArena()->GetGrid().ToCell(Blade));
		if (Cell == EToonCell::Crate || Cell == EToonCell::CrackedWall)
		{
			State->HurtBlocks(Blade, 0.f, Spec.RamDamage * DeltaTime * (Ability->IsOn(EToonActive::Charge) ? 9.f : 1.f));
			return;
		}
	}
}

void AToonTank::Crush(AController* By)
{
	if (HasAuthority() && CanAct())
	{
		bCrushed = true;
		Shield = 0.f;
		TakeHit(Health, By, EToonWeapon::Tracks);
	}
}

void AToonTank::TakeHit(float Damage, AController* From, EToonWeapon Weapon)
{
	if (!HasAuthority() || !CanAct() || Damage <= 0.f)
	{
		return;
	}
	const AToonGameState* State = GetWorld()->GetGameState<AToonGameState>();
	if (From && State && State->AreFriends(From->PlayerState, GetPlayerState()))
	{
		return;
	}

	if (Ability->IsOn(EToonActive::Trench) && Weapon != EToonWeapon::Tracks)
	{
		Damage *= UToonSettings::Get().TrenchDamage;
	}
	SinceHit = 0.f;

	const float Soaked = FMath::Min(Shield, Damage);
	if (Soaked > 0.f)
	{
		const float OldShield = Shield;
		Shield -= Soaked;
		OnRep_Shield(OldShield);
	}

	const float HealthBefore = Health;
	const float Rest = Damage - Soaked;
	if (Rest > 0.f)
	{
		const float OldHealth = Health;
		Health = FMath::Max(0.f, Health - Rest);
		OnRep_Health(OldHealth);
	}

	if (AToonPlayerState* Shooter = From ? From->GetPlayerState<AToonPlayerState>() : nullptr)
	{
		Shooter->AddDamage(Damage);
		if (State && State->IsTimed() && Shooter != GetPlayerState())
		{
			// Only what was really lost: no points for a shield, or for more than was left.
			Shooter->AddPoints((HealthBefore - Health) / FMath::Max(Spec.MaxHealth, 1.f) * UToonSettings::Get().DamageScore);
		}
	}
	if (Health <= 0.f)
	{
		Die(From, Weapon);
	}
}

bool AToonTank::ApplyPickup(EToonPickupType Type)
{
	if (!HasAuthority() || !CanAct())
	{
		return false;
	}

	const UToonSettings& Settings = UToonSettings::Get();
	const float BoostEnd = float(GetServerTime()) + Settings.BoostSeconds;
	switch (Type)
	{
	case EToonPickupType::Fuel:
		if (ExactFuel > 0.97f)
		{
			return false;
		}
		SetFuel(ExactFuel + Settings.FuelAmount);
		break;
	case EToonPickupType::Health:
		if (Health >= Spec.MaxHealth)
		{
			return false;
		}
		Heal(Spec.MaxHealth * Settings.HealthAmount);
		break;
	case EToonPickupType::Ammo:
		if (Ammo >= Spec.MaxAmmo)
		{
			return false;
		}
		Ammo = uint16(FMath::Min(Spec.MaxAmmo, Ammo + FMath::CeilToInt32(Spec.MaxAmmo * Settings.AmmoAmount)));
		break;
	case EToonPickupType::Shield:
		{
			const float OldShield = Shield;
			Shield = Settings.ShieldAmount;
			OnRep_Shield(OldShield);
		}
		break;
	case EToonPickupType::Speed:       SpeedUntil = BoostEnd; break;
	case EToonPickupType::Damage:      DamageUntil = BoostEnd; break;
	case EToonPickupType::Radar:       RadarUntil = float(GetServerTime()) + Settings.RadarSeconds; break;
	default: return false;
	}
	return true;
}

void AToonTank::Die(AController* Killer, EToonWeapon Weapon)
{
	if (bDead)
	{
		return;
	}
	bDead = true;
	OnRep_Dead();
	ForceNetUpdate();

	if (AToonGameMode* Mode = GetWorld()->GetAuthGameMode<AToonGameMode>())
	{
		Mode->HandleTankDestroyed(this, Killer, Weapon);
	}
	SetLifeSpan(3.f);
}

// ---------------------------------------------------------------------------------------------
// What everyone sees
// ---------------------------------------------------------------------------------------------

void AToonTank::OnRep_Health(float OldHealth)
{
	if (ChangedInFrame == GFrameCounter)
	{
		return; // another tank, not a hit
	}
	if (Health < OldHealth)
	{
		SinceHit = 0.f;
		Ability->MakeNoise();
	}
	if (GetNetMode() == NM_DedicatedServer || FMath::IsNearlyEqual(OldHealth, Health))
	{
		return;
	}
	UToonFx* Fx = UToonFx::Get(this);
	if (!Fx || !HasActorBegunPlay())
	{
		return;
	}

	const int32 Change = FMath::RoundToInt32(Health - OldHealth);
	if (Change < 0 || Change >= 10)
	{
		Fx->PopHealth(*this, Change);
	}
	else
	{
		Fx->Sparkle(GetActorLocation(), EToonPuff::Green, Spec.Radius); // self-repair, too little for a number
	}
	if (Change < 0)
	{
		Flash = 1.f;
		if (IsLocallyControlled() && IsPlayerControlled())
		{
			if (AToonCameraManager* Camera = GetLocalCamera(GetWorld()))
			{
				Camera->AddShake(FMath::Clamp(-Change / 60.f, 0.18f, 0.6f));
			}
		}
	}
}

void AToonTank::OnRep_Shield(float OldShield)
{
	// Slow decay is not a hit.
	if (Shield < OldShield - 1.5f)
	{
		if (UToonFx* Fx = UToonFx::Get(this))
		{
			Fx->PlaySound(TEXT("ShieldHit"), GetActorLocation(), 0.6f);
			Fx->Sparkle(GetActorLocation(), EToonPuff::Blue, Spec.Radius);
			Fx->Sparkle(GetActorLocation(), EToonPuff::Blue, Spec.Radius);
		}
	}
}

void AToonTank::OnRep_Dead()
{
	if (!bDead)
	{
		return;
	}
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	// A wreck hides behind nothing.
	Hull->SetVisibility(true);
	Turret->SetVisibility(true);
	Prop->SetVisibility(false);
	Bubble->SetVisibility(false);
	TeamRing->SetVisibility(false);
	AimDots->SetVisibility(false);
	BlastRing->SetVisibility(false);
	bShown = true;
	if (Engine)
	{
		Engine->Stop();
	}
	if (Paint)
	{
		Paint->SetScalarParameterValue(TEXT("Burnt"), bCrushed ? 0.5f : 1.f); // a flat tank keeps its colour
	}

	if (UToonFx* Fx = UToonFx::Get(this))
	{
		if (bCrushed)
		{
			Fx->TankCrushed(GetActorLocation(), Spec.Radius);
			Fx->PlaySound(TEXT("Crush"), GetActorLocation(), 1.f);
		}
		else
		{
			Fx->TankDestroyed(GetActorLocation(), Spec.Radius);
			Fx->PlaySound(TEXT("TankDestroyed"), GetActorLocation(), 1.f);
		}
	}
	if (AToonCameraManager* Camera = GetLocalCamera(GetWorld()))
	{
		const float Distance = FVector::Dist2D(Camera->GetFocus(), GetActorLocation());
		Camera->AddShake(FMath::GetMappedRangeValueClamped(FVector2f(0.f, 2600.f), FVector2f(0.8f, 0.05f), Distance));
	}
}

void AToonTank::UpdateCover()
{
	const AToonTank* Viewer = GetLocalViewer(GetWorld());
	const EToonCover Cover = GetCoverFrom(Viewer);

	// The driver and their friends see the disguise too. That is how they know it works.
	// Only somebody who looks out of the turret does not: they would see the inside of a tree.
	const AToonPlayerController* Driver = Viewer == this ? Cast<AToonPlayerController>(GetController()) : nullptr;
	const bool bLooksOut = Driver && Driver->IsFirstPerson() && !Driver->IsThirdPerson();
	const bool bInOnIt = Viewer && !Viewer->IsDead() && !bLooksOut && (Viewer == this || IsFriend(*Viewer));
	const bool bProp = Ability->IsDisguised() && (Cover == EToonCover::Disguise || bInOnIt);
	const bool bWasProp = Prop->IsVisible();
	if (bProp != bWasProp)
	{
		if (bProp && GetArena())
		{
			Prop->SetStaticMesh(GetArena()->GetDisguise(GetActorLocation()));
			Prop->SetRelativeRotation(FRotator(0.f, HullYaw, 0.f));
		}
		Prop->SetVisibility(bProp);
		if (UToonFx* Fx = UToonFx::Get(this))
		{
			Fx->Leaves(GetActorLocation(), Spec.Radius);
		}
	}

	bShown = !bProp && Cover == EToonCover::None;
	if (Hull->IsVisible() != bShown)
	{
		Hull->SetVisibility(bShown);
		Turret->SetVisibility(bShown);
	}
	const bool bRing = Team != EToonTeam::None && Cover == EToonCover::None;
	if (TeamRing->IsVisible() != bRing)
	{
		TeamRing->SetVisibility(bRing);
	}
}

void AToonTank::TickVisuals(float DeltaTime)
{
	UToonFx* Fx = UToonFx::Get(this);

	if (Paint)
	{
		Paint->SetScalarParameterValue(TEXT("Flash"), Flash);
	}
	Flash = FMath::Max(0.f, Flash - DeltaTime * 6.f);

	if (GetArena())
	{
		// Stands on the hills and leans with them. The part that moves on the network stays on the flat plane.
		const FVector Place = GetMesh()->GetComponentLocation();
		const bool bAfloat = IsSwimming();
		const float Time = float(GetWorld()->GetTimeSeconds());
		const FQuat Tilt = bAfloat ? FQuat(FRotator(2.4f * FMath::Sin(Time * 2.3f), 0.f, 2.f * FMath::Sin(Time * 1.7f)))
			: FQuat::FindBetweenNormals(FVector::UpVector, GetArena()->GroundNormal(Place, Spec.Radius));
		GroundTilt = FQuat::Slerp(GroundTilt, Tilt, FMath::Min(1.f, DeltaTime * 12.f));
		const float Ground = bAfloat ? GetArena()->SurfaceHeight(Place) - 9.f + 3.f * FMath::Sin(Time * 2.8f) : GetArena()->GroundHeight(Place);
		const float Shown = Visual->GetRelativeLocation().Z + ToonRules::PlaneZ;
		// Glides from the shore onto the water and back instead of jumping.
		const float Height = Has(EToonPassive::Amphibious) && FMath::Abs(Shown - Ground) < 120.f ? FMath::FInterpTo(Shown, Ground, DeltaTime, 14.f) : Ground - GetSink();
		Visual->SetRelativeLocationAndRotation(FVector(0, 0, Height - ToonRules::PlaneZ), GroundTilt);
	}

	if (bDead && bCrushed)
	{
		// Pressed flat, and wide enough to see it from above. Then gone.
		DeadFor += DeltaTime;
		const float Flat = FMath::Clamp(DeadFor / 0.09f, 0.f, 1.f);
		const float Left = FMath::GetMappedRangeValueClamped(FVector2f(2.3f, 2.9f), FVector2f(1.f, 0.01f), DeadFor);
		const float Wide = FMath::Lerp(1.f, 1.45f, Flat) * Left;
		Visual->SetRelativeScale3D(FVector(Wide, Wide, FMath::Lerp(1.f, 0.07f, Flat) * Left));
		return;
	}

	if (bDead)
	{
		// The turret is blown off and the burnt hull sinks away.
		DeadFor += DeltaTime;
		const float Fly = FMath::Max(0.f, 520.f * DeadFor - 620.f * DeadFor * DeadFor);
		Turret->SetRelativeLocation(Spec.TurretPivot + FVector(DeadFor * 60.f, 40.f * DeadFor, Fly));
		Turret->SetRelativeRotation(FRotator(FMath::Min(DeadFor, 0.84f) * 210.f, GunYaw + DeadFor * 160.f, 0.f));
		Visual->SetRelativeScale3D(FVector(FMath::GetMappedRangeValueClamped(FVector2f(2.3f, 2.9f), FVector2f(1.f, 0.01f), DeadFor)));

		SmokeDelay -= DeltaTime;
		if (Fx && SmokeDelay <= 0.f && DeadFor < 2.3f)
		{
			SmokeDelay = 0.11f;
			Fx->Puff(EToonPuff::Dark, GetActorLocation() + FMath::VRand() * 20.f, FVector(30, 20, 190), 30.f, 62.f, 0.9f);
		}
		return;
	}

	UpdateCover();

	// Other players' guns arrive in steps. Glide between them.
	if (!HasAuthority() && !IsLocallyControlled())
	{
		const float Target = FRotator::DecompressAxisFromShort(PackedGunYaw);
		GunYaw += FMath::FindDeltaAngleDegrees(GunYaw, Target) * FMath::Min(1.f, DeltaTime * 16.f);
	}

	// The hull turns towards the direction of travel. A tank is happy to drive backwards, so it takes the shorter way round.
	const FVector Velocity = GetVelocity();
	const float Speed = Velocity.Size2D();
	if (Speed > 45.f)
	{
		float Difference = FMath::FindDeltaAngleDegrees(HullYaw, float(Velocity.Rotation().Yaw));
		if (FMath::Abs(Difference) > 100.f)
		{
			Difference = FMath::FindDeltaAngleDegrees(HullYaw, float(Velocity.Rotation().Yaw) + 180.f);
		}
		const float TurnRate = 140.f + Spec.Acceleration * 0.16f;
		HullYaw += FMath::Clamp(Difference, -TurnRate * DeltaTime, TurnRate * DeltaTime);
	}

	// Leans back when it speeds up, dips when it brakes, and rocks away from its own shot.
	const FVector HullForward = FRotator(0.f, HullYaw, 0.f).Vector();
	const float ForwardSpeed = Velocity | HullForward;
	const float Push = DeltaTime > 0.f ? (ForwardSpeed - LastSpeed) / DeltaTime : 0.f;
	LastSpeed = ForwardSpeed;
	Lean = FMath::FInterpTo(Lean, FMath::Clamp(Push * 0.0032f, -7.f, 7.f), DeltaTime, 9.f);
	Recoil = FMath::Max(0.f, Recoil - DeltaTime * FMath::Clamp(3.4f / FMath::Max(GetFireInterval(), 0.2f), 4.f, 14.f));

	const FVector GunForward = FRotator(0.f, GunYaw, 0.f).Vector();
	const float Kick = FMath::Square(Recoil);
	const float KickPitch = Kick * 3.5f * (GunForward | HullForward);
	Hull->SetRelativeRotation(FRotator(Lean + KickPitch, HullYaw, 0.f));
	Turret->SetRelativeRotation(FRotator(Lean * 0.6f, GunYaw, 0.f));
	Turret->SetRelativeLocation(FRotator(0.f, HullYaw, 0.f).RotateVector(FVector(Spec.TurretPivot.X, Spec.TurretPivot.Y, 0.f))
		+ FVector(0, 0, Spec.TurretPivot.Z) - GunForward * Kick * 16.f);

	const bool bShielded = Shield > 0.f && bShown;
	if (Bubble->IsVisible() != bShielded)
	{
		Bubble->SetVisibility(bShielded);
	}
	if (bShielded)
	{
		Bubble->SetRelativeRotation(FRotator(0.f, GetWorld()->GetTimeSeconds() * 60.f, 0.f));
	}

	if (Fx && bShown) // nothing may give a hidden tank away
	{
		DustGap -= Speed * DeltaTime;
		if (DustGap <= 0.f && Speed > 160.f)
		{
			DustGap = 85.f;
			const FVector Side = FRotationMatrix(FRotator(0.f, HullYaw, 0.f)).GetUnitAxis(EAxis::Y) * Spec.Radius * 0.7f;
			const FVector Back = GetActorLocation() - Velocity.GetSafeNormal2D() * Spec.Radius;
			const FVector Where = Back + (FMath::RandBool() ? Side : -Side);
			if (IsSwimming())
			{
				Fx->Splash(Where, Velocity);
			}
			else
			{
				Fx->TrackDust(Where, Velocity);
			}
		}

		SmokeDelay -= DeltaTime;
		if (SmokeDelay <= 0.f && GetHealthFraction() < 0.35f)
		{
			SmokeDelay = 0.2f;
			Fx->Puff(EToonPuff::Dark, GetActorLocation() + FVector(FMath::FRandRange(-20.f, 20.f), FMath::FRandRange(-20.f, 20.f), 40.f), FVector(30, 20, 150), 18.f, 34.f, 0.7f);
		}

		SparkleDelay -= DeltaTime;
		if (SparkleDelay <= 0.f)
		{
			SparkleDelay = 0.09f;
			if (GetBoostSeconds(EToonPickupType::Speed) > 0.f) { Fx->Sparkle(GetActorLocation(), EToonPuff::Spark, Spec.Radius); }
			if (GetBoostSeconds(EToonPickupType::Damage) > 0.f) { Fx->Sparkle(GetActorLocation(), EToonPuff::Fire, Spec.Radius * 0.6f); }
			if (IsStunned())
			{
				Fx->Sparkle(GetActorLocation(), EToonPuff::Blue, Spec.Radius);
				Fx->Sparkle(GetActorLocation(), EToonPuff::Spark, Spec.Radius * 0.7f);
			}
			if (IsBurning())
			{
				Fx->Puff(EToonPuff::Fire, GetActorLocation() + FMath::VRand() * Spec.Radius * 0.6f, FVector(30, 10, 210), 46.f, 16.f, 0.45f);
				Fx->Puff(EToonPuff::Spark, GetActorLocation() + FMath::VRand() * Spec.Radius * 0.6f, FVector(20, 0, 260), 24.f, 8.f, 0.4f);
			}
			if (bOverheated)
			{
				Fx->Puff(EToonPuff::White, GetActorLocation() + GunForward * Spec.MuzzleLength * 0.8f, FVector(20, 0, 150), 16.f, 34.f, 0.5f);
			}
		}
	}

	const bool bIsMine = IsLocallyControlled() && IsPlayerControlled();
	if (bIsMine)
	{
		UpdateAimLine();

		if (!Engine)
		{
			if (USoundBase* Loop = UToonData::Get().Sound(TEXT("Engine")))
			{
				Engine = UGameplayStatics::CreateSound2D(this, Loop, 0.01f, 1.f, 0.f, nullptr, false, false);
				if (Engine)
				{
					Engine->bIsUISound = false; // falls silent while the game is paused
					Engine->Play();
				}
			}
		}
		if (Engine)
		{
			const float Share = FMath::Clamp(Speed / FMath::Max(Spec.MoveSpeed, 1.f), 0.f, 1.5f);
			Engine->SetPitchMultiplier(0.75f + 0.5f * Share);
			Engine->SetVolumeMultiplier(CanAct() ? 0.1f + 0.14f * Share : 0.01f);
		}
	}
}

void AToonTank::UpdateAimLine()
{
	if (!CanAct() || !GetArena())
	{
		if (AimDots->IsVisible())
		{
			AimDots->SetVisibility(false);
			BlastRing->SetVisibility(false);
		}
		return;
	}

	if (AimDots->GetInstanceCount() == 0)
	{
		UStaticMesh* Dot = UToonData::Get().Mesh(TEXT("SM_AimDot"));
		if (!Dot)
		{
			return;
		}
		AimDots->SetStaticMesh(Dot);
		TArray<FTransform> Start;
		Start.Init(FTransform::Identity, AimDotCount);
		AimDots->AddInstances(Start, false);
	}

	FCollisionQueryParams Query(SCENE_QUERY_STAT(ToonAim), false, this);
	for (TActorIterator<AToonTank> It(GetWorld()); It; ++It)
	{
		if (IsFriend(**It))
		{
			Query.AddIgnoredActor(*It);
		}
	}

	// The corners of the way the next shell will take: straight on, through tanks if it can, and off walls if it can.
	const FVector Center(GetActorLocation().X, GetActorLocation().Y, ToonRules::PlaneZ);
	const float GunHeight = GetArena()->GroundHeight(Center);
	TArray<FVector, TInlineAllocator<8>> Corners = { Center };
	FVector Direction = FRotator(0.f, GunYaw, 0.f).Vector();
	float Budget = Spec.Range;
	int32 Pierce = Spec.Pierce;
	int32 Bounces = Spec.Bounces;
	while (Budget > 1.f && Corners.Num() < 7)
	{
		const FVector From = Corners.Last();
		float Rest = Budget;
		const float Reach = GetArena()->Fly(From, Direction, GunHeight, MAX_flt, Rest);

		FHitResult Hit;
		if (!GetWorld()->SweepSingleByChannel(Hit, From, From + Direction * Reach, FQuat::Identity, ECC_ToonShell, FCollisionShape::MakeSphere(Spec.ShellRadius), Query))
		{
			Corners.Add(From + Direction * Reach);
			break;
		}
		const bool bTank = Cast<AToonTank>(Hit.GetActor()) != nullptr;
		if (bTank && Pierce > 0)
		{
			--Pierce;
			Query.AddIgnoredActor(Hit.GetActor());
			continue; // same way again, without that tank
		}
		Corners.Add(Hit.Location + Hit.ImpactNormal.GetSafeNormal2D());
		if (bTank || Bounces <= 0 || Hit.bStartPenetrating)
		{
			break;
		}
		--Bounces;
		GetArena()->Fly(From, Direction, GunHeight, Hit.Distance, Budget);
		Direction = AToonShell::Bounce(Direction, Hit.ImpactNormal);
	}

	float Length = 0.f;
	for (int32 Index = 1; Index < Corners.Num(); ++Index)
	{
		Length += float(FVector::Dist2D(Corners[Index - 1], Corners[Index]));
	}
	const auto Along = [&Corners](float Distance)
	{
		int32 Index = 1;
		for (; Index < Corners.Num() - 1; ++Index)
		{
			const float Leg = float(FVector::Dist2D(Corners[Index - 1], Corners[Index]));
			if (Distance <= Leg)
			{
				break;
			}
			Distance -= Leg;
		}
		return Corners[Index - 1] + (Corners[Index] - Corners[Index - 1]).GetSafeNormal2D() * Distance;
	};
	// At the height of the barrel, so the camera angle does not make the shell miss the dots.
	const auto OnGround = [this](const FVector& Place, float Height) { return FVector(Place.X, Place.Y, GetArena()->SurfaceHeight(Place) + Height); };

	// Evenly spaced from the barrel to the point of impact, with a bigger dot at the end.
	const float First = FMath::Min(Spec.MuzzleLength + 40.f, Length);
	const float Gap = FMath::Max((Length - First) / (AimDotCount - 1), 70.f);
	TArray<FTransform, TInlineAllocator<AimDotCount>> Dots;
	for (int32 Index = 0; Index < AimDotCount; ++Index)
	{
		const bool bLast = Index == AimDotCount - 1;
		const float Distance = bLast ? Length : First + Index * Gap;
		const bool bVisible = bLast || Distance < Length - 40.f;
		Dots.Emplace(FQuat::Identity, OnGround(Along(FMath::Min(Distance, Length)), ToonRules::PlaneZ - 20.f), FVector(bVisible ? (bLast ? 2.4f : 1.f) : 0.001f));
	}
	AimDots->SetVisibility(true);
	AimDots->BatchUpdateInstancesTransforms(0, MakeArrayView(Dots), true, true, true);

	if (Spec.SplashRadius > 0.f)
	{
		if (!BlastRing->GetStaticMesh())
		{
			BlastRing->SetStaticMesh(UToonData::Get().Mesh(TEXT("SM_Ring")));
			BlastRing->SetMaterial(0, UToonData::Get().MakeFlat(this, FLinearColor(FColor(255, 120, 40))));
		}
		const FVector Target = Along(Length);
		BlastRing->SetWorldLocationAndRotation(OnGround(Target, 12.f), FQuat::FindBetweenNormals(FVector::UpVector, GetArena()->GroundNormal(Target, Spec.SplashRadius * 0.6f)));
		BlastRing->SetVisibility(true);
	}
}
