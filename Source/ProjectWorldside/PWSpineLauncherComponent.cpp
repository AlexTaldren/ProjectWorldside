#include "PWSpineLauncherComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "PWCharacter.h"
#include "PWHitRewindSubsystem.h"

UPWSpineLauncherComponent::UPWSpineLauncherComponent()
{
	Damage = 18.0f;
	RecoilPitch = 0.25;
	RecoilYaw = 0.3;

	FPWWeaponState Rules;
	Rules.MagazineSize = 30;
	Rules.SecondsPerShot = 60.0 / RoundsPerMinute;
	Rules.SecondsPerRegrow = 0.12;
	Rules.RegrowDelay = 1.0;
	SetUp(Rules);
}

void UPWSpineLauncherComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	for (int32 Index = Spines.Num() - 1; Index >= 0; --Index)
	{
		if (!Advance(Spines[Index]))
		{
			Spines.RemoveAtSwap(Index);
		}
	}
	// New spines are fired here, after the older ones have moved.
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
}

void UPWSpineLauncherComponent::ShowOwnShot(const FVector& Origin, const FVector& Direction)
{
	AddSpine(Origin, Direction, Now(), false);
}

void UPWSpineLauncherComponent::LaunchShot(const FVector& Origin, const FVector& Direction, double ShotTime)
{
	// The spine left when the shooter saw it leave, so it first catches up with the present. On the way it is checked
	// against where everyone was at each moment, which is what the shooter's screen showed.
	AddSpine(Origin, Direction, FMath::Clamp(ShotTime, Now() - UPWHitRewindSubsystem::MaxRewindSeconds, Now()), true);
	MulticastLaunch(Origin, Direction);
}

void UPWSpineLauncherComponent::MulticastLaunch_Implementation(FVector_NetQuantize10 Origin, FVector_NetQuantizeNormal Direction)
{
	// The shooter has already drawn their own spine.
	if (GetNetMode() != NM_DedicatedServer && !GetSoldier()->IsLocallyControlled())
	{
		AddSpine(Origin, Direction.GetSafeNormal(), Now(), false);
	}
}

void UPWSpineLauncherComponent::AddSpine(const FVector& Origin, const FVector& Direction, double StartTime, bool bReal)
{
	FSpine Spine;
	Spine.Start = Origin;
	Spine.Position = Origin;
	Spine.Velocity = Direction * Speed;
	Spine.Time = StartTime;
	Spine.EndTime = StartTime + FlightSeconds;
	Spine.bReal = bReal;
	if (Advance(Spine))
	{
		Spines.Add(Spine);
	}
}

bool UPWSpineLauncherComponent::Advance(FSpine& Spine)
{
	constexpr double LongestStep = 1.0 / 30.0;
	const UPWHitRewindSubsystem* Hits = GetWorld()->GetSubsystem<UPWHitRewindSubsystem>();
	const double Target = FMath::Min(Now(), Spine.EndTime);
	while (Spine.Time < Target)
	{
		const double Step = FMath::Min(LongestStep, Target - Spine.Time);
		const FVector Move = Spine.Velocity * Step - FVector(0.0, 0.0, 0.5 * Gravity * Step * Step);
		const double Distance = Move.Size();
		const FVector Direction = Move / Distance;
		Spine.Time += Step;
		Spine.Velocity.Z -= Gravity * Step;

		const FPWShotResult Shot = Hits->TraceShot(*GetSoldier(), Spine.Position, Direction, Distance, Spine.Time);
		const bool bStopped = Shot.Victim || Shot.Vehicle || FVector::DistSquared(Shot.End, Spine.Position + Move) > 1.0;
		if (!Spine.bReal)
		{
			DrawDebugLine(GetWorld(), Spine.Position, Shot.End, FColor(255, 120, 20), false, 0.05f, 0, 3.0f);
			if (bStopped)
			{
				DrawDebugPoint(GetWorld(), Shot.End, 9.0f, FColor(255, 150, 40), false, 0.3f);
			}
		}
		else if (Shot.Victim)
		{
			HitSoldier(*Shot.Victim, FVector::Dist(Spine.Start, Shot.End), Now() - Spine.Time);
		}
		else if (Shot.Vehicle)
		{
			HitVehicle(*Shot.Vehicle);
		}
		if (bStopped)
		{
			return false;
		}
		Spine.Position += Move;
	}
	return Spine.Time < Spine.EndTime;
}
