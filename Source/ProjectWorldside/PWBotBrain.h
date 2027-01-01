#pragma once

#include "CoreMinimal.h"

class APWCapturePoint;
class APWCharacter;

/**
 * Plays one soldier: walks to a base that its side can take or save, uses the console, and fights whoever it sees.
 * It only presses the same "buttons" as a person, so it works for bots on the server and for the test bots
 * that join over the network. It aims badly on purpose, so that a person has a chance.
 *
 * It walks straight at its goal and feels its way around obstacles. That is enough for a blocky map with open corners.
 */
class FPWBotBrain
{
public:
	void Tick(APWCharacter& Soldier, float DeltaSeconds);

private:
	void Think(APWCharacter& Soldier);
	static APWCharacter* FindTarget(const APWCharacter& Soldier);
	void Aim(APWCharacter& Soldier, const FVector& At, float DeltaSeconds) const;
	void Shoot(APWCharacter& Soldier, const APWCharacter& Enemy, float DeltaSeconds);
	void Walk(APWCharacter& Soldier, const FVector& Destination, float DeltaSeconds);

	TWeakObjectPtr<APWCharacter> LastSoldier;
	TWeakObjectPtr<APWCharacter> Target;
	TWeakObjectPtr<APWCapturePoint> Goal;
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
};
