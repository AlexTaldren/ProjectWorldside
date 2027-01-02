#pragma once

#include "CoreMinimal.h"
#include "PWFaction.h"
#include "PWRoutes.h"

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
 * It follows the route map through gates, doors, corridors and stairs, and feels its way around whatever else is in the open.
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

	/** Whether holding the use key at the console would do something useful. */
	static bool HasWorkAt(const APWCapturePoint& Base, EPWFaction Faction);

	/** The nearest enemy in sight, on foot or in a vehicle. */
	static AActor* FindTarget(const APWCharacter& Soldier, double Distance);
	static bool IsTargetAlive(const AActor* Other);

	/** The first thing between two places that is not one of these two actors. */
	static bool IsBlocked(const APWCharacter& Soldier, const FVector& From, const FVector& To, const AActor* Ignore);

	/** A vehicle worth walking to, or null. */
	APWVehicle* ChooseVehicle(const APWCharacter& Soldier) const;
	void TickInVehicle(APWCharacter& Soldier, APWVehicle& Vehicle, float DeltaSeconds);
	void DriveOnGround(APWCharacter& Soldier, APWVehicle& Vehicle, const FVector& Destination, double CloseEnough, float DeltaSeconds);

	/** At the wheel or in the back of a vehicle that brings soldiers to a fight. Returns false for the gunner, who has a gun to look after. */
	bool RideTransport(APWCharacter& Soldier, APWVehicle& Vehicle, float DeltaSeconds);

	/** Whether what this bot wants is too far to walk. */
	bool IsGoalFar(const FVector& From) const;

	/** Brings energy to a base that runs low, and goes home for more. */
	void DriveSupplies(APWCharacter& Soldier, APWSupplyVehicle& Vehicle, float DeltaSeconds);

	/** Where a tank stands to support an attack on a base, or its defence. */
	static FVector FindFiringPlace(const APWCapturePoint& Base, const FVector& From);

	/** The base of this side with the least energy, if that is below this share of a full one. */
	static APWCapturePoint* FindHungryBase(const APWCharacter& Soldier, float BelowShare);
	void Fly(APWCharacter& Soldier, APWVehicle& Vehicle, const FVector& Destination, const AActor* Enemy, float DeltaSeconds);
	/** Where a heavy gun can hit the enemy base that this bot is heading for. Returns false if it can't, or if the power is out already. */
	bool FindBasePart(const APWCharacter& Soldier, const APWVehicle& Vehicle, const FVector& Pivot, const FPWGunRules& Rules, FVector& OutPlace) const;
	void FireGun(APWCharacter& Soldier, APWVehicle& Vehicle, const AActor* Enemy, float DeltaSeconds);

	void Aim(APWCharacter& Soldier, const FVector& At, float DeltaSeconds) const;
	void Shoot(APWCharacter& Soldier, const AActor& Enemy, float DeltaSeconds);
	/** Walks to a place on a floor. */
	void Walk(APWCharacter& Soldier, const FVector& FinalDestination, float DeltaSeconds);

	/** Moves this way, and looks there too unless there is an enemy to look at. */
	void WalkTowards(APWCharacter& Soldier, const FVector& Direction, float DeltaSeconds);

	/** The next stretch of the way to a place. Both places are on the floor, and it plans again every few seconds. */
	FPWRouteStep FollowRoute(const APWCharacter& Soldier, const FVector& Feet, const FVector& Destination, bool bVehicle, float DeltaSeconds);

	/** Whether the next door on the route has to be hacked, and is within reach. */
	bool IsAtLockedDoor(const APWCharacter& Soldier) const;

	static FVector GetFeet(const APWCharacter& Soldier);

	TWeakObjectPtr<APWCharacter> LastSoldier;
	TWeakObjectPtr<AActor> Target;

	/** The vehicle that this bot is walking to. */
	TWeakObjectPtr<APWVehicle> Ride;
	TWeakObjectPtr<APWCapturePoint> Goal;

	/** Where a supply vehicle is going, and whether the button is down. */
	TWeakObjectPtr<APWCapturePoint> HungryBase;
	bool bPressing = false;

	/** Where to stand while the base is being taken, for this side or from it. */
	FVector GuardPlace = FVector::ZeroVector;

	TArray<FPWRouteStep> Route;
	FVector RouteEnd = FVector::ZeroVector;
	float SecondsToNewRoute = 0.0f;
	uint32 RouteTaste = 0;
	bool bRouteForVehicle = false;

	/** After getting stuck between walls: step aside for a moment. */
	float SecondsAside = 0.0f;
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
	float SecondsParked = 0.0f;
	float SecondsOnFoot = 0.0f;
	float SecondsAlone = 0.0f;
	double OrbitAngle = 0.0;
};
