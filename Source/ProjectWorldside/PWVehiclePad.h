#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PWVehicle.h"
#include "PWVehiclePad.generated.h"

class UStaticMeshComponent;

/**
 * A place in a faction's home where a vehicle waits for a crew. Some time after it is lost, another one appears.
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

private:
	/** Server only. Runs every second. */
	void Check();

	static constexpr float SecondsToReplace = 30.0f;
	static constexpr float SecondsAbandoned = 60.0f;

	UPROPERTY(Replicated)
	EPWFaction Faction = EPWFaction::None;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Slab;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Sign;

	UPROPERTY()
	TSubclassOf<APWVehicle> VehicleClass;

	TWeakObjectPtr<APWVehicle> Vehicle;
	float SecondsEmpty = SecondsToReplace; // The first vehicle comes at once.
	float SecondsAlone = 0.0f;
};
