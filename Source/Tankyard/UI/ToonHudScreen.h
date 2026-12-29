// Everything on screen from the countdown to the results.

#pragma once

#include "CoreMinimal.h"
#include "Core/ToonTypes.h"
#include "UI/ToonScreen.h"
#include "ToonHudScreen.generated.h"

class AToonGameState;
class AToonPlayerController;
class AToonTank;
class SToonTouchControls;
class SVerticalBox;
struct FToonKill;

UCLASS()
class TANKYARD_API UToonHudScreen : public UToonScreen
{
	GENERATED_BODY()

public:
	/** Lets go of everything the fingers hold. */
	void ReleaseControls();

protected:
	virtual TSharedRef<SWidget> Build() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

private:
	TSharedRef<SWidget> BuildVitals();

	/** Fuel or ammo: an icon, a bar that blinks when it runs low, and what to do about it. */
	TSharedRef<SWidget> BuildSupply(EToonPickupType Type, const FText& Warning);
	TSharedRef<SWidget> BuildTopCenter();
	TSharedRef<SWidget> BuildCenterMessage();
	TSharedRef<SWidget> BuildWatchBar();
	TSharedRef<SWidget> BuildResults();
	TSharedRef<SWidget> BuildBoost(EToonPickupType Type);

	/** A small sign that is only there while something is true. */
	TSharedRef<SWidget> BuildSign(const TCHAR* IconName, const TAttribute<FText>& Text, const FLinearColor& Color, TFunction<bool(const AToonTank&)> IsTrue);

	/** Tanks left: one number, or one for each team. */
	TSharedRef<SWidget> BuildTanksLeft();

	/** Free for all: the clock and the own points. */
	TSharedRef<SWidget> BuildScore();

	/** Arms race: the tank the player is in, and how many are done. */
	TSharedRef<SWidget> BuildArmsRace();

	/** Free for all and arms race: the own place and who leads. */
	FText GetScoreLine() const;

	void HandleStateChanged();
	void HandleKill(const FToonKill& Kill);
	void FillResults();

	AToonPlayerController* Player() const;
	AToonGameState* State() const;

	/** The player's own tank while it can still act. */
	const AToonTank* MyTank() const;

	void UpdateMessagePlace(const AToonTank* Tank);

	/** Shown a moment after the last explosion, so the winning shot can be enjoyed. */
	bool ShowResults() const;

	TSharedPtr<SToonTouchControls> Controls;
	TSharedPtr<SVerticalBox> Feed;
	TSharedPtr<SVerticalBox> Ranking;

	TArray<float> FeedAges;
	float ResultsAge = 0.f;
	float FightAge = 0.f;
	bool bResultsFilled = false;
	bool bWasAlive = false;
	float KnockedOutAge = 100.f;

	/** Arms race: since when the player has been in this tank, to say its name. */
	float NewTankAge = 100.f;
	int32 LastTank = INDEX_NONE;

	/** The player's tank is in the upper half of the picture, so big messages go below it. */
	bool bTankIsHigh = false;
};
