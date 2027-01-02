#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PWEnergyRules.h"
#include "PWFaction.h"
#include "PWBaseEnergyComponent.generated.h"

DECLARE_MULTICAST_DELEGATE(FPWOnPowerChanged);

/**
 * The energy of one base. It sits on the APWCapturePoint. The rules and numbers are in FPWEnergyState.
 * Only the server changes it, and everyone is told the result.
 */
UCLASS()
class UPWBaseEnergyComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPWBaseEnergyComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** The energy of the base that this is a part of, or null. A separate actor is a part if the base is its owner. */
	static UPWBaseEnergyComponent* FindFor(const AActor* Part);

	/** For places that need no energy, such as outposts. Call it from a constructor, or on the server right after spawning. */
	void Disable() { bInUse = false; }
	bool IsInUse() const { return bInUse; }

	/** False once the energy has run out, until enough is brought back. Shields and vehicle pads need it, and respawning is slow without it. */
	bool IsPowered() const { return !bInUse || State.bPowered; }

	/** From 0 to 1. */
	float GetShare() const { return State.Energy / FPWEnergyState::Max; }
	float GetMissing() const { return bInUse ? State.GetMissing() : 0.0f; }

	/** Runs on the server and on each client when IsPowered changes. Also check IsPowered in BeginPlay, since it may have changed before. */
	FPWOnPowerChanged OnPowerChanged;

	// Server only.

	void Spend(float Amount);
	void Add(float Amount);

	/** A shot from a vehicle of this side hit the base. The holder's own shots don't count. */
	void TakeHeavyShot(float VehicleDamage, EPWFaction ShooterFaction);

	/** The base has changed hands. */
	void HandOver();

	/** Back to how the war began. */
	void ResetToStart();

	/** The box where trucks can unload, measured from the middle of the base and turned with it. Every PC must set the same one. */
	void SetUnloadZone(const FVector& LocalCentre, const FVector2D& HalfSize) { ZoneCentre = LocalCentre; ZoneHalfSize = HalfSize; }
	FVector GetUnloadCentre() const;
	bool IsInUnloadZone(const FVector& Location) const;

private:
	void Change(float NewEnergy);

	UFUNCTION()
	void OnRep_State(const FPWEnergyState& Old);

	UPROPERTY(ReplicatedUsing = OnRep_State)
	FPWEnergyState State;

	UPROPERTY(Replicated)
	bool bInUse = true;

	/** Until a base has a courtyard, this is the ground around its console. */
	FVector ZoneCentre = FVector::ZeroVector;
	FVector2D ZoneHalfSize = FVector2D(1500.0, 1500.0);
};
