#include "PWUseComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "PWCapturePoint.h"
#include "PWCharacter.h"
#include "PWGameMode.h"
#include "PWRiderComponent.h"
#include "PWVehicle.h"

UPWUseComponent::UPWUseComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

void UPWUseComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UPWUseComponent, Progress, COND_OwnerOnly);
}

APWCharacter* UPWUseComponent::GetSoldier() const
{
	return CastChecked<APWCharacter>(GetOwner());
}

void UPWUseComponent::SetHeld(bool bHeld)
{
	if (bHeld != bWantsHeld)
	{
		bWantsHeld = bHeld;
		ServerSetHeld(bHeld);
	}
}

void UPWUseComponent::ServerSetHeld_Implementation(bool bHeld)
{
	const bool bPressed = bHeld && !bServerHeld;
	bServerHeld = bHeld;
	APWCharacter* Soldier = GetSoldier();
	// A second press that was already on its way must not undo the first.
	constexpr double SecondsBetweenRides = 0.5;
	const double Now = GetWorld()->GetTimeSeconds();
	if (!bPressed || !Soldier->IsAlive() || Now - LastRideTime < SecondsBetweenRides)
	{
		return;
	}
	if (Soldier->IsRiding())
	{
		LastRideTime = Now;
		Soldier->GetRider()->GetVehicle()->Leave(*Soldier);
	}
	else if (!FindTarget().Point) // A console or a door comes first.
	{
		if (APWVehicle* Vehicle = Soldier->GetRider()->FindVehicle())
		{
			LastRideTime = Now;
			Vehicle->Enter(*Soldier);
		}
	}
}

FPWUseTarget UPWUseComponent::FindTarget() const
{
	FPWUseTarget Target;
	const APWCharacter* Soldier = GetSoldier();
	if (!Soldier->IsAlive() || Soldier->IsRiding())
	{
		return Target;
	}
	const FVector Location = Soldier->GetActorLocation();
	for (TActorIterator<APWCapturePoint> It(GetWorld()); It; ++It)
	{
		if (It->IsAtConsole(Location) && (It->CanUse(Soldier->GetFaction()) || It->CanRebuild(Soldier->GetFaction())))
		{
			Target.Point = *It;
			Target.Door = INDEX_NONE;
			return Target;
		}
		const int32 Door = It->FindDoor(Location, Soldier->GetFaction());
		if (Door != INDEX_NONE)
		{
			Target.Point = *It;
			Target.Door = Door;
		}
	}
	return Target;
}

void UPWUseComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const APWCharacter* Soldier = GetSoldier();
	if (!Soldier->HasAuthority())
	{
		return;
	}
	const FPWUseTarget Target = bServerHeld ? FindTarget() : FPWUseTarget();
	if (!Target.Point || Target.Point != UsedPoint.Get() || Target.Door != UsedDoor)
	{
		Progress = 0.0f;
	}
	UsedPoint = Target.Point;
	UsedDoor = Target.Door;
	if (!Target.Point)
	{
		return;
	}
	const EPWFaction Faction = Soldier->GetFaction();
	const bool bDoor = Target.Door != INDEX_NONE;
	Progress += DeltaTime / (bDoor ? Target.Point->GetDoorSeconds(Faction) : FPWCaptureState::HoldSeconds);
	if (Progress >= 1.0f)
	{
		Progress = 0.0f;
		const FString Name = APWGameMode::GetPlayerLabel(Soldier->GetController());
		if (bDoor)
		{
			Target.Point->UseDoor(Target.Door, Faction, Name);
		}
		else
		{
			Target.Point->Use(Faction, Name);
		}
	}
}
