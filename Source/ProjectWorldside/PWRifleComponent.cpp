#include "PWRifleComponent.h"
#include "CollisionQueryParams.h"
#include "DrawDebugHelpers.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "PWCharacter.h"
#include "PWGameMode.h"
#include "PWHitRewindSubsystem.h"
#include "PWNewsSubsystem.h"
#include "ProjectWorldside.h"

UPWRifleComponent::UPWRifleComponent()
{
	Damage = 25.0f;
	RecoilPitch = 0.6;
	RecoilYaw = 0.25;

	FPWWeaponState Rules;
	Rules.MagazineSize = 40;
	Rules.SecondsPerShot = 60.0 / RoundsPerMinute;
	Rules.ReloadSeconds = 2.5;
	SetUp(Rules);
}

void UPWRifleComponent::ShowOwnShot(const FVector& Origin, const FVector& Direction)
{
	FVector End = Origin + Direction * Range;
	FHitResult Wall;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(PWShotEffect), false, GetSoldier());
	if (GetWorld()->LineTraceSingleByChannel(Wall, Origin, End, ECC_Visibility, Params))
	{
		End = Wall.ImpactPoint;
	}
	DrawShot(End);
}

void UPWRifleComponent::LaunchShot(const FVector& Origin, const FVector& Direction, double ShotTime)
{
	const APWCharacter* Soldier = GetSoldier();
	const double CheckTime = FMath::Clamp(ShotTime, Now() - UPWHitRewindSubsystem::MaxRewindSeconds, Now());
	const FPWShotResult Shot = GetWorld()->GetSubsystem<UPWHitRewindSubsystem>()->TraceShot(*Soldier, Origin, Direction, Range, CheckTime);
	if (!GetWorld()->GetSubsystem<UPWNewsSubsystem>()->AddShot(*Soldier, Shot.End, Direction, FVector::Dist(Origin, Shot.End)))
	{
		MulticastShot(Shot.End);
	}

	// For tests: bots aim at the middle of their target, so "off centre" shows how well the rewind matches what they saw.
	UE_LOG(LogWorldside, Verbose, TEXT("SHOT: %s %s, off centre %.0f cm, lag %.0f ms, server frame %.0f ms"),
		*APWGameMode::GetPlayerLabel(Soldier->GetController()), Shot.Victim ? TEXT("hit") : TEXT("missed"),
		Shot.OffCentre, (Now() - ShotTime) * 1000.0, GetWorld()->GetDeltaSeconds() * 1000.0);

	if (Shot.Victim)
	{
		HitSoldier(*Shot.Victim, FVector::Dist(Origin, Shot.End), Now() - CheckTime);
	}
	else if (Shot.Vehicle)
	{
		HitVehicle(*Shot.Vehicle);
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
