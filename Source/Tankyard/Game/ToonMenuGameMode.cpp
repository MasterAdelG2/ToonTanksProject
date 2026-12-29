#include "Game/ToonMenuGameMode.h"

#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Game/ToonCameraManager.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Online/ToonSessionSubsystem.h"
#include "UI/ToonMenuScreen.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonMenuGameMode)

AToonMenuGameMode::AToonMenuGameMode()
{
	PlayerControllerClass = AToonMenuController::StaticClass();
	DefaultPawnClass = nullptr;
	SpectatorClass = nullptr;
}

AToonMenuController::AToonMenuController()
{
	PlayerCameraManagerClass = AToonCameraManager::StaticClass();
	bShowMouseCursor = true;
	bEnableTouchEvents = false;
}

void AToonMenuController::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocalController())
	{
		return;
	}

	if (UToonSessionSubsystem* Sessions = GetGameInstance()->GetSubsystem<UToonSessionSubsystem>())
	{
		Sessions->HandleReturnedToMenu();
	}

	FInputModeGameAndUI Mode;
	Mode.SetHideCursorDuringCapture(false);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(Mode);

	Menu = UToonScreen::Open<UToonMenuScreen>(this);
}

void AToonMenuController::SetupInputComponent()
{
	Super::SetupInputComponent();

	BackAction = NewObject<UInputAction>(this, TEXT("IA_Back"));
	BackAction->ValueType = EInputActionValueType::Boolean;
	Mapping = NewObject<UInputMappingContext>(this, TEXT("IMC_Menu"));
	Mapping->MapKey(BackAction, EKeys::Escape);
	Mapping->MapKey(BackAction, EKeys::Android_Back);
	Mapping->MapKey(BackAction, EKeys::Gamepad_FaceButton_Right);

	if (UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(InputComponent))
	{
		Input->BindAction(BackAction, ETriggerEvent::Started, this, &AToonMenuController::HandleBack);
	}
	const ULocalPlayer* Local = GetLocalPlayer();
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = Local ? Local->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr)
	{
		Subsystem->AddMappingContext(Mapping, 0);
	}
}

void AToonMenuController::HandleBack()
{
	if (Menu)
	{
		Menu->GoBack();
	}
}
