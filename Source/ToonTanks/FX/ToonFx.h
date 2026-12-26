// All effects are small solid balls that grow, fly and shrink away, like the smoke of the first prototype.
// Each colour is one instanced mesh, so a screen full of explosions costs a handful of draw calls and,
// because nothing is see-through, no overdraw on phones.
//
// Callers give places on the flat plane the rules use. Everything is lifted onto the hills here.

#pragma once

#include "CoreMinimal.h"
#include "Core/ToonTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "ToonFx.generated.h"

class AToonArena;
class UInstancedStaticMeshComponent;
enum class EToonCell : uint8;

enum class EToonPuff : uint8
{
	White,
	Grey,
	Dark,
	Fire,
	Spark,
	Dirt,
	Blue,
	Green,
	Leaf,
	Wood,

	Count
};

/** A number that jumps out of a tank when it is hit. The HUD draws these. */
struct FToonPop
{
	FVector Location = FVector::ZeroVector;
	FText Text;
	FLinearColor Color = FLinearColor::White;
	float Age = 0.f;

	/** Set for health won or lost, so quick hits on the same tank add up to one number. */
	TWeakObjectPtr<const AActor> Source;
	int32 Amount = 0;

	static constexpr float Life = 0.8f;
};

UCLASS()
class TOONTANKS_API UToonFx : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UToonFx* Get(const UObject* WorldContext);

	void Puff(EToonPuff Kind, const FVector& Location, const FVector& Velocity, float StartSize, float EndSize, float Life, float Gravity = 0.f);

	void MuzzleFlash(const FVector& Location, const FVector& Direction, float Scale);
	void ShellTrail(const FVector& Location, float Scale, bool bPower);
	void ShellHit(const FVector& Location, const FVector& Normal, float Scale);
	void Explosion(const FVector& Location, float Radius);

	/** A ring that runs over the ground to the edge of everything an exploding shell hurts. */
	void BlastWave(const FVector& Location, float Radius);
	void TankDestroyed(const FVector& Location, float Radius);

	/** Flattened by a crusher: scrap and dust instead of fire. */
	void TankCrushed(const FVector& Location, float Radius);

	/** A crate or a cracked wall loses pieces or falls apart, or a tree comes down. */
	void BlockHit(const FVector& Location, EToonCell Type, bool bGone);
	void TrackDust(const FVector& Location, const FVector& Velocity);

	/** Water thrown up by a swimming tank. */
	void Splash(const FVector& Location, const FVector& Velocity);

	/** A blue ring that runs to the edge of everything an EMP stuns. */
	void EmpWave(const FVector& Location, float Radius);

	/** One lick of a flame. Call it again and again while it burns. */
	void Flame(const FVector& Muzzle, const FVector& Direction, float Range, float Angle);

	/** Fire out of the back of a charging tank. */
	void Exhaust(const FVector& Location, const FVector& Velocity);
	void Dig(const FVector& Location, float Radius);
	void Leaves(const FVector& Location, float Radius);
	void PickupTaken(const FVector& Location, EToonPickupType Type);
	void Sparkle(const FVector& Location, EToonPuff Kind, float Radius);

	/** Raises a place on the plane to where it is drawn. */
	FVector Lift(const FVector& Location) const;

	void Pop(const FVector& Location, const FText& Text, const FLinearColor& Color);

	/** Health lost (below zero) or won. */
	void PopHealth(const AActor& Source, int32 Change);
	const TArray<FToonPop>& GetPops() const { return Pops; }

	/** Quieter the further it is from what the player is looking at. */
	void PlaySound(const TCHAR* Name, const FVector& Location, float Volume = 1.f, float PitchRange = 0.06f);

	// UTickableWorldSubsystem
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FParticle
	{
		FVector Location;
		FVector Velocity;
		FQuat Rotation;
		float StartSize;
		float EndSize;
		float Age;
		float Life;
		float Gravity;
		float Floor;
	};

	static constexpr int32 MaxPerKind = 140;

	bool PrepareLayers();
	void Burst(EToonPuff Kind, const FVector& Location, int32 Count, float Speed, float UpSpeed, float Size, float Life, float Gravity);

	TArray<FParticle> Particles[int32(EToonPuff::Count)];
	TArray<FTransform> Transforms;
	TArray<FToonPop> Pops;

	mutable TWeakObjectPtr<const AToonArena> Arena;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Owner;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Layers;
};
