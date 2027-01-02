#include "PWScaleTestSubsystem.h"
#include "Engine/ActorChannel.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformMisc.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PWBotController.h"
#include "PWCharacter.h"
#include "ProjectWorldside.h"

namespace
{
	/** Unreal's own limit for what it sends to one player over the internet, in bytes a second. */
	constexpr int32 BytesPerSecondForEach = 100000;

	double Middle(TArray<float>& Values, double Share)
	{
		if (Values.IsEmpty())
		{
			return 0.0;
		}
		Values.Sort();
		return Values[FMath::Min(Values.Num() - 1, FMath::FloorToInt32(Values.Num() * Share))];
	}

	double Mean(const TArray<float>& Values)
	{
		double Sum = 0.0;
		for (const float Value : Values)
		{
			Sum += Value;
		}
		return Values.IsEmpty() ? 0.0 : Sum / Values.Num();
	}
}

AActor* APWScaleViewer::GetViewTarget() const
{
	APawn* Soldier = Bot.IsValid() ? Bot->GetPawn() : nullptr;
	return Soldier ? Soldier : Super::GetViewTarget();
}

void APWScaleViewer::GetPlayerViewPoint(FVector& Location, FRotator& Rotation) const
{
	const AActor* Target = GetViewTarget();
	Location = Target->GetActorLocation();
	Rotation = Target->GetActorRotation();
}

bool UPWScaleTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return Super::ShouldCreateSubsystem(Outer) && IsRunningDedicatedServer() && FParse::Param(FCommandLine::Get(), TEXT("PWScale"));
}

void UPWScaleTestSubsystem::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);

	FString List = TEXT("32,64,128,200,300,400,500");
	FParse::Value(FCommandLine::Get(), TEXT("PWScaleStages="), List, false);
	TArray<FString> Parts;
	List.ParseIntoArray(Parts, TEXT(","));
	for (const FString& Part : Parts)
	{
		Stages.Add(FCString::Atoi(*Part));
	}
	FParse::Value(FCommandLine::Get(), TEXT("PWScaleViewers="), WantedViewers);
	float SoldierRate = 0.0f;
	if (FParse::Value(FCommandLine::Get(), TEXT("PWScaleSoldierRate="), SoldierRate) && SoldierRate > 0.0f)
	{
		World.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateLambda([SoldierRate](AActor* Actor)
		{
			if (Actor && Actor->IsA<APWCharacter>())
			{
				Actor->SetNetUpdateFrequency(SoldierRate);
			}
		}));
	}
	FParse::Value(FCommandLine::Get(), TEXT("PWScaleSettle="), SettleSeconds);
	FParse::Value(FCommandLine::Get(), TEXT("PWScaleSeconds="), MeasureSeconds);

	Handles[0] = FWorldDelegates::OnWorldTickStart.AddUObject(this, &UPWScaleTestSubsystem::TickStarted);
	Handles[1] = FWorldDelegates::OnWorldPreActorTick.AddUObject(this, &UPWScaleTestSubsystem::ActorsStarted);
	Handles[2] = FWorldDelegates::OnWorldPostActorTick.AddUObject(this, &UPWScaleTestSubsystem::ActorsDone);
	Handles[3] = FWorldDelegates::OnWorldTickEnd.AddUObject(this, &UPWScaleTestSubsystem::TickEnded);
	StartStage();
}

void UPWScaleTestSubsystem::Deinitialize()
{
	FPWScopedCost::bMeasuring = false;
	FWorldDelegates::OnWorldTickStart.Remove(Handles[0]);
	FWorldDelegates::OnWorldPreActorTick.Remove(Handles[1]);
	FWorldDelegates::OnWorldPostActorTick.Remove(Handles[2]);
	FWorldDelegates::OnWorldTickEnd.Remove(Handles[3]);
	Super::Deinitialize();
}

void UPWScaleTestSubsystem::StartStage()
{
	bMeasuring = false;
	FPWScopedCost::bMeasuring = false;
	StageStart = FPlatformTime::Seconds();
	IConsoleManager::Get().FindConsoleVariable(TEXT("pw.Bots"))->Set(Stages[Stage] / 2);
	UE_LOG(LogWorldside, Display, TEXT("SCALE STAGE: filling up to %d soldiers"), Stages[Stage]);
}

void UPWScaleTestSubsystem::StartMeasuring()
{
	UE_LOG(LogWorldside, Display, TEXT("SCALE MEASURING"));
	bMeasuring = true;
	MeasureStart = FPlatformTime::Seconds();
	NextSample = MeasureStart;
	BytesAtStart = GetBytesSent();
	GameTimeAtStart = GetWorld()->GetTimeSeconds();
	NetTimeAtStart = GetWorld()->GetNetDriver()->GetElapsedTime();
	Work.Reset();
	AgesNear.Reset();
	Ages.Reset();
	Receiving = Simulating = Sending = 0.0;
	SaturatedSamples = ConnectionSamples = Missing = 0;
	for (int32 Kind = 0; Kind < static_cast<int32>(EPWCost::Count); ++Kind)
	{
		FPWScopedCost::Cycles[Kind] = 0;
		FPWScopedCost::Calls[Kind] = 0;
	}
	FPWScopedCost::bMeasuring = true;
}

void UPWScaleTestSubsystem::TickStarted(UWorld* World, ELevelTick TickType, float DeltaSeconds)
{
	if (World != GetWorld())
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (bMeasuring && TickStart > MeasureStart)
	{
		// The wait for this frame came after the last one's work.
		Work.Add(static_cast<float>((Now - TickStart - FApp::GetIdleTime()) * 1000.0));
	}
	TickStart = Now;
}

void UPWScaleTestSubsystem::ActorsStarted(UWorld* World, ELevelTick TickType, float DeltaSeconds)
{
	if (World == GetWorld())
	{
		ActorStart = FPlatformTime::Seconds();
	}
}

void UPWScaleTestSubsystem::ActorsDone(UWorld* World, ELevelTick TickType, float DeltaSeconds)
{
	if (World == GetWorld())
	{
		ActorEnd = FPlatformTime::Seconds();
	}
}

void UPWScaleTestSubsystem::TickEnded(UWorld* World, ELevelTick TickType, float DeltaSeconds)
{
	if (World != GetWorld() || Stage >= Stages.Num())
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (!bTicked)
	{
		// Unreal can go on loading for longer than the settling time after the world starts.
		bTicked = true;
		StageStart = Now;
	}
	if (!bMeasuring)
	{
		AddViewers();
		if (Now - StageStart > SettleSeconds)
		{
			StartMeasuring();
		}
		return;
	}
	Receiving += ActorStart - TickStart;
	Simulating += ActorEnd - ActorStart;
	Sending += Now - ActorEnd;
	if (Now >= NextSample)
	{
		NextSample = Now + 0.5;
		SampleAges();
	}
	if (Now - MeasureStart > MeasureSeconds)
	{
		Report();
		if (++Stage < Stages.Num())
		{
			StartStage();
		}
		else
		{
			UE_LOG(LogWorldside, Display, TEXT("SCALE DONE"));
			FPlatformMisc::RequestExitWithStatus(false, 0);
		}
	}
}

void UPWScaleTestSubsystem::AddViewers()
{
	UWorld* World = GetWorld();
	UNetDriver* Driver = World->GetNetDriver();
	if (!Driver)
	{
		return;
	}
	TSet<const APWBotController*> Watched;
	for (const APWScaleViewer* Viewer : Viewers)
	{
		Watched.Add(Viewer->Bot.Get());
	}
	// A few each frame, since a new connection first gets told about everything.
	int32 Left = 4;
	for (TActorIterator<APWBotController> It(World); It && Left > 0; ++It)
	{
		if (WantedViewers >= 0 && Viewers.Num() >= WantedViewers)
		{
			return;
		}
		if (Watched.Contains(*It))
		{
			continue;
		}
		--Left;
		APWScaleViewer* Viewer = World->SpawnActor<APWScaleViewer>();
		Viewer->Bot = *It;
		// As in Unreal's own net.SimulateConnections command, which makes every connection look from the same place.
		USimulatedClientNetConnection* Connection = NewObject<USimulatedClientNetConnection>();
		Connection->InitConnection(Driver, USOCK_Open, World->URL, BytesPerSecondForEach);
		Connection->InitSendBuffer();
		Driver->AddClientConnection(Connection);
		Connection->HandleClientPlayer(Viewer, Connection);
		Connection->SetClientWorldPackageName(Driver->GetWorldPackage()->GetFName());
		Viewers.Add(Viewer);
		Connections.Add(Connection);
	}
}

double UPWScaleTestSubsystem::GetBytesSent() const
{
	double Bytes = 0.0;
	for (const USimulatedClientNetConnection* Connection : Connections)
	{
		Bytes += static_cast<uint32>(Connection->OutTotalBytes);
	}
	return Bytes;
}

void UPWScaleTestSubsystem::SampleAges()
{
	constexpr int32 PlayersToSample = 20;
	constexpr double NearDistance = 5000.0;
	for (USimulatedClientNetConnection* Connection : Connections)
	{
		++ConnectionSamples;
		SaturatedSamples += Connection->IsNetReady() ? 0 : 1;
	}
	const int32 Count = FMath::Min(PlayersToSample, Connections.Num());
	for (int32 Number = 0; Number < Count; ++Number)
	{
		const int32 Index = Number * Connections.Num() / Count;
		USimulatedClientNetConnection* Connection = Connections[Index];
		const AActor* Eye = Viewers[Index]->GetViewTarget();
		const double Now = Connection->Driver->GetElapsedTime();
		for (TActorIterator<APWCharacter> It(GetWorld()); It; ++It)
		{
			const double Distance = FVector::Dist(Eye->GetActorLocation(), It->GetActorLocation());
			if (*It == Eye || !It->IsAlive() || It->IsRiding() || FMath::Square(Distance) > It->GetNetCullDistanceSquared())
			{
				continue;
			}
			const UActorChannel* Channel = Connection->FindActorChannelRef(TWeakObjectPtr<AActor>(*It));
			if (!Channel)
			{
				++Missing;
				continue;
			}
			const float Age = static_cast<float>((Now - Channel->LastUpdateTime) * 1000.0);
			Ages.Add(Age);
			if (Distance < NearDistance)
			{
				AgesNear.Add(Age);
			}
		}
	}
}

void UPWScaleTestSubsystem::Report()
{
	const double Seconds = FPlatformTime::Seconds() - MeasureStart;
	const double Frames = FMath::Max(1, Work.Num());
	// Unreal's clocks fall behind when frames take too long. The ages were read from one of them, so turn them into real time.
	const double GameSpeed = (GetWorld()->GetTimeSeconds() - GameTimeAtStart) / Seconds;
	const double NetSpeed = FMath::Max(0.01, (GetWorld()->GetNetDriver()->GetElapsedTime() - NetTimeAtStart) / Seconds);
	const double BytesEach = Connections.IsEmpty() ? 0.0 : (GetBytesSent() - BytesAtStart) / Connections.Num() / Seconds;
	int32 Alive = 0;
	int32 Riding = 0;
	for (TActorIterator<APWCharacter> It(GetWorld()); It; ++It)
	{
		Alive += It->IsAlive() ? 1 : 0;
		Riding += It->IsRiding() ? 1 : 0;
	}
	const auto CostMs = [Frames](EPWCost Kind)
	{
		return FPlatformTime::ToMilliseconds64(FPWScopedCost::Cycles[static_cast<int32>(Kind)]) / Frames;
	};
	const double SamplesEach = FMath::Max(1, Ages.Num() + Missing);
	const int32 Sampled = FMath::Min(20, Connections.Num());
	const double InRange = Sampled > 0 ? SamplesEach / (Sampled * FMath::Max(1.0, static_cast<double>(ConnectionSamples) / Connections.Num())) : 0.0;
	const double Average = Mean(Work);
	UE_LOG(LogWorldside, Display,
		TEXT("SCALE: soldiers=%d alive=%d riding=%d viewers=%d hz=%.1f work=%.2f work95=%.2f workmax=%.2f receive=%.2f simulate=%.2f send=%.2f")
		TEXT(" bots=%.2f walking=%.2f history=%.2f shots=%.2f gates=%.2f shotchecks=%.1f gamespeed=%.2f netspeed=%.2f kBps=%.1f saturated=%.0f inrange=%.0f missing=%.1f")
		TEXT(" agenear50=%.0f agenear95=%.0f age50=%.0f age95=%.0f memoryMB=%.0f"),
		Stages[Stage], Alive, Riding, Connections.Num(), Work.Num() / Seconds, Average, Middle(Work, 0.95), Middle(Work, 1.0),
		Receiving * 1000.0 / Frames, Simulating * 1000.0 / Frames, Sending * 1000.0 / Frames,
		CostMs(EPWCost::BotBrains), CostMs(EPWCost::Walking), CostMs(EPWCost::History), CostMs(EPWCost::Shots), CostMs(EPWCost::Gates),
		FPWScopedCost::Calls[static_cast<int32>(EPWCost::Shots)] / Frames, GameSpeed, NetSpeed, BytesEach / 1000.0,
		100.0 * SaturatedSamples / FMath::Max<int64>(1, ConnectionSamples), InRange, 100.0 * Missing / SamplesEach,
		Middle(AgesNear, 0.5) / NetSpeed, Middle(AgesNear, 0.95) / NetSpeed, Middle(Ages, 0.5) / NetSpeed, Middle(Ages, 0.95) / NetSpeed,
		FPlatformMemory::GetStats().UsedPhysical / 1048576.0);
}
