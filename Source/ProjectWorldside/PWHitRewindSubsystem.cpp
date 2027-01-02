#include "PWHitRewindSubsystem.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "PWCharacter.h"
#include "PWCost.h"
#include "PWVehicle.h"
#include "PWVehicleMath.h"

void UPWHitRewindSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const FPWScopedCost Cost(EPWCost::History);

	UWorld* World = GetWorld();
	const double Now = World->GetTimeSeconds();
	for (TActorIterator<APWCharacter> It(World); It; ++It)
	{
		It->HitHistory.Add(Now, It->GetActorLocation(), It->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	}
	for (TActorIterator<APWVehicle> It(World); It; ++It)
	{
		It->HitHistory.Add(Now, It->GetHullCenter(), 0.0, It->GetActorRotation().Yaw);
	}
}

TStatId UPWHitRewindSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPWHitRewindSubsystem, STATGROUP_Tickables);
}

FPWShotResult UPWHitRewindSubsystem::TraceShot(const AActor& Shooter, const FVector& Origin, const FVector& Direction, double Range, double ShotTime) const
{
	const FPWScopedCost Cost(EPWCost::Shots);
	UWorld* World = GetWorld();
	FPWShotResult Result;
	Result.End = Origin + Direction * Range;

	// Soldiers ignore the Visibility channel, so this finds only walls and ground.
	FHitResult Wall;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PWShot), false, &Shooter);
	for (TActorIterator<APWVehicle> It(World); It; ++It)
	{
		Params.AddIgnoredActor(*It); // They are checked below, where the shooter saw them.
	}
	if (World->LineTraceSingleByChannel(Wall, Origin, Result.End, ECC_Visibility, Params))
	{
		Result.End = Wall.ImpactPoint;
		Result.Wall = Wall.GetActor();
	}

	// Each soldier is a capsule: every point within its radius of a vertical line. The bullet hits if its path comes that close.
	const FVector WallEnd = Result.End;
	double NearestSquared = TNumericLimits<double>::Max();
	for (TActorIterator<APWCharacter> It(World); It; ++It)
	{
		APWCharacter* Target = *It;
		FPWHitHistory::FSample Then;
		if (Target == &Shooter || !Target->IsAlive() || Target->IsRiding() || Target->IsUnseen() || !Target->HitHistory.At(ShotTime, Then))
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
			Result.Wall = nullptr;
			Result.End = OnBullet;
		}
	}

	// A wreck still stops bullets.
	for (TActorIterator<APWVehicle> It(World); It; ++It)
	{
		APWVehicle* Target = *It;
		FPWHitHistory::FSample Then;
		double Along = 0.0;
		if (Target == &Shooter || !Target->HitHistory.At(ShotTime, Then)
			|| !PWVehicleMath::LineMeetsBox(Origin, WallEnd, Then.Center, Then.Yaw, Target->GetHullHalfSize(), Along))
		{
			continue;
		}
		const FVector Entry = Origin + (WallEnd - Origin) * Along;
		const double DistanceSquared = FVector::DistSquared(Origin, Entry);
		if (DistanceSquared < NearestSquared)
		{
			NearestSquared = DistanceSquared;
			Result.Victim = nullptr;
			Result.Vehicle = Target;
			Result.Wall = nullptr;
			Result.End = Entry;
		}
	}
	return Result;
}
