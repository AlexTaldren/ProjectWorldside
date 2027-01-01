#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "PWBotSubsystem.generated.h"

class APawn;

/**
 * Plays the game by itself, for tests. Start a normal client with -PWBot and it joins like a player,
 * runs around, then writes "BOT RESULT: PASS" or "BOT RESULT: FAIL" to its log and quits.
 *
 *   -PWBot             turn the bot on
 *   -PWBotSeconds=20   how long to play after joining (0 means until it is closed)
 *   -PWBotTimeout=120  how long to wait for the join before failing
 *
 * It uses the same input path as a person, so the server checks its movement like anyone else's.
 */
UCLASS()
class UPWBotSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

private:
	bool Tick(float DeltaSeconds);
	void Play(APawn& Pawn, float DeltaSeconds);
	void Finish(bool bPassed, const FString& Reason);

	FTSTicker::FDelegateHandle TickHandle;
	FVector LastLocation = FVector::ZeroVector;
	double DistanceMoved = 0.0;
	float PlaySeconds = 20.0f;
	float JoinTimeout = 120.0f;
	float SecondsWaiting = 0.0f;
	float SecondsPlaying = 0.0f;
	float SecondsToNextTurn = 0.0f;
	bool bJoined = false;
	bool bFinished = false;
};
