#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "PWBotBrain.h"
#include "PWBotSubsystem.generated.h"

class APWCharacter;
class APWPlayerController;

/**
 * Plays the game by itself, for tests. Start a normal client with -PWBot and it joins like a player,
 * runs around, then writes "BOT RESULT: PASS" or "BOT RESULT: FAIL" to its log and quits.
 *
 *   -PWBot             turn the bot on
 *   -PWBotSeconds=20   how long to play after joining (0 means until it is closed)
 *   -PWBotFight        hunt and shoot the nearest soldier instead of running around
 *   -PWBotCapture      play the battle map: take bases and fight the other side
 *   -PWBotVehicles     like -PWBotCapture, but always look for a vehicle to drive, fly or crew
 *   -PWBotSupply       like -PWBotCapture, but always look for a supply vehicle, and bring energy to bases
 *   -PWBotEasy         aim badly and fire in short bursts, so that a person has a chance
 *   -PWBotPhotos       take a screenshot every 5 seconds, into Saved/Screenshots
 *   -PWBotFrameTimes   log how long frames took to draw, leaving out the first 25 seconds
 *   -PWBotTour         the camera visits every kind of room instead of following the soldier, with a screenshot of each
 *   -PWBotTimeout=120  how long to wait for the join before failing
 *
 * It uses the same movement and weapon code as a person, so the server checks it like anyone else.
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
	void Wander(APWCharacter& Soldier, float DeltaSeconds);
	void Fight(APWCharacter& Soldier, float DeltaSeconds);
	void TrackDistance(const APWCharacter& Soldier);
	static APWCharacter* FindNearestTarget(const APWCharacter& Soldier);
	void Tour(APWPlayerController& Player, float DeltaSeconds);
	void Finish(bool bPassed, const FString& Reason);

	/** Where the time of each frame went, for Scripts/ScaleTest.ps1 -Draw. */
	void AddFrameTimes();
	void LogFrameTimes();

	FTSTicker::FDelegateHandle TickHandle;
	TWeakObjectPtr<const APWCharacter> LastSoldier;
	FVector LastLocation = FVector::ZeroVector;
	double DistanceMoved = 0.0;
	float PlaySeconds = 20.0f;
	float JoinTimeout = 120.0f;
	float SecondsWaiting = 0.0f;
	float SecondsPlaying = 0.0f;
	float SecondsToNextTurn = 0.0f;
	float SecondsToNextSide = 0.0f;
	double Side = 1.0;
	int32 FramesPlaying = 0;
	FRotator AimError = FRotator::ZeroRotator;
	float SecondsToNextBurst = 0.0f;
	float SecondsToNextPhoto = 5.0f;
	TArray<float> FrameMs;
	double GameMs = 0.0;
	double RenderMs = 0.0;
	double GpuMs = 0.0;
	bool bFrameTimes = false;
	bool bEasy = false;
	bool bPhotos = false;
	bool bTour = false;
	int32 TourStop = -1;
	float SecondsAtStop = 0.0f;
	TWeakObjectPtr<AActor> TourCamera;
	bool bCapture = false;
	FPWBotBrain Brain;
	bool bFight = false;
	bool bJoined = false;
	bool bFinished = false;
};
