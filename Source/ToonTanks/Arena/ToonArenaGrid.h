// An arena as a grid of cells, parsed from the text in DT_Arenas. No engine objects, so it can be unit tested.

#pragma once

#include "CoreMinimal.h"

enum class EToonCell : uint8
{
	Floor,
	Wall,
	Tree,
	Rock,
	Crate,
	CrackedWall,
	Water
};

/** Obstacles that some tanks do not care about. */
enum class EToonWay : uint8
{
	Normal = 0,
	Swims = 1,
	Crushes = 2
};
ENUM_CLASS_FLAGS(EToonWay)

/** The camera looks along +X, so the top text row is at +X and the first column is at -Y. */
struct TOONTANKS_API FToonArenaGrid
{
	/** Wide enough for the biggest tank to drive through one cell. */
	static constexpr float CellSize = 220.f;

	/** How much higher a hill is than the ground around it. */
	static constexpr float LevelHeight = 190.f;

	/** The shape of the ground is stored with this many points per cell, in both directions. */
	static constexpr int32 PointsPerCell = 2;

	/** Returns false and explains why when the layout cannot be played. Leave HeightRows empty for flat ground. */
	bool Parse(const TArray<FString>& Rows, const TArray<FString>& HeightRows, FString* OutError = nullptr);

	bool IsInside(const FIntPoint& Cell) const { return Cell.X >= 0 && Cell.Y >= 0 && Cell.X < Width && Cell.Y < Height; }
	EToonCell At(const FIntPoint& Cell) const { return IsInside(Cell) ? Cells[Cell.Y * Width + Cell.X] : EToonCell::Wall; }
	bool IsEdge(const FIntPoint& Cell) const { return Cell.X <= 0 || Cell.Y <= 0 || Cell.X >= Width - 1 || Cell.Y >= Height - 1; }
	bool BlocksTanks(const FIntPoint& Cell, EToonWay Way = EToonWay::Normal) const;

	/** Centre of a cell on the flat plane the rules use, relative to the middle of the arena. */
	FVector ToWorld(const FIntPoint& Cell) const;
	FIntPoint ToCell(const FVector& Location) const;

	/** Half the size along X (up the screen) and Y (across the screen). */
	FVector2D GetHalfSize() const { return FVector2D(Height, Width) * (CellSize * 0.5f); }

	// ---- High and low ground ----

	/** Height of the ground at a place. Hills have soft sides, ponds are below zero. */
	float HeightAt(const FVector& Location) const { return Sample(Heights, Location); }

	/** 0 on dry land, 1 in the middle of a pond. */
	float WaterAt(const FVector& Location) const { return Sample(Wetness, Location); }

	/** The few centimetres no field is ever level by. Goes on outside the arena. */
	static float NaturalBumps(const FVector& Location);

	// ---- Crates, cracked walls and trees ----

	/** Everything that can be destroyed, in reading order. The position in this list is its number on every machine. */
	TArray<FIntPoint> Blocks;

	EToonCell GetBlockType(int32 Block) const { return BlockTypes[Block]; }

	/** A broken block leaves open ground behind. */
	void SetBroken(int32 Block, bool bBroken);

	// ---- Getting around ----

	/** Shortest route in cells, including both ends. Never cuts a corner. */
	bool FindPath(const FIntPoint& From, const FIntPoint& To, TArray<FIntPoint>& OutPath, EToonWay Way = EToonWay::Normal) const;

	/** Nearest open cell, for goals that landed on something solid. */
	FIntPoint NearestFloor(const FIntPoint& Cell, EToonWay Way = EToonWay::Normal) const;

	int32 Width = 0;
	int32 Height = 0;

	/** X is the column, Y is the row. */
	TArray<FIntPoint> Spawns;

	/** Open cells with room around them that everybody can reach without breaking anything. Pickups appear here. */
	TArray<FIntPoint> OpenSpots;

private:
	void ShapeGround(const TArray<uint8>& Levels);
	void FindOpenSpots();
	float Sample(const TArray<float>& Field, const FVector& Location) const;

	TArray<EToonCell> Cells;
	TArray<EToonCell> BlockTypes;

	/** (Width * PointsPerCell + 1) points per line, top line first. */
	TArray<float> Heights;
	TArray<float> Wetness;
};
