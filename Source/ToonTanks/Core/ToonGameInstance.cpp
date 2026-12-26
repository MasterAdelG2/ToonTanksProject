#include "Core/ToonGameInstance.h"

#include "AudioDevice.h"
#include "Core/ToonData.h"
#include "Core/ToonSaveGame.h"
#include "Core/ToonTypes.h"
#include "Engine/Engine.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "Game/ToonGameState.h"
#include "Game/ToonPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"
#include "MoviePlayer.h"
#include "ToonTanks.h"
#include "UI/ToonStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#if PLATFORM_ANDROID
#include "Android/AndroidJavaEnv.h"
#include "Android/AndroidPlatformMisc.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonGameInstance)

#define LOCTEXT_NAMESPACE "Toon"

namespace
{
	const FString ProfileSlot = TEXT("ToonTanksProfile");

#if PLATFORM_ANDROID
	/** The name from the phone's settings, under "About phone". */
	FString ReadAndroidDeviceName()
	{
		FString Name;
		JNIEnv* Env = AndroidJavaEnv::GetJavaEnv();
		const jobject Activity = AndroidJavaEnv::GetGameActivityThis();
		if (Env && Activity)
		{
			Env->PushLocalFrame(16);
			const jclass Settings = Env->FindClass("android/provider/Settings$Global");
			const jmethodID GetResolver = Env->GetMethodID(Env->GetObjectClass(Activity), "getContentResolver", "()Landroid/content/ContentResolver;");
			const jmethodID GetString = Settings ? Env->GetStaticMethodID(Settings, "getString", "(Landroid/content/ContentResolver;Ljava/lang/String;)Ljava/lang/String;") : nullptr;
			if (GetResolver && GetString)
			{
				const jobject Resolver = Env->CallObjectMethod(Activity, GetResolver);
				const jstring Value = static_cast<jstring>(Env->CallStaticObjectMethod(Settings, GetString, Resolver, Env->NewStringUTF("device_name")));
				if (!Env->ExceptionCheck() && Value)
				{
					Name = FJavaHelper::FStringFromParam(Env, Value);
				}
			}
			if (Env->ExceptionCheck())
			{
				Env->ExceptionClear();
			}
			Env->PopLocalFrame(nullptr);
		}
		return Name.TrimStartAndEnd().IsEmpty() ? FAndroidMisc::GetDeviceModel() : Name;
	}
#endif
}

void UToonGameInstance::Init()
{
	Super::Init();

	EditProfile();
	ApplyVolume();

	if (GEngine)
	{
		GEngine->OnNetworkFailure().AddUObject(this, &UToonGameInstance::HandleNetworkFailure);
		GEngine->OnTravelFailure().AddUObject(this, &UToonGameInstance::HandleTravelFailure);
	}
	FCoreUObjectDelegates::PreLoadMap.AddUObject(this, &UToonGameInstance::ShowLoadingScreen);
}

void UToonGameInstance::Shutdown()
{
	if (GEngine)
	{
		GEngine->OnNetworkFailure().RemoveAll(this);
		GEngine->OnTravelFailure().RemoveAll(this);
	}
	FCoreUObjectDelegates::PreLoadMap.RemoveAll(this);
	Super::Shutdown();
}

const UToonSaveGame& UToonGameInstance::GetProfile() const
{
	return Profile ? *Profile : *GetDefault<UToonSaveGame>();
}

UToonSaveGame& UToonGameInstance::EditProfile()
{
	if (!Profile)
	{
		// The automated tests start with an empty one, so they do not depend on what this player likes.
		Profile = GIsAutomationTesting ? nullptr : Cast<UToonSaveGame>(UGameplayStatics::LoadGameFromSlot(ProfileSlot, 0));
		if (!Profile)
		{
			Profile = NewObject<UToonSaveGame>(this);
		}
		Profile->GunSensitivity = FMath::Clamp(Profile->GunSensitivity, 0.4f, 1.f); // an older version allowed more
#if !UE_BUILD_SHIPPING
		// -ToonProfile=Name keeps several copies on one PC apart while testing.
		FString TestName;
		if (FParse::Value(FCommandLine::Get(), TEXT("ToonProfile="), TestName))
		{
			Profile->PlayerName = CleanName(TestName);
		}
#endif
	}
	return *Profile;
}

void UToonGameInstance::SaveProfile()
{
#if !UE_BUILD_SHIPPING
	if (GIsAutomationTesting || FParse::Param(FCommandLine::Get(), TEXT("ToonNoSave")))
	{
		return;
	}
#endif
	// At once and not in the background: players change something and swipe the game away.
	if (!UGameplayStatics::SaveGameToSlot(&EditProfile(), ProfileSlot, 0))
	{
		UE_LOG(LogToon, Error, TEXT("The profile could not be saved in %s"), *FPaths::ProjectSavedDir());
	}
}

bool UToonGameInstance::HasChosenName() const
{
	return !GetProfile().PlayerName.IsEmpty();
}

FString UToonGameInstance::GetPlayerName() const
{
	const FString Name = HasChosenName() ? GetProfile().PlayerName : GetDeviceName();
	return Name.IsEmpty() ? FString(TEXT("Player")) : Name;
}

FString UToonGameInstance::GetDeviceName()
{
#if PLATFORM_ANDROID
	return ShortenName(ReadAndroidDeviceName());
#else
	return FString();
#endif
}

FString UToonGameInstance::ShortenName(const FString& Long)
{
	const FString Whole = Long.TrimStartAndEnd();
	if (Whole.IsEmpty())
	{
		return FString();
	}
	// "Redmi Note 13 Pro" becomes "Redmi Note 13": better a word less than half a word.
	FString Short = CleanName(Whole);
	int32 Space = INDEX_NONE;
	if (Whole.Len() > Short.Len() && !FChar::IsWhitespace(Whole[Short.Len()]) && Short.FindLastChar(TEXT(' '), Space) && Space >= 4)
	{
		Short.LeftInline(Space);
	}
	return Short;
}

void UToonGameInstance::SetPlayerName(const FString& NewName)
{
	EditProfile().PlayerName = CleanName(NewName);
	SaveProfile();
}

int32 UToonGameInstance::GetTankIndex() const
{
	return GetProfile().TankIndex;
}

void UToonGameInstance::SetTankIndex(int32 NewIndex)
{
	if (GetProfile().TankIndex != NewIndex)
	{
		EditProfile().TankIndex = NewIndex;
		SaveProfile();
	}
}

void UToonGameInstance::ApplyVolume()
{
	if (GEngine)
	{
		if (FAudioDeviceHandle Device = GEngine->GetMainAudioDevice())
		{
			Device->SetTransientPrimaryVolume(FMath::Clamp(GetProfile().Volume, 0.f, 1.f));
		}
	}
}

FString UToonGameInstance::CleanName(const FString& Raw)
{
	FString Clean;
	bool bLastWasSpace = true; // drops leading spaces
	for (const TCHAR Char : Raw)
	{
		const bool bSpace = FChar::IsWhitespace(Char);
		if (FChar::IsControl(Char) || (bSpace && bLastWasSpace))
		{
			continue;
		}
		Clean.AppendChar(bSpace ? TEXT(' ') : Char);
		bLastWasSpace = bSpace;
	}

	Clean = Clean.Left(ToonRules::MaxNameLength).TrimEnd();
	return Clean.IsEmpty() ? FString(TEXT("Player")) : Clean;
}

FText UToonGameInstance::TakeNotice()
{
	const FText Result = Notice;
	Notice = FText::GetEmpty();
	return Result;
}

void UToonGameInstance::HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString)
{
	if (World && World->GetGameInstance() != this)
	{
		return; // another PIE client
	}

	UE_LOG(LogToon, Warning, TEXT("Network failure %s: %s"), ENetworkFailure::ToString(FailureType), *ErrorString);

	// The host also gets this when one of its players drops out. That is not the end of the match.
	const bool bIsHost = NetDriver && NetDriver->IsServer();
	if (bIsHost && FailureType != ENetworkFailure::NetDriverListenFailure)
	{
		return;
	}

	switch (FailureType)
	{
	case ENetworkFailure::NetDriverListenFailure:
	case ENetworkFailure::NetDriverCreateFailure:
		SetNotice(LOCTEXT("HostFailed", "Could not start a match on this device. Check your connection and try again."));
		break;
	case ENetworkFailure::PendingConnectionFailure:
		// The game mode's refusal ("The match is full") arrives here, ready to show.
		SetNotice(ErrorString.IsEmpty() ? LOCTEXT("JoinFailed", "Could not join that match.") : FText::FromString(ErrorString));
		break;
	case ENetworkFailure::OutdatedClient:
	case ENetworkFailure::OutdatedServer:
	case ENetworkFailure::NetGuidMismatch:
	case ENetworkFailure::NetChecksumMismatch:
		SetNotice(LOCTEXT("VersionMismatch", "That match runs a different version of the game."));
		break;
	default:
		SetNotice(IsWonWithoutHost(World)
			? LOCTEXT("HostGoneWon", "YOU WIN! The other player has left the match.")
			: LOCTEXT("HostGone", "The connection to the host was lost."));
		break;
	}
}

bool UToonGameInstance::IsWonWithoutHost(const UWorld* World)
{
	// Without the host there is no match and no end screen any more. But whoever fought only against the host has won.
	const AToonGameState* State = World ? World->GetGameState<AToonGameState>() : nullptr;
	const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
	const AToonPlayerState* Me = Player ? Player->GetPlayerState<AToonPlayerState>() : nullptr;
	if (!State || State->GetPhase() != EToonPhase::Fighting || !Me || !Me->IsAlive())
	{
		return false;
	}
	const ENetworkConnectionType Connection = FPlatformMisc::GetNetworkConnectionType();
	if (Connection == ENetworkConnectionType::None || Connection == ENetworkConnectionType::AirplaneMode)
	{
		return false; // it was this phone that dropped out
	}
	bool bHostWasLast = false;
	for (const AToonPlayerState* Someone : State->GetPlayers())
	{
		const bool bEnemy = Someone != Me && Someone->IsAlive() && (!State->IsTeamMatch() || Someone->GetTeam() != Me->GetTeam());
		if (bEnemy && !Someone->IsMatchHost())
		{
			return false;
		}
		bHostWasLast |= bEnemy;
	}
	return bHostWasLast;
}

void UToonGameInstance::HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString)
{
	if (World && World->GetGameInstance() != this)
	{
		return;
	}
	UE_LOG(LogToon, Warning, TEXT("Travel failure %s: %s"), ETravelFailure::ToString(FailureType), *ErrorString);
	if (Notice.IsEmpty())
	{
		SetNotice(LOCTEXT("TravelFailed", "Could not open that match."));
	}
}

void UToonGameInstance::ShowLoadingScreen(const FString& MapName)
{
	if (IsRunningDedicatedServer() || !IsMoviePlayerEnabled())
	{
		return;
	}

	FLoadingScreenAttributes Screen;
	Screen.bAutoCompleteWhenLoadingCompletes = true;
	Screen.WidgetLoadingScreen = MakeLoadingScreen();
#if PLATFORM_DESKTOP
	// Not just a flash when the game starts. On phones the start picture covers this moment, so waiting would only cost time.
	Screen.MinimumLoadingScreenDisplayTime = bStarting ? 1.2f : -1.f;
#endif
	bStarting = false;
	GetMoviePlayer()->SetupLoadingScreen(Screen);
}

TSharedRef<SWidget> UToonGameInstance::MakeLoadingScreen()
{
	// Another thread draws this while the map loads. It cannot load anything, so everything is ready before it starts, and
	// UToonData keeps the pictures in memory.
	UToonData& Data = UToonData::Get();

	const TSharedRef<SWidget> RollingWheel = SNew(SImage)
		.Image(Data.BrandPicture(TEXT("Wheel")))
		.RenderTransformPivot(FVector2D(0.5, 0.5))
		.RenderTransform_Lambda([]() -> TOptional<FSlateRenderTransform>
		{
			return FSlateRenderTransform(FQuat2D(float(FMath::Fmod(FPlatformTime::Seconds() * 3.6, UE_DOUBLE_TWO_PI))));
		});

	const TSharedRef<SWidget> Front = SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0, 60, 0, 0)
		[
			SNew(SBox).WidthOverride(880.f).HeightOverride(458.f)
			[
				SNew(SImage).Image(Data.BrandPicture(TEXT("Logo")))
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0, 0, 0, 52)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 22, 0)
			[
				SNew(SBox).WidthOverride(74.f).HeightOverride(74.f)
				[
					RollingWheel
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(LOCTEXT("Loading", "ROLLING OUT...")).Font(ToonStyle::Font(44, 7)).ColorAndOpacity(ToonStyle::Highlight)
			]
		];

	// At the first start the scale of the screen is not known yet. So the picture covers the screen, and everything in
	// front of it is laid out for 1080 lines and scaled to the height.
	return SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SScaleBox).Stretch(EStretch::ScaleToFill)
			[
				SNew(SImage).Image(Data.BrandPicture(TEXT("Title")))
			]
		]
		+ SOverlay::Slot()
		[
			SNew(SScaleBox).Stretch(EStretch::ScaleToFitY)
			[
				SNew(SBox).HeightOverride(1080.f)
				[
					Front
				]
			]
		];
}

#undef LOCTEXT_NAMESPACE
