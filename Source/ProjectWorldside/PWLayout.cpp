#include "PWLayout.h"

namespace
{
	constexpr double Slab = 50.0;
	constexpr double Ceiling = FPWLayout::FloorHeight - Slab;
	constexpr double DoorHeight = 250.0;

	/** A gap in a wall. At is a coordinate along the wall. Low and High are heights above the foot of the wall. */
	struct FGap
	{
		double At;
		double Width;
		double Low = 0.0;
		double High = DoorHeight;
	};

	/** Puts a layout together from walls, floors and stairs. */
	class FBuilder
	{
	public:
		FPWLayout Out;

		void Box(const FVector& A, const FVector& B, EPWPaint Paint, bool bSolid = true)
		{
			FPWBox New;
			New.Min = FVector(FMath::Min(A.X, B.X), FMath::Min(A.Y, B.Y), FMath::Min(A.Z, B.Z));
			New.Max = FVector(FMath::Max(A.X, B.X), FMath::Max(A.Y, B.Y), FMath::Max(A.Z, B.Z));
			const FVector Size = New.GetSize();
			if (Size.GetMin() < 1.0)
			{
				return; // What is left of a floor next to a hole at its edge.
			}
			New.Paint = Paint;
			New.bSolid = bSolid;
			Out.Blocks.Add(New);
		}

		/** A piece of cover that stands on a floor. */
		void Crate(double X, double Y, double Floor, double SizeX, double SizeY, double Height)
		{
			Box(FVector(X - SizeX / 2, Y - SizeY / 2, Floor), FVector(X + SizeX / 2, Y + SizeY / 2, Floor + Height), EPWPaint::Cover);
		}

		/** A wall along the X axis, in the middle of its thickness at Y. */
		void WallX(double From, double To, double Y, double Thickness, double Foot, double Height, EPWPaint Paint, const TArray<FGap>& Gaps = {})
		{
			Wall(true, From, To, Y, Thickness, Foot, Height, Paint, Gaps);
		}

		/** The same along the Y axis. */
		void WallY(double From, double To, double X, double Thickness, double Foot, double Height, EPWPaint Paint, const TArray<FGap>& Gaps = {})
		{
			Wall(false, From, To, X, Thickness, Foot, Height, Paint, Gaps);
		}

		/** A floor with its top at this height, and up to two holes in it that don't touch its edges and have the same Y range. */
		void Floor(const FPWBox& Area, double Top, const TArray<FPWBox>& Holes, EPWPaint Paint = EPWPaint::Floor)
		{
			if (Holes.Num() == 0)
			{
				Box(FVector(Area.Min.X, Area.Min.Y, Top - Slab), FVector(Area.Max.X, Area.Max.Y, Top), Paint);
				return;
			}
			const double Y0 = Holes[0].Min.Y;
			const double Y1 = Holes[0].Max.Y;
			Box(FVector(Area.Min.X, Area.Min.Y, Top - Slab), FVector(Area.Max.X, Y0, Top), Paint);
			Box(FVector(Area.Min.X, Y1, Top - Slab), FVector(Area.Max.X, Area.Max.Y, Top), Paint);
			double X = Area.Min.X;
			for (const FPWBox& Hole : Holes) // From left to right.
			{
				Box(FVector(X, Y0, Top - Slab), FVector(Hole.Min.X, Y1, Top), Paint);
				X = Hole.Max.X;
			}
			Box(FVector(X, Y0, Top - Slab), FVector(Area.Max.X, Y1, Top), Paint);
		}

		/** Solid steps up one floor. Start is the middle of the foot of the stairs, and Run is the way up, along one axis. */
		void Stairs(const FVector& Start, const FVector& Run, double Width)
		{
			constexpr int32 Steps = 19; // The floor above is one more.
			const bool bAlongX = FMath::Abs(Run.X) > FMath::Abs(Run.Y);
			const FVector Aside = bAlongX ? FVector(0, Width / 2, 0) : FVector(Width / 2, 0, 0);
			for (int32 Step = 0; Step < Steps; ++Step)
			{
				const FVector Near = Start + Run * (static_cast<double>(Step) / Steps);
				const FVector Far = Start + Run * (static_cast<double>(Step + 1) / Steps);
				Box(Near - Aside, Far + Aside + FVector(0, 0, FPWLayout::FloorHeight * (Step + 1) / (Steps + 1)), EPWPaint::Trim);
			}
			Stop(Start - Run.GetSafeNormal() * 60.0);
			Stop(Start + Run + Run.GetSafeNormal() * 60.0 + FVector(0, 0, FPWLayout::FloorHeight));
		}

		void Stop(const FVector& Place, bool bOutside = false, bool bWide = false)
		{
			FPWStop New;
			New.Place = Place;
			New.bOutside = bOutside;
			New.bWide = bWide;
			Out.Stops.Add(New);
		}

		void Spawn(double X, double Y, double Floor, double Yaw)
		{
			FPWSpawnPlace New;
			New.Place = FVector(X, Y, Floor);
			New.Yaw = Yaw;
			Out.Spawns.Add(New);
		}

		/** The hole for the basement. This layout only uses the part between these two lines. */
		void Hole(double South, double North)
		{
			constexpr double Wide = FPWLayout::HoleHalfWidth;
			Out.bBasement = true;
			Out.Basement = Panel(FVector(-Wide, FPWLayout::HoleSouth, 0), FVector(Wide, FPWLayout::HoleNorth, 0));
			Box(FVector(-Wide, FPWLayout::HoleSouth, -Slab), FVector(Wide, South, 0), EPWPaint::Floor);
			Box(FVector(-Wide, North, -Slab), FVector(Wide, FPWLayout::HoleNorth, 0), EPWPaint::Floor);
		}

		static FPWBox Panel(const FVector& A, const FVector& B)
		{
			FPWBox New;
			New.Min = A;
			New.Max = B;
			return New;
		}

	private:
		void Wall(bool bAlongX, double From, double To, double Across, double Thickness, double Foot, double Height, EPWPaint Paint, const TArray<FGap>& Gaps)
		{
			const auto Piece = [&](double A, double B, double Low, double High)
			{
				if (B - A < 1.0 || High - Low < 1.0)
				{
					return;
				}
				const double Near = Across - Thickness / 2;
				const double Far = Across + Thickness / 2;
				Box(bAlongX ? FVector(A, Near, Foot + Low) : FVector(Near, A, Foot + Low), bAlongX ? FVector(B, Far, Foot + High) : FVector(Far, B, Foot + High), Paint);
			};
			double Done = From;
			for (const FGap& Gap : Gaps) // In order along the wall.
			{
				Piece(Done, Gap.At - Gap.Width / 2, 0.0, Height);
				Piece(Gap.At - Gap.Width / 2, Gap.At + Gap.Width / 2, 0.0, Gap.Low);
				Piece(Gap.At - Gap.Width / 2, Gap.At + Gap.Width / 2, Gap.High, Height);
				Done = Gap.At + Gap.Width / 2;
			}
			Piece(Done, To, 0.0, Height);
		}
	};

	/**
	 * The north or south wing of the outer ring, 90 by 11 metres. From outside to inside: the outer wall with two locked doors,
	 * a corridor, a row of seven rooms, a second corridor, and the way out to the courtyard. No two doorways line up.
	 */
	void AddWing(FBuilder& B, double Side)
	{
		const auto Y = [Side](double FromMiddle) { return Side * FromMiddle; };
		B.WallX(-4500, 4500, Y(4450), 100, 0, 550, EPWPaint::Wall, { { -2400, 200 }, { 2400, 200 } });
		B.WallX(-4400, 4400, Y(4080), 40, 0, Ceiling, EPWPaint::Partition, { { -3700, 200 }, { -1200, 200 }, { 1200, 200 }, { 3700, 200 } });
		B.WallX(-4400, 4400, Y(3720), 40, 0, Ceiling, EPWPaint::Partition, { { -2400, 200 }, { 2400, 200 } });
		B.WallX(-4400, 4400, Y(3420), 40, 0, 550, EPWPaint::Wall, { { -4170, 200 }, { -1700, 250 }, { 1700, 250 }, { 4170, 200 } });
		for (const double X : { -3000.0, -1800.0, -600.0, 600.0, 1800.0, 3000.0 })
		{
			B.WallY(FMath::Min(Y(3740), Y(4060)), FMath::Max(Y(3740), Y(4060)), X, 40, 0, Ceiling, EPWPaint::Partition, { { Y(3900), 160 } });
		}
		// A little inside the faces of the walls, so that two colours never share one plane and flicker.
		B.Box(FVector(-4490, Y(3410), Ceiling), FVector(4490, Y(4490), FPWLayout::FloorHeight), EPWPaint::Floor);

		// Ribs that stick out of the corridor walls. The space between two of them is an alcove to take cover in.
		for (const double Half : { -1.0, 1.0 })
		{
			for (const double X : { 700.0, 1900.0, 3200.0 })
			{
				B.Box(FVector(Half * X - 30, Y(4310), 0), FVector(Half * X + 30, Y(4400), Ceiling), EPWPaint::Trim);
			}
			for (const double X : { 1500.0, 2900.0, 4100.0 })
			{
				B.Box(FVector(Half * X - 30, Y(4100), 0), FVector(Half * X + 30, Y(4190), Ceiling), EPWPaint::Trim);
			}
			for (const double X : { 800.0, 3200.0 })
			{
				B.Box(FVector(Half * X - 30, Y(3625), 0), FVector(Half * X + 30, Y(3700), Ceiling), EPWPaint::Trim);
			}
			for (const double X : { 2600.0, 3700.0 })
			{
				B.Box(FVector(Half * X - 30, Y(3440), 0), FVector(Half * X + 30, Y(3515), Ceiling), EPWPaint::Trim);
			}
			B.Crate(Half * 4320, Y(3820), 0, 120, 120, 110);
			B.Crate(Half * 2050, Y(4000), 0, 120, 100, 110);
			B.Crate(Half * 1000, Y(3790), 0, 100, 100, 110);

			B.Out.Doors.Add(FBuilder::Panel(FVector(Half * 2400 - 100, Y(4450) - 15, 0), FVector(Half * 2400 + 100, Y(4450) + 15, DoorHeight)));
			for (const double X : { 2400.0, 1200.0, 3700.0, 700.0, 1900.0, 3200.0, 1500.0, 2900.0 })
			{
				// Pass the ribs on their free side.
				const double Lane = X == 1500.0 || X == 2900.0 ? 4300.0 : X == 2400.0 || X == 1200.0 || X == 3700.0 ? 4250.0 : 4205.0;
				B.Stop(FVector(Half * X, Y(Lane), 0));
			}
			for (const double X : { 300.0, 1200.0, 2400.0, 3700.0 })
			{
				B.Stop(FVector(Half * X, Y(3900), 0));
			}
			for (const double X : { 600.0, 1800.0, 3000.0 })
			{
				B.Stop(FVector(Half * X, Y(3900), 0));
			}
			B.Stop(FVector(Half * 800, Y(3530), 0));
			B.Stop(FVector(Half * 1700, Y(3570), 0));
			B.Stop(FVector(Half * 2400, Y(3600), 0));
			B.Stop(FVector(Half * 2600, Y(3610), 0));
			B.Stop(FVector(Half * 3200, Y(3530), 0));
			B.Stop(FVector(Half * 3700, Y(3610), 0));
			B.Stop(FVector(Half * 4170, Y(3570), 0));
			B.Stop(FVector(Half * 1700, Y(3200), 0));
			B.Stop(FVector(Half * 2400, Y(4900), 0), true);
			for (const double X : { 600.0, 2400.0, 3900.0 })
			{
				B.Out.Lamps.Add(FVector(Half * X, Y(4240), 300));
			}
			for (const double X : { 1200.0, 2400.0, 3700.0 })
			{
				B.Out.Lamps.Add(FVector(Half * X, Y(3900), 300));
			}
			for (const double X : { 900.0, 2900.0 })
			{
				B.Out.Lamps.Add(FVector(Half * X, Y(3570), 300));
			}
		}
		B.Box(FVector(-30, Y(4100), 0), FVector(30, Y(4190), Ceiling), EPWPaint::Trim);
		B.Box(FVector(-30, Y(3440), 0), FVector(30, Y(3515), Ceiling), EPWPaint::Trim);
		B.Stop(FVector(0, Y(4300), 0));
		B.Stop(FVector(0, Y(3610), 0));
	}

	/** One of the four stretches between a wing and a vehicle entrance: a wide corridor and two rooms. */
	void AddFlank(FBuilder& B, double SideX, double SideY)
	{
		const auto X = [SideX](double FromMiddle) { return SideX * FromMiddle; };
		const auto Y = [SideY](double FromMiddle) { return SideY * FromMiddle; };
		const auto WallY = [&](double From, double To, double AtX, double Thickness, double Height, EPWPaint Paint, const TArray<FGap>& Gaps)
		{
			B.WallY(FMath::Min(Y(From), Y(To)), FMath::Max(Y(From), Y(To)), AtX, Thickness, 0, Height, Paint, Gaps);
		};
		const auto WallX = [&](double From, double To, double AtY, double Height, EPWPaint Paint, const TArray<FGap>& Gaps)
		{
			B.WallX(FMath::Min(X(From), X(To)), FMath::Max(X(From), X(To)), AtY, 40, 0, Height, Paint, Gaps);
		};
		WallY(600, 4400, X(4450), 100, 550, EPWPaint::Wall, {});
		WallY(600, 3400, X(3420), 40, 550, EPWPaint::Wall, { { Y(1300), 250 } });
		WallY(640, 3400, X(3900), 40, Ceiling, EPWPaint::Partition, { { Y(2700), 200 } });
		// The slit lets defenders shoot into the vehicle entrance.
		WallX(3440, 4400, Y(620), 550, EPWPaint::Wall, { { X(4170), 200, 110, 190 } });
		WallX(3440, 3880, Y(2000), Ceiling, EPWPaint::Partition, { { X(3660), 160 } });
		B.Box(FVector(X(3410), Y(610), Ceiling), FVector(X(4490), Y(3415), FPWLayout::FloorHeight), EPWPaint::Floor);

		B.Box(FVector(X(4250), Y(1470), 0), FVector(X(4400), Y(1530), Ceiling), EPWPaint::Trim);
		B.Box(FVector(X(4250), Y(2970), 0), FVector(X(4400), Y(3030), Ceiling), EPWPaint::Trim);
		B.Box(FVector(X(3920), Y(2170), 0), FVector(X(4070), Y(2230), Ceiling), EPWPaint::Trim);
		B.Crate(X(3500), Y(3250), 0, 120, 160, 110);
		B.Crate(X(3800), Y(1000), 0, 120, 160, 110);
		for (const FVector& Place : {
			FVector(4170, 3250, 0), FVector(4150, 2700, 0), FVector(4170, 2200, 0), FVector(4080, 1500, 0), FVector(4170, 800, 0),
			FVector(3660, 2700, 0), FVector(3660, 2000, 0), FVector(3600, 1300, 0), FVector(3200, 1300, 0) })
		{
			B.Stop(FVector(X(Place.X), Y(Place.Y), 0));
		}
		B.Out.Lamps.Add(FVector(X(4160), Y(2600), 300));
		B.Out.Lamps.Add(FVector(X(4160), Y(1100), 300));
		B.Out.Lamps.Add(FVector(X(3660), Y(2600), 300));
		B.Out.Lamps.Add(FVector(X(3660), Y(1300), 300));
	}

	/**
	 * The main building, 26 by 22 metres, with its one door facing the courtyard. On the ground floor two corridors lead from the
	 * hall to the back. Two stairs go up to the control room, and two go down to the spawn rooms.
	 */
	void AddMainBuilding(FBuilder& B)
	{
		constexpr double Down = -FPWLayout::FloorHeight;
		constexpr double Up = FPWLayout::FloorHeight;
		const FPWBox Area = FBuilder::Panel(FVector(-1300, -2000, 0), FVector(1300, 200, 0));
		const auto Hole = [](double X0, double X1, double Y0, double Y1) { return FBuilder::Panel(FVector(X0, Y0, 0), FVector(X1, Y1, 0)); };
		B.Hole(-2000, 200);

		for (const double Foot : { Down - Slab, 0.0, Up })
		{
			const double Height = Foot < 0.0 ? Ceiling + Slab : Foot > 0.0 ? 450.0 : FPWLayout::FloorHeight - Slab;
			B.WallX(-1300, 1300, -1975, 50, Foot, Height, EPWPaint::Wall);
			B.WallY(-1950, 150, -1275, 50, Foot, Height, EPWPaint::Wall);
			B.WallY(-1950, 150, 1275, 50, Foot, Height, EPWPaint::Wall);
			TArray<FGap> Front;
			if (Foot == 0.0)
			{
				Front = { { 0, 600, 0, 270 } };
			}
			else if (Foot > 0.0)
			{
				Front = { { -500, 500, 110, 200 }, { 500, 500, 110, 200 } };
			}
			B.WallX(-1300, 1300, 175, 50, Foot, Height, EPWPaint::Wall, Front);
		}
		B.Floor(Area, Down, {});
		B.Floor(Area, 0, { Hole(-600, -350, -1700, -1140), Hole(350, 600, -1700, -1140) });
		B.Floor(Area, Up, { Hole(-1250, -1000, -1260, -700), Hole(1000, 1250, -1260, -700) });
		B.Floor(FBuilder::Panel(FVector(-1250, -1950, 0), FVector(1250, 150, 0)), 2 * Up, {});

		// A roof over the main door.
		B.Box(FVector(-600, 200, Ceiling), FVector(600, 500, Up), EPWPaint::Trim);
		B.Box(FVector(-550, 380, 0), FVector(-470, 460, Ceiling), EPWPaint::Trim);
		B.Box(FVector(470, 380, 0), FVector(550, 460, Ceiling), EPWPaint::Trim);
		B.Out.Doors.Add(FBuilder::Panel(FVector(-300, 160, 0), FVector(300, 190, 270)));

		// Ground floor.
		B.WallX(-1250, 1250, -525, 50, 0, Ceiling, EPWPaint::Partition, { { -825, 300 }, { 825, 300 } });
		B.Crate(0, -250, 0, 500, 80, 110);
		// Basement.
		B.WallX(-600, 600, -525, 50, Down, Ceiling, EPWPaint::Partition, { { 0, 250 } });
		// Upstairs: the control room.
		B.WallX(-1000, 1000, -1175, 50, Up, Ceiling, EPWPaint::Partition, { { -600, 200 }, { 600, 200 } });
		B.Crate(0, -900, Up, 300, 60, 110);

		for (const double Half : { -1.0, 1.0 })
		{
			B.WallY(-1700, -550, Half * 625, 50, 0, Ceiling, EPWPaint::Partition);
			B.Stairs(FVector(Half * 1125, -700, 0), FVector(0, -560, 0), 250);
			B.Crate(Half * 900, -60, 0, 120, 120, 110);

			B.WallY(-1950, 150, Half * 625, 50, Down, Ceiling, EPWPaint::Partition, { { -850, 250 }, { -175, 200 } });
			B.Stairs(FVector(Half * 475, -1140, Down), FVector(0, -560, 0), 250);

			B.WallY(-1150, 150, Half * 975, 50, Up, Ceiling, EPWPaint::Partition);
			B.WallX(FMath::Min(Half * 1000, Half * 1250), FMath::Max(Half * 1000, Half * 1250), -675, 50, Up, Ceiling, EPWPaint::Partition);
			B.Crate(Half * 550, -250, Up, 200, 60, 110);

			// Ground floor: main door, hall, side corridor, back corridor.
			B.Stop(FVector(Half * 180, 330, 0));
			B.Stop(FVector(Half * 180, 50, 0));
			B.Stop(FVector(Half * 700, -250, 0));
			B.Stop(FVector(Half * 825, -400, 0));
			B.Stop(FVector(Half * 825, -630, 0));
			B.Stop(FVector(Half * 825, -1400, 0));
			B.Stop(FVector(Half * 825, -1820, 0));
			B.Stop(FVector(Half * 475, -1830, 0));
			// Upstairs.
			B.Stop(FVector(Half * 1125, -1500, Up));
			B.Stop(FVector(Half * 600, -1500, Up));
			B.Stop(FVector(Half * 600, -1060, Up));
			B.Stop(FVector(Half * 400, -450, Up));
			B.Stop(FVector(Half * 200, -50, Up));
			B.Stop(FVector(Half * 800, -50, Up));
			// Basement.
			B.Stop(FVector(Half * 475, -850, Down));
			B.Stop(FVector(Half * 800, -850, Down));
			B.Stop(FVector(Half * 950, -1550, Down));
			B.Stop(FVector(Half * 950, -175, Down));
			B.Stop(FVector(Half * 400, -175, Down));

			for (const double Y : { -1750.0, -1350.0, -450.0, 0.0 })
			{
				B.Spawn(Half * 1080, Y, Down, Half > 0.0 ? 180.0 : 0.0);
				B.Spawn(Half * 800, Y, Down, Half > 0.0 ? 180.0 : 0.0);
				B.Out.SpawnMachines.Add(FVector(Half * 1200, Y, Down));
			}
			B.Out.Lamps.Add(FVector(Half * 700, -200, 300));
			B.Out.Lamps.Add(FVector(Half * 825, -1100, 300));
			B.Out.Lamps.Add(FVector(Half * 475, -1800, 300));
			B.Out.Lamps.Add(FVector(Half * 950, -1400, Down + 300));
			B.Out.Lamps.Add(FVector(Half * 950, -300, Down + 300));
			B.Out.Lamps.Add(FVector(Half * 1000, -1450, Up + 300));
			B.Out.Lamps.Add(FVector(Half * 500, -450, Up + 300));
		}
		B.Stop(FVector(0, -850, Down));
		B.Stop(FVector(0, -175, Down));
		B.Out.Lamps.Add(FVector(0, -850, Down + 300));
		B.Out.Console = FVector(0, -450, Up);
	}

	FPWLayout BuildMainBase()
	{
		FBuilder B;
		B.Out.HalfSize = 4600.0;
		B.Box(FVector(-4490, -4490, 0), FVector(4490, -2000, 3), EPWPaint::Floor, false);
		B.Box(FVector(-4490, 200, 0), FVector(4490, 4490, 3), EPWPaint::Floor, false);
		B.Box(FVector(-4490, -2000, 0), FVector(-1300, 200, 3), EPWPaint::Floor, false);
		B.Box(FVector(1300, -2000, 0), FVector(4490, 200, 3), EPWPaint::Floor, false);
		for (const double Side : { -1.0, 1.0 })
		{
			AddWing(B, Side);
			AddFlank(B, Side, -1.0);
			AddFlank(B, Side, 1.0);

			// A vehicle entrance, 12 metres wide and 6.5 high.
			for (const double Post : { -1.0, 1.0 })
			{
				B.Box(FVector(Side * 4390, Post * 590, 0), FVector(Side * 4600, Post * 800, 850), EPWPaint::Trim);
			}
			B.Box(FVector(Side * 4400, -600, 650), FVector(Side * 4600, 600, 850), EPWPaint::Trim);
			B.Out.Shields.Add(FBuilder::Panel(FVector(Side * 4500 - 10, -600, 0), FVector(Side * 4500 + 10, 600, 650)));
			B.Stop(FVector(Side * 5500, 0, 0), true, true);
			B.Stop(FVector(Side * 5500, -5500, 0), true, true);
			B.Stop(FVector(Side * 5500, 5500, 0), true, true);

			// The courtyard.
			B.Stop(FVector(Side * 3800, 0, 0), false, true);
			B.Stop(FVector(Side * 2500, 0, 0), false, true);
			B.Stop(FVector(Side * 2000, 1900, 0), false, true);
			B.Stop(FVector(Side * 2000, -2700, 0), false, true);
			B.Stop(FVector(Side * 700, 850, 0));
			B.Crate(Side * 1000, 1350, 0, 300, 70, 120);
			B.Crate(Side * 2950, -1600, 0, 70, 400, 120);
			B.Crate(Side * 3100, 2700, 0, 200, 200, 200);
		}
		B.Stop(FVector(0, 1900, 0), false, true);
		B.Stop(FVector(0, 850, 0));
		B.Crate(0, 2650, 0, 500, 80, 120);
		B.Crate(0, -2800, 0, 500, 80, 120);
		AddMainBuilding(B);
		B.Out.VehiclePad = FVector(2000, 1900, 0);
		B.Out.TruckSpot = FVector(-2000, 1900, 0);
		B.Out.TruckSpotHalfSize = FVector2D(700, 600);
		return B.Out;
	}

	/**
	 * An outpost tower, 14 by 14 metres and four floors high. One flight of stairs leads from each floor to the next along another
	 * wall, past a room in the middle whose doorways look at the stairs. The holder's soldiers appear one floor below the control room.
	 */
	FPWLayout BuildTower()
	{
		constexpr double Up = FPWLayout::FloorHeight;
		FBuilder B;
		B.Out.HalfSize = 750.0;
		const FPWBox Area = FBuilder::Panel(FVector(-650, -650, 0), FVector(650, 650, 0));
		const auto Hole = [](double X0, double X1, double Y0, double Y1) { return FBuilder::Panel(FVector(X0, Y0, 0), FVector(X1, Y1, 0)); };
		B.Box(FVector(-650, -650, 0), FVector(650, 650, 3), EPWPaint::Floor, false);
		B.Box(FVector(-120, -690, 0), FVector(120, -650, 3), EPWPaint::Floor, false);
		for (int32 Level = 0; Level < 4; ++Level)
		{
			const double Foot = Up * Level;
			const double Height = Level == 3 ? Up + 100 : Up;
			const bool bTop = Level == 3;
			// Slits to shoot through, too low to climb in. The control room has wide ones.
			const double Width = bTop ? 900.0 : 160.0;
			const TArray<FGap> Slit = { { 0, Width, 110, 200 } };
			const TArray<FGap> Entrance = { { 0, 240, 0, 240 } };
			B.WallX(-700, 700, -675, 50, Foot, Height, EPWPaint::Wall, Level == 0 ? Entrance : Slit);
			B.WallX(-700, 700, 675, 50, Foot, Height, EPWPaint::Wall, Slit);
			B.WallY(-650, 650, -675, 50, Foot, Height, EPWPaint::Wall, Slit);
			B.WallY(-650, 650, 675, 50, Foot, Height, EPWPaint::Wall, Slit);
			for (const double X : { -525.0, 525.0 })
			{
				B.Out.Lamps.Add(FVector(X, -525, Foot + 300));
				B.Out.Lamps.Add(FVector(X, 525, Foot + 300));
			}
			B.Out.Lamps.Add(FVector(0, 0, Foot + 300));
		}
		B.Floor(Area, Up, { Hole(400, 650, -280, 200) });
		B.Floor(Area, Up * 2, { Hole(-200, 280, 400, 650) });
		B.Floor(Area, Up * 3, { Hole(-650, -400, -200, 280) });
		B.Floor(Area, Up * 4, {});
		B.Stairs(FVector(525, -280, 0), FVector(0, 480, 0), 250);
		B.Stairs(FVector(280, 525, Up), FVector(-480, 0, 0), 250);
		B.Stairs(FVector(-525, 280, Up * 2), FVector(0, -480, 0), 250);

		// The door is low enough to slide up into the wall without showing in the slit above it.
		B.Out.Doors.Add(FBuilder::Panel(FVector(-120, -685, 0), FVector(120, -665, 240)));

		// The rooms in the middle.
		const TArray<FGap> Solid;
		B.WallX(-400, 400, -388, 25, 0, Ceiling, EPWPaint::Partition);
		B.WallX(-400, 400, 388, 25, 0, Ceiling, EPWPaint::Partition, { { 0, 200 } });
		B.WallY(-375, 375, -388, 25, 0, Ceiling, EPWPaint::Partition);
		B.WallY(-375, 375, 388, 25, 0, Ceiling, EPWPaint::Partition);

		B.WallX(-400, 400, -388, 25, Up, Ceiling, EPWPaint::Partition, { { 0, 200 } });
		B.WallX(-400, 400, 388, 25, Up, Ceiling, EPWPaint::Partition);
		B.WallY(-375, 375, -388, 25, Up, Ceiling, EPWPaint::Partition, { { 0, 200 } });
		B.WallY(-375, 375, 388, 25, Up, Ceiling, EPWPaint::Partition, { { -40, 200, 100, 200 }, { 290, 150 } });

		B.WallX(-400, 400, -388, 25, Up * 2, Ceiling, EPWPaint::Partition, { { 0, 200 } });
		B.WallX(-400, 400, 388, 25, Up * 2, Ceiling, EPWPaint::Partition, { { -290, 150 }, { 40, 200, 100, 200 } });
		B.WallY(-375, 375, -388, 25, Up * 2, Ceiling, EPWPaint::Partition);
		B.WallY(-375, 375, 388, 25, Up * 2, Ceiling, EPWPaint::Partition, { { 0, 200 } });

		B.Crate(-150, -100, Up * 3, 60, 300, 110);
		B.Crate(450, -350, Up * 3, 200, 60, 110);
		B.Crate(450, 450, Up * 3, 60, 200, 110);

		for (const double X : { -1.0, 1.0 })
		{
			B.Stop(FVector(X * 1200, -1200, 0), true, true);
			B.Stop(FVector(X * 1200, 1200, 0), true, true);
		}
		B.Stop(FVector(0, -1200, 0), true, true);
		B.Stop(FVector(0, -525, 0));
		B.Stop(FVector(525, -525, 0));
		B.Stop(FVector(-525, -525, 0));
		B.Stop(FVector(-525, 525, 0));
		B.Stop(FVector(0, 525, 0));
		B.Stop(FVector(0, 200, 0));

		B.Stop(FVector(525, 525, Up));
		B.Stop(FVector(525, 290, Up));
		B.Stop(FVector(250, 290, Up));
		B.Stop(FVector(0, 0, Up));
		B.Stop(FVector(0, -525, Up));
		B.Stop(FVector(-525, 0, Up));

		B.Stop(FVector(-525, 525, Up * 2));
		B.Stop(FVector(-290, 525, Up * 2));
		B.Stop(FVector(-290, 250, Up * 2));
		B.Stop(FVector(0, 0, Up * 2));
		B.Stop(FVector(0, -525, Up * 2));
		B.Stop(FVector(525, 0, Up * 2));
		B.Stop(FVector(525, -525, Up * 2));

		B.Stop(FVector(-525, -450, Up * 3));
		B.Stop(FVector(0, -450, Up * 3));
		B.Stop(FVector(200, -150, Up * 3));
		B.Stop(FVector(0, 400, Up * 3));
		B.Stop(FVector(-280, 400, Up * 3));

		B.Spawn(-250, -250, Up * 2, 90);
		B.Spawn(-250, -50, Up * 2, 90);
		B.Spawn(250, -250, Up * 2, 180);
		B.Spawn(250, 250, Up * 2, 180);
		B.Spawn(-350, -525, Up * 2, 0);
		B.Spawn(300, -525, Up * 2, 180);
		B.Spawn(525, 300, Up * 2, -90);
		B.Spawn(525, 520, Up * 2, -90);
		B.Out.SpawnMachines.Add(FVector(-340, -150, Up * 2));
		B.Out.SpawnMachines.Add(FVector(340, -250, Up * 2));
		B.Out.SpawnMachines.Add(FVector(340, 250, Up * 2));
		B.Out.Console = FVector(200, 100, Up * 3);
		return B.Out;
	}

	/** A shape on a grid of square cells, seen from above. Round and winding things are made from these. */
	class FCells
	{
	public:
		explicit FCells(double InCell, double InHalf)
			: Cell(InCell), Half(InHalf), Count(static_cast<int32>(2.0 * InHalf / InCell + 0.5))
		{
			for (int32 Index = 0; Index < Count * Count; ++Index)
			{
				Cells.Add(0);
			}
		}

		/** Sets or clears every cell whose middle is in the shape. */
		template<typename FInside>
		void Mark(bool bSet, FInside Inside)
		{
			for (int32 Row = 0; Row < Count; ++Row)
			{
				for (int32 Column = 0; Column < Count; ++Column)
				{
					if (Inside(Middle(Column), Middle(Row)))
					{
						Cells[Row * Count + Column] = bSet ? 1 : 0;
					}
				}
			}
		}

		void Disc(bool bSet, double X, double Y, double Radius)
		{
			Mark(bSet, [=](double AtX, double AtY) { return (AtX - X) * (AtX - X) + (AtY - Y) * (AtY - Y) < Radius * Radius; });
		}

		void Rect(bool bSet, double X0, double Y0, double X1, double Y1)
		{
			Mark(bSet, [=](double AtX, double AtY) { return AtX > X0 && AtX < X1 && AtY > Y0 && AtY < Y1; });
		}

		/** A tunnel with round ends. */
		void Tunnel(bool bSet, const FVector& From, const FVector& To, double Width)
		{
			const FVector Way = To - From;
			const double Squared = FMath::Max(1.0, Way.X * Way.X + Way.Y * Way.Y);
			Mark(bSet, [=](double AtX, double AtY)
			{
				const double Share = FMath::Min(1.0, FMath::Max(0.0, ((AtX - From.X) * Way.X + (AtY - From.Y) * Way.Y) / Squared));
				const double AwayX = AtX - From.X - Way.X * Share;
				const double AwayY = AtY - From.Y - Way.Y * Share;
				return AwayX * AwayX + AwayY * AwayY < Width * Width / 4.0;
			});
		}

		/** Turns the shape into as few boxes as it easily can, all with the same bottom and top. */
		void Build(FBuilder& B, double Bottom, double Top, EPWPaint Paint, bool bSolid = true) const
		{
			TArray<uint8> Left = Cells;
			for (int32 Row = 0; Row < Count; ++Row)
			{
				for (int32 Column = 0; Column < Count; ++Column)
				{
					if (!Left[Row * Count + Column])
					{
						continue;
					}
					// As wide as it goes and then as long, or the other way round, whichever covers more.
					int32 EndColumn = Column;
					int32 EndRow = Row;
					Grow(Left, Column, Row, EndColumn, EndRow, true);
					int32 OtherColumn = Column;
					int32 OtherRow = Row;
					Grow(Left, Column, Row, OtherColumn, OtherRow, false);
					if ((OtherColumn - Column) * (OtherRow - Row) > (EndColumn - Column) * (EndRow - Row))
					{
						EndColumn = OtherColumn;
						EndRow = OtherRow;
					}
					for (int32 AtRow = Row; AtRow < EndRow; ++AtRow)
					{
						for (int32 At = Column; At < EndColumn; ++At)
						{
							Left[AtRow * Count + At] = 0;
						}
					}
					B.Box(FVector(Column * Cell - Half, Row * Cell - Half, Bottom), FVector(EndColumn * Cell - Half, EndRow * Cell - Half, Top), Paint, bSolid);
				}
			}
		}

	private:
		/** The largest full rectangle with this corner that grows along one axis first. */
		void Grow(const TArray<uint8>& Left, int32 Column, int32 Row, int32& EndColumn, int32& EndRow, bool bColumnsFirst) const
		{
			const auto IsFull = [&](int32 FromColumn, int32 ToColumn, int32 FromRow, int32 ToRow)
			{
				for (int32 AtRow = FromRow; AtRow < ToRow; ++AtRow)
				{
					for (int32 At = FromColumn; At < ToColumn; ++At)
					{
						if (!Left[AtRow * Count + At])
						{
							return false;
						}
					}
				}
				return true;
			};
			EndColumn = Column + 1;
			EndRow = Row + 1;
			for (const bool bColumns : { bColumnsFirst, !bColumnsFirst })
			{
				if (bColumns)
				{
					while (EndColumn < Count && IsFull(EndColumn, EndColumn + 1, Row, EndRow))
					{
						++EndColumn;
					}
				}
				else
				{
					while (EndRow < Count && IsFull(Column, EndColumn, EndRow, EndRow + 1))
					{
						++EndRow;
					}
				}
			}
		}

		double Middle(int32 Index) const { return (Index + 0.5) * Cell - Half; }

		double Cell;
		double Half;
		int32 Count;
		TArray<uint8> Cells;
	};

	/** A point at this angle (0 is east, 90 is north) and distance from the middle. */
	FVector PointAround(double Degrees, double Radius)
	{
		const double Angle = FMath::DegreesToRadians(Degrees);
		return FVector(Radius * FMath::Cos(Angle), Radius * FMath::Sin(Angle), 0.0);
	}

	/** The middle of the winding tunnel through the mound of a hive. */
	FVector AlongTunnel(double Degrees)
	{
		return PointAround(Degrees, 3500.0 + 260.0 * FMath::Cos(FMath::DegreesToRadians((Degrees - 90.0) * 7.0)));
	}

	/**
	 * The round mound of a hive, 92 metres across. A winding tunnel leads through it from door to door, with egg chambers beside it to
	 * take cover in. Two gates for vehicles cut through the mound on the south side, away from the door of the main building.
	 */
	void AddMound(FBuilder& B)
	{
		constexpr double Cell = 100.0;
		constexpr double Radius = 4600.0;
		constexpr double CourtRadius = 2600.0;
		constexpr double GateSouth = FPWLayout::HiveGate - 600.0;
		constexpr double GateNorth = FPWLayout::HiveGate + 600.0;
		constexpr double TunnelWidth = 420.0;
		constexpr double SideDoor = 1100.0;
		const auto Mirrored = [](const FVector& Place, double Side) { return FVector(Place.X * Side, Place.Y, Place.Z); };

		FCells Mound(Cell, Radius);
		Mound.Disc(true, 0, 0, Radius);
		Mound.Disc(false, 0, 0, CourtRadius);
		Mound.Rect(false, -Radius, GateSouth, Radius, GateNorth);
		FCells Roof = Mound;

		// The tunnel: a long part in the north and a short one in the south, with the gates between them.
		constexpr double Step = 2.0;
		const double Parts[2][2] = { { -14.0, 194.0 }, { 246.0, 294.0 } };
		for (const auto& Part : Parts)
		{
			for (double Angle = Part[0]; Angle < Part[1]; Angle += Step)
			{
				Mound.Tunnel(false, AlongTunnel(Angle), AlongTunnel(Angle + Step), TunnelWidth);
			}
			int32 Number = 0;
			for (double Angle = Part[0]; Angle <= Part[1]; Angle += 8.0)
			{
				B.Stop(AlongTunnel(Angle));
				if (Number++ % 2 == 0)
				{
					B.Out.Lamps.Add(AlongTunnel(Angle) + FVector(0, 0, 300));
				}
			}
		}

		for (const double Side : { -1.0, 1.0 })
		{
			// Egg chambers, in turn on the outside and the inside of the tunnel.
			struct FChamber { double Angle; double Distance; };
			for (const FChamber& Chamber : { FChamber{ 72, 4130 }, FChamber{ 53, 3050 }, FChamber{ 38, 4130 }, FChamber{ 2, 4130 }, FChamber{ -8, 3050 }, FChamber{ -77, 4130 } })
			{
				const FVector Place = Mirrored(PointAround(Chamber.Angle, Chamber.Distance), Side);
				Mound.Disc(false, Place.X, Place.Y, 270.0);
				Mound.Tunnel(false, Place, Mirrored(AlongTunnel(Chamber.Angle), Side), 320.0);
				// At the back, seen from the tunnel.
				B.Crate(Place.X + ((Place.X > 0.0) == (Chamber.Distance > 3500.0) ? 130.0 : -130.0), Place.Y, 0, 90, 90, 100);
				B.Stop(Place);
				B.Stop(Mirrored(AlongTunnel(Chamber.Angle), Side));
			}
			// The ways out to the courtyard.
			for (const double Angle : { 64.0, 14.0, -74.0 })
			{
				const FVector Inside = Mirrored(AlongTunnel(Angle), Side);
				const FVector Outside = Mirrored(PointAround(Angle, CourtRadius - 150.0), Side);
				Mound.Tunnel(false, Inside, Outside, 320.0);
				B.Stop(Inside);
				B.Stop(Outside);
			}

			// A door in the side of the mound.
			const double TunnelX = AlongTunnel(18.0).X;
			Mound.Rect(false, FMath::Min(Side * TunnelX, Side * Radius), SideDoor - 100.0, FMath::Max(Side * TunnelX, Side * Radius), SideDoor + 100.0);
			B.Box(FVector(Side * 4190, SideDoor - 100.0, DoorHeight), FVector(Side * 4310, SideDoor + 100.0, Ceiling), EPWPaint::Trim);
			B.Out.Doors.Add(FBuilder::Panel(
				FVector(FMath::Min(Side * 4235, Side * 4265), SideDoor - 100.0, 0), FVector(FMath::Max(Side * 4235, Side * 4265), SideDoor + 100.0, DoorHeight)));
			B.Stop(FVector(Side * TunnelX, SideDoor, 0));
			B.Stop(FVector(Side * 3950, SideDoor, 0));
			B.Stop(FVector(Side * 5000, SideDoor, 0), true);

			// A door at each end.
			const double EndInside = Side > 0.0 ? AlongTunnel(90.0).Y : AlongTunnel(270.0).Y;
			Mound.Rect(false, -100, FMath::Min(EndInside, Side * Radius), 100, FMath::Max(EndInside, Side * Radius));
			B.Box(FVector(-100, Side * 4290, DoorHeight), FVector(100, Side * 4410, Ceiling), EPWPaint::Trim);
			B.Out.Doors.Add(FBuilder::Panel(FVector(-100, FMath::Min(Side * 4335, Side * 4365), 0), FVector(100, FMath::Max(Side * 4335, Side * 4365), DoorHeight)));
			B.Stop(FVector(0, EndInside, 0));
			B.Stop(FVector(0, Side * 5000, 0), true);

			// A gate: bones on both sides of a membrane, and one across the top.
			constexpr double GateX = 3450.0;
			B.Out.Shields.Add(FBuilder::Panel(FVector(Side * GateX - 10, GateSouth, 0), FVector(Side * GateX + 10, GateNorth, 650)));
			B.Box(FVector(Side * 3340, GateSouth - 190, 0), FVector(Side * 3560, GateSouth + 10, 850), EPWPaint::Trim);
			B.Box(FVector(Side * 3340, GateNorth - 10, 0), FVector(Side * 3560, GateNorth + 190, 850), EPWPaint::Trim);
			B.Box(FVector(Side * 3340, GateSouth, 650), FVector(Side * 3560, GateNorth, 850), EPWPaint::Trim);
			B.Stop(FVector(Side * 5500, FPWLayout::HiveGate, 0), true, true);
			B.Stop(FVector(Side * 5500, 0, 0), true, true);
			B.Stop(FVector(Side * 5500, 5500, 0), true, true);
			B.Stop(FVector(Side * 5500, -5500, 0), true, true);

			// The courtyard.
			B.Stop(FVector(Side * 3000, FPWLayout::HiveGate, 0), false, true);
			B.Stop(FVector(Side * 1900, -1800, 0), false, true);
			B.Stop(FVector(Side * 1900, 300, 0), false, true);
			B.Stop(FVector(Side * 1550, 1300, 0), false, true);
			B.Crate(Side * 1900, 1500, 0, 200, 200, 160);
			B.Crate(Side * 900, 2200, 0, 260, 90, 110);
			B.Crate(Side * 2330, -700, 0, 90, 260, 110);
		}
		B.Stop(FVector(0, 1950, 0), false, true);
		B.Stop(FVector(0, -1950, 0), false, true);

		Mound.Build(B, 0, Ceiling, EPWPaint::Wall);
		// The top is a little higher in the middle of the ring than at its edges.
		Roof.Build(B, Ceiling, 550, EPWPaint::Wall);
		FCells Ridge = Roof;
		Ridge.Disc(false, 0, 0, 3100);
		Ridge.Mark(false, [](double X, double Y) { return X * X + Y * Y > 4100.0 * 4100.0; });
		Ridge.Rect(false, -Radius, GateSouth - 200.0, Radius, GateNorth + 200.0);
		Ridge.Build(B, 550, 700, EPWPaint::Partition);

		FCells Paving(Cell, Radius);
		Paving.Disc(true, 0, 0, 4450);
		Paving.Rect(false, -1300, -1300, 1300, 1300);
		Paving.Build(B, 0, 3, EPWPaint::Floor, false);
	}

	/**
	 * The heart of a hive: a round building in the middle of the courtyard with one door, facing north. An open pit leads down to the
	 * spawn rooms, two ramps lead up, and the control room looks down into the pit.
	 */
	void AddHeart(FBuilder& B)
	{
		constexpr double Cell = 50.0;
		constexpr double Half = 1300.0;
		constexpr double Outer = 1230.0;
		constexpr double Inner = 1080.0;
		constexpr double Down = -FPWLayout::FloorHeight;
		constexpr double Up = FPWLayout::FloorHeight;
		B.Hole(-Half, Half);

		// The round wall. The front has the door and a wide window above it, with a narrower window on each side.
		FCells Shell(Cell, Half);
		Shell.Disc(true, 0, 0, Outer);
		Shell.Disc(false, 0, 0, Inner);
		const auto IsFront = [](double X, double Y) { return Y > 0.0 && FMath::Abs(X) < 300.0; };
		const auto IsWindow = [](double X, double Y) { return Y > 0.0 && FMath::Abs(X) > 450.0 && FMath::Abs(X) < 650.0; };
		FCells Front = Shell;
		Front.Mark(false, [&](double X, double Y) { return !IsFront(X, Y); });
		FCells Windows = Shell;
		Windows.Mark(false, [&](double X, double Y) { return !IsWindow(X, Y); });
		Shell.Mark(false, [&](double X, double Y) { return IsFront(X, Y) || IsWindow(X, Y); });
		Shell.Build(B, 0, 2 * Up, EPWPaint::Wall);
		Front.Build(B, DoorHeight, Up + 110, EPWPaint::Wall);
		Front.Build(B, Up + 200, 2 * Up, EPWPaint::Wall);
		Windows.Build(B, 0, Up + 110, EPWPaint::Wall);
		Windows.Build(B, Up + 200, 2 * Up, EPWPaint::Wall);
		B.Out.Doors.Add(FBuilder::Panel(FVector(-300, 1115, 0), FVector(300, 1145, DoorHeight)));
		for (const double Side : { -1.0, 1.0 })
		{
			// Teeth beside the door.
			B.Box(FVector(Side * 320, 1150, 0), FVector(Side * 420, 1330, DoorHeight + 50), EPWPaint::Trim);
		}

		// A dome of three steps.
		const double Steps[3][2] = { { Outer, 2 * Up + 60 }, { 900, 2 * Up + 220 }, { 500, 2 * Up + 360 } };
		double Foot = 2 * Up;
		for (const auto& Step : Steps)
		{
			FCells Dome(100.0, Half);
			Dome.Disc(true, 0, 0, Step[0]);
			Dome.Build(B, Foot, Step[1], EPWPaint::Partition);
			Foot = Step[1];
		}

		// The floors, with the pit, and above it the well that the control room looks down.
		FCells Ground(Cell, Half);
		Ground.Rect(true, -Half, -Half, Half, Half);
		Ground.Rect(false, -300, -450, 300, 100);
		Ground.Build(B, -Slab, 0, EPWPaint::Floor);
		FCells Above(Cell, Half);
		Above.Disc(true, 0, 0, Inner + Cell);
		Above.Rect(false, -250, -450, 250, 100);
		Above.Rect(false, 650, -550, 900, 0);
		Above.Rect(false, -900, -550, -650, 0);
		Above.Build(B, Up - Slab, Up, EPWPaint::Floor);

		// The basement: a landing at the foot of the pit, and four chambers.
		FCells Earth(Cell, Half);
		Earth.Rect(true, -Half, -Half, Half, Half);
		Earth.Rect(false, -300, -700, 300, 100);
		Earth.Disc(false, 0, -750, 350);
		for (const double Side : { -1.0, 1.0 })
		{
			for (const double Y : { -750.0, 550.0 })
			{
				Earth.Disc(false, Side * 820, Y, 400);
				for (const double X : { 680.0, 960.0 })
				{
					B.Spawn(Side * X, Y - 110, Down, Side > 0.0 ? 180.0 : 0.0);
					B.Spawn(Side * X, Y + 110, Down, Side > 0.0 ? 180.0 : 0.0);
				}
				B.Out.SpawnMachines.Add(FVector(Side * 1140, Y, Down));
				B.Out.Lamps.Add(FVector(Side * 820, Y, Down + 300));
				B.Stop(FVector(Side * 820, Y, Down));
			}
			Earth.Tunnel(false, FVector(0, -750, 0), FVector(Side * 820, -750, 0), 300);
			Earth.Tunnel(false, FVector(Side * 820, -750, 0), FVector(Side * 820, 550, 0), 300);
			B.Stop(FVector(Side * 820, -100, Down));
		}
		// A back way between the two upper chambers, so that nobody is locked in from one side.
		Earth.Tunnel(false, FVector(-820, 550, 0), FVector(820, 550, 0), 250);
		B.Stop(FVector(0, 550, Down));
		B.Stop(FVector(0, -780, Down));
		B.Out.Lamps.Add(FVector(0, -750, Down + 300));
		B.Out.Lamps.Add(FVector(0, 550, Down + 300));
		Earth.Build(B, Down, -Slab, EPWPaint::Wall);
		B.Box(FVector(-Half, -Half, Down - Slab), FVector(Half, Half, Down), EPWPaint::Floor);

		// The pit, and the hall around it.
		B.Stairs(FVector(0, -460, Down), FVector(0, 560, 0), 600);
		B.Stop(FVector(0, 1600, 0));
		B.Stop(FVector(0, 950, 0));
		B.Stop(FVector(0, 450, 0));
		for (const double Side : { -1.0, 1.0 })
		{
			B.Stop(FVector(Side * 480, 450, 0));
			B.Stop(FVector(Side * 480, -200, 0));
			B.Stop(FVector(Side * 480, -700, 0));
			B.Stop(FVector(Side * 775, 300, 0));
			B.Crate(Side * 450, 750, 0, 150, 150, 110);
			B.Stairs(FVector(Side * 775, 0, 0), FVector(0, -560, 0), 250);
			B.Out.Lamps.Add(FVector(Side * 600, 500, 300));
			B.Out.Lamps.Add(FVector(Side * 480, -500, 300));

			// Upstairs. A thick rib hides the ramps from the console.
			B.Box(FVector(Side * 600, -550, Up), FVector(Side * 650, 0, Up + Ceiling), EPWPaint::Trim);
			B.Crate(Side * 400, 150, Up, 200, 60, 110);
			B.Crate(Side * 420, 700, Up, 120, 120, 110);
			B.Stop(FVector(Side * 420, -640, Up));
			B.Stop(FVector(Side * 420, -200, Up));
			B.Stop(FVector(Side * 420, 0, Up));
			B.Stop(FVector(Side * 200, 220, Up));
			B.Stop(FVector(Side * 600, 320, Up));
			B.Out.Lamps.Add(FVector(Side * 450, 450, Up + 300));
			B.Out.Lamps.Add(FVector(Side * 450, -650, Up + 300));
		}
		B.Stop(FVector(0, 300, Up));
		B.Stop(FVector(0, -700, 0));
		B.Out.Console = FVector(0, 480, Up);
	}

	FPWLayout BuildHive()
	{
		FBuilder B;
		B.Out.HalfSize = 4600.0;
		B.Out.bHive = true;
		B.Out.GateOffset = FPWLayout::HiveGate;
		AddMound(B);
		AddHeart(B);
		B.Out.VehiclePad = FVector(1900, 300, 0);
		B.Out.TruckSpot = FVector(-1900, 300, 0);
		B.Out.TruckSpotHalfSize = FVector2D(550, 600);
		return B.Out;
	}

	/**
	 * A spire, the Brood's outpost tower: round, 17 metres across and four floors high. The ramps are on opposite sides, so on each floor
	 * attackers have to cross from one half to the other. A shaft in the middle goes all the way down from the control room.
	 */
	FPWLayout BuildSpire()
	{
		constexpr double Cell = 50.0;
		constexpr double Half = 850.0;
		constexpr double Inner = 740.0;
		constexpr double Up = FPWLayout::FloorHeight;
		constexpr double Shaft = 120.0;
		constexpr int32 Floors = 4;
		FBuilder B;
		B.Out.bHive = true;
		B.Out.HalfSize = Half;

		FCells Shell(Cell, Half);
		Shell.Disc(true, 0, 0, Half);
		Shell.Disc(false, 0, 0, Inner);
		const auto IsWindow = [](double X, double Y) { return FMath::Min(FMath::Abs(X), FMath::Abs(Y)) < 100.0; };
		FCells Windows = Shell;
		Windows.Mark(false, [&](double X, double Y) { return !IsWindow(X, Y); });
		FCells Door = Windows;
		Door.Mark(false, [](double X, double Y) { return Y > 0.0 || FMath::Abs(X) > 100.0; });
		FCells NoDoor = Windows;
		NoDoor.Mark(false, [](double X, double Y) { return Y < 0.0 && FMath::Abs(X) < 100.0; });
		Shell.Mark(false, IsWindow);
		Shell.Build(B, 0, Floors * Up, EPWPaint::Wall);
		NoDoor.Build(B, 0, 240, EPWPaint::Wall);
		double Foot = 240.0;
		for (int32 Level = 1; Level < Floors; ++Level)
		{
			Windows.Build(B, Foot, Up * Level + 110, EPWPaint::Wall);
			Foot = Up * Level + 200;
		}
		Windows.Build(B, Foot, Floors * Up, EPWPaint::Wall);
		B.Out.Doors.Add(FBuilder::Panel(FVector(-100, -805, 0), FVector(100, -785, 240)));
		for (const double Side : { -1.0, 1.0 })
		{
			B.Box(FVector(Side * 110, -930, 0), FVector(Side * 190, -800, 290), EPWPaint::Trim);
		}
		const double Steps[3][2] = { { Half, 60 }, { 600, 260 }, { 300, 520 } };
		Foot = Floors * Up;
		for (const auto& Step : Steps)
		{
			FCells Top(Cell, Half);
			Top.Disc(true, 0, 0, Step[0]);
			Top.Build(B, Foot, Floors * Up + Step[1], EPWPaint::Partition);
			Foot = Floors * Up + Step[1];
		}

		FCells Paving(Cell, Half);
		Paving.Disc(true, 0, 0, Inner + Cell);
		Paving.Rect(true, -100, -850, 100, 0);
		Paving.Build(B, 0, 3, EPWPaint::Floor, false);
		for (int32 Level = 1; Level < Floors; ++Level)
		{
			// Each ramp goes up through a hole on its own side.
			const double Side = Level == 2 ? -1.0 : 1.0;
			FCells Floor(Cell, Half);
			Floor.Disc(true, 0, 0, Inner + Cell);
			Floor.Rect(false, -Shaft, -Shaft, Shaft, Shaft);
			Floor.Rect(false, FMath::Min(Side * 400, Side * 650), -250, FMath::Max(Side * 400, Side * 650), 250);
			Floor.Build(B, Up * Level - Slab, Up * Level, EPWPaint::Floor);
			const double Way = Level == 2 ? -1.0 : 1.0;
			B.Stairs(FVector(Side * 525, -Way * 280, Up * (Level - 1)), FVector(0, Way * 530, 0), 250);
		}

		for (int32 Level = 0; Level < Floors; ++Level)
		{
			const double At = Up * Level;
			for (const double Side : { -1.0, 1.0 })
			{
				if (Level < Floors - 1 && (Level > 0 || Side > 0.0))
				{
					// Ribs across the floor, each with an opening. The one inside the door is left out.
					B.WallY(FMath::Min(Side * 150, Side * 740), FMath::Max(Side * 150, Side * 740), 0, 40, At, Ceiling, EPWPaint::Partition, { { Side * 440, 200 } });
				}
				B.Out.Lamps.Add(FVector(Side * 450, 450, At + 300));
				B.Out.Lamps.Add(FVector(Side * 450, -450, At + 300));
				for (const double Y : { -440.0, 440.0 })
				{
					B.Stop(FVector(Side * 430, Y, At));
					B.Stop(FVector(Side * 120, Y, At));
				}
				B.Stop(FVector(Side * 260, 0, At));
			}
		}
		B.Stop(FVector(120, -650, 0));
		B.Stop(FVector(-120, -650, 0));
		B.Stop(FVector(0, -680, 0));
		B.Stop(FVector(0, -1350, 0), true, true);
		for (const double X : { -1.0, 1.0 })
		{
			B.Stop(FVector(X * 1350, -1350, 0), true, true);
			B.Stop(FVector(X * 1350, 1350, 0), true, true);
			for (const double Y : { -1.0, 1.0 })
			{
				B.Spawn(X * 110, Y * 330, Up * 2, X > 0.0 ? 0.0 : 180.0);
				B.Spawn(X * 250, Y * 560, Up * 2, X > 0.0 ? 0.0 : 180.0);
			}
			B.Out.SpawnMachines.Add(FVector(X * 200, 680, Up * 2));
			B.Out.SpawnMachines.Add(FVector(X * 200, -680, Up * 2));
		}
		B.Crate(-150, 300, Up * 3, 220, 60, 110);
		B.Crate(-150, -300, Up * 3, 220, 60, 110);
		B.Out.Console = FVector(-420, 0, Up * 3);
		return B.Out;
	}

	/** Cuts the part of a line that is over a box, seen from above. Returns false if none is. */
	bool ClipAbove(const FPWBox& Box, double Grow, const FVector& From, const FVector& To, double& Enter, double& Leave)
	{
		Enter = 0.0;
		Leave = 1.0;
		for (int32 Axis = 0; Axis < 2; ++Axis)
		{
			const double Start = Axis == 0 ? From.X : From.Y;
			const double Move = Axis == 0 ? To.X - From.X : To.Y - From.Y;
			const double Low = (Axis == 0 ? Box.Min.X : Box.Min.Y) - Grow;
			const double High = (Axis == 0 ? Box.Max.X : Box.Max.Y) + Grow;
			if (FMath::Abs(Move) < 1.e-6)
			{
				if (Start <= Low || Start >= High)
				{
					return false;
				}
				continue;
			}
			const double First = (Low - Start) / Move;
			const double Second = (High - Start) / Move;
			Enter = FMath::Max(Enter, FMath::Min(First, Second));
			Leave = FMath::Min(Leave, FMath::Max(First, Second));
		}
		return Enter < Leave;
	}
}

bool FPWLayout::IsClear(const FVector& From, const FVector& To, double Radius) const
{
	constexpr double Step = 48.0; // Anything lower than this is walked over.
	constexpr double Head = 185.0;
	for (const FPWBox& Box : Blocks)
	{
		double Enter = 0.0;
		double Leave = 0.0;
		if (!Box.bSolid || !ClipAbove(Box, Radius, From, To, Enter, Leave))
		{
			continue;
		}
		const double FloorIn = From.Z + (To.Z - From.Z) * Enter;
		const double FloorOut = From.Z + (To.Z - From.Z) * Leave;
		// On stairs the feet are never far below the line, so the highest point of the line decides what is walked over.
		if (Box.Max.Z > FMath::Max(FloorIn, FloorOut) + Step && Box.Min.Z < FMath::Min(FloorIn, FloorOut) + Head)
		{
			return false;
		}
	}
	return true;
}

bool FPWLayout::HasFloor(const FVector& From, const FVector& To) const
{
	constexpr double Spacing = 30.0;
	constexpr double Tolerance = 50.0;
	const int32 Count = 1 + static_cast<int32>(FVector::Dist(From, To) / Spacing);
	for (int32 Index = 0; Index <= Count; ++Index)
	{
		const FVector Foot = From + (To - From) * (static_cast<double>(Index) / Count);
		const auto IsOver = [&Foot](const FPWBox& Box)
		{
			return Foot.X >= Box.Min.X && Foot.X <= Box.Max.X && Foot.Y >= Box.Min.Y && Foot.Y <= Box.Max.Y;
		};
		bool bFloor = FMath::Abs(Foot.Z) < Tolerance && !(bBasement && IsOver(Basement));
		for (const FPWBox& Box : Blocks)
		{
			if (bFloor)
			{
				break;
			}
			bFloor = Box.bSolid && IsOver(Box) && FMath::Abs(Box.Max.Z - Foot.Z) < Tolerance;
		}
		if (!bFloor)
		{
			return false;
		}
	}
	return true;
}

int32 FPWLayout::FindCrossed(const TArray<FPWBox>& Panels, const FVector& From, const FVector& To)
{
	for (int32 Index = 0; Index < Panels.Num(); ++Index)
	{
		double Enter = 0.0;
		double Leave = 0.0;
		if (FMath::Min(From.Z, To.Z) < Panels[Index].Max.Z && FMath::Max(From.Z, To.Z) > Panels[Index].Min.Z - 50.0
			&& ClipAbove(Panels[Index], 0.0, From, To, Enter, Leave))
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

const FPWLayout& FPWLayout::GetMainBase()
{
	static const FPWLayout Layout = BuildMainBase();
	return Layout;
}

const FPWLayout& FPWLayout::GetHive()
{
	static const FPWLayout Layout = BuildHive();
	return Layout;
}

const FPWLayout& FPWLayout::GetSpire()
{
	static const FPWLayout Layout = BuildSpire();
	return Layout;
}

const FPWLayout& FPWLayout::GetTower()
{
	static const FPWLayout Layout = BuildTower();
	return Layout;
}
