#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PWHitRewindSubsystem.generated.h"

class APWCharacter;

struct FPWShotResult
{
	/** Where the bullet stopped. */
	FVector End = FVector::ZeroVector;

	/** The soldier it hit, if any. */
	APWCharacter* Victim = nullptr;

	/** How far the bullet passed from the middle line of the nearest soldier, or -1 if there was none. */
	double OffCentre = -1.0;
};

/**
 * Lets the server judge shots fairly for players with lag. It remembers where every soldier was for the last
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
	 * Clients use it to see where a flying spine should vanish, with their own positions and clock.
	 */
	FPWShotResult TraceShot(const APWCharacter& Shooter, const FVector& Origin, const FVector& Direction, double Range, double ShotTime) const;

	/**
	 * How far back a shot can be checked. Players with more lag than this have to aim ahead of their target.
	 * A higher limit is kinder to them, but means more deaths after reaching cover.
	 */
	static constexpr double MaxRewindSeconds = 0.3;
};
