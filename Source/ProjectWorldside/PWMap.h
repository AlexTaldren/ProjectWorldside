#pragma once

#include "CoreMinimal.h"
#include "PWFaction.h"
#include "PWLayout.h"
#include "PWRoutes.h"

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

	/** Who holds it when the war begins. */
	EPWFaction Holder = EPWFaction::None;

	/** Whose home is next to it. That side can always attack it. */
	EPWFaction HomeOf = EPWFaction::None;

	TArray<int32> Links;
};

/** A straight road between two places. */
struct FPWRoad
{
	FVector From = FVector::ZeroVector;
	FVector To = FVector::ZeroVector;
	double Width = 0.0;
};

/** A flat-topped hill with steep sides. Nobody can climb it, so everyone on the ground goes round. */
struct FPWHill
{
	/** What it covers on the ground. Its tiers are all inside this. */
	FPWBox Area;
	TArray<FPWBox> Tiers;
};

/** What is scattered over the open ground. */
struct FPWScatter
{
	TArray<FPWBox> Rocks;
	TArray<FPWBox> Trunks;
	TArray<FPWBox> Crowns;
};

/**
 * Where everything on the battle map is, as plain numbers and kept free of actors. The server and every client work it out from the
 * same code, so nothing about the land is sent over the network.
 *
 * The map is 4.6 by 3 kilometres. Neighbouring main bases are 1.25 kilometres apart, which is a drive of a minute and a half or a flight of
 * under a minute. That is a little more than in Planetside 1, where the closest other base was 900 metres away on average. As there, towers
 * stand about 270 metres from a main base. Soldiers are only sent to players within 150 metres, so that fights at two places don't cost each other anything.
 *
 * Everything appears twice, turned half way round the middle of the map, so that neither side has an advantage.
 */
struct FPWMap
{
	static const TArray<FPWPlannedBase>& GetPlan();

	/** The walls around both homes. The one that faces the middle has three gates. */
	static TArray<FPWBox> GetHomeWalls();
	static const TArray<FPWHill>& GetHills();

	/** From each home to the gate beside it, and from there to the next main base and to the towers. */
	static const TArray<FPWRoad>& GetRoads();
	static const FPWScatter& GetScatter();

	/** What the bots' route map has to know about the open ground: long obstacles, and places to pass them. */
	static TArray<FPWBox> GetObstacles();
	static TArray<FVector> GetStops();

	/** The place with the layout that it has at the start of a war. */
	static FPWSite GetPlannedSite(int32 Index);

	/** Beside a main base, outside the walls: where a troop vehicle and a flyer wait. */
	static FVector GetTransportPad(int32 Index) { return GetOutsidePad(Index, 1.0); }
	static FVector GetFlyerPad(int32 Index) { return GetOutsidePad(Index, -1.0); }

	/** Whose home this place is in, or None. */
	static EPWFaction GetHomeAt(const FVector& Location);

	static constexpr double HalfLength = 230000.0;
	static constexpr double HalfWidth = 150000.0;
	static constexpr double Ceiling = 15000.0;

	/** Each home is beyond this distance from the middle, and this far to both sides. */
	static constexpr double HomeLine = 210000.0;
	static constexpr double HomeHalfWidth = 20000.0;
	static constexpr double HomeGates[] = { -6000.0, 0.0, 6000.0 };

private:
	static FVector GetOutsidePad(int32 Index, double Which);
};
