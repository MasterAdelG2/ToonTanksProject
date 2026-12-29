#include "Arena/ToonArenaGrid.h"

#include "Algo/Reverse.h"
#include "Core/ToonTypes.h"

namespace
{
	/** Soft random hills and dips between -1 and 1, the same on every machine. */
	float Wobble(float X, float Y)
	{
		const auto Corner = [](int32 CellX, int32 CellY)
		{
			const uint32 Hash = HashCombine(GetTypeHash(CellX * 7919), GetTypeHash(CellY * 104729));
			return float(Hash % 2001) / 1000.f - 1.f;
		};
		const int32 CellX = FMath::FloorToInt32(X);
		const int32 CellY = FMath::FloorToInt32(Y);
		const float U = FMath::SmoothStep(0.f, 1.f, X - CellX);
		const float V = FMath::SmoothStep(0.f, 1.f, Y - CellY);
		return FMath::BiLerp(Corner(CellX, CellY), Corner(CellX + 1, CellY), Corner(CellX, CellY + 1), Corner(CellX + 1, CellY + 1), U, V);
	}
}

bool FToonArenaGrid::BlocksTanks(const FIntPoint& Cell, EToonWay Way) const
{
	switch (At(Cell))
	{
	case EToonCell::Floor: return false;
	case EToonCell::Water: return !EnumHasAnyFlags(Way, EToonWay::Swims);
	case EToonCell::Tree:  return !EnumHasAnyFlags(Way, EToonWay::Crushes) || IsEdge(Cell); // nobody drives out of the arena
	default:               return true;
	}
}

bool FToonArenaGrid::Parse(const TArray<FString>& Rows, const TArray<FString>& HeightRows, FString* OutError)
{
	const auto Fail = [this, OutError](const FString& Reason)
	{
		if (OutError)
		{
			*OutError = Reason;
		}
		*this = FToonArenaGrid();
		return false;
	};

	*this = FToonArenaGrid();
	Height = Rows.Num();
	Width = Height > 0 ? Rows[0].Len() : 0;
	if (Width < 8 || Height < 8 || Width > 96 || Height > 96)
	{
		return Fail(FString::Printf(TEXT("The layout is %d x %d. Both sides must be between 8 and 96."), Width, Height));
	}

	Cells.SetNumZeroed(Width * Height);
	for (int32 Row = 0; Row < Height; ++Row)
	{
		if (Rows[Row].Len() != Width)
		{
			return Fail(FString::Printf(TEXT("Row %d has %d characters instead of %d."), Row + 1, Rows[Row].Len(), Width));
		}
		for (int32 Column = 0; Column < Width; ++Column)
		{
			const FIntPoint Cell(Column, Row);
			EToonCell& Type = Cells[Row * Width + Column];
			switch (Rows[Row][Column])
			{
			case TEXT('.'): Type = EToonCell::Floor; break;
			case TEXT('#'): Type = EToonCell::Wall; break;
			case TEXT('B'): Type = EToonCell::CrackedWall; break;
			case TEXT('T'): Type = EToonCell::Tree; break;
			case TEXT('R'): Type = EToonCell::Rock; break;
			case TEXT('C'): Type = EToonCell::Crate; break;
			case TEXT('~'): Type = EToonCell::Water; break;
			case TEXT('S'): Type = EToonCell::Floor; Spawns.Add(Cell); break;
			default:
				return Fail(FString::Printf(TEXT("Unknown character '%c' in row %d, column %d."), Rows[Row][Column], Row + 1, Column + 1));
			}

			const bool bBreakable = Type == EToonCell::Crate || Type == EToonCell::CrackedWall;
			const bool bEdge = IsEdge(Cell);
			if (bEdge && (Type == EToonCell::Floor || bBreakable))
			{
				return Fail(FString::Printf(TEXT("The edge is open or breakable at row %d, column %d. Tanks could drive out."), Row + 1, Column + 1));
			}
			if (bBreakable || (Type == EToonCell::Tree && !bEdge))
			{
				Blocks.Add(Cell);
				BlockTypes.Add(Type);
			}
		}
	}

	TArray<uint8> Levels;
	Levels.SetNumZeroed(Width * Height);
	if (!HeightRows.IsEmpty())
	{
		if (HeightRows.Num() != Height)
		{
			return Fail(FString::Printf(TEXT("The heights have %d rows instead of %d."), HeightRows.Num(), Height));
		}
		for (int32 Row = 0; Row < Height; ++Row)
		{
			if (HeightRows[Row].Len() != Width)
			{
				return Fail(FString::Printf(TEXT("Row %d of the heights has %d characters instead of %d."), Row + 1, HeightRows[Row].Len(), Width));
			}
			for (int32 Column = 0; Column < Width; ++Column)
			{
				const TCHAR Mark = HeightRows[Row][Column];
				Levels[Row * Width + Column] = Mark == TEXT('1') ? 1 : Mark == TEXT('2') ? 2 : 0;
			}
		}
	}

	if (Spawns.Num() < ToonRules::MaxPlayers)
	{
		return Fail(FString::Printf(TEXT("Only %d tank starts (S). %d are needed."), Spawns.Num(), ToonRules::MaxPlayers));
	}

	// Everyone must be able to reach everyone, without having to break anything.
	TArray<FIntPoint> Path;
	for (const FIntPoint& Start : Spawns)
	{
		if (!FindPath(Spawns[0], Start, Path))
		{
			return Fail(FString::Printf(TEXT("Row %d, column %d cannot be reached."), Start.Y + 1, Start.X + 1));
		}
	}

	ShapeGround(Levels);
	FindOpenSpots();
	return true;
}

void FToonArenaGrid::ShapeGround(const TArray<uint8>& Levels)
{
	const int32 Columns = Width * PointsPerCell + 1;
	const int32 Lines = Height * PointsPerCell + 1;

	// How much of the ground around each point passes the test. Blurred, so square cells turn into round shapes.
	const auto Soften = [&](TFunctionRef<bool(int32)> Test)
	{
		TArray<float> Field;
		Field.SetNumUninitialized(Columns * Lines);
		for (int32 Line = 0; Line < Lines; ++Line)
		{
			for (int32 Column = 0; Column < Columns; ++Column)
			{
				// A point on the edge of a cell belongs to both sides.
				const int32 Left = FMath::Max((Column + PointsPerCell - 1) / PointsPerCell - 1, 0);
				const int32 Right = FMath::Min(Column / PointsPerCell, Width - 1);
				const int32 Up = FMath::Max((Line + PointsPerCell - 1) / PointsPerCell - 1, 0);
				const int32 Down = FMath::Min(Line / PointsPerCell, Height - 1);
				const int32 Hits = int32(Test(Up * Width + Left)) + int32(Test(Up * Width + Right)) + int32(Test(Down * Width + Left)) + int32(Test(Down * Width + Right));
				Field[Line * Columns + Column] = Hits * 0.25f;
			}
		}

		TArray<float> Before;
		for (int32 Pass = 0; Pass < 3; ++Pass)
		{
			for (const FIntPoint Step : { FIntPoint(1, 0), FIntPoint(0, 1) })
			{
				Before = Field;
				for (int32 Line = 0; Line < Lines; ++Line)
				{
					for (int32 Column = 0; Column < Columns; ++Column)
					{
						const int32 Back = FMath::Max(Line - Step.Y, 0) * Columns + FMath::Max(Column - Step.X, 0);
						const int32 Ahead = FMath::Min(Line + Step.Y, Lines - 1) * Columns + FMath::Min(Column + Step.X, Columns - 1);
						const int32 Here = Line * Columns + Column;
						Field[Here] = Before[Here] * 0.5f + (Before[Back] + Before[Ahead]) * 0.25f;
					}
				}
			}
		}
		return Field;
	};

	Wetness = Soften([this](int32 Index) { return Cells[Index] == EToonCell::Water; });
	const TArray<float> Low = Soften([&Levels](int32 Index) { return Levels[Index] >= 1; });
	const TArray<float> High = Soften([&Levels](int32 Index) { return Levels[Index] >= 2; });

	Heights.SetNumUninitialized(Columns * Lines);
	for (int32 Line = 0; Line < Lines; ++Line)
	{
		for (int32 Column = 0; Column < Columns; ++Column)
		{
			const int32 Index = Line * Columns + Column;
			const FVector Place = FVector(Height * 0.5f - float(Line) / PointsPerCell, float(Column) / PointsPerCell - Width * 0.5f, 0.f) * CellSize;

			// The foot of a hill wanders a little, its top and the ground around it stay level.
			const float Wander = 0.12f * Wobble(Place.X / 330.f, Place.Y / 330.f);
			const float Hill = FMath::SmoothStep(0.2f, 0.8f, Low[Index] + Wander) + FMath::SmoothStep(0.2f, 0.8f, High[Index] + Wander);
			const float Pond = FMath::SmoothStep(0.34f, 0.8f, Wetness[Index]);
			Heights[Index] = Hill * LevelHeight + NaturalBumps(Place) * (1.f - Pond) - Pond * 80.f;
		}
	}
}

float FToonArenaGrid::NaturalBumps(const FVector& Location)
{
	return 6.f * Wobble(Location.X / 720.f + 31.f, Location.Y / 720.f) + 3.f * Wobble(Location.X / 310.f, Location.Y / 310.f + 17.f);
}

float FToonArenaGrid::Sample(const TArray<float>& Field, const FVector& Location) const
{
	if (Field.IsEmpty())
	{
		return 0.f;
	}
	const int32 Columns = Width * PointsPerCell;
	const int32 Lines = Height * PointsPerCell;
	const float Column = FMath::Clamp(float(Location.Y / CellSize + Width * 0.5) * PointsPerCell, 0.f, float(Columns));
	const float Line = FMath::Clamp(float(Height * 0.5 - Location.X / CellSize) * PointsPerCell, 0.f, float(Lines));
	const int32 Left = FMath::Min(FMath::FloorToInt32(Column), Columns - 1);
	const int32 Top = FMath::Min(FMath::FloorToInt32(Line), Lines - 1);
	const float* Corner = &Field[Top * (Columns + 1) + Left];
	return FMath::BiLerp(Corner[0], Corner[1], Corner[Columns + 1], Corner[Columns + 2], Column - Left, Line - Top);
}

void FToonArenaGrid::FindOpenSpots()
{
	TArray<bool> Seen;
	Seen.SetNumZeroed(Width * Height);
	TArray<FIntPoint> Next = { Spawns[0] };
	Seen[Spawns[0].Y * Width + Spawns[0].X] = true;
	while (!Next.IsEmpty())
	{
		const FIntPoint Cell = Next.Pop();
		bool bRoomy = true;
		for (int32 Y = -1; Y <= 1; ++Y)
		{
			for (int32 X = -1; X <= 1; ++X)
			{
				const FIntPoint Near = Cell + FIntPoint(X, Y);
				const bool bBlocked = BlocksTanks(Near);
				bRoomy &= !bBlocked;
				if ((X == 0 || Y == 0) && !bBlocked && !Seen[Near.Y * Width + Near.X])
				{
					Seen[Near.Y * Width + Near.X] = true;
					Next.Add(Near);
				}
			}
		}
		if (bRoomy)
		{
			OpenSpots.Add(Cell);
		}
	}
}

void FToonArenaGrid::SetBroken(int32 Block, bool bBroken)
{
	const FIntPoint Cell = Blocks[Block];
	Cells[Cell.Y * Width + Cell.X] = bBroken ? EToonCell::Floor : BlockTypes[Block];
}

FVector FToonArenaGrid::ToWorld(const FIntPoint& Cell) const
{
	return FVector(
		(Height * 0.5f - Cell.Y - 0.5f) * CellSize,
		(Cell.X - Width * 0.5f + 0.5f) * CellSize,
		0.f);
}

FIntPoint FToonArenaGrid::ToCell(const FVector& Location) const
{
	return FIntPoint(
		FMath::FloorToInt32(Location.Y / CellSize + Width * 0.5f),
		FMath::FloorToInt32(Height * 0.5f - Location.X / CellSize));
}

FIntPoint FToonArenaGrid::NearestFloor(const FIntPoint& Cell, EToonWay Way) const
{
	FIntPoint Best = Cell;
	int32 BestDistance = MAX_int32;
	for (int32 Row = 0; Row < Height; ++Row)
	{
		for (int32 Column = 0; Column < Width; ++Column)
		{
			const FIntPoint Candidate(Column, Row);
			const int32 Distance = (Candidate - Cell).SizeSquared();
			if (Distance < BestDistance && !BlocksTanks(Candidate, Way))
			{
				Best = Candidate;
				BestDistance = Distance;
			}
		}
	}
	return Best;
}

bool FToonArenaGrid::FindPath(const FIntPoint& From, const FIntPoint& To, TArray<FIntPoint>& OutPath, EToonWay Way) const
{
	OutPath.Reset();
	if (!IsInside(From) || !IsInside(To) || BlocksTanks(From, Way) || BlocksTanks(To, Way))
	{
		return false;
	}

	struct FOpen
	{
		FIntPoint Cell;
		float Score;
		bool operator<(const FOpen& Other) const { return Score < Other.Score; }
	};

	static const FIntPoint Steps[] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1} };

	TArray<float> Cost;
	TArray<int32> CameFrom;
	Cost.Init(MAX_flt, Cells.Num());
	CameFrom.Init(INDEX_NONE, Cells.Num());

	const auto IndexOf = [this](const FIntPoint& Cell) { return Cell.Y * Width + Cell.X; };

	TArray<FOpen> Open;
	Open.HeapPush({ From, 0.f });
	Cost[IndexOf(From)] = 0.f;

	while (!Open.IsEmpty())
	{
		FOpen Current;
		Open.HeapPop(Current, EAllowShrinking::No);
		if (Current.Cell == To)
		{
			for (int32 Index = IndexOf(To); Index != INDEX_NONE; Index = CameFrom[Index])
			{
				OutPath.Add(FIntPoint(Index % Width, Index / Width));
			}
			Algo::Reverse(OutPath);
			return true;
		}

		const int32 CurrentIndex = IndexOf(Current.Cell);
		for (const FIntPoint& Step : Steps)
		{
			const FIntPoint Next = Current.Cell + Step;
			if (BlocksTanks(Next, Way))
			{
				continue;
			}
			const bool bDiagonal = Step.X != 0 && Step.Y != 0;
			if (bDiagonal && (BlocksTanks(Current.Cell + FIntPoint(Step.X, 0), Way) || BlocksTanks(Current.Cell + FIntPoint(0, Step.Y), Way)))
			{
				continue;
			}
			const float NewCost = Cost[CurrentIndex] + (bDiagonal ? UE_SQRT_2 : 1.f);
			const int32 NextIndex = IndexOf(Next);
			if (NewCost < Cost[NextIndex])
			{
				Cost[NextIndex] = NewCost;
				CameFrom[NextIndex] = CurrentIndex;
				Open.HeapPush({ Next, NewCost + float((To - Next).Size()) });
			}
		}
	}
	return false;
}
