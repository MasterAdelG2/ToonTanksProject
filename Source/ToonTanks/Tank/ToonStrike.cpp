#include "Tank/ToonStrike.h"

#include "Arena/ToonArena.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ToonData.h"
#include "Core/ToonSettings.h"
#include "Core/ToonTypes.h"
#include "Engine/World.h"
#include "FX/ToonFx.h"
#include "GameFramework/Controller.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Tank/ToonTank.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonStrike)

namespace
{
	constexpr float BetweenShells = 0.19f;
	constexpr float FallSeconds = 0.55f;
	constexpr float FallHeight = 1500.f;
	constexpr float BlockDamage = 70.f;

	const FTransform OutOfSight(FQuat::Identity, FVector(0, 0, -6000), FVector(0.001f));
}

AToonStrike::AToonStrike()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(2.f);

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Circle = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Circle"));
	Circle->SetupAttachment(RootComponent);
	Circle->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Circle->SetCanEverAffectNavigation(false);
	Circle->SetCastShadow(false);

	Falling = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Falling"));
	Falling->SetupAttachment(RootComponent);
	Falling->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Falling->SetCanEverAffectNavigation(false);
	Falling->SetCastShadow(false);
}

void AToonStrike::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AToonStrike, Seed, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(AToonStrike, CalledAt, COND_InitialOnly);
}

void AToonStrike::Call(AToonTank& By, const FVector& Target)
{
	UWorld& World = *By.GetWorld();
	const AToonArena* Arena = AToonArena::Find(&World);
	const FVector2D Half = Arena ? Arena->GetGrid().GetHalfSize() : FVector2D(5000.);
	const FTransform Place(FVector(FMath::Clamp(Target.X, -Half.X, Half.X), FMath::Clamp(Target.Y, -Half.Y, Half.Y), ToonRules::PlaneZ));

	const UToonSettings& Settings = UToonSettings::Get();
	AToonStrike* Strike = World.SpawnActorDeferred<AToonStrike>(StaticClass(), Place, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	Strike->Seed = uint8(FMath::RandRange(0, 255));
	Strike->CalledAt = float(World.GetGameState()->GetServerWorldTimeSeconds());
	Strike->Caller = By.GetController();
	Strike->InitialLifeSpan = Settings.ArtilleryDelay + Settings.ArtilleryShells * BetweenShells + 1.f;
	Strike->FinishSpawning(Place);
}

void AToonStrike::BeginPlay()
{
	Super::BeginPlay();
	const UToonSettings& Settings = UToonSettings::Get();
	FRandomStream Random(Seed);
	for (int32 Shell = 0; Shell < Settings.ArtilleryShells; ++Shell)
	{
		// Spread around the circle in turn, so no two land on the same spot.
		const float Angle = 360.f * (Shell * 0.38f + Random.FRandRange(-0.08f, 0.08f));
		const float Out = Shell == 0 ? 0.12f : FMath::Sqrt(Random.FRandRange(0.12f, 0.9f));
		Places.Add(GetActorLocation() + FRotator(0.f, Angle, 0.f).Vector() * Out * Settings.ArtilleryRadius);
	}

	const AToonArena* Arena = AToonArena::Find(GetWorld());
	if (GetNetMode() == NM_DedicatedServer || !Arena)
	{
		return;
	}
	UToonData& Data = UToonData::Get();
	Circle->SetStaticMesh(Data.Mesh(TEXT("SM_Ring")));
	Circle->SetMaterial(0, Data.MakeFlat(this, FLinearColor(FColor(255, 60, 50))));
	Circle->SetRelativeLocationAndRotation(FVector(0., 0., Arena->SurfaceHeight(GetActorLocation()) - ToonRules::PlaneZ + 16.),
		FQuat::FindBetweenNormals(FVector::UpVector, Arena->GroundNormal(GetActorLocation(), Settings.ArtilleryRadius * 0.7f)));
	Falling->SetStaticMesh(Data.Mesh(TEXT("SM_Shell_Big")));
	TArray<FTransform> Start;
	Start.Init(OutOfSight, Places.Num());
	Falling->AddInstances(Start, false);

	if (UToonFx* Fx = UToonFx::Get(this))
	{
		Fx->PlaySound(TEXT("Whistle"), GetActorLocation(), 0.8f);
	}
}

void AToonStrike::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const AGameStateBase* State = GetWorld()->GetGameState();
	const UToonSettings& Settings = UToonSettings::Get();
	const float Age = State ? float(State->GetServerWorldTimeSeconds()) - CalledAt : 0.f;
	const auto LandsAt = [&Settings](int32 Shell) { return Settings.ArtilleryDelay + Shell * BetweenShells; };

	while (Landed < Places.Num() && Age >= LandsAt(Landed))
	{
		Land(Landed++);
	}
	if (GetNetMode() == NM_DedicatedServer || Falling->GetInstanceCount() == 0)
	{
		return;
	}

	// The circle snaps together, then blinks until the last shell is down.
	const float Snap = 1.f + 0.7f * FMath::Square(FMath::Max(0.f, 1.f - Age / 0.3f));
	const float Beat = 1.f + 0.03f * FMath::Sin(Age * 16.f);
	Circle->SetRelativeScale3D(FVector(FVector2D(Settings.ArtilleryRadius / 100.f * Snap * Beat), 1.));
	Circle->SetVisibility(Landed < Places.Num());

	UToonFx* Fx = UToonFx::Get(this);
	for (int32 Shell = 0; Shell < Places.Num(); ++Shell)
	{
		const float Until = LandsAt(Shell) - Age;
		FTransform Where = OutOfSight;
		if (Until > 0.f && Until < FallSeconds)
		{
			const FVector Down = Places[Shell] - GetActorLocation() + FVector(-0.22f, 0.f, 1.f) * FallHeight * (Until / FallSeconds);
			Where = FTransform(FRotator(-78.f, 0.f, 0.f), Down + FVector(0., 0., Fx ? Fx->Lift(Places[Shell]).Z - Places[Shell].Z : 0.), FVector(2.4f));
			if (Fx)
			{
				Fx->Puff(EToonPuff::Grey, Places[Shell] + FVector(-0.22f, 0.f, 1.f) * FallHeight * (Until / FallSeconds + 0.05f), FVector::ZeroVector, 34.f, 16.f, 0.35f);
			}
		}
		Falling->UpdateInstanceTransform(Shell, Where, false, Shell == Places.Num() - 1, true);
	}
}

void AToonStrike::Land(int32 Shell)
{
	const UToonSettings& Settings = UToonSettings::Get();
	if (UToonFx* Fx = UToonFx::Get(this))
	{
		Fx->Explosion(Places[Shell], Settings.ArtillerySplash * 0.5f);
		Fx->BlastWave(Places[Shell], Settings.ArtillerySplash);
		Fx->PlaySound(TEXT("Boom"), Places[Shell], 0.75f);
	}
	if (HasAuthority())
	{
		AToonTank::Blast(*GetWorld(), Places[Shell], Settings.ArtillerySplash, Settings.ArtilleryDamage, BlockDamage, Caller.Get(), EToonWeapon::Artillery);
	}
}
