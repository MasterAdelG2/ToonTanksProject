#include "UI/ToonLobbyScreen.h"

#include "Arena/ToonShowroom.h"
#include "Core/ToonData.h"
#include "Core/ToonGameInstance.h"
#include "Engine/World.h"
#include "Game/ToonGameMode.h"
#include "Game/ToonGameState.h"
#include "Game/ToonPlayerController.h"
#include "Game/ToonPlayerState.h"
#include "Online/ToonSessionSubsystem.h"
#include "UI/ToonWidgets.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonLobbyScreen)

#define LOCTEXT_NAMESPACE "Toon"

namespace
{
	constexpr int32 TeamSize = ToonRules::MaxPlayers / 2;

	/** How far the tank turns when a finger moves by one unit. */
	constexpr float DragDegrees = 0.34f;

	/** Against the clock, in seconds: what the host can choose from. */
	constexpr int32 MatchChoices[] = { 180, 240, 300 };
	constexpr int32 RespawnChoices[] = { 1, 3, 5, 10 };

	FText ModeName(EToonMode Mode)
	{
		switch (Mode)
		{
		case EToonMode::Teams:          return LOCTEXT("ModeTeams", "TEAM BATTLE ROYALE");
		case EToonMode::FreeForAll:     return LOCTEXT("ModeFreeForAll", "FREE FOR ALL");
		case EToonMode::TeamDeathmatch: return LOCTEXT("ModeTeamDeathmatch", "TEAM DEATHMATCH");
		case EToonMode::ArmsRace:       return LOCTEXT("ModeArmsRace", "ARMS RACE");
		default:                        return LOCTEXT("ModeLastTank", "BATTLE ROYALE");
		}
	}

	const TCHAR* ModeIcon(EToonMode Mode)
	{
		switch (Mode)
		{
		case EToonMode::Teams:          return TEXT("Flag");
		case EToonMode::FreeForAll:     return TEXT("Crown");
		case EToonMode::TeamDeathmatch: return TEXT("Swap");
		case EToonMode::ArmsRace:       return TEXT("Tank");
		default:                        return TEXT("Skull");
		}
	}

	FText LengthText(int32 Seconds)
	{
		return Seconds % 60 == 0 ? FText::Format(LOCTEXT("Minutes", "{0} min"), Seconds / 60) : FText::Format(LOCTEXT("Seconds", "{0} s"), Seconds);
	}
}

AToonPlayerController* UToonLobbyScreen::Player() const
{
	return Cast<AToonPlayerController>(GetOwningPlayer());
}

AToonPlayerState* UToonLobbyScreen::Me() const
{
	return Player() ? Player()->GetPlayerState<AToonPlayerState>() : nullptr;
}

AToonGameState* UToonLobbyScreen::State() const
{
	return GetWorld() ? GetWorld()->GetGameState<AToonGameState>() : nullptr;
}

AToonGameMode* UToonLobbyScreen::Rules() const
{
	return Player() && Player()->IsMatchHost() ? GetWorld()->GetAuthGameMode<AToonGameMode>() : nullptr;
}

const FToonTankRow& UToonLobbyScreen::Tank() const
{
	return UToonData::Get().GetTank(TankIndex);
}

int32 UToonLobbyScreen::MyColor() const
{
	return Me() ? Me()->GetColorIndex() : 0;
}

int32 UToonLobbyScreen::MySkin() const
{
	return Me() ? Me()->GetSkinIndex() : 0;
}

bool UToonLobbyScreen::IsColorTaken(int32 ColorIndex) const
{
	return State() && State()->GetPlayers().ContainsByPredicate([this, ColorIndex](const AToonPlayerState* Someone)
	{
		return Someone != Me() && !Someone->IsABot() && Someone->HasColor() && Someone->GetColorIndex() == ColorIndex;
	});
}

EToonTeam UToonLobbyScreen::OtherTeam() const
{
	return Me() && Me()->GetTeam() == EToonTeam::Blue ? EToonTeam::Red : EToonTeam::Blue;
}

void UToonLobbyScreen::NativeConstruct()
{
	Super::NativeConstruct();
	TankIndex = FMath::Clamp(GetToonGame().GetTankIndex(), 0, UToonData::Get().GetTanks().Num() - 1);
	if (AToonGameState* GameState = State())
	{
		GameState->OnChanged.AddUObject(this, &UToonLobbyScreen::HandleStateChanged);
	}
	HandleStateChanged();
}

void UToonLobbyScreen::NativeDestruct()
{
	if (AToonGameState* GameState = State())
	{
		GameState->OnChanged.RemoveAll(this);
	}
	Super::NativeDestruct();
}

void UToonLobbyScreen::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	Columns[0].Reset();
	Columns[1].Reset();
}

void UToonLobbyScreen::PickTank(int32 Index)
{
	const int32 Count = UToonData::Get().GetTanks().Num();
	TankIndex = (Index % Count + Count) % Count;
	if (AToonPlayerController* Owner = Player())
	{
		Owner->ChooseTank(TankIndex);
	}
	HandleStateChanged();
}

void UToonLobbyScreen::PickLook(int32 ColorIndex, int32 SkinIndex)
{
	if (AToonPlayerController* Owner = Player())
	{
		Owner->ChooseLook(ColorIndex, SkinIndex);
	}
}

TSharedRef<SWidget> UToonLobbyScreen::Build()
{
	return SNew(SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot()
		[
			KeepClear(
				SNew(SHorizontalBox)
				.Visibility(EVisibility::SelfHitTestInvisible)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(44, 32, 28, 32)
				[
					BuildTankSide()
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 32, 44, 32)
				[
					SNew(SBox).WidthOverride(744.f)
					[
						BuildMatchSide()
					]
				])
		]
		+ SOverlay::Slot()
		[
			Player() && Player()->IsMatchHost() ? BuildSettings() : SNullWidget::NullWidget
		];
}

// ---------------------------------------------------------------------------------------------
// Left: the tank
// ---------------------------------------------------------------------------------------------

TSharedRef<SWidget> UToonLobbyScreen::BuildTankSide()
{
	const auto Tab = [this](const FText& Text, const TCHAR* IconName, bool bPaint)
	{
		return SNew(SToonButton).Text(Text).Icon(IconName).FontSize(26).MinWidth(220.f).Height(104.f).Radius(24.f).SidePadding(18.f)
			.Color_Lambda([this, bPaint] { return bPainting == bPaint ? ToonStyle::Calm : ToonStyle::Quiet; })
			.OnPress_Lambda([this, bPaint] { ShowPaint(bPaint); });
	};

	return SNew(SVerticalBox)
		.Visibility(EVisibility::SelfHitTestInvisible)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)
		[
			SNew(SHorizontalBox)
			.Visibility(EVisibility::SelfHitTestInvisible)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 26, 0)
			[
				SNew(SToonButton).Icon(TEXT("Back")).Color(ToonStyle::Quiet).MinWidth(116.f).Height(86.f)
				.OnPress_Lambda([this] { if (Player()) { Player()->LeaveMatch(); } })
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				ToonUI::Label(LOCTEXT("ChooseTank", "CHOOSE YOUR TANK"), 42, FSlateColor(ToonStyle::Highlight), 6)
			]
		]
		// The turntable shows through here. A finger turns it.
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SHorizontalBox)
			.Visibility(EVisibility::SelfHitTestInvisible)
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SToonDragArea).OnDrag_Lambda([this](float Sideways)
				{
					if (AToonShowroom* Showroom = AToonShowroom::Find(GetWorld()))
					{
						// The side of the tank that faces the player goes where the finger goes.
						Showroom->Spin(-Sideways * DragDegrees);
					}
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)[ Tab(LOCTEXT("TabTank", "TANK"), TEXT("Tank"), false) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 26)[ Tab(LOCTEXT("TabPaint", "PAINT"), TEXT("Paint"), true) ]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[ ToonUI::Icon(TEXT("Spin"), 52, FLinearColor(1, 1, 1, 0.9f)) ]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					ToonUI::Label(LOCTEXT("DragToTurn", "Drag the tank"), 19, FSlateColor(ToonStyle::TextSoft), 3)
				]
			]
		]
		// Both pages are equally high, so the tank stays where it is.
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 0)
		[
			SNew(SBox).HeightOverride(506.f)
			[
				SNew(SWidgetSwitcher).WidgetIndex_Lambda([this] { return bPainting ? 1 : 0; })
				+ SWidgetSwitcher::Slot()
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().FillHeight(1.f).Padding(0, 0, 0, 14)[ BuildStats() ]
					+ SVerticalBox::Slot().AutoHeight()[ BuildTankButtons() ]
				]
				+ SWidgetSwitcher::Slot()
				[
					BuildPaint()
				]
			]
		];
}

TSharedRef<SWidget> UToonLobbyScreen::BuildPaint()
{
	// Eight in a row: wide enough for a thumb on every phone.
	constexpr int32 PerRow = 8;
	constexpr float Height = 112.f;
	const auto Lay = [](int32 Count, TFunctionRef<TSharedRef<SWidget>(int32)> Make)
	{
		const TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
		for (int32 First = 0; First < Count; First += PerRow)
		{
			const TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			for (int32 Index = First; Index < FMath::Min(First + PerRow, Count); ++Index)
			{
				Row->AddSlot().FillWidth(1.f).Padding(Index > First ? 9.f : 0.f, 0.f, 0.f, 0.f)[ Make(Index) ];
			}
			Rows->AddSlot().AutoHeight().Padding(0, First ? 9.f : 0.f, 0, 0)[ Row ];
		}
		return Rows;
	};

	return ToonUI::Panel(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(4, 0, 0, 6)
		[
			ToonUI::Label(LOCTEXT("Colour", "Colour"), 24)
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			Lay(UToonData::ColorCount, [this](int32 Index) -> TSharedRef<SWidget>
			{
				return SNew(SToonSwatch).Height(Height).Color(UToonData::PlayerColor(Index))
					.Chosen_Lambda([this, Index] { return MyColor() == Index; })
					.Taken_Lambda([this, Index] { return IsColorTaken(Index); })
					.OnPress_Lambda([this, Index] { PickLook(Index, MySkin()); });
			})
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4, 14, 0, 6)
		[
			ToonUI::Label(LOCTEXT("Camouflage", "Camouflage"), 24)
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			Lay(UToonData::SkinCount, [this](int32 Index) -> TSharedRef<SWidget>
			{
				return SNew(SToonSwatch).Height(Height).Picture(UToonData::Get().SkinPicture(Index))
					.Color_Lambda([this] { return UToonData::PlayerColor(MyColor()); })
					.Chosen_Lambda([this, Index] { return MySkin() == Index; })
					.OnPress_Lambda([this, Index] { PickLook(MyColor(), Index); });
			})
		],
		FMargin(24, 16, 24, 20));
}

TSharedRef<SWidget> UToonLobbyScreen::BuildTraits()
{
	const TSharedRef<SHorizontalBox> Traits = SNew(SHorizontalBox);
	const auto Add = [this, &Traits](const TCHAR* IconName, const FText& Text, bool(*Has)(const FToonTankRow&))
	{
		Traits->AddSlot().AutoWidth().Padding(10, 0, 0, 0)
		[
			SNew(SBorder).BorderImage(ToonStyle::Box(ToonStyle::PanelRaised, 16.f)).Padding(FMargin(8, 3, 14, 3))
			.Visibility_Lambda([this, Has] { return Has(Tank()) ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)
				[
					ToonUI::Icon(IconName, 34)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					ToonUI::Label(Text, 18)
				]
			]
		];
	};
	Add(TEXT("Feather"), LOCTEXT("TraitLight", "Light: can be crushed"), [](const FToonTankRow& Row) { return Row.Weight == EToonWeight::Light; });
	Add(TEXT("Hammer"), LOCTEXT("TraitBreaks", "Breaks blocks"), [](const FToonTankRow& Row) { return Row.BreaksBlocks(); });
	return Traits;
}

TSharedRef<SWidget> UToonLobbyScreen::BuildStat(const FText& Name, const TCHAR* IconName, TFunction<float(const FToonTankRow&)> ValueOf, TFunction<float(const FToonTankRow&)> NumberOf)
{
	// Bars compare the tanks with each other: the best of all fills the bar.
	float Best = 0.f;
	for (const FToonTankRow& Row : UToonData::Get().GetTanks())
	{
		Best = FMath::Max(Best, ValueOf(Row));
	}
	// A belt of small bullets is not that much better than a few big shells, so the bar does not say so.
	const bool bSquash = FCString::Strcmp(IconName, TEXT("Ammo")) == 0;
	const auto Share = [ValueOf, Best, bSquash](const FToonTankRow& Row)
	{
		const float Part = Best > 0.f ? ValueOf(Row) / Best : 0.f;
		return FMath::Clamp(bSquash ? FMath::Sqrt(Part) : Part, 0.08f, 1.f);
	};

	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
		[
			ToonUI::Icon(IconName, 29)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(126.f)
			[
				ToonUI::Label(Name, 16.5f, FSlateColor(ToonStyle::TextSoft))
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SToonBar).Width(118.f).Height(24.f).Color(ToonStyle::Highlight)
				.Fraction_Lambda([this, Share] { return Share(Tank()); })
			]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				// The numbers of DT_Tanks. Small ones, like shots per second, need a decimal to tell the tanks apart.
				ToonUI::Label(TAttribute<FText>::CreateLambda([this, NumberOf]
				{
					const float Number = NumberOf(Tank());
					return FText::FromString(Number < 10.f ? FString::SanitizeFloat(FMath::RoundToFloat(Number * 10.f) * 0.1, 0) : FString::FromInt(FMath::RoundToInt32(Number)));
				}), 15, FSlateColor(ToonStyle::Text), 2)
			]
		];
}

TSharedRef<SWidget> UToonLobbyScreen::BuildAbility(bool bActive)
{
	const auto Info = [this, bActive] { return bActive ? UToonData::Describe(Tank().Active) : UToonData::Describe(Tank().Passive); };
	return SNew(SBorder).BorderImage(ToonStyle::Box(ToonStyle::PanelRaised, 20.f)).Padding(FMargin(14, 8, 16, 8)).VAlign(VAlign_Center)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 14, 0)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SBox).WidthOverride(78.f).HeightOverride(78.f)
					[
						SNew(SImage).Image(ToonStyle::Circle(bActive ? ToonStyle::Special : ToonStyle::Calm, 5.f))
					]
				]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(50.f).HeightOverride(50.f)
					[
						SNew(SImage).Image_Lambda([Info] { return UToonData::Get().IconBrush(Info().Icon); })
					]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						ToonUI::Label(TAttribute<FText>::CreateLambda([Info] { return Info().Name; }), 23, FSlateColor(ToonStyle::Text), 2)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						ToonUI::Label(bActive ? LOCTEXT("Active", "ACTIVE") : LOCTEXT("Passive", "PASSIVE"), 13, FSlateColor(bActive ? FLinearColor(FColor(206, 170, 255)) : FLinearColor(FColor(140, 208, 255))))
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 1, 0, 0)
				[
					SNew(STextBlock).Font(ToonStyle::Font(16)).ColorAndOpacity(FSlateColor(ToonStyle::TextSoft)).AutoWrapText(true)
					.Text_Lambda([Info] { return Info().Hint; })
				]
			]
		];
}

TSharedRef<SWidget> UToonLobbyScreen::BuildStats()
{
	struct FStat
	{
		FText Name;
		const TCHAR* Icon;
		float(*Value)(const FToonTankRow&);

		/** What the bar says, when that is not simply its value. */
		float(*Number)(const FToonTankRow&) = nullptr;
	};
	const FStat Stats[] =
	{
		{ LOCTEXT("StatHealth", "Health"), TEXT("Health"), [](const FToonTankRow& Row) { return Row.MaxHealth; } },
		{ LOCTEXT("StatFuel", "Fuel"), TEXT("Fuel"), [](const FToonTankRow& Row) { return Row.FuelSeconds; } },
		{ LOCTEXT("StatAmmo", "Ammo"), TEXT("Ammo"), [](const FToonTankRow& Row) { return float(Row.MaxAmmo); } },
		{ LOCTEXT("StatSpeed", "Speed"), TEXT("Speed"), [](const FToonTankRow& Row) { return Row.MoveSpeed; } },
		{ LOCTEXT("StatSize", "Size"), TEXT("Size"), [](const FToonTankRow& Row) { return Row.Radius; } },
		{ LOCTEXT("StatDamage", "Damage"), TEXT("Damage"), [](const FToonTankRow& Row) { return Row.Damage * Row.ShellsPerShot; } },
		{ LOCTEXT("StatRange", "Range"), TEXT("Range"), [](const FToonTankRow& Row) { return Row.Range; } },
		{ LOCTEXT("StatRate", "Fire rate"), TEXT("FireRate"), [](const FToonTankRow& Row) { return FMath::Sqrt(1.f / Row.FireInterval); }, [](const FToonTankRow& Row) { return 1.f / Row.FireInterval; } },
		{ LOCTEXT("StatShell", "Shell speed"), TEXT("ShellSpeed"), [](const FToonTankRow& Row) { return Row.ShellSpeed; } },
		{ LOCTEXT("StatTurret", "Gun turning"), TEXT("GunRight"), [](const FToonTankRow& Row) { return Row.GunTurnRate; } },
	};
	constexpr int32 PerColumn = 5;
	const TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
	const TSharedRef<SVerticalBox> Right = SNew(SVerticalBox);
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Stats); ++Index)
	{
		(Index < PerColumn ? Left : Right)->AddSlot().AutoHeight().Padding(0, 0, 0, Index % PerColumn < PerColumn - 1 ? 4.f : 0.f)
		[
			BuildStat(Stats[Index].Name, Stats[Index].Icon, Stats[Index].Value, Stats[Index].Number ? Stats[Index].Number : Stats[Index].Value)
		];
	}

	return ToonUI::Panel(
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0, 24, 0)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					ToonUI::Label(TAttribute<FText>::CreateLambda([this] { return Tank().DisplayName; }), 38, FSlateColor(ToonStyle::Text), 3)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					BuildTraits()
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(2, 0, 0, 9)
			[
				ToonUI::Label(TAttribute<FText>::CreateLambda([this] { return Tank().Tagline; }), 17, FSlateColor(ToonStyle::TextSoft))
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 26, 0)[ Left ]
				+ SHorizontalBox::Slot().AutoWidth()[ Right ]
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1.f).Padding(0, 0, 0, 10)[ BuildAbility(false) ]
			+ SVerticalBox::Slot().FillHeight(1.f)[ BuildAbility(true) ]
		],
		FMargin(20, 14, 18, 16));
}

TSharedRef<SWidget> UToonLobbyScreen::BuildTankButtons()
{
	// Every tank is one tap away, in two rows.
	const int32 Count = UToonData::Get().GetTanks().Num();
	const int32 PerRow = FMath::DivideAndRoundUp(Count, 2);
	const TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	for (int32 First = 0; First < Count; First += PerRow)
	{
		const TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (int32 Index = First; Index < First + PerRow; ++Index)
		{
			const TSharedRef<SWidget> Button = Index < Count
				? StaticCastSharedRef<SWidget>(SNew(SToonButton).Picture(UToonData::Get().TankPicture(Index)).Text(UToonData::Get().GetTank(Index).DisplayName).FontSize(17).Height(98.f).Radius(20.f).SidePadding(4.f)
					.Color_Lambda([this, Index] { return Index == TankIndex ? ToonStyle::Highlight : ToonStyle::Panel; })
					.OnPress_Lambda([this, Index] { PickTank(Index); }))
				: SNullWidget::NullWidget;
			Row->AddSlot().FillWidth(1.f).Padding(Index > First ? 8.f : 0.f, 0.f, 0.f, 0.f)[ Button ];
		}
		Rows->AddSlot().AutoHeight().Padding(0, First ? 8.f : 0.f, 0, 0)[ Row ];
	}
	return Rows;
}

// ---------------------------------------------------------------------------------------------
// Right: the match
// ---------------------------------------------------------------------------------------------

TSharedRef<SWidget> UToonLobbyScreen::BuildMatchSide()
{
	const bool bHost = Player() && Player()->IsMatchHost();

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(0, 0, 0, 12)
		[
			ToonUI::Panel(
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
				[
					BuildArenaPicker()
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
				[
					BuildRules()
				]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 5, 0)[ SAssignNew(Columns[0], SVerticalBox) ]
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(5, 0, 0, 0)[ SAssignNew(Columns[1], SVerticalBox) ]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					BuildTeamSwitch()
				],
				FMargin(22, 18))
		]
		// How others get in
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 10)
		[
			SNew(STextBlock).Font(ToonStyle::Font(22, 3)).Justification(ETextJustify::Center)
			.Text_Lambda([this]
			{
				if (State() && !State()->GetHostAddress().IsEmpty())
				{
					return FText::Format(LOCTEXT("HostAddress", "Host address: {0}"), FText::FromString(State()->GetHostAddress()));
				}
				return GetSessions().GetMatchKind() == EToonMatchKind::Online ? LOCTEXT("OnlineLobby", "Friends can find this match under ONLINE") : FText::GetEmpty();
			})
		]
		// Start or ready
		+ SVerticalBox::Slot().AutoHeight()
		[
			bHost
			? SNew(SToonButton).FontSize(38).Height(118.f).Color(ToonStyle::Go)
				.Text_Lambda([this]
				{
					FText Reason;
					return Rules() && !Rules()->CanStart(&Reason) && !Reason.IsEmpty() ? Reason : LOCTEXT("Start", "START!");
				})
				.IsEnabled_Lambda([this] { return Rules() && Rules()->CanStart(); })
				.OnPress_Lambda([this] { if (Rules()) { Rules()->StartRound(); } })
			: SNew(SToonButton).FontSize(38).Height(118.f)
				.Color_Lambda([this] { return Me() && Me()->IsReady() ? ToonStyle::Quiet : ToonStyle::Go; })
				.Text_Lambda([this] { return Me() && Me()->IsReady() ? LOCTEXT("NotReady", "WAIT, NOT READY") : LOCTEXT("Ready", "I'M READY!"); })
				.OnPress_Lambda([this] { if (Player() && Me()) { Player()->SetReady(!Me()->IsReady()); } })
		];
}

TSharedRef<SWidget> UToonLobbyScreen::BuildArenaPicker()
{
	const bool bHost = Player() && Player()->IsMatchHost();
	const auto Arrow = [this, bHost](const TCHAR* IconName, int32 Step)
	{
		return SNew(SToonButton).Icon(IconName).Color(ToonStyle::Quiet).MinWidth(84.f).Height(120.f).Radius(20.f).SidePadding(10.f)
			.Visibility(bHost ? EVisibility::Visible : EVisibility::Hidden)
			.OnPress_Lambda([this, Step] { if (Rules() && State()) { Rules()->SetArena(State()->GetArenaIndex() + Step); } });
	};

	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			Arrow(TEXT("Left"), -1)
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Center).Padding(8, 0)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SBox).HeightOverride(bHost ? 246.f : 286.f) // the host has more buttons below it
				[
					SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
					[
						SNew(SImage).Image_Lambda([this] { return UToonData::Get().ArenaPicture(State() ? State()->GetArenaIndex() : 0); })
					]
				]
			]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0, 0, 0, 6)
			[
				ToonUI::Label(TAttribute<FText>::CreateLambda([this] { return State() ? UToonData::Get().GetArena(State()->GetArenaIndex()).DisplayName : FText::GetEmpty(); }), 30, FSlateColor(ToonStyle::Text), 6)
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			Arrow(TEXT("Right"), 1)
		];
}

FText UToonLobbyScreen::GetModeName() const
{
	return State() ? ModeName(State()->GetMode()) : FText::GetEmpty();
}

FText UToonLobbyScreen::GetModeDetails() const
{
	if (!State())
	{
		return FText::GetEmpty();
	}
	const FText How = State()->IsTimed()
		? FText::Format(LOCTEXT("TimedDetails", "{0}, back after {1} s"), LengthText(State()->GetMatchSeconds()), State()->GetRespawnSeconds())
		: State()->IsArmsRace() ? FText::Format(LOCTEXT("ArmsRaceDetails", "Random tanks, back after {0} s"), State()->GetRespawnSeconds())
		: LOCTEXT("OneLife", "One life each");
	switch (State()->GetResources())
	{
	case EToonResources::Low: return FText::Format(LOCTEXT("LowDetails", "{0}, low fuel and ammo"), How);
	case EToonResources::Mid: return FText::Format(LOCTEXT("MidDetails", "{0}, medium fuel and ammo"), How);
	default:                  return How;
	}
}

TSharedRef<SWidget> UToonLobbyScreen::BuildRules()
{
	if (!Player() || !Player()->IsMatchHost())
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				ToonUI::Label(TAttribute<FText>::CreateLambda([this] { return GetModeName(); }), 27, FSlateColor(ToonStyle::Highlight), 2)
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				ToonUI::Label(TAttribute<FText>::CreateLambda([this] { return GetModeDetails(); }), 20, FSlateColor(ToonStyle::TextSoft))
			];
	}

	constexpr float RuleHeight = 76.f;
	const auto Bots = [this](const FText& Text, int32 Step)
	{
		return SNew(SToonButton).Text(Text).Color(ToonStyle::Quiet).MinWidth(96.f).Height(RuleHeight).Radius(20.f).SidePadding(10.f)
			.OnPress_Lambda([this, Step] { if (Rules()) { Rules()->SetBotCount(Rules()->GetBotCount() + Step); } });
	};

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
		[
			SNew(SToonButton).Icon(TEXT("Gear")).Color(ToonStyle::Calm).FontSize(30).Height(96.f).Radius(22.f).SidePadding(22.f)
			.Text(TAttribute<FText>::CreateLambda([this] { return GetModeName(); }))
			.Hint(TAttribute<FText>::CreateLambda([this] { return GetModeDetails(); }))
			.OnPress_Lambda([this] { ShowSettings(true); })
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 8, 0)
			[
				// How strong the bots are. Every press is one step harder, and after HARD comes EASY again.
				SNew(SToonButton).Icon(TEXT("Robot")).FontSize(24).Height(RuleHeight).Radius(20.f).SidePadding(16.f)
				.Text_Lambda([this]
				{
					const EToonBotLevel Level = Rules() ? Rules()->GetBotLevel() : EToonBotLevel::Normal;
					return Level == EToonBotLevel::Easy ? LOCTEXT("BotsEasy", "EASY BOTS") : Level == EToonBotLevel::Normal ? LOCTEXT("BotsNormal", "NORMAL BOTS") : LOCTEXT("BotsHard", "HARD BOTS");
				})
				.Color_Lambda([this]
				{
					const EToonBotLevel Level = Rules() ? Rules()->GetBotLevel() : EToonBotLevel::Normal;
					return Level == EToonBotLevel::Easy ? ToonStyle::Go : Level == EToonBotLevel::Normal ? ToonStyle::Calm : ToonStyle::Danger;
				})
				.OnPress_Lambda([this]
				{
					if (Rules())
					{
						Rules()->SetBotLevel(EToonBotLevel((int32(Rules()->GetBotLevel()) + 1) % int32(EToonBotLevel::Count)));
					}
				})
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				Bots(INVTEXT("\u2212"), -1)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(64.f).HAlign(HAlign_Center)
				[
					ToonUI::Label(TAttribute<FText>::CreateLambda([this] { return FText::AsNumber(Rules() ? Rules()->GetBotCount() : 0); }), 30, FSlateColor(ToonStyle::Highlight))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				Bots(INVTEXT("+"), 1)
			]
		];
}

TSharedRef<SWidget> UToonLobbyScreen::BuildSettings()
{
	constexpr float ChoiceHeight = 88.f;

	const auto Mode = [this](EToonMode Wanted, const FText& What)
	{
		return SNew(SToonButton).Text(ModeName(Wanted)).Hint(What).Icon(ModeIcon(Wanted)).FontSize(34).Height(112.f).SidePadding(28.f)
			.Color_Lambda([this, Wanted] { return State() && State()->GetMode() == Wanted ? ToonStyle::Calm : ToonStyle::Quiet; })
			.OnPress_Lambda([this, Wanted] { if (Rules()) { Rules()->SetMode(Wanted); } });
	};
	const auto Choice = [this](const FText& Text, TFunction<bool()> IsChosen, TFunction<void(AToonGameMode&)> Choose)
	{
		return SNew(SToonButton).Text(Text).FontSize(27).Height(ChoiceHeight).Radius(22.f).SidePadding(12.f)
			.Color_Lambda([this, IsChosen] { return State() && IsChosen() ? ToonStyle::Calm : ToonStyle::Quiet; })
			.OnPress_Lambda([this, Choose] { if (Rules()) { Choose(*Rules()); } });
	};
	const auto Row = [](const TCHAR* IconName, const FText& Name, const TArray<TSharedRef<SWidget>>& Choices)
	{
		const TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
		for (int32 Index = 0; Index < Choices.Num(); ++Index)
		{
			Buttons->AddSlot().FillWidth(1.f).Padding(Index ? 10.f : 0.f, 0.f, 0.f, 0.f)[ Choices[Index] ];
		}
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 18, 0)[ ToonUI::Icon(IconName, 48) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(430.f)[ ToonUI::Label(Name, 27) ]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)[ Buttons ];
	};
	const auto Timed = [this] { return State() && State()->IsTimed() ? EVisibility::Visible : EVisibility::Collapsed; };
	const auto Respawning = [this] { return State() && State()->HasRespawns() ? EVisibility::Visible : EVisibility::Collapsed; };

	TArray<TSharedRef<SWidget>> Lengths;
	for (const int32 Seconds : MatchChoices)
	{
		Lengths.Add(Choice(LengthText(Seconds), [this, Seconds] { return State()->GetMatchSeconds() == Seconds; }, [Seconds](AToonGameMode& Host) { Host.SetMatchSeconds(Seconds); }));
	}
	TArray<TSharedRef<SWidget>> Respawns;
	for (const int32 Seconds : RespawnChoices)
	{
		Respawns.Add(Choice(LengthText(Seconds), [this, Seconds] { return State()->GetRespawnSeconds() == Seconds; }, [Seconds](AToonGameMode& Host) { Host.SetRespawnSeconds(Seconds); }));
	}
	const auto Supplies = [this, &Choice](const FText& Text, EToonResources Wanted)
	{
		return Choice(Text, [this, Wanted] { return State()->GetResources() == Wanted; }, [Wanted](AToonGameMode& Host) { Host.SetResources(Wanted); });
	};

	// The dark border also keeps fingers away from the lobby behind it.
	return SNew(SBorder).BorderImage(ToonStyle::Box(ToonStyle::Ink.CopyWithNewOpacity(0.78f), 0.f)).HAlign(HAlign_Center).VAlign(VAlign_Center)
		.Visibility_Lambda([this] { return bSettings ? EVisibility::Visible : EVisibility::Collapsed; })
		.OnMouseButtonDown_Lambda([](const FGeometry&, const FPointerEvent&) { return FReply::Handled(); })
		[
			// As high for every mode, so the buttons stay under the finger.
			SNew(SBox).WidthOverride(1560.f).HeightOverride(880.f)
			[
				ToonUI::Panel(
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 20)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							ToonUI::Label(LOCTEXT("MatchSettings", "MATCH SETTINGS"), 44, FSlateColor(ToonStyle::Highlight), 6)
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SToonButton).Icon(TEXT("Check")).Text(LOCTEXT("Done", "DONE")).Color(ToonStyle::Go).MinWidth(260.f).Height(92.f)
							.OnPress_Lambda([this] { ShowSettings(false); })
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 6, 0)[ Mode(EToonMode::TeamDeathmatch, LOCTEXT("AboutTeamDeathmatch", "Two teams. Tanks come back, most points win")) ]
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(6, 0, 0, 0)[ Mode(EToonMode::FreeForAll, LOCTEXT("AboutFreeForAll", "All against all. Tanks come back, most points win")) ]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 6, 0)[ Mode(EToonMode::LastTank, LOCTEXT("AboutLastTank", "All against all. One life, the last tank wins")) ]
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(6, 0, 0, 0)[ Mode(EToonMode::Teams, LOCTEXT("AboutTeams", "Two teams. One life, the last team wins")) ]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 20)
					[
						Mode(EToonMode::ArmsRace, FText::Format(LOCTEXT("AboutArmsRace", "All against all. Every tank you destroy gives you another random one, and the first to use all {0} wins"), AToonGameState::GetArmsRaceGoal()))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)
					[
						Row(TEXT("Salvage"), LOCTEXT("StartingSupplies", "Starting fuel and ammo"),
						{
							Supplies(LOCTEXT("Low", "LOW"), EToonResources::Low),
							Supplies(LOCTEXT("Mid", "MID"), EToonResources::Mid),
							Supplies(LOCTEXT("High", "HIGH"), EToonResources::High)
						})
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)
					[
						SNew(SBox).Visibility_Lambda(Timed)[ Row(TEXT("Spin"), LOCTEXT("MatchLength", "Match length"), Lengths) ]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBox).Visibility_Lambda(Respawning)[ Row(TEXT("Refresh"), LOCTEXT("RespawnTime", "Respawn after"), Respawns) ]
					]
					+ SVerticalBox::Slot().FillHeight(1.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						// Says why there is no clock to set.
						SNew(SBox).Visibility_Lambda([this] { return State() && !State()->HasRespawns() ? EVisibility::Visible : EVisibility::Collapsed; })
						[
							ToonUI::Label(LOCTEXT("NoClock", "No clock and no respawning: the arena shrinks until somebody has won."), 25, FSlateColor(ToonStyle::TextSoft))
						]
					],
					FMargin(44, 32))
			]
		];
}

TSharedRef<SWidget> UToonLobbyScreen::BuildTeamSwitch()
{
	// People only: bots make room.
	const auto HasRoom = [this]
	{
		int32 People = 0;
		for (const AToonPlayerState* Someone : State() ? State()->GetPlayers() : TArray<AToonPlayerState*>())
		{
			People += !Someone->IsABot() && Someone->GetTeam() == OtherTeam() ? 1 : 0;
		}
		return People < TeamSize;
	};
	return SNew(SBox)
		.Visibility_Lambda([this] { return State() && State()->IsTeamMatch() ? EVisibility::Visible : EVisibility::Collapsed; })
		[
			SNew(SToonButton).Icon(TEXT("Swap")).FontSize(23).Height(76.f).Radius(20.f)
			.Color_Lambda([this] { return ToonStyle::Darker(UToonData::TeamColor(OtherTeam()), 0.85f); })
			.IsEnabled_Lambda(HasRoom)
			.Text_Lambda([this, HasRoom]
			{
				const bool bRed = OtherTeam() == EToonTeam::Red;
				return HasRoom() ? (bRed ? LOCTEXT("ToRed", "GO TO THE RED TEAM") : LOCTEXT("ToBlue", "GO TO THE BLUE TEAM"))
					: (bRed ? LOCTEXT("RedFull", "THE RED TEAM IS FULL") : LOCTEXT("BlueFull", "THE BLUE TEAM IS FULL"));
			})
			.OnPress_Lambda([this] { if (Player()) { Player()->SwitchTeam(); } })
		];
}

TSharedRef<SWidget> UToonLobbyScreen::BuildPlayerRow(const AToonPlayerState& Someone) const
{
	const bool bReady = Someone.IsReady() || Someone.IsMatchHost();
	const TCHAR* Badge = Someone.IsMatchHost() ? TEXT("Crown") : Someone.IsABot() ? TEXT("Robot") : bReady ? TEXT("Check") : TEXT("Dots");

	const TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)
		[
			SNew(SBox).WidthOverride(28.f).HeightOverride(28.f)
			[
				SNew(SImage).Image(ToonStyle::Circle(UToonData::PlayerColor(Someone.GetColorIndex()), 4.f))
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(STextBlock).Text(Someone.IsAway() ? FText::Format(LOCTEXT("Away", "{0} (away)"), FText::FromString(Someone.GetPlayerName())) : FText::FromString(Someone.GetPlayerName())).Font(ToonStyle::Font(21)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			.ColorAndOpacity(FSlateColor(&Someone == Me() ? ToonStyle::Highlight : ToonStyle::Text))
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0)
		[
			ToonUI::Label(UToonData::Get().GetTank(Someone.GetTankIndex()).DisplayName, 16, FSlateColor(ToonStyle::TextSoft))
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			ToonUI::Icon(Badge, 34)
		];

	if (Someone.GetWins() > 0)
	{
		Row->InsertSlot(2).AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 0, 0)
		[
			ToonUI::Label(FText::Format(LOCTEXT("Wins", "{0} {0}|plural(one=win,other=wins)"), Someone.GetWins()), 16, FSlateColor(ToonStyle::Highlight))
		];
	}
	return SNew(SBorder).BorderImage(ToonStyle::Box(ToonStyle::PanelRaised, 16.f)).Padding(FMargin(12, 4, 10, 4))
	[
		Row
	];
}

void UToonLobbyScreen::HandleStateChanged()
{
	if (AToonShowroom* Showroom = AToonShowroom::Find(GetWorld()))
	{
		Showroom->ShowTank(TankIndex, MyColor(), MySkin());
	}
	if (!Columns[0] || !Columns[1] || !State())
	{
		return;
	}

	const bool bTeams = State()->IsTeamMatch();
	const TArray<AToonPlayerState*> Everyone = State()->GetPlayers();
	for (int32 Side = 0; Side < 2; ++Side)
	{
		Columns[Side]->ClearChildren();
		if (bTeams)
		{
			const EToonTeam Team = Side == 0 ? EToonTeam::Blue : EToonTeam::Red;
			Columns[Side]->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 5)
			[
				ToonUI::Label(UToonData::TeamName(Team), 23, FSlateColor(UToonData::TeamColor(Team)), 2)
			];
		}
	}
	for (int32 Index = 0; Index < Everyone.Num(); ++Index)
	{
		const int32 Side = bTeams ? (Everyone[Index]->GetTeam() == EToonTeam::Red ? 1 : 0) : (Index < TeamSize ? 0 : 1);
		Columns[Side]->AddSlot().AutoHeight().Padding(0, 0, 0, 5)
		[
			BuildPlayerRow(*Everyone[Index])
		];
	}
}

#undef LOCTEXT_NAMESPACE
