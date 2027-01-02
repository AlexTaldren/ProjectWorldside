#include "PWScaleTestSubsystem.h"
#include "Engine/ActorChannel.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformMisc.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PWBotController.h"
#include "PWCharacter.h"
#include "PWNewsSubsystem.h"
#include "ProjectWorldside.h"
#include "Serialization/BitReader.h"
#include "UObject/CoreNet.h"
#if UE_WITH_IRIS
#include "Iris/ReplicationSystem/Prioritization/SphereNetObjectPrioritizer.h"
#include "Iris/ReplicationSystem/ReplicationSystem.h"
#endif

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

void UPWScaleConnection::InitConnection(UNetDriver* InDriver, EConnectionState InState, const FURL& InURL, int32 InConnectionSpeed, int32 InMaxPacket)
{
	Super::InitConnection(InDriver, InState, InURL, InConnectionSpeed, InMaxPacket);
#if UE_WITH_IRIS
	// Real connections do this in InitBase, which pretend ones never call.
	if (UReplicationSystem* Iris = Driver->GetReplicationSystem())
	{
		const uint32 Id = GetConnectionHandle().GetParentConnectionId();
		Iris->AddConnection(Id);
		Iris->SetConnectionUserData(Id, this);
	}
#endif
}

void UPWScaleConnection::HandleClientPlayer(APlayerController* PC, UNetConnection* NetConnection)
{
	Super::HandleClientPlayer(PC, NetConnection);
#if UE_WITH_IRIS
	// For real players this happens when they have joined.
	if (UReplicationSystem* Iris = Driver->GetReplicationSystem())
	{
		Iris->SetReplicationEnabledForConnection(GetConnectionHandle().GetParentConnectionId(), true);
	}
#endif
}

void UPWScaleConnection::LowLevelSend(void* Data, int32 CountBits, FOutPacketTraits& Traits)
{
	Super::LowLevelSend(Data, CountBits, Traits);
	if (Driver->IsUsingIrisReplication() && HasIrisData(Data, CountBits))
	{
		// Unreal raises the number only after sending, so this is still the number of this packet.
		Unanswered.Add(OutPacketId);
	}
}

void UPWScaleConnection::AnswerPackets()
{
	if (Unanswered.IsEmpty())
	{
		return;
	}
	const TArray<int32> Packets = MoveTemp(Unanswered);
	Unanswered.Reset();
	const int32 Index = GetIrisChannelIndex();
	for (const int32 Packet : Packets)
	{
		// The first answer only opens the channel. Each later one must match the oldest packet that Iris still remembers.
		if (UChannel* Channel = Channels.IsValidIndex(Index) ? Channels[Index].Get() : nullptr)
		{
			Channel->ReceivedAck(Packet);
		}
	}
}

int32 UPWScaleConnection::GetIrisChannelIndex() const
{
	const FChannelDefinition* Definition = Driver->ChannelDefinitionMap.Find(NAME_DataStream);
	return Definition ? Definition->StaticChannelIndex : INDEX_NONE;
}

bool UPWScaleConnection::HasIrisData(const void* Data, int32 CountBits) const
{
	const uint32 IrisChannel = static_cast<uint32>(GetIrisChannelIndex());
	// Packets that count themselves as received have no header, only bunches in the order SendRawBunch writes them, and one last bit.
	FBitReader Packet(static_cast<const uint8*>(Data), CountBits - 1);
	while (Packet.GetBitsLeft() > 0)
	{
		const bool bOpenOrClose = Packet.ReadBit() != 0;
		const bool bOpen = bOpenOrClose && Packet.ReadBit() != 0;
		const bool bClose = bOpenOrClose && Packet.ReadBit() != 0;
		if (bClose)
		{
			Packet.ReadInt(static_cast<uint32>(EChannelCloseReason::MAX));
		}
		Packet.ReadBit(); // Paused
		const bool bReliable = Packet.ReadBit() != 0;
		uint32 Channel = 0;
		Packet.SerializeIntPacked(Channel);
		if (!Packet.IsError() && Channel == IrisChannel)
		{
			return true;
		}
		Packet.ReadBit(); // Has exports
		Packet.ReadBit(); // Has names that must be known first
		if (Packet.ReadBit() != 0)
		{
			// First part, last part of the exports, last part
			Packet.ReadBit();
			Packet.ReadBit();
			Packet.ReadBit();
		}
		if (bOpen || bReliable)
		{
			FName ChannelName;
			UPackageMap::StaticSerializeName(Packet, ChannelName);
		}
		const uint32 BunchBits = Packet.ReadInt(MaxPacket * 8);
		uint8 Skipped[MAX_PACKET_SIZE];
		if (Packet.IsError() || BunchBits > sizeof(Skipped) * 8 || BunchBits > Packet.GetBitsLeft())
		{
			ensureMsgf(false, TEXT("SCALE: could not read a packet of %d bits, so Iris may wait for it for ever"), CountBits);
			return false;
		}
		Packet.SerializeBits(Skipped, BunchBits);
	}
	return false;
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
	FParse::Value(FCommandLine::Get(), TEXT("PWScaleSoldierRate="), SoldierRate);
	float Range = 0.0f;
	FParse::Value(FCommandLine::Get(), TEXT("PWScaleRange="), Range);
	int32 Groups = 1;
	FParse::Value(FCommandLine::Get(), TEXT("PWScaleGroups="), Groups);
	APWCharacter::ScaleTestGroups = FMath::Max(1, Groups);
	if (SoldierRate > 0.0f || Range > 0.0f || Groups > 1)
	{
		World.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateLambda([SoldierRate, Range, Groups, LastId = 0](AActor* Actor) mutable
		{
			if (Actor && Actor->IsA<APWCharacter>())
			{
				if (SoldierRate > 0.0f)
				{
					Actor->SetNetUpdateFrequency(SoldierRate);
				}
				if (Range > 0.0f)
				{
					Actor->SetNetCullDistanceSquared(FMath::Square(Range * 100.0f));
				}
			}
			else if (APlayerState* State = Groups > 1 ? Cast<APlayerState>(Actor) : nullptr)
			{
				// Unreal numbers only people, and the groups need a number for each bot. Bots join one side after the other.
				State->SetPlayerId(++LastId);
			}
		}));
	}
	UE_LOG(LogWorldside, Display, TEXT("SCALE OPTIONS: soldierrate=%.0f range=%.0f groups=%d"), SoldierRate, Range, APWCharacter::ScaleTestGroups);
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
	APWCharacter::ScaleTestGroups = 1;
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
	for (UPWScaleConnection* Connection : Connections)
	{
		Connection->AnswerPackets();
	}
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
#if UE_WITH_IRIS
		if (IsUsingIris())
		{
			const USphereNetObjectPrioritizerConfig* Priority = GetDefault<USphereNetObjectPrioritizerConfig>();
			UE_LOG(LogWorldside, Display, TEXT("SCALE IRIS: outerpriority=%.2f outsidepriority=%.2f mostconnections=%u"),
				Priority->OuterPriority, Priority->OutsidePriority, World->GetNetDriver()->GetReplicationSystem()->GetMaxConnectionCount() - 1);
		}
#endif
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
#if UE_WITH_IRIS
		// Iris has a fixed number of places, and number 0 is never used. Unreal stops if it is given more.
		const UReplicationSystem* Iris = Driver->GetReplicationSystem();
		if (Iris && Driver->ClientConnections.Num() + 1 >= static_cast<int32>(Iris->GetMaxConnectionCount()))
		{
			return;
		}
#endif
		if (Watched.Contains(*It))
		{
			continue;
		}
		--Left;
		APWScaleViewer* Viewer = World->SpawnActor<APWScaleViewer>();
		Viewer->Bot = *It;
		// As in Unreal's own net.SimulateConnections command, which makes every connection look from the same place.
		UPWScaleConnection* Connection = NewObject<UPWScaleConnection>();
		Connection->InitConnection(Driver, USOCK_Open, World->URL, BytesPerSecondForEach);
		Connection->InitSendBuffer();
		Driver->AddClientConnection(Connection);
		Connection->HandleClientPlayer(Viewer, Connection);
		Connection->SetClientWorldPackageName(Driver->GetWorldPackage()->GetFName());
		Viewers.Add(Viewer);
		Connections.Add(Connection);
	}
}

bool UPWScaleTestSubsystem::IsUsingIris() const
{
	const UNetDriver* Driver = GetWorld()->GetNetDriver();
	return Driver && Driver->IsUsingIrisReplication();
}

double UPWScaleTestSubsystem::GetBytesSent() const
{
	double Bytes = 0.0;
	for (const UPWScaleConnection* Connection : Connections)
	{
		Bytes += static_cast<uint32>(Connection->OutTotalBytes);
	}
	return Bytes;
}

void UPWScaleTestSubsystem::SampleAges()
{
	constexpr int32 PlayersToSample = 20;
	constexpr double NearDistance = 5000.0;
	for (UPWScaleConnection* Connection : Connections)
	{
		++ConnectionSamples;
		SaturatedSamples += Connection->IsNetReady() ? 0 : 1;
	}
	if (IsUsingIris())
	{
		return; // It has no channel for each soldier, and no time of the last news.
	}
	const int32 Count = FMath::Min(PlayersToSample, Connections.Num());
	for (int32 Number = 0; Number < Count; ++Number)
	{
		const int32 Index = Number * Connections.Num() / Count;
		UPWScaleConnection* Connection = Connections[Index];
		const AActor* Eye = Viewers[Index]->GetViewTarget();
		const double Now = Connection->Driver->GetElapsedTime();
		for (TActorIterator<APWCharacter> It(GetWorld()); It; ++It)
		{
			const double Distance = FVector::Dist(Eye->GetActorLocation(), It->GetActorLocation());
			if (*It == Eye || !It->IsAlive() || It->IsRiding() || FMath::Square(Distance) > It->GetNetCullDistanceSquared())
			{
				continue;
			}
			if (APWCharacter::ScaleTestGroups > 1 && It->IsInOtherScaleTestGroup(Eye))
			{
				continue;
			}
			double Last = -1.0;
			if (It->GetNewsId() != 0)
			{
				Last = GetWorld()->GetSubsystem<UPWNewsSubsystem>()->GetLastNewsTime(*Viewers[Index], **It);
			}
			else if (const UActorChannel* Channel = Connection->FindActorChannelRef(TWeakObjectPtr<AActor>(*It)))
			{
				Last = Channel->LastUpdateTime;
			}
			if (Last < 0.0)
			{
				++Missing;
				continue;
			}
			const float Age = static_cast<float>((Now - Last) * 1000.0);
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
	const bool bIris = IsUsingIris();
	const auto UnlessIris = [bIris](double Value)
	{
		return bIris ? -1.0 : Value; // Not known
	};
	UE_LOG(LogWorldside, Display,
		TEXT("SCALE: soldiers=%d alive=%d riding=%d viewers=%d hz=%.1f work=%.2f work95=%.2f workmax=%.2f receive=%.2f simulate=%.2f send=%.2f")
		TEXT(" bots=%.2f walking=%.2f history=%.2f shots=%.2f gates=%.2f news=%.2f shotchecks=%.1f gamespeed=%.2f netspeed=%.2f kBps=%.1f saturated=%.0f inrange=%.0f missing=%.1f")
		TEXT(" agenear50=%.0f agenear95=%.0f age50=%.0f age95=%.0f memoryMB=%.0f replication=%d"),
		Stages[Stage], Alive, Riding, Connections.Num(), Work.Num() / Seconds, Average, Middle(Work, 0.95), Middle(Work, 1.0),
		Receiving * 1000.0 / Frames, Simulating * 1000.0 / Frames, Sending * 1000.0 / Frames,
		CostMs(EPWCost::BotBrains), CostMs(EPWCost::Walking), CostMs(EPWCost::History), CostMs(EPWCost::Shots), CostMs(EPWCost::Gates), CostMs(EPWCost::News),
		FPWScopedCost::Calls[static_cast<int32>(EPWCost::Shots)] / Frames, GameSpeed, NetSpeed, BytesEach / 1000.0,
		100.0 * SaturatedSamples / FMath::Max<int64>(1, ConnectionSamples), UnlessIris(InRange), UnlessIris(100.0 * Missing / SamplesEach),
		UnlessIris(Middle(AgesNear, 0.5) / NetSpeed), UnlessIris(Middle(AgesNear, 0.95) / NetSpeed),
		UnlessIris(Middle(Ages, 0.5) / NetSpeed), UnlessIris(Middle(Ages, 0.95) / NetSpeed),
		FPlatformMemory::GetStats().UsedPhysical / 1048576.0, bIris ? 1 : 0);
}
