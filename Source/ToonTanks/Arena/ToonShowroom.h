// The turntable behind the menu and the lobby. Shows the tank the player is choosing, and follows their finger.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ToonShowroom.generated.h"

class UMaterialInstanceDynamic;
class UStaticMeshComponent;

UCLASS()
class TOONTANKS_API AToonShowroom : public AActor
{
	GENERATED_BODY()

public:
	AToonShowroom();

	static AToonShowroom* Find(const UWorld* World);

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaTime) override;

	void ShowTank(int32 TankIndex, int32 ColorIndex, int32 SkinIndex);

	/** Turns the tank by this many degrees. It keeps some of the swing, and rests a while before it turns by itself again. */
	void Spin(float Degrees);

	/** Where the turntable points now, in degrees. */
	float GetTurn() const;

	/** Where the camera stands while the showroom is on screen, behind the main menu or behind the lobby. */
	void GetView(bool bLobby, FVector& OutLocation, FRotator& OutRotation, float& OutFieldOfView) const;

	UPROPERTY(EditAnywhere, Category = "Showroom")
	float TurnSpeed = 26.f;

private:
	UPROPERTY(VisibleAnywhere, Category = "Showroom")
	TObjectPtr<UStaticMeshComponent> Floor;

	UPROPERTY(VisibleAnywhere, Category = "Showroom")
	TObjectPtr<UStaticMeshComponent> Podium;

	/** Turns slowly and carries the tank. */
	UPROPERTY(VisibleAnywhere, Category = "Showroom")
	TObjectPtr<USceneComponent> Turntable;

	UPROPERTY(VisibleAnywhere, Category = "Showroom")
	TObjectPtr<UStaticMeshComponent> Hull;

	UPROPERTY(VisibleAnywhere, Category = "Showroom")
	TObjectPtr<UStaticMeshComponent> Turret;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Paint;

	int32 ShownTank = INDEX_NONE;
	int32 ShownColor = INDEX_NONE;
	int32 ShownSkin = INDEX_NONE;

	/** Degrees per second left over from the last swing. */
	float Swing = 0.f;

	/** Degrees the finger moved since the last frame. */
	float Dragged = 0.f;

	/** Seconds until the tank turns by itself again. */
	float RestFor = 0.f;
	bool bHeld = false;

	/** 1 right after switching tank, easing to 0: drives the little hop. */
	float Hop = 0.f;
};
