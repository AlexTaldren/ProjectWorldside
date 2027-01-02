#include "PWSupplyVehicle.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "PWBaseEnergyComponent.h"
#include "PWBattlefield.h"
#include "PWCapturePoint.h"
#include "ProjectWorldside.h"

void APWSupplyVehicle::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APWSupplyVehicle, Cargo);
	DOREPLIFETIME(APWSupplyVehicle, bUnloading);
}

APWCapturePoint* APWSupplyVehicle::FindBase() const
{
	for (TActorIterator<APWCapturePoint> It(GetWorld()); It; ++It)
	{
		if (It->GetState().Holder == GetFaction() && It->GetEnergy()->IsInUse() && It->GetEnergy()->IsInUnloadZone(GetActorLocation()))
		{
			return *It;
		}
	}
	return nullptr;
}

bool APWSupplyVehicle::CanUnload() const
{
	const APWCapturePoint* Base = Cargo > 0.0f && IsAlive() ? FindBase() : nullptr;
	return Base && Base->GetEnergy()->GetMissing() > 0.0f;
}

void APWSupplyVehicle::SetUnloading(bool bUnload)
{
	constexpr double SlowEnough = 200.0;
	if (!HasAuthority() || bUnload == bUnloading)
	{
		return;
	}
	if (!bUnload)
	{
		StopUnloading();
	}
	else if (CanUnload() && GetVelocity().SizeSquared2D() < SlowEnough * SlowEnough)
	{
		bUnloading = true;
		Unloaded = 0.0f;
		UnloadedInto = FindBase()->GetDisplayName();
		ForceNetUpdate();
	}
}

void APWSupplyVehicle::StopUnloading()
{
	bUnloading = false;
	UE_LOG(LogWorldside, Display, TEXT("BASE SUPPLIED: a %s of %s brought %.0f energy to %s"),
		*GetDisplayName(), PWFaction::Name(GetFaction()), Unloaded, *UnloadedInto);
	ForceNetUpdate();
}

void APWSupplyVehicle::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (HasAuthority())
	{
		if (bUnloading && !CanUnload())
		{
			StopUnloading();
		}
		if (bUnloading)
		{
			UPWBaseEnergyComponent& Energy = *FindBase()->GetEnergy();
			const float Amount = FMath::Min3(UnloadPerSecond * DeltaSeconds, Cargo, Energy.GetMissing());
			Energy.Add(Amount);
			Cargo -= Amount;
			Unloaded += Amount;
		}
		else if (IsAlive() && APWBattlefield::GetHomeAt(GetActorLocation()) == GetFaction())
		{
			Cargo = FMath::Min(MaxCargo, Cargo + LoadPerSecond * DeltaSeconds);
		}
	}
	if (UnloadingPart && UnloadingPart->GetVisibleFlag() != bUnloading)
	{
		UnloadingPart->SetVisibility(bUnloading);
	}
}
