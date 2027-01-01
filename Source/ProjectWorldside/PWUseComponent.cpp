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
	else if (!FindPoint()) // A console comes first.
	{
		if (APWVehicle* Vehicle = Soldier->GetRider()->FindVehicle())
		{
			LastRideTime = Now;
			Vehicle->Enter(*Soldier);
		}
	}
}

APWCapturePoint* UPWUseComponent::FindPoint() const
{
	const APWCharacter* Soldier = GetSoldier();
	if (!Soldier->IsAlive() || Soldier->IsRiding())
	{
		return nullptr;
	}
	for (TActorIterator<APWCapturePoint> It(GetWorld()); It; ++It)
	{
		if (FVector::DistSquared2D(It->GetActorLocation(), Soldier->GetActorLocation()) < FMath::Square(APWCapturePoint::UseRange)
			&& It->CanUse(Soldier->GetFaction()))
		{
			return *It;
		}
	}
	return nullptr;
}

void UPWUseComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const APWCharacter* Soldier = GetSoldier();
	if (!Soldier->HasAuthority())
	{
		return;
	}
	APWCapturePoint* Point = bServerHeld ? FindPoint() : nullptr;
	if (!Point || Point != UsedPoint.Get())
	{
		Progress = 0.0f;
	}
	UsedPoint = Point;
	if (!Point)
	{
		return;
	}
	Progress += DeltaTime / FPWCaptureState::HoldSeconds(Soldier->GetFaction());
	if (Progress >= 1.0f)
	{
		Progress = 0.0f;
		Point->Use(Soldier->GetFaction(), APWGameMode::GetPlayerLabel(Soldier->GetController()));
	}
}
