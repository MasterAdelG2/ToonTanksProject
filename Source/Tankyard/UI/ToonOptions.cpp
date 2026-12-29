#include "UI/ToonOptions.h"

#include "Core/ToonGameInstance.h"
#include "Core/ToonSaveGame.h"
#include "UI/ToonWidgets.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

#define LOCTEXT_NAMESPACE "Toon"

void SToonOptions::Construct(const FArguments& InArgs)
{
	Game = InArgs._Game;

	const auto Edit = [this](TFunction<void(UToonSaveGame&)> Change)
	{
		if (UToonGameInstance* Instance = Game.Get())
		{
			Change(Instance->EditProfile());
			Instance->ApplyVolume();
			Instance->SaveProfile();
		}
	};
	const auto Read = [this]() -> const UToonSaveGame&
	{
		return Game.IsValid() ? Game->GetProfile() : *GetDefault<UToonSaveGame>();
	};
	const auto Percent = [](float Value) { return FText::AsPercent(Value); };

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
		[
			Stepper(LOCTEXT("Volume", "Sound"),
				[Read, Percent] { return Percent(Read().Volume); },
				[Edit](int32 Step) { Edit([Step](UToonSaveGame& Profile) { Profile.Volume = FMath::Clamp(FMath::RoundToFloat(Profile.Volume * 10.f + Step) / 10.f, 0.f, 1.f); }); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
		[
			Toggle(LOCTEXT("Aiming", "Aiming"),
				[Read] { return !Read().bAimButtons; },
				[Edit] { Edit([](UToonSaveGame& Profile) { Profile.bAimButtons = !Profile.bAimButtons; }); },
				LOCTEXT("AimStick", "STICK"), LOCTEXT("AimButtons", "BUTTONS"))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
		[
			Toggle(LOCTEXT("TurnBar", "Turn bar in FPS view"),
				[Read] { return Read().bTurnBar; },
				[Edit] { Edit([](UToonSaveGame& Profile) { Profile.bTurnBar = !Profile.bTurnBar; }); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
		[
			// Only the stick says where the gun should go, so only the stick can be helped. The buttons have a speed instead.
			SNew(SBox).Visibility_Lambda([Read] { return Read().bAimButtons ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible; })
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
				[
					Stepper(LOCTEXT("AimStickSize", "Aim stick size"),
						[Read, Percent] { return Percent(Read().AimStickSize); },
						[Edit](int32 Step) { Edit([Step](UToonSaveGame& Profile) { Profile.AimStickSize = FMath::Clamp(FMath::RoundToFloat(Profile.AimStickSize * 10.f + Step) / 10.f, 0.6f, 1.3f); }); })
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
				[
					Stepper(LOCTEXT("AimSensitivity", "Aim sensitivity"),
						[Read, Percent] { return Percent(Read().AimSensitivity); },
						[Edit](int32 Step) { Edit([Step](UToonSaveGame& Profile) { Profile.AimSensitivity = FMath::Clamp(FMath::RoundToFloat(Profile.AimSensitivity * 10.f + Step) / 10.f, 0.4f, 1.f); }); })
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					Toggle(LOCTEXT("AimHelp", "Aim help"),
						[Read] { return Read().bAimHelp; },
						[Edit] { Edit([](UToonSaveGame& Profile) { Profile.bAimHelp = !Profile.bAimHelp; }); })
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
		[
			SNew(SBox).Visibility_Lambda([Read] { return Read().bAimButtons ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
			[
			Stepper(LOCTEXT("GunSpeed", "Gun turning speed"),
				[Read, Percent] { return Percent(Read().GunSensitivity); },
				[Edit](int32 Step) { Edit([Step](UToonSaveGame& Profile) { Profile.GunSensitivity = FMath::Clamp(FMath::RoundToFloat(Profile.GunSensitivity * 10.f + Step) / 10.f, 0.4f, 1.f); }); })
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
		[
			Toggle(LOCTEXT("LeftHanded", "Joystick on the right"),
				[Read] { return Read().bLeftHanded; },
				[Edit] { Edit([](UToonSaveGame& Profile) { Profile.bLeftHanded = !Profile.bLeftHanded; }); })
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			Toggle(LOCTEXT("CameraShake", "Camera shake"),
				[Read] { return Read().bCameraShake; },
				[Edit] { Edit([](UToonSaveGame& Profile) { Profile.bCameraShake = !Profile.bCameraShake; }); })
		]
	];
}

TSharedRef<SWidget> SToonOptions::Stepper(const FText& Name, TFunction<FText()> Value, TFunction<void(int32)> Step)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			ToonUI::Label(Name, 27)
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SToonButton).Text(INVTEXT("\u2212")).Color(ToonStyle::Quiet).MinWidth(96.f).Height(88.f).OnPress_Lambda([Step] { Step(-1); })
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(140.f).HAlign(HAlign_Center)
			[
				ToonUI::Label(TAttribute<FText>::CreateLambda(Value), 27, FSlateColor(ToonStyle::Highlight))
			]
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SToonButton).Text(INVTEXT("+")).Color(ToonStyle::Quiet).MinWidth(96.f).Height(88.f).OnPress_Lambda([Step] { Step(1); })
		];
}

TSharedRef<SWidget> SToonOptions::Toggle(const FText& Name, TFunction<bool()> Value, TFunction<void()> Flip, const FText& Yes, const FText& No)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			ToonUI::Label(Name, 27)
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SToonButton)
			.Text_Lambda([Value, Yes, No] { return Value() ? Yes : No; })
			.Color_Lambda([Value] { return Value() ? ToonStyle::Go : ToonStyle::Quiet; })
			.MinWidth(220.f).Height(88.f)
			.OnPress_Lambda([Flip] { Flip(); })
		];
}

#undef LOCTEXT_NAMESPACE
