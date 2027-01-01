#include "PWUseComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "PWCapturePoint.h"
#include "PWCharacter.h"
#include "PWGameMode.h"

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
	bServerHeld = bHeld;
}

APWCapturePoint* UPWUseComponent::FindPoint() const
{
	const APWCharacter* Soldier = GetSoldier();
	if (!Soldier->IsAlive())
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
