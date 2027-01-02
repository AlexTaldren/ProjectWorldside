#include "PWVehiclePad.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "PWBaseEnergyComponent.h"
#include "PWBattlefield.h"
#include "PWBlocks.h"
#include "PWCapturePoint.h"
#include "TimerManager.h"

APWVehiclePad::APWVehiclePad()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Static);
	// The sign is at a corner, out of the way of the camera behind the vehicle. Neither part blocks anything, so that vehicles can roll over them.
	Slab = PWBlocks::Add(*this, RootComponent, TEXT("Slab"), FVector(0, 0, 3), FVector(8, 6, 0.1), false);
	Sign = PWBlocks::Add(*this, RootComponent, TEXT("Sign"), FVector(-380, 285, 150), FVector(0.3, 0.3, 3), false);
}

void APWVehiclePad::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APWVehiclePad, Faction);
}

void APWVehiclePad::SetUp(EPWFaction InFaction, TSubclassOf<APWVehicle> InVehicleClass)
{
	Faction = InFaction;
	VehicleClass = InVehicleClass;
}

void APWVehiclePad::BeginPlay()
{
	Super::BeginPlay();
	PWBlocks::Paint(Slab, FLinearColor(0.08f, 0.08f, 0.09f));
	PWBlocks::Paint(Sign, PWFaction::Color(Faction));
	if (HasAuthority())
	{
		FTimerHandle Handle;
		GetWorldTimerManager().SetTimer(Handle, this, &APWVehiclePad::Check, 1.0f, true, 0.2f);
	}
}

void APWVehiclePad::SetUpAtBase(APWCapturePoint* InBase, TSubclassOf<APWVehicle> InCompactClass, TSubclassOf<APWVehicle> InBroodClass)
{
	Base = InBase;
	CompactClass = InCompactClass;
	BroodClass = InBroodClass;
	Faction = Base->GetState().Holder;
	VehicleClass = GetClassFor(Faction);
}

void APWVehiclePad::TakeOver(const APWVehiclePad& Old)
{
	Older.Append(Old.Older);
	if (Old.Current.Vehicle.IsValid())
	{
		Older.Add(Old.Current);
	}
}

TSubclassOf<APWVehicle> APWVehiclePad::GetClassFor(EPWFaction Side) const
{
	if (Side == EPWFaction::Compact)
	{
		return CompactClass;
	}
	if (Side == EPWFaction::Brood)
	{
		return BroodClass;
	}
	return TSubclassOf<APWVehicle>();
}

void APWVehiclePad::OnRep_Faction()
{
	PWBlocks::Paint(Sign, PWFaction::Color(Faction));
}

bool APWVehiclePad::KeepTrack(FMade& Made, float Seconds)
{
	APWVehicle* Vehicle = Made.Vehicle.Get();
	if (!Vehicle || !Vehicle->IsAlive())
	{
		return false;
	}
	const bool bOnPad = Vehicle->GetFaction() == Faction && FVector::Dist2D(Vehicle->GetActorLocation(), GetActorLocation()) < Room;
	const bool bAlone = !Vehicle->HasCrew() && !bOnPad && APWBattlefield::GetHomeAt(Vehicle->GetActorLocation()) != Vehicle->GetFaction();
	Made.SecondsAlone = bAlone ? Made.SecondsAlone + Seconds : 0.0f;
	if (Made.SecondsAlone >= SecondsAbandoned)
	{
		Vehicle->Destroy();
		return false;
	}
	return true;
}

void APWVehiclePad::FollowBase()
{
	const EPWFaction Holder = Base->GetState().Holder;
	if (Holder == Faction)
	{
		return;
	}
	if (Current.Vehicle.IsValid())
	{
		Older.Add(Current);
	}
	Current = FMade();
	Faction = Holder;
	VehicleClass = GetClassFor(Faction);
	SecondsEmpty = 0.0f;
	OnRep_Faction();
	ForceNetUpdate();

	// The losers' vehicle that still waits here would be in the way.
	for (const FMade& Made : Older)
	{
		APWVehicle* Vehicle = Made.Vehicle.Get();
		if (Vehicle && !Vehicle->HasCrew() && FVector::Dist2D(Vehicle->GetActorLocation(), GetActorLocation()) < Room)
		{
			Vehicle->Destroy();
		}
	}
}

void APWVehiclePad::Check()
{
	if (Base)
	{
		FollowBase();
	}
	for (int32 Index = Older.Num() - 1; Index >= 0; --Index)
	{
		if (!KeepTrack(Older[Index], 1.0f))
		{
			Older.RemoveAtSwap(Index);
		}
	}
	const bool bHadVehicle = Current.Vehicle.IsValid() && Current.Vehicle->IsAlive();
	if (KeepTrack(Current, 1.0f))
	{
		return;
	}
	if (bHadVehicle)
	{
		SecondsEmpty = SecondsToReplace; // It was taken back, so the next one can come at once.
	}
	SecondsEmpty += 1.0f;
	if (SecondsEmpty < SecondsToReplace || !VehicleClass)
	{
		return;
	}
	if (Base && !Base->GetEnergy()->IsPowered())
	{
		return;
	}
	for (TActorIterator<APWVehicle> It(GetWorld()); It; ++It)
	{
		if (FVector::Dist2D(It->GetActorLocation(), GetActorLocation()) < Room)
		{
			return; // Something is parked here.
		}
	}
	const FVector Location = GetActorLocation() + FVector(0.0, 0.0, VehicleClass.GetDefaultObject()->GetDriveRules().Radius + 5.0);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Current.Vehicle = GetWorld()->SpawnActor<APWVehicle>(VehicleClass, Location, GetActorRotation(), Params);
	SecondsEmpty = 0.0f;
	Current.SecondsAlone = 0.0f;
	if (Base && Current.Vehicle.IsValid())
	{
		Base->GetEnergy()->Spend(FPWEnergyState::VehicleCost);
	}
}
