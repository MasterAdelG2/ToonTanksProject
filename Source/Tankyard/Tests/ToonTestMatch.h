// A real game world with a match in it, for the automated tests.

#pragma once

#include "Arena/ToonArena.h"
#include "Core/ToonData.h"
#include "Core/ToonGameInstance.h"
#include "Core/ToonSettings.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/ToonBotController.h"
#include "Game/ToonGameMode.h"
#include "Game/ToonGameState.h"
#include "Game/ToonPlayerController.h"
#include "Game/ToonPlayerState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Tank/ToonTank.h"

#if WITH_DEV_AUTOMATION_TESTS

/** An arena with a running match and nobody at the screen. */
class FToonTestMatch
{
public:
	explicit FToonTestMatch(int32 Bots)
	{
		Game = NewObject<UToonGameInstance>(GEngine);
		Game->AddToRoot();
		Game->InitializeStandalone(TEXT("ToonMatchTest"));
		World = Game->GetWorld();

		World->SpawnActor<AToonArena>();
		World->GetWorldSettings()->DefaultGameMode = AToonGameMode::StaticClass();
		const FURL Url;
		World->SetGameMode(Url);
		World->InitializeActorsForPlay(Url);
		World->BeginPlay();

		Mode = World->GetAuthGameMode<AToonGameMode>();
		State = World->GetGameState<AToonGameState>();
		Arena = AToonArena::Find(World);
		Mode->SetArena(0);
		Mode->SetBotLevel(EToonBotLevel::Normal);
		Mode->SetBotCount(Bots);
	}

	~FToonTestMatch()
	{
		Game->Shutdown();
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
		Game->RemoveFromRoot();
	}

	void Run(float Seconds)
	{
		for (float Time = 0.f; Time < Seconds; Time += 0.05f)
		{
			++GFrameCounter;
			World->Tick(LEVELTICK_All, 0.05f);
		}
	}

	/** Hands out tanks by name before the round starts, in the order Tanks() returns them later. */
	void Give(std::initializer_list<const TCHAR*> Names)
	{
		int32 Next = 0;
		const TArray<AToonPlayerState*> Players = State->GetPlayers();
		for (const TCHAR* Name : Names)
		{
			Players[Next++]->SetTankIndex(UToonData::Get().GetTanks().IndexOfByPredicate([Name](const FToonTankRow& Row) { return Row.DisplayName.ToString() == Name; }));
		}
	}

	/** Bots stop playing, so a test can move their tanks itself. */
	void Freeze()
	{
		for (TActorIterator<AToonBotController> It(World); It; ++It)
		{
			It->SetActorTickEnabled(false);
		}
		for (AToonTank* Tank : Tanks())
		{
			Stop(Tank);
		}
		Run(0.8f);
	}

	static void Stop(AToonTank* Tank)
	{
		Tank->SetDriveInput(FVector2D::ZeroVector);
		Tank->SetGunInput(0.f);
		Tank->SetTrigger(false);
	}

	/** Puts a tank somewhere and points its gun. Yaw 90 is to the right on the screen. */
	static void Place(AToonTank* Tank, const FVector& Location, float Yaw)
	{
		Stop(Tank);
		Tank->GetCharacterMovement()->StopMovementImmediately();
		Tank->SetActorLocation(FVector(Location.X, Location.Y, Tank->GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
		Tank->GetController()->SetControlRotation(FRotator(0.f, Yaw, 0.f));
	}

	/** One shot, and time for it to land. */
	void Shoot(AToonTank* Tank, float Seconds = 1.6f)
	{
		Run(3.f); // loaded for sure
		Tank->SetTrigger(true);
		Run(0.05f);
		Tank->SetTrigger(false);
		Run(Seconds);
	}

	/** The left end of an empty strip of level ground, this many cells long and three cells high. */
	FVector FindStrip(int32 Length) const
	{
		const FToonArenaGrid& Grid = Arena->GetGrid();
		for (int32 Row = 2; Row < Grid.Height - 2; ++Row)
		{
			for (int32 Column = 1; Column + Length < Grid.Width; ++Column)
			{
				bool bFree = true;
				for (int32 Cell = 0; bFree && Cell < Length * 3; ++Cell)
				{
					const FIntPoint Here(Column + Cell / 3, Row + Cell % 3 - 1);
					bFree = !Grid.BlocksTanks(Here) && FMath::Abs(Grid.HeightAt(Grid.ToWorld(Here))) < 14.f;
				}
				if (bFree)
				{
					return Grid.ToWorld(FIntPoint(Column, Row));
				}
			}
		}
		checkf(false, TEXT("No empty strip in this arena"));
		return FVector::ZeroVector;
	}

	/** Starts a round and waits for GO. */
	bool Fight()
	{
		Mode->StartRound();
		Run(UToonSettings::Get().CountdownSeconds + 0.1f);
		return State->GetPhase() == EToonPhase::Fighting;
	}

	/** Everyone who is still alive, in the order of the player list. */
	TArray<AToonTank*> Tanks() const
	{
		TArray<AToonTank*> Result;
		for (const AToonPlayerState* Someone : State->GetPlayers())
		{
			AToonTank* Tank = Cast<AToonTank>(Someone->GetPawn());
			if (Tank && !Tank->IsDead())
			{
				Result.Add(Tank);
			}
		}
		return Result;
	}

	/** Somebody at this device, although there is no screen. Without this the engine takes them for a guest and their tank waits for the network. */
	AToonPlayerController* SpawnPlayer() const
	{
		AToonPlayerController* Someone = World->SpawnActor<AToonPlayerController>();
		Someone->SetAsLocalPlayerController();
		return Someone;
	}

	static AToonPlayerState* Player(const AToonTank* Tank) { return Tank->GetPlayerState<AToonPlayerState>(); }

	UToonGameInstance* Game = nullptr;
	UWorld* World = nullptr;
	AToonGameMode* Mode = nullptr;
	AToonGameState* State = nullptr;
	AToonArena* Arena = nullptr;
};

#endif
