#include "PWMap.h"

namespace
{
	constexpr double MapMetre = 100.0;

	FPWBox BoxOn(const FVector& Centre, const FVector& Size)
	{
		FPWBox Box;
		Box.Min = FVector(Centre.X - Size.X / 2, Centre.Y - Size.Y / 2, Centre.Z);
		Box.Max = FVector(Centre.X + Size.X / 2, Centre.Y + Size.Y / 2, Centre.Z + Size.Z);
		return Box;
	}

	FPWBox TurnBox(const FPWBox& Box)
	{
		FPWBox Other = Box;
		Other.Min = FVector(-Box.Max.X, -Box.Max.Y, Box.Min.Z);
		Other.Max = FVector(-Box.Min.X, -Box.Min.Y, Box.Max.Z);
		return Other;
	}

	/** Always the same numbers, on every PC. */
	class FMapDice
	{
	public:
		double Between(double Low, double High)
		{
			State = State * 1664525u + 1013904223u;
			return Low + (High - Low) * ((State >> 8) / 16777216.0);
		}

	private:
		uint32 State = 20270103u;
	};

	double DistanceToRoad(const FPWRoad& Road, const FVector& Place)
	{
		const double X = Road.To.X - Road.From.X;
		const double Y = Road.To.Y - Road.From.Y;
		const double Along = FMath::Clamp(((Place.X - Road.From.X) * X + (Place.Y - Road.From.Y) * Y) / (X * X + Y * Y), 0.0, 1.0);
		return FVector::Dist2D(Place, FVector(Road.From.X + X * Along, Road.From.Y + Y * Along, 0.0));
	}

	/** How far a place is from a box, seen from above. 0 inside. */
	double DistanceToBox(const FPWBox& Box, const FVector& Place)
	{
		const double X = FMath::Max3(0.0, Box.Min.X - Place.X, Place.X - Box.Max.X);
		const double Y = FMath::Max3(0.0, Box.Min.Y - Place.Y, Place.Y - Box.Max.Y);
		return FMath::Sqrt(X * X + Y * Y);
	}
}

const TArray<FPWPlannedBase>& FPWMap::GetPlan()
{
	// The lattice links the main bases, and each home to the gate beside it. Towers aren't part of it, but
	// a side needs one next to a main base before it can attack there. Each main base has two of its own.
	// Their doors face that base. The war starts with a front: each side holds one of the towers at Crossing.
	constexpr EPWFaction Nobody = EPWFaction::None;
	constexpr EPWFaction Compact = EPWFaction::Compact;
	constexpr EPWFaction Brood = EPWFaction::Brood;
	static const TArray<FPWPlannedBase> Plan = {
		{ TEXT("West Gate"), true, false, FVector(-120000, 35000, 0), false, Compact, Compact, { 1, 2, 3 } },
		{ TEXT("Ridge Tower"), false, false, FVector(-105000, 57000, 0), false, Compact, Nobody, {} },
		{ TEXT("Mill Tower"), false, false, FVector(-112000, 9000, 0), true, Compact, Nobody, {} },
		{ TEXT("Crossing"), true, false, FVector(0, 0, 0), false, Nobody, Nobody, { 0, 6, 7, 8 } },
		{ TEXT("Quarry Tower"), false, true, FVector(105000, -57000, 0), true, Brood, Nobody, {} },
		{ TEXT("Works Tower"), false, true, FVector(112000, -9000, 0), false, Brood, Nobody, {} },
		{ TEXT("East Gate"), true, true, FVector(120000, -35000, 0), true, Brood, Brood, { 3, 4, 5 } },
		{ TEXT("Ford Tower"), false, false, FVector(-20000, -18000, 0), true, Compact, Nobody, {} },
		{ TEXT("Hollow Tower"), false, true, FVector(20000, 18000, 0), false, Brood, Nobody, {} },
	};
	return Plan;
}

FPWSite FPWMap::GetPlannedSite(int32 Index)
{
	const FPWPlannedBase& Base = GetPlan()[Index];
	FPWSite Site;
	Site.Layout = Base.bMain ? (Base.bHive ? &FPWLayout::GetHive() : &FPWLayout::GetMainBase()) : Base.bHive ? &FPWLayout::GetSpire() : &FPWLayout::GetTower();
	Site.Place = Base.Place;
	Site.bTurned = Base.bTurned;
	return Site;
}

FVector FPWMap::GetOutsidePad(int32 Index, double Which)
{
	// Beside the road. At a gate both are on the side of the home behind it, and at Crossing there is one on each side.
	constexpr double FromMiddle = 7800.0;
	constexpr double FromRoad = 2400.0;
	const FPWSite Site = GetPlannedSite(Index);
	const double Side = GetPlan()[Index].HomeOf == EPWFaction::None ? Which : -1.0;
	return Site.ToWorld(FVector(Side * FromMiddle, Site.Layout->GateOffset + Which * FromRoad, 0.0));
}

EPWFaction FPWMap::GetHomeAt(const FVector& Location)
{
	if (FMath::Abs(Location.X) < HomeLine || FMath::Abs(Location.Y) > HomeHalfWidth)
	{
		return EPWFaction::None;
	}
	return Location.X < 0.0 ? EPWFaction::Compact : EPWFaction::Brood;
}

TArray<FPWBox> FPWMap::GetHomeWalls()
{
	constexpr double GateHalfWidth = 1000.0;
	constexpr double Height = 500.0;
	TArray<FPWBox> Walls;
	for (const double Side : { -1.0, 1.0 })
	{
		const auto Add = [&Walls](double X0, double X1, double Y0, double Y1)
		{
			FPWBox Piece;
			Piece.Min = FVector(FMath::Min(X0, X1), Y0, 0.0);
			Piece.Max = FVector(FMath::Max(X0, X1), Y1, Height);
			Walls.Add(Piece);
		};
		const double Line = Side * HomeLine;
		double From = -HomeHalfWidth;
		for (const double Gate : HomeGates)
		{
			Add(Line - 50.0, Line + 50.0, From, Gate - GateHalfWidth);
			From = Gate + GateHalfWidth;
		}
		Add(Line - 50.0, Line + 50.0, From, HomeHalfWidth);
		for (const double End : { -1.0, 1.0 })
		{
			Add(Line, Side * HalfLength, End * HomeHalfWidth - 50.0, End * HomeHalfWidth + 50.0);
		}
	}
	return Walls;
}

const TArray<FPWHill>& FPWMap::GetHills()
{
	// In metres. They keep one place from being seen from the next, and split the land between the roads into valleys.
	struct FShape { double X, Y, Long, Wide, High; };
	static const FShape Shapes[] = {
		// Between West Gate and Crossing.
		{ -650, 520, 260, 160, 35 },
		{ -600, -150, 220, 180, 28 },
		{ -330, 400, 140, 110, 20 },
		// Between the home and West Gate.
		{ -1650, -350, 300, 200, 40 },
		{ -1600, 620, 240, 220, 32 },
		// The flanks.
		{ -150, 720, 300, 180, 40 },
		{ -900, -650, 320, 200, 38 },
		{ -200, -1070, 350, 220, 45 },
		{ -1300, 1100, 400, 220, 42 },
		{ -1900, -950, 300, 300, 38 },
		{ -560, 1150, 260, 200, 30 },
		{ -1420, -1130, 200, 160, 26 },
		{ -2000, 1000, 220, 260, 34 },
	};
	static const TArray<FPWHill> Hills = []
	{
		TArray<FPWHill> Made;
		FMapDice Dice;
		for (const FShape& Shape : Shapes)
		{
			FPWHill Hill;
			const FVector Centre(Shape.X * MapMetre, Shape.Y * MapMetre, 0.0);
			const FVector Size(Shape.Long * MapMetre, Shape.Wide * MapMetre, Shape.High * MapMetre);
			Hill.Area = BoxOn(Centre, Size);
			// Three tiers, each smaller than the one below and a little off its middle.
			constexpr double Shares[] = { 1.0, 0.78, 0.5 };
			constexpr double Tops[] = { 0.45, 0.75, 1.0 };
			FVector Middle = Centre;
			for (int32 Tier = 0; Tier < 3; ++Tier)
			{
				if (Tier > 0)
				{
					const double Room = (Shares[Tier - 1] - Shares[Tier]) * 0.35;
					Middle.X += Size.X * Dice.Between(-Room, Room);
					Middle.Y += Size.Y * Dice.Between(-Room, Room);
				}
				Hill.Tiers.Add(BoxOn(Middle, FVector(Size.X * Shares[Tier], Size.Y * Shares[Tier], Size.Z * Tops[Tier])));
			}
			FPWHill Other;
			Other.Area = TurnBox(Hill.Area);
			for (const FPWBox& Tier : Hill.Tiers)
			{
				Other.Tiers.Add(TurnBox(Tier));
			}
			Made.Add(Hill);
			Made.Add(Other);
		}
		return Made;
	}();
	return Hills;
}

const TArray<FPWRoad>& FPWMap::GetRoads()
{
	static const TArray<FPWRoad> Roads = []
	{
		constexpr double Main = 1400.0;
		constexpr double Track = 700.0;
		constexpr double Beyond = 5500.0; // In front of a vehicle entrance.
		const auto Entrance = [](int32 Index, double Side)
		{
			const FPWSite Site = GetPlannedSite(Index);
			return Site.ToWorld(FVector((Site.bTurned ? -Side : Side) * Beyond, Site.Layout->GateOffset, 0.0));
		};
		TArray<FPWRoad> Made;
		const auto Add = [&Made](const FVector& From, const FVector& To, double Width)
		{
			FPWRoad Road;
			Road.From = From;
			Road.To = To;
			Road.Width = Width;
			Made.Add(Road);
		};
		constexpr int32 West = 0;
		constexpr int32 Middle = 3;
		constexpr int32 East = 6;
		Add(FVector(-HomeLine, 0, 0), Entrance(West, -1.0), Main);
		Add(Entrance(West, 1.0), Entrance(Middle, -1.0), Main);
		Add(Entrance(Middle, 1.0), Entrance(East, -1.0), Main);
		Add(Entrance(East, 1.0), FVector(HomeLine, 0, 0), Main);
		// A track from every tower to the nearer entrance of its main base.
		for (const int32 Base : { West, Middle, East })
		{
			for (const int32 Link : GetPlan()[Base].Links)
			{
				if (!GetPlan()[Link].bMain)
				{
					const FVector Tower = GetPlan()[Link].Place;
					const FVector Left = Entrance(Base, -1.0);
					const FVector Right = Entrance(Base, 1.0);
					const FVector To = FVector::Dist2D(Tower, Left) < FVector::Dist2D(Tower, Right) ? Left : Right;
					Add(Tower + (To - Tower).GetSafeNormal2D() * 1200.0, To, Track);
				}
			}
		}
		return Made;
	}();
	return Roads;
}

const FPWScatter& FPWMap::GetScatter()
{
	static const FPWScatter Scatter = []
	{
		constexpr double Cell = 5000.0;
		constexpr double Busy = 25000.0; // This close to a road or a base there is more cover.
		FPWScatter Made;
		FMapDice Dice;
		const auto FindRoom = [](const FVector& Place)
		{
			// How much room there is for something to stand here without being in the way.
			double Room = FMath::Min(HalfLength - FMath::Abs(Place.X), HalfWidth - FMath::Abs(Place.Y)) - 1500.0;
			for (const FPWRoad& Road : GetRoads())
			{
				Room = FMath::Min(Room, DistanceToRoad(Road, Place) - Road.Width / 2 - 500.0);
			}
			for (const FPWHill& Hill : GetHills())
			{
				Room = FMath::Min(Room, DistanceToBox(Hill.Area, Place) - 1500.0);
			}
			for (int32 Index = 0; Index < GetPlan().Num(); ++Index)
			{
				const FPWPlannedBase& Base = GetPlan()[Index];
				const double Away = FMath::Max(FMath::Abs(Place.X - Base.Place.X), FMath::Abs(Place.Y - Base.Place.Y));
				Room = FMath::Min(Room, Away - (Base.bMain ? 7000.0 : 2000.0));
				if (Base.bMain)
				{
					Room = FMath::Min(Room, FVector::Dist2D(Place, GetTransportPad(Index)) - 1500.0);
					Room = FMath::Min(Room, FVector::Dist2D(Place, GetFlyerPad(Index)) - 1500.0);
				}
			}
			// The homes, and the ground in front of their gates.
			const double FromHome = FMath::Max(HomeLine - 4000.0 - FMath::Abs(Place.X), FMath::Abs(Place.Y) - HomeHalfWidth - 1500.0);
			return FMath::Min(Room, FromHome);
		};
		const auto FindBusy = [](const FVector& Place)
		{
			double Nearest = HalfLength;
			for (const FPWRoad& Road : GetRoads())
			{
				Nearest = FMath::Min(Nearest, DistanceToRoad(Road, Place));
			}
			return Nearest;
		};
		const auto Add = [](TArray<FPWBox>& List, const FPWBox& Box)
		{
			List.Add(Box);
			List.Add(TurnBox(Box));
		};
		for (double X = -HalfLength + Cell / 2; X < 0.0; X += Cell)
		{
			for (double Y = -HalfWidth + Cell / 2; Y < HalfWidth; Y += Cell)
			{
				// Always throw the same number of dice for a cell, so that a change in one place leaves the rest as it was.
				const FVector Place(X + Dice.Between(-0.35, 0.35) * Cell, Y + Dice.Between(-0.35, 0.35) * Cell, 0.0);
				const double Chance = Dice.Between(0.0, 1.0);
				const double Kind = Dice.Between(0.0, 1.0);
				const double Long = Dice.Between(2.0, 9.0) * MapMetre;
				const double Wide = Dice.Between(2.0, 6.0) * MapMetre;
				const double High = Dice.Between(1.4, 5.0) * MapMetre;
				const double Beside = Dice.Between(-1.0, 1.0);
				const double Room = FindRoom(Place);
				if (Chance > (FindBusy(Place) < Busy ? 0.7 : 0.3))
				{
					continue;
				}
				if (Kind < 0.55)
				{
					if (Room > 600.0)
					{
						Add(Made.Rocks, BoxOn(Place, FVector(Long, Wide, High)));
						// A lower one that leans against it.
						Add(Made.Rocks, BoxOn(Place + FVector(Long * 0.5, Wide * 0.5 * Beside, 0.0), FVector(Wide, Long * 0.6, High * 0.5)));
					}
					continue;
				}
				// A few trees.
				const int32 Trees = Kind < 0.75 ? 1 : 3;
				for (int32 Tree = 0; Tree < Trees; ++Tree)
				{
					constexpr double Apart = 900.0;
					const FVector Foot = Place + FVector(Apart * (Tree - 1), Apart * Beside * (Tree % 2 == 0 ? 1.0 : -1.0), 0.0);
					if (Room > 1500.0 || (Trees == 1 && Room > 300.0))
					{
						const double Tall = High * 0.6 + 350.0 + 60.0 * Tree;
						Add(Made.Trunks, BoxOn(Foot, FVector(50, 50, Tall)));
						Add(Made.Crowns, BoxOn(Foot + FVector(0, 0, Tall), FVector(380, 380, 260)));
						Add(Made.Crowns, BoxOn(Foot + FVector(0, 0, Tall + 260), FVector(230, 230, 200)));
					}
				}
			}
		}
		return Made;
	}();
	return Scatter;
}

TArray<FPWBox> FPWMap::GetObstacles()
{
	TArray<FPWBox> Obstacles = GetHomeWalls();
	for (const FPWHill& Hill : GetHills())
	{
		Obstacles.Add(Hill.Area);
	}
	return Obstacles;
}

TArray<FVector> FPWMap::GetStops()
{
	TArray<FVector> Stops;
	// On both sides of every gate in the home walls.
	constexpr double Beyond = 600.0;
	for (const double Line : { -HomeLine, HomeLine })
	{
		for (const double Gate : HomeGates)
		{
			Stops.Add(FVector(Line - Beyond, Gate, 0.0));
			Stops.Add(FVector(Line + Beyond, Gate, 0.0));
		}
		for (const double End : { -1.0, 1.0 })
		{
			Stops.Add(FVector(Line - FMath::Sign(Line) * Beyond, End * (HomeHalfWidth + Beyond), 0.0));
		}
	}
	// At the corners of every hill.
	constexpr double Away = 800.0;
	for (const FPWHill& Hill : GetHills())
	{
		for (const double X : { Hill.Area.Min.X - Away, Hill.Area.Max.X + Away })
		{
			for (const double Y : { Hill.Area.Min.Y - Away, Hill.Area.Max.Y + Away })
			{
				Stops.Add(FVector(X, Y, 0.0));
			}
		}
	}
	return Stops;
}
