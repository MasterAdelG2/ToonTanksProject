#include "Online/ToonSessionSubsystem.h"

#include "Core/ToonGameInstance.h"
#include "Core/ToonSaveGame.h"
#include "Core/ToonSettings.h"
#include "Engine/GameEngine.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "IPAddress.h"
#include "Interfaces/IPv4/IPv4Address.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Online/Auth.h"
#include "Online/Lobbies.h"
#include "Online/OnlineAsyncOpHandle.h"
#include "Online/OnlineError.h"
#include "Online/OnlineErrorDefinitions.h"
#include "Online/OnlineResult.h"
#include "Online/OnlineServices.h"
#include "Online/OnlineServicesEngineUtils.h"
#include "Tankyard.h"

#if WITH_EOS_SDK
#include "EOSShared.h"
#include "IEOSSDKManager.h"
#include "eos_connect.h"
#include "eos_sdk.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonSessionSubsystem)

#define LOCTEXT_NAMESPACE "Toon"

namespace
{
	// Declared under [OnlineServices.Lobbies] in DefaultEngine.ini.
	const FName LobbySchema = TEXT("ToonMatch");
	const FName AttrVersion = TEXT("ToonVersion");
	const FName AttrHost = TEXT("ToonHost");
	const FName AttrArena = TEXT("ToonArena");
	const FName AttrPlayers = TEXT("ToonPlayers");
	const FName AttrFighting = TEXT("ToonFighting");
	const FName LocalLobbyName = TEXT("ToonMatch");

	constexpr double LobbyUpdateInterval = 3.0;

	constexpr double LobbyCheckInterval = 30.0;
	constexpr double LobbyRecheckInterval = 5.0;
	constexpr double LobbyRetryInterval = 10.0;

	// Epic allows 30 searches per minute.
	constexpr double SearchInterval = 7.0;

	// Epic says about ten minutes in advance that a sign-in is going to end, so there is time for several tries.
	constexpr double RenewRetryInterval = 30.0;

#if WITH_EDITOR
	/**
	 * Play In Editor runs on the engine object of the editor, and that one connects by plain IP only. For an online match it borrows the
	 * net driver of the game. Afterwards it gets its own back, because the editor's "Play As Listen Server" needs that one.
	 */
	void BorrowGameNetDriver(bool bBorrow)
	{
		static FName Own;
		if (!GIsEditor || !GEngine || bBorrow != Own.IsNone())
		{
			return;
		}
		const auto IsGameDriver = [](const FNetDriverDefinition& Definition) { return Definition.DefName == NAME_GameNetDriver; };
		FNetDriverDefinition* Here = GEngine->NetDriverDefinitions.FindByPredicate(IsGameDriver);
		const FNetDriverDefinition* InGame = GetDefault<UGameEngine>()->NetDriverDefinitions.FindByPredicate(IsGameDriver);
		if (Here && InGame)
		{
			const FName Before = Here->DriverClassName;
			Here->DriverClassName = bBorrow ? InGame->DriverClassName : Own;
			Own = bBorrow ? Before : NAME_None;
		}
	}
#endif

	UE::Online::FAuthLogin::Params DeviceLogin()
	{
		using namespace UE::Online;

		FAuthLogin::Params Params;
		Params.PlatformUserId = FPlatformMisc::GetPlatformUserForUserIndex(0);
		Params.CredentialsType = LoginCredentialsType::ExternalAuth;
		Params.CredentialsToken.Emplace<FExternalAuthToken>(FExternalAuthToken{ ExternalLoginType::DeviceIdAccessToken, FString() });
		return Params;
	}

	bool HasOnlineKeys()
	{
		FString ConfigName;
		if (!GConfig->GetString(TEXT("EOSSDK"), TEXT("DefaultPlatformConfigName"), ConfigName, GEngineIni) || ConfigName.IsEmpty())
		{
			return false;
		}
		const FString Section = TEXT("EOSSDK.Platform.") + ConfigName;
		for (const TCHAR* Key : { TEXT("ProductId"), TEXT("SandboxId"), TEXT("DeploymentId"), TEXT("ClientId"), TEXT("ClientSecret") })
		{
			FString Value;
			if (!GConfig->GetString(*Section, Key, Value, GEngineIni) || Value.TrimStartAndEnd().IsEmpty())
			{
				return false;
			}
		}
		return true;
	}

	UE::Online::IOnlineServicesPtr GetEpicServices(const UWorld* World)
	{
		return UE::Online::GetServices(World, UE::Online::EOnlineServices::Epic);
	}
}

void UToonSessionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	OnlineState = HasOnlineKeys() ? EToonOnlineState::SignedOut : EToonOnlineState::NotConfigured;
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UToonSessionSubsystem::Tick));
}

void UToonSessionSubsystem::Deinitialize()
{
	FTSTicker::RemoveTicker(TickHandle);
	bWatchingMatches = false;
	Beacon.StopHosting();
	Beacon.StopSearching();
	LeaveLobby();
#if WITH_EDITOR
	BorrowGameNetDriver(false);
#endif
	Super::Deinitialize();
}

bool UToonSessionSubsystem::Tick(float DeltaTime)
{
	const double Now = FPlatformTime::Seconds();
	if (Beacon.Tick(Now))
	{
		OnChanged.Broadcast();
	}
	if (bLobbyDirty && Now >= NextLobbyUpdate)
	{
		UpdateLobby();
	}
	if (ReopenAt > 0. && Now >= ReopenAt)
	{
		ReopenAt = 0.;
		if (IsHostingOnline() && !LobbyId.IsValid())
		{
			CreateLobby();
		}
	}
	if (LobbyId.IsValid() && Now >= NextLobbyCheck && IsHostingOnline())
	{
		CheckLobby();
	}
	if (bWatchingMatches && Now >= NextSearch && MatchKind == EToonMatchKind::None && !IsBusy() && !bRefreshing)
	{
		if (OnlineState == EToonOnlineState::Ready)
		{
			FindMatches(true);
		}
		else if (OnlineState == EToonOnlineState::SignedOut)
		{
			RefreshOnline();
		}
	}
	if (RenewAgainAt > 0. && Now >= RenewAgainAt)
	{
		RenewSignIn();
	}
	return true;
}

// ---------------------------------------------------------------------------------------------
// Any match
// ---------------------------------------------------------------------------------------------

void UToonSessionSubsystem::OpenBattleMap(const FString& Options)
{
	Beacon.StopSearching();
	UGameplayStatics::OpenLevelBySoftObjectPtr(this, UToonSettings::Get().BattleMap, true, Options);
}

void UToonSessionSubsystem::StartPractice(int32 Bots)
{
	MatchKind = EToonMatchKind::Practice;
	OpenBattleMap(FString::Printf(TEXT("Bots=%d"), Bots));
}

void UToonSessionSubsystem::LeaveMatch(const FText& Notice)
{
	if (UToonGameInstance* GameInstance = Cast<UToonGameInstance>(GetGameInstance()); GameInstance && !Notice.IsEmpty())
	{
		GameInstance->SetNotice(Notice);
	}
	HandleReturnedToMenu();
	UGameplayStatics::OpenLevelBySoftObjectPtr(this, UToonSettings::Get().MenuMap);
}

void UToonSessionSubsystem::HandleReturnedToMenu()
{
	MatchKind = EToonMatchKind::None;
	HostPort = 0;
	bJoining = false;
	JoinAfterSearch.Reset();
	++JoinAttempt;
	bLobbyDirty = false;
	bLobbyWasOpen = false;
	ReopenAt = 0.;
	Beacon.StopHosting();
	LeaveLobby();
}

void UToonSessionSubsystem::PublishMatch(int32 Players, int32 MaxPlayers, bool bFighting, const FString& ArenaName)
{
	const UWorld* World = GetWorld();
	if (!World || World->GetNetMode() != NM_ListenServer)
	{
		return;
	}

	const UToonGameInstance* GameInstance = Cast<UToonGameInstance>(GetGameInstance());
	Published.HostName = GameInstance ? GameInstance->GetPlayerName() : TEXT("Host");
	Published.ArenaName = ArenaName;
	Published.Players = Players;
	Published.MaxPlayers = MaxPlayers;
	Published.bFighting = bFighting;

	if (MatchKind == EToonMatchKind::Online)
	{
		if (LobbyId.IsValid())
		{
			bLobbyDirty = true;
		}
		else if (!bLobbyWasOpen)
		{
			// The host is listening by now, so it is safe to let others find the match.
			CreateLobby();
		}
		return;
	}

	// Also covers "Play As Listen Server" in the editor, which skips the menu.
	MatchKind = EToonMatchKind::Lan;
	UNetDriver* Driver = World->GetNetDriver();
	const TSharedPtr<const FInternetAddr> LocalAddress = Driver ? Driver->GetLocalAddr() : nullptr;
	HostPort = LocalAddress.IsValid() && LocalAddress->GetPort() > 0 ? LocalAddress->GetPort() : World->URL.Port;

	Beacon.Advert.GamePort = uint16(HostPort);
	Beacon.Advert.HostName = Published.HostName;
	Beacon.Advert.ArenaName = ArenaName;
	Beacon.Advert.Players = uint8(Players);
	Beacon.Advert.MaxPlayers = uint8(MaxPlayers);
	Beacon.Advert.bFighting = bFighting;
	if (!Beacon.IsHosting())
	{
		Beacon.StartHosting(UToonSettings::Get().LanDiscoveryPort);
	}
}

void UToonSessionSubsystem::SendNow()
{
	UNetDriver* Driver = GetWorld() ? GetWorld()->GetNetDriver() : nullptr;
	if (!Driver)
	{
		return;
	}
	if (Driver->ServerConnection)
	{
		Driver->ServerConnection->FlushNet();
	}
	for (UNetConnection* Client : Driver->ClientConnections)
	{
		Client->FlushNet();
	}
#if WITH_EOS_SDK
	if (IEOSSDKManager* Manager = MatchKind == EToonMatchKind::Online ? IEOSSDKManager::Get() : nullptr)
	{
		for (const IEOSPlatformHandlePtr& Platform : Manager->GetActivePlatforms())
		{
			EOS_Platform_Tick(*Platform);
		}
	}
#endif
}

FString UToonSessionSubsystem::GetHostAddress() const
{
	if (MatchKind != EToonMatchKind::Lan || HostPort == 0)
	{
		return FString();
	}
	const TArray<FString> Addresses = FToonLanBeacon::GetLocalAddresses();
	if (Addresses.IsEmpty())
	{
		return FString();
	}
	return HostPort == 7777 ? Addresses[0] : FString::Printf(TEXT("%s:%d"), *Addresses[0], HostPort);
}

// ---------------------------------------------------------------------------------------------
// LAN
// ---------------------------------------------------------------------------------------------

void UToonSessionSubsystem::HostLan()
{
	MatchKind = EToonMatchKind::Lan;
	// bIsLanMatch makes the EOS net driver use a normal IP socket.
	OpenBattleMap(TEXT("listen?bIsLanMatch=1"));
}

void UToonSessionSubsystem::SetLanSearch(bool bActive)
{
	if (bActive)
	{
		Beacon.StartSearching(UToonSettings::Get().LanDiscoveryPort);
	}
	else
	{
		Beacon.StopSearching();
	}
	OnChanged.Broadcast();
}

void UToonSessionSubsystem::RefreshLan()
{
	Beacon.Refresh();
}

bool UToonSessionSubsystem::JoinAddress(const FString& Address)
{
	FString Ip = Address.TrimStartAndEnd();
	FString Port;
	Address.TrimStartAndEnd().Split(TEXT(":"), &Ip, &Port);

	FIPv4Address Parsed;
	if (!FIPv4Address::Parse(Ip, Parsed) || (!Port.IsEmpty() && (!Port.IsNumeric() || FCString::Atoi(*Port) <= 0 || FCString::Atoi(*Port) > 65535)))
	{
		return false;
	}

	APlayerController* Player = GetGameInstance()->GetFirstLocalPlayerController();
	if (!Player)
	{
		return false;
	}

	MatchKind = EToonMatchKind::Lan;
	Beacon.StopSearching();
	Player->ClientTravel(Port.IsEmpty() ? Parsed.ToString() : FString::Printf(TEXT("%s:%s"), *Parsed.ToString(), *Port), TRAVEL_Absolute);
	return true;
}

// ---------------------------------------------------------------------------------------------
// Online
// ---------------------------------------------------------------------------------------------

void UToonSessionSubsystem::SetOnlineState(EToonOnlineState NewState, const FText& Message)
{
	OnlineState = NewState;
	OnlineMessage = Message;
	if (NewState == EToonOnlineState::Failed)
	{
		bHostAfterSignIn = false;
		bRefreshAfterSignIn = false;
	}
	OnChanged.Broadcast();
}

FText UToonSessionSubsystem::GetOnlineStatusText() const
{
	switch (OnlineState)
	{
	case EToonOnlineState::NotConfigured:
		return LOCTEXT("OnlineNotConfigured", "Online play is not set up in this build yet. Local Wi-Fi works without it.");
	case EToonOnlineState::SignedOut:
		return LOCTEXT("OnlineSignedOut", "Not connected");
	case EToonOnlineState::SigningIn:
		return LOCTEXT("OnlineSigningIn", "Connecting...");
	case EToonOnlineState::Failed:
		return OnlineMessage;
	default:
		if (!OnlineMessage.IsEmpty())
		{
			return OnlineMessage;
		}
		return bJoining ? LOCTEXT("OnlineJoining", "Joining...") : bSearching ? LOCTEXT("OnlineSearching", "Looking for matches...") : LOCTEXT("OnlineReady", "Connected");
	}
}

void UToonSessionSubsystem::SignIn()
{
	if (OnlineState == EToonOnlineState::NotConfigured || OnlineState == EToonOnlineState::SigningIn || OnlineState == EToonOnlineState::Ready)
	{
		return;
	}
	SetOnlineState(EToonOnlineState::SigningIn);

	if (!GetEpicServices(GetWorld()).IsValid())
	{
		SetOnlineState(EToonOnlineState::Failed, LOCTEXT("OnlineNoService", "Epic Online Services could not start. Check the keys in DefaultEngine.ini."));
		return;
	}
	CreateDeviceAccount();
}

void UToonSessionSubsystem::CreateDeviceAccount()
{
#if WITH_EOS_SDK
	// A Device ID is an anonymous account kept on this phone. No Epic account or password needed.
	IEOSSDKManager* Manager = IEOSSDKManager::Get();
	const TArray<IEOSPlatformHandlePtr> Platforms = Manager ? Manager->GetActivePlatforms() : TArray<IEOSPlatformHandlePtr>();
	EOS_HConnect Connect = Platforms.IsEmpty() ? nullptr : EOS_Platform_GetConnectInterface(*Platforms.Last());
	if (!Connect)
	{
		SetOnlineState(EToonOnlineState::Failed, LOCTEXT("OnlineNoService", "Epic Online Services could not start. Check the keys in DefaultEngine.ini."));
		return;
	}

	auto* Context = new TWeakObjectPtr<UToonSessionSubsystem>(this);

#if !UE_BUILD_SHIPPING
	// For tests with two copies on one PC, which would otherwise be the same player: the second one starts with a new account.
	if (!bForgotDevice && FParse::Param(FCommandLine::Get(), TEXT("ToonNewDevice")))
	{
		bForgotDevice = true;
		EOS_Connect_DeleteDeviceIdOptions Forget = {};
		Forget.ApiVersion = 1;
		UE_EOS_CHECK_API_MISMATCH(EOS_CONNECT_DELETEDEVICEID_API_LATEST, 1);
		EOS_Connect_DeleteDeviceId(Connect, &Forget, Context, [](const EOS_Connect_DeleteDeviceIdCallbackInfo* Data)
		{
			const TUniquePtr<TWeakObjectPtr<UToonSessionSubsystem>> Owner(static_cast<TWeakObjectPtr<UToonSessionSubsystem>*>(Data->ClientData));
			UE_LOG(LogToon, Display, TEXT("EOS: forgot the account of this device (%s)"), *LexToString(Data->ResultCode));
			if (UToonSessionSubsystem* This = Owner->Get())
			{
				This->CreateDeviceAccount();
			}
		});
		return;
	}
#endif

	const FTCHARToUTF8 Model(*FPlatformMisc::GetDeviceMakeAndModel().Left(EOS_CONNECT_CREATEDEVICEID_DEVICEMODEL_MAX_LENGTH));
	EOS_Connect_CreateDeviceIdOptions Options = {};
	Options.ApiVersion = 1;
	UE_EOS_CHECK_API_MISMATCH(EOS_CONNECT_CREATEDEVICEID_API_LATEST, 1);
	Options.DeviceModel = Model.Get();

	EOS_Connect_CreateDeviceId(Connect, &Options, Context, [](const EOS_Connect_CreateDeviceIdCallbackInfo* Data)
	{
		const TUniquePtr<TWeakObjectPtr<UToonSessionSubsystem>> Owner(static_cast<TWeakObjectPtr<UToonSessionSubsystem>*>(Data->ClientData));
		UToonSessionSubsystem* This = Owner->Get();
		if (!This)
		{
			return;
		}
		// "Duplicate" means this phone already has one, which is what we want.
		if (Data->ResultCode == EOS_EResult::EOS_Success || Data->ResultCode == EOS_EResult::EOS_DuplicateNotAllowed)
		{
			This->LogIn();
			return;
		}
		UE_LOG(LogToon, Warning, TEXT("EOS: could not create a device account: %s"), *LexToString(Data->ResultCode));
		This->SetOnlineState(EToonOnlineState::Failed, Data->ResultCode == EOS_EResult::EOS_InvalidCredentials
			? LOCTEXT("OnlineWrongKeys", "Epic Online Services does not know this game. Check the keys in DefaultEngine.ini.")
			: FText::Format(LOCTEXT("OnlineDeviceFailed", "Could not reach Epic Online Services ({0})."), FText::FromString(LexToString(Data->ResultCode))));
	});
#else
	SetOnlineState(EToonOnlineState::Failed, LOCTEXT("OnlineNoPlatform", "Online play is not available on this device."));
#endif
}

void UToonSessionSubsystem::LogIn()
{
	using namespace UE::Online;

	const IOnlineServicesPtr Services = GetEpicServices(GetWorld());
	const IAuthPtr Auth = Services ? Services->GetAuthInterface() : nullptr;
	if (!Auth)
	{
		SetOnlineState(EToonOnlineState::Failed, LOCTEXT("OnlineNoPlatform", "Online play is not available on this device."));
		return;
	}

	Auth->Login(DeviceLogin()).OnComplete([WeakThis = TWeakObjectPtr<UToonSessionSubsystem>(this)](const TOnlineResult<FAuthLogin>& Result)
	{
		UToonSessionSubsystem* This = WeakThis.Get();
		if (!This)
		{
			return;
		}
		if (Result.IsError())
		{
			UE_LOG(LogToon, Warning, TEXT("EOS: sign-in failed: %s"), *Result.GetErrorValue().GetLogString());
			This->SetOnlineState(EToonOnlineState::Failed, LOCTEXT("OnlineLoginFailed", "Could not sign in to Epic Online Services. Check your internet connection."));
			return;
		}

		This->AccountId = Result.GetOkValue().AccountInfo->AccountId;
		This->WatchSignIn();
		This->WatchLobby();
#if WITH_EDITOR
		BorrowGameNetDriver(true);
#endif
		This->SetOnlineState(EToonOnlineState::Ready);
		UE_LOG(LogToon, Log, TEXT("EOS: signed in"));

		if (This->bHostAfterSignIn)
		{
			This->bHostAfterSignIn = false;
			This->HostOnline();
		}
		else if (This->bRefreshAfterSignIn)
		{
			This->bRefreshAfterSignIn = false;
			This->RefreshOnline();
		}
	});
}

void UToonSessionSubsystem::WatchSignIn()
{
	using namespace UE::Online;

	const IOnlineServicesPtr Services = GetEpicServices(GetWorld());
	const IAuthPtr Auth = Services ? Services->GetAuthInterface() : nullptr;
	if (!Auth)
	{
		return;
	}
	// The engine only reports that the sign-in is about to end. Renewing it is up to the game.
	SignInEndsSoon = Auth->OnPendingAuthExpiration().Add([WeakThis = TWeakObjectPtr<UToonSessionSubsystem>(this)](const FAuthPendingAuthExpiration&)
	{
		if (UToonSessionSubsystem* This = WeakThis.Get())
		{
			This->RenewSignIn();
		}
	});
	SignInChanged = Auth->OnLoginStatusChanged().Add([WeakThis = TWeakObjectPtr<UToonSessionSubsystem>(this)](const FAuthLoginStatusChanged& Change)
	{
		if (UToonSessionSubsystem* This = WeakThis.Get(); This && !IsOnlineStatus(Change.LoginStatus))
		{
			This->HandleSignedOut();
		}
	});
}

void UToonSessionSubsystem::WatchLobby()
{
	using namespace UE::Online;

	const IOnlineServicesPtr Services = GetEpicServices(GetWorld());
	const ILobbiesPtr Lobbies = Services ? Services->GetLobbiesInterface() : nullptr;
	if (!Lobbies)
	{
		return;
	}
	// When the host loses its connection to Epic for a moment, Epic takes it out of its own lobby and makes a guest the owner. The match itself
	// does not notice. But nobody finds it any more, and with the last guest the lobby disappears.
	LobbyLeft = Lobbies->OnLobbyLeft().Add([WeakThis = TWeakObjectPtr<UToonSessionSubsystem>(this)](const FLobbyLeft& Event)
	{
		// Leaving on purpose forgets the ID first, so this was not on purpose.
		UToonSessionSubsystem* This = WeakThis.Get();
		if (This && !This->bDeaf && This->LobbyId.IsValid() && Event.Lobby->LobbyId == This->LobbyId)
		{
			This->LobbyId = FLobbyId();
			This->ReopenLobby(1.);
		}
	});
	LobbyLeaderChanged = Lobbies->OnLobbyLeaderChanged().Add([WeakThis = TWeakObjectPtr<UToonSessionSubsystem>(this)](const FLobbyLeaderChanged& Event)
	{
		UToonSessionSubsystem* This = WeakThis.Get();
		if (!This || This->bDeaf || !This->LobbyId.IsValid() || Event.Lobby->LobbyId != This->LobbyId)
		{
			return;
		}
		const bool bMine = Event.Leader->AccountId == This->AccountId;
		if (bMine != This->IsHostingOnline())
		{
			// Whoever joins through this lobby would be sent to a guest. The guests do not need it any more: they are connected to the host directly.
			This->LeaveLobby();
			This->ReopenLobby(1.);
		}
	});
}

void UToonSessionSubsystem::RenewSignIn()
{
	using namespace UE::Online;

	RenewAgainAt = 0.;
	const IOnlineServicesPtr Services = OnlineState == EToonOnlineState::Ready ? GetEpicServices(GetWorld()) : nullptr;
	const IAuthPtr Auth = Services ? Services->GetAuthInterface() : nullptr;
	if (!Auth)
	{
		return;
	}
	Auth->Login(DeviceLogin()).OnComplete([WeakThis = TWeakObjectPtr<UToonSessionSubsystem>(this)](const TOnlineResult<FAuthLogin>& Result)
	{
		if (Result.IsOk())
		{
			UE_LOG(LogToon, Log, TEXT("EOS: sign-in renewed"));
			return;
		}
		UE_LOG(LogToon, Warning, TEXT("EOS: could not renew the sign-in: %s"), *Result.GetErrorValue().GetLogString());
		if (UToonSessionSubsystem* This = WeakThis.Get())
		{
			This->RenewAgainAt = FPlatformTime::Seconds() + RenewRetryInterval;
		}
	});
}

void UToonSessionSubsystem::HandleSignedOut()
{
	if (OnlineState != EToonOnlineState::Ready)
	{
		return;
	}
	UE_LOG(LogToon, Warning, TEXT("EOS: signed out"));
	RenewAgainAt = 0.;
	AccountId = UE::Online::FAccountId();
	LobbyId = UE::Online::FLobbyId(); // it is gone with the sign-in
	bSearching = false;
	bJoining = false;
	JoinAfterSearch.Reset();
	OnlineListings.Reset();
	LobbyIds.Reset();

	// Hosting, joining and refreshing sign in again by themselves.
	SetOnlineState(EToonOnlineState::SignedOut);
	if (MatchKind == EToonMatchKind::Online)
	{
		LeaveMatch(LOCTEXT("OnlineLost", "The connection to Epic Online Services was lost."));
	}
}

#if !UE_BUILD_SHIPPING
void UToonSessionSubsystem::SignOut()
{
	using namespace UE::Online;

	const IOnlineServicesPtr Services = GetEpicServices(GetWorld());
	if (const IAuthPtr Auth = Services ? Services->GetAuthInterface() : nullptr)
	{
		FAuthLogout::Params Params;
		Params.LocalAccountId = AccountId;
		Auth->Logout(MoveTemp(Params));
	}
}

void UToonSessionSubsystem::DropLobby(bool bUnnoticed)
{
	bDeaf = bUnnoticed;
	LeaveLobby(LobbyId);
}
#endif

void UToonSessionSubsystem::HostOnline()
{
	if (OnlineState != EToonOnlineState::Ready)
	{
		bHostAfterSignIn = true;
		SignIn();
		return;
	}
	MatchKind = EToonMatchKind::Online;
	OpenBattleMap(TEXT("listen"));
}

void UToonSessionSubsystem::CreateLobby()
{
	using namespace UE::Online;

	const IOnlineServicesPtr Services = GetEpicServices(GetWorld());
	const ILobbiesPtr Lobbies = Services ? Services->GetLobbiesInterface() : nullptr;
	if (!Lobbies || bCreatingLobby)
	{
		return;
	}
	bCreatingLobby = true;

	FCreateLobby::Params Params;
	Params.LocalAccountId = AccountId;
	Params.LocalName = LocalLobbyName;
	Params.SchemaId = LobbySchema;
	Params.MaxMembers = Published.MaxPlayers;
	Params.JoinPolicy = ELobbyJoinPolicy::PublicAdvertised;
	Params.Attributes.Add(AttrVersion, int64(ToonLanProtocol::Version));
	Params.Attributes.Add(AttrHost, Published.HostName);
	Params.Attributes.Add(AttrArena, Published.ArenaName);
	Params.Attributes.Add(AttrPlayers, int64(Published.Players));
	Params.Attributes.Add(AttrFighting, Published.bFighting);

	Lobbies->CreateLobby(MoveTemp(Params)).OnComplete([WeakThis = TWeakObjectPtr<UToonSessionSubsystem>(this)](const TOnlineResult<FCreateLobby>& Result)
	{
		UToonSessionSubsystem* This = WeakThis.Get();
		if (!This)
		{
			return;
		}
		This->bCreatingLobby = false;
		if (Result.IsError())
		{
			UE_LOG(LogToon, Warning, TEXT("EOS: could not create a lobby: %s"), *Result.GetErrorValue().GetLogString());
			if (This->bLobbyWasOpen)
			{
				This->ReopenLobby(LobbyRetryInterval);
			}
			else if (This->MatchKind == EToonMatchKind::Online)
			{
				This->LeaveMatch(LOCTEXT("OnlineHostFailed", "Could not host an online match. Please try again."));
			}
			return;
		}
		This->LobbyId = Result.GetOkValue().Lobby->LobbyId;
		UE_CLOG(This->bLobbyWasOpen, LogToon, Log, TEXT("EOS: the match is in the list again"));
		This->bLobbyWasOpen = true;
		This->LobbyMissing = 0;
		This->NextLobbyCheck = FPlatformTime::Seconds() + LobbyCheckInterval;
		This->bLobbyDirty = true; // the lobby may have changed while EOS was working
		if (This->MatchKind != EToonMatchKind::Online)
		{
			This->LeaveLobby(); // the host already went back to the menu
		}
	});
}

void UToonSessionSubsystem::UpdateLobby()
{
	using namespace UE::Online;

	bLobbyDirty = false;
	NextLobbyUpdate = FPlatformTime::Seconds() + LobbyUpdateInterval;

	const IOnlineServicesPtr Services = LobbyId.IsValid() ? GetEpicServices(GetWorld()) : nullptr;
	const ILobbiesPtr Lobbies = Services ? Services->GetLobbiesInterface() : nullptr;
	if (!Lobbies)
	{
		return;
	}

	FModifyLobbyAttributes::Params Params;
	Params.LocalAccountId = AccountId;
	Params.LobbyId = LobbyId;
	Params.UpdatedAttributes.Add(AttrArena, Published.ArenaName);
	Params.UpdatedAttributes.Add(AttrPlayers, int64(Published.Players));
	Params.UpdatedAttributes.Add(AttrFighting, Published.bFighting);
	Lobbies->ModifyLobbyAttributes(MoveTemp(Params)).OnComplete([WeakThis = TWeakObjectPtr<UToonSessionSubsystem>(this)](const TOnlineResult<FModifyLobbyAttributes>& Result)
	{
		if (Result.IsOk())
		{
			return;
		}
		UE_LOG(LogToon, Log, TEXT("EOS: could not update the lobby: %s"), *Result.GetErrorValue().GetLogString());
		if (UToonSessionSubsystem* This = WeakThis.Get())
		{
			This->NextLobbyCheck = 0.; // is it still there?
		}
	});
}

bool UToonSessionSubsystem::IsHostingOnline() const
{
	const UWorld* World = GetWorld();
	return MatchKind == EToonMatchKind::Online && World && World->GetNetMode() == NM_ListenServer;
}

void UToonSessionSubsystem::ReopenLobby(double Delay)
{
	if (IsHostingOnline())
	{
		UE_LOG(LogToon, Log, TEXT("EOS: the match is not in the list any more, opening a new lobby"));
		ReopenAt = FPlatformTime::Seconds() + Delay;
	}
}

void UToonSessionSubsystem::CheckLobby()
{
	using namespace UE::Online;

	NextLobbyCheck = FPlatformTime::Seconds() + LobbyCheckInterval;
	const IOnlineServicesPtr Services = GetEpicServices(GetWorld());
	const ILobbiesPtr Lobbies = Services ? Services->GetLobbiesInterface() : nullptr;
	if (!Lobbies || Published.IsFull())
	{
		return; // a full one does not have to be found
	}

	FFindLobbies::Params Params;
	Params.LocalAccountId = AccountId;
	Params.MaxResults = 1;
	Params.LobbyId = LobbyId;
	Lobbies->FindLobbies(MoveTemp(Params)).OnComplete([WeakThis = TWeakObjectPtr<UToonSessionSubsystem>(this), Asked = LobbyId](const TOnlineResult<FFindLobbies>& Result)
	{
		UToonSessionSubsystem* This = WeakThis.Get();
		if (!This || This->LobbyId != Asked || !This->IsHostingOnline())
		{
			return;
		}
		// These two mean that Epic, or the engine, does not know the lobby any more.
		const bool bGone = Result.IsError() && (Result.GetErrorValue() == Errors::NotFound() || Result.GetErrorValue() == Errors::InvalidParams());
		if (Result.IsError() && !bGone)
		{
			// No answer says nothing about the lobby. Probably there is no internet right now.
			This->NextLobbyCheck = FPlatformTime::Seconds() + LobbyRetryInterval;
			return;
		}
		const bool bThere = !bGone && Result.GetOkValue().Lobbies.ContainsByPredicate([This](const TSharedRef<const FLobby>& Lobby)
		{
			return Lobby->LobbyId == This->LobbyId && Lobby->OwnerAccountId == This->AccountId;
		});
		if (bThere)
		{
			This->bLobbyDirty |= This->LobbyMissing > 0;
			This->LobbyMissing = 0;
		}
		else if (++This->LobbyMissing < 2)
		{
			This->NextLobbyCheck = FPlatformTime::Seconds() + LobbyRecheckInterval;
		}
		else
		{
			This->LeaveLobby();
			This->ReopenLobby(1.);
		}
	});
}

void UToonSessionSubsystem::LeaveLobby()
{
	LeaveLobby(LobbyId);
	LobbyId = UE::Online::FLobbyId();
}

void UToonSessionSubsystem::LeaveLobby(const UE::Online::FLobbyId& Which) const
{
	using namespace UE::Online;

	const IOnlineServicesPtr Services = Which.IsValid() ? GetEpicServices(GetWorld()) : nullptr;
	if (const ILobbiesPtr Lobbies = Services ? Services->GetLobbiesInterface() : nullptr)
	{
		FLeaveLobby::Params Params;
		Params.LocalAccountId = AccountId;
		Params.LobbyId = Which;
		Lobbies->LeaveLobby(MoveTemp(Params));
	}
}

void UToonSessionSubsystem::SetOnlineSearch(bool bActive)
{
	bWatchingMatches = bActive;
	if (bActive)
	{
		RefreshOnline();
	}
}

void UToonSessionSubsystem::RefreshOnline()
{
	if (OnlineState != EToonOnlineState::Ready)
	{
		bRefreshAfterSignIn = true;
		SignIn();
		return;
	}
	if (!IsBusy())
	{
		FindMatches(false);
	}
}

void UToonSessionSubsystem::FindMatches(bool bQuietly)
{
	using namespace UE::Online;

	const IOnlineServicesPtr Services = GetEpicServices(GetWorld());
	const ILobbiesPtr Lobbies = Services ? Services->GetLobbiesInterface() : nullptr;
	if (!Lobbies)
	{
		return;
	}
	bRefreshing = true;
	NextSearch = FPlatformTime::Seconds() + SearchInterval;
	if (!bQuietly)
	{
		bSearching = true;
		OnlineMessage = FText::GetEmpty();
		OnChanged.Broadcast();
	}

	FFindLobbies::Params Params;
	Params.LocalAccountId = AccountId;
	Params.MaxResults = 30;
	Params.Filters.Add(FFindLobbySearchFilter{ AttrVersion, ESchemaAttributeComparisonOp::Equals, int64(ToonLanProtocol::Version) });

	Lobbies->FindLobbies(MoveTemp(Params)).OnComplete([WeakThis = TWeakObjectPtr<UToonSessionSubsystem>(this), bQuietly](const TOnlineResult<FFindLobbies>& Result)
	{
		UToonSessionSubsystem* This = WeakThis.Get();
		if (!This)
		{
			return;
		}
		This->bRefreshing = false;
		if (!bQuietly)
		{
			This->bSearching = false;
		}

		ON_SCOPE_EXIT
		{
			if (!This->JoinAfterSearch.IsEmpty())
			{
				const FString Wanted = MoveTemp(This->JoinAfterSearch);
				This->JoinAfterSearch.Reset();
				This->bJoining = false;
				if (!This->JoinOnline(Wanted))
				{
					This->OnlineMessage = LOCTEXT("OnlineJoinFailed", "Could not join that match. It may have ended.");
					This->OnChanged.Broadcast();
				}
			}
		};

		if (Result.IsError())
		{
			UE_LOG(LogToon, Warning, TEXT("EOS: search failed: %s"), *Result.GetErrorValue().GetLogString());
			This->LobbyIds.Reset();
			if (bQuietly)
			{
				return; // the next one is only seconds away
			}
			This->OnlineListings.Reset();
			This->OnlineMessage = LOCTEXT("OnlineSearchFailed", "Could not get the list of matches. Try again.");
			This->OnChanged.Broadcast();
			return;
		}

		TArray<FToonGameListing> Listings;
		TMap<FString, FLobbyId> Ids;
		for (const TSharedRef<const FLobby>& Lobby : Result.GetOkValue().Lobbies)
		{
			const auto TextOf = [&Lobby](const FName& Key)
			{
				const FSchemaVariant* Value = Lobby->Attributes.Find(Key);
				return Value && Value->GetType() == ESchemaAttributeType::String ? Value->GetString() : FString();
			};
			const FSchemaVariant* Players = Lobby->Attributes.Find(AttrPlayers);
			const FSchemaVariant* Fighting = Lobby->Attributes.Find(AttrFighting);

			// One row per host. After a crash the host's old lobby can still be around for a few seconds, and it leads to the same device.
			const FString Id = FString::Printf(TEXT("online-%08u"), Lobby->OwnerAccountId.GetHandle());
			if (Ids.Contains(Id))
			{
				continue;
			}
			FToonGameListing& Listing = Listings.AddDefaulted_GetRef();
			Listing.Id = Id;
			Listing.HostName = UToonGameInstance::CleanName(TextOf(AttrHost));
			Listing.ArenaName = TextOf(AttrArena).Left(24);
			Listing.Players = Players && Players->GetType() == ESchemaAttributeType::Int64 ? int32(Players->GetInt64()) : Lobby->Members.Num();
			Listing.MaxPlayers = Lobby->MaxMembers;
			Listing.bFighting = Fighting && Fighting->GetType() == ESchemaAttributeType::Bool && Fighting->GetBoolean();
			Ids.Add(Listing.Id, Lobby->LobbyId);
		}
		// Epic sends them in any order. New ones go to the end, so nothing moves away under a finger.
		Listings.Sort([](const FToonGameListing& A, const FToonGameListing& B) { return A.Id < B.Id; });

		const bool bNew = Listings != This->OnlineListings;
		This->OnlineListings = MoveTemp(Listings);
		This->LobbyIds = MoveTemp(Ids);
		UE_CLOG(bNew, LogToon, Log, TEXT("EOS: %d open matches"), This->OnlineListings.Num());
		if (bNew || !bQuietly)
		{
			This->OnChanged.Broadcast();
		}
	});
}

bool UToonSessionSubsystem::JoinOnline(const FString& ListingId)
{
	using namespace UE::Online;

	if (bRefreshing && !bJoining)
	{
		bJoining = true;
		JoinAfterSearch = ListingId;
		OnChanged.Broadcast();
		return true;
	}

	const FLobbyId* Target = LobbyIds.Find(ListingId);
	const IOnlineServicesPtr Services = Target ? GetEpicServices(GetWorld()) : nullptr;
	const ILobbiesPtr Lobbies = Services ? Services->GetLobbiesInterface() : nullptr;
	if (!Lobbies || bJoining)
	{
		return false;
	}
	bJoining = true;
	OnlineMessage = FText::GetEmpty();
	OnChanged.Broadcast();
	LeaveLobby(); // Epic refuses to join the same one twice, for example after a connection that did not work

	FJoinLobby::Params Params;
	Params.LocalAccountId = AccountId;
	Params.LocalName = LocalLobbyName;
	Params.LobbyId = *Target;

	Lobbies->JoinLobby(MoveTemp(Params)).OnComplete([WeakThis = TWeakObjectPtr<UToonSessionSubsystem>(this), Attempt = ++JoinAttempt](const TOnlineResult<FJoinLobby>& Result)
	{
		UToonSessionSubsystem* This = WeakThis.Get();
		if (!This)
		{
			return;
		}
		if (Attempt != This->JoinAttempt)
		{
			// The player pressed cancel in the meantime.
			if (Result.IsOk())
			{
				This->LeaveLobby(Result.GetOkValue().Lobby->LobbyId);
			}
			return;
		}
		This->bJoining = false;

		FString Address;
		if (Result.IsOk())
		{
			This->LobbyId = Result.GetOkValue().Lobby->LobbyId;

			FGetResolvedConnectString::Params Connect;
			Connect.LocalAccountId = This->AccountId;
			Connect.LobbyId = This->LobbyId;
			const TOnlineResult<FGetResolvedConnectString> Resolved = GetEpicServices(This->GetWorld())->GetResolvedConnectString(MoveTemp(Connect));
			if (Resolved.IsOk())
			{
				Address = Resolved.GetOkValue().ResolvedConnectString;
			}
		}
		else
		{
			UE_LOG(LogToon, Warning, TEXT("EOS: could not join: %s"), *Result.GetErrorValue().GetLogString());
		}

		APlayerController* Player = This->GetGameInstance()->GetFirstLocalPlayerController();
		if (Address.IsEmpty() || !Player)
		{
			This->LeaveLobby();
			This->OnlineMessage = LOCTEXT("OnlineJoinFailed", "Could not join that match. It may have ended.");
			This->OnChanged.Broadcast();
			return;
		}
		This->MatchKind = EToonMatchKind::Online;
		Player->ClientTravel(Address, TRAVEL_Absolute);
	});
	return true;
}

#undef LOCTEXT_NAMESPACE
