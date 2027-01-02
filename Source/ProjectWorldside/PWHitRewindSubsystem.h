#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PWHitRewindSubsystem.generated.h"

class APWCharacter;
class APWVehicle;

struct FPWShotResult
{
	/** Where the bullet stopped. */
	FVector End = FVector::ZeroVector;

	/** The soldier it hit, if any. */
	APWCharacter* Victim = nullptr;

	/** The vehicle it hit, if any. Never set together with Victim. */
	APWVehicle* Vehicle = nullptr;

	/** What it hit if that was neither: a wall, the ground or a part of a base. */
	AActor* Wall = nullptr;

	/** How far the bullet passed from the middle line of the nearest soldier, or -1 if there was none. */
	double OffCentre = -1.0;
};

/**
 * Lets the server judge shots fairly for players with lag. It remembers where every soldier and vehicle was for the last
 * moments, and checks a shot against where they stood on the shooter's screen, not where they are now.
 *
 * It only compares numbers and never moves an actor, so the cost of a shot stays small in big fights.
 */
UCLASS()
class UPWHitRewindSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/**
	 * Traces a bullet against walls as they are now and soldiers as they were at ShotTime. Only the server's answer counts.
	 * Shooter is the soldier or the vehicle that fired, which the bullet passes through. Soldiers inside vehicles can't be hit.
	 * Clients use it to see where a flying spine should vanish, with their own positions and clock.
	 */
	FPWShotResult TraceShot(const AActor& Shooter, const FVector& Origin, const FVector& Direction, double Range, double ShotTime) const;

	/**
	 * How far back a shot can be checked. Players with more lag than this have to aim ahead of their target.
	 * A higher limit is kinder to them, but means more deaths after reaching cover.
	 */
	static constexpr double MaxRewindSeconds = 0.3;
};
