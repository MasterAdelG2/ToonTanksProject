#include "Game/ToonCameraManager.h"

#include "Arena/ToonArena.h"
#include "Arena/ToonShowroom.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ToonData.h"
#include "Core/ToonGameInstance.h"
#include "Core/ToonSaveGame.h"
#include "Core/ToonTypes.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Game/ToonGameState.h"
#include "Game/ToonPlayerController.h"
#include "Tank/ToonTank.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonCameraManager)

AToonCameraManager::AToonCameraManager()
{
	// Vivid, flat colours. The filmic curve would wash the toon palette out.
	DefaultFOV = 50.f;
}

void AToonCameraManager::AddShake(float Amount)
{
	const UToonGameInstance* GameInstance = GetGameInstance<UToonGameInstance>();
	if (GameInstance && !GameInstance->GetProfile().bCameraShake)
	{
		return;
	}
	Shake = FMath::Min(1.f, Shake + Amount);
}

float AToonCameraManager::FitToScreen(float FieldOfView) const
{
	int32 Width = 0;
	int32 Height = 0;
	if (PCOwner)
	{
		PCOwner->GetViewportSize(Width, Height);
	}
	const float Squarer = Width > 0 && Height > 0 ? (16.f / 9.f) * Height / Width : 1.f;
	return Squarer <= 1.f ? FieldOfView : FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(FieldOfView * 0.5f)) * Squarer));
}

void AToonCameraManager::UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime)
{
	const UWorld* World = GetWorld();
	const AToonGameState* State = World ? World->GetGameState<AToonGameState>() : nullptr;
	const AToonPlayerController* Player = Cast<AToonPlayerController>(PCOwner);

	FMinimalViewInfo& View = OutVT.POV;
	View.ProjectionMode = ECameraProjectionMode::Perspective;
	View.bConstrainAspectRatio = false;
	View.AspectRatio = 16.f / 9.f;

	FPostProcessSettings& Post = View.PostProcessSettings;
	View.PostProcessBlendWeight = 1.f;
	Post.bOverride_AutoExposureMethod = true;
	Post.AutoExposureMethod = AEM_Manual;
	Post.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	Post.AutoExposureApplyPhysicalCameraExposure = false;
	Post.bOverride_AutoExposureBias = true;
	Post.AutoExposureBias = 0.f;
	Post.bOverride_VignetteIntensity = true;
	Post.VignetteIntensity = 0.f;
	Post.bOverride_MotionBlurAmount = true;
	Post.MotionBlurAmount = 0.f;
	Post.bOverride_ToneCurveAmount = true;
	Post.ToneCurveAmount = 0.f;
	Post.bOverride_ExpandGamut = true;
	Post.ExpandGamut = 0.f;
	Post.bOverride_BlueCorrection = true;
	Post.BlueCorrection = 0.f;

	// Menu and lobby
	if (!Player || !State || State->GetPhase() == EToonPhase::Lobby)
	{
		if (const AToonShowroom* Showroom = AToonShowroom::Find(World))
		{
			Showroom->GetView(State != nullptr, View.Location, View.Rotation, View.FOV);
			View.FOV = FitToScreen(View.FOV);
			LastWatched = nullptr;
		}
		ShowSky(false, View.Location);
		return;
	}

	const AToonTank* Tank = Player->GetWatchedTank();
	const bool bResults = State->GetPhase() == EToonPhase::Results;
	const bool bAlongGun = Player->IsFirstPerson() && !bResults;
	const int32 Zoom = bAlongGun ? 1 : Player->GetZoom();
	const float WantedDistance = FightDistance * (bResults ? 0.55f : Zoom == 0 ? CloseZoom : Zoom == 2 ? FarZoom : 1.f);

	FVector WantedFocus = Focus;
	FVector WantedAhead = FVector::ZeroVector;
	if (Tank)
	{
		WantedFocus = Tank->GetGroundPoint();
		if (!Tank->IsDead() && !bResults)
		{
			WantedAhead = FRotator(0.f, Tank->GetGunYaw(), 0.f).Vector() * LookAhead;
		}
	}

	// Cut to a new tank when it is far away, glide otherwise.
	if (LastWatched != Tank)
	{
		const bool bFirst = !LastWatched.IsValid();
		LastWatched = const_cast<AToonTank*>(Tank);
		if (bFirst || FVector::Dist2D(Focus, WantedFocus) > 3500.f)
		{
			Focus = WantedFocus;
			Ahead = WantedAhead;
			Distance = WantedDistance * 1.35f; // drops in from above
		}
	}

	Focus = FMath::VInterpTo(Focus, WantedFocus, DeltaTime, 14.f);
	Ahead = FMath::VInterpTo(Ahead, WantedAhead, DeltaTime, LookAheadSpeed);
	Distance = FMath::FInterpTo(Distance, WantedDistance, DeltaTime, 3.f);

	// Do not waste the picture on what lies behind the outer wall.
	FVector Middle = Focus + Ahead;
	if (const AToonArena* Arena = AToonArena::Find(World))
	{
		const FVector2D Half = Arena->GetGrid().GetHalfSize() - FVector2D(680.f, 1150.f) * (Distance / FightDistance);
		if (Half.X > 0. && Half.Y > 0. && !bResults)
		{
			Middle.X = FMath::Clamp(Middle.X, -Half.X, Half.X);
			Middle.Y = FMath::Clamp(Middle.Y, -Half.Y, Half.Y);
		}
	}

	Shake = FMath::Max(0.f, Shake - DeltaTime * 1.7f);
	ShakeTime += DeltaTime * 34.f;
	const float Strength = Shake * Shake;

	ShowSky(bAlongGun, Focus);
	if (bAlongGun)
	{
		LookAlongGun(*Tank, View, Strength, DeltaTime);
		return;
	}
	bWasAlongGun = false;

	View.FOV = FitToScreen(DefaultFOV);
	View.Rotation = FRotator(Pitch, 0.f, FMath::Sin(ShakeTime * 1.1f) * Strength * 1.6f);
	View.Location = Middle - FRotator(Pitch, 0.f, 0.f).Vector() * Distance
		+ FVector(FMath::Sin(ShakeTime * 1.7f), FMath::Sin(ShakeTime * 2.3f + 1.f), 0.f) * Strength * 46.f;
}

void AToonCameraManager::LookAlongGun(const AToonTank& Tank, FMinimalViewInfo& View, float Strength, float DeltaTime)
{
	const FToonTankRow& Spec = Tank.GetSpec();
	const FVector Ground = Tank.GetGroundPoint();
	const int32 Zoom = Cast<AToonPlayerController>(PCOwner)->GetZoom();
	if (!bWasAlongGun)
	{
		bWasAlongGun = true;
		GunZoom = float(Zoom);
		GunYaw = Tank.GetGunYaw();
		Lift = 0.f;
	}
	GunZoom = FMath::FInterpTo(GunZoom, float(Zoom), DeltaTime, 7.f);
	const float Out = FMath::SmoothStep(0.f, 1.f, FMath::Min(GunZoom, 1.f)); // 0 in the hatch, 1 behind the tank
	const float Further = FMath::Clamp(GunZoom - 1.f, 0.f, 1.f);

	// The hatch turns with the gun. A camera behind the tank swings round more softly.
	const float Late = FMath::FindDeltaAngleDegrees(GunYaw, Tank.GetGunYaw());
	GunYaw = FRotator::NormalizeAxis(GunYaw + Late * FMath::Lerp(1.f, FMath::Min(1.f, DeltaTime * 13.f), Out));
	const FVector Gun = FRotator(0.f, GunYaw, 0.f).Vector();

	// Just above the hatch. Further back, the turret of a big tank would fill half the picture. The barrel still shows.
	const FVector Eyes = Ground + FVector(0., 0., Spec.TurretPivot.Z + 96.) - Gun * 26.;

	// Behind the tank, higher than trees and walls, and never inside a hill. It looks at the ground in front of the tank.
	const FVector2D Place = FMath::Lerp(BehindNear, BehindFar, double(Further)) + FVector2D(Spec.Radius * 2.5, Spec.Radius);
	FVector Behind = Ground - Gun * Place.X + FVector(0., 0., Place.Y);
	double Needed = 0.;
	if (const AToonArena* Arena = AToonArena::Find(GetWorld()))
	{
		// A tree on the way from the tank to the camera: look over it, as long as that does not take the camera too high up.
		constexpr double TreeTop = 300.;
		constexpr double MostForTrees = 280.;
		const double Hull = Ground.Z + 60.;
		for (const double Share : { 0.4, 0.55, 0.7, 0.85, 1. })
		{
			const FVector Between = FMath::Lerp(Ground, Behind, Share);
			const FIntPoint Cell = Arena->GetGrid().ToCell(Between);
			if (Arena->GetGrid().At(Cell) == EToonCell::Tree && Arena->GetGrid().BlocksTanks(Cell))
			{
				Needed = FMath::Max(Needed, FMath::Min(MostForTrees, Hull + (Arena->GroundHeight(Between) + TreeTop - Hull) / Share - Behind.Z));
			}
		}
		Needed = FMath::Max(Needed, Arena->GroundHeight(Behind) + 270. - Behind.Z);
	}
	Lift = FMath::FInterpTo(Lift, float(Needed), DeltaTime, 5.f);
	Behind.Z += Lift;
	const float DownBehind = float((Ground + Gun * 580. + FVector(0., 0., 60.) - Behind).Rotation().Pitch);

	View.FOV = FitToScreen(TurretFieldOfView);
	View.Location = FMath::Lerp(Eyes, Behind, double(Out)) + FVector(0., 0., FMath::Sin(ShakeTime * 1.7f) * Strength * FMath::Lerp(9.f, 22.f, Out));
	View.Rotation = FRotator(FMath::Lerp(-9.f, DownBehind, Out) + FMath::Sin(ShakeTime * 1.3f) * Strength * 1.5f, GunYaw, FMath::Sin(ShakeTime * 1.1f) * Strength * 1.8f);
}

void AToonCameraManager::ShowSky(bool bShow, const FVector& Around)
{
	if (bShow && !Sky)
	{
		Sky = GetWorld()->SpawnActor<AStaticMeshActor>();
		UStaticMeshComponent* Dome = Sky->GetStaticMeshComponent();
		Dome->SetMobility(EComponentMobility::Movable);
		Dome->SetStaticMesh(UToonData::Get().Mesh(TEXT("SM_Sky")));
		Dome->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Dome->SetCastShadow(false);
	}
	if (Sky)
	{
		Sky->SetActorHiddenInGame(!bShow);
		Sky->SetActorLocation(FVector(Around.X, Around.Y, 0.));
	}
}
