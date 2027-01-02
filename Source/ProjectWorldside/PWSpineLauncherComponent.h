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
	virtual FVector GetAimPoint(const AActor& Target) const override;
	virtual void ShowOthersShot(const FVector& Place, const FVector& Direction) override;

protected:
	virtual void ShowOwnShot(const FVector& Origin, const FVector& Direction) override;
	virtual void LaunchShot(const FVector& Origin, const FVector& Direction, double ShotTime) override;

private:
	struct FSpine
	{
		FVector Start = FVector::ZeroVector;
		FVector Position = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;

		/** From the eye, where the real path starts, to the launcher, where the spine should seem to come from. */
		FVector LookOffset = FVector::ZeroVector;
		double StartTime = 0.0;
		double Time = 0.0;
		double EndTime = 0.0;

		/** How far behind the server the shooter's screen was, and the closest the spine has come to the middle of a soldier. For logs. */
		double LagSeconds = 0.0;
		double OffCentre = -1.0;

		/** The server's copy can hurt. The others are only for show. */
		bool bReal = false;
	};

	/** Shows the spine to everyone else nearby, when UPWNewsSubsystem doesn't. Losing one of these does no harm. */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastLaunch(FVector_NetQuantize10 Origin, FVector_NetQuantizeNormal Direction);

	void AddSpine(const FVector& Origin, const FVector& Direction, double StartTime, bool bReal);

	/** Flies a spine up to now. Returns false once it has hit something or gone too far. */
	bool Advance(FSpine& Spine);

	/** Where to draw a spine. It starts at the launcher and soon joins the real path. */
	static FVector GetLookPosition(const FSpine& Spine, const FVector& Position, double Time);

	/** For tests: writes the same line to the log as a rifle shot, once the spine is done. */
	void LogShot(const FSpine& Spine, bool bHit) const;

	static constexpr double Speed = 9000.0;
	static constexpr double Gravity = 490.0;
	static constexpr double FlightSeconds = 1.5;
	static constexpr double RoundsPerMinute = 600.0;

	TArray<FSpine> Spines;
};
