// The zoom button: three steps from above, and from the turret to a camera behind the tank.

#include "Core/ToonSaveGame.h"
#include "Game/ToonCameraManager.h"
#include "Tests/ToonTestMatch.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FToonZoom, "ToonTanks.Camera.ZoomChangesTheView", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FToonZoom::RunTest(const FString&)
{
	FToonTestMatch Match(2);
	Match.Give({ TEXT("Goliath"), TEXT("Ranger") });
	if (!TestTrue(TEXT("fight"), Match.Fight()))
	{
		return false;
	}
	Match.Freeze();
	AToonTank* Mine = Match.Tanks()[0];
	AToonPlayerController* Player = Match.SpawnPlayer();
	Player->Possess(Mine);
	AToonCameraManager* Camera = Cast<AToonCameraManager>(Player->PlayerCameraManager);
	if (!TestNotNull(TEXT("camera"), Camera))
	{
		return false;
	}
	Camera->bUseClientSideCameraUpdates = false; // nobody is at the screen, but it has to move all the same
	FToonTestMatch::Place(Mine, FVector(0., 0., 0.), 90.f);
	const auto Settle = [&]
	{
		for (int32 Step = 0; Step < 60; ++Step)
		{
			Match.Run(0.05f);
			Camera->UpdateCamera(0.05f);
		}
		return Camera->GetCameraLocation() - Mine->GetGroundPoint();
	};

	// From above
	TestEqual(TEXT("starts with the normal zoom"), Player->GetZoom(), 1);
	const double Normal = Settle().Z;
	Player->CycleZoom();
	const double Far = Settle().Z;
	Player->CycleZoom();
	const double Close = Settle().Z;
	TestTrue(FString::Printf(TEXT("close %.0f, normal %.0f, far %.0f"), Close, Normal, Far), Close < Normal * 0.8 && Far > Normal * 1.25 && Close > 1500.);

	// Along the gun, which points to the right
	Player->ToggleFirstPerson();
	TestFalse(TEXT("out of the turret first"), Player->IsThirdPerson());
	const FVector Hatch = Settle();
	TestTrue(TEXT("in the hatch"), Hatch.Size2D() < 60. && Hatch.Z < 220.);
	Player->CycleZoom();
	TestTrue(TEXT("then from behind"), Player->IsThirdPerson() && Player->IsFirstPerson());
	const FVector Behind = Settle();
	TestTrue(FString::Printf(TEXT("behind the tank and above it: %s"), *Behind.ToCompactString()), Behind.Y < -400. && FMath::Abs(Behind.X) < 20. && Behind.Z > 260.);
	TestEqual(TEXT("and looks along the gun"), float(Camera->GetCameraRotation().Yaw), 90.f, 1.f);
	TestTrue(TEXT("down at the ground in front of it"), Camera->GetCameraRotation().Pitch < -8. && Camera->GetCameraRotation().Pitch > -35.);
	Player->CycleZoom();
	const FVector Further = Settle();
	TestTrue(TEXT("and from further behind"), Further.Y < Behind.Y - 250. && Further.Z > Behind.Z + 120.);

	// Wherever the tank stands and looks, the camera is not inside a hill
	double Lowest = MAX_dbl;
	for (const FIntPoint& Spot : { FIntPoint(6, 8), FIntPoint(20, 14), FIntPoint(30, 20), FIntPoint(40, 10), FIntPoint(26, 5) })
	{
		for (const float Yaw : { 0.f, 120.f, -120.f })
		{
			FToonTestMatch::Place(Mine, Match.Arena->GetGrid().ToWorld(Spot), Yaw);
			Settle();
			const FVector Eye = Camera->GetCameraLocation();
			Lowest = FMath::Min(Lowest, Eye.Z - Match.Arena->GroundHeight(Eye));
		}
	}
	TestTrue(FString::Printf(TEXT("%.0f cm above the ground at least"), Lowest), Lowest > 230.);

	// Both views keep their own step
	Player->ToggleFirstPerson();
	TestEqual(TEXT("from above it is still close"), Player->GetZoom(), 0);
	Player->ToggleFirstPerson();
	TestEqual(TEXT("and along the gun still far"), Player->GetZoom(), 2);
	Player->CycleZoom();
	TestFalse(TEXT("one more and it is the turret again"), Player->IsThirdPerson());
	return true;
}

#endif
