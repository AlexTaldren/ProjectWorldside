#include "PWBattlefield.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "PWBlocks.h"
#include "PWCapturePoint.h"
#include "PWDaylight.h"
#include "PWSpawnSpot.h"
#include "PWVehiclePad.h"
#include "PWVehicles.h"

APWBattlefield::APWBattlefield()
{
	bReplicates = true;
	bAlwaysRelevant = true;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Static);
	PWDaylight::Add(*this, RootComponent);

	Ground = PWBlocks::Add(*this, RootComponent, TEXT("Ground"), FVector(0, 0, -50), FVector(HalfLength / 50, HalfWidth / 50, 1), true);
	FarGround = PWBlocks::Add(*this, RootComponent, TEXT("FarGround"), FVector(0, 0, -65), FVector(6000, 6000, 1), false);
	Edges.Add(PWBlocks::Add(*this, RootComponent, TEXT("EdgeNorth"), FVector(0, HalfWidth, 400), FVector(HalfLength / 50, 1, 8), true));
	Edges.Add(PWBlocks::Add(*this, RootComponent, TEXT("EdgeSouth"), FVector(0, -HalfWidth, 400), FVector(HalfLength / 50, 1, 8), true));
	Edges.Add(PWBlocks::Add(*this, RootComponent, TEXT("EdgeEast"), FVector(HalfLength, 0, 400), FVector(1, HalfWidth / 50, 8), true));
	Edges.Add(PWBlocks::Add(*this, RootComponent, TEXT("EdgeWest"), FVector(-HalfLength, 0, 400), FVector(1, HalfWidth / 50, 8), true));

	// A wall in front of each home, with three gates.
	struct FWall { double Y; double LengthInMetres; };
	const FWall HomeWalls[] = { { -9750, 55 }, { -3000, 40 }, { 3000, 40 }, { 9750, 55 } };
	int32 Number = 0;
	for (const FWall& Wall : HomeWalls)
	{
		++Number;
		const FVector Size(1, Wall.LengthInMetres, 5);
		CompactWalls.Add(PWBlocks::Add(*this, RootComponent, FName(TEXT("CompactWall"), Number), FVector(-HomeLine, Wall.Y, 250), Size, true));
		BroodWalls.Add(PWBlocks::Add(*this, RootComponent, FName(TEXT("BroodWall"), Number), FVector(HomeLine, Wall.Y, 250), Size, true));
	}

	// Cover. Each piece also appears turned half way round the middle of the map, so that neither side has an advantage.
	struct FPiece { FVector2D Location; FVector Size; };
	const FPiece Pieces[] = {
		{ { 2600, 1300 }, { 2, 8, 2 } },
		{ { 3000, -1700 }, { 6, 2, 3 } },
		{ { 5200, 400 }, { 2, 10, 2.5 } },
		{ { 6900, -2300 }, { 5, 5, 6 } },
		{ { 6600, 2800 }, { 8, 2, 2 } },
		{ { 1400, 3600 }, { 7, 2, 2.5 } },
		{ { -1700, 4700 }, { 2, 6, 2 } },
		{ { 3300, 5600 }, { 6, 6, 8 } },
		{ { 5200, 7600 }, { 2, 9, 2 } },
		{ { 2700, 9200 }, { 5, 2, 2 } },
		{ { -2900, 8300 }, { 2, 7, 2.5 } },
		{ { 8300, 5300 }, { 7, 3, 4 } },
		{ { 9000, 8600 }, { 4, 4, 3 } },
		{ { 12600, 3300 }, { 2, 8, 2 } },
		{ { 13000, -3600 }, { 7, 2, 2.5 } },
		{ { 13200, 8000 }, { 5, 5, 4 } },
		{ { 12300, -8200 }, { 2, 8, 3 } },
		{ { 7600, -6900 }, { 8, 3, 3 } },
	};
	Number = 0;
	for (const FPiece& Piece : Pieces)
	{
		for (const double Turn : { 1.0, -1.0 })
		{
			const FVector Location(Piece.Location.X * Turn, Piece.Location.Y * Turn, Piece.Size.Z * 50.0);
			Cover.Add(PWBlocks::Add(*this, RootComponent, FName(TEXT("Cover"), ++Number), Location, Piece.Size, true));
		}
	}
}

void APWBattlefield::BeginPlay()
{
	Super::BeginPlay();
	PWBlocks::Paint(Ground, FLinearColor(0.16f, 0.2f, 0.11f));
	PWBlocks::Paint(FarGround, FLinearColor(0.13f, 0.16f, 0.09f));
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

FVector APWBattlefield::FindWay(const FVector& From, const FVector& To)
{
	constexpr double Gates[] = { -6000.0, 0.0, 6000.0 };
	constexpr double LinedUp = 700.0; // The gates are 20 metres wide.
	constexpr double Beyond = 600.0;
	const EPWFaction FromHome = GetHomeAt(From);
	const EPWFaction ToHome = GetHomeAt(To);
	if (FromHome == ToHome)
	{
		return To;
	}
	const double Line = (FromHome != EPWFaction::None ? From.X : To.X) < 0.0 ? -HomeLine : HomeLine;
	FVector Best = To;
	double BestDistance = TNumericLimits<double>::Max();
	for (const double Gate : Gates)
	{
		const FVector Middle(Line, Gate, From.Z);
		const double Distance = FVector::Dist2D(From, Middle) + FVector::Dist2D(Middle, To);
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			Best = Middle;
		}
	}
	// Line up in front of the gate, and then go straight through to the other side.
	const double Here = From.X < Line ? -1.0 : 1.0;
	Best.X += FMath::Abs(From.Y - Best.Y) < LinedUp ? -Here * Beyond : Here * Beyond;
	return Best;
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
			AddPad(17300.0, Flank * 6000.0, bCompact ? TSubclassOf<APWVehicle>(APWTank::StaticClass()) : TSubclassOf<APWVehicle>(APWSiegeBeast::StaticClass()));
			AddPad(17300.0, Flank * 7800.0, bCompact ? TSubclassOf<APWVehicle>(APWSupplyTruck::StaticClass()) : TSubclassOf<APWVehicle>(APWBearer::StaticClass()));
			AddPad(18300.0, Flank * 3900.0, bCompact ? TSubclassOf<APWVehicle>(APWGunship::StaticClass()) : TSubclassOf<APWVehicle>(APWWyrm::StaticClass()));
		}
	}
}

void APWBattlefield::SpawnBases()
{
	UWorld* World = GetWorld();
	constexpr double SpawnHeight = 100.0;

	struct FBase
	{
		const TCHAR* Name;
		FVector Location;
		EPWFaction Side;
		TArray<int32> Links;
	};
	const FBase Bases[] = {
		{ TEXT("West Gate"), FVector(-10500, 0, 0), EPWFaction::Compact, { 1, 2, 3 } },
		{ TEXT("North Ridge"), FVector(0, 7500, 0), EPWFaction::None, { 0, 2, 4 } },
		{ TEXT("Crossing"), FVector(0, 0, 0), EPWFaction::None, { 0, 1, 3, 4 } },
		{ TEXT("South Works"), FVector(0, -7500, 0), EPWFaction::None, { 0, 2, 4 } },
		{ TEXT("East Gate"), FVector(10500, 0, 0), EPWFaction::Brood, { 1, 2, 3 } },
	};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Bases); ++Index)
	{
		const FBase& Base = Bases[Index];
		APWCapturePoint* Point = World->SpawnActor<APWCapturePoint>(Base.Location, FRotator::ZeroRotator);
		Point->SetUp(Index, Base.Name, Base.Side, Base.Side, Base.Links);
		for (const double Side : { -1.0, 1.0 })
		{
			for (const double Offset : { -300.0, 0.0, 300.0 })
			{
				const FVector Location = Base.Location + FVector(Offset, Side * 1500.0, SpawnHeight);
				APWSpawnSpot* Spot = World->SpawnActor<APWSpawnSpot>(Location, FRotator(0.0, -90.0 * Side, 0.0));
				Spot->Point = Point;
			}
		}
		// Outside the cover around the console, until bases have a courtyard for it.
		const FVector PadLocation = Base.Location + FVector(Base.Location.X > 0.0 ? -1900.0 : 1900.0, 0.0, 0.0);
		World->SpawnActor<APWVehiclePad>(PadLocation, FRotator::ZeroRotator)->SetUpAtBase(Point, APWTank::StaticClass(), APWSiegeBeast::StaticClass());
	}

	// 32 spots in each home, for the 64 players of the prototype.
	for (const double Side : { -1.0, 1.0 })
	{
		for (int32 Number = 0; Number < 32; ++Number)
		{
			const FVector Location(Side * (17500.0 + 400.0 * (Number / 8)), -2100.0 + 600.0 * (Number % 8), SpawnHeight);
			APWSpawnSpot* Spot = World->SpawnActor<APWSpawnSpot>(Location, FRotator(0.0, Side > 0.0 ? 180.0 : 0.0, 0.0));
			Spot->HomeOf = GetHomeAt(Location);
		}
	}
	SpawnVehiclePads();
}
