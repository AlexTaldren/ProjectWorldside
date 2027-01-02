#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PWFaction.h"
#include "PWMap.h"
#include "PWBattlefield.generated.h"

class APWCapturePoint;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;

/**
 * The battle map: 4.6 by 3 kilometres of blocky land between two homes, with three main bases and six outpost towers. A main base can
 * only be attacked from a tower next to it, so the towers are fought over first. It is built in code, so that it can be played before
 * there is a map made in the editor. Where everything is, and why, is in PWMap.h.
 *
 *   Compact home ---- West Gate ------- Crossing ------- East Gate ---- Brood home
 *                    /         \       /        \       /         \
 *                 Ridge       Mill   Ford      Hollow  Works     Quarry
 */
UCLASS()
class APWBattlefield : public AActor
{
	GENERATED_BODY()

public:
	APWBattlefield();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	/** Server only. Adds the bases and every spawn spot. */
	void SpawnBases();

	/** Whose home this place is in, or None. */
	static EPWFaction GetHomeAt(const FVector& Location);

	/** The middle of a side's home. */
	static FVector GetHomeCentre(EPWFaction Faction);

	/** The closest place inside the edges of the map and under the ceiling for flyers. Margin is the distance from the edge walls. */
	static FVector KeepInside(const FVector& Location, double Margin);

	static const TArray<FPWPlannedBase>& GetPlan();

	/** How to walk or drive from anywhere to anywhere. For bots. */
	static const FPWRouteMap& GetRoutes();

	/** With the layouts that stand there now. */
	static TArray<FPWSite> GetSites();

	/** Every base says what it is when it appears, on the server and on each client, because a hive can be rebuilt. */
	static void SetHive(int32 Index, bool bHive);

	/** Server only. Puts another kind of building in the place of this one, which is destroyed. Everyone in it is moved outside. */
	static void Rebuild(APWCapturePoint& Old, bool bHive);

	/** Server only. Undoes every rebuild, for a new war. */
	static void RestoreBases(UWorld* World);

private:
	/** Server only. A base or tower with its spawn spots and its vehicle pad. */
	static APWCapturePoint* PlaceBase(UWorld* World, int32 Index, bool bHive);

	/** One bit for each place that is a hive or a spire now. */
	static uint32& GetHives();

	/** Server only. Two ground vehicles, two flyers, two supply vehicles and one for troops for each side, in its home. */
	void SpawnVehiclePads();

	static constexpr double HalfLength = FPWMap::HalfLength;
	static constexpr double HalfWidth = FPWMap::HalfWidth;
	static constexpr double Ceiling = FPWMap::Ceiling;
	static constexpr double HomeLine = FPWMap::HomeLine;

	/** In pieces, because basements are holes in it. */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Ground;
	TArray<float> GroundShades;

	/** Only to look at: the land beyond the edges, which flyers can see. */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> FarGround;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Edges;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Roads;

	/** These are on no list that is sent: each PC puts the same blocks in the same places. */
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Hills;

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Rocks;

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Trunks;

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Crowns;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> CompactWalls;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> BroodWalls;
};
