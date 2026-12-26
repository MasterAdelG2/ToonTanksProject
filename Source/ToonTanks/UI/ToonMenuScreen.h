// The main menu. Name first, then: LAN, online, practice, options.

#pragma once

#include "CoreMinimal.h"
#include "Core/ToonTypes.h"
#include "UI/ToonScreen.h"
#include "ToonMenuScreen.generated.h"

class SBox;
class SEditableTextBox;
class SVerticalBox;

UCLASS()
class TOONTANKS_API UToonMenuScreen : public UToonScreen
{
	GENERATED_BODY()

public:
	/** The phone's back button. */
	void GoBack();

protected:
	virtual TSharedRef<SWidget> Build() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

private:
	enum class EPage : uint8 { Name, Home, Lan, Online, Options };

	void Show(EPage NewPage);

	TSharedRef<SWidget> BuildName();
	TSharedRef<SWidget> BuildHome();
	TSharedRef<SWidget> BuildBrowser(bool bOnline);
	TSharedRef<SWidget> BuildOptions();
	TSharedRef<SWidget> BuildHeader(const FText& Title);
	TSharedRef<SWidget> BuildRow(const FToonGameListing& Listing, bool bOnline);

	void HandleSessionsChanged();
	void RefreshList();
	void AcceptName();
	void JoinTypedAddress();
	void SetJoining(const FText& Text);
	void CancelJoining();

	EPage Page = EPage::Home;

	TSharedPtr<SBox> PageBox;
	TSharedPtr<SVerticalBox> List;
	TSharedPtr<SEditableTextBox> NameBox;
	TSharedPtr<SEditableTextBox> AddressBox;

	/** Why the last match ended, or what went wrong. Stays until the player taps it away. */
	FText Notice;

	/** Not empty while a connection is being made. */
	FText Joining;
};
