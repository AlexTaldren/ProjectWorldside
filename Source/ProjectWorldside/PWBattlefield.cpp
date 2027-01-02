#include "PWBattlefield.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "PWBases.h"
#include "PWBlocks.h"
#include "PWCapturePoint.h"
#include "PWCharacter.h"
#include "PWDaylight.h"
#include "PWLayout.h"
#include "PWRoutes.h"
#include "PWSpawnSpot.h"
#include "PWVehicle.h"
#include "PWVehiclePad.h"
#include "PWVehicles.h"

namespace
{
	/** What is left of a flat rectangle when another one is cut out of it. */
	void CutOut(TArray<FPWBox>& Pieces, const FVector& Min, const FVector& Max)
	{
		TArray<FPWBox> Left;
		const auto Keep = [&Left](double X0, double Y0, double X1, double Y1)
		{
			if (X1 > X0 && Y1 > Y0)
			{
				FPWBox Piece;
				Piece.Min = FVector(X0, Y0, 0.0);
				Piece.Max = FVector(X1, Y1, 0.0);
				Left.Add(Piece);
			}
		};
		for (const FPWBox& Piece : Pieces)
		{
			const double X0 = FMath::Clamp(Min.X, Piece.Min.X, Piece.Max.X);
			const double X1 = FMath::Clamp(Max.X, Piece.Min.X, Piece.Max.X);
			const double Y0 = FMath::Clamp(Min.Y, Piece.Min.Y, Piece.Max.Y);
			const double Y1 = FMath::Clamp(Max.Y, Piece.Min.Y, Piece.Max.Y);
			if (X1 <= X0 || Y1 <= Y0)
			{
				Left.Add(Piece);
				continue;
			}
			Keep(Piece.Min.X, Piece.Min.Y, X0, Piece.Max.Y);
			Keep(X1, Piece.Min.Y, Piece.Max.X, Piece.Max.Y);
			Keep(X0, Piece.Min.Y, X1, Y0);
			Keep(X0, Y1, X1, Piece.Max.Y);
		}
		Pieces = Left;
	}

	constexpr double HomeGates[] = { -6000.0, 0.0, 6000.0 };
	constexpr double GroundHalfThickness = 50.0;
}

const TArray<FPWPlannedBase>& APWBattlefield::GetPlan()
{
	// The lattice links the main bases, and each home to the gate beside it. Towers aren't part of it, but
	// a side needs one next to a main base before it can attack there. The towers in the middle of each half count for both bases there.
	// The doors of the towers face the middle line, as far from one side as from the other.
	static const TArray<FPWPlannedBase> Plan = {
		{ TEXT("West Gate"), true, false, FVector(-19000, 0, 0), false, EPWFaction::Compact, { 1, 2, 3 } },
		{ TEXT("Ridge Tower"), false, false, FVector(-9500, 8500, 0), false, EPWFaction::None, {} },
		{ TEXT("Mill Tower"), false, false, FVector(-9500, -8500, 0), true, EPWFaction::None, {} },
		{ TEXT("Crossing"), true, false, FVector(0, 0, 0), false, EPWFaction::None, { 0, 1, 2, 4, 5, 6 } },
		{ TEXT("Quarry Tower"), false, true, FVector(9500, 8500, 0), false, EPWFaction::None, {} },
		{ TEXT("Works Tower"), false, true, FVector(9500, -8500, 0), true, EPWFaction::None, {} },
		{ TEXT("East Gate"), true, true, FVector(19000, 0, 0), true, EPWFaction::Brood, { 3, 4, 5 } },
	};
	return Plan;
}

uint32& APWBattlefield::GetHives()
{
	static uint32 Hives = []
	{
		uint32 Planned = 0;
		for (int32 Index = 0; Index < GetPlan().Num(); ++Index)
		{
			Planned |= GetPlan()[Index].bHive ? 1u << Index : 0u;
		}
		return Planned;
	}();
	return Hives;
}

void APWBattlefield::SetHive(int32 Index, bool bHive)
{
	const uint32 Bit = 1u << Index;
	GetHives() = bHive ? GetHives() | Bit : GetHives() & ~Bit;
}

TArray<FPWSite> APWBattlefield::GetSites()
{
	TArray<FPWSite> Sites;
	for (int32 Index = 0; Index < GetPlan().Num(); ++Index)
	{
		const FPWPlannedBase& Base = GetPlan()[Index];
		const bool bHive = (GetHives() & (1u << Index)) != 0;
		FPWSite Site;
		Site.Layout = Base.bMain ? (bHive ? &FPWLayout::GetHive() : &FPWLayout::GetMainBase()) : bHive ? &FPWLayout::GetSpire() : &FPWLayout::GetTower();
		Site.Place = Base.Place;
		Site.bTurned = Base.bTurned;
		Sites.Add(Site);
	}
	return Sites;
}

TArray<FPWBox> APWBattlefield::GetHomeWalls()
{
	constexpr double GateHalfWidth = 1000.0;
	constexpr double Height = 500.0;
	TArray<FPWBox> Walls;
	for (const double Line : { -HomeLine, HomeLine })
	{
		double From = -HalfWidth;
		const auto AddPiece = [&](double To)
		{
			FPWBox Piece;
			Piece.Min = FVector(Line - 50.0, From, 0.0);
			Piece.Max = FVector(Line + 50.0, To, Height);
			Walls.Add(Piece);
		};
		for (const double Gate : HomeGates)
		{
			AddPiece(Gate - GateHalfWidth);
			From = Gate + GateHalfWidth;
		}
		AddPiece(HalfWidth);
	}
	return Walls;
}

const FPWRouteMap& APWBattlefield::GetRoutes()
{
	const auto Make = []
	{
		// On both sides of every gate in the home walls.
		constexpr double Beyond = 600.0;
		TArray<FVector> Stops;
		for (const double Line : { -HomeLine, HomeLine })
		{
			for (const double Gate : HomeGates)
			{
				Stops.Add(FVector(Line - Beyond, Gate, 0.0));
				Stops.Add(FVector(Line + Beyond, Gate, 0.0));
			}
		}
		FPWRouteMap New;
		New.Build(GetSites(), GetHomeWalls(), Stops);
		return New;
	};
	// Worked out again when a hive has been rebuilt. That takes a few hundredths of a second.
	static uint32 MadeFor = GetHives();
	static FPWRouteMap Routes = Make();
	if (MadeFor != GetHives())
	{
		MadeFor = GetHives();
		Routes = Make();
	}
	return Routes;
}

APWBattlefield::APWBattlefield()
{
	bReplicates = true;
	bAlwaysRelevant = true;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Static);
	PWDaylight::Add(*this, RootComponent);

	TArray<FPWBox> Pieces;
	Pieces.AddDefaulted();
	Pieces[0].Min = FVector(-HalfLength, -HalfWidth, 0.0);
	Pieces[0].Max = FVector(HalfLength, HalfWidth, 0.0);
	for (const FPWSite& Site : GetSites())
	{
		if (Site.Layout->bBasement)
		{
			const FVector A = Site.ToWorld(Site.Layout->Basement.Min);
			const FVector B = Site.ToWorld(Site.Layout->Basement.Max);
			CutOut(Pieces, FVector(FMath::Min(A.X, B.X), FMath::Min(A.Y, B.Y), 0.0), FVector(FMath::Max(A.X, B.X), FMath::Max(A.Y, B.Y), 0.0));
		}
	}
	int32 Number = 0;
	for (const FPWBox& Piece : Pieces)
	{
		const FVector Size = Piece.GetSize() / 100.0;
		Ground.Add(PWBlocks::Add(*this, RootComponent, FName(TEXT("Ground"), ++Number), Piece.GetCentre() - FVector(0, 0, GroundHalfThickness), FVector(Size.X, Size.Y, GroundHalfThickness / 50), true));
	}

	// The land beyond the edges. It leaves out the map itself, or it would be seen in the basements.
	constexpr double Far = 300000.0;
	Pieces.Reset();
	Pieces.AddDefaulted();
	Pieces[0].Min = FVector(-Far, -Far, 0.0);
	Pieces[0].Max = FVector(Far, Far, 0.0);
	CutOut(Pieces, FVector(-HalfLength, -HalfWidth, 0.0), FVector(HalfLength, HalfWidth, 0.0));
	Number = 0;
	for (const FPWBox& Piece : Pieces)
	{
		const FVector Size = Piece.GetSize() / 100.0;
		FarGround.Add(PWBlocks::Add(*this, RootComponent, FName(TEXT("FarGround"), ++Number), Piece.GetCentre() - FVector(0, 0, 65), FVector(Size.X, Size.Y, 1), false));
	}
	Edges.Add(PWBlocks::Add(*this, RootComponent, TEXT("EdgeNorth"), FVector(0, HalfWidth, 400), FVector(HalfLength / 50, 1, 8), true));
	Edges.Add(PWBlocks::Add(*this, RootComponent, TEXT("EdgeSouth"), FVector(0, -HalfWidth, 400), FVector(HalfLength / 50, 1, 8), true));
	Edges.Add(PWBlocks::Add(*this, RootComponent, TEXT("EdgeEast"), FVector(HalfLength, 0, 400), FVector(1, HalfWidth / 50, 8), true));
	Edges.Add(PWBlocks::Add(*this, RootComponent, TEXT("EdgeWest"), FVector(-HalfLength, 0, 400), FVector(1, HalfWidth / 50, 8), true));

	Number = 0;
	for (const FPWBox& Wall : GetHomeWalls())
	{
		const bool bCompact = Wall.Min.X < 0.0;
		(bCompact ? CompactWalls : BroodWalls).Add(PWBlocks::Add(*this, RootComponent, FName(bCompact ? TEXT("CompactWall") : TEXT("BroodWall"), ++Number), Wall.GetCentre(), Wall.GetSize() / 100.0, true));
	}

	// Cover. Each piece also appears turned half way round the middle of the map, so that neither side has an advantage.
	struct FPiece { FVector2D Location; FVector Size; };
	const FPiece CoverPieces[] = {
		// Around Crossing, and on the way there from the towers.
		{ { 6400, 2200 }, { 2, 8, 2 } },
		{ { 6700, -2100 }, { 3, 6, 2.5 } },
		{ { 8300, 300 }, { 2, 10, 2.5 } },
		{ { 10300, -1800 }, { 6, 6, 5 } },
		{ { 10600, 2400 }, { 8, 2, 2 } },
		{ { 2600, 7000 }, { 8, 2, 2 } },
		{ { -2200, 7200 }, { 6, 3, 2.5 } },
		{ { 400, 9300 }, { 6, 6, 6 } },
		{ { 4200, 8900 }, { 2, 8, 2 } },
		{ { -4300, 9200 }, { 2, 8, 2 } },
		{ { 5600, 6200 }, { 5, 3, 3 } },
		{ { -5800, 6400 }, { 5, 3, 3 } },
		// The flanks.
		{ { 1800, 12600 }, { 7, 2, 2.5 } },
		{ { -3600, 13800 }, { 5, 5, 4 } },
		{ { 6200, 12400 }, { 2, 7, 2 } },
		{ { -8600, 12800 }, { 7, 2, 2 } },
		{ { 11200, 13600 }, { 4, 4, 3 } },
		{ { 16800, 12600 }, { 8, 3, 3 } },
		{ { -15400, 13200 }, { 6, 6, 5 } },
		// Around the towers.
		{ { 9000, 5900 }, { 7, 2, 2 } },
		{ { 7600, 7500 }, { 2, 5, 2.5 } },
		{ { 11900, 9200 }, { 2, 7, 2 } },
		{ { 10100, 11000 }, { 6, 2, 2.5 } },
		{ { -9900, 5900 }, { 7, 2, 2 } },
		{ { -11600, 7600 }, { 2, 5, 2.5 } },
		{ { -7200, 9300 }, { 2, 7, 2 } },
		// Between the towers and the outer bases, and in front of the homes.
		{ { 14600, 6800 }, { 3, 7, 2.5 } },
		{ { 17600, 7300 }, { 7, 2, 2 } },
		{ { -15200, 6900 }, { 3, 7, 2.5 } },
		{ { -19600, 7600 }, { 8, 3, 3 } },
		{ { 21800, 8600 }, { 5, 5, 4 } },
		{ { 25600, 2600 }, { 2, 8, 2 } },
		{ { 26200, -3200 }, { 6, 2, 2.5 } },
		{ { 27200, 7800 }, { 5, 5, 4 } },
		{ { 26800, -8600 }, { 2, 8, 3 } },
	};
	Number = 0;
	for (const FPiece& Piece : CoverPieces)
	{
		for (const double Turn : { 1.0, -1.0 })
		{
			const FVector Location(Piece.Location.X * Turn, Piece.Location.Y * Turn, Piece.Size.Z * 50.0);
			Cover.Add(PWBlocks::Add(*this, RootComponent, FName(TEXT("Cover"), ++Number), Location, Piece.Size, true));
		}
	}
	// Out here nothing is lit by the lamps inside the buildings, which shine through the walls.
	for (const TArray<TObjectPtr<UStaticMeshComponent>>* Blocks : { &Ground, &FarGround, &Edges, &CompactWalls, &BroodWalls, &Cover })
	{
		for (UStaticMeshComponent* Block : *Blocks)
		{
			Block->LightingChannels.bChannel1 = false;
		}
	}
}

void APWBattlefield::BeginPlay()
{
	Super::BeginPlay();
	for (UStaticMeshComponent* Piece : Ground)
	{
		PWBlocks::Paint(Piece, FLinearColor(0.16f, 0.2f, 0.11f));
	}
	for (UStaticMeshComponent* Piece : FarGround)
	{
		PWBlocks::Paint(Piece, FLinearColor(0.13f, 0.16f, 0.09f));
	}
	for (UStaticMeshComponent* Edge : Edges)
	{
		PWBlocks::Paint(Edge, FLinearColor(0.12f, 0.12f, 0.13f));
	}
	for (UStaticMeshComponent* Piece : Cover)
	{
		PWBlocks::Paint(Piece, FLinearColor(0.35f, 0.33f, 0.3f));
	}
	for (UStaticMeshComponent* Wall : CompactWalls)
	{
		PWBlocks::Paint(Wall, PWFaction::Color(EPWFaction::Compact) * 0.4f);
	}
	for (UStaticMeshComponent* Wall : BroodWalls)
	{
		PWBlocks::Paint(Wall, PWFaction::Color(EPWFaction::Brood) * 0.3f);
	}
}

EPWFaction APWBattlefield::GetHomeAt(const FVector& Location)
{
	return Location.X < -HomeLine ? EPWFaction::Compact : Location.X > HomeLine ? EPWFaction::Brood : EPWFaction::None;
}

FVector APWBattlefield::GetHomeCentre(EPWFaction Faction)
{
	constexpr double Middle = (HomeLine + HalfLength) / 2.0;
	return FVector(Faction == EPWFaction::Compact ? -Middle : Middle, 0.0, 0.0);
}

FVector APWBattlefield::KeepInside(const FVector& Location, double Margin)
{
	const double Edge = Margin + 50.0; // The edge walls are a metre thick.
	return FVector(
		FMath::Clamp(Location.X, -HalfLength + Edge, HalfLength - Edge),
		FMath::Clamp(Location.Y, -HalfWidth + Edge, HalfWidth - Edge),
		FMath::Min(Location.Z, Ceiling));
}

void APWBattlefield::SpawnVehiclePads()
{
	for (const double Side : { -1.0, 1.0 })
	{
		const FRotator FacingMiddle(0.0, Side > 0.0 ? 180.0 : 0.0, 0.0);
		const bool bCompact = GetHomeAt(FVector(Side * HalfLength, 0.0, 0.0)) == EPWFaction::Compact;
		const auto AddPad = [&](double X, double Y, TSubclassOf<APWVehicle> VehicleClass)
		{
			APWVehiclePad* Pad = GetWorld()->SpawnActor<APWVehiclePad>(FVector(Side * X, Y, 0.0), FacingMiddle);
			Pad->SetUp(bCompact ? EPWFaction::Compact : EPWFaction::Brood, VehicleClass);
		};
		for (const double Flank : { -1.0, 1.0 })
		{
			// Ground vehicles stand in line with the outer gates, and flyers closer to where soldiers appear.
			AddPad(HomeLine + 1300.0, Flank * 6000.0, bCompact ? TSubclassOf<APWVehicle>(APWTank::StaticClass()) : TSubclassOf<APWVehicle>(APWSiegeBeast::StaticClass()));
			AddPad(HomeLine + 1300.0, Flank * 7800.0, bCompact ? TSubclassOf<APWVehicle>(APWSupplyTruck::StaticClass()) : TSubclassOf<APWVehicle>(APWBearer::StaticClass()));
			AddPad(HomeLine + 2300.0, Flank * 3900.0, bCompact ? TSubclassOf<APWVehicle>(APWGunship::StaticClass()) : TSubclassOf<APWVehicle>(APWWyrm::StaticClass()));
		}
	}
}

APWCapturePoint* APWBattlefield::PlaceBase(UWorld* World, int32 Index, bool bHive)
{
	constexpr double SpawnHeight = 100.0;
	SetHive(Index, bHive);
	const FPWPlannedBase& Base = GetPlan()[Index];
	const FPWSite Site = GetSites()[Index];
	const double Turn = Base.bTurned ? 180.0 : 0.0;
	UClass* Kind = Base.bMain ? (bHive ? APWHive::StaticClass() : APWMainBase::StaticClass()) : bHive ? APWSpire::StaticClass() : APWTower::StaticClass();
	APWCapturePoint* Point = World->SpawnActor<APWCapturePoint>(Kind, Base.Place, FRotator(0.0, Turn, 0.0));
	Point->SetUp(Index, Base.Name, Base.Side, Base.Side, Base.Links);
	for (const FPWSpawnPlace& Place : Site.Layout->Spawns)
	{
		const FVector Location = Site.ToWorld(Place.Place) + FVector(0.0, 0.0, SpawnHeight);
		APWSpawnSpot* Spot = World->SpawnActor<APWSpawnSpot>(Location, FRotator(0.0, Place.Yaw + Turn, 0.0));
		Spot->Point = Point;
	}
	if (Base.bMain)
	{
		// Facing the way out.
		APWVehiclePad* Pad = World->SpawnActor<APWVehiclePad>(Site.ToWorld(Site.Layout->VehiclePad), FRotator(0.0, Turn - 90.0, 0.0));
		Pad->SetUpAtBase(Point, APWTank::StaticClass(), APWSiegeBeast::StaticClass());
	}
	return Point;
}

void APWBattlefield::Rebuild(APWCapturePoint& Old, bool bHive)
{
	UWorld* World = Old.GetWorld();
	const int32 Index = Old.GetIndex();
	constexpr double Margin = 200.0;
	const double Reach = Old.GetLayout().HalfSize + Margin;
	const auto IsInside = [&Old, Reach](const FVector& Location)
	{
		const FVector Local = Old.GetActorTransform().InverseTransformPosition(Location);
		return FMath::Max(FMath::Abs(Local.X), FMath::Abs(Local.Y)) < Reach;
	};

	// Who and what has to go outside, found before anything changes.
	TArray<APWCharacter*> Soldiers;
	for (TActorIterator<APWCharacter> It(World); It; ++It)
	{
		if (It->IsAlive() && !It->IsRiding() && IsInside(It->GetActorLocation()))
		{
			Soldiers.Add(*It);
		}
	}
	TArray<APWVehicle*> Vehicles;
	for (TActorIterator<APWVehicle> It(World); It; ++It)
	{
		if (It->IsAlive() && !It->Flies() && IsInside(It->GetActorLocation()))
		{
			Vehicles.Add(*It);
		}
	}

	for (TActorIterator<APWSpawnSpot> It(World); It; ++It)
	{
		if (It->Point == &Old)
		{
			It->Destroy();
		}
	}
	APWVehiclePad* OldPad = nullptr;
	for (TActorIterator<APWVehiclePad> It(World); It; ++It)
	{
		if (It->GetBase() == &Old)
		{
			OldPad = *It;
		}
	}
	APWCapturePoint* New = PlaceBase(World, Index, bHive);
	New->TakeOver(Old);
	if (OldPad)
	{
		for (TActorIterator<APWVehiclePad> It(World); It; ++It)
		{
			if (It->GetBase() == New)
			{
				It->TakeOver(*OldPad);
			}
		}
		OldPad->Destroy();
	}
	Old.Destroy();

	// Each goes to the closest place outside. Those who share one stand around it.
	const FPWSite Site = GetSites()[Index];
	const auto FindOutside = [&Site](const FVector& From, int32 Number, bool bWide)
	{
		FVector Best = From;
		double Closest = TNumericLimits<double>::Max();
		for (const FPWStop& Stop : Site.Layout->Stops)
		{
			const FVector Place = Site.ToWorld(Stop.Place);
			const double Away = FVector::DistSquared2D(Place, From);
			if (Stop.bOutside && (Stop.bWide || !bWide) && Away < Closest)
			{
				Closest = Away;
				Best = Place;
			}
		}
		const double Angle = Number * 2.4; // Never twice the same way.
		const double Spread = (bWide ? 500.0 : 90.0) * FMath::Sqrt(static_cast<double>(Number));
		const FVector Outward = (Best - Site.Place).GetSafeNormal2D() * Spread;
		return Best + Outward + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0) * Spread * 0.5;
	};
	for (int32 Number = 0; Number < Soldiers.Num(); ++Number)
	{
		APWCharacter* Soldier = Soldiers[Number];
		const FVector Place = FindOutside(Soldier->GetActorLocation(), Number, false) + FVector(0.0, 0.0, 100.0);
		if (!Soldier->TeleportTo(Place, Soldier->GetActorRotation()))
		{
			Soldier->SetActorLocation(Place, false, nullptr, ETeleportType::TeleportPhysics);
		}
	}
	for (int32 Number = 0; Number < Vehicles.Num(); ++Number)
	{
		APWVehicle* Vehicle = Vehicles[Number];
		if (!Vehicle->HasCrew())
		{
			Vehicle->Destroy();
			continue;
		}
		FPWDriveState Moved = Vehicle->GetState();
		const FVector Place = FindOutside(Moved.Location, Number, true);
		Moved.Location = FVector(Place.X, Place.Y, Vehicle->GetDriveRules().Radius + 50.0);
		Moved.Velocity = FVector::ZeroVector;
		Vehicle->SetState(Moved);
	}
}

void APWBattlefield::RestoreBases(UWorld* World)
{
	for (APWCapturePoint* Point : APWCapturePoint::GetAll(World))
	{
		const bool bHive = GetPlan()[Point->GetIndex()].bHive;
		if (Point->GetLayout().bHive != bHive)
		{
			Rebuild(*Point, bHive);
		}
	}
}

void APWBattlefield::SpawnBases()
{
	UWorld* World = GetWorld();
	constexpr double SpawnHeight = 100.0;
	for (int32 Index = 0; Index < GetPlan().Num(); ++Index)
	{
		PlaceBase(World, Index, GetPlan()[Index].bHive);
	}

	// 32 spots in each home, for the 64 players of the prototype.
	for (const double Side : { -1.0, 1.0 })
	{
		for (int32 Number = 0; Number < 32; ++Number)
		{
			const FVector Location(Side * (HomeLine + 1500.0 + 400.0 * (Number / 8)), -2100.0 + 600.0 * (Number % 8), SpawnHeight);
			APWSpawnSpot* Spot = World->SpawnActor<APWSpawnSpot>(Location, FRotator(0.0, Side > 0.0 ? 180.0 : 0.0, 0.0));
			Spot->HomeOf = GetHomeAt(Location);
		}
	}
	SpawnVehiclePads();
}
