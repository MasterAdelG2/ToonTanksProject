// The active ability of a tank: when it can be used, what it does while it is on, and what others see of it.
// Which one a tank has is in its DT_Tanks row. How strong they are is in Project Settings > Game > Tankyard.
//
// The host decides what happens. The player's own phone starts at the touch of the button without waiting,
// because some abilities change how the tank drives and fires.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Core/ToonTypes.h"
#include "ToonAbility.generated.h"

class AToonMine;
class AToonTank;
class UStaticMeshComponent;

UCLASS()
class TANKYARD_API UToonAbility : public UActorComponent
{
	GENERATED_BODY()

public:
	UToonAbility();

	EToonActive GetKind() const;

	/** The button. Target is a place in the arena and only matters for artillery. Pressing again leaves a trench. */
	void Press(const FVector& Target = FVector::ZeroVector);

	bool CanUse() const;
	bool IsOn() const;
	bool IsOn(EToonActive Kind) const { return GetKind() == Kind && IsOn(); }

	/** Share left of what is running now. */
	float GetOnFraction() const;
	float GetSecondsUntilReady() const;

	/** 0 right after use, 1 when it can be used again. */
	float GetReadyFraction() const;

	/** The way a charging tank goes. */
	const FVector& GetChargeDirection() const { return ChargeDirection; }

	/** Looks like part of the arena: the disguise is on, and the tank has stood still without firing for a moment. */
	bool IsDisguised() const { return IsOn(EToonActive::Disguise) && QuietFor > HideAfter; }

	/** The tank fired or was hit. That gives a disguise away for a moment. */
	void MakeNoise() { QuietFor = 0.f; }

	/** Host: a stun switches off whatever needs power. */
	void Interrupt();

	/** The tank has just become another one: off, and ready in a moment. */
	void Renew();

	/** 0 on the ground, 1 completely dug in. */
	float GetTrenchDepth() const { return TrenchDepth; }

	/** Called by the tank every frame, on every machine. */
	void Advance(float DeltaTime);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** How long an ability stays on. 0 for those that are over at once. */
	static float GetSeconds(EToonActive Kind);

private:
	/** How long a tank has to be quiet before a disguise works. */
	static constexpr float HideAfter = 0.4f;

	AToonTank& Tank() const;

	void TickHost();
	void TickVisuals(float DeltaTime);

	/** True on the phone of the player who drives this tank, unless that phone is the host. */
	bool IsGuest() const;
	float ServerNow() const;

	/** Host: starts it for everybody. */
	void Begin(const FVector& Target, const FVector& Direction);
	void End();

	void StunNeighbours();
	void LayMine();
	void LaySmoke();
	void BurnInFront(float Seconds);
	void Ram();

	/** Makes a part on first use. Parts hang on the tank as it is drawn. */
	UStaticMeshComponent* ShowPart(TObjectPtr<UStaticMeshComponent>& Part, const TCHAR* MeshName, bool bShow);

	UFUNCTION(Server, Reliable)
	void ServerPress(FVector_NetQuantize Target, FVector_NetQuantizeNormal Direction);

	/** Pressing again. */
	UFUNCTION(Server, Reliable)
	void ServerEnd();

	/** The host said no: the player's phone was wrong about being ready. */
	UFUNCTION(Client, Reliable)
	void ClientRefuse(float ReadyIn);

	/** Sound and flash for everybody. */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastBegin();

	UFUNCTION()
	void OnRep_OnUntil();

	/** Server time at which it ends. 0 while it is off. */
	UPROPERTY(ReplicatedUsing = OnRep_OnUntil)
	float OnUntil = 0.f;

	/** Host: server time from which it can be used again. */
	float ReadyAt = 0.f;

	/** The same two for the player's own phone, in its own time. */
	double LocalOnUntil = 0.;
	double LocalReadyAt = 0.;

	FVector ChargeDirection = FVector::ForwardVector;

	/** Host: tanks this charge has already hit. */
	TArray<TWeakObjectPtr<AToonTank>> Rammed;
	TArray<TWeakObjectPtr<AToonMine>> Mines;
	FVector LastSmoke = FVector::ZeroVector;
	float StepDelay = 0.f;

	// What is seen
	float QuietFor = 0.f;
	float PuffDelay = 0.f;
	float SoundDelay = 0.f;
	float TrenchDepth = 0.f;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Trench;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Mirror;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> MirrorRing;
};
