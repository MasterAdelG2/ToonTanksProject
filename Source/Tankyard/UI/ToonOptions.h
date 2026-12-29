// The options, shared by the main menu and the in-game menu. Changes apply at once and are saved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class UToonGameInstance;

class SToonOptions : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SToonOptions) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UToonGameInstance>, Game)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	/** A name with minus and plus buttons: easier to hit with a thumb than a slider. */
	TSharedRef<SWidget> Stepper(const FText& Name, TFunction<FText()> Value, TFunction<void(int32)> Step);
	TSharedRef<SWidget> Toggle(const FText& Name, TFunction<bool()> Value, TFunction<void()> Flip,
		const FText& Yes = NSLOCTEXT("Toon", "On", "ON"), const FText& No = NSLOCTEXT("Toon", "Off", "OFF"));

	TWeakObjectPtr<UToonGameInstance> Game;
};
