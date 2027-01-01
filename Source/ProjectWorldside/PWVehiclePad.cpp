#include "PWVehiclePad.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "PWBattlefield.h"
#include "PWBlocks.h"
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

void APWVehiclePad::Check()
{
	APWVehicle* Current = Vehicle.Get();
	if (Current && Current->IsAlive())
	{
		const bool bAlone = !Current->HasCrew() && APWBattlefield::GetHomeAt(Current->GetActorLocation()) != Current->GetFaction();
		SecondsAlone = bAlone ? SecondsAlone + 1.0f : 0.0f;
		if (SecondsAlone >= SecondsAbandoned)
		{
			Current->Destroy();
			SecondsEmpty = SecondsToReplace;
		}
		return;
	}
	SecondsEmpty += 1.0f;
	if (SecondsEmpty < SecondsToReplace || !VehicleClass)
	{
		return;
	}
	constexpr double Room = 700.0;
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
	Vehicle = GetWorld()->SpawnActor<APWVehicle>(VehicleClass, Location, GetActorRotation(), Params);
	SecondsEmpty = 0.0f;
	SecondsAlone = 0.0f;
}
