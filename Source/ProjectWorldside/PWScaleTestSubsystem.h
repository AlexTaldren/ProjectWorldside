#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/NetConnection.h"
#include "PWCost.h"
#include "PWPlayerController.h"
#include "Subsystems/WorldSubsystem.h"
#include "PWScaleTestSubsystem.generated.h"

class APWBotController;

/** Stands in for a connected player in a scale test. It looks through the eyes of one bot, and has no soldier of its own. */
UCLASS(NotPlaceable)
class APWScaleViewer : public APWPlayerController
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
 * Unreal's pretend connection, which throws away what it is sent and counts all of it as received. Iris, Unreal's newer
 * replication, does not know about those: it is never told of the connection, and waits for ever for its first answer.
 * With Iris this does what a real connection does. Without Iris it changes nothing.
 */
UCLASS(Transient)
class UPWScaleConnection : public USimulatedClientNetConnection
{
	GENERATED_BODY()

public:
	virtual void InitConnection(UNetDriver* InDriver, EConnectionState InState, const FURL& InURL, int32 InConnectionSpeed = 0, int32 InMaxPacket = 0) override;
	virtual void HandleClientPlayer(APlayerController* PC, UNetConnection* NetConnection) override;
	virtual void LowLevelSend(void* Data, int32 CountBits, FOutPacketTraits& Traits) override;

	/** Tells Iris that everything sent since the last call has arrived. Call it when the server would read its network. */
	void AnswerPackets();

private:
	/** Whether Iris wrote something in this packet. Only those packets may be answered, each one once and in order. */
	bool HasIrisData(const void* Data, int32 CountBits) const;

	int32 GetIrisChannelIndex() const;

	TArray<int32> Unanswered;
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
 *   -PWNews=0                 tell players about soldiers with Unreal's own replication instead of UPWNewsSubsystem
 *   -PWScaleSoldierRate=15   with -PWNews=0: send each soldier at most this often a second. Unreal's own limit is 100
 *   -PWScaleRange=100         send soldiers only to players within this many metres, instead of 150. It changes neither how
 *                             far bots see and shoot, nor how far vehicles are sent
 *   -PWScaleGroups=2          send each soldier only to players of the same group, as if the groups fought at bases too far
 *                             apart to see each other. Each group has half of both sides, or a third, and so on. Only the
 *                             sending is split: everyone still moves, fights and dies together on one map, and vehicles are
 *                             sent to all. Working out who is in range also still looks at everyone. Not for Iris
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

	/** How old the newest news about each soldier in range is, for some of the pretend players. Iris keeps no such times. */
	void SampleAges();

	double GetBytesSent() const;
	bool IsUsingIris() const;

	TArray<int32> Stages;
	int32 Stage = 0;
	int32 WantedViewers = -1;
	double SettleSeconds = 40.0;
	double MeasureSeconds = 30.0;

	UPROPERTY()
	TArray<TObjectPtr<UPWScaleConnection>> Connections;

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
