// A person in the match. Collects touch, keyboard and gamepad input for their tank, talks to the host
// from the lobby, and puts the right screen up for every phase.

#pragma once

#include "CoreMinimal.h"
#include "Core/ToonTypes.h"
#include "GameFramework/PlayerController.h"
#include "ToonPlayerController.generated.h"

class AToonPlayerState;
class AToonTank;
class UInputAction;
class UInputMappingContext;
class UToonScreen;
struct FInputActionValue;

UCLASS()
class TANKYARD_API AToonPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AToonPlayerController();

	/** True on the phone that hosts the match. */
	bool IsMatchHost() const { return HasAuthority() && IsLocalController(); }

	// ---- Touch controls ----

	void SetTouchDrive(const FVector2D& Direction) { TouchDrive = Direction; }
	void SetTouchGun(float Turn) { TouchGun = Turn; }
	void SetTouchTrigger(bool bHeld) { bTouchTrigger = bHeld; }

	/** The aim stick. X is up the screen, Y is across it, length 0 to 1. Pushed far enough, it also wants to fire. */
	void SetTouchAim(const FVector2D& Direction, bool bFire);

	/** A quick tap on the aim stick: one shot at the closest enemy, or straight on when there is none. */
	void QuickShot();

	/** A quick flick to the edge of the aim stick, too short for the gun to get there: one shot in that direction. */
	void QuickShot(const FVector2D& Direction);

	/** The turn bar of the view along the gun: how fast to turn, -1 is left and 1 is right, and whether to fire. The one never causes the other. */
	void SetTouchBar(float Turn, bool bFire);

	/** One shot straight on, without turning. Not after a push that has fired already. */
	void QuickShotAhead(bool bAfterPush);

	/** The bar is chosen in the options, and this is the view it is made for. */
	bool UsesTurnBar() const;

	/** The enemy the aim help has locked. */
	const AToonTank* GetAimTarget() const { return AimTarget.Get(); }

	/** The aim stick is chosen in the options, not the gun buttons. */
	bool UsesAimStick() const;

	/** The ability button. Artillery opens the map first, or closes it again. */
	void PressAbility();

	/** The map for artillery is open. */
	bool IsTargeting() const { return bTargeting; }

	/** Uses the ability right away. The target is the place that was tapped on the map for artillery. */
	void UseAbilityAt(const FVector& Target);

	/** The map in the corner. It stays open while driving and shooting, until the button is pressed again. */
	void ToggleMap() { bMapOpen = !bMapOpen; }
	bool IsMapOpen() const { return bMapOpen; }

	/** Looks along the gun instead of down from above. Only a try-out for now. */
	void ToggleFirstPerson() { bFirstPerson = !bFirstPerson; }

	/** The picture turns with the gun. False while watching a wreck or the menu, which are always seen from above. */
	bool IsFirstPerson() const;

	/** One step further with the zoom. The view from above and the one along the gun each remember their own. */
	void CycleZoom();

	/** From above: 0 close, 1 normal, 2 far. Along the gun: 0 out of the turret, 1 behind the tank, 2 further behind it. */
	int32 GetZoom() const;

	/** Along the gun, but from behind the tank, so the player sees it. */
	bool IsThirdPerson() const { return IsFirstPerson() && GetZoom() > 0; }

	const FVector2D& GetTouchDrive() const { return TouchDrive; }
	float GetTouchGun() const { return TouchGun; }
	bool GetTouchTrigger() const { return bTouchTrigger; }
	const FVector2D& GetTouchAim() const { return TouchAim; }
	bool GetTouchAimFire() const { return bTouchAimFire; }
	float GetTouchBar() const { return TouchBar; }
	bool GetTouchBarFire() const { return bTouchBarFire; }


	// ---- Lobby ----

	void ChooseTank(int32 TankIndex);

	/** Colour and camouflage. The host has the last word when somebody else has the colour. */
	void ChooseLook(int32 ColorIndex, int32 SkinIndex);
	void SetReady(bool bReady);
	void SwitchTeam();

	// ---- Watching ----

	/** The player's own tank, or the one they are watching after being knocked out. */
	AToonTank* GetWatchedTank() const;
	AToonTank* GetOwnTank() const;
	bool IsWatching() const;
	void WatchNext(int32 Step);

	// ---- Menus ----

	void TogglePause();
	void LeaveMatch();

	// ---- Other apps ----

	/**
	 * This player switches to another app. A phone does not run the game meanwhile, not even its network. So this tells the others,
	 * who then wait much longer than for a connection that just went silent.
	 */
	void SwitchAway();
	void SwitchBack();

	/** For the guests: the host is in another app, and the match stands still. */
	bool IsHostAway() const { return bHostAway; }

	/** Until the match is given up. */
	int32 GetAwaySecondsLeft() const;

	/** The lobby or the HUD, whichever is up. */
	UToonScreen* GetScreen() const { return Screen; }

	// ---- Engine ----

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void PlayerTick(float DeltaTime) override;
	virtual void OnRep_PlayerState() override;

	/** The engine asks this for how long the connection may be silent. False means Driver->InitialConnectTimeout. */
	virtual bool UseShortConnectTimeout() const override;

protected:
	virtual void SetupInputComponent() override;

private:
	void HandleStateChanged();
	void ShowScreenFor(EToonPhase Phase);
	void SendProfile();
	void UpdateWatched();

	void HandleDrive(const FInputActionValue& Value);
	void HandleGun(const FInputActionValue& Value);
	void HandleTrigger(const FInputActionValue& Value);
	void HandleAim(const FInputActionValue& Value);

	/** Turns everything the fingers, keys and sticks say about the gun into the controls of the tank. */
	void AimGun(AToonTank& Tank, float DeltaTime);
	void StartQuickShot(const AToonTank& Tank, const TOptional<float>& Yaw, AToonTank* Target);
	bool WantsAimHelp() const;

	UFUNCTION(Server, Reliable)
	void ServerSetProfile(const FString& Name, uint8 TankIndex, uint8 ColorIndex, uint8 SkinIndex);

	UFUNCTION(Server, Reliable)
	void ServerChooseTank(uint8 TankIndex);

	UFUNCTION(Server, Reliable)
	void ServerChooseLook(uint8 ColorIndex, uint8 SkinIndex);

	UFUNCTION(Server, Reliable)
	void ServerSetReady(bool bReady);

	UFUNCTION(Server, Reliable)
	void ServerSwitchTeam();

	// The way out is short, and nothing can be sent again. So these are sent several times instead of reliably.
	UFUNCTION(Server, Unreliable)
	void ServerSwitchedAway();

	UFUNCTION(Server, Reliable)
	void ServerSwitchedBack();

	UFUNCTION(Client, Unreliable)
	void ClientHostSwitchedAway();

	UFUNCTION(Client, Reliable)
	void ClientHostSwitchedBack();

	/** Waits for whoever is at the other end of this connection. */
	void BePatient(double Seconds);
	void ReleaseControls();

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> Mapping;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> DriveAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> GunAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> TriggerAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> AimAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ZoomAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> AbilityAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> MapAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ViewAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> BackAction;

	UPROPERTY(Transient)
	TObjectPtr<UToonScreen> Screen;

	UPROPERTY(Transient)
	TObjectPtr<UToonScreen> PauseScreen;

	UPROPERTY(Transient)
	TObjectPtr<UToonScreen> HostAwayScreen;

	double PatientUntil = 0.;
	bool bHostAway = false;

	FVector2D TouchDrive = FVector2D::ZeroVector;
	FVector2D KeyDrive = FVector2D::ZeroVector;
	float TouchGun = 0.f;
	float KeyGun = 0.f;
	bool bTouchTrigger = false;
	bool bKeyTrigger = false;
	FVector2D TouchAim = FVector2D::ZeroVector;
	FVector2D PadAim = FVector2D::ZeroVector;
	bool bTouchAimFire = false;
	TWeakObjectPtr<AToonTank> AimTarget;

	/** A quick shot turns the gun by itself: to this enemy, or to this direction, or not at all. */
	float QuickFor = 0.f; // seconds it has left
	TOptional<float> QuickYaw;
	TWeakObjectPtr<AToonTank> QuickTarget;

	float TouchBar = 0.f;
	bool bTouchBarFire = false;

	/** The aim stick without the trembling of the thumb. */
	FVector2D SteadyAim = FVector2D::ZeroVector;

	/** Seconds the barrel has been close to where it should point. */
	float OnTargetFor = 0.f;

	/** The tank's shot counter when the quick shot, or the push to the edge, began. */
	uint8 ShotsBefore = 0;
	bool bTargeting = false;
	bool bMapOpen = false;
	bool bFirstPerson = false;

	TWeakObjectPtr<AToonTank> Watched;
	float OwnTankDeadFor = 0.f;
	bool bProfileSent = false;
	bool bBoundToState = false;
	TOptional<EToonPhase> ShownPhase;
};
