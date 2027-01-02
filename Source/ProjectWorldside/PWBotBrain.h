#pragma once

#include "CoreMinimal.h"

class AActor;
class APWCapturePoint;
class APWCharacter;
class APWSupplyVehicle;
class APWVehicle;
struct FPWGunRules;

/**
 * Plays one soldier: walks to a base that its side can take or save, uses the console, and fights whoever it sees.
 * Some drive or fly a vehicle there instead, or crew one that passes by. That half is in PWBotDriving.cpp.
 * It only presses the same "buttons" as a person, so it works for bots on the server and for the test bots
 * that join over the network. It aims badly on purpose, so that a person has a chance.
 *
 * It walks straight at its goal and feels its way around obstacles. That is enough for a blocky map with open corners.
 */
class FPWBotBrain
{
public:
	void Tick(APWCharacter& Soldier, float DeltaSeconds);

	/** For tests: always look for a vehicle, and a free one is enough. Get out now and then, to test that too. */
	bool bLovesVehicles = false;

	/** For tests: only look for supply vehicles, and take them wherever energy is missing. */
	bool bLovesSupplies = false;

private:
	void Think(APWCharacter& Soldier);
	void ChooseGoal(const APWCharacter& Soldier);

	/** The nearest enemy in sight, on foot or in a vehicle. */
	static AActor* FindTarget(const APWCharacter& Soldier, double Distance);
	static bool IsTargetAlive(const AActor* Other);

	/** The first thing between two places that is not one of these two actors. */
	static bool IsBlocked(const APWCharacter& Soldier, const FVector& From, const FVector& To, const AActor* Ignore);

	/** A vehicle worth walking to, or null. */
	APWVehicle* ChooseVehicle(const APWCharacter& Soldier) const;
	void TickInVehicle(APWCharacter& Soldier, APWVehicle& Vehicle, float DeltaSeconds);
	void DriveOnGround(APWCharacter& Soldier, APWVehicle& Vehicle, const FVector& Destination, double CloseEnough, float DeltaSeconds);

	/** Brings energy to a base that runs low, and goes home for more. */
	void DriveSupplies(APWCharacter& Soldier, APWSupplyVehicle& Vehicle, float DeltaSeconds);

	/** The base of this side with the least energy, if that is below this share of a full one. */
	static APWCapturePoint* FindHungryBase(const APWCharacter& Soldier, float BelowShare);
	void Fly(APWCharacter& Soldier, APWVehicle& Vehicle, const FVector& Destination, const AActor* Enemy, float DeltaSeconds);
	/** Where a heavy gun can hit the enemy base that this bot is heading for. Returns false if it can't, or if the power is out already. */
	bool FindBasePart(const APWCharacter& Soldier, const APWVehicle& Vehicle, const FVector& Pivot, const FPWGunRules& Rules, FVector& OutPlace) const;
	void FireGun(APWCharacter& Soldier, APWVehicle& Vehicle, const AActor* Enemy, float DeltaSeconds);

	void Aim(APWCharacter& Soldier, const FVector& At, float DeltaSeconds) const;
	void Shoot(APWCharacter& Soldier, const AActor& Enemy, float DeltaSeconds);
	void Walk(APWCharacter& Soldier, const FVector& FinalDestination, float DeltaSeconds);

	TWeakObjectPtr<APWCharacter> LastSoldier;
	TWeakObjectPtr<AActor> Target;

	/** The vehicle that this bot is walking to. */
	TWeakObjectPtr<APWVehicle> Ride;
	TWeakObjectPtr<APWCapturePoint> Goal;

	/** Where a supply vehicle is going, and whether the button is down. */
	TWeakObjectPtr<APWCapturePoint> HungryBase;
	bool bPressing = false;
	FVector GuardOffset = FVector::ZeroVector;
	FRotator AimError = FRotator::ZeroRotator;
	FVector StuckCheckLocation = FVector::ZeroVector;
	float SecondsToThink = 0.0f;
	float SecondsToNewGoal = 0.0f;
	float SecondsToNewAim = 0.0f;
	float SecondsToStuckCheck = 1.0f;
	float SecondsToBurstChange = 0.0f;
	float SecondsToNewSide = 0.0f;
	double Side = 1.0;
	bool bBurst = false;

	/** Some soldiers look for a vehicle in this life, and others stay on foot to take bases. */
	bool bWantsVehicle = false;
	float SecondsReversing = 0.0f;

	/** For tests: how long this ride has lasted, and how long to walk after it. */
	float SecondsRiding = 0.0f;
	float SecondsOnFoot = 0.0f;
	float SecondsAlone = 0.0f;
	double OrbitAngle = 0.0;
};
