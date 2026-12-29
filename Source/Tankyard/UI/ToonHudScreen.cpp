#include "UI/ToonHudScreen.h"

#include "Core/ToonData.h"
#include "Core/ToonGameInstance.h"
#include "Core/ToonSaveGame.h"
#include "Core/ToonSettings.h"
#include "Engine/World.h"
#include "Game/ToonGameMode.h"
#include "Game/ToonGameState.h"
#include "Game/ToonPlayerController.h"
#include "Game/ToonPlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Tank/ToonAbility.h"
#include "Tank/ToonTank.h"
#include "UI/ToonMap.h"
#include "UI/ToonNameplates.h"
#include "UI/ToonTargetMap.h"
#include "UI/ToonTouchControls.h"
#include "UI/ToonWidgets.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonHudScreen)

#define LOCTEXT_NAMESPACE "Toon"

namespace
{
	constexpr float ResultsDelay = 1.6f;
	constexpr float FeedSeconds = 5.f;
	constexpr int32 FeedLines = 4;
	constexpr float NewTankSeconds = 1.4f;

	EVisibility ShowIf(bool bShow)
	{
		return bShow ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed;
	}
}

AToonPlayerController* UToonHudScreen::Player() const
{
	return Cast<AToonPlayerController>(GetOwningPlayer());
}

AToonGameState* UToonHudScreen::State() const
{
	return GetWorld() ? GetWorld()->GetGameState<AToonGameState>() : nullptr;
}

const AToonTank* UToonHudScreen::MyTank() const
{
	const AToonTank* Tank = Player() ? Player()->GetOwnTank() : nullptr;
	return Tank && !Tank->IsDead() ? Tank : nullptr;
}

bool UToonHudScreen::ShowResults() const
{
	return State() && State()->GetPhase() == EToonPhase::Results && ResultsAge > ResultsDelay;
}

void UToonHudScreen::NativeConstruct()
{
	Super::NativeConstruct();
	if (AToonGameState* GameState = State())
	{
		GameState->OnChanged.AddUObject(this, &UToonHudScreen::HandleStateChanged);
		GameState->OnKill.AddUObject(this, &UToonHudScreen::HandleKill);
	}
}

void UToonHudScreen::NativeDestruct()
{
	if (AToonGameState* GameState = State())
	{
		GameState->OnChanged.RemoveAll(this);
		GameState->OnKill.RemoveAll(this);
	}
	if (Controls)
	{
		Controls->ReleaseAll();
	}
	Super::NativeDestruct();
}

void UToonHudScreen::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	Controls.Reset();
	Feed.Reset();
	Ranking.Reset();
}

void UToonHudScreen::UpdateMessagePlace(const AToonTank* Tank)
{
	FVector2D Pixels;
	int32 Width = 0;
	int32 Height = 0;
	if (Tank && UGameplayStatics::ProjectWorldToScreen(Player(), Tank->GetGroundPoint(), Pixels))
	{
		Player()->GetViewportSize(Width, Height);
		bTankIsHigh = Pixels.Y < Height * 0.5;
	}
}

void UToonHudScreen::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	const EToonPhase Phase = State() ? State()->GetPhase() : EToonPhase::Lobby;
	FightAge = Phase == EToonPhase::Fighting ? FightAge + InDeltaTime : 0.f;
	ResultsAge = Phase == EToonPhase::Results ? ResultsAge + InDeltaTime : 0.f;

	const bool bAlive = MyTank() != nullptr;
	if (bWasAlive && !bAlive && Phase == EToonPhase::Fighting)
	{
		KnockedOutAge = 0.f;
		UpdateMessagePlace(Player() ? Player()->GetOwnTank() : nullptr);
	}
	if (Phase == EToonPhase::Countdown)
	{
		UpdateMessagePlace(MyTank());
	}
	bWasAlive = bAlive;
	KnockedOutAge += InDeltaTime;

	NewTankAge += InDeltaTime;
	if (bAlive)
	{
		if (Phase == EToonPhase::Fighting && LastTank != INDEX_NONE && LastTank != MyTank()->GetTankIndex())
		{
			NewTankAge = 0.f;
			UpdateMessagePlace(MyTank());
		}
		LastTank = MyTank()->GetTankIndex();
	}

	if (Controls && (!bAlive || Phase == EToonPhase::Results))
	{
		Controls->ReleaseAll();
	}

	if (ShowResults() && !bResultsFilled)
	{
		bResultsFilled = true;
		FillResults();

		const AToonPlayerState* Me = Player() ? Player()->GetPlayerState<AToonPlayerState>() : nullptr;
		if (USoundBase* Jingle = UToonData::Get().Sound(Me && Me->GetPlacement() == 1 ? TEXT("Victory") : TEXT("RoundOver")))
		{
			UGameplayStatics::PlaySound2D(this, Jingle, 0.8f);
		}
		++GetToonGame().EditProfile().RoundsPlayed;
		GetToonGame().EditProfile().AimStickRounds += GetToonGame().GetProfile().bAimButtons ? 0 : 1;
		GetToonGame().SaveProfile();
	}
	else if (Phase != EToonPhase::Results)
	{
		bResultsFilled = false;
	}

	for (int32 Index = FeedAges.Num() - 1; Index >= 0; --Index)
	{
		FeedAges[Index] += InDeltaTime;
		if (FeedAges[Index] > FeedSeconds && Feed && Feed->NumSlots() > Index)
		{
			Feed->RemoveSlot(Feed->GetChildren()->GetChildAt(Index));
			FeedAges.RemoveAt(Index);
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Layout
// ---------------------------------------------------------------------------------------------

void UToonHudScreen::ReleaseControls()
{
	if (Controls)
	{
		Controls->ReleaseAll();
	}
}

TSharedRef<SWidget> UToonHudScreen::Build()
{
	return SNew(SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot()
		[
			SNew(SToonNameplates).Player(Player()).Visibility(EVisibility::HitTestInvisible)
		]
		+ SOverlay::Slot()
		[
			SAssignNew(Controls, SToonTouchControls).Player(Player())
			.LeftHanded_Lambda([this] { return GetToonGame().GetProfile().bLeftHanded; })
			.AimStick_Lambda([this] { return !GetToonGame().GetProfile().bAimButtons; })
			.TurnBar_Lambda([this] { return Player() && Player()->UsesTurnBar(); })
			.AimSize_Lambda([this] { return GetToonGame().GetProfile().AimStickSize; })
			.HintAlpha_Lambda([this]
			{
				const UToonSaveGame& Profile = GetToonGame().GetProfile();
				const bool bKnowsIt = (Profile.bAimButtons ? Profile.RoundsPlayed : Profile.AimStickRounds) >= 2;
				return bKnowsIt ? 0.f : FMath::Clamp(9.f - FightAge, 0.f, 1.f);
			})
			.Visibility_Lambda([this]
			{
				const bool bPlaying = MyTank() && State() && (State()->GetPhase() == EToonPhase::Fighting || State()->GetPhase() == EToonPhase::Countdown);
				return bPlaying ? EVisibility::Visible : EVisibility::Collapsed;
			})
		]
		+ SOverlay::Slot()
		[
			KeepClear(
				SNew(SOverlay)
				.Visibility(EVisibility::SelfHitTestInvisible)
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(44, 34)
				[
					BuildVitals()
				]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0, 28)
				[
					BuildTopCenter()
				]
				+ SOverlay::Slot().Padding(30, 144, 30, 24)
				[
					// As big as the screen allows, so a thumb can hit the right place
					SNew(SScaleBox).Stretch(EStretch::ScaleToFit).HAlign(HAlign_Center).VAlign(VAlign_Center)
					.Visibility_Lambda([this] { return Player() && Player()->IsTargeting() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
					[
						SNew(SToonTargetMap).Player(Player())
					]
				]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0, 28, 40, 0)
				[
					SNew(SVerticalBox)
					.Visibility(EVisibility::SelfHitTestInvisible)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, 0, 0, 16)
					[
						SNew(SHorizontalBox)
						.Visibility(EVisibility::SelfHitTestInvisible)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 14, 0)
						[
							// The map for the artillery covers the ability button, so this one closes it
							SNew(SToonButton).Icon(TEXT("Map")).FontSize(24).MinWidth(168.f).Height(92.f).SidePadding(16.f)
							.Text_Lambda([this] { return Player() && Player()->IsTargeting() ? LOCTEXT("MapClose", "CLOSE") : LOCTEXT("Map", "MAP"); })
							.Color_Lambda([this] { return Player() && Player()->IsTargeting() ? ToonStyle::Danger : Player() && Player()->IsMapOpen() ? ToonStyle::Calm : ToonStyle::Quiet; })
							.Visibility_Lambda([this] { return ShowResults() ? EVisibility::Hidden : EVisibility::Visible; })
							.OnPress_Lambda([this] { if (Player() && Player()->IsTargeting()) { Player()->PressAbility(); } else if (Player()) { Player()->ToggleMap(); } })
						]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 14, 0)
						[
							// From above: normal, far, close. Along the gun: out of the turret, behind the tank, further behind it.
							SNew(SToonButton).Icon(TEXT("Zoom")).Text(LOCTEXT("Zoom", "ZOOM")).FontSize(24).MinWidth(168.f).Height(92.f).SidePadding(16.f)
							.Color_Lambda([this] { return Player() && Player()->GetZoom() != (Player()->IsFirstPerson() ? 0 : 1) ? ToonStyle::Calm : ToonStyle::Quiet; })
							.Visibility_Lambda([this] { return ShowResults() ? EVisibility::Hidden : EVisibility::Visible; })
							.OnPress_Lambda([this] { if (Player()) { Player()->CycleZoom(); } })
						]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 14, 0)
						[
							// Only to try how it looks and feels.
							SNew(SToonButton).Icon(TEXT("Eye")).FontSize(24).MinWidth(168.f).Height(92.f).SidePadding(16.f)
							.Text_Lambda([this] { return Player() && Player()->IsFirstPerson() ? LOCTEXT("ViewTop", "TOP") : LOCTEXT("ViewFps", "FPS"); })
							.Color_Lambda([this] { return Player() && Player()->IsFirstPerson() ? ToonStyle::Calm : ToonStyle::Quiet; })
							.Visibility_Lambda([this] { return ShowResults() ? EVisibility::Hidden : EVisibility::Visible; })
							.OnPress_Lambda([this] { if (Player()) { Player()->ToggleFirstPerson(); } })
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SToonButton).Icon(TEXT("Menu")).Color(ToonStyle::Quiet).MinWidth(112.f).Height(92.f).OnPress_Lambda([this] { if (Player()) { Player()->TogglePause(); } })
						]
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
					[
						SNew(SHorizontalBox)
						.Visibility(EVisibility::HitTestInvisible)
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SAssignNew(Feed, SVerticalBox)
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(28, 10, 10, 0)
						[
							// Fingers go through it, so nobody has to close it to drive or shoot.
							SNew(SToonMap).Player(Player())
							.Visibility_Lambda([this]
							{
								const bool bShow = Player() && Player()->IsMapOpen() && !Player()->IsTargeting() && !ShowResults();
								return bShow ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
							})
						]
					]
				]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0, 0, 0, 240)
				[
					BuildCenterMessage()
				]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0, 0, 0, 44)
				[
					BuildWatchBar()
				]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					BuildResults()
				])
		];
}

TSharedRef<SWidget> UToonHudScreen::BuildBoost(EToonPickupType Type)
{
	const auto Seconds = [this, Type] { return MyTank() ? MyTank()->GetBoostSeconds(Type) : 0.f; };
	return SNew(SBorder)
		.BorderImage(ToonStyle::Box(ToonStyle::Ink.CopyWithNewOpacity(0.8f), 22.f))
		.Padding(FMargin(12, 8, 18, 8))
		.Visibility_Lambda([Seconds] { return ShowIf(Seconds() > 0.f); })
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)
			[
				ToonUI::Icon(UToonData::PickupKey(Type), 46)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				ToonUI::Label(TAttribute<FText>::CreateLambda([Seconds] { return FText::AsNumber(FMath::CeilToInt32(Seconds())); }), 27, FSlateColor(UToonData::PickupColor(Type)))
			]
		];
}

TSharedRef<SWidget> UToonHudScreen::BuildSign(const TCHAR* IconName, const TAttribute<FText>& Text, const FLinearColor& Color, TFunction<bool(const AToonTank&)> IsTrue)
{
	return SNew(SBorder)
		.BorderImage(ToonStyle::Box(ToonStyle::Ink.CopyWithNewOpacity(0.8f), 22.f))
		.Padding(FMargin(12, 8, 18, 8))
		.Visibility_Lambda([this, IsTrue] { return ShowIf(MyTank() && IsTrue(*MyTank())); })
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)
			[
				ToonUI::Icon(IconName, 46)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				ToonUI::Label(Text, 22, FSlateColor(Color))
			]
		];
}

TSharedRef<SWidget> UToonHudScreen::BuildSupply(EToonPickupType Type, const FText& Warning)
{
	const bool bAmmo = Type == EToonPickupType::Ammo;
	const auto Left = [this, bAmmo] { return !MyTank() ? 1.f : bAmmo ? MyTank()->GetAmmoFraction() : MyTank()->GetFuelFraction(); };
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 20, 0)
		[
			ToonUI::Icon(UToonData::PickupKey(Type), 42)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SToonBar).Width(300.f).Height(32.f)
				.Fraction_Lambda(Left)
				.Color_Lambda([this, Type, Left]
				{
					const bool bBlink = Left() < 0.2f && FMath::Fmod(GetWorld()->GetRealTimeSeconds(), 0.7) < 0.35;
					return bBlink ? ToonStyle::Danger : UToonData::PickupColor(Type);
				})
			]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				// Shots can be counted, fuel cannot.
				ToonUI::Label(TAttribute<FText>::CreateLambda([this, bAmmo] { return bAmmo && MyTank() ? FText::AsNumber(MyTank()->GetAmmo()) : FText::GetEmpty(); }), 18, FSlateColor(ToonStyle::Text), 2)
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14, 0, 0, 0)
		[
			SNew(STextBlock).Font(ToonStyle::Font(22, 3)).ColorAndOpacity(FSlateColor(ToonStyle::Highlight)).Text(Warning)
			.Visibility_Lambda([Left] { return ShowIf(Left() < 0.2f); })
		];
}

TSharedRef<SWidget> UToonHudScreen::BuildVitals()
{
	return SNew(SVerticalBox)
		.Visibility_Lambda([this] { return ShowIf(MyTank() != nullptr && !ShowResults()); })
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)
			[
				ToonUI::Icon(TEXT("Health"), 58)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SToonBar).Width(400.f).Height(48.f)
					.Fraction_Lambda([this] { return MyTank() ? MyTank()->GetHealthFraction() : 0.f; })
					.Color_Lambda([this] { return MyTank() && MyTank()->GetHealthFraction() > 0.35f ? ToonStyle::Go : ToonStyle::Danger; })
				]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					ToonUI::Label(TAttribute<FText>::CreateLambda([this]
					{
						return MyTank() ? FText::AsNumber(FMath::CeilToInt32(MyTank()->GetHealth())) : FText::GetEmpty();
					}), 23, FSlateColor(ToonStyle::Text), 2)
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
		[
			BuildSupply(EToonPickupType::Fuel, LOCTEXT("NoFuel", "Find fuel!"))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)
		[
			BuildSupply(EToonPickupType::Ammo, LOCTEXT("NoAmmo", "Find ammo!"))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 12, 0)[ BuildBoost(EToonPickupType::Speed) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 12, 0)[ BuildBoost(EToonPickupType::Damage) ]
			+ SHorizontalBox::Slot().AutoWidth()[ BuildBoost(EToonPickupType::Radar) ]
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 10, 0, 0)
		[
			BuildSign(TEXT("Hill"), FText::Format(LOCTEXT("HighGround", "+{0} range downhill"), FText::AsPercent(UToonSettings::Get().HighGroundRange - 1.f)), ToonStyle::Text,
				[](const AToonTank& Tank) { return Tank.IsOnHighGround(); })
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 10, 0, 0)
		[
			BuildSign(TEXT("Disguise"), TAttribute<FText>::CreateLambda([this] { return MyTank() && MyTank()->GetAbility().IsDisguised() ? LOCTEXT("Hidden", "Hidden") : LOCTEXT("StandStill", "Stand still to hide"); }), ToonStyle::Highlight,
				[](const AToonTank& Tank) { return Tank.GetAbility().IsOn(EToonActive::Disguise); })
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 10, 0, 0)
		[
			BuildSign(TEXT("Flame"), LOCTEXT("Burning", "On fire!"), ToonStyle::Danger, [](const AToonTank& Tank) { return Tank.IsBurning(); })
		];
}

TSharedRef<SWidget> UToonHudScreen::BuildTanksLeft()
{
	const auto Count = [this](EToonTeam Team)
	{
		return ToonUI::Label(TAttribute<FText>::CreateLambda([this, Team] { return FText::AsNumber(State() ? State()->CountAlive(Team) : 0); }), 34, FSlateColor(UToonData::TeamColor(Team)), 2);
	};
	return SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SHorizontalBox)
			.Visibility_Lambda([this] { return ShowIf(State() && State()->GetMode() == EToonMode::LastTank); })
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)
			[
				ToonUI::Icon(TEXT("Tank"), 50)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				ToonUI::Label(TAttribute<FText>::CreateLambda([this]
				{
					return FText::Format(LOCTEXT("TanksLeft", "{0} left"), State() ? State()->CountAlive() : 0);
				}), 32)
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SHorizontalBox)
			.Visibility_Lambda([this] { return ShowIf(State() && State()->GetMode() == EToonMode::Teams); })
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 18, 0)[ Count(EToonTeam::Blue) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ ToonUI::Icon(TEXT("Tank"), 50) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(18, 0, 12, 0)[ Count(EToonTeam::Red) ]
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			BuildScore()
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			BuildArmsRace()
		];
}

TSharedRef<SWidget> UToonHudScreen::BuildArmsRace()
{
	const auto Me = [this]
	{
		const AToonPlayerState* Mine = Player() ? Player()->GetPlayerState<AToonPlayerState>() : nullptr;
		return Mine && Mine->IsInRound() ? Mine : nullptr;
	};
	return SNew(SHorizontalBox)
		.Visibility_Lambda([this] { return ShowIf(State() && State()->IsArmsRace()); })
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 14, 0)
		[
			ToonUI::Icon(TEXT("Tank"), 50)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			ToonUI::Label(TAttribute<FText>::CreateLambda([Me] { return Me() ? UToonData::Get().GetTank(Me()->GetTankIndex()).DisplayName : LOCTEXT("ModeArmsRace", "ARMS RACE"); }), 32)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(26, 0, 0, 0)
		[
			SNew(SBox).Visibility_Lambda([Me] { return ShowIf(Me() != nullptr); })
			[
				ToonUI::Label(TAttribute<FText>::CreateLambda([Me]
				{
					return FText::Format(LOCTEXT("ArmsRaceDone", "{0} / {1}"), Me() ? Me()->GetKills() : 0, AToonGameState::GetArmsRaceGoal());
				}), 36, FSlateColor(ToonStyle::Highlight), 2)
			]
		];
}

TSharedRef<SWidget> UToonHudScreen::BuildScore()
{
	const auto Me = [this]
	{
		const AToonPlayerState* Mine = Player() ? Player()->GetPlayerState<AToonPlayerState>() : nullptr;
		return Mine && Mine->IsInRound() ? Mine : nullptr;
	};
	const auto Left = [this]
	{
		const bool bFighting = State() && State()->GetPhase() == EToonPhase::Fighting;
		return bFighting ? FMath::CeilToInt32(State()->GetPhaseSecondsLeft()) : State() && State()->GetPhase() == EToonPhase::Countdown ? State()->GetMatchSeconds() : 0;
	};
	const auto TeamPoints = [this](EToonTeam Team)
	{
		return SNew(SBox).MinDesiredWidth(96.f).HAlign(HAlign_Center)
			.Visibility_Lambda([this] { return ShowIf(State() && State()->IsTeamMatch()); })
			[
				ToonUI::Label(TAttribute<FText>::CreateLambda([this, Team] { return FText::AsNumber(State() ? State()->GetTeamPoints(Team) : 0); }), 36, FSlateColor(UToonData::TeamColor(Team)), 2)
			];
	};
	return SNew(SHorizontalBox)
		.Visibility_Lambda([this] { return ShowIf(State() && State()->IsTimed()); })
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 14, 0)[ TeamPoints(EToonTeam::Blue) ]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			ToonUI::Label(TAttribute<FText>::CreateLambda([Left] { return FText::FromString(FString::Printf(TEXT("%d:%02d"), Left() / 60, Left() % 60)); }), 38,
				TAttribute<FSlateColor>::CreateLambda([Left] { return FSlateColor(Left() <= 10 ? ToonStyle::Danger : ToonStyle::Text); }), 2)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14, 0, 0, 0)[ TeamPoints(EToonTeam::Red) ]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(26, 0, 0, 0)
		[
			// In a team match the line below says how many of the points are your own.
			SNew(SBox).Visibility_Lambda([this, Me] { return ShowIf(Me() != nullptr && State() && !State()->IsTeamMatch()); })
			[
				ToonUI::Label(TAttribute<FText>::CreateLambda([Me]
				{
					return FText::Format(LOCTEXT("Points", "{0} {0}|plural(one=point,other=points)"), Me() ? Me()->GetPoints() : 0);
				}), 32, FSlateColor(ToonStyle::Highlight), 2)
			]
		];
}

FText UToonHudScreen::GetScoreLine() const
{
	const TArray<AToonPlayerState*> Best = State()->GetRanking();
	if (Best.IsEmpty() || State()->GetScore(*Best[0]) == 0)
	{
		return FText::GetEmpty(); // nobody leads yet
	}
	const AToonPlayerState* Me = Player() ? Player()->GetPlayerState<AToonPlayerState>() : nullptr;
	if (State()->IsTeamMatch())
	{
		if (!Me || !Me->IsInRound())
		{
			return FText::GetEmpty(); // the score above says it all
		}
		const int32 Lead = State()->GetTeamPoints(Me->GetTeam()) - State()->GetTeamPoints(Me->GetTeam() == EToonTeam::Blue ? EToonTeam::Red : EToonTeam::Blue);
		const FText Teams = Lead > 0 ? LOCTEXT("TeamLeads", "Your team is in the lead!") : Lead < 0 ? LOCTEXT("TeamBehind", "Your team is behind") : LOCTEXT("TeamsLevel", "Both teams are level");
		return FText::Format(LOCTEXT("TeamAndOwn", "{0}  You made {1} {1}|plural(one=point,other=points)"), Teams, Me->GetPoints());
	}
	if (State()->IsArmsRace() && State()->GetScore(*Best[0]) >= AToonGameState::GetArmsRaceGoal() - 1)
	{
		const bool bMine = Me && Me->IsInRound() && State()->GetPlaceByScore(*Me) == 1;
		return bMine ? LOCTEXT("LastTankMine", "One more and you win!") : FText::Format(LOCTEXT("LastTankOther", "{0} only needs one more!"), FText::FromString(Best[0]->GetPlayerName()));
	}
	const FText Leader = FText::Format(LOCTEXT("Leader", "{0} leads with {1}"), FText::FromString(Best[0]->GetPlayerName()), State()->GetScore(*Best[0]));
	if (!Me || !Me->IsInRound())
	{
		return Leader;
	}
	const int32 Place = State()->GetPlaceByScore(*Me);
	if (Place == 1)
	{
		const bool bShared = Best.Num() > 1 && State()->GetScore(*Best[1]) == State()->GetScore(*Me);
		return bShared ? LOCTEXT("SharedLead", "You share the lead") : LOCTEXT("YouLead", "You are in the lead!");
	}
	return FText::Format(LOCTEXT("PlaceAndLeader", "{0}{0}|ordinal(one=st,two=nd,few=rd,other=th) of {1}.  {2}"), Place, Best.Num(), Leader);
}

TSharedRef<SWidget> UToonHudScreen::BuildTopCenter()
{
	return SNew(SVerticalBox)
		.Visibility_Lambda([this] { return ShowIf(!ShowResults()); })
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
		[
			SNew(SBorder).BorderImage(ToonStyle::Box(ToonStyle::Ink.CopyWithNewOpacity(0.8f), 28.f)).Padding(FMargin(24, 8, 28, 8))
			[
				BuildTanksLeft()
			]
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 10, 0, 0)
		[
			SNew(STextBlock).Font(ToonStyle::Font(25, 3)).Justification(ETextJustify::Center)
			.ColorAndOpacity_Lambda([this] { return FSlateColor(State() && State()->GetSecondsUntilZone() <= 0.f ? ToonStyle::Danger : ToonStyle::Highlight); })
			.Text_Lambda([this]
			{
				if (!State() || State()->GetPhase() != EToonPhase::Fighting)
				{
					return FText::GetEmpty();
				}
				if (State()->HasRespawns())
				{
					return GetScoreLine();
				}
				const float Until = State()->GetSecondsUntilZone();
				if (Until > 10.f)
				{
					return FText::GetEmpty();
				}
				if (Until > 0.f)
				{
					return FText::Format(LOCTEXT("ZoneSoon", "The arena shrinks in {0}"), FMath::CeilToInt32(Until));
				}
				const AToonTank* Tank = MyTank();
				const bool bOutside = Tank && Tank->GetActorLocation().Size2D() > State()->GetZoneRadius();
				return bOutside ? LOCTEXT("ZoneOutside", "GET BACK INSIDE!") : LOCTEXT("ZoneNow", "The arena is shrinking");
			})
		];
}

TSharedRef<SWidget> UToonHudScreen::BuildCenterMessage()
{
	return SNew(STextBlock)
		.Font_Lambda([this] { return ToonStyle::Font(State() && State()->GetPhase() == EToonPhase::Countdown ? 170 : 96, 10); })
		.Justification(ETextJustify::Center)
		.Visibility(EVisibility::HitTestInvisible)
		.RenderTransformPivot(FVector2D(0.5, 0.5))
		.RenderTransform_Lambda([this]() -> TOptional<FSlateRenderTransform>
		{
			// Every new message lands with a little thump.
			const bool bCountdown = State() && State()->GetPhase() == EToonPhase::Countdown;
			const float Age = bCountdown ? 1.f - FMath::Frac(State()->GetPhaseSecondsLeft()) : FMath::Min3(KnockedOutAge, FightAge, NewTankAge);
			return FSlateRenderTransform(FScale2D(1.f + 0.6f * FMath::Square(FMath::Max(0.f, 1.f - Age / 0.22f))), FVector2f(0.f, bTankIsHigh ? 330.f : 0.f));
		})
		.ColorAndOpacity_Lambda([this] { return FSlateColor(KnockedOutAge < 2.f && NewTankAge >= NewTankSeconds ? ToonStyle::Danger : ToonStyle::Highlight); })
		.Text_Lambda([this]() -> FText
		{
			if (!State())
			{
				return FText::GetEmpty();
			}
			if (State()->GetPhase() == EToonPhase::Countdown)
			{
				return FText::AsNumber(FMath::Max(1, FMath::CeilToInt32(State()->GetPhaseSecondsLeft())));
			}
			if (State()->GetPhase() == EToonPhase::Fighting)
			{
				const AToonPlayerState* Me = Player() ? Player()->GetPlayerState<AToonPlayerState>() : nullptr;
				const bool bComesBack = State()->HasRespawns() && Me && Me->IsInRound();
				if (bComesBack && !Me->IsAlive() && KnockedOutAge >= 1.f)
				{
					return FText::Format(LOCTEXT("BackInFight", "BACK IN {0}"), FMath::Max(1, FMath::CeilToInt32(State()->GetSecondsUntilRespawn(*Me))));
				}
				if (KnockedOutAge < 2.f && !(bComesBack && MyTank()))
				{
					const AToonTank* Mine = Player() ? Player()->GetOwnTank() : nullptr;
					return Mine && Mine->IsCrushed() ? LOCTEXT("Crushed", "FLATTENED!") : LOCTEXT("KnockedOut", "KNOCKED OUT!");
				}
				if (MyTank() && MyTank()->IsStunned())
				{
					return LOCTEXT("Stunned", "STUNNED!");
				}
				if (MyTank() && NewTankAge < NewTankSeconds)
				{
					return FText::Format(LOCTEXT("NewTank", "{0}!"), MyTank()->GetSpec().DisplayName.ToUpper());
				}
				if (FightAge < 0.9f)
				{
					return LOCTEXT("Go", "GO!");
				}
			}
			return FText::GetEmpty();
		});
}

TSharedRef<SWidget> UToonHudScreen::BuildWatchBar()
{
	return SNew(SHorizontalBox)
		.Visibility_Lambda([this]
		{
			const bool bWatching = Player() && Player()->IsWatching() && State() && State()->GetPhase() == EToonPhase::Fighting && Player()->GetWatchedTank();
			return ShowIf(bWatching);
		})
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SToonButton).Icon(TEXT("Left")).Color(ToonStyle::Quiet).MinWidth(120.f).OnPress_Lambda([this] { if (Player()) { Player()->WatchNext(-1); } })
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(18, 0)
		[
			SNew(SBorder).BorderImage(ToonStyle::Box(ToonStyle::Ink.CopyWithNewOpacity(0.8f), 28.f)).Padding(FMargin(34, 12))
			[
				ToonUI::Label(TAttribute<FText>::CreateLambda([this]
				{
					const AToonTank* Tank = Player() ? Player()->GetWatchedTank() : nullptr;
					const APlayerState* Owner = Tank ? Tank->GetPlayerState() : nullptr;
					return Owner ? FText::Format(LOCTEXT("Watching", "Watching {0}"), FText::FromString(Owner->GetPlayerName())) : FText::GetEmpty();
				}), 30)
			]
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SToonButton).Icon(TEXT("Right")).Color(ToonStyle::Quiet).MinWidth(120.f).OnPress_Lambda([this] { if (Player()) { Player()->WatchNext(1); } })
		];
}

// ---------------------------------------------------------------------------------------------
// Results
// ---------------------------------------------------------------------------------------------

TSharedRef<SWidget> UToonHudScreen::BuildResults()
{
	const bool bHost = Player() && Player()->IsMatchHost();

	return SNew(SBox)
		.WidthOverride_Lambda([this] { return FOptionalSize(State() && State()->IsTimed() ? 1200.f : 1080.f); }) // one more column
		.Visibility_Lambda([this] { return ShowIf(ShowResults()); })
		[
			ToonUI::Panel(
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 18)
				[
					ToonUI::Label(TAttribute<FText>::CreateLambda([this]
					{
						if (!State())
						{
							return FText::GetEmpty();
						}
						if (State()->IsDraw())
						{
							return LOCTEXT("Draw", "IT'S A DRAW!");
						}
						if (State()->GetMode() == EToonMode::TeamDeathmatch)
						{
							const bool bBlue = State()->GetWinningTeam() == EToonTeam::Blue;
							const int32 Blue = State()->GetTeamPoints(EToonTeam::Blue);
							const int32 Red = State()->GetTeamPoints(EToonTeam::Red);
							return FText::Format(bBlue ? LOCTEXT("BlueWinsScore", "BLUE WINS  {0} : {1}") : LOCTEXT("RedWinsScore", "RED WINS  {0} : {1}"), bBlue ? Blue : Red, bBlue ? Red : Blue);
						}
						if (State()->IsTeamMatch())
						{
							return State()->GetWinningTeam() == EToonTeam::Blue ? LOCTEXT("BlueWins", "THE BLUE TEAM WINS!") : LOCTEXT("RedWins", "THE RED TEAM WINS!");
						}
						const TArray<AToonPlayerState*> Best = State()->GetRanking();
						if (Best.IsEmpty())
						{
							return FText::GetEmpty();
						}
						const bool bMe = Player() && Best[0] == Player()->PlayerState;
						return bMe ? LOCTEXT("Victory", "VICTORY!") : FText::Format(LOCTEXT("SomeoneWins", "{0} WINS!"), FText::FromString(Best[0]->GetPlayerName().ToUpper()));
					}), 62, FSlateColor(ToonStyle::Highlight), 6)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SAssignNew(Ranking, SVerticalBox)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 20, 0, 0)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						ToonUI::Label(TAttribute<FText>::CreateLambda([this]
						{
							return FText::Format(LOCTEXT("BackIn", "Back to the lobby in {0}"), State() ? FMath::CeilToInt32(State()->GetPhaseSecondsLeft()) : 0);
						}), 25, FSlateColor(ToonStyle::TextSoft))
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SToonButton).Text(LOCTEXT("ToLobby", "AGAIN!")).Color(ToonStyle::Go).MinWidth(280.f)
						.Visibility(bHost ? EVisibility::Visible : EVisibility::Collapsed)
						.OnPress_Lambda([this]
						{
							if (AToonGameMode* Mode = GetWorld()->GetAuthGameMode<AToonGameMode>())
							{
								Mode->ReturnToLobby();
							}
						})
					]
				],
				FMargin(44, 30))
		];
}

void UToonHudScreen::FillResults()
{
	if (!Ranking || !State())
	{
		return;
	}
	Ranking->ClearChildren();

	const auto Column = [](const FText& Text, float Width, float FontSize, const FLinearColor& Color)
	{
		return SNew(SBox).WidthOverride(Width).HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			ToonUI::Label(Text, FontSize, FSlateColor(Color))
		];
	};

	const bool bScore = State()->IsTimed();
	const float ScoreWidth = bScore ? 140.f : 0.f;
	Ranking->AddSlot().AutoHeight().Padding(20, 0, 20, 6)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f)
		+ SHorizontalBox::Slot().AutoWidth()[ Column(bScore ? LOCTEXT("HeadScore", "Points") : FText::GetEmpty(), ScoreWidth, 20, ToonStyle::TextSoft) ]
		+ SHorizontalBox::Slot().AutoWidth()[ Column(LOCTEXT("HeadTank", "Tank"), 230, 20, ToonStyle::TextSoft) ]
		+ SHorizontalBox::Slot().AutoWidth()[ Column(LOCTEXT("HeadKills", "Knock-outs"), 170, 20, ToonStyle::TextSoft) ]
		+ SHorizontalBox::Slot().AutoWidth()[ Column(LOCTEXT("HeadDamage", "Damage"), 140, 20, ToonStyle::TextSoft) ]
	];

	const TArray<AToonPlayerState*> Everyone = State()->GetRanking();
	const bool bTeams = State()->IsTeamMatch();
	const bool bMany = Everyone.Num() > 8; // rows get a little lower, so ten still fit on every phone
	for (const AToonPlayerState* Someone : Everyone)
	{
		const bool bMe = Player() && Someone == Player()->PlayerState;
		const bool bFirst = Someone->GetPlacement() == 1;
		const FLinearColor TextColor = bMe ? ToonStyle::Highlight : ToonStyle::Text;
		const FLinearColor TeamColor = UToonData::TeamColor(Someone->GetTeam());
		const FLinearColor RowColor = bTeams ? FMath::Lerp(ToonStyle::Panel, TeamColor, bFirst ? 0.32f : 0.14f) : bFirst ? FLinearColor(FColor(86, 92, 78)) : ToonStyle::PanelRaised;

		// In a team match the crown says who won. A number would say nothing.
		const TSharedRef<SWidget> Place = bFirst ? ToonUI::Icon(TEXT("Crown"), 42) : bTeams ? SNullWidget::NullWidget : ToonUI::Label(FText::AsNumber(Someone->GetPlacement()), 28, FSlateColor(ToonStyle::TextSoft));

		Ranking->AddSlot().AutoHeight().Padding(0, 0, 0, bMany ? 5.f : 7.f)
		[
			SNew(SBorder).BorderImage(ToonStyle::Box(RowColor, 18.f)).Padding(FMargin(20, bMany ? 3.f : 7.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).WidthOverride(56.f).HeightOverride(44.f).HAlign(HAlign_Left).VAlign(VAlign_Center)[ Place ]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 16, 0)
				[
					SNew(SBox).WidthOverride(32.f).HeightOverride(32.f)
					[
						SNew(SImage).Image(ToonStyle::Circle(UToonData::PlayerColor(Someone->GetColorIndex()), 4.f))
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					ToonUI::Label(FText::FromString(Someone->GetPlayerName()), 28, FSlateColor(TextColor))
				]
				+ SHorizontalBox::Slot().AutoWidth()[ Column(bScore ? FText::AsNumber(Someone->GetPoints()) : FText::GetEmpty(), ScoreWidth, 30, TextColor) ]
				+ SHorizontalBox::Slot().AutoWidth()[ Column(UToonData::Get().GetTank(Someone->GetTankIndex()).DisplayName, 230, 23, ToonStyle::TextSoft) ]
				+ SHorizontalBox::Slot().AutoWidth()[ Column(FText::AsNumber(Someone->GetKills()), 170, 28, TextColor) ]
				+ SHorizontalBox::Slot().AutoWidth()[ Column(FText::AsNumber(Someone->GetDamageDealt()), 140, 28, TextColor) ]
			]
		];
	}
}

// ---------------------------------------------------------------------------------------------
// Events
// ---------------------------------------------------------------------------------------------

void UToonHudScreen::HandleStateChanged()
{
	// Damage and kills can arrive just after the round has ended.
	if (ShowResults() && bResultsFilled && Ranking && State() && Ranking->NumSlots() != State()->GetRanking().Num() + 1)
	{
		FillResults();
	}
}

void UToonHudScreen::HandleKill(const FToonKill& Kill)
{
	if (!Feed)
	{
		return;
	}
	if (Feed->NumSlots() >= FeedLines)
	{
		Feed->RemoveSlot(Feed->GetChildren()->GetChildAt(0));
		FeedAges.RemoveAt(0);
	}

	const auto NameColor = [](EToonTeam Team, uint8 Color)
	{
		return FSlateColor(Team != EToonTeam::None ? UToonData::TeamColor(Team) : UToonData::PlayerColor(Color));
	};
	const TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
	if (!Kill.Killer.IsEmpty())
	{
		Line->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[
			ToonUI::Label(FText::FromString(Kill.Killer), 23, NameColor(Kill.KillerTeam, Kill.KillerColor))
		];
	}
	static const TCHAR* Icons[] = { TEXT("Fire"), TEXT("Crush"), TEXT("Charge"), TEXT("Mine"), TEXT("Flame"), TEXT("Artillery"), TEXT("Skull") }; // like EToonWeapon
	Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0)
	[
		ToonUI::Icon(Kill.Killer.IsEmpty() ? TEXT("Skull") : Icons[FMath::Min(int32(Kill.Weapon), int32(UE_ARRAY_COUNT(Icons)) - 1)], 36)
	];
	Line->AddSlot().AutoWidth().VAlign(VAlign_Center)
	[
		ToonUI::Label(FText::FromString(Kill.Victim), 23, NameColor(Kill.VictimTeam, Kill.VictimColor))
	];

	Feed->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0, 0, 0, 8)
	[
		SNew(SBorder).BorderImage(ToonStyle::Box(ToonStyle::Ink.CopyWithNewOpacity(0.8f), 20.f)).Padding(FMargin(20, 7))
		[
			Line
		]
	];
	FeedAges.Add(0.f);
}

#undef LOCTEXT_NAMESPACE
