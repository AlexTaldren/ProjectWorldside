#include "PWBattlefield.h"
#include "Components/InstancedStaticMeshComponent.h"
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
#include "PWMap.h"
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

	constexpr double GroundHalfThickness = 50.0;
}

const TArray<FPWPlannedBase>& APWBattlefield::GetPlan()
{
	return FPWMap::GetPlan();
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

const FPWRouteMap& APWBattlefield::GetRoutes()
{
	const auto Make = []
	{
		FPWRouteMap New;
		New.Build(GetSites(), FPWMap::GetObstacles(), FPWMap::GetStops());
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

	// In tiles of about 400 metres, which are easier on the physics than one huge block, and can differ in colour.
	constexpr int32 TilesLong = 12;
	constexpr int32 TilesWide = 8;
	TArray<FPWBox> Pieces;
	int32 Number = 0;
	for (int32 TileX = 0; TileX < TilesLong; ++TileX)
	{
		for (int32 TileY = 0; TileY < TilesWide; ++TileY)
		{
			constexpr double Long = 2.0 * HalfLength / TilesLong;
			constexpr double Wide = 2.0 * HalfWidth / TilesWide;
			Pieces.Reset();
			Pieces.AddDefaulted();
			Pieces[0].Min = FVector(-HalfLength + TileX * Long, -HalfWidth + TileY * Wide, 0.0);
			Pieces[0].Max = Pieces[0].Min + FVector(Long, Wide, 0.0);
			for (const FPWSite& Site : GetSites())
			{
				if (Site.Layout->bBasement)
				{
					const FVector A = Site.ToWorld(Site.Layout->Basement.Min);
					const FVector B = Site.ToWorld(Site.Layout->Basement.Max);
					CutOut(Pieces, FVector(FMath::Min(A.X, B.X), FMath::Min(A.Y, B.Y), 0.0), FVector(FMath::Max(A.X, B.X), FMath::Max(A.Y, B.Y), 0.0));
				}
			}
			for (const FPWBox& Piece : Pieces)
			{
				const FVector Size = Piece.GetSize() / 100.0;
				Ground.Add(PWBlocks::Add(*this, RootComponent, FName(TEXT("Ground"), ++Number), Piece.GetCentre() - FVector(0, 0, GroundHalfThickness), FVector(Size.X, Size.Y, GroundHalfThickness / 50), true));
				// Fields in slightly different shades, which also shows how fast you move.
				GroundShades.Add(0.85f + 0.3f * static_cast<float>((TileX * 7 + TileY * 5 + TileX * TileY * 3) % 8) / 7.0f);
			}
		}
	}

	// The land beyond the edges. It leaves out the map itself, or it would be seen in the basements.
	constexpr double Far = 1200000.0;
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
	for (const FPWBox& Wall : FPWMap::GetHomeWalls())
	{
		const bool bCompact = Wall.Min.X < 0.0;
		(bCompact ? CompactWalls : BroodWalls).Add(PWBlocks::Add(*this, RootComponent, FName(bCompact ? TEXT("CompactWall") : TEXT("BroodWall"), ++Number), Wall.GetCentre(), Wall.GetSize() / 100.0, true));
	}

	// Painted on the ground. Each one is a little higher than the last, so that they don't flicker where they cross.
	Number = 0;
	for (const FPWRoad& Road : FPWMap::GetRoads())
	{
		const FVector Along = Road.To - Road.From;
		const double Top = 2.0 + 0.2 * ++Number;
		UStaticMeshComponent* Strip = PWBlocks::Add(*this, RootComponent, FName(TEXT("Road"), Number), (Road.From + Road.To) * 0.5 + FVector(0, 0, Top - 5.0),
			FVector(Along.Size2D() / 100.0, Road.Width / 100.0, 0.1), false);
		Strip->SetRelativeRotation(Along.Rotation());
		Roads.Add(Strip);
	}

	Hills = PWBlocks::AddGroup(*this, RootComponent, TEXT("Hills"), true);
	Rocks = PWBlocks::AddGroup(*this, RootComponent, TEXT("Rocks"), true);
	Trunks = PWBlocks::AddGroup(*this, RootComponent, TEXT("Trunks"), true);
	Crowns = PWBlocks::AddGroup(*this, RootComponent, TEXT("Crowns"), true);

	// Out here nothing is lit by the lamps inside the buildings, which shine through the walls.
	for (const TArray<TObjectPtr<UStaticMeshComponent>>* Blocks : { &Ground, &FarGround, &Edges, &CompactWalls, &BroodWalls, &Roads })
	{
		for (UStaticMeshComponent* Block : *Blocks)
		{
			Block->LightingChannels.bChannel1 = false;
		}
	}
	for (UInstancedStaticMeshComponent* Group : { Hills.Get(), Rocks.Get(), Trunks.Get(), Crowns.Get() })
	{
		Group->LightingChannels.bChannel1 = false;
	}
}

void APWBattlefield::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	TArray<FPWBox> Tiers;
	for (const FPWHill& Hill : FPWMap::GetHills())
	{
		Tiers.Append(Hill.Tiers);
	}
	PWBlocks::Fill(Hills, Tiers);
	PWBlocks::Fill(Rocks, FPWMap::GetScatter().Rocks);
	PWBlocks::Fill(Trunks, FPWMap::GetScatter().Trunks);
	PWBlocks::Fill(Crowns, FPWMap::GetScatter().Crowns);
}

void APWBattlefield::BeginPlay()
{
	Super::BeginPlay();
	for (int32 Index = 0; Index < Ground.Num(); ++Index)
	{
		PWBlocks::Paint(Ground[Index], FLinearColor(0.16f, 0.2f, 0.11f) * GroundShades[Index]);
	}
	for (UStaticMeshComponent* Piece : FarGround)
	{
		PWBlocks::Paint(Piece, FLinearColor(0.13f, 0.16f, 0.09f));
	}
	for (UStaticMeshComponent* Edge : Edges)
	{
		PWBlocks::Paint(Edge, FLinearColor(0.12f, 0.12f, 0.13f));
	}
	for (UStaticMeshComponent* Road : Roads)
	{
		PWBlocks::Paint(Road, FLinearColor(0.24f, 0.2f, 0.14f));
	}
	PWBlocks::Paint(Hills, FLinearColor(0.27f, 0.23f, 0.17f));
	PWBlocks::Paint(Rocks, FLinearColor(0.35f, 0.33f, 0.3f));
	PWBlocks::Paint(Trunks, FLinearColor(0.16f, 0.1f, 0.06f));
	PWBlocks::Paint(Crowns, FLinearColor(0.08f, 0.17f, 0.06f));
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
	return FPWMap::GetHomeAt(Location);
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
		AddPad(HomeLine + 3200.0, 6000.0, bCompact ? TSubclassOf<APWVehicle>(APWTroopCarrier::StaticClass()) : TSubclassOf<APWVehicle>(APWBroodback::StaticClass()));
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
	Point->SetUp(Index, Base.Name, Base.Holder, Base.HomeOf, Base.Links);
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
	// The pad in the courtyard goes with the building. Those outside the walls stay.
	APWVehiclePad* OldPad = nullptr;
	TArray<APWVehiclePad*> OutsidePads;
	for (TActorIterator<APWVehiclePad> It(World); It; ++It)
	{
		if (It->GetBase() == &Old)
		{
			if (IsInside(It->GetActorLocation()))
			{
				OldPad = *It;
			}
			else
			{
				OutsidePads.Add(*It);
			}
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
	for (APWVehiclePad* Pad : OutsidePads)
	{
		Pad->MoveToBase(New);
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
		APWCapturePoint* Point = PlaceBase(World, Index, GetPlan()[Index].bHive);
		if (!GetPlan()[Index].bMain)
		{
			continue;
		}
		// The next base is a long way off, so there is a ride to it outside the walls.
		const auto AddPad = [World, Point](const FVector& Place, TSubclassOf<APWVehicle> CompactClass, TSubclassOf<APWVehicle> BroodClass)
		{
			const FRotator FacingMiddle(0.0, Place.X > 0.0 ? 180.0 : 0.0, 0.0);
			World->SpawnActor<APWVehiclePad>(Place, FacingMiddle)->SetUpAtBase(Point, CompactClass, BroodClass);
		};
		AddPad(FPWMap::GetTransportPad(Index), APWTroopCarrier::StaticClass(), APWBroodback::StaticClass());
		AddPad(FPWMap::GetFlyerPad(Index), APWGunship::StaticClass(), APWWyrm::StaticClass());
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
