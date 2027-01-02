#include "PWSupplyVehicle.h"
#include "CollisionQueryParams.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "PWBaseEnergyComponent.h"
#include "PWBattlefield.h"
#include "PWCapturePoint.h"
#include "PWCharacter.h"
#include "PWVehicleMath.h"
#include "ProjectWorldside.h"

void APWSupplyVehicle::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APWSupplyVehicle, Cargo);
	DOREPLIFETIME(APWSupplyVehicle, bDeployed);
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

bool APWSupplyVehicle::CanLoad() const
{
	return Cargo < MaxCargo && IsAlive() && APWBattlefield::GetHomeAt(GetActorLocation()) == GetFaction();
}

void APWSupplyVehicle::SetDeployed(bool bDeploy)
{
	constexpr double SlowEnough = 200.0;
	if (!HasAuthority() || bDeploy == bDeployed)
	{
		return;
	}
	if (!bDeploy)
	{
		PackUp();
	}
	else if ((CanUnload() || CanLoad()) && GetVelocity().SizeSquared2D() < SlowEnough * SlowEnough)
	{
		bDeployed = true;
		Unloaded = 0.0f;
		const APWCapturePoint* Base = FindBase();
		UnloadedInto = Base ? Base->GetDisplayName() : FString();
		ForceNetUpdate();
	}
}

void APWSupplyVehicle::PackUp()
{
	bDeployed = false;
	if (Unloaded > 0.0f)
	{
		UE_LOG(LogWorldside, Display, TEXT("BASE SUPPLIED: a %s of %s brought %.0f energy to %s"),
			*GetDisplayName(), PWFaction::Name(GetFaction()), Unloaded, *UnloadedInto);
	}
	else
	{
		UE_LOG(LogWorldside, Display, TEXT("SUPPLIES LOADED: a %s of %s packed up with %.0f energy"), *GetDisplayName(), PWFaction::Name(GetFaction()), Cargo);
	}
	ForceNetUpdate();
}

void APWSupplyVehicle::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (HasAuthority())
	{
		if (bDeployed && !CanUnload() && !CanLoad())
		{
			PackUp();
		}
		if (bDeployed && CanLoad())
		{
			Cargo = FMath::Min(MaxCargo, Cargo + LoadPerSecond * DeltaSeconds);
		}
		else if (bDeployed)
		{
			UPWBaseEnergyComponent& Energy = *FindBase()->GetEnergy();
			const float Amount = FMath::Min3(UnloadPerSecond * DeltaSeconds, Cargo, Energy.GetMissing());
			Energy.Add(Amount);
			Cargo -= Amount;
			Unloaded += Amount;
		}
	}
	if (DeployedPart && DeployedPart->GetVisibleFlag() != bDeployed)
	{
		DeployedPart->SetVisibility(bDeployed);
	}
}

void APWSupplyVehicle::BlowUp(AController* Shooter)
{
	const float Share = Cargo / MaxCargo;
	Cargo = 0.0f;
	bDeployed = false;
	if (Share <= 0.0f)
	{
		return;
	}
	const FVector Middle = GetHullCenter();
	const auto GetDamage = [&](double Distance)
	{
		return BlastDamage * Share * static_cast<float>(PWVehicleMath::SplashShare(Distance, BlastRadius));
	};
	for (TActorIterator<APWCharacter> It(GetWorld()); It; ++It)
	{
		const float Damage = GetDamage(FVector::Dist(Middle, It->GetActorLocation()));
		FHitResult Wall;
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(PWSupplyBlast), false, this);
		if (Damage > 0.0f && It->IsAlive() && !It->IsRiding() && !GetWorld()->LineTraceSingleByChannel(Wall, Middle, It->GetActorLocation(), ECC_Visibility, Params))
		{
			It->TakeShot(Damage, Shooter);
		}
	}
	for (TActorIterator<APWVehicle> It(GetWorld()); It; ++It)
	{
		const float Damage = GetDamage(It->DistanceToHull(Middle));
		if (*It != this && Damage > 0.0f && It->IsAlive())
		{
			It->TakeShot(Damage, Shooter);
		}
	}
}
