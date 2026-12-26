// Builds the battlefield from a row of DT_Arenas. Every machine builds it locally, so switching arena
// in the lobby is instant and costs one replicated number.
//
// The rules are played on a flat plane. Hills and ponds only lift or lower what is drawn there, and
// GroundHeight tells everything that is drawn by how much.

#pragma once

#include "CoreMinimal.h"
#include "Arena/ToonArenaGrid.h"
#include "GameFramework/Actor.h"
#include "ToonArena.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
struct FToonArenaRow;

UCLASS()
class TOONTANKS_API AToonArena : public AActor
{
	GENERATED_BODY()

public:
	AToonArena();

	static AToonArena* Find(const UWorld* World);

	virtual void OnConstruction(const FTransform& Transform) override;

	void Build(int32 ArenaIndex);

	const FToonArenaGrid& GetGrid() const { return Grid; }

	/** Starting place, facing the middle of the arena. */
	FVector GetSpawnLocation(int32 SpawnIndex) const;
	static float GetSpawnYaw(const FVector& SpawnLocation);

	/** Radius of the safe zone while it still covers the whole arena. */
	float GetOpenZoneRadius() const;

	/** Tints the ground outside this circle. */
	void SetZoneRadius(float Radius);

	/** For SetZoneRadius: so wide that nothing is outside. */
	static constexpr float NoZone = 1.e6f;

	/** Way points on the tank plane, skipping the ones on a straight line. */
	bool FindPath(const FVector& From, const FVector& To, TArray<FVector>& OutPoints, EToonWay Way = EToonWay::Normal) const;

	// ---- High and low ground ----

	/** Height of the ground, inside the arena and in the scenery around it. */
	float GroundHeight(const FVector& Location) const;

	/** Points away from the ground, averaged over this much of it. */
	FVector GroundNormal(const FVector& Location, float Radius) const;

	/** The ground, or the water where there is a pond: what a swimming tank stands on. */
	float SurfaceHeight(const FVector& Location) const;
	bool IsWater(const FVector& Location) const { return Grid.WaterAt(Location) > 0.5f; }

	/** How much of its range a shell uses up per centimetre. Less over ground that lies clearly below the gun. */
	float GetRangeCost(float GunHeight, const FVector& Location) const;

	/** How far a shell gets in a straight line, at most MaxDistance. Takes what that costs from Budget. */
	float Fly(const FVector& From, const FVector& Direction, float GunHeight, float MaxDistance, float& Budget) const;

	// ---- Crates, cracked walls and trees ----

	/** Shows, and stops tanks at, what is left of every block. 255 is untouched, 0 is gone. */
	void ShowBlocks(const TArray<uint8>& Health, bool bWithEffects);

	/** Something that stands around here anyway, for a tank that wants to look like it. The same on every machine. */
	UStaticMesh* GetDisguise(const FVector& Location) const;

	/** Which row of DT_Arenas to show in the editor viewport. */
	UPROPERTY(EditAnywhere, Category = "Arena")
	int32 PreviewArena = 0;

private:
	/** One kind of block: how it looks, and the invisible body that stops tanks. Every block has a place in each layer. */
	struct FBlockLook
	{
		TArray<FTransform> Places;
		TArray<FTransform> Bodies;
		UInstancedStaticMeshComponent* Whole = nullptr;

		/** Half broken. For trees: what lies on the ground once they have fallen. */
		UInstancedStaticMeshComponent* Damaged = nullptr;
		UInstancedStaticMeshComponent* Shapes = nullptr;
	};
	FBlockLook& LookOf(EToonCell Type) { return Type == EToonCell::Crate ? Crates : Type == EToonCell::Tree ? Trees : CrackedWalls; }

	/** Many copies of one model. Fixed ones are sorted into groups, so a phone only draws those near the camera. */
	UInstancedStaticMeshComponent* AddLayer(UStaticMesh* Mesh, const TArray<FTransform>& Instances, bool bCastShadow, bool bFixed = true);
	UInstancedStaticMeshComponent* AddCollision(const TCHAR* ShapePath, const TArray<FTransform>& Instances, ECollisionChannel Kind, bool bStopsShells);
	void BuildGround(const FToonArenaRow& Row);
	void BuildPlants(FName Theme);

	/** A transform on the ground at a place on the plane. */
	FTransform Stand(const FTransform& Place, float Sink = 0.f) const;

	// Everything below is made by Build and never saved with the map.

	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> Ground;

	/** One big sheet below the ground. It shows wherever the ground dips under it. */
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Water;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GroundMaterial;

	/** Also keeps the layers alive that FBlockLook points to. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Scenery;

	FToonArenaGrid Grid;
	int32 BuiltIndex = INDEX_NONE;
	FName Theme;

	FBlockLook Crates;
	FBlockLook CrackedWalls;
	FBlockLook Trees;

	/** Position of each block within its look. */
	TArray<int32> BlockSlots;

	/** What is on screen now: 0 whole, 1 damaged, 2 gone. */
	TArray<uint8> ShownStages;
};
