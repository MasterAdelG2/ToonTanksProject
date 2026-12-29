#include "UI/ToonScreen.h"

#include "Core/ToonGameInstance.h"
#include "Framework/Application/SlateApplication.h"
#include "Online/ToonSessionSubsystem.h"
#include "Widgets/Layout/SSafeZone.h"
#include "Widgets/SNullWidget.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonScreen)

TSharedRef<SWidget> UToonScreen::Build()
{
	return SNullWidget::NullWidget;
}

void UToonScreen::FocusGame()
{
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}
}

TSharedRef<SWidget> UToonScreen::KeepClear(const TSharedRef<SWidget>& Content)
{
	// Unlike other boxes, a safe zone catches touches by default, also for everything that lies below it.
	return SNew(SSafeZone).IsTitleSafe(true).Visibility(EVisibility::SelfHitTestInvisible)
	[
		Content
	];
}

UToonGameInstance& UToonScreen::GetToonGame() const
{
	return *CastChecked<UToonGameInstance>(GetGameInstance());
}

UToonSessionSubsystem& UToonScreen::GetSessions() const
{
	return *GetGameInstance()->GetSubsystem<UToonSessionSubsystem>();
}
