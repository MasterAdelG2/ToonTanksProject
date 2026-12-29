// Lives from launch to quit. Owns the player's profile and explains to the menu why a match ended.

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/GameInstance.h"
#include "ToonGameInstance.generated.h"

class UNetDriver;
class UToonSaveGame;

UCLASS()
class TANKYARD_API UToonGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	virtual void Init() override;
	virtual void Shutdown() override;

	// ---- Profile ----

	bool HasChosenName() const;
	FString GetPlayerName() const;
	void SetPlayerName(const FString& NewName);

	int32 GetTankIndex() const;
	void SetTankIndex(int32 NewIndex);

	/** Options and the rest of the profile. */
	const UToonSaveGame& GetProfile() const;

	/** For changing it. Call SaveProfile afterwards. */
	UToonSaveGame& EditProfile();
	void SaveProfile();

	/** Pushes the volume option to the audio device. */
	void ApplyVolume();

	/** Trims, removes control characters and limits the length. Never returns an empty name. */
	static FString CleanName(const FString& Raw);

	// ---- Messages for the main menu ----

	void SetNotice(const FText& Text) { Notice = Text; }
	FText TakeNotice();

	/** The host has dropped out, and was the only enemy left. */
	static bool IsWonWithoutHost(const UWorld* World);

	/** Title image, logo and a rolling wheel. */
	static TSharedRef<class SWidget> MakeLoadingScreen();

private:
	void HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString);
	void HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString);

	void ShowLoadingScreen(const FString& MapName);

	/** The player switches to another app, or comes back. In between, a phone does not run the game at all. */
	void HandleSwitchedAway();
	void HandleSwitchedBack();

	/** Until the first loading screen was shown. */
	bool bStarting = true;

	UPROPERTY(Transient)
	TObjectPtr<UToonSaveGame> Profile;

	FText Notice;
};
