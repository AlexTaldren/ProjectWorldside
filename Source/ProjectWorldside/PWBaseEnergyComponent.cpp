#include "PWBaseEnergyComponent.h"
#include "GameFramework/Actor.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/UnrealNetwork.h"
#include "PWCapturePoint.h"
#include "ProjectWorldside.h"

UPWBaseEnergyComponent::UPWBaseEnergyComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UPWBaseEnergyComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UPWBaseEnergyComponent, State);
	DOREPLIFETIME(UPWBaseEnergyComponent, bInUse);
}

UPWBaseEnergyComponent* UPWBaseEnergyComponent::FindFor(const AActor* Part)
{
	for (; Part; Part = Part->GetOwner())
	{
		if (UPWBaseEnergyComponent* Energy = Part->FindComponentByClass<UPWBaseEnergyComponent>())
		{
			return Energy;
		}
	}
	return nullptr;
}

void UPWBaseEnergyComponent::Change(float NewEnergy)
{
	if (!bInUse || !GetOwner()->HasAuthority())
	{
		return;
	}
	const bool bWasPowered = State.bPowered;
	State.Set(NewEnergy);
	if (State.bPowered != bWasPowered)
	{
		const APWCapturePoint* Base = Cast<APWCapturePoint>(GetOwner());
		UE_LOG(LogWorldside, Display, TEXT("%s: %s"), State.bPowered ? TEXT("POWER BACK") : TEXT("POWER LOST"),
			Base ? *Base->GetDisplayName() : *GetOwner()->GetName());
		OnPowerChanged.Broadcast();
		GetOwner()->ForceNetUpdate();
	}
}

void UPWBaseEnergyComponent::Spend(float Amount)
{
	Change(State.Energy - Amount);
}

void UPWBaseEnergyComponent::Add(float Amount)
{
	Change(State.Energy + Amount);
}

void UPWBaseEnergyComponent::TakeHeavyShot(float VehicleDamage, EPWFaction ShooterFaction)
{
	const APWCapturePoint* Base = Cast<APWCapturePoint>(GetOwner());
	const EPWFaction Holder = Base ? Base->GetState().Holder : EPWFaction::None;
	if (VehicleDamage >= FPWEnergyState::HeavyDamage && Holder != EPWFaction::None && Holder != ShooterFaction)
	{
		UE_LOG(LogWorldside, Verbose, TEXT("BASE HIT: %s has %.0f energy"), *Base->GetDisplayName(), State.Energy);
		Spend(VehicleDamage * FPWEnergyState::CostPerDamage);
	}
}

void UPWBaseEnergyComponent::HandOver()
{
	Change(FMath::Max(State.Energy, FPWEnergyState::Reserve));
}

void UPWBaseEnergyComponent::ResetToStart()
{
	// Tests can start with less, so that they don't have to wait for it to run down.
	float Start = FPWEnergyState::Max;
	FParse::Value(FCommandLine::Get(), TEXT("PWEnergy="), Start);
	Change(Start);
}

FVector UPWBaseEnergyComponent::GetUnloadCentre() const
{
	return GetOwner()->GetActorTransform().TransformPosition(ZoneCentre);
}

bool UPWBaseEnergyComponent::IsInUnloadZone(const FVector& Location) const
{
	constexpr double Height = 1000.0;
	const FVector Local = GetOwner()->GetActorTransform().InverseTransformPosition(Location) - ZoneCentre;
	return FMath::Abs(Local.X) < ZoneHalfSize.X && FMath::Abs(Local.Y) < ZoneHalfSize.Y && FMath::Abs(Local.Z) < Height;
}

void UPWBaseEnergyComponent::OnRep_State(const FPWEnergyState& Old)
{
	if (Old.bPowered != State.bPowered)
	{
		OnPowerChanged.Broadcast();
	}
}
