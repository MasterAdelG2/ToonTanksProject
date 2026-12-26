#include "Arena/ToonArena.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ToonData.h"
#include "Core/ToonSettings.h"
#include "Core/ToonTypes.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FX/ToonFx.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "ToonTanks.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonArena)

namespace
{
	const TCHAR* CubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* CylinderPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");

	/** Solid shapes reach well above and below the plane the game is played on. */
	constexpr float SolidHeight = 3.f; // in units of the 100 cm engine shapes

	/** How far scenery continues behind the outer wall, in cells. */
	constexpr int32 BackdropCells = 8;

	/** Everything heavy stands a little deeper than the grass, so no gap shows on uneven ground. */
	constexpr float Sunk = 9.f;

	/** The ground dips to -80 in the middle of a pond. */
	constexpr float WaterLevel = -17.f;

	/** Below this much of its health (of 255) a block looks damaged. */
	constexpr uint8 LooksDamaged = 200;

	const FTransform OutOfSight(FQuat::Identity, FVector(0, 0, -5000), FVector(0.001f));

	/** A small thing that nobody bumps into, and how many of them grow on ten cells. */
	struct FPlant
	{
		const TCHAR* Mesh;
		float OnTenCells;
	};

	struct FThemeArt
	{
		const TCHAR* Wall;
		const TCHAR* Cracked;
		const TCHAR* Border;
		const TCHAR* Tree;
		const TCHAR* Rock;

		TArray<FPlant> Plants;
	};

	const FThemeArt& GetThemeArt(FName Theme)
	{
		static const FThemeArt Meadow = { TEXT("SM_Wall_Brick"), TEXT("SM_Cracked_Brick"), TEXT("SM_Wall_Hedge"), TEXT("SM_Tree_Round"), TEXT("SM_Rock_Grey"),
			{ { TEXT("SM_Grass"), 7.f }, { TEXT("SM_Flowers"), 1.6f }, { TEXT("SM_Pebbles_Grey"), 1.2f } } };
		static const FThemeArt Desert = { TEXT("SM_Wall_Sand"), TEXT("SM_Cracked_Sand"), TEXT("SM_Wall_Mesa"), TEXT("SM_Cactus"), TEXT("SM_Rock_Sand"),
			{ { TEXT("SM_DryGrass"), 2.6f }, { TEXT("SM_Pebbles_Sand"), 2.6f } } };
		static const FThemeArt Snow = { TEXT("SM_Wall_Ice"), TEXT("SM_Cracked_Ice"), TEXT("SM_Wall_Snow"), TEXT("SM_Tree_Pine"), TEXT("SM_Rock_Snow"),
			{ { TEXT("SM_SnowLumps"), 4.f }, { TEXT("SM_Pebbles_Snow"), 1.4f } } };
		static const FThemeArt Yard = { TEXT("SM_Wall_Brick"), TEXT("SM_Cracked_Brick"), TEXT("SM_Wall_Hedge"), TEXT("SM_Tree_Round"), TEXT("SM_Rock_Grey"),
			{ { TEXT("SM_Grass"), 1.6f }, { TEXT("SM_Pebbles_Grey"), 2.6f } } };
		return Theme == TEXT("Desert") ? Desert : Theme == TEXT("Snow") ? Snow : Theme == TEXT("Yard") ? Yard : Meadow;
	}

	/** Same small variation on every machine. */
	FTransform Vary(const FVector& Location, const FIntPoint& Cell, bool bAnyAngle, float ScaleRange)
	{
		FRandomStream Random(HashCombine(GetTypeHash(Cell.X), GetTypeHash(Cell.Y * 7919)));
		const float Yaw = bAnyAngle ? Random.FRandRange(0.f, 360.f) : 90.f * Random.RandRange(0, 3);
		const float Scale = 1.f + Random.FRandRange(-ScaleRange, ScaleRange);
		return FTransform(FRotator(0.f, Yaw, 0.f), Location, FVector(Scale));
	}
}

AToonArena::AToonArena()
{
	PrimaryActorTick.bCanEverTick = false;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

AToonArena* AToonArena::Find(const UWorld* World)
{
	const TActorIterator<AToonArena> It(World);
	return It ? *It : nullptr;
}

void AToonArena::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
#if WITH_EDITOR
	if (GetWorld() && !GetWorld()->IsGameWorld() && !IsRunningCommandlet())
	{
		BuiltIndex = INDEX_NONE;
		Build(PreviewArena);
	}
#endif
}

UInstancedStaticMeshComponent* AToonArena::AddLayer(UStaticMesh* Mesh, const TArray<FTransform>& Instances, bool bCastShadow, bool bFixed)
{
	if (!Mesh || Instances.IsEmpty())
	{
		return nullptr;
	}
	UClass* Kind = bFixed ? UHierarchicalInstancedStaticMeshComponent::StaticClass() : UInstancedStaticMeshComponent::StaticClass();
	UInstancedStaticMeshComponent* Layer = NewObject<UInstancedStaticMeshComponent>(this, Kind, NAME_None, RF_Transient);
	Layer->SetupAttachment(RootComponent);
	Layer->SetStaticMesh(Mesh);
	Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Layer->SetCanEverAffectNavigation(false);
	Layer->SetCastShadow(bCastShadow);
	Layer->RegisterComponent();
	Layer->AddInstances(Instances, false);
	Scenery.Add(Layer);
	return Layer;
}

UInstancedStaticMeshComponent* AToonArena::AddCollision(const TCHAR* ShapePath, const TArray<FTransform>& Instances, ECollisionChannel Kind, bool bStopsShells)
{
	// Invisible boxes and cylinders. Keeping collision apart from the art means a new model can never change the rules.
	UInstancedStaticMeshComponent* Layer = AddLayer(LoadObject<UStaticMesh>(nullptr, ShapePath), Instances, false, false);
	if (Layer)
	{
		Layer->SetVisibility(false);
		Layer->SetCollisionObjectType(Kind);
		Layer->SetCollisionResponseToAllChannels(ECR_Ignore);
		Layer->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		Layer->SetCollisionResponseToChannel(ECC_ToonShell, bStopsShells ? ECR_Block : ECR_Ignore);
		Layer->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}
	return Layer;
}

FTransform AToonArena::Stand(const FTransform& Place, float Sink) const
{
	FTransform Result = Place;
	Result.AddToTranslation(FVector(0, 0, GroundHeight(Place.GetLocation()) - Sink));
	return Result;
}

void AToonArena::Build(int32 ArenaIndex)
{
	if (ArenaIndex == BuiltIndex)
	{
		return;
	}
	BuiltIndex = ArenaIndex;

	for (UInstancedStaticMeshComponent* Layer : Scenery)
	{
		if (Layer)
		{
			Layer->DestroyComponent();
		}
	}
	Scenery.Reset();
	Crates = FBlockLook();
	CrackedWalls = FBlockLook();
	Trees = FBlockLook();
	BlockSlots.Reset();
	ShownStages.Reset();

	UToonData& Data = UToonData::Get();
	const FToonArenaRow& Row = Data.GetArena(ArenaIndex);

	FString Error;
	if (!Grid.Parse(Row.Layout, Row.Heights, &Error))
	{
		UE_LOG(LogToon, Error, TEXT("Arena '%s' cannot be played: %s"), *Row.DisplayName.ToString(), *Error);
		return;
	}

	Theme = Row.Theme;
	const FThemeArt& Art = GetThemeArt(Theme);
	const FVector FullCell(FToonArenaGrid::CellSize / 100.f, FToonArenaGrid::CellSize / 100.f, SolidHeight);

	TArray<FTransform> Walls, Borders, Woods, Rocks;
	TArray<FTransform> SolidBoxes, SolidCylinders, WaterBoxes;

	for (int32 RowIndex = 0; RowIndex < Grid.Height; ++RowIndex)
	{
		for (int32 Column = 0; Column < Grid.Width; ++Column)
		{
			const FIntPoint Cell(Column, RowIndex);
			const FVector Location = Grid.ToWorld(Cell);
			const FVector SolidLocation = Location + FVector(0, 0, ToonRules::PlaneZ);
			const bool bEdge = Grid.IsEdge(Cell);

			switch (Grid.At(Cell))
			{
			case EToonCell::Wall:
				(bEdge ? Borders : Walls).Add(Stand(Vary(Location, Cell, false, 0.f), Sunk));
				SolidBoxes.Add(FTransform(FQuat::Identity, SolidLocation, FullCell));
				break;
			case EToonCell::CrackedWall:
				BlockSlots.Add(CrackedWalls.Places.Add(Stand(Vary(Location, Cell, false, 0.f), Sunk)));
				CrackedWalls.Bodies.Add(FTransform(FQuat::Identity, SolidLocation, FullCell));
				break;
			case EToonCell::Crate:
				BlockSlots.Add(Crates.Places.Add(Stand(Vary(Location, Cell, false, 0.03f), Sunk)));
				Crates.Bodies.Add(FTransform(FQuat::Identity, SolidLocation, FVector(1.9f, 1.9f, SolidHeight)));
				break;
			case EToonCell::Tree:
				{
					const FTransform Place = Stand(Vary(Location, Cell, true, 0.12f), Sunk);
					const FTransform Body(FQuat::Identity, SolidLocation, FVector(1.1f, 1.1f, SolidHeight));
					if (bEdge)
					{
						Woods.Add(Place);
						SolidCylinders.Add(Body);
						break;
					}
					BlockSlots.Add(Trees.Places.Add(Place));
					Trees.Bodies.Add(Body);
				}
				break;
			case EToonCell::Rock:
				Rocks.Add(Stand(Vary(Location, Cell, true, 0.1f), Sunk));
				SolidCylinders.Add(FTransform(FQuat::Identity, SolidLocation, FVector(1.9f, 1.9f, SolidHeight)));
				break;
			case EToonCell::Water:
				WaterBoxes.Add(FTransform(FQuat::Identity, SolidLocation, FullCell));
				break;
			default:
				break;
			}
		}
	}

	// Scenery behind the outer wall, so the camera never shows an empty edge.
	for (int32 RowIndex = -BackdropCells; RowIndex < Grid.Height + BackdropCells; ++RowIndex)
	{
		for (int32 Column = -BackdropCells; Column < Grid.Width + BackdropCells; ++Column)
		{
			const FIntPoint Cell(Column, RowIndex);
			if (Grid.IsInside(Cell))
			{
				continue;
			}
			const int32 Roll = FRandomStream(HashCombine(GetTypeHash(Column + 1000), GetTypeHash(RowIndex * 131 + ArenaIndex))).RandRange(0, 99);
			if (Roll < 18)
			{
				Woods.Add(Stand(Vary(Grid.ToWorld(Cell), Cell, true, 0.25f), Sunk));
			}
			else if (Roll < 22)
			{
				Rocks.Add(Stand(Vary(Grid.ToWorld(Cell), Cell, true, 0.2f), Sunk));
			}
		}
	}

	AddLayer(Data.Mesh(Art.Wall), Walls, true);
	AddLayer(Data.Mesh(Art.Border), Borders, true);
	AddLayer(Data.Mesh(Art.Tree), Woods, true);
	AddLayer(Data.Mesh(Art.Rock), Rocks, true);

	AddCollision(CubePath, SolidBoxes, ECC_WorldStatic, true);
	AddCollision(CylinderPath, SolidCylinders, ECC_WorldStatic, true);
	AddCollision(CubePath, WaterBoxes, ECC_ToonWater, false);

	// Every block has a place in the whole and in the damaged layer. ShowBlocks decides which one is seen.
	const auto AddLook = [this, &Data](FBlockLook& Look, const FString& WholeName, const FString& DamagedName, const TCHAR* BodyPath, ECollisionChannel Kind)
	{
		TArray<FTransform> Hidden;
		Hidden.Init(OutOfSight, Look.Places.Num());
		Look.Whole = AddLayer(Data.Mesh(WholeName), Look.Places, true, false);
		Look.Damaged = AddLayer(Data.Mesh(DamagedName), Hidden, true, false);
		Look.Shapes = AddCollision(BodyPath, Look.Bodies, Kind, true);
	};
	const FString Cracked = Art.Cracked;
	const FString Tree = Art.Tree;
	AddLook(Crates, TEXT("SM_Crate"), TEXT("SM_Crate_Hit"), CubePath, ECC_WorldStatic);
	AddLook(CrackedWalls, Cracked, Cracked + TEXT("_Hit"), CubePath, ECC_WorldStatic);
	AddLook(Trees, Tree, Tree + TEXT("_Down"), CylinderPath, ECC_ToonTree);
	ShownStages.Init(0, Grid.Blocks.Num());

	BuildGround(Row);
	BuildPlants(Theme);
	SetZoneRadius(NoZone);
}

void AToonArena::BuildGround(const FToonArenaRow& Row)
{
	constexpr float Step = FToonArenaGrid::CellSize / FToonArenaGrid::PointsPerCell;
	const int32 Columns = (Grid.Width + BackdropCells * 2) * FToonArenaGrid::PointsPerCell + 1;
	const int32 Lines = (Grid.Height + BackdropCells * 2) * FToonArenaGrid::PointsPerCell + 1;

	TArray<FVector> Points;
	TArray<FVector> Normals;
	TArray<FColor> Colors;
	TArray<FProcMeshTangent> Tangents;
	TArray<int32> Triangles;
	Points.Reserve(Columns * Lines);
	Normals.Reserve(Columns * Lines);
	Colors.Reserve(Columns * Lines);
	Tangents.Reserve(Columns * Lines);
	Triangles.Reserve((Columns - 1) * (Lines - 1) * 6);

	for (int32 Line = 0; Line < Lines; ++Line)
	{
		for (int32 Column = 0; Column < Columns; ++Column)
		{
			FVector Point(((Lines - 1) * 0.5f - Line) * Step, (Column - (Columns - 1) * 0.5f) * Step, 0.f);
			const FVector Normal = GroundNormal(Point, Step);
			Point.Z = GroundHeight(Point);

			// M_Ground picks its colours by these: how high, how steep, how close to water, and whether the ground
			// bends down here (above 0.5, the rim of a hill) or up (below, its foot).
			constexpr float Reach = 170.f;
			const float Around = GroundHeight(Point + FVector(Reach, 0, 0)) + GroundHeight(Point - FVector(Reach, 0, 0))
				+ GroundHeight(Point + FVector(0, Reach, 0)) + GroundHeight(Point - FVector(0, Reach, 0));
			const float High = Point.Z / (2.f * FToonArenaGrid::LevelHeight);
			const float Steep = (1.f - Normal.Z) * 4.f;
			const float Wet = Grid.WaterAt(Point) * 2.f;
			const float Bend = 0.5f + (Point.Z - Around * 0.25f) / (FToonArenaGrid::LevelHeight * 0.5f);
			Colors.Add(FLinearColor(High, Steep, Wet, Bend).ToFColor(false));
			Points.Add(Point);
			Normals.Add(Normal);
			Tangents.Emplace(FVector(Normal.Z, 0.f, -Normal.X).GetSafeNormal(), false);
		}
	}

	for (int32 Line = 0; Line < Lines - 1; ++Line)
	{
		for (int32 Column = 0; Column < Columns - 1; ++Column)
		{
			const int32 A = Line * Columns + Column;
			const int32 B = A + 1;
			const int32 C = A + Columns;
			const int32 D = C + 1;
			// Fold every square along its flatter diagonal, which keeps the edges of hills round. The order makes them face up.
			if (FMath::Abs(Points[A].Z - Points[D].Z) < FMath::Abs(Points[B].Z - Points[C].Z))
			{
				Triangles.Append({ A, D, B, A, C, D });
			}
			else
			{
				Triangles.Append({ A, C, B, B, C, D });
			}
		}
	}

	const auto Prepare = [this](UPrimitiveComponent* Part)
	{
		Part->SetupAttachment(RootComponent);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		Part->SetCastShadow(false);
		Part->RegisterComponent();
	};
	if (!Ground)
	{
		Ground = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
		Prepare(Ground);
		Water = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		Water->SetRelativeLocation(FVector(0, 0, WaterLevel));
		Prepare(Water);
	}
	Ground->ClearAllMeshSections();
	Ground->CreateMeshSection(0, Points, Triangles, Normals, TArray<FVector2D>(), Colors, Tangents, false);

	UToonData& Data = UToonData::Get();
	if (UMaterialInterface* Material = Data.Material(TEXT("M_Ground")))
	{
		GroundMaterial = UMaterialInstanceDynamic::Create(Material, this);
		GroundMaterial->SetVectorParameterValue(TEXT("ColorA"), Row.GroundLight);
		GroundMaterial->SetVectorParameterValue(TEXT("ColorB"), Row.GroundDark);
		GroundMaterial->SetVectorParameterValue(TEXT("Slope"), Row.Slope);
		GroundMaterial->SetVectorParameterValue(TEXT("Shore"), Row.Shore);
		Ground->SetMaterial(0, GroundMaterial);
	}

	Water->SetStaticMesh(Data.Mesh(TEXT("SM_Plane")));
	Water->SetRelativeScale3D(FVector(Grid.GetHalfSize().X / 50.f, Grid.GetHalfSize().Y / 50.f, 1.f));
	if (UMaterialInterface* Material = Data.Material(TEXT("M_Water")))
	{
		UMaterialInstanceDynamic* Dynamic = UMaterialInstanceDynamic::Create(Material, this);
		Dynamic->SetVectorParameterValue(TEXT("Color"), Row.Water);
		Water->SetMaterial(0, Dynamic);
	}
}

void AToonArena::BuildPlants(FName Kind)
{
	FRandomStream Random(BuiltIndex * 977 + 5);
	const FVector2D Half = Grid.GetHalfSize() + FVector2D(BackdropCells * FToonArenaGrid::CellSize * 0.6f);
	const float Cells = float(Half.X * Half.Y * 4. / FMath::Square(FToonArenaGrid::CellSize));

	for (const FPlant& Plant : GetThemeArt(Kind).Plants)
	{
		TArray<FTransform> Places;
		for (int32 Count = FMath::RoundToInt32(Cells * Plant.OnTenCells / 10.f); Count > 0; --Count)
		{
			const FVector Location(Random.FRandRange(-Half.X, Half.X), Random.FRandRange(-Half.Y, Half.Y), 0.);
			const float Yaw = Random.FRandRange(0.f, 360.f);
			const float Scale = Random.FRandRange(0.75f, 1.3f);

			// They grow in patches, on dry open ground.
			const FIntPoint Cell = Grid.ToCell(Location);
			const float Patch = FMath::PerlinNoise2D(FVector2D(Location) / 820. + FVector2D(3.7, 9.1));
			const bool bOpen = !Grid.IsInside(Cell) || (Grid.At(Cell) == EToonCell::Floor && Grid.WaterAt(Location) < 0.12f);
			if (bOpen && Patch > -0.05f)
			{
				Places.Add(Stand(FTransform(FRotator(0.f, Yaw, 0.f), Location, FVector(Scale)), 2.f));
			}
		}
		AddLayer(UToonData::Get().Mesh(Plant.Mesh), Places, false);
	}
}

// ---------------------------------------------------------------------------------------------
// Crates, cracked walls and trees
// ---------------------------------------------------------------------------------------------

void AToonArena::ShowBlocks(const TArray<uint8>& Health, bool bWithEffects)
{
	UToonFx* Fx = bWithEffects ? UToonFx::Get(this) : nullptr;
	for (int32 Block = 0; Block < ShownStages.Num(); ++Block)
	{
		const uint8 Left = Health.IsValidIndex(Block) ? Health[Block] : 255;
		const uint8 Stage = Left == 0 ? 2 : Left < LooksDamaged ? 1 : 0;
		if (Stage == ShownStages[Block])
		{
			continue;
		}
		const bool bWorse = Stage > ShownStages[Block];
		ShownStages[Block] = Stage;
		Grid.SetBroken(Block, Stage == 2);

		// A crate or a wall goes through a damaged look and is gone. A tree falls at once and stays there, flat.
		const EToonCell Type = Grid.GetBlockType(Block);
		const uint8 DamagedStage = Type == EToonCell::Tree ? 2 : 1;
		const FBlockLook& Look = LookOf(Type);
		const int32 Slot = BlockSlots[Block];
		if (Look.Whole && Look.Damaged)
		{
			Look.Whole->UpdateInstanceTransform(Slot, Stage == 0 ? Look.Places[Slot] : OutOfSight, false, true, true);
			Look.Damaged->UpdateInstanceTransform(Slot, Stage == DamagedStage ? Look.Places[Slot] : OutOfSight, false, true, true);
		}
		if (Look.Shapes)
		{
			// A size of zero takes the body out of the collision world. A real size puts it back.
			const FTransform Nothing(FQuat::Identity, Look.Bodies[Slot].GetLocation(), FVector::ZeroVector);
			Look.Shapes->UpdateInstanceTransform(Slot, Stage < 2 ? Look.Bodies[Slot] : Nothing, false, true, true);
		}
		if (bWorse && Fx)
		{
			Fx->BlockHit(Grid.ToWorld(Grid.Blocks[Block]), Type, Stage == 2);
		}
	}
}

UStaticMesh* AToonArena::GetDisguise(const FVector& Location) const
{
	const FIntPoint Cell = Grid.ToCell(Location);
	const bool bCrate = Theme == TEXT("Yard") || HashCombine(GetTypeHash(Cell.X), GetTypeHash(Cell.Y)) % 3 == 0;
	return UToonData::Get().Mesh(bCrate ? TEXT("SM_Crate") : GetThemeArt(Theme).Tree);
}

// ---------------------------------------------------------------------------------------------
// High and low ground
// ---------------------------------------------------------------------------------------------

float AToonArena::GroundHeight(const FVector& Location) const
{
	const FVector2D Half = Grid.GetHalfSize();
	const float Outside = float(FMath::Max(FMath::Abs(Location.X) - Half.X, FMath::Abs(Location.Y) - Half.Y));
	if (Outside <= 0.f || Grid.Width == 0)
	{
		return Grid.HeightAt(Location);
	}
	// The land behind the outer wall rolls away in gentle hills.
	const float Rise = FMath::SmoothStep(0.f, 900.f, Outside);
	return FToonArenaGrid::NaturalBumps(Location) + Rise * (70.f + 130.f * FMath::PerlinNoise2D(FVector2D(Location) / 1100.));
}

FVector AToonArena::GroundNormal(const FVector& Location, float Radius) const
{
	const FVector Ahead(Radius, 0., 0.);
	const FVector Right(0., Radius, 0.);
	return FVector(
		GroundHeight(Location - Ahead) - GroundHeight(Location + Ahead),
		GroundHeight(Location - Right) - GroundHeight(Location + Right),
		Radius * 2.f).GetSafeNormal();
}

float AToonArena::SurfaceHeight(const FVector& Location) const
{
	return IsWater(Location) ? FMath::Max(GroundHeight(Location), WaterLevel) : GroundHeight(Location);
}

float AToonArena::GetRangeCost(float GunHeight, const FVector& Location) const
{
	const bool bFarBelow = GunHeight - GroundHeight(Location) > FToonArenaGrid::LevelHeight * 0.5f;
	return bFarBelow ? 1.f / FMath::Max(1.f, UToonSettings::Get().HighGroundRange) : 1.f;
}

float AToonArena::Fly(const FVector& From, const FVector& Direction, float GunHeight, float MaxDistance, float& Budget) const
{
	constexpr float Step = 55.f;
	float Distance = 0.f;
	while (Budget > 0.f && Distance < MaxDistance)
	{
		const float Length = FMath::Min(Step, MaxDistance - Distance);
		const float Cost = GetRangeCost(GunHeight, From + Direction * (Distance + Length * 0.5f));
		if (Length * Cost >= Budget)
		{
			Distance += Budget / Cost;
			Budget = 0.f;
			break;
		}
		Distance += Length;
		Budget -= Length * Cost;
	}
	return Distance;
}

// ---------------------------------------------------------------------------------------------
// Places
// ---------------------------------------------------------------------------------------------

FVector AToonArena::GetSpawnLocation(int32 SpawnIndex) const
{
	if (Grid.Spawns.IsEmpty())
	{
		return FVector(0, 0, ToonRules::PlaneZ);
	}
	FVector Location = Grid.ToWorld(Grid.Spawns[SpawnIndex % Grid.Spawns.Num()]);
	Location.Z = ToonRules::PlaneZ;
	return Location;
}

float AToonArena::GetSpawnYaw(const FVector& SpawnLocation)
{
	return (-SpawnLocation.GetSafeNormal2D()).Rotation().Yaw;
}

float AToonArena::GetOpenZoneRadius() const
{
	return Grid.GetHalfSize().Size() + FToonArenaGrid::CellSize;
}

void AToonArena::SetZoneRadius(float Radius)
{
	if (GroundMaterial)
	{
		GroundMaterial->SetScalarParameterValue(TEXT("ZoneRadius"), Radius);
	}
}

bool AToonArena::FindPath(const FVector& From, const FVector& To, TArray<FVector>& OutPoints, EToonWay Way) const
{
	OutPoints.Reset();
	TArray<FIntPoint> Path;
	if (!Grid.FindPath(Grid.NearestFloor(Grid.ToCell(From), Way), Grid.NearestFloor(Grid.ToCell(To), Way), Path, Way))
	{
		return false;
	}
	for (int32 Index = 1; Index < Path.Num(); ++Index)
	{
		const bool bLast = Index == Path.Num() - 1;
		if (bLast || Path[Index] - Path[Index - 1] != Path[Index + 1] - Path[Index])
		{
			OutPoints.Add(Grid.ToWorld(Path[Index]) + FVector(0, 0, ToonRules::PlaneZ));
		}
	}
	return true;
}
