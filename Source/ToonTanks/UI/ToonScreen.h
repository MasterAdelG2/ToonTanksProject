// Base class for the full-screen widgets. UMG looks after when they are on screen, Slate describes what is on them.

#pragma once

#include "Blueprint/UserWidget.h"
#include "CoreMinimal.h"
#include "ToonScreen.generated.h"

class UToonGameInstance;
class UToonSessionSubsystem;

UCLASS(Abstract)
class TOONTANKS_API UToonScreen : public UUserWidget
{
	GENERATED_BODY()

public:
	template <typename ScreenType>
	static ScreenType* Open(APlayerController* Owner, int32 ZOrder = 0)
	{
		ScreenType* Screen = CreateWidget<ScreenType>(Owner, ScreenType::StaticClass());
		if (Screen)
		{
			Screen->AddToViewport(ZOrder);
			FocusGame();
		}
		return Screen;
	}

	/** Sends the keyboard and the back button to the game again, for example after typing in a text box. */
	static void FocusGame();

protected:
	/** Describe the screen here. Called once, before it is shown. */
	virtual TSharedRef<SWidget> Build();

	virtual TSharedRef<SWidget> RebuildWidget() override { return Build(); }

	/** Keeps content clear of notches and rounded corners. */
	static TSharedRef<SWidget> KeepClear(const TSharedRef<SWidget>& Content);

	UToonGameInstance& GetToonGame() const;
	UToonSessionSubsystem& GetSessions() const;
};
