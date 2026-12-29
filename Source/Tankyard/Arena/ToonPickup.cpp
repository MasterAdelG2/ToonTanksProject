#include "Arena/ToonPickup.h"

#include "Arena/ToonArena.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ToonData.h"
#include "Core/ToonSettings.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FX/ToonFx.h"
#include "Net/UnrealNetwork.h"
#include "Tank/ToonTank.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonPickup)

namespace
{
	/** Eases to 1 with a little overshoot. */
	float PopIn(float T)
	{
		const float U = T - 1.f;
		return 1.f + 2.7f * U * U * U + 1.7f * U * U;
	}
}

AToonPickup::AToonPickup()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(8.f);

	Trigger = CreateDefaultSubobject<USphereComponent>(TEXT("Trigger"));
	Trigger->InitSphereRadius(75.f);
	Trigger->SetCollisionResponseToAllChannels(ECR_Ignore);
	Trigger->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Trigger->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Trigger->SetGenerateOverlapEvents(true);
	RootComponent = Trigger;

	Item = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Item"));
	Item->SetupAttachment(RootComponent);
	Item->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Item->SetCanEverAffectNavigation(false);
	Item->SetVisibility(false);
}

void AToonPickup::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AToonPickup, Type, COND_InitialOnly);
	DOREPLIFETIME(AToonPickup, bAvailable);
}

EToonPickupType AToonPickup::PickType(const UWorld* World)
{
	// How many of the tanks still in the fight are short of each supply, 0 to 1
	float Fuel = 0.f, Health = 0.f, Ammo = 0.f;
	int32 Alive = 0;
	for (TActorIterator<AToonTank> It(World); It; ++It)
	{
		if (!It->IsDead())
		{
			++Alive;
			Fuel += It->GetFuelFraction() < 0.35f ? 1.f : 0.f;
			Health += It->GetHealthFraction() < 0.5f ? 1.f : 0.f;
			Ammo += It->GetAmmoFraction() < 0.35f ? 1.f : 0.f;
		}
	}
	const float Share = 1.f / FMath::Max(Alive, 1);
	const TPair<EToonPickupType, float> Weights[] =
	{
		{ EToonPickupType::Fuel, 16.f + 26.f * Fuel * Share },
		{ EToonPickupType::Health, 16.f + 14.f * Health * Share },
		{ EToonPickupType::Ammo, 18.f + 40.f * Ammo * Share },
		{ EToonPickupType::Speed, 10.f },
		{ EToonPickupType::Shield, 10.f },
		{ EToonPickupType::Radar, 9.f },
		{ EToonPickupType::Damage, 10.f },
	};

	float Total = 0.f;
	for (const TPair<EToonPickupType, float>& Entry : Weights)
	{
		Total += Entry.Value;
	}
	float Roll = FMath::FRandRange(0.f, Total);
	for (const TPair<EToonPickupType, float>& Entry : Weights)
	{
		Roll -= Entry.Value;
		if (Roll < 0.f)
		{
			return Entry.Key;
		}
	}
	return EToonPickupType::Ammo;
}

void AToonPickup::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		Type = PickType(GetWorld());
	}
	Phase = FMath::FRandRange(0.f, 6.f);
	if (const AToonArena* Arena = AToonArena::Find(GetWorld()))
	{
		Ground = Arena->GroundHeight(GetActorLocation());
	}
	if (GetNetMode() != NM_DedicatedServer)
	{
		Item->SetStaticMesh(UToonData::Get().Mesh(FString::Printf(TEXT("SM_Pickup_%s"), UToonData::PickupKey(Type))));
	}
}

void AToonPickup::Vanish()
{
	if (HasAuthority() && bAvailable)
	{
		bAvailable = false;
		ForceNetUpdate();
		SetLifeSpan(1.f); // long enough for every phone to hear about it
	}
}

void AToonPickup::TryGive(AToonTank* Tank)
{
	if (bAvailable && Tank && Tank->ApplyPickup(Type))
	{
		MulticastTaken(Type, Tank);
		Vanish();
	}
}

void AToonPickup::MulticastTaken_Implementation(EToonPickupType Taken, AToonTank* By)
{
	Size = 0.f; // gone at once, it is in the tank now
	if (UToonFx* Fx = UToonFx::Get(this))
	{
		Fx->PickupTaken(GetActorLocation(), Taken);
		Fx->PlaySound(TEXT("Pickup"), GetActorLocation(), 0.8f);
		// Health already shows how much it was worth.
		if (By && By->IsLocallyControlled() && By->IsPlayerControlled() && Taken != EToonPickupType::Health)
		{
			Fx->Pop(By->GetActorLocation(), UToonData::PickupName(Taken), UToonData::PickupColor(Taken));
		}
	}
}

void AToonPickup::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Age += DeltaTime;

	if (HasAuthority() && bAvailable)
	{
		// Asked every frame: a full tank on top of a fuel can starts to need it after a while.
		TArray<AActor*> Waiting;
		Trigger->GetOverlappingActors(Waiting, AToonTank::StaticClass());
		for (AActor* Actor : Waiting)
		{
			TryGive(Cast<AToonTank>(Actor));
		}
		if (Age > UToonSettings::Get().PickupLifeSeconds)
		{
			Vanish();
		}
	}

	if (GetNetMode() != NM_DedicatedServer)
	{
		Size = bAvailable ? FMath::Min(1.f, Size + DeltaTime * 3.f) : FMath::Max(0.f, Size - DeltaTime * 4.f);
		Phase += DeltaTime;
		Item->SetVisibility(Size > 0.f);
		Item->SetRelativeLocation(FVector(0, 0, Ground + 4.f + FMath::Sin(Phase * 2.6f) * 9.f));
		Item->SetRelativeRotation(FRotator(0.f, Phase * 75.f, 0.f));
		Item->SetRelativeScale3D(FVector(1.12f * FMath::Max(0.05f, bAvailable ? PopIn(Size) : Size)));
	}
}
