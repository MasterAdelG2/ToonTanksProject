#include "Arena/ToonShowroom.h"

#include "Components/StaticMeshComponent.h"
#include "Core/ToonData.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonShowroom)

AToonShowroom::AToonShowroom()
{
	PrimaryActorTick.bCanEverTick = true;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	const auto AddMesh = [this](const TCHAR* Name, USceneComponent* Parent)
	{
		UStaticMeshComponent* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Mesh->SetupAttachment(Parent);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		return Mesh;
	};

	Floor = AddMesh(TEXT("Floor"), RootComponent);
	Floor->SetCastShadow(false);
	Podium = AddMesh(TEXT("Podium"), RootComponent);

	Turntable = CreateDefaultSubobject<USceneComponent>(TEXT("Turntable"));
	Turntable->SetupAttachment(RootComponent);
	Turntable->SetRelativeLocation(FVector(0, 0, 34));

	Hull = AddMesh(TEXT("Hull"), Turntable);
	Turret = AddMesh(TEXT("Turret"), Turntable);
}

AToonShowroom* AToonShowroom::Find(const UWorld* World)
{
	const TActorIterator<AToonShowroom> It(World);
	return It ? *It : nullptr;
}

void AToonShowroom::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (IsRunningCommandlet())
	{
		return;
	}

	UToonData& Data = UToonData::Get();
	Podium->SetStaticMesh(Data.Mesh(TEXT("SM_Podium")));
	Floor->SetStaticMesh(Data.Mesh(TEXT("SM_Plane")));
	Floor->SetRelativeScale3D(FVector(90.f, 90.f, 1.f));
	if (UMaterialInterface* Material = Data.Material(TEXT("M_Floor")))
	{
		UMaterialInstanceDynamic* Dynamic = UMaterialInstanceDynamic::Create(Material, this);
		Dynamic->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(FColor(62, 104, 178)));
		Dynamic->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(FColor(52, 90, 160)));
		Floor->SetMaterial(0, Dynamic);
	}
	ShownTank = INDEX_NONE;
	ShowTank(0, 0, 0);
	Hop = 0.f;
}

void AToonShowroom::ShowTank(int32 TankIndex, int32 ColorIndex, int32 SkinIndex)
{
	if (TankIndex == ShownTank && ColorIndex == ShownColor && SkinIndex == ShownSkin)
	{
		return;
	}
	const bool bNewTank = TankIndex != ShownTank;
	ShownTank = TankIndex;
	ShownColor = ColorIndex;
	ShownSkin = SkinIndex;

	if (bNewTank)
	{
		const FToonTankRow& Spec = UToonData::Get().GetTank(TankIndex);
		Hull->SetStaticMesh(Spec.Hull.LoadSynchronous());
		Turret->SetStaticMesh(Spec.Turret.LoadSynchronous());
		Turret->SetRelativeLocation(Spec.TurretPivot);
		Hop = 1.f;
	}

	Paint = UToonData::Get().MakePaint(this, ColorIndex, SkinIndex);
	Hull->SetMaterial(0, Paint);
	Turret->SetMaterial(0, Paint);
}

float AToonShowroom::GetTurn() const
{
	return Turntable->GetRelativeRotation().Yaw;
}

void AToonShowroom::Spin(float Degrees)
{
	bHeld = true;
	Dragged += Degrees;
}

void AToonShowroom::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (bHeld)
	{
		// Follows the finger, and remembers how fast it was for when it lets go.
		Swing = FMath::Lerp(Swing, Dragged / FMath::Max(DeltaTime, 0.001f), 0.35f);
		Turntable->AddLocalRotation(FRotator(0.f, Dragged, 0.f));
		RestFor = 4.f;
	}
	else
	{
		RestFor = FMath::Max(0.f, RestFor - DeltaTime);
		Swing = FMath::FInterpTo(Swing, 0.f, DeltaTime, 2.6f);
		const float ByItself = RestFor > 0.f ? 0.f : TurnSpeed;
		Turntable->AddLocalRotation(FRotator(0.f, (Swing + ByItself) * DeltaTime, 0.f));
	}
	Dragged = 0.f;
	bHeld = false; // the finger says so again every frame

	// The gun slowly looks around, so the player sees that it moves on its own.
	Turret->SetRelativeRotation(FRotator(0.f, 28.f * FMath::Sin(GetWorld()->GetTimeSeconds() * 0.8f), 0.f));

	Hop = FMath::Max(0.f, Hop - DeltaTime * 2.8f);
	const float Height = FMath::Sin(Hop * UE_PI) * 46.f;
	const float Squash = 1.f + 0.16f * FMath::Sin(FMath::Clamp(1.f - Hop * 3.f, 0.f, 1.f) * UE_PI) * (Hop > 0.f ? 1.f : 0.f);
	Turntable->SetRelativeLocation(FVector(0, 0, 34 + Height));
	Turntable->SetRelativeScale3D(FVector(Squash, Squash, 2.f - Squash));
}

void AToonShowroom::GetView(bool bLobby, FVector& OutLocation, FRotator& OutRotation, float& OutFieldOfView) const
{
	// Where the tank appears on the screen. -1 is the left or bottom edge, 1 the right or top.
	// The interface covers the right side, in the lobby also the part below the tank, and in the menu the logo is above it.
	const FVector2D Place = bLobby ? FVector2D(-0.5, 0.37) : FVector2D(-0.43, -0.15);
	const double Distance = bLobby ? 1300. : 900.;

	OutFieldOfView = 46.f;
	OutRotation = FRotator(-24.f, 0.f, 0.f);

	const double HalfWidth = Distance * FMath::Tan(FMath::DegreesToRadians(OutFieldOfView * 0.5));
	const double HalfHeight = HalfWidth * 9. / 16.;
	const FRotationMatrix Axes(OutRotation);
	OutLocation = GetActorLocation() + FVector(0, 0, 62)
		- Axes.GetUnitAxis(EAxis::X) * Distance
		- Axes.GetUnitAxis(EAxis::Y) * Place.X * HalfWidth
		- Axes.GetUnitAxis(EAxis::Z) * Place.Y * HalfHeight;
}
