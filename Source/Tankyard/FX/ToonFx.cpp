#include "FX/ToonFx.h"

#include "Arena/ToonArena.h"
#include "Arena/ToonArenaGrid.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Core/ToonData.h"
#include "Engine/World.h"
#include "Game/ToonCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonFx)

namespace
{
	FLinearColor PuffColor(EToonPuff Kind)
	{
		switch (Kind)
		{
		case EToonPuff::Grey:  return FLinearColor(FColor(170, 175, 185));
		case EToonPuff::Dark:  return FLinearColor(FColor(62, 64, 78));
		case EToonPuff::Fire:  return FLinearColor(FColor(255, 128, 32));
		case EToonPuff::Spark: return FLinearColor(FColor(255, 220, 70));
		case EToonPuff::Dirt:  return FLinearColor(FColor(214, 190, 150));
		case EToonPuff::Blue:  return FLinearColor(FColor(90, 200, 255));
		case EToonPuff::Green: return FLinearColor(FColor(95, 225, 120));
		case EToonPuff::Leaf:  return FLinearColor(FColor(84, 178, 78));
		case EToonPuff::Wood:  return FLinearColor(FColor(176, 118, 62));
		default:               return FLinearColor(FColor(250, 250, 250));
		}
	}
}

UToonFx* UToonFx::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UToonFx>() : nullptr;
}

bool UToonFx::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UToonFx::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UToonFx, STATGROUP_Tickables);
}

void UToonFx::Deinitialize()
{
	Layers.Reset();
	Owner = nullptr;
	Super::Deinitialize();
}

bool UToonFx::PrepareLayers()
{
	if (Owner)
	{
		return true;
	}
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer || !World->HasBegunPlay())
	{
		return false;
	}

	UToonData& Data = UToonData::Get();
	UStaticMesh* Mesh = Data.Mesh(TEXT("SM_Puff"));
	UMaterialInterface* Material = Data.Material(TEXT("M_Puff"));
	if (!Mesh || !Material)
	{
		return false;
	}

	FActorSpawnParameters Params;
	Params.ObjectFlags = RF_Transient;
	Owner = World->SpawnActor<AActor>(Params);
	USceneComponent* Root = NewObject<USceneComponent>(Owner, TEXT("Root"));
	Owner->SetRootComponent(Root);
	Root->RegisterComponent();

	TArray<FTransform> Hidden;
	Hidden.Init(FTransform(FQuat::Identity, FVector(0, 0, -5000), FVector(0.001f)), MaxPerKind);

	for (int32 Kind = 0; Kind < int32(EToonPuff::Count); ++Kind)
	{
		UMaterialInstanceDynamic* Dynamic = UMaterialInstanceDynamic::Create(Material, this);
		Dynamic->SetVectorParameterValue(TEXT("Color"), PuffColor(EToonPuff(Kind)));

		UInstancedStaticMeshComponent* Layer = NewObject<UInstancedStaticMeshComponent>(Owner);
		Layer->SetupAttachment(Root);
		Layer->SetStaticMesh(Mesh);
		Layer->SetMaterial(0, Dynamic);
		Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Layer->SetCanEverAffectNavigation(false);
		Layer->SetCastShadow(false);
		Layer->SetVisibility(false);
		Layer->RegisterComponent();
		Layer->AddInstances(Hidden, false);
		Layers.Add(Layer);
	}
	return true;
}

void UToonFx::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	for (int32 Index = Pops.Num() - 1; Index >= 0; --Index)
	{
		Pops[Index].Age += DeltaTime;
		if (Pops[Index].Age >= FToonPop::Life)
		{
			Pops.RemoveAt(Index);
		}
	}

	if (!PrepareLayers())
	{
		return;
	}

	for (int32 Kind = 0; Kind < int32(EToonPuff::Count); ++Kind)
	{
		TArray<FParticle>& List = Particles[Kind];
		UInstancedStaticMeshComponent* Layer = Layers[Kind];

		for (int32 Index = List.Num() - 1; Index >= 0; --Index)
		{
			FParticle& Particle = List[Index];
			Particle.Age += DeltaTime;
			if (Particle.Age >= Particle.Life)
			{
				List.RemoveAtSwap(Index, EAllowShrinking::No);
				continue;
			}
			Particle.Velocity.Z -= Particle.Gravity * DeltaTime;
			Particle.Velocity *= FMath::Max(0.f, 1.f - 2.2f * DeltaTime);
			Particle.Location += Particle.Velocity * DeltaTime;
			if (Particle.Location.Z < Particle.Floor && Particle.Velocity.Z < 0.f)
			{
				Particle.Location.Z = Particle.Floor;
				Particle.Velocity.Z *= -0.35f;
			}
		}

		if (List.IsEmpty())
		{
			if (Layer->IsVisible())
			{
				Layer->SetVisibility(false);
			}
			continue;
		}

		Transforms.Reset(MaxPerKind);
		for (const FParticle& Particle : List)
		{
			// Pops up quickly, holds, then shrinks to nothing.
			const float T = Particle.Age / Particle.Life;
			const float Grow = FMath::InterpEaseOut(0.35f, 1.f, FMath::Min(T * 5.f, 1.f), 2.f);
			const float Shrink = 1.f - FMath::Square(FMath::Max(0.f, (T - 0.35f) / 0.65f));
			const float Size = FMath::Lerp(Particle.StartSize, Particle.EndSize, T) * Grow * Shrink;
			Transforms.Emplace(Particle.Rotation, Particle.Location, FVector(FMath::Max(Size, 0.1f) / 100.f));
		}
		while (Transforms.Num() < MaxPerKind)
		{
			Transforms.Emplace(FQuat::Identity, FVector(0, 0, -5000), FVector(0.001f));
		}
		Layer->SetVisibility(true);
		Layer->BatchUpdateInstancesTransforms(0, Transforms, false, true, true);
	}
}

FVector UToonFx::Lift(const FVector& Location) const
{
	if (!Arena.IsValid())
	{
		Arena = AToonArena::Find(GetWorld());
	}
	// On a pond things happen on the water, not at the bottom.
	return Arena.IsValid() ? Location + FVector(0., 0., Arena->SurfaceHeight(Location)) : Location;
}

void UToonFx::Puff(EToonPuff Kind, const FVector& Location, const FVector& Velocity, float StartSize, float EndSize, float Life, float Gravity)
{
	TArray<FParticle>& List = Particles[int32(Kind)];
	if (List.Num() < MaxPerKind)
	{
		const FVector Lifted = Lift(Location);
		const FQuat Rotation(FRotator(FMath::FRandRange(0.f, 360.f), FMath::FRandRange(0.f, 360.f), 0.f));
		List.Add({ Lifted, Velocity, Rotation, StartSize, EndSize, 0.f, Life, Gravity, float(Lifted.Z - Location.Z) + 4.f });
	}
}

void UToonFx::Burst(EToonPuff Kind, const FVector& Location, int32 Count, float Speed, float UpSpeed, float Size, float Life, float Gravity)
{
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const float Angle = 360.f * (Index + FMath::FRand()) / Count;
		const FVector Direction = FRotator(0.f, Angle, 0.f).Vector();
		const FVector Velocity = Direction * Speed * FMath::FRandRange(0.5f, 1.f) + FVector(0, 0, UpSpeed * FMath::FRandRange(0.4f, 1.f));
		Puff(Kind, Location + Direction * Size * 0.3f, Velocity, Size * FMath::FRandRange(0.7f, 1.f), Size * 0.6f, Life * FMath::FRandRange(0.7f, 1.f), Gravity);
	}
}

void UToonFx::MuzzleFlash(const FVector& Location, const FVector& Direction, float Scale)
{
	Puff(EToonPuff::Spark, Location, Direction * 120.f, 60.f * Scale, 40.f * Scale, 0.12f);
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const FVector Drift = Direction * FMath::FRandRange(120.f, 320.f) + FMath::VRand() * 50.f;
		Puff(EToonPuff::White, Location, Drift, 34.f * Scale, 52.f * Scale, FMath::FRandRange(0.25f, 0.45f));
	}
}

void UToonFx::ShellTrail(const FVector& Location, float Scale, bool bPower)
{
	Puff(bPower ? EToonPuff::Fire : EToonPuff::White, Location + FMath::VRand() * 5.f, FVector(0, 0, 20.f), 22.f * Scale, 12.f * Scale, 0.38f);
}

void UToonFx::ShellHit(const FVector& Location, const FVector& Normal, float Scale)
{
	Puff(EToonPuff::Spark, Location, Normal * 60.f, 58.f * Scale, 30.f * Scale, 0.14f);
	for (int32 Index = 0; Index < 5; ++Index)
	{
		const FVector Velocity = (Normal + FMath::VRand() * 0.8f) * FMath::FRandRange(120.f, 300.f);
		Puff(Index % 2 ? EToonPuff::White : EToonPuff::Grey, Location, Velocity, 34.f * Scale, 22.f * Scale, 0.4f);
	}
}

void UToonFx::BlastWave(const FVector& Location, float Radius)
{
	// Slows down as it goes and stops right at the edge, so everybody can see how far the damage reaches.
	constexpr float Life = 0.36f;
	constexpr int32 Count = 26;
	const float Speed = (Radius - 30.f) * 2.2f / (1.f - FMath::Exp(-2.2f * Life));
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FVector Out = FRotator(0.f, 360.f * Index / Count, 0.f).Vector();
		Puff(Index % 2 ? EToonPuff::Fire : EToonPuff::Dirt, FVector(Location.X, Location.Y, 26.f) + Out * 30.f, Out * Speed, 26.f, 54.f, Life);
	}
}

void UToonFx::Explosion(const FVector& Location, float Radius)
{
	const float Size = Radius * 0.55f;
	Puff(EToonPuff::Spark, Location, FVector::ZeroVector, Radius * 1.5f, Radius, 0.16f);
	Burst(EToonPuff::Fire, Location, 9, Radius * 3.2f, Radius * 1.4f, Size, 0.42f, 0.f);
	Burst(EToonPuff::Dark, Location, 7, Radius * 2.4f, Radius * 2.2f, Size * 0.8f, 0.75f, 0.f);
	Burst(EToonPuff::Spark, Location, 6, Radius * 4.5f, 320.f, Size * 0.3f, 0.6f, 700.f);
}

void UToonFx::TankDestroyed(const FVector& Location, float Radius)
{
	Explosion(Location, Radius * 2.4f);
	Burst(EToonPuff::Fire, Location + FVector(0, 0, 40), 8, 260.f, 620.f, Radius * 0.7f, 0.9f, 900.f);
	Burst(EToonPuff::Dark, Location, 12, 620.f, 420.f, Radius * 0.42f, 1.1f, 900.f);
	Burst(EToonPuff::Grey, Location, 8, 200.f, 260.f, Radius * 0.9f, 1.3f, 0.f);
}

void UToonFx::TankCrushed(const FVector& Location, float Radius)
{
	Burst(EToonPuff::Dirt, FVector(Location.X, Location.Y, 14.f), 14, 460.f, 60.f, Radius * 0.6f, 0.7f, 0.f);
	Burst(EToonPuff::Dark, Location, 10, 420.f, 380.f, Radius * 0.36f, 1.f, 900.f);
	Burst(EToonPuff::Spark, Location, 8, 520.f, 260.f, Radius * 0.22f, 0.5f, 700.f);
	Burst(EToonPuff::Grey, Location, 5, 120.f, 140.f, Radius * 0.7f, 0.9f, 0.f);
}

void UToonFx::EmpWave(const FVector& Location, float Radius)
{
	constexpr float Life = 0.42f;
	constexpr int32 Count = 34;
	const float Speed = (Radius - 40.f) * 2.2f / (1.f - FMath::Exp(-2.2f * Life));
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FVector Out = FRotator(0.f, 360.f * Index / Count, 0.f).Vector();
		Puff(Index % 3 ? EToonPuff::Blue : EToonPuff::White, FVector(Location.X, Location.Y, 30.f) + Out * 40.f, Out * Speed, 24.f, 58.f, Life);
	}
	Puff(EToonPuff::White, Location, FVector::ZeroVector, 260.f, 120.f, 0.16f);
	Burst(EToonPuff::Blue, Location, 10, Radius * 1.3f, 420.f, 34.f, 0.6f, 500.f);
}

void UToonFx::Flame(const FVector& Muzzle, const FVector& Direction, float Range, float Angle)
{
	// Everything slows down on its way, see Tick. This is the speed that just gets it to the end.
	const float Life = FMath::FRandRange(0.42f, 0.56f);
	const float Speed = Range * 2.2f / (1.f - FMath::Exp(-2.2f * Life));

	// Fat orange clouds around a thin yellow core
	for (const bool bCore : { false, false, true })
	{
		const FVector Way = Direction.RotateAngleAxis(FMath::FRandRange(-0.5f, 0.5f) * Angle * (bCore ? 0.45f : 1.f), FVector::UpVector);
		const float Reach = FMath::FRandRange(bCore ? 0.35f : 0.6f, bCore ? 0.8f : 1.f);
		Puff(bCore ? EToonPuff::Spark : EToonPuff::Fire, Muzzle + Way * FMath::FRandRange(0.f, 60.f) + FVector(0, 0, bCore ? 22.f : 0.f), Way * Speed * Reach + FVector(0, 0, FMath::FRandRange(0.f, 70.f)),
			bCore ? 26.f : 38.f, bCore ? 74.f : 150.f, Life);
	}
}

void UToonFx::Exhaust(const FVector& Location, const FVector& Velocity)
{
	const FVector Back = Velocity * -0.3f + FMath::VRand() * 90.f;
	Puff(FMath::RandBool() ? EToonPuff::Fire : EToonPuff::Spark, Location, Back + FVector(0, 0, 60), 52.f, 14.f, 0.32f);
	Puff(EToonPuff::Dirt, FVector(Location.X, Location.Y, 12.f), Back + FVector(0, 0, 70), 26.f, 62.f, 0.55f);
}

void UToonFx::Dig(const FVector& Location, float Radius)
{
	Burst(EToonPuff::Dirt, FVector(Location.X, Location.Y, 16.f), 16, Radius * 3.4f, 260.f, Radius * 0.42f, 0.8f, 600.f);
	Burst(EToonPuff::Wood, FVector(Location.X, Location.Y, 16.f), 10, Radius * 4.2f, 380.f, Radius * 0.2f, 0.8f, 900.f);
}

void UToonFx::Leaves(const FVector& Location, float Radius)
{
	Burst(EToonPuff::Leaf, Location + FVector(0, 0, 40), 14, Radius * 3.6f, 240.f, 30.f, 0.7f, 340.f);
}

void UToonFx::Splash(const FVector& Location, const FVector& Velocity)
{
	Puff(EToonPuff::White, FVector(Location.X, Location.Y, 12.f), Velocity * -0.1f + FMath::VRand() * 40.f + FVector(0, 0, 50), 16.f, 40.f, 0.55f);
	Puff(EToonPuff::Blue, FVector(Location.X, Location.Y, 12.f), Velocity * -0.15f + FMath::VRand() * 70.f + FVector(0, 0, 120), 14.f, 9.f, 0.5f, 400.f);
}

void UToonFx::BlockHit(const FVector& Location, EToonCell Type, bool bGone)
{
	const FVector Middle(Location.X, Location.Y, 80.f);
	if (Type == EToonCell::Tree)
	{
		Burst(EToonPuff::Leaf, Middle + FVector(0, 0, 40), 16, 420.f, 300.f, 46.f, 0.9f, 500.f);
		Burst(EToonPuff::Wood, Middle, 6, 300.f, 260.f, 26.f, 0.8f, 900.f);
		PlaySound(TEXT("Break"), Location, 0.6f);
		return;
	}
	const EToonPuff Pieces = Type == EToonCell::Crate ? EToonPuff::Wood : EToonPuff::Grey;
	Burst(Pieces, Middle, bGone ? 14 : 5, bGone ? 480.f : 300.f, bGone ? 420.f : 260.f, bGone ? 44.f : 28.f, bGone ? 1.f : 0.6f, 900.f);
	if (bGone)
	{
		Burst(EToonPuff::Dirt, FVector(Location.X, Location.Y, 20.f), 9, 330.f, 90.f, 70.f, 0.8f, 0.f);
	}
	PlaySound(bGone ? TEXT("Break") : TEXT("HitWall"), Location, bGone ? 0.8f : 0.5f);
}

void UToonFx::TrackDust(const FVector& Location, const FVector& Velocity)
{
	Puff(EToonPuff::Dirt, FVector(Location.X, Location.Y, 10.f), Velocity * -0.12f + FVector(0, 0, 40), 16.f, 32.f, 0.5f);
}

void UToonFx::PickupTaken(const FVector& Location, EToonPickupType Type)
{
	const EToonPuff Kind = Type == EToonPickupType::Health || Type == EToonPickupType::Radar ? EToonPuff::Green
		: Type == EToonPickupType::Shield ? EToonPuff::Blue
		: Type == EToonPickupType::Damage ? EToonPuff::Fire
		: EToonPuff::Spark;
	Burst(Kind, Location, 10, 300.f, 380.f, 26.f, 0.6f, 500.f);
	Burst(EToonPuff::White, Location, 6, 200.f, 160.f, 30.f, 0.4f, 0.f);
}

void UToonFx::Sparkle(const FVector& Location, EToonPuff Kind, float Radius)
{
	const FVector Offset = FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f).Vector() * Radius;
	Puff(Kind, Location + Offset, FVector(0, 0, 90.f), 14.f, 6.f, 0.45f);
}

void UToonFx::Pop(const FVector& Location, const FText& Text, const FLinearColor& Color)
{
	if (Pops.Num() >= 24)
	{
		Pops.RemoveAt(0);
	}
	FToonPop& New = Pops.AddDefaulted_GetRef();
	New.Location = Lift(Location) + FVector(FMath::FRandRange(-25.f, 25.f), FMath::FRandRange(-25.f, 25.f), 60.f);
	New.Text = Text;
	New.Color = Color;
}

void UToonFx::PopHealth(const AActor& Source, int32 Change)
{
	const auto Write = [this, &Source, Change](FToonPop& Out)
	{
		Out.Amount += Change;
		Out.Text = FText::Format(Out.Amount > 0 ? INVTEXT("+{0}") : INVTEXT("{0}"), FText::AsNumber(FMath::Abs(Out.Amount)));
		Out.Location = Lift(Source.GetActorLocation()) + FVector(0, 0, 60.f);
	};

	for (FToonPop& Shown : Pops)
	{
		if (Shown.Source == &Source && Shown.Age < 0.35f && (Shown.Amount > 0) == (Change > 0))
		{
			Write(Shown);
			Shown.Age = FMath::Min(Shown.Age, 0.04f); // jumps again
			return;
		}
	}
	Pop(Source.GetActorLocation(), FText::GetEmpty(), Change < 0 ? FLinearColor(FColor(255, 240, 120)) : FLinearColor(FColor(120, 240, 140)));
	Pops.Last().Source = &Source;
	Write(Pops.Last());
}

void UToonFx::PlaySound(const TCHAR* Name, const FVector& Location, float Volume, float PitchRange)
{
	const UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	float Fade = 1.f;
	const APlayerController* Player = World->GetFirstPlayerController();
	if (const AToonCameraManager* Camera = Player ? Cast<AToonCameraManager>(Player->PlayerCameraManager) : nullptr)
	{
		const float Distance = FVector::Dist2D(Location, Camera->GetFocus());
		Fade = FMath::GetMappedRangeValueClamped(FVector2f(700.f, 4200.f), FVector2f(1.f, 0.12f), Distance);
	}
	if (USoundBase* Sound = UToonData::Get().Sound(Name))
	{
		UGameplayStatics::PlaySound2D(this, Sound, Volume * Fade, FMath::FRandRange(1.f - PitchRange, 1.f + PitchRange));
	}
}
