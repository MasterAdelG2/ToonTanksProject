// The top-down camera. Follows whoever the player is watching, looks ahead along the gun, and shows
// the showroom while the menu or the lobby is open. For a try-out it can also look along the gun: out of
// the turret, or from behind the tank. Every view has three zoom steps.

#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "ToonCameraManager.generated.h"

UCLASS()
class TOONTANKS_API AToonCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

public:
	AToonCameraManager();

	/** The point on the ground in the middle of the picture. */
	FVector GetFocus() const { return Focus; }

	/** 0 to 1. Adds up, then dies away. Respects the player's camera shake option. */
	void AddShake(float Amount);

	/** Camera angle, straight down is -90. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera")
	float Pitch = -66.f;

	/** Distance from the ground during a fight. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera")
	float FightDistance = 3400.f;

	/** Share of that distance for the close and the far zoom step. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera")
	float CloseZoom = 0.7f;

	UPROPERTY(EditDefaultsOnly, Category = "Camera")
	float FarZoom = 1.4f;

	/** Behind the tank: this far back and this high, for the near and the far step. Big tanks get a little more of both. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera")
	FVector2D BehindNear = FVector2D(380., 230.);

	UPROPERTY(EditDefaultsOnly, Category = "Camera")
	FVector2D BehindFar = FVector2D(800., 500.);

	/** Width of the picture when looking out of the turret, in degrees. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera")
	float TurretFieldOfView = 82.f;

	/** How far the picture shifts towards where the gun points. A lot of it makes steering hard, because the ground moves with every turn of the gun. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera")
	float LookAhead = 150.f;

	/** How quickly it follows the gun. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera")
	float LookAheadSpeed = 1.5f;

protected:
	virtual void UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime) override;

private:
	/** Along the gun: where somebody in the hatch would have their eyes, or from behind the tank. */
	void LookAlongGun(const class AToonTank& Tank, FMinimalViewInfo& View, float Strength, float DeltaTime);

	/** A blue sky that is only there when somebody can look up. */
	void ShowSky(bool bShow, const FVector& Around);

	UPROPERTY(Transient)
	TObjectPtr<class AStaticMeshActor> Sky;

	/** Screens narrower than 16:9 (tablets, open foldables) see more above and below instead of less at the sides. */
	float FitToScreen(float FieldOfView) const;

	FVector Focus = FVector::ZeroVector;
	FVector Ahead = FVector::ZeroVector;
	float Distance = 3400.f;

	/** The zoom step of the view along the gun, on its way from one to the next. */
	float GunZoom = 0.f;

	/** The view from behind follows the gun a little late and rises over hills. */
	float GunYaw = 0.f;
	float Lift = 0.f;
	bool bWasAlongGun = false;

	float Shake = 0.f;
	float ShakeTime = 0.f;
	TWeakObjectPtr<AActor> LastWatched;
};
