#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerStart.h"
#include "PWFaction.h"
#include "PWSpawnSpot.generated.h"

class APWCapturePoint;

/** A place where soldiers appear: in a faction's home, or at a base for whoever holds it. */
UCLASS()
class APWSpawnSpot : public APlayerStart
{
	GENERATED_BODY()

public:
	APWSpawnSpot(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

	/** Set for a spot in a faction's home. */
	UPROPERTY(EditAnywhere, Category = "Worldside")
	EPWFaction HomeOf = EPWFaction::None;

	/** Set for a spot at a base. */
	UPROPERTY(EditAnywhere, Category = "Worldside")
	TObjectPtr<APWCapturePoint> Point;
};
