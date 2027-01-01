#include "PWHitRewindSubsystem.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "PWCharacter.h"

void UPWHitRewindSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	UWorld* World = GetWorld();
	if (World->GetNetMode() == NM_Client)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	for (TActorIterator<APWCharacter> It(World); It; ++It)
	{
		It->HitHistory.Add(Now, It->GetActorLocation(), It->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	}
}

TStatId UPWHitRewindSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPWHitRewindSubsystem, STATGROUP_Tickables);
}

FPWShotResult UPWHitRewindSubsystem::TraceShot(const APWCharacter& Shooter, const FVector& Origin, const FVector& Direction, double Range, double ShotTime) const
{
	UWorld* World = GetWorld();
	FPWShotResult Result;
	Result.End = Origin + Direction * Range;

	// Soldiers ignore the Visibility channel, so this finds only walls and ground.
	FHitResult Wall;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(PWShot), false, &Shooter);
	if (World->LineTraceSingleByChannel(Wall, Origin, Result.End, ECC_Visibility, Params))
	{
		Result.End = Wall.ImpactPoint;
	}

	// Each soldier is a capsule: every point within its radius of a vertical line. The bullet hits if its path comes that close.
	const FVector WallEnd = Result.End;
	double NearestSquared = TNumericLimits<double>::Max();
	for (TActorIterator<APWCharacter> It(World); It; ++It)
	{
		APWCharacter* Target = *It;
		FPWHitHistory::FSample Then;
		if (Target == &Shooter || !Target->IsAlive() || !Target->HitHistory.At(ShotTime, Then))
		{
			continue;
		}
		const double Radius = Target->GetCapsuleComponent()->GetScaledCapsuleRadius();
		const FVector HalfLine(0.0, 0.0, FMath::Max(0.0, Then.HalfHeight - Radius));
		FVector OnBullet;
		FVector OnTarget;
		FMath::SegmentDistToSegmentSafe(Origin, WallEnd, Then.Center - HalfLine, Then.Center + HalfLine, OnBullet, OnTarget);
		const double DistanceSquared = FVector::DistSquared(Origin, OnBullet);
		const double OffCentre = FVector::Dist(OnBullet, OnTarget);
		if (Result.OffCentre < 0.0 || OffCentre < Result.OffCentre)
		{
			Result.OffCentre = OffCentre;
		}
		if (OffCentre <= Radius && DistanceSquared < NearestSquared)
		{
			NearestSquared = DistanceSquared;
			Result.Victim = Target;
			Result.End = OnBullet;
		}
	}
	return Result;
}
