#include "PWWeaponComponent.h"
#include "CollisionQueryParams.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "PWCharacter.h"
#include "PWGameMode.h"
#include "PWPlayerController.h"
#include "PWVehicle.h"
#include "ProjectWorldside.h"

UPWWeaponComponent::UPWWeaponComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

void UPWWeaponComponent::SetUp(const FPWWeaponState& Rules)
{
	LocalState = Rules;
	LocalState.Ammo = LocalState.MagazineSize;
	ServerState = LocalState;
	ServerState.Slack = 0.35;
}

APWCharacter* UPWWeaponComponent::GetSoldier() const
{
	return CastChecked<APWCharacter>(GetOwner());
}

double UPWWeaponComponent::Now() const
{
	return GetWorld()->GetTimeSeconds();
}

FVector UPWWeaponComponent::GetAimPoint(const AActor& Target) const
{
	return Target.GetActorLocation();
}

bool UPWWeaponComponent::IsReloading() const
{
	return LocalState.IsReloading(Now());
}

void UPWWeaponComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const APWCharacter* Soldier = GetSoldier();
	if (!Soldier->IsLocallyControlled() || !Soldier->IsAlive() || Soldier->IsRiding())
	{
		return;
	}
	LocalState.Update(Now());
	if (bTriggerHeld)
	{
		if (LocalState.Ammo <= 0)
		{
			Reload();
		}
		else if (LocalState.TryFire(Now()))
		{
			Fire();
		}
	}
}

void UPWWeaponComponent::Reload()
{
	if (GetSoldier()->IsAlive() && LocalState.TryReload(Now()))
	{
		ServerReload();
	}
}

void UPWWeaponComponent::Fire()
{
	APWCharacter* Soldier = GetSoldier();
	AController* Controller = Soldier->GetController();
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	if (!Controller || !GameState)
	{
		return;
	}

	const FVector Origin = Soldier->GetPawnViewLocation();
	const FRotator Aim = Controller->GetControlRotation();
	const FVector Direction = Aim.Vector();

	// On a client this clock runs behind the server by the time a message takes to arrive, and so does
	// everything on the screen. The player aimed at the picture from the frame before this one.
	ServerFire(Origin, Direction, GameState->GetServerWorldTimeSeconds() - GetWorld()->GetDeltaSeconds());

	if (GetNetMode() != NM_DedicatedServer) // A bot on the server has no screen.
	{
		ShowOwnShot(Origin, Direction);
	}

	Controller->SetControlRotation(Aim + FRotator(RecoilPitch, FMath::FRandRange(-RecoilYaw, RecoilYaw), 0.0));
}

void UPWWeaponComponent::ServerFire_Implementation(FVector_NetQuantize10 Origin, FVector_NetQuantizeNormal Direction, double ShotTime)
{
	APWCharacter* Soldier = GetSoldier();
	const FVector Aim = Direction.GetSafeNormal();
	if (!Soldier->IsAlive() || Soldier->IsRiding() || Aim.IsZero() || Aim.ContainsNaN() || Origin.ContainsNaN() || !FMath::IsFinite(ShotTime))
	{
		return;
	}
	if (!ServerState.TryFire(Now()))
	{
		ClientSetAmmo(ServerState.Ammo);
		return;
	}

	// Use the player's own firing position only if it is close to the server's and not on the far side of a wall.
	const FVector ServerEye = Soldier->GetPawnViewLocation();
	FVector Start = Origin;
	FHitResult Blocker;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(PWShotOrigin), false, Soldier);
	if (FVector::DistSquared(Start, ServerEye) > MaxOriginError * MaxOriginError
		|| GetWorld()->LineTraceSingleByChannel(Blocker, ServerEye, Start, ECC_Visibility, Params))
	{
		Start = ServerEye;
	}

	LaunchShot(Start, Aim, ShotTime);
}

void UPWWeaponComponent::HitSoldier(APWCharacter& Victim, double Distance, double RewindSeconds)
{
	AController* Shooter = GetSoldier()->GetController();
	UE_LOG(LogWorldside, Log, TEXT("HIT: %s hit %s at %.0f metres, rewound %.0f ms"),
		*APWGameMode::GetPlayerLabel(Shooter), *APWGameMode::GetPlayerLabel(Victim.GetController()), Distance / 100.0, RewindSeconds * 1000.0);
	ClientConfirmHit(Victim.TakeShot(Damage, Shooter));
}

void UPWWeaponComponent::HitVehicle(APWVehicle& Vehicle)
{
	if (Vehicle.IsAlive())
	{
		ClientConfirmHit(Vehicle.TakeShot(Damage * Vehicle.GetSmallArmsShare(), GetSoldier()->GetController()));
	}
}

void UPWWeaponComponent::ServerReload_Implementation()
{
	if (GetSoldier()->IsAlive())
	{
		ServerState.TryReload(Now());
	}
}

void UPWWeaponComponent::ClientSetAmmo_Implementation(int32 Ammo)
{
	LocalState.Ammo = Ammo;
}

void UPWWeaponComponent::ClientConfirmHit_Implementation(bool bKilled)
{
	if (APWPlayerController* Player = GetSoldier()->GetController<APWPlayerController>())
	{
		Player->NotifyHitLanded(bKilled);
	}
}
