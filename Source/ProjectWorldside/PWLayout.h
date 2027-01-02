#pragma once

#include "CoreMinimal.h"

/**
 * The shapes of main bases, hives and outpost towers, as plain numbers and kept free of actors. The server, every client and the
 * bots' route map all work them out from the same code, so nothing about the buildings has to be sent over the network.
 *
 * Everything is in centimetres from the middle of the place, with the ground at height 0. A main base is the same seen from
 * the left and from the right, so that neither side of the war has an advantage.
 */

enum class EPWPaint : uint8
{
	Wall,
	Partition,
	Floor,
	Trim,
	Cover,
	Count
};

/** A box whose sides follow the axes. */
struct FPWBox
{
	FVector Min = FVector::ZeroVector;
	FVector Max = FVector::ZeroVector;
	EPWPaint Paint = EPWPaint::Wall;

	/** False for thin coverings of the ground, which nothing bumps into. */
	bool bSolid = true;

	FVector GetCentre() const { return (Min + Max) * 0.5; }
	FVector GetSize() const { return Max - Min; }
};

/** A place that bots walk through. Two stops with nothing in between are linked. */
struct FPWStop
{
	FVector Place = FVector::ZeroVector;

	/** Out in the open, where it links up with the rest of the map. */
	bool bOutside = false;

	/** Has room for vehicles too. */
	bool bWide = false;
};

struct FPWSpawnPlace
{
	FVector Place = FVector::ZeroVector;
	double Yaw = 0.0;
};

struct FPWLayout
{
	/** The walls are inside this distance from the middle, along both axes. */
	double HalfSize = 0.0;

	/** Grown by the Brood: round, and with other colours. */
	bool bHive = false;

	TArray<FPWBox> Blocks;

	/** The panels of doors that are locked to enemies. Each one slides up into the wall. */
	TArray<FPWBox> Doors;

	/** Energy shields across the vehicle entrances. */
	TArray<FPWBox> Shields;

	TArray<FPWStop> Stops;
	TArray<FPWSpawnPlace> Spawns;

	/** Where the holder's spawn tubes or nests stand. */
	TArray<FVector> SpawnMachines;

	TArray<FVector> Lamps;

	/** The console in the control room, on the floor. */
	FVector Console = FVector::ZeroVector;

	/**
	 * A hole in the map's ground for the basement, if there is one. It is the same for every kind of main base, so that one can be
	 * rebuilt as another. Each fills the part that it has no use for.
	 */
	bool bBasement = false;
	FPWBox Basement;

	/** How far north of the middle the two vehicle entrances are. */
	double GateOffset = 0.0;

	/** In the courtyard of a main base. */
	FVector VehiclePad = FVector::ZeroVector;
	FVector TruckSpot = FVector::ZeroVector;
	FVector2D TruckSpotHalfSize = FVector2D::ZeroVector;

	/** Whether someone can go straight from one place to another on foot, or a vehicle with this radius. Places are on the floor. */
	bool IsClear(const FVector& From, const FVector& To, double Radius) const;

	/** Whether there is floor all the way along a straight line. */
	bool HasFloor(const FVector& From, const FVector& To) const;

	/** The first door or shield that a straight line goes through, or -1. */
	static int32 FindCrossed(const TArray<FPWBox>& Panels, const FVector& From, const FVector& To);

	static const FPWLayout& GetMainBase();
	static const FPWLayout& GetHive();
	static const FPWLayout& GetTower();
	static const FPWLayout& GetSpire();

	static constexpr double FloorHeight = 400.0;
	static constexpr double HiveGate = -2200.0;
	static constexpr double HoleHalfWidth = 1300.0;
	static constexpr double HoleSouth = -2000.0;
	static constexpr double HoleNorth = 1300.0;
};
