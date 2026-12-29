// Plays the game by itself for testing. Not part of shipping builds.
//
//   -ToonAuto=practice | hostlan | joinlan | hostonline | joinonline | lobby
//             pie = Play in Editor with several players: the first one hosts, the others join
//   -ToonPlayers=2      the host waits for this many people before starting
//   -ToonBots=1         bots the host adds
//   -ToonRounds=1       quit after this many rounds
//   -ToonTank=3         which tank to choose, -ToonBotTank=1 the same for all bots, -ToonArena=2 which arena to play
//   -ToonColor=4 -ToonSkin=2   how to paint it, -ToonPaint shows that page of the lobby
//   -ToonTeams          the host starts team matches
//   -ToonFfa, -ToonTdm  the host starts a free for all or a team deathmatch, -ToonMatchSeconds=40 and -ToonRespawn=2 say how long it lasts and how long a tank is out
//   -ToonArms           the host starts an arms race, -ToonRespawn works there, too
//   -ToonResources=low  low, mid or high fuel and ammo at the start
//   -ToonSettings       lobby: show the match settings
//   -ToonTaps=1980:354/825:310   lobby: a finger taps these places one after the other, counted on a 1080 high screen, and the log says what is set
//   -ToonStart=x,y      practice: the own tank starts at this place
//   -ToonBoost=radar    practice or host: every person starts with this pickup
//   -ToonSleepy         practice: the bots stand still in a row to the right of that place
//   -ToonAbility=3      practice: use the own ability this many seconds into the fight, -ToonStill the own tank stands still
//   -ToonFps            look out of the turret
//   -ToonZoom=2         zoom step of that view, 0 to 2
//   -ToonMap            with the map open
//   -ToonButtons        aim with the gun buttons instead of the stick, -ToonLeftHanded with everything mirrored
//   -ToonBar            with the turn bar in the view along the gun
//   -ToonAimSize=1.3    a bigger or smaller aim stick, 0.6 to 1.3
//   -ToonBotLevel=hard  easy, normal or hard bots
//   -ToonPause=4        open the pause menu this many seconds into the fight
//   -ToonTouch          press the screen with simulated fingers instead of handing the values to the player directly.
//                       Slower, but the only way to notice that something covers the controls. Also turns the tank in the lobby.
//   -ToonRejoin         after the last round the guest leaves, looks for the same match again and joins it. The host waits for that.
//   -ToonLoseLobby      the host drops out of its Epic lobby when the first guest is there, without the match noticing.
//                       With -ToonUnnoticed Epic's message about that gets lost too, so only the regular check finds out
//   -ToonAway=40        5 seconds into the fight this copy stands still for so long, like on a phone while another app is open.
//                       With -ToonUnnoticed without telling anybody, like a broken connection
//   -ToonPage=lan       only open a menu page: home, name, lan, online or options
//   -ToonQuitAfter=20   stop after this many seconds whatever happens
//   -ToonShots=folder   save a screenshot every few seconds (-ToonShotEvery=2)
//   -ToonProfile=Name   player name for this copy, and -ToonNoSave to leave the real profile alone
//
// It drives the player's own tank through the player controller, so a client really predicts, sends and gets corrected.
// Tools/test_multiplayer.ps1 starts several copies and checks what they log.

#pragma once

#include "CoreMinimal.h"
#include "Core/ToonTypes.h"
#include "Game/ToonBrain.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ToonAutoPlay.generated.h"

UCLASS()
class TANKYARD_API UToonAutoPlay : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

private:
	bool Tick(float DeltaTime);
	void TickMenu();
	void TickMatch(float DeltaTime);

	/** Holds the controls down with several fingers, the way a person would. */
	void PressScreen(const FToonBrain::FControls& Controls);

	/** Where a thumb pushes the aim stick to do what the brain wants. X is up the screen. */
	static FVector2D AimStick(const FToonBrain::FControls& Controls, bool bFirstPersonView);
	void MoveFinger(int32 Finger, bool bDown, const FVector2D& Location);

	/** Turns the tank in the lobby with a finger and notes how far it went. True while the finger is down. */
	bool DragTank(float DeltaTime);
	void ReportRound();

	/** The next tap of -ToonTaps. */
	void TapLobby(const class AToonGameState& State, bool bSettingsOpen);
	void TakeShot();

	/** Notes who was rolled over, for the balance tool. */
	void WatchKills(class AToonGameState& State);

	FTSTicker::FDelegateHandle TickHandle;

	FString Task;
	FString ShotFolder;
	float QuitAfter = 0.f;
	float ShotEvery = 2.f;
	float NextShot = 1.5f;
	int32 ShotNumber = 0;
	int32 WantedPlayers = 1;
	int32 WantedBots = 0;
	int32 WantedRounds = 1;
	int32 WantedTank = INDEX_NONE;
	int32 WantedBotTank = INDEX_NONE;
	int32 WantedArena = INDEX_NONE;
	int32 WantedColor = INDEX_NONE;
	int32 WantedSkin = 0;
	EToonMode WantedMode = EToonMode::LastTank;
	int32 WantedMatchSeconds = 0;
	int32 WantedRespawn = 0;
	FString WantedResources;
	TArray<FString> Taps;
	int32 NextTap = 0;
	bool bSleepyBots = false;
	FString WantedStart;
	FString WantedBoost;
	float PauseAfter = 0.f;
	float AbilityAfter = 0.f;
	bool bStill = false;
	bool bFirstPerson = false;
	bool bMap = false;
	int32 WantedZoom = INDEX_NONE;
	bool bButtons = false;
	bool bLeftHanded = false;
	FString WantedBotLevel;
	bool bTouchScreen = false;
	bool bFingerDown[5] = {};
	int32 TopTaps = 0;
	float DragTime = 0.f;
	float DragStart = 0.f;

	FToonBrain Brain;
	TWeakObjectPtr<const class AToonTank> BrainTank;
	TWeakObjectPtr<class AToonGameState> Watched;

	EToonPhase LastPhase = EToonPhase::Lobby;
	float Clock = 0.f;

	/** Seconds until the Epic sign-in is renewed or ended, to try out what else takes an hour. */
	float RenewAfter = 0.f;
	float SignOutAfter = 0.f;
	float NextAction = 0.f;
	int32 RoundsPlayed = 0;
	int32 ArenaRound = 0;
	int32 LobbyTank = 0;
	bool bWasInMatch = false;
	bool bRejoin = false;
	bool bLoseLobby = false;
	float AwayFor = 0.f;
	bool bRejoinSeen = false;
	bool bRejoinDone = false;
	float LeftAt = 0.f; // when the guest left, or was seen leaving
	FString LastHost;

	// What this copy saw during the round
	float BiggestJump = 0.f;
	float Travelled = 0.f;
	float BiggestJolt = 0.f; // the same as the player sees it
	FVector LastShown = FVector::ZeroVector;
	float LowestFuel = 1.f;
	int32 AbilityUses = 0;
	int32 Shots = 0;
	uint8 LastShot = 0;
	bool bWasReady = false;
	FVector LastLocation = FVector::ZeroVector;
};
