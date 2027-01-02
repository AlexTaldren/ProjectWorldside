#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PWFaction.h"
#include "PWBattlefield.generated.h"

class UStaticMeshComponent;

/**
 * The first battle map: 400 by 250 metres of blocky ground with five linked bases between two homes. It is built
 * in code so that the capture fight can be played before there is a map made in the editor.
 *
 *                   North Ridge
 *                 /      |      \
 *   Compact - West Gate - Crossing - East Gate - Brood
 *                 \      |      /
 *                   South Works
 */
UCLASS()
class APWBattlefield : public AActor
{
	GENERATED_BODY()

public:
	APWBattlefield();

	virtual void BeginPlay() override;

	/** Server only. Adds the bases and every spawn spot. */
	void SpawnBases();

	/** Whose home this place is in, or None. */
	static EPWFaction GetHomeAt(const FVector& Location);

	/** The middle of a side's home. */
	static FVector GetHomeCentre(EPWFaction Faction);

	/** The closest place inside the edges of the map and under the ceiling for flyers. Margin is the distance from the edge walls. */
	static FVector KeepInside(const FVector& Location, double Margin);

	/** Where to head first on the way to a place: through the best gate, if a home wall lies between. For bots. */
	static FVector FindWay(const FVector& From, const FVector& To);

private:
	/** Server only. Two ground vehicles, two flyers and two supply vehicles for each side, in its home. */
	void SpawnVehiclePads();

	static constexpr double HalfLength = 20000.0;
	static constexpr double HalfWidth = 12500.0;
	static constexpr double Ceiling = 7000.0;

	/** Each home is the strip beyond this distance from the middle. */
	static constexpr double HomeLine = 16000.0;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Ground;

	/** Only to look at: the land beyond the edges, which flyers can see. */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> FarGround;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Edges;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Cover;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> CompactWalls;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> BroodWalls;
};
