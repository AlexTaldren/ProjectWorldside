#pragma once

#include "CoreMinimal.h"
#include "PWLayout.h"
#include "Templates/Function.h"

/** Where one main base or tower stands. */
struct FPWSite
{
	const FPWLayout* Layout = nullptr;
	FVector Place = FVector::ZeroVector;

	/** Turned half way round. */
	bool bTurned = false;

	FVector ToWorld(const FVector& Local) const { return bTurned ? FVector(Place.X - Local.X, Place.Y - Local.Y, Place.Z + Local.Z) : Place + Local; }
	FVector ToLocal(const FVector& World) const { return bTurned ? FVector(Place.X - World.X, Place.Y - World.Y, World.Z - Place.Z) : World - Place; }

	/** Whether a place is between its outer walls, or this much outside them. */
	bool Covers(const FVector& World, double Margin = 0.0) const
	{
		return FMath::Max(FMath::Abs(World.X - Place.X), FMath::Abs(World.Y - Place.Y)) < Layout->HalfSize + Margin;
	}
};

/** One straight stretch of a route. */
struct FPWRouteStep
{
	/** Where it ends, on the floor. */
	FVector Place = FVector::ZeroVector;

	/** The door on the way there, as an index into the site's layout. -1 if there is none. */
	int32 Site = INDEX_NONE;
	int32 Door = INDEX_NONE;

	/** Between walls, so walk exactly along the line. */
	bool bInside = false;
};

/** What a route search needs to know about who is asking. */
struct FPWTraveller
{
	bool bVehicle = false;

	/** Everyone prefers slightly different ways, so that a crowd spreads over all the doors. */
	uint32 Seed = 0;

	/** How much longer a door makes the way for them, in centimetres. Less than 0 means that there is no way through. */
	TFunction<double(int32 Site, int32 Door)> DoorCost;

	/** Whether they can pass the shields of this site. */
	TFunction<bool(int32 Site)> PassesShields;
};

/**
 * A map of the ways between all places, for bots. It is worked out once from the layouts, and knows doors, stairs and vehicle
 * entrances. Places are on the floor, not at a soldier's middle.
 */
class FPWRouteMap
{
public:
	/** Walls are long obstacles in the open, seen from above. Stops are extra places in the open, such as the gates in those walls. */
	void Build(const TArray<FPWSite>& InSites, const TArray<FPWBox>& InWalls, const TArray<FVector>& OpenStops);

	/** Fills Out with the steps to a place. Returns false if there is no way. */
	bool Find(const FVector& From, const FVector& To, const FPWTraveller& Traveller, TArray<FPWRouteStep>& Out) const;

	/** The site that a place is inside of, or -1. */
	int32 FindSite(const FVector& Place, double Margin = 0.0) const;

	const TArray<FPWSite>& GetSites() const { return Sites; }

	/** For tests. */
	int32 CountLinks() const;

	struct FLink
	{
		int32 To = 0;
		float Length = 0.0f;
		int32 Door = INDEX_NONE;
		bool bShield = false;
		bool bWide = false;
	};

	struct FNode
	{
		FVector Place = FVector::ZeroVector;
		int32 Site = INDEX_NONE;
		bool bOutside = true;
		bool bWide = true;
		TArray<FLink> Links;
	};
	const TArray<FNode>& GetNodes() const { return Nodes; }

private:
	/** Whether a straight line in the open misses every site and wall by this much. */
	bool IsOpen(const FVector& From, const FVector& To, double Margin) const;

	/** The stops that someone at this place can walk straight to, or else the nearest one. */
	void FindNear(const FVector& Place, bool bVehicle, TArray<FLink>& Out) const;

	static constexpr double FootRadius = 42.0;
	static constexpr double VehicleRadius = 200.0;

	TArray<FPWSite> Sites;
	TArray<FPWBox> Walls;
	TArray<FNode> Nodes;
};
