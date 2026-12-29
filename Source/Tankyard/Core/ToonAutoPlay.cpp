#include "Core/ToonAutoPlay.h"

#include "Arena/ToonShowroom.h"
#include "Core/ToonData.h"
#include "Core/ToonGameInstance.h"
#include "Core/ToonSaveGame.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/ToonBotController.h"
#include "Game/ToonGameMode.h"
#include "Game/ToonGameState.h"
#include "Game/ToonMenuGameMode.h"
#include "Game/ToonPlayerController.h"
#include "Game/ToonPlayerState.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Paths.h"
#include "Online/ToonSessionSubsystem.h"
#include "Tank/ToonAbility.h"
#include "Tank/ToonTank.h"
#include "Tankyard.h"
#include "UI/ToonLobbyScreen.h"
#include "UI/ToonScaleRule.h"
#include "UnrealClient.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonAutoPlay)

bool UToonAutoPlay::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	const TCHAR* Line = FCommandLine::Get();
	FString Value;
	return FParse::Value(Line, TEXT("ToonAuto="), Value) || FParse::Value(Line, TEXT("ToonPage="), Value) || FParse::Value(Line, TEXT("ToonShots="), Value);
#endif
}

void UToonAutoPlay::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	const TCHAR* Line = FCommandLine::Get();
	FParse::Value(Line, TEXT("ToonAuto="), Task);
	FParse::Value(Line, TEXT("ToonQuitAfter="), QuitAfter);
	FParse::Value(Line, TEXT("ToonShots="), ShotFolder);
	FParse::Value(Line, TEXT("ToonShotEvery="), ShotEvery);
	FParse::Value(Line, TEXT("ToonPlayers="), WantedPlayers);
	FParse::Value(Line, TEXT("ToonBots="), WantedBots);
	FParse::Value(Line, TEXT("ToonRounds="), WantedRounds);
	FParse::Value(Line, TEXT("ToonTank="), WantedTank);
	FParse::Value(Line, TEXT("ToonBotTank="), WantedBotTank);
	FParse::Value(Line, TEXT("ToonArena="), WantedArena);
	FParse::Value(Line, TEXT("ToonColor="), WantedColor);
	FParse::Value(Line, TEXT("ToonSkin="), WantedSkin);
	FParse::Value(Line, TEXT("ToonStart="), WantedStart, false);
	FParse::Value(Line, TEXT("ToonBoost="), WantedBoost);
	WantedMode = FParse::Param(Line, TEXT("ToonTeams")) ? EToonMode::Teams : FParse::Param(Line, TEXT("ToonFfa")) ? EToonMode::FreeForAll : FParse::Param(Line, TEXT("ToonTdm")) ? EToonMode::TeamDeathmatch : FParse::Param(Line, TEXT("ToonArms")) ? EToonMode::ArmsRace : EToonMode::LastTank;
	FParse::Value(Line, TEXT("ToonMatchSeconds="), WantedMatchSeconds);
	FParse::Value(Line, TEXT("ToonRespawn="), WantedRespawn);
	FParse::Value(Line, TEXT("ToonResources="), WantedResources);
	if (FString Places; FParse::Value(Line, TEXT("ToonTaps="), Places))
	{
		Places.ParseIntoArray(Taps, TEXT("/"));
	}
	bSleepyBots = FParse::Param(Line, TEXT("ToonSleepy"));
	FParse::Value(Line, TEXT("ToonPause="), PauseAfter);
	FParse::Value(Line, TEXT("ToonAbility="), AbilityAfter);
	bRejoin = FParse::Param(Line, TEXT("ToonRejoin"));
	FParse::Value(Line, TEXT("ToonAway="), AwayFor);
	bLoseLobby = FParse::Param(Line, TEXT("ToonLoseLobby"));
	bStill = FParse::Param(Line, TEXT("ToonStill"));
	bFirstPerson = FParse::Param(Line, TEXT("ToonFps"));
	bMap = FParse::Param(Line, TEXT("ToonMap"));
	FParse::Value(Line, TEXT("ToonZoom="), WantedZoom);
	bButtons = FParse::Param(Line, TEXT("ToonButtons"));
	bLeftHanded = FParse::Param(Line, TEXT("ToonLeftHanded"));
	FParse::Value(Line, TEXT("ToonBotLevel="), WantedBotLevel);
	bTouchScreen = FParse::Param(Line, TEXT("ToonTouch"));
	FParse::Value(Line, TEXT("ToonRenew="), RenewAfter);
	FParse::Value(Line, TEXT("ToonSignOut="), SignOutAfter);

#if WITH_EDITOR
	if (const FWorldContext* Context = GetGameInstance()->GetWorldContext(); Task == TEXT("pie") && Context)
	{
		// Several players in the editor share one command line: the first one hosts.
		Task = Context->PIEInstance <= 0 ? TEXT("hostlan") : TEXT("joinlan");
	}
#endif

	if (UToonGameInstance* Game = Cast<UToonGameInstance>(GetGameInstance()))
	{
		Game->EditProfile().bAimButtons |= bButtons;
		Game->EditProfile().bLeftHanded |= bLeftHanded;
		Game->EditProfile().bTurnBar |= FParse::Param(FCommandLine::Get(), TEXT("ToonBar"));
		FParse::Value(FCommandLine::Get(), TEXT("ToonAimSize="), Game->EditProfile().AimStickSize);
	}

	UE_LOG(LogToon, Display, TEXT("[Auto] task '%s'"), *Task);
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UToonAutoPlay::Tick));
}

void UToonAutoPlay::Deinitialize()
{
	FTSTicker::RemoveTicker(TickHandle);
	Super::Deinitialize();
}

bool UToonAutoPlay::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || !World->HasBegunPlay())
	{
		return true;
	}
	if (Clock == 0.f && FParse::Param(FCommandLine::Get(), TEXT("ToonLoading")))
	{
		// The real one cannot be photographed, because the game stands still behind it
		World->GetGameViewport()->AddViewportWidgetContent(UToonGameInstance::MakeLoadingScreen(), 1000);
	}
	Clock += FMath::Min(DeltaTime, 0.25f);

	if (QuitAfter > 0.f && Clock > QuitAfter)
	{
		QuitAfter = 0.f;
		UE_LOG(LogToon, Display, TEXT("[Auto] time is up, drove %.0f m and fired %d shells in the last round, used the ability %d times"), Travelled / 100.f, Shots, AbilityUses);
		FPlatformMisc::RequestExit(false);
		return true;
	}

#if !UE_BUILD_SHIPPING
	if (UToonSessionSubsystem& Sessions = *GetGameInstance()->GetSubsystem<UToonSessionSubsystem>(); Sessions.GetOnlineState() == EToonOnlineState::Ready)
	{
		if (RenewAfter > 0.f && Clock > RenewAfter)
		{
			RenewAfter = 0.f;
			Sessions.RenewSignIn();
		}
		if (SignOutAfter > 0.f && Clock > SignOutAfter)
		{
			SignOutAfter = 0.f;
			Sessions.SignOut();
		}
	}
#endif

	if (!ShotFolder.IsEmpty() && Clock >= NextShot)
	{
		NextShot = Clock + ShotEvery;
		TakeShot();
	}

	if (Task.IsEmpty())
	{
		return true; // only here for screenshots: a person is playing
	}
	if (World->GetGameState<AToonGameState>())
	{
		if (!bWasInMatch)
		{
			bWasInMatch = true;
			NextAction = Clock + 1.f;
		}
		TickMatch(DeltaTime);
	}
	else
	{
		if (bWasInMatch)
		{
			bWasInMatch = false;
			NextAction = Clock + 1.5f;
			UE_LOG(LogToon, Display, TEXT("[Auto] back in the menu"));
		}
		TickMenu();
	}
	return true;
}

void UToonAutoPlay::TakeShot()
{
	const FString File = FPaths::Combine(ShotFolder, FString::Printf(TEXT("shot_%02d.png"), ++ShotNumber));
	FScreenshotRequest::RequestScreenshot(File, true, false);
}

void UToonAutoPlay::TickMenu()
{
	if (Clock < FMath::Max(NextAction, 2.f) || Task.IsEmpty())
	{
		return;
	}
	NextAction = Clock + 2.f;

	UToonSessionSubsystem& Sessions = *GetGameInstance()->GetSubsystem<UToonSessionSubsystem>();
	if (Task == TEXT("practice") || Task == TEXT("lobby"))
	{
		NextAction = Clock + 20.f;
		Sessions.StartPractice(WantedBots);
	}
	else if (Task == TEXT("hostlan"))
	{
		NextAction = Clock + 20.f;
		Sessions.HostLan();
	}
	else if (Task == TEXT("joinlan"))
	{
		Sessions.SetLanSearch(true);
		if (!Sessions.GetLanListings().IsEmpty())
		{
			const FToonGameListing Listing = Sessions.GetLanListings()[0];
			LastHost = Listing.HostName;
			UE_LOG(LogToon, Display, TEXT("[Auto] joining '%s' at %s, %d ms, %d/%d"), *Listing.HostName, *Listing.Address, Listing.PingMs, Listing.Players, Listing.MaxPlayers);
			NextAction = Clock + 20.f;
			Sessions.JoinAddress(Listing.Address);
		}
	}
	else if (Task == TEXT("hostonline"))
	{
		NextAction = Clock + 30.f;
		Sessions.HostOnline();
	}
	else if (Task == TEXT("listonline"))
	{
		NextAction = Clock + 4.f;
		Sessions.RefreshOnline();
	}
	else if (Task == TEXT("joinonline"))
	{
		NextAction = Clock + 5.f;
		const FToonGameListing* Found = Sessions.GetOnlineListings().FindByPredicate([this](const FToonGameListing& Listing) { return LastHost.IsEmpty() || Listing.HostName == LastHost; });
		if (!Found)
		{
			Sessions.RefreshOnline();
		}
		else
		{
			LastHost = Found->HostName;
			const FString Wanted = Found->Id;
			Sessions.RefreshOnline(); // people tap JOIN also while the list is being refreshed
			Sessions.JoinOnline(Wanted);
		}
		UE_LOG(LogToon, Display, TEXT("[Auto] online: %s"), *Sessions.GetOnlineStatusText().ToString());
	}
}

void UToonAutoPlay::TickMatch(float DeltaTime)
{
	UWorld* World = GetWorld();
	AToonGameState* State = World->GetGameState<AToonGameState>();
	AToonPlayerController* Player = Cast<AToonPlayerController>(GetGameInstance()->GetFirstLocalPlayerController());
	AToonPlayerState* Me = Player ? Player->GetPlayerState<AToonPlayerState>() : nullptr;
	if (!State || !Player || !Me)
	{
		return;
	}

	WatchKills(*State);

#if !UE_BUILD_SHIPPING
	if (AToonGameMode* Host = World->GetAuthGameMode<AToonGameMode>(); Host && bLoseLobby && Host->GetNumPlayers() > 1)
	{
		bLoseLobby = false;
		UE_LOG(LogToon, Display, TEXT("[Auto] dropping out of the Epic lobby"));
		GetGameInstance()->GetSubsystem<UToonSessionSubsystem>()->DropLobby(FParse::Param(FCommandLine::Get(), TEXT("ToonUnnoticed")));
	}
#endif

	const EToonPhase Phase = State->GetPhase();
	if (Phase != LastPhase)
	{
		LastPhase = Phase;
		NextAction = Clock + 1.f;
		UE_LOG(LogToon, Display, TEXT("[Auto] phase %s, %d players, %d alive"), *UEnum::GetValueAsString(Phase), State->GetPlayers().Num(), State->CountAlive());
		if (Phase == EToonPhase::Countdown)
		{
			BiggestJump = BiggestJolt = Travelled = 0.f;
			LowestFuel = 1.f;
			AbilityUses = Shots = 0;
			bWasReady = false;
			LastLocation = FVector::ZeroVector;
		}
		if (Phase == EToonPhase::Results)
		{
			++RoundsPlayed;
			NextAction = Clock + 3.f;
		}
	}

	switch (Phase)
	{
	case EToonPhase::Lobby:
		if (bTouchScreen && Clock >= NextAction && DragTank(DeltaTime))
		{
			break;
		}
		if (!Taps.IsEmpty())
		{
			const UToonLobbyScreen* Lobby = Cast<UToonLobbyScreen>(Player->GetScreen());
			if (Lobby && Clock >= NextAction)
			{
				NextAction = Clock + 0.4f;
				TapLobby(*State, Lobby->IsShowingSettings());
			}
			break;
		}
		if (Task == TEXT("lobby") && Clock >= NextAction)
		{
			// Stays here and flicks through the tanks.
			NextAction = Clock + ShotEvery;
			const int32 Tank = WantedTank != INDEX_NONE ? WantedTank : LobbyTank++ % UToonData::Get().GetTanks().Num();
			if (UToonLobbyScreen* Lobby = Cast<UToonLobbyScreen>(Player->GetScreen()))
			{
				Lobby->PickTank(Tank);
				Lobby->ShowPaint(FParse::Param(FCommandLine::Get(), TEXT("ToonPaint")));
				Lobby->ShowSettings(FParse::Param(FCommandLine::Get(), TEXT("ToonSettings")));
				if (WantedColor != INDEX_NONE)
				{
					Lobby->PickLook(WantedColor, WantedSkin);
				}
			}
			if (AToonGameMode* Host = World->GetAuthGameMode<AToonGameMode>())
			{
				Host->SetMode(WantedMode);
				if (!WantedResources.IsEmpty())
				{
					Host->SetResources(WantedResources == TEXT("low") ? EToonResources::Low : WantedResources == TEXT("mid") ? EToonResources::Mid : EToonResources::High);
				}
				if (WantedArena != INDEX_NONE)
				{
					Host->SetArena(WantedArena);
				}
			}
		}
		if (RoundsPlayed >= WantedRounds && Task != TEXT("lobby"))
		{
			// The host leaves last. Otherwise the others lose it before they have seen the lobby again.
			AToonGameMode* Host = World->GetAuthGameMode<AToonGameMode>();
			if (bRejoin && Host)
			{
				LeftAt = LeftAt == 0.f && Host->GetNumPlayers() < 2 && bRejoinSeen ? Clock : LeftAt;
				bRejoinSeen |= Host->GetNumPlayers() > 1;
				bRejoinDone |= LeftAt > 0.f && Host->GetNumPlayers() > 1;
				if (!bRejoinDone && (LeftAt == 0.f || Host->GetNumPlayers() < 2))
				{
					NextAction = Clock;
					return;
				}
			}
			else if (bRejoin && LeftAt == 0.f)
			{
				if (Clock > NextAction + 6.f)
				{
					LeftAt = Clock;
					UE_LOG(LogToon, Display, TEXT("[Auto] leaving '%s' to join it again"), *LastHost);
					GetGameInstance()->GetSubsystem<UToonSessionSubsystem>()->LeaveMatch();
				}
				return;
			}
			else if (bRejoin)
			{
				UE_LOG(LogToon, Display, TEXT("[Auto] joined again after %.0f s"), Clock - LeftAt);
			}
			if (Host && Host->GetNumPlayers() > 1 && Clock < NextAction + 8.f)
			{
				return;
			}
			UE_LOG(LogToon, Display, TEXT("[Auto] finished after %d round(s)"), RoundsPlayed);
			FPlatformMisc::RequestExit(false);
			return;
		}
		if (Clock >= NextAction && Task != TEXT("lobby"))
		{
			NextAction = Clock + 1.f;
			const int32 Tank = WantedTank != INDEX_NONE ? WantedTank : FMath::RandRange(0, UToonData::Get().GetTanks().Num() - 1);
			AToonGameMode* Mode = World->GetAuthGameMode<AToonGameMode>();
			if (!Mode)
			{
				if (!Me->IsReady())
				{
					if (WantedColor != INDEX_NONE)
					{
						Player->ChooseLook(WantedColor, WantedSkin);
					}
					Player->ChooseTank(Tank);
					Player->SetReady(true);
					UE_LOG(LogToon, Display, TEXT("[Auto] ready as '%s' in lobby of %d"), *Me->GetPlayerName(), State->GetPlayers().Num());
				}
			}
			else if (Mode->GetNumPlayers() >= WantedPlayers)
			{
				if (!WantedBotLevel.IsEmpty())
				{
					Mode->SetBotLevel(WantedBotLevel == TEXT("hard") ? EToonBotLevel::Hard : WantedBotLevel == TEXT("easy") ? EToonBotLevel::Easy : EToonBotLevel::Normal);
					WantedBotLevel.Reset();
				}
				if (!WantedResources.IsEmpty())
				{
					Mode->SetResources(WantedResources == TEXT("low") ? EToonResources::Low : WantedResources == TEXT("mid") ? EToonResources::Mid : EToonResources::High);
					WantedResources.Reset();
				}
				if (Mode->GetBotCount() != WantedBots)
				{
					Mode->SetBotCount(WantedBots);
				}
				else if (State->GetMode() != WantedMode)
				{
					Mode->SetMode(WantedMode);
					Mode->SetMatchSeconds(WantedMatchSeconds > 0 ? WantedMatchSeconds : State->GetMatchSeconds());
					Mode->SetRespawnSeconds(WantedRespawn > 0 ? WantedRespawn : State->GetRespawnSeconds());
				}
				else if (WantedColor != INDEX_NONE && (Me->GetColorIndex() != WantedColor || Me->GetSkinIndex() != WantedSkin))
				{
					Player->ChooseLook(WantedColor, WantedSkin);
				}
				else if (WantedArena != INDEX_NONE && State->GetArenaIndex() != WantedArena)
				{
					Mode->SetArena(WantedArena);
				}
				else if (ArenaRound != RoundsPlayed && WantedArena == INDEX_NONE)
				{
					// A different arena every round, so a long test sees all of them.
					ArenaRound = RoundsPlayed;
					Mode->SetArena(State->GetArenaIndex() + 1);
				}
				else if (Mode->CanStart())
				{
					Player->ChooseTank(Tank);
					for (AToonPlayerState* Someone : State->GetPlayers())
					{
						if (Someone->IsABot() && WantedBotTank != INDEX_NONE)
						{
							Someone->SetTankIndex(WantedBotTank);
						}
					}
					Mode->StartRound();
				}
			}
		}
		break;

	case EToonPhase::Countdown:
		if (AToonTank* Tank = Player->GetOwnTank(); Tank && !WantedStart.IsEmpty() && Player->HasAuthority())
		{
			FString X, Y;
			WantedStart.Split(TEXT(","), &X, &Y);
			FVector Place(FCString::Atof(*X), FCString::Atof(*Y), Tank->GetActorLocation().Z);
			Tank->SetActorLocation(Place);
			for (TActorIterator<AToonBotController> It(World); bSleepyBots && It; ++It)
			{
				Place.Y += 420.;
				It->SetActorTickEnabled(false);
				It->GetPawn()->SetActorLocation(Place);
			}
			WantedStart.Reset();
		}
		break;

	case EToonPhase::Fighting:
		if (!WantedBoost.IsEmpty() && Player->HasAuthority() && Player->GetOwnTank())
		{
			for (TActorIterator<AToonTank> It(World); It; ++It)
			{
				for (int32 Type = 0; Type < int32(EToonPickupType::Count); ++Type)
				{
					// The own tank, and those of the guests
					if (It->IsPlayerControlled() && WantedBoost.Contains(UToonData::PickupKey(EToonPickupType(Type))))
					{
						It->ApplyPickup(EToonPickupType(Type));
					}
				}
			}
			WantedBoost.Reset();
		}
		if (AwayFor > 0.f && State->GetFightSeconds() > 5.f)
		{
			const float Seconds = AwayFor;
			AwayFor = 0.f;
			const bool bUnnoticed = FParse::Param(FCommandLine::Get(), TEXT("ToonUnnoticed"));
			UE_LOG(LogToon, Display, TEXT("[Auto] away for %.0f s"), Seconds);
			if (!bUnnoticed)
			{
				FCoreDelegates::ApplicationWillEnterBackgroundDelegate.Broadcast();
			}
			FPlatformProcess::Sleep(Seconds);
			if (!bUnnoticed)
			{
				FCoreDelegates::ApplicationHasEnteredForegroundDelegate.Broadcast();
			}
			UE_LOG(LogToon, Display, TEXT("[Auto] back again"));
			LastLocation = FVector::ZeroVector;
			break;
		}
		if (PauseAfter > 0.f && State->GetFightSeconds() > PauseAfter)
		{
			PauseAfter = 0.f;
			Player->TogglePause();
		}
		if (const AToonTank* Tank = Player->GetOwnTank())
		{
			if (BrainTank != Tank)
			{
				BrainTank = Tank;
				Brain.Reset(World);
				LastLocation = FVector::ZeroVector; // the way from the wreck to the new tank was not driven
				LastShot = Tank->GetShotCounter();
				UE_CLOG(State->GetFightSeconds() > 1.f, LogToon, Display, TEXT("[Auto] back in the fight with a new tank"));
			}
			FToonBrain::FControls Controls = Brain.Tick(*Tank, DeltaTime);
			if (bStill)
			{
				Controls = FToonBrain::FControls();
			}
			if (AbilityAfter > 0.f)
			{
				// Only once, and only then. Artillery shows its map first.
				Controls.bAbility = false;
				if (State->GetFightSeconds() > AbilityAfter)
				{
					AbilityAfter = MAX_flt;
					Player->PressAbility();
				}
			}
			if (bFirstPerson != Player->IsFirstPerson() && !Tank->IsDead())
			{
				Player->ToggleFirstPerson();
			}
			if (WantedZoom != INDEX_NONE && WantedZoom != Player->GetZoom() && !Tank->IsDead())
			{
				Player->CycleZoom();
			}
			if (bMap && !Player->IsMapOpen())
			{
				Player->ToggleMap();
			}
			if (Player->IsFirstPerson())
			{
				Controls.Drive = Controls.Drive.GetRotated(-Tank->GetGunYaw()); // up on the stick is where the gun points
			}
			const bool bReady = Tank->GetAbility().GetReadyFraction() >= 1.f && !Tank->GetAbility().IsOn();
			AbilityUses += bWasReady && !bReady ? 1 : 0;
			bWasReady = bReady;
			if (bTouchScreen)
			{
				PressScreen(Controls);
			}
			else
			{
				Player->SetTouchDrive(Controls.Drive);
				if (Player->UsesAimStick())
				{
					Player->SetTouchAim(AimStick(Controls, Player->IsFirstPerson()), Controls.bTrigger);
				}
				else
				{
					Player->SetTouchGun(Controls.Gun);
					Player->SetTouchTrigger(Controls.bTrigger);
				}
				if (Controls.bAbility)
				{
					Player->UseAbilityAt(Controls.Target); // skips the map
				}
			}

			// A jump further than the tank can drive in one frame means the host corrected this copy.
			const FVector Here = Tank->GetActorLocation();
			const FVector Shown = Tank->GetGroundPoint();
			if (!LastLocation.IsZero() && !Tank->IsDead())
			{
				const float Step = FVector::Dist2D(Here, LastLocation);
				Travelled += Step;
				Shots += uint8(Tank->GetShotCounter() - LastShot);
				const float Fastest = FMath::Max(Tank->GetSpec().MoveSpeed * 1.5f, float(Tank->GetVelocity().Size2D()) * 1.2f); // also while it charges
				BiggestJump = FMath::Max(BiggestJump, Step - Fastest * DeltaTime);
				BiggestJolt = FMath::Max(BiggestJolt, float(FVector::Dist2D(Shown, LastShown)) - Fastest * DeltaTime);
			}
			LastLocation = Here;
			LastShown = Shown;
			LastShot = Tank->GetShotCounter();
			LowestFuel = FMath::Min(LowestFuel, Tank->GetFuelFraction());
		}
		break;

	case EToonPhase::Results:
		if (NextAction > 0.f && Clock >= NextAction)
		{
			NextAction = 0.f;
			ReportRound();
		}
		break;

	default:
		break;
	}
}

void UToonAutoPlay::WatchKills(AToonGameState& State)
{
	if (Watched != &State)
	{
		Watched = &State;
		State.OnKill.AddWeakLambda(this, [](const FToonKill& Kill)
		{
			UE_LOG(LogToon, Display, TEXT("[Auto] %s: %s by %s"), Kill.Weapon == EToonWeapon::Tracks ? TEXT("flattened") : *StaticEnum<EToonWeapon>()->GetNameStringByValue(int64(Kill.Weapon)), *Kill.Victim, *Kill.Killer);
		});
	}
}

FVector2D UToonAutoPlay::AimStick(const FToonBrain::FControls& Controls, bool bFirstPersonView)
{
	if (!Controls.Aim.IsSet())
	{
		return FVector2D::ZeroVector;
	}
	// From above the stick points at the target. Out of the turret it says how fast the gun turns.
	return bFirstPersonView ? FVector2D(0.4, FMath::Clamp(Controls.Gun, -0.9f, 0.9f)) : FVector2D(FRotator(0.f, Controls.Aim.GetValue(), 0.f).Vector());
}

void UToonAutoPlay::PressScreen(const FToonBrain::FControls& Controls)
{
	const UGameViewportClient* Viewport = GetGameInstance()->GetGameViewportClient();
	const TSharedPtr<SViewport> Widget = Viewport ? Viewport->GetGameViewportWidget() : nullptr;
	if (!Widget)
	{
		return;
	}

	// Where a player finds the controls, measured from the corners like in SToonTouchControls. Left-handed ones have everything mirrored.
	const FVector2D Corner(Widget->GetTickSpaceGeometry().GetAbsolutePosition());
	const FVector2D Size(Widget->GetTickSpaceGeometry().GetAbsoluteSize());
	const double Scale = GetDefault<UToonScaleRule>()->GetDPIScaleBasedOnSize(Size.IntPoint());
	const UToonGameInstance* Game = Cast<UToonGameInstance>(GetGameInstance());
	const bool bMirrored = Game && Game->GetProfile().bLeftHanded;
	const auto DriveSide = [&](double X, double Y) { return Corner + FVector2D(bMirrored ? Size.X - X * Scale : X * Scale, Size.Y - Y * Scale); };
	const auto AimSide = [&](double X, double Y) { return Corner + FVector2D(bMirrored ? X * Scale : Size.X - X * Scale, Size.Y - Y * Scale); };

	// One thumb: lands first, then pushes.
	const FVector2D Stick = DriveSide(300., 300.);
	MoveFinger(0, !Controls.Drive.IsNearlyZero(), Stick + (bFingerDown[0] ? FVector2D(Controls.Drive.Y, -Controls.Drive.X) * 150. * Scale : FVector2D::ZeroVector));

	const AToonPlayerController* Player = Cast<AToonPlayerController>(GetGameInstance()->GetFirstLocalPlayerController());
	if (Player && Player->UsesTurnBar())
	{
		// The other thumb: slides sideways on the bar to turn, and down to fire.
		const FVector2D Push = bFingerDown[1] ? FVector2D(Controls.Gun * 190., Controls.bTrigger ? 100. : 0.) * Scale : FVector2D::ZeroVector;
		MoveFinger(1, Controls.bTrigger || FMath::Abs(Controls.Gun) > 0.05f, AimSide(306., 272.) + Push);
		MoveFinger(3, Controls.bAbility && !bFingerDown[3], AimSide(655., 186.)); // a short tap
	}
	else if (Player && Player->UsesAimStick())
	{
		const double AimSize = Game ? Game->GetProfile().AimStickSize : 1.;
		// The other thumb: lands on the aim stick, points, and pushes to the red edge to fire.
		const FVector2D Aim = AimStick(Controls, Player->IsFirstPerson());
		const FVector2D Push = bFingerDown[1] ? FVector2D(Aim.Y, -Aim.X) * (Controls.bTrigger ? 200. : 110.) * AimSize * Scale : FVector2D::ZeroVector;
		MoveFinger(1, !Aim.IsNearlyZero(), AimSide(306., 272.) + Push);
		MoveFinger(3, Controls.bAbility && !bFingerDown[3], AimSide(440. + 215. * AimSize, 186.)); // a short tap
	}
	else
	{
		// The other thumb: holds FIRE and slides to turn, or presses one of the gun buttons.
		const float Turn = FMath::Abs(Controls.Gun) > 0.25f ? FMath::Sign(Controls.Gun) : 0.f;
		MoveFinger(1, Controls.bTrigger, AimSide(400., 226.) + (bFingerDown[1] ? FVector2D(Turn * 100. * Scale, 0.) : FVector2D::ZeroVector));
		MoveFinger(2, !Controls.bTrigger && Turn != 0.f, AimSide((Turn < 0.f) != bMirrored ? 632. : 168., 196.));
		MoveFinger(3, Controls.bAbility && !bFingerDown[3], AimSide(216., 436.)); // a short tap
	}

	// Once in between: open the map and change the zoom, without letting go of anything else
	if (TopTaps == 0 && !bFingerDown[4] && Player && Player->IsMapOpen())
	{
		TopTaps = 1; // somebody else has opened it already
	}
	if (Player && bFingerDown[0] && TopTaps < 2)
	{
		const bool bZoom = TopTaps == 1;
		MoveFinger(4, !bFingerDown[4], Corner + FVector2D(Size.X - (bZoom ? 436. : 622.) * Scale, 74. * Scale));
		if (!bFingerDown[4])
		{
			++TopTaps;
			UE_CLOG(!bZoom, LogToon, Display, TEXT("[Auto] a finger tapped MAP while driving, the map is %s"), Player->IsMapOpen() ? TEXT("open") : TEXT("closed"));
			UE_CLOG(bZoom, LogToon, Display, TEXT("[Auto] a finger tapped ZOOM while driving, now it is step %d"), Player->GetZoom());
		}
	}
}

bool UToonAutoPlay::DragTank(float DeltaTime)
{
	constexpr float Seconds = 0.7f;
	const AToonShowroom* Showroom = AToonShowroom::Find(GetWorld());
	const UGameViewportClient* Viewport = GetGameInstance()->GetGameViewportClient();
	const TSharedPtr<SViewport> Widget = Viewport ? Viewport->GetGameViewportWidget() : nullptr;
	if (DragTime > Seconds || !Showroom || !Widget)
	{
		return false;
	}

	// From left to right over the middle of the turntable
	const FVector2D Corner(Widget->GetTickSpaceGeometry().GetAbsolutePosition());
	const double Scale = GetDefault<UToonScaleRule>()->GetDPIScaleBasedOnSize(FVector2D(Widget->GetTickSpaceGeometry().GetAbsoluteSize()).IntPoint());
	const FVector2D Finger = Corner + FVector2D(FMath::Lerp(240., 640., FMath::Min(1., DragTime / Seconds)), 330.) * Scale;
	if (DragTime == 0.f)
	{
		DragStart = Showroom->GetTurn();
	}
	DragTime += DeltaTime;
	MoveFinger(0, DragTime <= Seconds, Finger);
	if (DragTime > Seconds)
	{
		UE_LOG(LogToon, Display, TEXT("[Auto] a finger turned the tank by %.0f degrees"), FMath::Abs(FMath::FindDeltaAngleDegrees(DragStart, Showroom->GetTurn())));
		return false;
	}
	return true;
}

void UToonAutoPlay::MoveFinger(int32 Finger, bool bDown, const FVector2D& Location)
{
	FSlateApplication& Slate = FSlateApplication::Get();
	const FPlatformUserId User = IPlatformInputDeviceMapper::Get().GetPrimaryPlatformUser();
	const FInputDeviceId Device = IPlatformInputDeviceMapper::Get().GetDefaultInputDevice();
	if (bDown && !bFingerDown[Finger])
	{
		const TSharedPtr<SWindow> Window = GetGameInstance()->GetGameViewportClient()->GetWindow();
		Slate.OnTouchStarted(Window ? Window->GetNativeWindow() : nullptr, Location, 1.f, Finger, User, Device);
	}
	else if (bDown)
	{
		Slate.OnTouchMoved(Location, 1.f, Finger, User, Device);
	}
	else if (bFingerDown[Finger])
	{
		Slate.OnTouchEnded(Location, Finger, User, Device);
	}
	bFingerDown[Finger] = bDown;
}

void UToonAutoPlay::TapLobby(const AToonGameState& State, bool bSettingsOpen)
{
	const TSharedPtr<SViewport> Widget = GetGameInstance()->GetGameViewportClient()->GetGameViewportWidget();
	FString X, Y;
	if (!Widget || !Taps.IsValidIndex(NextTap) || !Taps[NextTap].Split(TEXT(":"), &X, &Y))
	{
		return;
	}
	const FVector2D Corner(Widget->GetTickSpaceGeometry().GetAbsolutePosition());
	const double Scale = GetDefault<UToonScaleRule>()->GetDPIScaleBasedOnSize(FVector2D(Widget->GetTickSpaceGeometry().GetAbsoluteSize()).IntPoint());
	const bool bUp = bFingerDown[0];
	MoveFinger(0, !bUp, Corner + FVector2D(FCString::Atof(*X), FCString::Atof(*Y)) * Scale);
	if (bUp)
	{
		UE_LOG(LogToon, Display, TEXT("[Auto] tapped %s: settings %s, %s, %d s, back after %d s, %s"), *Taps[NextTap], bSettingsOpen ? TEXT("were open") : TEXT("were closed"),
			*UEnum::GetValueAsString(State.GetMode()), State.GetMatchSeconds(), State.GetRespawnSeconds(), *UEnum::GetValueAsString(State.GetResources()));
		++NextTap;
	}
}

void UToonAutoPlay::ReportRound()
{
	const AToonGameState* State = GetWorld()->GetGameState<AToonGameState>();
	FString Text;
	for (const AToonPlayerState* Someone : State->GetRanking())
	{
		Text += FString::Printf(TEXT(" %d.%s(%s kills=%d damage=%d)"), Someone->GetPlacement(), *Someone->GetPlayerName(),
			*UToonData::Get().GetTank(Someone->GetTankIndex()).DisplayName.ToString(), Someone->GetKills(), Someone->GetDamageDealt());
		Text += State->IsTimed() ? FString::Printf(TEXT("[%d points]"), Someone->GetPoints()) : FString();
	}
	UE_LOG(LogToon, Display, TEXT("[Auto] result after %.0fs draw=%d:%s"), State->GetFightSeconds(), State->IsDraw() ? 1 : 0, *Text);
	UE_LOG(LogToon, Display, TEXT("[Auto] drove %.0f m, fired %d shells, lowest fuel %.0f%%, used the ability %d times, biggest correction %.0f cm, on the screen %.0f cm"), Travelled / 100.f, Shots, LowestFuel * 100.f, AbilityUses, FMath::Max(0.f, BiggestJump), FMath::Max(0.f, BiggestJolt));
}
