#include "PWRifleComponent.h"
#include "CollisionQueryParams.h"
#include "DrawDebugHelpers.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "PWCharacter.h"
#include "PWGameMode.h"
#include "PWHitRewindSubsystem.h"
#include "PWPlayerController.h"
#include "ProjectWorldside.h"

UPWRifleComponent::UPWRifleComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);

	LocalState.MagazineSize = 40;
	LocalState.SecondsPerShot = 60.0 / RoundsPerMinute;
	LocalState.ReloadSeconds = 2.5;
	LocalState.Ammo = LocalState.MagazineSize;

	ServerState = LocalState;
	ServerState.Slack = 0.35;
}

APWCharacter* UPWRifleComponent::GetSoldier() const
{
	return CastChecked<APWCharacter>(GetOwner());
}

double UPWRifleComponent::Now() const
{
	return GetWorld()->GetTimeSeconds();
}

bool UPWRifleComponent::IsReloading() const
{
	return LocalState.IsReloading(Now());
}

void UPWRifleComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const APWCharacter* Soldier = GetSoldier();
	if (!Soldier->IsLocallyControlled() || !Soldier->IsAlive())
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

void UPWRifleComponent::Reload()
{
	if (GetSoldier()->IsAlive() && LocalState.TryReload(Now()))
	{
		ServerReload();
	}
}

void UPWRifleComponent::Fire()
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

	FVector End = Origin + Direction * Range;
	FHitResult Wall;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(PWShotEffect), false, Soldier);
	if (GetWorld()->LineTraceSingleByChannel(Wall, Origin, End, ECC_Visibility, Params))
	{
		End = Wall.ImpactPoint;
	}
	DrawShot(End);

	Controller->SetControlRotation(Aim + FRotator(RecoilPitch, FMath::FRandRange(-RecoilYaw, RecoilYaw), 0.0));
}

void UPWRifleComponent::ServerFire_Implementation(FVector_NetQuantize10 Origin, FVector_NetQuantizeNormal Direction, double ShotTime)
{
	APWCharacter* Soldier = GetSoldier();
	const FVector Aim = Direction.GetSafeNormal();
	if (!Soldier->IsAlive() || Aim.IsZero() || Aim.ContainsNaN() || Origin.ContainsNaN() || !FMath::IsFinite(ShotTime))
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

	const double CheckTime = FMath::Clamp(ShotTime, Now() - UPWHitRewindSubsystem::MaxRewindSeconds, Now());
	const FPWShotResult Shot = GetWorld()->GetSubsystem<UPWHitRewindSubsystem>()->TraceShot(*Soldier, Start, Aim, Range, CheckTime);
	MulticastShot(Shot.End);

	// For tests: bots aim at the middle of their target, so "off centre" shows how well the rewind matches what they saw.
	UE_LOG(LogWorldside, Verbose, TEXT("SHOT: %s %s, off centre %.0f cm, lag %.0f ms, server frame %.0f ms"),
		*APWGameMode::GetPlayerLabel(Soldier->GetController()), Shot.Victim ? TEXT("hit") : TEXT("missed"),
		Shot.OffCentre, (Now() - ShotTime) * 1000.0, GetWorld()->GetDeltaSeconds() * 1000.0);

	if (Shot.Victim)
	{
		UE_LOG(LogWorldside, Log, TEXT("HIT: %s hit %s at %.0f metres, rewound %.0f ms"),
			*APWGameMode::GetPlayerLabel(Soldier->GetController()), *APWGameMode::GetPlayerLabel(Shot.Victim->GetController()),
			FVector::Dist(Start, Shot.End) / 100.0, (Now() - CheckTime) * 1000.0);
		const bool bKilled = Shot.Victim->TakeShot(Damage, Soldier->GetController());
		ClientConfirmHit(bKilled);
	}
}

void UPWRifleComponent::ServerReload_Implementation()
{
	if (GetSoldier()->IsAlive())
	{
		ServerState.TryReload(Now());
	}
}

void UPWRifleComponent::ClientSetAmmo_Implementation(int32 Ammo)
{
	LocalState.Ammo = Ammo;
}

void UPWRifleComponent::ClientConfirmHit_Implementation(bool bKilled)
{
	if (APWPlayerController* Player = GetSoldier()->GetController<APWPlayerController>())
	{
		Player->NotifyHitLanded(bKilled);
	}
}

void UPWRifleComponent::MulticastShot_Implementation(FVector_NetQuantize End)
{
	// The shooter has already drawn their own shot.
	if (GetNetMode() != NM_DedicatedServer && !GetSoldier()->IsLocallyControlled())
	{
		DrawShot(End);
	}
}

void UPWRifleComponent::DrawShot(const FVector& End) const
{
	// Placeholder effects. Unreal leaves debug drawing out of Shipping builds, so real ones are needed before release.
	DrawDebugLine(GetWorld(), GetSoldier()->GetMuzzleLocation(), End, FColor(255, 200, 90), false, 0.06f, 0, 1.5f);
	DrawDebugPoint(GetWorld(), End, 8.0f, FColor(255, 230, 160), false, 0.25f);
}
