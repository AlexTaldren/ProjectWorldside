#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PWFaction.h"
#include "PWBattlefield.generated.h"

class APWCapturePoint;
class FPWRouteMap;
struct FPWBox;
struct FPWSite;
class UStaticMeshComponent;

/** One main base or tower on the map. Its number in the list is also the number of its APWCapturePoint. */
struct FPWPlannedBase
{
	const TCHAR* Name = TEXT("");
	bool bMain = false;

	/** Built in the Brood's way. Places are built like the faction whose home they are near. */
	bool bHive = false;
	FVector Place = FVector::ZeroVector;

	/** Turned half way round. */
	bool bTurned = false;

	/** Who holds it when the war begins, and whose home is next to it. */
	EPWFaction Side = EPWFaction::None;

	TArray<int32> Links;
};

/**
 * The battle map: 700 by 360 metres of blocky ground between two homes, with three main bases and four outpost towers. A main base can
 * only be attacked from a tower next to it, so the towers are fought over first. It is built in code, so that it can be played before
 * there is a map made in the editor.
 *
 *                 Ridge Tower ------ Quarry Tower
 *                /           \      /            \
 *   Compact - West Gate      Crossing       East Gate - Brood
 *                \           /      \            /
 *                 Mill Tower ------- Works Tower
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

	/** The walls in front of both homes, each with three gates between its pieces. */
	static TArray<FPWBox> GetHomeWalls();

	/** Server only. Two ground vehicles, two flyers and two supply vehicles for each side, in its home. */
	void SpawnVehiclePads();

	static constexpr double HalfLength = 35000.0;
	static constexpr double HalfWidth = 18000.0;
	static constexpr double Ceiling = 7000.0;

	/** Each home is the strip beyond this distance from the middle. */
	static constexpr double HomeLine = 31000.0;

	/** In pieces, because basements are holes in it. */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Ground;

	/** Only to look at: the land beyond the edges, which flyers can see. */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> FarGround;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Edges;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Cover;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> CompactWalls;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> BroodWalls;
};
