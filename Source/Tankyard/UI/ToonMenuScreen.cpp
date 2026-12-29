#include "UI/ToonMenuScreen.h"

#include "Arena/ToonShowroom.h"
#include "Core/ToonData.h"
#include "Core/ToonGameInstance.h"
#include "Core/ToonSaveGame.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Online/ToonSessionSubsystem.h"
#include "Styling/CoreStyle.h"
#include "Tankyard.h"
#include "UI/ToonOptions.h"
#include "UI/ToonWidgets.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonMenuScreen)

#define LOCTEXT_NAMESPACE "Toon"

namespace
{
	constexpr float ColumnWidth = 800.f;
	constexpr int32 PracticeBots = 5;

	/** The one Android shows for the installed app. It is set for every release in DefaultEngine.ini. */
	FText VersionText()
	{
		FString Version;
		GConfig->GetString(TEXT("/Script/AndroidRuntimeSettings.AndroidRuntimeSettings"), TEXT("VersionDisplayName"), Version, GEngineIni);
		return Version.IsEmpty() ? FText::GetEmpty() : FText::Format(LOCTEXT("Version", "Version {0}"), FText::FromString(Version));
	}

	const FEditableTextBoxStyle& FieldStyle()
	{
		static const FEditableTextBoxStyle Style = []
		{
			FEditableTextBoxStyle Result = FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");
			const FSlateBrush Idle = *ToonStyle::Box(ToonStyle::PanelRaised, 20.f, 5.f);
			const FSlateBrush Active = *ToonStyle::Box(ToonStyle::PanelRaised, 20.f, 5.f, ToonStyle::Highlight);
			Result.SetBackgroundImageNormal(Idle);
			Result.SetBackgroundImageHovered(Idle);
			Result.SetBackgroundImageReadOnly(Idle);
			Result.SetBackgroundImageFocused(Active);
			Result.SetForegroundColor(FSlateColor(ToonStyle::Text));
			Result.SetFocusedForegroundColor(FSlateColor(ToonStyle::Text));
			Result.SetBackgroundColor(FSlateColor(FLinearColor::White));
			return Result;
		}();
		return Style;
	}
}

void UToonMenuScreen::NativeConstruct()
{
	Super::NativeConstruct();

	GetSessions().OnChanged.AddUObject(this, &UToonMenuScreen::HandleSessionsChanged);
	Notice = GetToonGame().TakeNotice();
	UE_CLOG(!Notice.IsEmpty(), LogToon, Display, TEXT("Menu says: %s"), *Notice.ToString());

	if (AToonShowroom* Showroom = AToonShowroom::Find(GetWorld()))
	{
		Showroom->ShowTank(GetToonGame().GetTankIndex(), GetToonGame().GetProfile().ColorIndex, GetToonGame().GetProfile().SkinIndex);
	}
	Show(GetToonGame().HasChosenName() ? EPage::Home : EPage::Name);

#if !UE_BUILD_SHIPPING
	// -ToonPage=lan opens a page directly, for screenshots.
	FString Wanted;
	if (FParse::Value(FCommandLine::Get(), TEXT("ToonPage="), Wanted))
	{
		Show(Wanted == TEXT("name") ? EPage::Name : Wanted == TEXT("lan") ? EPage::Lan : Wanted == TEXT("online") ? EPage::Online : Wanted == TEXT("options") ? EPage::Options : EPage::Home);
	}
#endif
}

void UToonMenuScreen::NativeDestruct()
{
	if (const UGameInstance* Instance = GetGameInstance())
	{
		if (UToonSessionSubsystem* Sessions = Instance->GetSubsystem<UToonSessionSubsystem>())
		{
			Sessions->OnChanged.RemoveAll(this);
			Sessions->SetLanSearch(false);
			Sessions->SetOnlineSearch(false);
		}
	}
	Super::NativeDestruct();
}

void UToonMenuScreen::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	PageBox.Reset();
	List.Reset();
	NameBox.Reset();
	AddressBox.Reset();
}

void UToonMenuScreen::Show(EPage NewPage)
{
	Page = NewPage;
	List.Reset();
	NameBox.Reset();
	AddressBox.Reset();

	GetSessions().SetLanSearch(NewPage == EPage::Lan);
	if (!PageBox)
	{
		return;
	}

	switch (NewPage)
	{
	case EPage::Name:    PageBox->SetContent(BuildName()); break;
	case EPage::Home:    PageBox->SetContent(BuildHome()); break;
	case EPage::Lan:     PageBox->SetContent(BuildBrowser(false)); break;
	case EPage::Online:  PageBox->SetContent(BuildBrowser(true)); break;
	case EPage::Options: PageBox->SetContent(BuildOptions()); break;
	}
	RefreshList();
	FocusGame();
	GetSessions().SetOnlineSearch(NewPage == EPage::Online);
}

void UToonMenuScreen::GoBack()
{
	if (!Joining.IsEmpty())
	{
		CancelJoining();
	}
	else if (!Notice.IsEmpty())
	{
		Notice = FText::GetEmpty();
	}
	else if (Page == EPage::Home || (Page == EPage::Name && !GetToonGame().HasChosenName()))
	{
#if PLATFORM_ANDROID
		UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Background, false);
#endif
	}
	else
	{
		Show(EPage::Home);
	}
}

// ---------------------------------------------------------------------------------------------
// Frame around the pages
// ---------------------------------------------------------------------------------------------

TSharedRef<SWidget> UToonMenuScreen::Build()
{
	const auto Dialog = [this](TAttribute<FText> Text, const FText& Button, const FLinearColor& Color, TFunction<void()> Press) -> TSharedRef<SWidget>
	{
		return SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
			.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.02f, 0.62f))
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			.Visibility_Lambda([Text] { return Text.Get().IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
			[
				ToonUI::Panel(
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 34)
					[
						SNew(SBox).WidthOverride(760.f)
						[
							SNew(STextBlock).Text(Text).Font(ToonStyle::Font(30)).AutoWrapText(true).Justification(ETextJustify::Center)
						]
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(SToonButton).Text(Button).Color(Color).MinWidth(320.f).OnPress_Lambda([Press] { Press(); })
					],
					FMargin(56, 48))
			];
	};

	return SNew(SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot()
		[
			KeepClear(
				SNew(SOverlay)
				// Title
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(70, 44)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBox).WidthOverride(600.f).HeightOverride(312.f)
						[
							SNew(SImage).Image(UToonData::Get().BrandPicture(TEXT("Logo")))
						]
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 2, 0, 0)
					[
						ToonUI::Label(LOCTEXT("Subtitle", "LAST ONE STANDING WINS"), 27, FSlateColor(ToonStyle::Text), 4)
					]
				]
				// So that friends can compare what they have installed
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(70, 0, 0, 36)
				[
					ToonUI::Label(VersionText(), 24, FSlateColor(ToonStyle::Text), 3)
				]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Fill).Padding(0, 44, 70, 44)
				[
					SAssignNew(PageBox, SBox).WidthOverride(ColumnWidth).VAlign(VAlign_Center)
				])
		]
		+ SOverlay::Slot()
		[
			Dialog(TAttribute<FText>::CreateLambda([this] { return Notice; }), LOCTEXT("Ok", "OK"), ToonStyle::Go, [this] { Notice = FText::GetEmpty(); })
		]
		+ SOverlay::Slot()
		[
			Dialog(TAttribute<FText>::CreateLambda([this] { return Joining; }), LOCTEXT("Cancel", "CANCEL"), ToonStyle::Quiet, [this] { CancelJoining(); })
		];
}

TSharedRef<SWidget> UToonMenuScreen::BuildHeader(const FText& Title)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 24, 0)
		[
			SNew(SToonButton).Icon(TEXT("Back")).Color(ToonStyle::Quiet).MinWidth(120.f).Height(96.f).OnPress_Lambda([this] { Show(EPage::Home); })
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			ToonUI::Label(Title, 46, FSlateColor(ToonStyle::Highlight), 4)
		];
}

// ---------------------------------------------------------------------------------------------
// Pages
// ---------------------------------------------------------------------------------------------

TSharedRef<SWidget> UToonMenuScreen::BuildName()
{
	return ToonUI::Panel(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
		[
			ToonUI::Label(LOCTEXT("NameTitle", "Who is driving?"), 44, FSlateColor(ToonStyle::Highlight), 3)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 26)
		[
			ToonUI::Label(LOCTEXT("NameHint", "This is the name other players see."), 24, FSlateColor(ToonStyle::TextSoft))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 30)
		[
			SNew(SBox).HeightOverride(110.f)
			[
				SAssignNew(NameBox, SEditableTextBox)
				.Style(&FieldStyle())
				.Font(ToonStyle::Font(36))
				.Padding(FMargin(30, 20))
				.Text(FText::FromString(GetToonGame().HasChosenName() ? GetToonGame().GetPlayerName() : FString()))
				.HintText(LOCTEXT("NamePlaceholder", "Your name"))
				.SelectAllTextWhenFocused(true)
				.MaximumLength(ToonRules::MaxNameLength)
				.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type Type)
				{
					if (Type == ETextCommit::OnEnter)
					{
						AcceptName();
					}
				})
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SToonButton).Text(LOCTEXT("NameAccept", "LET'S GO")).Color(ToonStyle::Go).FontSize(36).Height(120.f).OnPress_Lambda([this] { AcceptName(); })
			.IsEnabled_Lambda([this] { return NameBox && !NameBox->GetText().ToString().TrimStartAndEnd().IsEmpty(); })
		],
		FMargin(48, 40));
}

TSharedRef<SWidget> UToonMenuScreen::BuildHome()
{
	const auto Entry = [](const FText& Text, const FText& Hint, const TCHAR* IconName, const FLinearColor& Color, TFunction<void()> Press)
	{
		return SNew(SToonButton).Text(Text).Hint(Hint).Icon(IconName).Color(Color).FontSize(40).Height(150.f).OnPress_Lambda([Press] { Press(); });
	};

	const TSharedRef<SVerticalBox> Column = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, 0, 0, 34)
		[
			SNew(SToonButton).Icon(TEXT("Pencil")).Color(ToonStyle::Panel).Height(92.f).FontSize(29)
			.Text_Lambda([this] { return FText::FromString(GetToonGame().GetPlayerName()); })
			.OnPress_Lambda([this] { Show(EPage::Name); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 22)
		[
			Entry(LOCTEXT("PlayLan", "LOCAL WI-FI"), LOCTEXT("PlayLanHint", "Friends on the same Wi-Fi or hotspot"), TEXT("Wifi"), ToonStyle::Go, [this] { Show(EPage::Lan); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 22)
		[
			Entry(LOCTEXT("PlayOnline", "ONLINE"), LOCTEXT("PlayOnlineHint", "Friends anywhere, over the internet"), TEXT("Globe"), ToonStyle::Calm, [this] { Show(EPage::Online); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 22)
		[
			Entry(LOCTEXT("Practice", "PRACTICE"), LOCTEXT("PracticeHint", "Just you against bots"), TEXT("Robot"), FLinearColor(FColor(240, 140, 30)), [this] { GetSessions().StartPractice(PracticeBots); })
		];

	const TSharedRef<SHorizontalBox> Small = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f)
		[
			SNew(SToonButton).Text(LOCTEXT("Options", "OPTIONS")).Icon(TEXT("Gear")).Color(ToonStyle::Quiet).OnPress_Lambda([this] { Show(EPage::Options); })
		];
#if PLATFORM_DESKTOP
	Small->AddSlot().FillWidth(1.f).Padding(22, 0, 0, 0)
	[
		SNew(SToonButton).Text(LOCTEXT("Quit", "QUIT")).Color(ToonStyle::Quiet)
		.OnPress_Lambda([this] { UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false); })
	];
#endif
	Column->AddSlot().AutoHeight()[ Small ];
	return Column;
}

TSharedRef<SWidget> UToonMenuScreen::BuildOptions()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 24)
		[
			BuildHeader(LOCTEXT("OptionsTitle", "OPTIONS"))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			ToonUI::Panel(SNew(SToonOptions).Game(&GetToonGame()), FMargin(40, 34))
		];
}

TSharedRef<SWidget> UToonMenuScreen::BuildBrowser(bool bOnline)
{
	const TSharedRef<SVerticalBox> Column = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 22)
		[
			BuildHeader(bOnline ? LOCTEXT("OnlineTitle", "ONLINE") : LOCTEXT("LanTitle", "LOCAL WI-FI"))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 22)
		[
			SNew(SToonButton).Text(LOCTEXT("HostMatch", "HOST A MATCH")).Icon(TEXT("Flag")).Color(ToonStyle::Go).FontSize(38).Height(130.f)
			.IsEnabled_Lambda([this, bOnline] { return !bOnline || GetSessions().GetOnlineState() == EToonOnlineState::Ready; })
			.OnPress_Lambda([this, bOnline] { bOnline ? GetSessions().HostOnline() : GetSessions().HostLan(); })
		];

	// Matches
	Column->AddSlot().FillHeight(1.f).Padding(0, 0, 0, bOnline ? 0 : 22)
	[
		ToonUI::Panel(
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 0, 0, 14)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					ToonUI::Label(bOnline ? LOCTEXT("OnlineMatches", "Open matches") : LOCTEXT("LanMatches", "Matches near you"), 27, FSlateColor(ToonStyle::TextSoft))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SToonButton).Icon(TEXT("Refresh")).Color(ToonStyle::Quiet).MinWidth(110.f).Height(80.f).Radius(20.f)
					.OnPress_Lambda([this, bOnline] { bOnline ? GetSessions().RefreshOnline() : GetSessions().RefreshLan(); })
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SScrollBox).ScrollBarVisibility(EVisibility::Collapsed)
				+ SScrollBox::Slot()
				[
					SAssignNew(List, SVerticalBox)
				]
			],
			FMargin(26, 22))
	];

	if (!bOnline)
	{
		Column->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 18, 0)
			[
				SNew(SBox).HeightOverride(100.f)
				[
					SAssignNew(AddressBox, SEditableTextBox)
					.Style(&FieldStyle())
					.Font(ToonStyle::Font(27))
					.Padding(FMargin(26, 18))
					.Text(FText::FromString(GetToonGame().GetProfile().LastAddress))
					.HintText(LOCTEXT("AddressHint", "Or type the host's address"))
					.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type Type)
					{
						if (Type == ETextCommit::OnEnter)
						{
							JoinTypedAddress();
						}
					})
				]
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SToonButton).Text(LOCTEXT("Join", "JOIN")).Color(ToonStyle::Calm).MinWidth(200.f).Height(100.f).OnPress_Lambda([this] { JoinTypedAddress(); })
			]
		];
	}
	return SNew(SBox).HeightOverride(960.f)[ Column ];
}

TSharedRef<SWidget> UToonMenuScreen::BuildRow(const FToonGameListing& Listing, bool bOnline)
{
	const FText State = Listing.IsFull() ? LOCTEXT("RowFull", "Full") : Listing.bFighting ? LOCTEXT("RowFighting", "Fighting now") : LOCTEXT("RowLobby", "In the lobby");
	const FText Details = FText::Format(LOCTEXT("RowDetails", "{0}/{1}  \u2022  {2}  \u2022  {3}"),
		Listing.Players, Listing.MaxPlayers, State, FText::FromString(Listing.ArenaName));

	return SNew(SBorder)
		.BorderImage(ToonStyle::Box(ToonStyle::PanelRaised, 22.f))
		.Padding(FMargin(26, 14, 14, 14))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					ToonUI::Label(FText::FromString(Listing.HostName), 31)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					ToonUI::Label(Details, 21, FSlateColor(ToonStyle::TextSoft))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SToonButton).Text(LOCTEXT("Join", "JOIN")).Color(ToonStyle::Calm).MinWidth(170.f).Height(92.f)
				.IsEnabled(!Listing.IsFull())
				.OnPress_Lambda([this, Listing, bOnline]
				{
					if (bOnline ? GetSessions().JoinOnline(Listing.Id) : GetSessions().JoinAddress(Listing.Address))
					{
						SetJoining(FText::Format(LOCTEXT("JoiningHost", "Joining {0}..."), FText::FromString(Listing.HostName)));
					}
				})
			]
		];
}

// ---------------------------------------------------------------------------------------------
// Behaviour
// ---------------------------------------------------------------------------------------------

void UToonMenuScreen::HandleSessionsChanged()
{
	// An online join that failed reports back through the list.
	if (!Joining.IsEmpty() && Page == EPage::Online && !GetSessions().IsBusy() && GetSessions().GetMatchKind() == EToonMatchKind::None)
	{
		Joining = FText::GetEmpty();
		Notice = GetSessions().GetOnlineStatusText();
	}
	RefreshList();
}

void UToonMenuScreen::RefreshList()
{
	if (!List)
	{
		return;
	}
	const bool bOnline = Page == EPage::Online;
	const TArray<FToonGameListing>& Listings = bOnline ? GetSessions().GetOnlineListings() : GetSessions().GetLanListings();

	List->ClearChildren();
	for (const FToonGameListing& Listing : Listings)
	{
		List->AddSlot().AutoHeight().Padding(0, 0, 0, 12)[ BuildRow(Listing, bOnline) ];
	}

	if (Listings.IsEmpty())
	{
		FText Text = LOCTEXT("LanEmpty", "Nobody is hosting yet. Host a match, or ask a friend on the same Wi-Fi to host one. A phone's hotspot works too.");
		if (bOnline)
		{
			const bool bQuiet = GetSessions().GetOnlineState() == EToonOnlineState::Ready && !GetSessions().IsBusy();
			Text = bQuiet ? LOCTEXT("OnlineEmpty", "No open matches right now. Host one and your friends will see it here.") : GetSessions().GetOnlineStatusText();
		}
		List->AddSlot().AutoHeight().Padding(8, 18)
		[
			SNew(STextBlock).Text(Text).Font(ToonStyle::Font(25)).ColorAndOpacity(FSlateColor(ToonStyle::TextSoft)).AutoWrapText(true)
		];
	}
}

void UToonMenuScreen::AcceptName()
{
	if (NameBox && !NameBox->GetText().ToString().TrimStartAndEnd().IsEmpty())
	{
		GetToonGame().SetPlayerName(NameBox->GetText().ToString());
		Show(EPage::Home);
	}
}

void UToonMenuScreen::JoinTypedAddress()
{
	if (!AddressBox)
	{
		return;
	}
	const FString Address = AddressBox->GetText().ToString().TrimStartAndEnd();
	if (!GetSessions().JoinAddress(Address))
	{
		Notice = LOCTEXT("BadAddress", "That is not an address. It looks like 192.168.1.20 and is shown in the host's lobby.");
		return;
	}
	GetToonGame().EditProfile().LastAddress = Address;
	GetToonGame().SaveProfile();
	SetJoining(FText::Format(LOCTEXT("JoiningHost", "Joining {0}..."), FText::FromString(Address)));
}

void UToonMenuScreen::SetJoining(const FText& Text)
{
	Joining = Text;
}

void UToonMenuScreen::CancelJoining()
{
	Joining = FText::GetEmpty();
	if (GEngine && GetWorld())
	{
		GEngine->CancelPending(GetWorld());
	}
	GetSessions().HandleReturnedToMenu();
	GetSessions().SetLanSearch(Page == EPage::Lan);
}

#undef LOCTEXT_NAMESPACE
