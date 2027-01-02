#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "GameFramework/PlayerController.h"
#include "PWCost.h"
#include "Subsystems/WorldSubsystem.h"
#include "PWScaleTestSubsystem.generated.h"

class APWBotController;
class USimulatedClientNetConnection;

/** Stands in for a connected player in a scale test. It looks through the eyes of one bot, and has no soldier of its own. */
UCLASS(NotPlaceable)
class APWScaleViewer : public APlayerController
{
	GENERATED_BODY()

public:
	virtual AActor* GetViewTarget() const override;
	virtual void GetPlayerViewPoint(FVector& Location, FRotator& Rotation) const override;
	virtual void InitPlayerState() override {}
	virtual void SpawnPlayerCameraManager() override {}

	TWeakObjectPtr<APWBotController> Bot;
};

/**
 * Measures how large a battle the server can hold. Turned on with -PWScale, and run by Scripts/ScaleTest.ps1.
 *
 * It fills the battle with bots, stage by stage, and gives each one a pretend connection: the server works out and packs
 * everything it would send to that player, and throws it away at the last moment. After each stage it logs a SCALE line.
 *
 * Not covered: reading what players send (a few real clients show that), real networks, and drawing the battle.
 *
 *   -PWScaleStages=64,128     soldiers in each stage, both sides together
 *   -PWScaleViewers=0         pretend connections: -1 is one for each soldier, which is the default
 *   -PWScaleSoldierRate=15   send news of each soldier at most this often a second, to see what that saves. Unreal's own limit is 100
 *   -PWScaleSettle=40         seconds to wait before measuring
 *   -PWScaleSeconds=30        seconds to measure
 */
UCLASS()
class UPWScaleTestSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Deinitialize() override;

private:
	void TickStarted(UWorld* World, ELevelTick TickType, float DeltaSeconds);
	void ActorsStarted(UWorld* World, ELevelTick TickType, float DeltaSeconds);
	void ActorsDone(UWorld* World, ELevelTick TickType, float DeltaSeconds);
	void TickEnded(UWorld* World, ELevelTick TickType, float DeltaSeconds);

	void StartStage();
	void StartMeasuring();
	void Report();

	/** Adds pretend connections until every bot has one, or as many as were asked for. */
	void AddViewers();

	/** How old the newest news about each soldier in range is, for some of the pretend players. */
	void SampleAges();

	double GetBytesSent() const;

	TArray<int32> Stages;
	int32 Stage = 0;
	int32 WantedViewers = -1;
	double SettleSeconds = 40.0;
	double MeasureSeconds = 30.0;

	UPROPERTY()
	TArray<TObjectPtr<USimulatedClientNetConnection>> Connections;

	UPROPERTY()
	TArray<TObjectPtr<APWScaleViewer>> Viewers;

	bool bMeasuring = false;
	bool bTicked = false;
	double StageStart = 0.0;
	double MeasureStart = 0.0;
	double NextSample = 0.0;
	double BytesAtStart = 0.0;
	double GameTimeAtStart = 0.0;
	double NetTimeAtStart = 0.0;

	double TickStart = 0.0;
	double ActorStart = 0.0;
	double ActorEnd = 0.0;

	/** Milliseconds of each measured frame. Work is everything but waiting for the next one. */
	TArray<float> Work;
	double Receiving = 0.0;
	double Simulating = 0.0;
	double Sending = 0.0;

	/** Milliseconds, for soldiers within 50 metres and for everyone in range. */
	TArray<float> AgesNear;
	TArray<float> Ages;
	int64 SaturatedSamples = 0;
	int64 ConnectionSamples = 0;
	int64 Missing = 0;

	FDelegateHandle Handles[4];
};
