#include "PWRoutes.h"

namespace
{
	/** Whether a line passes over a box that is this much bigger on every side, seen from above. */
	bool PassesOver(const FVector& Min, const FVector& Max, double Margin, const FVector& From, const FVector& To)
	{
		double Enter = 0.0;
		double Leave = 1.0;
		const double Starts[] = { From.X, From.Y };
		const double Moves[] = { To.X - From.X, To.Y - From.Y };
		const double Lows[] = { Min.X - Margin, Min.Y - Margin };
		const double Highs[] = { Max.X + Margin, Max.Y + Margin };
		for (int32 Axis = 0; Axis < 2; ++Axis)
		{
			if (FMath::Abs(Moves[Axis]) < 1.e-6)
			{
				if (Starts[Axis] <= Lows[Axis] || Starts[Axis] >= Highs[Axis])
				{
					return false;
				}
				continue;
			}
			const double First = (Lows[Axis] - Starts[Axis]) / Moves[Axis];
			const double Second = (Highs[Axis] - Starts[Axis]) / Moves[Axis];
			Enter = FMath::Max(Enter, FMath::Min(First, Second));
			Leave = FMath::Min(Leave, FMath::Max(First, Second));
		}
		return Enter < Leave;
	}

	/** A number from 1 to 1.4 that is always the same for the same traveller and link. */
	double Taste(uint32 Seed, int32 From, int32 To)
	{
		uint32 Hash = Seed * 2654435761u ^ static_cast<uint32>(From) * 73856093u ^ static_cast<uint32>(To) * 19349663u;
		Hash ^= Hash >> 15;
		Hash *= 2246822519u;
		Hash ^= Hash >> 13;
		return 1.0 + 0.4 * (Hash % 1000u) / 1000.0;
	}
}

void FPWRouteMap::Build(const TArray<FPWSite>& InSites, const TArray<FPWBox>& InWalls, const TArray<FVector>& OpenStops)
{
	constexpr double LongestInside = 3000.0;
	Sites = InSites;
	Walls = InWalls;
	Nodes.Reset();

	// Inside a kind of site the links are always the same, so they are worked out once for each layout.
	struct FKnown
	{
		const FPWLayout* Layout;
		TArray<TArray<FLink>> Links;
	};
	TArray<FKnown> Known;
	for (int32 Site = 0; Site < Sites.Num(); ++Site)
	{
		const FPWLayout& Layout = *Sites[Site].Layout;
		const int32 Count = Layout.Stops.Num();
		int32 Kind = 0;
		while (Kind < Known.Num() && Known[Kind].Layout != &Layout)
		{
			++Kind;
		}
		if (Kind == Known.Num())
		{
			FKnown New;
			New.Layout = &Layout;
			New.Links.SetNum(Count);
			for (int32 A = 0; A < Count; ++A)
			{
				for (int32 B = A + 1; B < Count; ++B)
				{
					const FPWStop& From = Layout.Stops[A];
					const FPWStop& To = Layout.Stops[B];
					const double Length = FVector::Dist(From.Place, To.Place);
					if ((From.bOutside && To.bOutside) || Length > LongestInside || !Layout.IsClear(From.Place, To.Place, FootRadius) || !Layout.HasFloor(From.Place, To.Place))
					{
						continue;
					}
					FLink Link;
					Link.Length = static_cast<float>(Length);
					Link.Door = FPWLayout::FindCrossed(Layout.Doors, From.Place, To.Place);
					Link.bShield = FPWLayout::FindCrossed(Layout.Shields, From.Place, To.Place) != INDEX_NONE;
					Link.bWide = From.bWide && To.bWide && Layout.IsClear(From.Place, To.Place, VehicleRadius);
					Link.To = B;
					New.Links[A].Add(Link);
					Link.To = A;
					New.Links[B].Add(Link);
				}
			}
			Known.Add(New);
		}
		const int32 First = Nodes.Num();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			FNode Node;
			Node.Place = Sites[Site].ToWorld(Layout.Stops[Index].Place);
			Node.Site = Site;
			Node.bOutside = Layout.Stops[Index].bOutside;
			Node.bWide = Layout.Stops[Index].bWide;
			Node.Links = Known[Kind].Links[Index];
			for (FLink& Link : Node.Links)
			{
				Link.To += First;
			}
			Nodes.Add(Node);
		}
	}
	for (const FVector& Stop : OpenStops)
	{
		FNode Node;
		Node.Place = Stop;
		Nodes.Add(Node);
	}

	for (int32 A = 0; A < Nodes.Num(); ++A)
	{
		for (int32 B = A + 1; B < Nodes.Num(); ++B)
		{
			if (Nodes[A].bOutside && Nodes[B].bOutside && IsOpen(Nodes[A].Place, Nodes[B].Place, FootRadius))
			{
				FLink Link;
				Link.Length = static_cast<float>(FVector::Dist(Nodes[A].Place, Nodes[B].Place));
				Link.bWide = Nodes[A].bWide && Nodes[B].bWide && IsOpen(Nodes[A].Place, Nodes[B].Place, VehicleRadius);
				Link.To = B;
				Nodes[A].Links.Add(Link);
				Link.To = A;
				Nodes[B].Links.Add(Link);
			}
		}
	}
}

int32 FPWRouteMap::CountLinks() const
{
	int32 Count = 0;
	for (const FNode& Node : Nodes)
	{
		Count += Node.Links.Num();
	}
	return Count / 2;
}

int32 FPWRouteMap::FindSite(const FVector& Place, double Margin) const
{
	for (int32 Site = 0; Site < Sites.Num(); ++Site)
	{
		if (Sites[Site].Covers(Place, Margin))
		{
			return Site;
		}
	}
	return INDEX_NONE;
}

bool FPWRouteMap::IsOpen(const FVector& From, const FVector& To, double Margin) const
{
	for (const FPWSite& Site : Sites)
	{
		const FVector Half(Site.Layout->HalfSize, Site.Layout->HalfSize, 0.0);
		if (PassesOver(Site.Place - Half, Site.Place + Half, Margin, From, To))
		{
			return false;
		}
	}
	for (const FPWBox& Wall : Walls)
	{
		if (PassesOver(Wall.Min, Wall.Max, Margin, From, To))
		{
			return false;
		}
	}
	return true;
}

void FPWRouteMap::FindNear(const FVector& Place, bool bVehicle, TArray<FLink>& Out) const
{
	// Someone who stands close to a wall is still let through, so these are tighter than the links between stops.
	constexpr double TightFoot = 20.0;
	constexpr double TightVehicle = 150.0;
	const double Radius = bVehicle ? TightVehicle : TightFoot;
	const int32 Here = FindSite(Place);
	int32 Nearest = INDEX_NONE;
	double NearestDistance = TNumericLimits<double>::Max();
	for (int32 Index = 0; Index < Nodes.Num(); ++Index)
	{
		const FNode& Node = Nodes[Index];
		if (bVehicle && !Node.bWide)
		{
			continue;
		}
		const double Distance = FVector::Dist(Place, Node.Place);
		if (Distance < NearestDistance)
		{
			NearestDistance = Distance;
			Nearest = Index;
		}
		FLink Link;
		Link.To = Index;
		Link.Length = static_cast<float>(Distance);
		if (Here != INDEX_NONE && Node.Site == Here)
		{
			const FPWSite& Site = Sites[Here];
			const FVector From = Site.ToLocal(Place);
			const FVector To = Site.ToLocal(Node.Place);
			if (!Site.Layout->IsClear(From, To, Radius) || !Site.Layout->HasFloor(From, To))
			{
				continue;
			}
			Link.Door = FPWLayout::FindCrossed(Site.Layout->Doors, From, To);
			Link.bShield = FPWLayout::FindCrossed(Site.Layout->Shields, From, To) != INDEX_NONE;
			Out.Add(Link);
		}
		else if (Here == INDEX_NONE && Node.bOutside && IsOpen(Place, Node.Place, bVehicle ? 0.0 : Radius))
		{
			Out.Add(Link);
		}
	}
	if (Out.Num() == 0 && Nearest != INDEX_NONE)
	{
		FLink Link;
		Link.To = Nearest;
		Link.Length = static_cast<float>(NearestDistance);
		Out.Add(Link);
	}
}

bool FPWRouteMap::Find(const FVector& From, const FVector& To, const FPWTraveller& Traveller, TArray<FPWRouteStep>& Out) const
{
	Out.Reset();
	const int32 FromSite = FindSite(From);
	const int32 ToSite = FindSite(To);
	bool bStraight = false;
	if (FromSite == ToSite)
	{
		if (FromSite == INDEX_NONE)
		{
			bStraight = IsOpen(From, To, Traveller.bVehicle ? VehicleRadius : FootRadius);
		}
		else
		{
			const FPWSite& Site = Sites[FromSite];
			const FVector A = Site.ToLocal(From);
			const FVector B = Site.ToLocal(To);
			bStraight = Site.Layout->IsClear(A, B, Traveller.bVehicle ? VehicleRadius : FootRadius) && Site.Layout->HasFloor(A, B)
				&& FPWLayout::FindCrossed(Site.Layout->Doors, A, B) == INDEX_NONE && FPWLayout::FindCrossed(Site.Layout->Shields, A, B) == INDEX_NONE;
		}
	}
	FPWRouteStep Last;
	Last.Place = To;
	Last.bInside = ToSite != INDEX_NONE;
	if (bStraight)
	{
		Out.Add(Last);
		return true;
	}

	TArray<FLink> Starts;
	TArray<FLink> Ends;
	FindNear(From, Traveller.bVehicle, Starts);
	FindNear(To, Traveller.bVehicle, Ends);

	struct FReached
	{
		double Cost = TNumericLimits<double>::Max();
		int32 Before = INDEX_NONE;
		int32 Door = INDEX_NONE;
		bool bDone = false;
	};
	TArray<FReached> Reached;
	Reached.SetNum(Nodes.Num());
	TArray<int32> Open;
	const auto Reach = [&](int32 Before, const FLink& Link, int32 Site, double CostBefore)
	{
		double Extra = 0.0;
		if (Link.Door != INDEX_NONE)
		{
			Extra = Traveller.DoorCost(Site, Link.Door);
		}
		if (Extra < 0.0 || (Link.bShield && !Traveller.PassesShields(Site)))
		{
			return;
		}
		const double Cost = CostBefore + Link.Length * Taste(Traveller.Seed, Before, Link.To) + Extra;
		FReached& Node = Reached[Link.To];
		if (!Node.bDone && Cost < Node.Cost)
		{
			if (Node.Before == INDEX_NONE && Node.Cost == TNumericLimits<double>::Max())
			{
				Open.Add(Link.To);
			}
			Node.Cost = Cost;
			Node.Before = Before;
			Node.Door = Link.Door;
		}
	};
	for (const FLink& Link : Starts)
	{
		Reach(INDEX_NONE, Link, FromSite, 0.0);
	}

	// The end is not a stop itself, so remember the best way to it so far.
	double BestCost = TNumericLimits<double>::Max();
	int32 BestEnd = INDEX_NONE;
	int32 BestEndDoor = INDEX_NONE;
	while (Open.Num() > 0)
	{
		int32 Pick = 0;
		double Lowest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Open.Num(); ++Index)
		{
			const double Guess = Reached[Open[Index]].Cost + FVector::Dist(Nodes[Open[Index]].Place, To);
			if (Guess < Lowest)
			{
				Lowest = Guess;
				Pick = Index;
			}
		}
		if (Lowest >= BestCost)
		{
			break;
		}
		const int32 Current = Open[Pick];
		Open.RemoveAtSwap(Pick);
		Reached[Current].bDone = true;
		const double Cost = Reached[Current].Cost;
		for (const FLink& End : Ends)
		{
			if (End.To != Current || (End.bShield && !Traveller.PassesShields(ToSite)))
			{
				continue;
			}
			const double Extra = End.Door != INDEX_NONE ? Traveller.DoorCost(ToSite, End.Door) : 0.0;
			if (Extra >= 0.0 && Cost + End.Length + Extra < BestCost)
			{
				BestCost = Cost + End.Length + Extra;
				BestEnd = Current;
				BestEndDoor = End.Door;
			}
		}
		for (const FLink& Link : Nodes[Current].Links)
		{
			if (!Traveller.bVehicle || Link.bWide)
			{
				Reach(Current, Link, Nodes[Current].Site, Cost);
			}
		}
	}
	if (BestEnd == INDEX_NONE)
	{
		return false;
	}

	Last.Door = BestEndDoor;
	Last.Site = BestEndDoor != INDEX_NONE ? ToSite : INDEX_NONE;
	Out.Add(Last);
	for (int32 Index = BestEnd; Index != INDEX_NONE; Index = Reached[Index].Before)
	{
		FPWRouteStep Step;
		Step.Place = Nodes[Index].Place;
		Step.bInside = !Nodes[Index].bOutside;
		Step.Door = Reached[Index].Door;
		Step.Site = Step.Door != INDEX_NONE ? Nodes[Index].Site : INDEX_NONE;
		Out.Insert(Step, 0);
	}
	return true;
}
