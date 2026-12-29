// Hosting, finding and joining matches. The menu talks to this and never to sockets or EOS directly.
//
//   LAN     UDP discovery (FToonLanBeacon) and a plain IP connection. Works without internet.
//   Online  An anonymous Epic Online Services sign-in, an EOS lobby so others can find the match,
//           and EOS peer-to-peer sockets, so nobody has to open a port on their router.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Core/ToonTypes.h"
#include "Online/CoreOnline.h"
#include "Online/OnlineAsyncOpHandle.h"
#include "Online/ToonLanBeacon.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ToonSessionSubsystem.generated.h"

UENUM(BlueprintType)
enum class EToonOnlineState : uint8
{
	/** The EOS keys in DefaultEngine.ini are still empty. */
	NotConfigured,
	SignedOut,
	SigningIn,
	Ready,
	Failed
};

UENUM(BlueprintType)
enum class EToonMatchKind : uint8
{
	None,
	Practice,
	Lan,
	Online
};

UCLASS()
class TANKYARD_API UToonSessionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Fires when a list, the online state or an error message changes. */
	FSimpleMulticastDelegate OnChanged;

	EToonMatchKind GetMatchKind() const { return MatchKind; }

	// ---- LAN ----

	void HostLan();
	void SetLanSearch(bool bActive);
	void RefreshLan();
	const TArray<FToonGameListing>& GetLanListings() const { return Beacon.GetListings(); }

	/** Joins "1.2.3.4" or "1.2.3.4:7777". Returns false when that is not an address. */
	bool JoinAddress(const FString& Address);

	// ---- Online ----

	EToonOnlineState GetOnlineState() const { return OnlineState; }
	FText GetOnlineStatusText() const;

	/** Signs in without asking the player for an account. Safe to call again after a failure. */
	void SignIn();
	void HostOnline();
	void RefreshOnline();

	/** While a player looks at the list, new matches appear and old ones disappear by themselves. */
	void SetOnlineSearch(bool bActive);
	bool IsBusy() const { return bSearching || bJoining; }
	const TArray<FToonGameListing>& GetOnlineListings() const { return OnlineListings; }

	/** False when the match is no longer in the list. */
	bool JoinOnline(const FString& ListingId);

	/** Epic's sign-in ends after about an hour. This makes it last longer without interrupting anything. */
	void RenewSignIn();

#if !UE_BUILD_SHIPPING
	/** For tests: the same as when Epic signs a player out. */
	void SignOut();

	/** For tests: Epic loses the host, as after a short break in its connection. The match goes on. */
	void DropLobby(bool bUnnoticed);
#endif

	// ---- Any match ----

	void StartPractice(int32 Bots);

	/** Back to the main menu. The notice, if any, is shown there. */
	void LeaveMatch(const FText& Notice = FText::GetEmpty());

	/** The main menu calls this, so nothing is left running after a dropped connection. */
	void HandleReturnedToMenu();

	/** The host's game mode calls this whenever something in the lobby changes. */
	void PublishMatch(int32 Players, int32 MaxPlayers, bool bFighting, const FString& ArenaName);

	/** Gets everything that waits to be sent on its way at once, because the game is about to stand still. */
	void SendNow();

	/** What friends type into "Join by IP". Empty unless hosting on LAN. */
	FString GetHostAddress() const;

private:
	bool Tick(float DeltaTime);

	void OpenBattleMap(const FString& Options);
	void SetOnlineState(EToonOnlineState NewState, const FText& Message = FText::GetEmpty());

	void CreateDeviceAccount();
	void LogIn();
	void FindMatches(bool bQuietly);
	void WatchSignIn();
	void WatchLobby();
	void HandleSignedOut();
	void CreateLobby();
	void UpdateLobby();

	/** Asks Epic whether others can still find the match. */
	void CheckLobby();

	/** The match goes on without a lobby, for example after a break in the connection. Opens a new one soon. */
	void ReopenLobby(double Delay);
	bool IsHostingOnline() const;
	void LeaveLobby();
	void LeaveLobby(const UE::Online::FLobbyId& Which) const;

	FToonLanBeacon Beacon;
	FTSTicker::FDelegateHandle TickHandle;

	EToonMatchKind MatchKind = EToonMatchKind::None;
	int32 HostPort = 0;

	EToonOnlineState OnlineState = EToonOnlineState::SignedOut;
	FText OnlineMessage;

	UE::Online::FAccountId AccountId;
	UE::Online::FLobbyId LobbyId;

	UE::Online::FOnlineEventDelegateHandle SignInEndsSoon;
	UE::Online::FOnlineEventDelegateHandle SignInChanged;
	UE::Online::FOnlineEventDelegateHandle LobbyLeft;
	UE::Online::FOnlineEventDelegateHandle LobbyLeaderChanged;

	/** When to try again after a renewal that did not work. 0 when there is nothing to do. */
	double RenewAgainAt = 0.;

	TArray<FToonGameListing> OnlineListings;
	TMap<FString, UE::Online::FLobbyId> LobbyIds;

	/** Latest state of the hosted match, sent to EOS at most every few seconds. */
	FToonGameListing Published;
	bool bLobbyDirty = false;
	bool bCreatingLobby = false;

	/** This match was in the list before. From then on a problem with the lobby is no reason to end it. */
	bool bLobbyWasOpen = false;
	double ReopenAt = 0.;
	double NextLobbyCheck = 0.;
	int32 LobbyMissing = 0; // checks in a row that did not find it
	bool bDeaf = false; // for tests: Epic's messages about the lobby get lost
	double NextLobbyUpdate = 0.;

	bool bHostAfterSignIn = false;
	bool bRefreshAfterSignIn = false;
	bool bForgotDevice = false;
	bool bSearching = false;
	bool bJoining = false;

	/** A search is running, also one the player does not notice. It makes the lobby IDs of the last one useless. */
	bool bRefreshing = false;

	/** The match a player picked in the meantime. */
	FString JoinAfterSearch;

	/** The ONLINE page is open. */
	bool bWatchingMatches = false;
	double NextSearch = 0.;

	/** Goes up with every join and every cancel, so an answer that comes too late is recognised. */
	int32 JoinAttempt = 0;
};
