#include "UI/ToonPauseScreen.h"

#include "Core/ToonGameInstance.h"
#include "Game/ToonPlayerController.h"
#include "Styling/CoreStyle.h"
#include "UI/ToonOptions.h"
#include "UI/ToonWidgets.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonPauseScreen)

#define LOCTEXT_NAMESPACE "Toon"

TSharedRef<SWidget> UToonPauseScreen::Build()
{
	const TWeakObjectPtr<AToonPlayerController> Player = Cast<AToonPlayerController>(GetOwningPlayer());
	const bool bHost = Player.IsValid() && Player->IsMatchHost();

	return SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
		.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.02f, 0.55f))
		.HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(900.f)
			[
				ToonUI::Panel(
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 28)
					[
						SNew(SToonOptions).Game(&GetToonGame())
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 11, 0)
						[
							// The match ends for everybody when the host leaves, so say so.
							SNew(SToonButton).Text(bHost ? LOCTEXT("EndMatch", "END MATCH") : LOCTEXT("Leave", "LEAVE")).Color(ToonStyle::Danger).Height(120.f)
							.OnPress_Lambda([Player] { if (Player.IsValid()) { Player->LeaveMatch(); } })
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(11, 0, 0, 0)
						[
							SNew(SToonButton).Text(LOCTEXT("Resume", "KEEP PLAYING")).Color(ToonStyle::Go).Height(120.f)
							.OnPress_Lambda([Player] { if (Player.IsValid()) { Player->TogglePause(); } })
						]
					],
					FMargin(48, 40))
			]
		];
}

TSharedRef<SWidget> UToonHostAwayScreen::Build()
{
	const TWeakObjectPtr<AToonPlayerController> Player = Cast<AToonPlayerController>(GetOwningPlayer());

	return SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
		.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.02f, 0.55f))
		.HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			ToonUI::Panel(
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					ToonUI::Label(LOCTEXT("HostAway", "THE HOST IS AWAY"), 44, FSlateColor(ToonStyle::Highlight), 4)
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 18, 0, 34)
				[
					ToonUI::Label(TAttribute<FText>::CreateLambda([Player]
					{
						return FText::Format(LOCTEXT("HostAwayWait", "The match goes on when the host is back. Waiting {0} more seconds."), Player.IsValid() ? Player->GetAwaySecondsLeft() : 0);
					}), 26)
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(SToonButton).Text(LOCTEXT("Leave", "LEAVE")).Color(ToonStyle::Danger).MinWidth(320.f)
					.OnPress_Lambda([Player] { if (Player.IsValid()) { Player->LeaveMatch(); } })
				],
				FMargin(56, 44))
		];
}

#undef LOCTEXT_NAMESPACE
