#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PWVehicle.h"
#include "PWVehiclePad.generated.h"

class APWCapturePoint;
class UStaticMeshComponent;

/**
 * A place in a faction's home or at a base where a vehicle waits for a crew. Some time after it is lost, another one appears.
 * At a base it belongs to whoever holds the base, and each vehicle costs the base energy.
 * A vehicle that is left alone away from home is taken back, so that the pads don't stay empty.
 */
UCLASS()
class APWVehiclePad : public AActor
{
	GENERATED_BODY()

public:
	APWVehiclePad();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;

	/** Server only. Call it right after spawning. */
	void SetUp(EPWFaction InFaction, TSubclassOf<APWVehicle> InVehicleClass);

	/** Server only. The same for a pad at a base. Call it right after spawning, once the base is set up. */
	void SetUpAtBase(APWCapturePoint* InBase, TSubclassOf<APWVehicle> InCompactClass, TSubclassOf<APWVehicle> InBroodClass);

	APWCapturePoint* GetBase() const { return Base; }

	/** Server only. The base was rebuilt, and this pad outside its walls stays. */
	void MoveToBase(APWCapturePoint* NewBase) { Base = NewBase; }

	/** Server only. Looks after the vehicles of a pad that is about to go, because its base is rebuilt. */
	void TakeOver(const APWVehiclePad& Old);

private:
	struct FMade
	{
		TWeakObjectPtr<APWVehicle> Vehicle;
		float SecondsAlone = 0.0f;
	};

	/** Server only. Takes back a vehicle that was left alone for too long. Returns false once it is gone or destroyed. */
	bool KeepTrack(FMade& Made, float Seconds);

	/** What a pad at a base makes for this side, which may be nothing. */
	TSubclassOf<APWVehicle> GetClassFor(EPWFaction Side) const;

	/** Server only. The base may have changed hands. */
	void FollowBase();

	UFUNCTION()
	void OnRep_Faction();

	/** Server only. Runs every second. */
	void Check();

	static constexpr float SecondsToReplace = 30.0f;
	static constexpr float SecondsAbandoned = 180.0f; // Long enough to take a tower and come back.

	/** A vehicle closer than this to the middle stands on the pad. */
	static constexpr double Room = 700.0;

	UPROPERTY(ReplicatedUsing = OnRep_Faction)
	EPWFaction Faction = EPWFaction::None;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Slab;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Sign;

	UPROPERTY()
	TSubclassOf<APWVehicle> VehicleClass;

	/** For a pad at a base. */
	UPROPERTY()
	TObjectPtr<APWCapturePoint> Base;

	UPROPERTY()
	TSubclassOf<APWVehicle> CompactClass;

	UPROPERTY()
	TSubclassOf<APWVehicle> BroodClass;

	FMade Current;

	/** Vehicles that were out when the base was lost. */
	TArray<FMade> Older;
	float SecondsEmpty = SecondsToReplace; // The first vehicle comes at once.
};
