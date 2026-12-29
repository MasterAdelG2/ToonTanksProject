#include "Game/ToonPlayerController.h"

#include "Core/ToonGameInstance.h"
#include "Core/ToonSaveGame.h"
#include "Core/ToonSettings.h"
#include "Engine/LocalPlayer.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Game/ToonCameraManager.h"
#include "Game/ToonGameMode.h"
#include "Game/ToonGameState.h"
#include "Game/ToonPlayerState.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Online/ToonSessionSubsystem.h"
#include "Tank/ToonAbility.h"
#include "Tank/ToonAim.h"
#include "Tank/ToonTank.h"
#include "Tankyard.h"
#include "UI/ToonHudScreen.h"
#include "UI/ToonLobbyScreen.h"
#include "UI/ToonPauseScreen.h"

#if PLATFORM_ANDROID
#include "Android/AndroidApplication.h"
#include "Android/AndroidJNI.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonPlayerController)

namespace
{
	/** How long a match waits for somebody who has switched to another app. */
	constexpr double AwaySeconds = 120.;

	/** How long the first answer may take after coming back. */
	constexpr double ReturnSeconds = 10.;

	/** How long the camera stays on the player's own wreck before it moves to someone else. */
	constexpr float MournSeconds = 1.8f;

	/** Free for all: it is not worth looking at somebody else when the new tank comes this soon. */
	constexpr int32 ShortRespawn = 5;

	/** Android soon freezes a game nobody sees, and then the connection breaks. This prevents it for so many seconds. 0 ends that. */
	void KeepRunning(int32 Seconds)
	{
#if PLATFORM_ANDROID
		if (JNIEnv* Env = FAndroidApplication::GetJavaEnv())
		{
			static const jmethodID Method = FJavaWrapper::FindMethod(Env, FJavaWrapper::GameActivityClassID, "AndroidThunkJava_ToonAway", "(I)V", true);
			if (Method)
			{
				FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, jint(Seconds));
			}
		}
#endif
	}

	/** A stick on a gamepad never rests at exactly zero. */
	constexpr float PadDeadZone = 0.25f;

	/** The slowest gun needs this long for the last few degrees. */
	constexpr float SettleSeconds = 0.06f;

	/** Along the gun: this much sideways does nothing, so a thumb can push up to fire without turning. */
	constexpr double SidewaysDeadZone = 0.2;

	/** An enemy close to the crosshair slows the view down, so it is easier to stay on it. */
	constexpr float TurnNearEnemy = 0.5f;

	/** Up on a stick is north, right is east. */
	float GetYaw(const FVector2D& Stick)
	{
		return float(FMath::RadiansToDegrees(FMath::Atan2(Stick.Y, Stick.X)));
	}
}

AToonPlayerController::AToonPlayerController()
{
	PlayerCameraManagerClass = AToonCameraManager::StaticClass();
	bShowMouseCursor = true;
	bEnableTouchEvents = false; // the interface handles touches itself
}

void AToonPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (!IsLocalController())
	{
		return;
	}

	FInputModeGameAndUI Mode;
	Mode.SetHideCursorDuringCapture(false);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(Mode);

	SendProfile();
	HandleStateChanged();
}

void AToonPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	if (AToonGameState* State = GetWorld() ? GetWorld()->GetGameState<AToonGameState>() : nullptr)
	{
		State->OnChanged.RemoveAll(this);
	}
	Super::EndPlay(Reason);
}

void AToonPlayerController::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();
	SendProfile();
}

void AToonPlayerController::SendProfile()
{
	const UToonGameInstance* GameInstance = GetGameInstance<UToonGameInstance>();
	if (!bProfileSent && IsLocalController() && PlayerState && GameInstance)
	{
		bProfileSent = true;
		ServerSetProfile(GameInstance->GetPlayerName(), uint8(GameInstance->GetTankIndex()), uint8(GameInstance->GetProfile().ColorIndex), uint8(GameInstance->GetProfile().SkinIndex));
	}
}

// ---------------------------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------------------------

void AToonPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	const auto MakeAction = [this](const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* Action = NewObject<UInputAction>(this, Name);
		Action->ValueType = Type;
		return Action;
	};
	DriveAction = MakeAction(TEXT("IA_Drive"), EInputActionValueType::Axis2D);
	GunAction = MakeAction(TEXT("IA_Gun"), EInputActionValueType::Axis1D);
	TriggerAction = MakeAction(TEXT("IA_Trigger"), EInputActionValueType::Boolean);
	AimAction = MakeAction(TEXT("IA_Aim"), EInputActionValueType::Axis2D);
	AbilityAction = MakeAction(TEXT("IA_Ability"), EInputActionValueType::Boolean);
	MapAction = MakeAction(TEXT("IA_Map"), EInputActionValueType::Boolean);
	ViewAction = MakeAction(TEXT("IA_View"), EInputActionValueType::Boolean);
	ZoomAction = MakeAction(TEXT("IA_Zoom"), EInputActionValueType::Boolean);
	BackAction = MakeAction(TEXT("IA_Back"), EInputActionValueType::Boolean);
	BackAction->bTriggerWhenPaused = true;

	Mapping = NewObject<UInputMappingContext>(this, TEXT("IMC_Toon"));
	const auto Map = [this](UInputAction* Action, const FKey& Key, bool bSwap = false, bool bNegate = false)
	{
		FEnhancedActionKeyMapping& Entry = Mapping->MapKey(Action, Key);
		if (bSwap)
		{
			Entry.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(Mapping));
		}
		if (bNegate)
		{
			Entry.Modifiers.Add(NewObject<UInputModifierNegate>(Mapping));
		}
	};

	// X is up the screen, Y is across it.
	Map(DriveAction, EKeys::W);
	Map(DriveAction, EKeys::S, false, true);
	Map(DriveAction, EKeys::D, true);
	Map(DriveAction, EKeys::A, true, true);
	Map(DriveAction, EKeys::Gamepad_Left2D, true);

	Map(GunAction, EKeys::Right);
	Map(GunAction, EKeys::Left, false, true);
	Map(GunAction, EKeys::E);
	Map(GunAction, EKeys::Q, false, true);
	Map(AimAction, EKeys::Gamepad_Right2D, true);

	Map(TriggerAction, EKeys::SpaceBar);
	Map(TriggerAction, EKeys::Up);
	Map(TriggerAction, EKeys::Gamepad_RightTrigger);

	Map(AbilityAction, EKeys::F);
	Map(AbilityAction, EKeys::Gamepad_LeftTrigger);
	Map(MapAction, EKeys::M);
	Map(MapAction, EKeys::Gamepad_Special_Left);
	Map(ViewAction, EKeys::V);
	Map(ViewAction, EKeys::Gamepad_RightThumbstick);
	Map(ZoomAction, EKeys::Z);
	Map(ZoomAction, EKeys::Gamepad_DPad_Up);

	Map(BackAction, EKeys::Escape);
	Map(BackAction, EKeys::Android_Back);
	Map(BackAction, EKeys::Gamepad_Special_Right);

	if (UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(InputComponent))
	{
		for (const ETriggerEvent Event : { ETriggerEvent::Triggered, ETriggerEvent::Completed, ETriggerEvent::Canceled })
		{
			Input->BindAction(DriveAction, Event, this, &AToonPlayerController::HandleDrive);
			Input->BindAction(GunAction, Event, this, &AToonPlayerController::HandleGun);
			Input->BindAction(TriggerAction, Event, this, &AToonPlayerController::HandleTrigger);
			Input->BindAction(AimAction, Event, this, &AToonPlayerController::HandleAim);
		}
		Input->BindAction(AbilityAction, ETriggerEvent::Started, this, &AToonPlayerController::PressAbility);
		Input->BindAction(MapAction, ETriggerEvent::Started, this, &AToonPlayerController::ToggleMap);
		Input->BindAction(ViewAction, ETriggerEvent::Started, this, &AToonPlayerController::ToggleFirstPerson);
		Input->BindAction(ZoomAction, ETriggerEvent::Started, this, &AToonPlayerController::CycleZoom);
		Input->BindAction(BackAction, ETriggerEvent::Started, this, &AToonPlayerController::TogglePause);
	}

	const ULocalPlayer* Local = GetLocalPlayer();
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = Local ? Local->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr)
	{
		Subsystem->AddMappingContext(Mapping, 0);
	}
}

void AToonPlayerController::HandleDrive(const FInputActionValue& Value)
{
	KeyDrive = Value.Get<FVector2D>();
}

void AToonPlayerController::HandleGun(const FInputActionValue& Value)
{
	KeyGun = Value.Get<float>();
}

void AToonPlayerController::HandleTrigger(const FInputActionValue& Value)
{
	bKeyTrigger = Value.Get<bool>();
}

void AToonPlayerController::HandleAim(const FInputActionValue& Value)
{
	PadAim = Value.Get<FVector2D>();
	PadAim = PadAim.Size() < PadDeadZone ? FVector2D::ZeroVector : PadAim.GetClampedToMaxSize(1.);
}

bool AToonPlayerController::UsesAimStick() const
{
	const UToonGameInstance* GameInstance = GetGameInstance<UToonGameInstance>();
	return !GameInstance || !GameInstance->GetProfile().bAimButtons;
}

void AToonPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);

	if (!bBoundToState)
	{
		// The game state may arrive after this controller.
		HandleStateChanged();
	}

	if (AToonTank* Tank = GetOwnTank())
	{
		if (bHostAway)
		{
			ReleaseControls(); // nobody would answer
		}
		// Seen from the turret, up on the stick is where the gun points.
		const FVector2D Drive = TouchDrive.IsNearlyZero() ? KeyDrive : TouchDrive;
		Tank->SetDriveInput(IsFirstPerson() ? Drive.GetRotated(Tank->GetGunYaw()) : Drive);
		AimGun(*Tank, DeltaTime);
		OwnTankDeadFor = Tank->IsDead() ? OwnTankDeadFor + DeltaTime : 0.f;
		bTargeting &= Tank->GetAbility().CanUse();
	}
	else
	{
		bTargeting = false;
	}
	UpdateWatched();
}

bool AToonPlayerController::WantsAimHelp() const
{
	const UToonGameInstance* GameInstance = GetGameInstance<UToonGameInstance>();
	return !GameInstance || GameInstance->GetProfile().bAimHelp;
}

void AToonPlayerController::AimGun(AToonTank& Tank, float DeltaTime)
{
	const UToonGameInstance* GameInstance = GetGameInstance<UToonGameInstance>();
	const float Sensitivity = GameInstance ? GameInstance->GetProfile().GunSensitivity : 1.f;

	float Turn = (FMath::IsNearlyZero(TouchGun) ? KeyGun : TouchGun) * Sensitivity;
	TOptional<float> Wanted; // where the gun should go, instead of turning left or right
	AToonTank* Target = nullptr;
	bool bFire = bTouchTrigger || bKeyTrigger || bTouchBarFire;
	bool bFireWhenThere = false;

	const FVector2D Aim = TouchAim.IsNearlyZero() ? PadAim : TouchAim;
	const UToonSettings& Settings = UToonSettings::Get();
	const float TankRate = FMath::Max(Tank.GetSpec().GunTurnRate, 1.f);
	const float AimSensitivity = GameInstance ? GameInstance->GetProfile().AimSensitivity : 1.f;
	float AimRate = MAX_flt;
	if (!FMath::IsNearlyZero(TouchBar))
	{
		Turn = FMath::Sign(TouchBar) * FMath::Pow(FMath::Abs(TouchBar), 1.8f) * AimSensitivity;
	}
	SteadyAim = Aim.IsNearlyZero() ? Aim : SteadyAim.IsNearlyZero(0.05) ? Aim : FMath::Vector2DInterpTo(SteadyAim, Aim, DeltaTime, 18.f);
	if (!UsesAimStick())
	{
		Turn = FMath::IsNearlyZero(Turn) ? float(Aim.Y) * Sensitivity : Turn;
	}
	else if (!Aim.IsNearlyZero())
	{
		if (!IsFirstPerson())
		{
			// A light push turns gently, a full one as fast as the player and the tank allow.
			Wanted = GetYaw(SteadyAim);
			const float Push = FMath::Min(1.f, float(Aim.Size()));
			AimRate = FMath::Max(TankRate * FMath::Lerp(0.2f, 1.f, Push * Push), Settings.GentleTurnRate) * AimSensitivity;
		}
		else if (const double Side = (FMath::Abs(SteadyAim.Y) - SidewaysDeadZone) / (1. - SidewaysDeadZone); Side > 0.)
		{
			// Out of the turret the whole picture turns with the gun, so the stick says how fast instead of where to.
			Turn = float(FMath::Sign(SteadyAim.Y) * FMath::Pow(FMath::Min(1., Side), 1.8)) * AimSensitivity;
		}
		else
		{
			Wanted = Tank.GetGunYaw();
		}
		bFireWhenThere = bTouchAimFire;
		Target = Wanted.IsSet() && WantsAimHelp() ? ToonAim::FindTarget(Tank, Wanted.GetValue(), AimTarget.Get()) : nullptr;
	}

	if (IsFirstPerson() && !FMath::IsNearlyZero(Turn))
	{
		Turn *= FMath::Min(1.f, Settings.FirstPersonTurnRate / TankRate);
		Turn *= WantsAimHelp() && ToonAim::FindTarget(Tank, Tank.GetGunYaw(), nullptr) ? TurnNearEnemy : 1.f;
	}

	if (!Aim.IsNearlyZero() || !FMath::IsNearlyZero(Turn) || !Tank.IsInControl())
	{
		QuickFor = 0.f; // the player aims again
	}
	if (QuickFor > 0.f)
	{
		// Guns that fire faster than anybody can tap get a short burst.
		const bool bDone = uint8(Tank.GetShotCounter() - ShotsBefore) >= (Tank.GetFireInterval() < 0.3f ? 3 : 1);
		Target = QuickTarget.Get();
		const bool bLost = !QuickTarget.IsExplicitlyNull() && (!Target || !ToonAim::CanHit(Tank, *Target)); // got behind a wall in the meantime
		QuickFor = bDone || bLost ? 0.f : Tank.GetAmmo() == 0 ? FMath::Min(QuickFor, 0.1f) - DeltaTime : QuickFor - DeltaTime;
		Target = QuickFor > 0.f ? Target : nullptr;
		Wanted = QuickYaw;
		bFireWhenThere = QuickFor > 0.f;
	}

	float Tolerance = Settings.AimFireAngle;
	if (Target)
	{
		Wanted = ToonAim::LeadYaw(Tank, *Target);
		Tolerance = ToonAim::GetTolerance(Tank, *Target);
	}
	if (bFireWhenThere)
	{
		// Almost there is not enough while the gun can still get closer. But a thumb and a target never stand still, so it does not wait for long.
		const float Off = Wanted.IsSet() ? FMath::Abs(FMath::FindDeltaAngleDegrees(Tank.GetGunYaw(), Wanted.GetValue())) : 0.f;
		OnTargetFor = Off <= Tolerance ? OnTargetFor + DeltaTime : 0.f;
		bFire |= Off < 0.3f || OnTargetFor > SettleSeconds;
	}
	else
	{
		OnTargetFor = 0.f;
	}

	AimTarget = Target;
	Tank.SetGunInput(Turn);
	Tank.SetAimInput(Wanted, AimRate);
	Tank.SetTrigger(bFire);
}

void AToonPlayerController::SetTouchAim(const FVector2D& Direction, bool bFire)
{
	const AToonTank* Tank = GetOwnTank();
	if (Tank && bFire && !bTouchAimFire)
	{
		ShotsBefore = Tank->GetShotCounter();
	}
	TouchAim = Direction;
	bTouchAimFire = bFire;
}

void AToonPlayerController::SetTouchBar(float Turn, bool bFire)
{
	const AToonTank* Tank = GetOwnTank();
	if (Tank && bFire && !bTouchBarFire)
	{
		ShotsBefore = Tank->GetShotCounter();
	}
	TouchBar = Turn;
	bTouchBarFire = bFire;
}

void AToonPlayerController::QuickShotAhead(bool bAfterPush)
{
	const AToonTank* Tank = GetOwnTank();
	if (Tank && !(bAfterPush && Tank->GetShotCounter() != ShotsBefore))
	{
		ShotsBefore = Tank->GetShotCounter();
		StartQuickShot(*Tank, {}, nullptr);
	}
}

bool AToonPlayerController::UsesTurnBar() const
{
	const UToonGameInstance* GameInstance = GetGameInstance<UToonGameInstance>();
	return IsFirstPerson() && GameInstance && GameInstance->GetProfile().bTurnBar;
}

void AToonPlayerController::QuickShot()
{
	if (const AToonTank* Tank = GetOwnTank())
	{
		// Out of the turret the picture must not swing round to somebody behind the player.
		AToonTank* Target = !WantsAimHelp() ? nullptr : IsFirstPerson() ? ToonAim::FindTarget(*Tank, Tank->GetGunYaw(), nullptr) : ToonAim::FindNearest(*Tank);
		ShotsBefore = Tank->GetShotCounter();
		StartQuickShot(*Tank, {}, Target);
	}
}

void AToonPlayerController::QuickShot(const FVector2D& Direction)
{
	// Only if the gun has not fired during the flick itself.
	const AToonTank* Tank = GetOwnTank();
	if (Tank && Tank->GetShotCounter() == ShotsBefore)
	{
		const float Yaw = IsFirstPerson() ? Tank->GetGunYaw() : GetYaw(Direction);
		StartQuickShot(*Tank, Yaw, WantsAimHelp() ? ToonAim::FindTarget(*Tank, Yaw, nullptr) : nullptr);
	}
}

void AToonPlayerController::StartQuickShot(const AToonTank& Tank, const TOptional<float>& Yaw, AToonTank* Target)
{
	QuickYaw = Yaw;
	QuickTarget = Target;

	// Long enough to turn all the way round and to finish loading.
	QuickFor = 180.f / FMath::Max(Tank.GetSpec().GunTurnRate, 1.f) + Tank.GetFireInterval() + 0.3f;
}

void AToonPlayerController::PressAbility()
{
	AToonTank* Tank = GetOwnTank();
	if (!Tank || Tank->IsDead())
	{
		return;
	}
	if (Tank->GetSpec().Active == EToonActive::Artillery)
	{
		bTargeting = !bTargeting && Tank->GetAbility().CanUse();
	}
	else
	{
		Tank->GetAbility().Press();
	}
}

void AToonPlayerController::UseAbilityAt(const FVector& Target)
{
	bTargeting = false;
	if (AToonTank* Tank = GetOwnTank())
	{
		Tank->GetAbility().Press(Target);
	}
}

bool AToonPlayerController::IsFirstPerson() const
{
	const AToonTank* Tank = GetWatchedTank();
	return bFirstPerson && Tank && !Tank->IsDead();
}

int32 AToonPlayerController::GetZoom() const
{
	const UToonGameInstance* GameInstance = GetGameInstance<UToonGameInstance>();
	const UToonSaveGame& Profile = GameInstance ? GameInstance->GetProfile() : *GetDefault<UToonSaveGame>();
	return FMath::Clamp(IsFirstPerson() ? Profile.GunZoom : Profile.TopZoom, 0, 2);
}

void AToonPlayerController::CycleZoom()
{
	if (UToonGameInstance* GameInstance = GetGameInstance<UToonGameInstance>())
	{
		const int32 Next = (GetZoom() + 1) % 3;
		(IsFirstPerson() ? GameInstance->EditProfile().GunZoom : GameInstance->EditProfile().TopZoom) = Next;
		GameInstance->SaveProfile();
	}
}

// ---------------------------------------------------------------------------------------------
// Watching
// ---------------------------------------------------------------------------------------------

AToonTank* AToonPlayerController::GetOwnTank() const
{
	return Cast<AToonTank>(GetPawn());
}

bool AToonPlayerController::IsWatching() const
{
	const AToonPlayerState* Me = GetPlayerState<AToonPlayerState>();
	const AToonGameState* State = GetWorld()->GetGameState<AToonGameState>();
	if (Me && State && State->HasRespawns() && State->GetPhase() == EToonPhase::Fighting && Me->IsInRound() && State->GetRespawnSeconds() <= ShortRespawn)
	{
		return false;
	}
	if (const AToonTank* Own = GetOwnTank())
	{
		return Own->IsDead() && OwnTankDeadFor > MournSeconds;
	}
	// Alive without a tank means it is still on its way from the host. Wait for it.
	return !Me || !Me->IsAlive();
}

AToonTank* AToonPlayerController::GetWatchedTank() const
{
	return IsWatching() ? Watched.Get() : GetOwnTank();
}

void AToonPlayerController::UpdateWatched()
{
	const bool bLost = !Watched.IsValid() || Watched->IsDead();
	if (IsWatching() && bLost)
	{
		WatchNext(1);
	}
}

void AToonPlayerController::WatchNext(int32 Step)
{
	TArray<AToonTank*> Alive;
	for (TActorIterator<AToonTank> It(GetWorld()); It; ++It)
	{
		if (!It->IsDead())
		{
			Alive.Add(*It);
		}
	}
	if (Alive.IsEmpty())
	{
		return; // keep looking at the last wreck
	}
	// The own team first, always in the same order.
	const AToonGameState* State = GetWorld()->GetGameState<AToonGameState>();
	const auto Order = [this, State](const AToonTank& Tank) { return Tank.GetColorIndex() + (State && State->AreFriends(PlayerState, Tank.GetPlayerState()) ? 0 : 100); };
	Alive.Sort([&Order](const AToonTank& A, const AToonTank& B) { return Order(A) < Order(B); });

	const int32 Current = Alive.IndexOfByKey(Watched.Get());
	Watched = Alive[Current == INDEX_NONE ? 0 : (Current + Step + Alive.Num()) % Alive.Num()];
}

// ---------------------------------------------------------------------------------------------
// Lobby
// ---------------------------------------------------------------------------------------------

void AToonPlayerController::ChooseTank(int32 TankIndex)
{
	if (UToonGameInstance* GameInstance = GetGameInstance<UToonGameInstance>())
	{
		GameInstance->SetTankIndex(TankIndex);
	}
	ServerChooseTank(uint8(TankIndex));
}

void AToonPlayerController::ChooseLook(int32 ColorIndex, int32 SkinIndex)
{
	if (UToonGameInstance* GameInstance = GetGameInstance<UToonGameInstance>())
	{
		GameInstance->EditProfile().ColorIndex = ColorIndex;
		GameInstance->EditProfile().SkinIndex = SkinIndex;
		GameInstance->SaveProfile();
	}
	ServerChooseLook(uint8(ColorIndex), uint8(SkinIndex));
}

void AToonPlayerController::SetReady(bool bReady)
{
	ServerSetReady(bReady);
}

void AToonPlayerController::SwitchTeam()
{
	ServerSwitchTeam();
}

void AToonPlayerController::ServerSetProfile_Implementation(const FString& Name, uint8 TankIndex, uint8 ColorIndex, uint8 SkinIndex)
{
	if (AToonGameMode* Mode = GetWorld()->GetAuthGameMode<AToonGameMode>())
	{
		// The game mode trims and cleans the name. This only stops a hacked client from sending a novel.
		Mode->SetPlayerProfile(this, Name.Left(64), TankIndex, ColorIndex, SkinIndex);
	}
}

void AToonPlayerController::ServerChooseLook_Implementation(uint8 ColorIndex, uint8 SkinIndex)
{
	if (AToonGameMode* Mode = GetWorld()->GetAuthGameMode<AToonGameMode>())
	{
		Mode->SetPlayerLook(this, ColorIndex, SkinIndex);
	}
}

void AToonPlayerController::ServerSwitchTeam_Implementation()
{
	if (AToonGameMode* Mode = GetWorld()->GetAuthGameMode<AToonGameMode>())
	{
		Mode->SwitchTeam(this);
	}
}

void AToonPlayerController::ServerChooseTank_Implementation(uint8 TankIndex)
{
	if (AToonGameMode* Mode = GetWorld()->GetAuthGameMode<AToonGameMode>())
	{
		Mode->SetPlayerTank(this, TankIndex);
	}
}

void AToonPlayerController::ServerSetReady_Implementation(bool bReady)
{
	if (AToonGameMode* Mode = GetWorld()->GetAuthGameMode<AToonGameMode>())
	{
		Mode->SetPlayerReady(this, bReady);
	}
}

// ---------------------------------------------------------------------------------------------
// Screens
// ---------------------------------------------------------------------------------------------

void AToonPlayerController::HandleStateChanged()
{
	AToonGameState* State = GetWorld()->GetGameState<AToonGameState>();
	if (!GetLocalPlayer() || !State)
	{
		return; // nobody to show a screen to
	}
	if (!bBoundToState)
	{
		bBoundToState = true;
		State->OnChanged.AddUObject(this, &AToonPlayerController::HandleStateChanged);
	}
	if (!ShownPhase.IsSet() || ShownPhase.GetValue() != State->GetPhase())
	{
		ShowScreenFor(State->GetPhase());
	}
}

void AToonPlayerController::ShowScreenFor(EToonPhase Phase)
{
	const bool bWasLobby = ShownPhase.IsSet() && ShownPhase.GetValue() == EToonPhase::Lobby;
	const bool bIsLobby = Phase == EToonPhase::Lobby;
	const bool bFirst = !ShownPhase.IsSet();
	ShownPhase = Phase;

	if (bIsLobby)
	{
		Watched = nullptr;
	}

	// Countdown, fight and results share one screen.
	if (bFirst || bWasLobby != bIsLobby)
	{
		if (Screen)
		{
			Screen->RemoveFromParent();
		}
		ReleaseControls();

		if (bIsLobby)
		{
			Screen = UToonScreen::Open<UToonLobbyScreen>(this);
		}
		else
		{
			Screen = UToonScreen::Open<UToonHudScreen>(this);
		}
	}
}

void AToonPlayerController::TogglePause()
{
	if (UToonLobbyScreen* Lobby = Cast<UToonLobbyScreen>(Screen); Lobby && Lobby->IsShowingSettings())
	{
		Lobby->ShowSettings(false);
		return;
	}
	const bool bOpen = !PauseScreen || !PauseScreen->IsInViewport();
	if (bOpen)
	{
		PauseScreen = UToonScreen::Open<UToonPauseScreen>(this, 50);
	}
	else
	{
		PauseScreen->RemoveFromParent();
		PauseScreen = nullptr;
	}

	// Bots can wait. With other people in the match, the fight goes on.
	if (GetNetMode() == NM_Standalone)
	{
		SetPause(bOpen);
	}
}

void AToonPlayerController::ReleaseControls()
{
	if (UToonHudScreen* Hud = Cast<UToonHudScreen>(Screen))
	{
		Hud->ReleaseControls();
	}
	TouchDrive = KeyDrive = FVector2D::ZeroVector;
	TouchGun = KeyGun = 0.f;
	bTouchTrigger = bKeyTrigger = false;
	PadAim = FVector2D::ZeroVector;
	SetTouchAim(FVector2D::ZeroVector, false);
	SetTouchBar(0.f, false);
	QuickFor = 0.f;
}

// ---------------------------------------------------------------------------------------------
// Other apps
// ---------------------------------------------------------------------------------------------

void AToonPlayerController::SwitchAway()
{
	ReleaseControls(); // the fingers are gone, and nobody will report that
	const AToonGameState* State = GetWorld()->GetGameState<AToonGameState>();
	if (GetNetMode() == NM_Standalone)
	{
		const bool bFight = State && (State->GetPhase() == EToonPhase::Countdown || State->GetPhase() == EToonPhase::Fighting);
		if (bFight && !(PauseScreen && PauseScreen->IsInViewport()))
		{
			TogglePause(); // time to get ready after coming back
		}
		return;
	}

	UE_LOG(LogToon, Log, TEXT("Switched to another app"));
	KeepRunning(int32(AwaySeconds));
	UToonSessionSubsystem* Sessions = GetGameInstance()->GetSubsystem<UToonSessionSubsystem>();
	for (int32 Time = 0; Time < 5; ++Time)
	{
		if (HasAuthority())
		{
			for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
			{
				if (AToonPlayerController* Guest = Cast<AToonPlayerController>(It->Get()); Guest && !Guest->IsLocalController())
				{
					Guest->ClientHostSwitchedAway();
				}
			}
		}
		else
		{
			ServerSwitchedAway();
		}
		Sessions->SendNow();
		FPlatformProcess::Sleep(0.02f);
	}
}

void AToonPlayerController::SwitchBack()
{
	KeepRunning(0);
	if (GetNetMode() == NM_Standalone)
	{
		return;
	}
	UE_LOG(LogToon, Log, TEXT("Back from another app"));
	// Nothing was received meanwhile, but that is no reason to hang up before the first answer can arrive.
	if (HasAuthority())
	{
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			if (AToonPlayerController* Guest = Cast<AToonPlayerController>(It->Get()); Guest && !Guest->IsLocalController())
			{
				Guest->BePatient(ReturnSeconds);
				Guest->ClientHostSwitchedBack();
			}
		}
	}
	else
	{
		BePatient(ReturnSeconds);
		ServerSwitchedBack();
	}
}

void AToonPlayerController::BePatient(double Seconds)
{
	PatientUntil = FPlatformTime::Seconds() + Seconds;
	if (const UNetConnection* Connection = GetNetConnection(); Connection && Connection->Driver)
	{
		Connection->Driver->InitialConnectTimeout = FMath::Max(Connection->Driver->InitialConnectTimeout, float(AwaySeconds));
	}
}

bool AToonPlayerController::UseShortConnectTimeout() const
{
	return Super::UseShortConnectTimeout() && FPlatformTime::Seconds() >= PatientUntil;
}

int32 AToonPlayerController::GetAwaySecondsLeft() const
{
	return FMath::Max(0, FMath::CeilToInt32(PatientUntil - FPlatformTime::Seconds()));
}

void AToonPlayerController::ServerSwitchedAway_Implementation()
{
	BePatient(AwaySeconds);
	if (AToonPlayerState* Me = GetPlayerState<AToonPlayerState>())
	{
		Me->SetAway(true);
	}
	if (AToonTank* Tank = GetOwnTank())
	{
		Tank->SetDriveInput(FVector2D::ZeroVector);
		Tank->SetTrigger(false);
	}
}

void AToonPlayerController::ServerSwitchedBack_Implementation()
{
	PatientUntil = 0.;
	if (AToonPlayerState* Me = GetPlayerState<AToonPlayerState>())
	{
		Me->SetAway(false);
	}
}

void AToonPlayerController::ClientHostSwitchedAway_Implementation()
{
	BePatient(AwaySeconds);
	if (!bHostAway)
	{
		UE_LOG(LogToon, Log, TEXT("The host has switched to another app"));
		bHostAway = true;
		HostAwayScreen = UToonScreen::Open<UToonHostAwayScreen>(this, 60);
	}
}

void AToonPlayerController::ClientHostSwitchedBack_Implementation()
{
	PatientUntil = 0.;
	bHostAway = false;
	if (HostAwayScreen)
	{
		HostAwayScreen->RemoveFromParent();
		HostAwayScreen = nullptr;
	}
}

void AToonPlayerController::LeaveMatch()
{
	if (UToonSessionSubsystem* Sessions = GetGameInstance()->GetSubsystem<UToonSessionSubsystem>())
	{
		Sessions->LeaveMatch();
	}
}
