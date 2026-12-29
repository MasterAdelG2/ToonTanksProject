#include "Tank/ToonSmoke.h"

#include "Arena/ToonArena.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Core/ToonData.h"
#include "Core/ToonSettings.h"
#include "Core/ToonTypes.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Tank/ToonTank.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonSmoke)

namespace
{
	constexpr float ThinOutSeconds = 1.1f;
}

AToonSmoke::AToonSmoke()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(2.f);

	Cloud = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Cloud"));
	Cloud->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Cloud->SetCanEverAffectNavigation(false);
	Cloud->SetCastShadow(false);
	RootComponent = Cloud;
}

void AToonSmoke::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AToonSmoke, EndsAt, COND_InitialOnly);
}

void AToonSmoke::Lay(UWorld& World, const FVector& Location)
{
	const FTransform Place(FVector(Location.X, Location.Y, ToonRules::PlaneZ));
	AToonSmoke* Smoke = World.SpawnActorDeferred<AToonSmoke>(StaticClass(), Place, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	const float Life = UToonSettings::Get().SmokeLifeSeconds;
	Smoke->EndsAt = float(World.GetGameState()->GetServerWorldTimeSeconds()) + Life;
	Smoke->InitialLifeSpan = Life + 0.5f;
	Smoke->FinishSpawning(Place);
}

float AToonSmoke::GetThickness() const
{
	const AGameStateBase* State = GetWorld()->GetGameState();
	const float Left = EndsAt - (State ? float(State->GetServerWorldTimeSeconds()) : 0.f);
	const float Age = UToonSettings::Get().SmokeLifeSeconds - Left;
	return FMath::Clamp(Age / 0.35f, 0.f, 1.f) * FMath::Clamp(Left / ThinOutSeconds, 0.f, 1.f);
}

bool AToonSmoke::Covers(const UWorld* World, const FVector& Location)
{
	const float Radius = UToonSettings::Get().SmokeRadius;
	for (TActorIterator<AToonSmoke> It(World); It; ++It)
	{
		if (It->GetThickness() > 0.55f && FVector::Dist2D(It->GetActorLocation(), Location) < Radius)
		{
			return true;
		}
	}
	return false;
}

void AToonSmoke::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	UToonData& Data = UToonData::Get();
	UMaterialInstanceDynamic* Paint = UMaterialInstanceDynamic::Create(Data.Material(TEXT("M_Puff")), this);
	if (Paint)
	{
		Paint->SetVectorParameterValue(TEXT("Color"), FLinearColor(FColor(216, 222, 232)));
	}
	Cloud->SetStaticMesh(Data.Mesh(TEXT("SM_Puff")));
	Cloud->SetMaterial(0, Paint);

	// Evenly over the circle like the seeds of a sunflower. Bigger in the middle.
	const float Radius = UToonSettings::Get().SmokeRadius;
	const AToonArena* Arena = AToonArena::Find(GetWorld());
	constexpr int32 Count = 17;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const float Out = FMath::Sqrt((Index + 0.5f) / Count);
		const FVector Offset = FRotator(0.f, Index * 137.5f, 0.f).Vector() * Out * Radius * 0.86f;
		const float Ground = Arena ? Arena->SurfaceHeight(GetActorLocation() + Offset) : 0.f;
		Puffs.Add({ Offset + FVector(0., 0., Ground - ToonRules::PlaneZ), Radius * FMath::Lerp(0.95f, 0.62f, Out), FMath::FRandRange(0.f, 6.f) });
	}
	Shown.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.001)), Count);
	Cloud->AddInstances(Shown, false);
}

void AToonSmoke::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (Puffs.IsEmpty())
	{
		return;
	}

	const AToonTank* Viewer = AToonTank::GetLocalViewer(GetWorld());
	const bool bInside = Viewer && !Viewer->IsDead() && FVector::Dist2D(Viewer->GetActorLocation(), GetActorLocation()) < UToonSettings::Get().SmokeRadius * 1.25f;
	Flat = FMath::FInterpTo(Flat, bInside ? 1.f : 0.f, DeltaTime, 7.f);

	const float Thickness = GetThickness();
	const float Time = float(GetWorld()->GetTimeSeconds());
	for (int32 Index = 0; Index < Puffs.Num(); ++Index)
	{
		const FPuff& Puff = Puffs[Index];
		const float Size = Puff.Size * FMath::Max(0.01f, Thickness) * (1.f + 0.07f * FMath::Sin(Time * 1.7f + Puff.Phase));
		const float Tall = FMath::Lerp(0.8f, 0.16f, Flat);
		const FVector Drift(FMath::Sin(Time * 0.6f + Puff.Phase) * 14.f, FMath::Cos(Time * 0.5f + Puff.Phase) * 14.f, Size * Tall * 0.32f);
		Shown[Index] = FTransform(FRotator(0.f, Puff.Phase * 57.f + Time * 9.f, 0.f), Puff.Place + Drift, FVector(Size, Size, Size * Tall) / 100.f);
	}
	Cloud->BatchUpdateInstancesTransforms(0, Shown, false, true, true);
}
