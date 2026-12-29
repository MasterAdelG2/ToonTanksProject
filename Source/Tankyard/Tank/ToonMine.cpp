#include "Tank/ToonMine.h"

#include "Arena/ToonArena.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ToonData.h"
#include "Core/ToonSettings.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FX/ToonFx.h"
#include "Game/ToonGameState.h"
#include "Game/ToonPlayerState.h"
#include "GameFramework/Controller.h"
#include "Net/UnrealNetwork.h"
#include "Tank/ToonTank.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonMine)

namespace
{
	/** Goes off, or is cleared, when a tank comes this close. */
	constexpr float TriggerGap = 42.f;

	constexpr float BlockDamage = 60.f;
}

AToonMine::AToonMine()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(4.f);

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	const auto AddMesh = [this](const TCHAR* Name)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(RootComponent);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		Part->SetCastShadow(false);
		Part->SetVisibility(false);
		return Part;
	};
	Body = AddMesh(TEXT("Body"));
	Ring = AddMesh(TEXT("Ring"));
}

void AToonMine::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AToonMine, Layer, COND_InitialOnly);
}

AToonMine* AToonMine::Lay(AToonTank& By)
{
	const FTransform Place(FVector(By.GetActorLocation().X, By.GetActorLocation().Y, ToonRules::PlaneZ));
	AToonMine* Mine = By.GetWorld()->SpawnActorDeferred<AToonMine>(StaticClass(), Place, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	Mine->Layer = By.GetPlayerState<AToonPlayerState>();
	Mine->LayerController = By.GetController();
	Mine->FinishSpawning(Place);
	return Mine;
}

void AToonMine::BeginPlay()
{
	Super::BeginPlay();
	const AToonArena* Arena = AToonArena::Find(GetWorld());
	if (GetNetMode() == NM_DedicatedServer || !Arena)
	{
		return;
	}
	UToonData& Data = UToonData::Get();
	const FQuat Tilt = FQuat::FindBetweenNormals(FVector::UpVector, Arena->GroundNormal(GetActorLocation(), 60.f));
	const FVector Ground(0., 0., Arena->GroundHeight(GetActorLocation()) - ToonRules::PlaneZ);
	Body->SetStaticMesh(Data.Mesh(TEXT("SM_Mine")));
	Body->SetRelativeLocationAndRotation(Ground, Tilt);
	Ring->SetStaticMesh(Data.Mesh(TEXT("SM_Ring")));
	Ring->SetRelativeLocationAndRotation(Ground + FVector(0., 0., 6.), Tilt);
}

bool AToonMine::IsHostileTo(const AToonTank& Tank) const
{
	const AToonGameState* State = GetWorld()->GetGameState<AToonGameState>();
	return Layer != Tank.GetPlayerState() && !(State && State->AreFriends(Layer, Tank.GetPlayerState()));
}

bool AToonMine::IsSeenBy(const AToonTank* Viewer) const
{
	return !Viewer || Viewer->IsDead() || !IsHostileTo(*Viewer) || Viewer->Has(EToonPassive::Scout);
}

void AToonMine::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Age += DeltaTime;

	if (GetNetMode() != NM_DedicatedServer && !bGone)
	{
		const AToonTank* Viewer = AToonTank::GetLocalViewer(GetWorld());
		const bool bSeen = IsSeenBy(Viewer);
		if (Body->IsVisible() != bSeen)
		{
			const bool bEnemy = Viewer && IsHostileTo(*Viewer);
			Ring->SetMaterial(0, UToonData::Get().MakeFlat(this, bEnemy ? FLinearColor(FColor(255, 70, 60)) : Layer ? UToonData::PlayerColor(Layer->GetColorIndex()) : FLinearColor::White));
			Body->SetVisibility(bSeen);
			Ring->SetVisibility(bSeen);
		}
		if (bSeen)
		{
			const float Size = 0.62f + 0.07f * FMath::Sin(Age * 5.f);
			Ring->SetRelativeScale3D(FVector(Size, Size, 1.f));
			Body->SetRelativeScale3D(FVector(FMath::Min(1.f, Age * 6.f)));
		}
	}

	if (!HasAuthority() || bGone || Age < UToonSettings::Get().MineArmSeconds)
	{
		return;
	}
	for (TActorIterator<AToonTank> It(GetWorld()); It; ++It)
	{
		if (It->CanAct() && IsHostileTo(**It) && FVector::Dist2D(It->GetActorLocation(), GetActorLocation()) < It->GetSpec().Radius + TriggerGap)
		{
			Go(It->Has(EToonPassive::Scout) ? EEnd::Cleared : EEnd::Exploded);
			return;
		}
	}
}

void AToonMine::Go(EEnd How)
{
	if (!HasAuthority() || bGone)
	{
		return;
	}
	bGone = true;
	if (How == EEnd::Exploded)
	{
		const UToonSettings& Settings = UToonSettings::Get();
		AToonTank::Blast(*GetWorld(), GetActorLocation(), Settings.MineSplash, Settings.MineDamage, BlockDamage, LayerController.Get(), EToonWeapon::Mine);
	}
	MulticastGone(uint8(How));
	SetLifeSpan(1.f); // long enough for every phone to hear about it
}

void AToonMine::MulticastGone_Implementation(uint8 How)
{
	bGone = true;
	Body->SetVisibility(false);
	Ring->SetVisibility(false);

	UToonFx* Fx = UToonFx::Get(this);
	if (!Fx)
	{
		return;
	}
	if (How == uint8(EEnd::Exploded))
	{
		Fx->Explosion(GetActorLocation(), UToonSettings::Get().MineSplash * 0.55f);
		Fx->BlastWave(GetActorLocation(), UToonSettings::Get().MineSplash);
		Fx->PlaySound(TEXT("Boom"), GetActorLocation(), 0.9f);
	}
	else if (How == uint8(EEnd::Cleared))
	{
		Fx->PickupTaken(GetActorLocation(), EToonPickupType::Health);
		Fx->PlaySound(TEXT("Defuse"), GetActorLocation(), 0.8f);
	}
}
