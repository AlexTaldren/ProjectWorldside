#include "PWCreep.h"
#include "PWLayout.h"

namespace
{
	/** The same numbers on every PC. */
	class FCreepDice
	{
	public:
		double Between(double Low, double High)
		{
			State = State * 1664525u + 1013904223u;
			return Low + (High - Low) * ((State >> 8) / 16777216.0);
		}

	private:
		uint32 State = 20270102u;
	};

	bool IsInSomething(const FPWLayout& Layout, const FVector& Place)
	{
		for (const FPWBox& Box : Layout.Blocks)
		{
			if (Box.bSolid && Place.X > Box.Min.X && Place.X < Box.Max.X && Place.Y > Box.Min.Y && Place.Y < Box.Max.Y && Place.Z > Box.Min.Z && Place.Z < Box.Max.Z)
			{
				return true;
			}
		}
		// Under the ground, everything but the basement is earth.
		const bool bInBasement = Layout.bBasement && Place.X > Layout.Basement.Min.X && Place.X < Layout.Basement.Max.X
			&& Place.Y > Layout.Basement.Min.Y && Place.Y < Layout.Basement.Max.Y;
		return Place.Z < 0.0 && !bInBasement;
	}
}

TArray<TArray<FPWBox>> PWCreep::Grow(const FPWLayout& Layout)
{
	constexpr double AreaForEach = 90000.0; // One patch on nine square metres.
	constexpr double Smallest = 60.0;
	constexpr double Largest = 260.0;
	constexpr double Within = 10.0;
	FCreepDice Dice;
	TArray<TArray<FPWBox>> Result;
	Result.SetNum(Stages);
	const double Reach = Layout.HalfSize * 1.2;

	for (const FPWBox& Box : Layout.Blocks)
	{
		if (Box.Paint == EPWPaint::Cover || Box.Paint == EPWPaint::Trim)
		{
			continue; // Stairs and cover stay easy to read.
		}
		const double Low[3] = { Box.Min.X, Box.Min.Y, Box.Min.Z };
		const double High[3] = { Box.Max.X, Box.Max.Y, Box.Max.Z };
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			const int32 U = (Axis + 1) % 3;
			const int32 V = (Axis + 2) % 3;
			const double SizeU = High[U] - Low[U];
			const double SizeV = High[V] - Low[V];
			if (SizeU < Smallest || SizeV < Smallest)
			{
				continue;
			}
			for (const bool bHighSide : { false, true })
			{
				if (!Box.bSolid && (Axis != 2 || !bHighSide))
				{
					continue; // Paving only has a top.
				}
				const int32 Count = static_cast<int32>(SizeU * SizeV / AreaForEach + Dice.Between(0.0, 1.0));
				for (int32 Number = 0; Number < Count; ++Number)
				{
					const double Face = bHighSide ? High[Axis] : Low[Axis];
					const double Out = bHighSide ? 1.0 : -1.0;
					const double WideU = FMath::Min(SizeU, Dice.Between(Smallest, Largest));
					const double WideV = FMath::Min(SizeV, Dice.Between(Smallest, Largest));
					const double AtU = Dice.Between(Low[U] + WideU / 2, High[U] - WideU / 2);
					const double AtV = Dice.Between(Low[V] + WideV / 2, High[V] - WideV / 2);
					// Thin enough on the floor that feet don't sink in. On walls and ceilings it bulges.
					const bool bCeiling = Axis == 2 && !bHighSide;
					double Thick = Axis == 2 && bHighSide ? Dice.Between(2.0, 6.0) : Dice.Between(4.0, 16.0);
					double Shrink = 1.0;
					if (bCeiling && Dice.Between(0.0, 1.0) < 0.4)
					{
						Thick = Dice.Between(30.0, 90.0);
						Shrink = 0.25;
					}
					double Centre[3];
					Centre[Axis] = Face + Out * Within;
					Centre[U] = AtU;
					Centre[V] = AtV;
					if (IsInSomething(Layout, FVector(Centre[0], Centre[1], Centre[2])))
					{
						continue;
					}
					double Min[3];
					double Max[3];
					Min[Axis] = FMath::Min(Face - Out * Within, Face + Out * Thick);
					Max[Axis] = FMath::Max(Face - Out * Within, Face + Out * Thick);
					Min[U] = AtU - WideU * Shrink / 2;
					Max[U] = AtU + WideU * Shrink / 2;
					Min[V] = AtV - WideV * Shrink / 2;
					Max[V] = AtV + WideV * Shrink / 2;
					FPWBox Patch;
					Patch.Min = FVector(Min[0], Min[1], Min[2]);
					Patch.Max = FVector(Max[0], Max[1], Max[2]);
					Patch.bSolid = false;
					const double Away = FVector::Dist(Patch.GetCentre(), Layout.Console) / Reach;
					Result[FMath::Min(Stages - 1, static_cast<int32>(Away * Stages))].Add(Patch);
				}
			}
		}
	}
	return Result;
}
