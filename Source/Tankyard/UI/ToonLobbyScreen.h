// Choose a tank and its looks, see the arena and who is here, pick a team, start the round.

#pragma once

#include "Core/ToonTypes.h"
#include "CoreMinimal.h"
#include "UI/ToonScreen.h"
#include "ToonLobbyScreen.generated.h"

class AToonGameMode;
class AToonGameState;
class AToonPlayerController;
class AToonPlayerState;
class SVerticalBox;

UCLASS()
class TANKYARD_API UToonLobbyScreen : public UToonScreen
{
	GENERATED_BODY()

public:
	/** Any number works: it wraps around. */
	void PickTank(int32 Index);
	void PickLook(int32 ColorIndex, int32 SkinIndex);

	/** Switches between choosing a tank and painting it. */
	void ShowPaint(bool bShow) { bPainting = bShow; }

	/** The host's page with the mode and everything that belongs to it. */
	void ShowSettings(bool bShow) { bSettings = bShow; }
	bool IsShowingSettings() const { return bSettings; }

protected:
	virtual TSharedRef<SWidget> Build() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

private:
	TSharedRef<SWidget> BuildTankSide();
	TSharedRef<SWidget> BuildPaint();
	TSharedRef<SWidget> BuildTraits();
	TSharedRef<SWidget> BuildStats();
	TSharedRef<SWidget> BuildTankButtons();
	TSharedRef<SWidget> BuildStat(const FText& Name, const TCHAR* IconName, TFunction<float(const FToonTankRow&)> ValueOf, TFunction<float(const FToonTankRow&)> NumberOf);

	/** What the tank can do: one card for the passive ability, one for the active one. */
	TSharedRef<SWidget> BuildAbility(bool bActive);

	TSharedRef<SWidget> BuildMatchSide();
	TSharedRef<SWidget> BuildArenaPicker();
	TSharedRef<SWidget> BuildRules();
	TSharedRef<SWidget> BuildSettings();

	/** Name of the mode, and in one line what the host has chosen for it. */
	FText GetModeName() const;
	FText GetModeDetails() const;
	TSharedRef<SWidget> BuildTeamSwitch();
	TSharedRef<SWidget> BuildPlayerRow(const AToonPlayerState& Someone) const;

	void HandleStateChanged();

	AToonPlayerController* Player() const;
	AToonPlayerState* Me() const;
	AToonGameState* State() const;

	/** Only valid on the host. */
	AToonGameMode* Rules() const;

	const FToonTankRow& Tank() const;
	int32 MyColor() const;
	int32 MySkin() const;
	bool IsColorTaken(int32 ColorIndex) const;
	EToonTeam OtherTeam() const;

	/** Everyone in two columns: the two teams, or simply the first five and the rest. */
	TSharedPtr<SVerticalBox> Columns[2];

	/** The tank on the turntable. Changes at once; the host hears about it a moment later. */
	int32 TankIndex = 0;
	bool bPainting = false;
	bool bSettings = false;
};
