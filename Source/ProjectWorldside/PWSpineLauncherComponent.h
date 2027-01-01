#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "PWWeaponComponent.h"
#include "PWSpineLauncherComponent.generated.h"

/**
 * The Brood Warrior's forearm launchers: a fast stream of spines that take time to fly and drop a little.
 * There is no reload. Spines grow back after a short rest.
 *
 * A spine is a few numbers, not an actor, so hundreds in the air cost little. The server sends one message when it
 * is fired, and every PC works out the same path. Only the server's copy can hurt anyone.
 */
UCLASS()
class UPWSpineLauncherComponent : public UPWWeaponComponent
{
	GENERATED_BODY()

public:
	UPWSpineLauncherComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual double GetShotSpeed() const override { return Speed; }

protected:
	virtual void ShowOwnShot(const FVector& Origin, const FVector& Direction) override;
	virtual void LaunchShot(const FVector& Origin, const FVector& Direction, double ShotTime) override;

private:
	struct FSpine
	{
		FVector Start = FVector::ZeroVector;
		FVector Position = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		double Time = 0.0;
		double EndTime = 0.0;

		/** The server's copy can hurt. The others are only for show. */
		bool bReal = false;
	};

	/** Shows the spine to everyone else nearby. Losing one of these does no harm. */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastLaunch(FVector_NetQuantize10 Origin, FVector_NetQuantizeNormal Direction);

	void AddSpine(const FVector& Origin, const FVector& Direction, double StartTime, bool bReal);

	/** Flies a spine up to now. Returns false once it has hit something or gone too far. */
	bool Advance(FSpine& Spine);

	static constexpr double Speed = 9000.0;
	static constexpr double Gravity = 490.0;
	static constexpr double FlightSeconds = 1.5;
	static constexpr double RoundsPerMinute = 600.0;

	TArray<FSpine> Spines;
};
