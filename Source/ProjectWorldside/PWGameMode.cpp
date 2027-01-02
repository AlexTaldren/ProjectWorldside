#include "PWGameMode.h"
#include "Engine/PlayerStartPIE.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PWBaseEnergyComponent.h"
#include "PWBattlefield.h"
#include "PWBotController.h"
#include "PWCapturePoint.h"
#include "PWCharacter.h"
#include "PWGameState.h"
#include "PWHUD.h"
#include "PWPlayerController.h"
#include "PWPlayerState.h"
#include "PWSoldiers.h"
#include "PWSpawnSpot.h"
#include "PWTestArena.h"
#include "PWHealthComponent.h"
#include "PWVehicle.h"
#include "ProjectWorldside.h"
#include "TimerManager.h"

namespace
{
	TAutoConsoleVariable<int32> CVarBots(
		TEXT("pw.Bots"), -1,
		TEXT("Fill each side with bots up to this many soldiers, players included. -1 means 6 when you press Play in the editor, and none on a server."));
}

APWGameMode::APWGameMode()
{
	DefaultPawnClass = APWRifleman::StaticClass();
	PlayerStateClass = APWPlayerState::StaticClass();
	PlayerControllerClass = APWPlayerController::StaticClass();
	GameStateClass = APWGameState::StaticClass();
	HUDClass = APWHUD::StaticClass();
}

void APWGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	// The project opens Unreal's Entry map until it has one of its own. That map is empty except for a player start,
	// with nothing to stand on. A real map brings its own ground and player starts, and then this does nothing.
	UWorld* World = GetWorld();
	const bool bEntryMap = UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()) == TEXT("/Engine/Maps/Entry");
	if (bEntryMap || !TActorIterator<APlayerStart>(World))
	{
		for (TActorIterator<APlayerStart> Start(World); Start; ++Start)
		{
			if (!Start->IsA<APlayerStartPIE>())
			{
				Start->Destroy();
			}
		}
		if (FParse::Param(FCommandLine::Get(), TEXT("PWArena")))
		{
			SpawnTestArena();
		}
		else
		{
			World->SpawnActor<APWBattlefield>()->SpawnBases();
			UE_LOG(LogWorldside, Display, TEXT("The battlefield was built."));
		}
	}
}

void APWGameMode::BeginPlay()
{
	Super::BeginPlay();
	if (APWCapturePoint::GetAll(GetWorld()).IsEmpty())
	{
		GetGameState<APWGameState>()->bFreeForAll = true;
		return;
	}
	FTimerHandle Bots;
	GetWorldTimerManager().SetTimer(Bots, this, &APWGameMode::UpdateBots, 1.0f, true, 0.5f);
	FTimerHandle Homes;
	GetWorldTimerManager().SetTimer(Homes, this, &APWGameMode::DefendHomes, 0.5f, true);
}

void APWGameMode::SpawnTestArena()
{
	UWorld* World = GetWorld();
	World->SpawnActor<APWTestArena>();

	// One start for each of the 64 players in the prototype: 32 at each end of the arena, facing the middle.
	constexpr int32 Rows = 4;
	constexpr int32 StartsPerRow = 8;
	constexpr double Spacing = 300.0;
	constexpr double FirstRow = 7000.0;
	constexpr double FirstOffset = -Spacing * (StartsPerRow - 1) / 2.0;
	for (const double Side : { -1.0, 1.0 })
	{
		const FRotator FacingMiddle(0.0, Side > 0.0 ? 180.0 : 0.0, 0.0);
		for (int32 Row = 0; Row < Rows; ++Row)
		{
			for (int32 Column = 0; Column < StartsPerRow; ++Column)
			{
				const FVector Location(Side * (FirstRow + Row * Spacing), FirstOffset + Column * Spacing, 120.0);
				World->SpawnActor<APlayerStart>(Location, FacingMiddle);
			}
		}
	}
	UE_LOG(LogWorldside, Display, TEXT("The test arena was built."));
}

int32 APWGameMode::CountSide(EPWFaction Faction) const
{
	int32 Count = 0;
	for (TActorIterator<AController> It(GetWorld()); It; ++It)
	{
		const APWPlayerState* State = It->GetPlayerState<APWPlayerState>();
		if (State && State->GetFaction() == Faction)
		{
			++Count;
		}
	}
	return Count;
}

void APWGameMode::PostLogin(APlayerController* NewPlayer)
{
	// The side must be known before Super spawns the soldier. Only people count here, because bots make room for them.
	if (APWPlayerState* State = NewPlayer->GetPlayerState<APWPlayerState>())
	{
		EPWFaction Faction = EPWFaction::Compact;
		if (FParse::Param(FCommandLine::Get(), TEXT("PWArena")))
		{
			// A shoot test uses one weapon, so that its numbers are easy to compare.
			Faction = FParse::Param(FCommandLine::Get(), TEXT("PWArenaBrood")) ? EPWFaction::Brood : EPWFaction::Compact;
		}
		else
		{
			int32 Balance = 0;
			for (TActorIterator<APWPlayerController> It(GetWorld()); It; ++It)
			{
				const APWPlayerState* Other = It->GetPlayerState<APWPlayerState>();
				if (*It != NewPlayer && Other)
				{
					Balance += Other->GetFaction() == EPWFaction::Compact ? 1 : -1;
				}
			}
			Faction = Balance > 0 ? EPWFaction::Brood : EPWFaction::Compact;
		}
		State->SetFaction(Faction);
	}
	Super::PostLogin(NewPlayer);
	UE_LOG(LogWorldside, Display, TEXT("PLAYER JOINED: %s (%d online)"),
		*GetPlayerLabel(NewPlayer), GetNumPlayers());
}

void APWGameMode::Logout(AController* Exiting)
{
	if (Exiting && Exiting->IsA<APlayerController>())
	{
		UE_LOG(LogWorldside, Display, TEXT("PLAYER LEFT: %s"), *GetPlayerLabel(Exiting));
	}
	Super::Logout(Exiting);
}

FString APWGameMode::GetPlayerLabel(const AController* Controller)
{
	return Controller && Controller->PlayerState ? Controller->PlayerState->GetPlayerName() : FString(TEXT("unknown"));
}

UClass* APWGameMode::GetDefaultPawnClassForController_Implementation(AController* Controller)
{
	const APWPlayerState* State = Controller ? Controller->GetPlayerState<APWPlayerState>() : nullptr;
	return State && State->GetFaction() == EPWFaction::Brood ? APWWarrior::StaticClass() : APWRifleman::StaticClass();
}

AActor* APWGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	if (Player && Player->IsA<APlayerController>())
	{
		if (TActorIterator<APlayerStartPIE> Start(GetWorld()); Start)
		{
			return *Start; // "Play from here" in the editor.
		}
	}
	AActor* Best = TActorIterator<APWSpawnSpot>(GetWorld()) ? ChooseBattleStart(Player) : ChooseArenaStart();
	return Best ? Best : Super::ChoosePlayerStart_Implementation(Player);
}

void APWGameMode::RestartPlayerAtPlayerStart(AController* NewPlayer, AActor* StartSpot)
{
	const bool bHadBody = NewPlayer && NewPlayer->GetPawn();
	Super::RestartPlayerAtPlayerStart(NewPlayer, StartSpot);
	const APWSpawnSpot* Spot = Cast<APWSpawnSpot>(StartSpot);
	if (APWPlayerState* State = NewPlayer ? NewPlayer->GetPlayerState<APWPlayerState>() : nullptr)
	{
		State->LastSpawnTime = GetWorld()->GetTimeSeconds();
		State->LastSpawnBase = Spot && Spot->Point ? Spot->Point->GetIndex() : INDEX_NONE;
	}
	if (Spot && Spot->Point && !bHadBody && NewPlayer && NewPlayer->GetPawn())
	{
		Spot->Point->GetEnergy()->Spend(FPWEnergyState::SoldierCost);
	}
}

AActor* APWGameMode::ChooseBattleStart(AController* Player)
{
	// Spawn at the closest base to where the last soldier died, if it is safe. The home is always there as a last choice.
	// Towers have no vehicles and the next base is a long way off, so a tower counts only if it is close to the fight, and not at all
	// for someone who wants a vehicle. The penalties are all longer than the map, so they decide before the distance does.
	constexpr double Variety = 2000.0;
	constexpr double TooClose = 700.0; // An enemy in the same room.
	constexpr double SameFloor = 200.0;
	constexpr double CloseToFight = 60000.0;
	constexpr double HomePenalty = 1.e6;
	constexpr double TowerPenalty = 2.e6;
	constexpr double SiegePenalty = 4.e6;
	UWorld* World = GetWorld();
	const APWPlayerState* State = Player ? Player->GetPlayerState<APWPlayerState>() : nullptr;
	const EPWFaction Faction = State ? State->GetFaction() : EPWFaction::None;
	const FVector From = State ? State->LastDeathLocation : FVector::ZeroVector;
	// People start their first life next to a vehicle, and bots start at the front. A test can choose.
	const bool bFirstLife = State && State->LastDeathTime < 0.0;
	FString TestStart;
	if (bFirstLife)
	{
		FParse::Value(FCommandLine::Get(), TEXT("PWStart="), TestStart);
	}
	const bool bAtHome = TestStart == TEXT("home");
	const bool bNearVehicles = State && (State->bSpawnNearVehicles || TestStart == TEXT("gate") || (bFirstLife && TestStart.IsEmpty() && !State->IsABot()));
	AActor* Best = nullptr;
	double BestScore = TNumericLimits<double>::Max();
	for (TActorIterator<APWSpawnSpot> Spot(World); Spot; ++Spot)
	{
		const FVector Location = Spot->GetActorLocation();
		double Score = FMath::FRandRange(0.0, Variety);
		if (const APWCapturePoint* Point = Spot->Point)
		{
			if (Point->GetState().Holder != Faction || Faction == EPWFaction::None)
			{
				continue;
			}
			const double Away = FVector::Dist2D(Location, From);
			const bool bAvoid = !Point->IsMainBase() && (bNearVehicles || Away > CloseToFight);
			Score += Away + (bAvoid ? TowerPenalty : 0.0) + (State && State->BesiegedBase == Point->GetIndex() ? SiegePenalty : 0.0);
		}
		else if (Spot->HomeOf == Faction || Faction == EPWFaction::None) // No side yet: Unreal asks once before the login is done.
		{
			Score += bAtHome ? 0.0 : HomePenalty;
		}
		else
		{
			continue;
		}

		bool bBlocked = false;
		for (TActorIterator<APWCharacter> Soldier(World); Soldier && !bBlocked; ++Soldier)
		{
			if (Soldier->IsAlive())
			{
				const double Distance = FVector::Dist2D(Location, Soldier->GetActorLocation());
				const bool bSameFloor = FMath::Abs(Location.Z - Soldier->GetActorLocation().Z) < SameFloor;
				bBlocked = bSameFloor && (Distance < 80.0 || (Spot->Point && Soldier->GetFaction() != Faction && Distance < TooClose));
			}
		}
		for (TActorIterator<APWVehicle> Vehicle(World); Vehicle && !bBlocked; ++Vehicle)
		{
			bBlocked = Vehicle->DistanceToHull(Location) < 100.0;
		}
		if (!bBlocked && Score < BestScore)
		{
			BestScore = Score;
			Best = *Spot;
		}
	}
	return Best;
}

AActor* APWGameMode::ChooseArenaStart()
{
	// Spawn as far as possible from everyone who is alive.
	constexpr double FarEnough = 20000.0;
	constexpr double Variety = 1000.0;
	UWorld* World = GetWorld();
	const APWCharacter* SoldierToFit = GetDefault<APWRifleman>();
	AActor* Best = nullptr;
	double BestScore = -1.0;
	for (TActorIterator<APlayerStart> Start(World); Start; ++Start)
	{
		const FVector Location = Start->GetActorLocation();
		if (World->EncroachingBlockingGeometry(SoldierToFit, Location, Start->GetActorRotation()))
		{
			continue;
		}
		double Nearest = FarEnough;
		for (TActorIterator<APWCharacter> Soldier(World); Soldier; ++Soldier)
		{
			if (Soldier->IsAlive())
			{
				Nearest = FMath::Min(Nearest, FVector::Dist(Location, Soldier->GetActorLocation()));
			}
		}
		const double Score = Nearest + FMath::FRandRange(0.0, Variety);
		if (Score > BestScore)
		{
			BestScore = Score;
			Best = *Start;
		}
	}
	return Best;
}

void APWGameMode::SoldierKilled(APWCharacter& Victim, AController* Killer)
{
	AController* VictimController = Victim.GetController();
	const APWPlayerState* KillerState = Killer ? Killer->GetPlayerState<APWPlayerState>() : nullptr;
	const bool bByOwnSide = KillerState && Killer != VictimController && KillerState->GetFaction() == Victim.GetFaction()
		&& !GetGameState<APWGameState>()->bFreeForAll;
	const FString KillerName = Killer ? GetPlayerLabel(Killer) : FString(TEXT("the home defences"));
	const FString VictimName = GetPlayerLabel(VictimController);
	UE_LOG(LogWorldside, Display, TEXT("KILL: %s killed %s%s"), *KillerName, *VictimName, bByOwnSide ? TEXT(" on their own side") : TEXT(""));
	if (APWPlayerController* VictimPlayer = Cast<APWPlayerController>(VictimController))
	{
		VictimPlayer->ClientKilled(KillerName, bByOwnSide);
	}
	if (APWPlayerController* KillerPlayer = bByOwnSide ? Cast<APWPlayerController>(Killer) : nullptr)
	{
		KillerPlayer->ClientKilledOwnSide(VictimName);
	}
	if (APWPlayerState* VictimState = VictimController ? VictimController->GetPlayerState<APWPlayerState>() : nullptr)
	{
		VictimState->LastDeathLocation = Victim.GetActorLocation();
		VictimState->LastDeathTime = GetWorld()->GetTimeSeconds();
		// A bot that dies as soon as it appears comes back somewhere else once. People may want to go on defending.
		constexpr double ShortLife = 15.0;
		const bool bShortLife = VictimState->LastDeathTime - VictimState->LastSpawnTime < ShortLife;
		if (VictimState->IsABot())
		{
			constexpr float ShareNearVehicles = 0.3f;
			VictimState->bSpawnNearVehicles = FMath::FRand() < ShareNearVehicles;
		}
		VictimState->BesiegedBase = VictimState->IsABot() && bShortLife ? VictimState->LastSpawnBase : INDEX_NONE;
	}
	if (VictimController)
	{
		RespawnLater(VictimController, RespawnSeconds);
	}
}

void APWGameMode::RespawnLater(AController* Controller, float Seconds)
{
	FTimerHandle Handle;
	const FTimerDelegate Delegate = FTimerDelegate::CreateUObject(this, &APWGameMode::Respawn, TWeakObjectPtr<AController>(Controller));
	GetWorldTimerManager().SetTimer(Handle, Delegate, Seconds, false);
}

void APWGameMode::Respawn(TWeakObjectPtr<AController> WeakController)
{
	AController* Controller = WeakController.Get();
	if (!Controller)
	{
		return; // They left while waiting.
	}
	AActor* Start = ChoosePlayerStart(Controller);
	const APWCharacter* Soldier = Controller->GetPawn<APWCharacter>();
	const APWPlayerState* State = Controller->GetPlayerState<APWPlayerState>();
	const APWSpawnSpot* Spot = Cast<APWSpawnSpot>(Start);
	if (State && Spot && Spot->Point && !Spot->Point->GetEnergy()->IsPowered() && !(Soldier && Soldier->IsAlive()))
	{
		// Without power the spawn rooms still work, but slowly.
		const float Left = static_cast<float>(State->LastDeathTime + NoPowerRespawnSeconds - GetWorld()->GetTimeSeconds());
		if (Left > 0.1f)
		{
			if (APWPlayerController* Player = Cast<APWPlayerController>(Controller))
			{
				Player->ClientRespawnDelayed(Left, Spot->Point->GetDisplayName());
			}
			UE_LOG(LogWorldside, Log, TEXT("SLOW RESPAWN: %s waits %.0f more seconds for %s"), *GetPlayerLabel(Controller), Left, *Spot->Point->GetDisplayName());
			RespawnLater(Controller, Left);
			return;
		}
	}
	if (APawn* Body = Controller->GetPawn())
	{
		Controller->UnPossess();
		Body->Destroy();
	}
	RestartPlayerAtPlayerStart(Controller, Start);
	if (Controller->GetPawn())
	{
		UE_LOG(LogWorldside, Display, TEXT("RESPAWNED: %s"), *GetPlayerLabel(Controller));
	}
	else
	{
		RespawnLater(Controller, 1.0f); // Every start was blocked, so try again.
	}
}

void APWGameMode::SwitchFaction(AController& Player)
{
	APWPlayerState* State = Player.GetPlayerState<APWPlayerState>();
	const double Now = GetWorld()->GetTimeSeconds();
	if (!State || GetGameState<APWGameState>()->bFreeForAll || Now - State->LastSwitchTime < SwitchFactionSeconds)
	{
		return;
	}
	State->LastSwitchTime = Now;
	State->SetFaction(PWFaction::Other(State->GetFaction()));
	UE_LOG(LogWorldside, Display, TEXT("SWITCHED: %s now fights for %s"), *GetPlayerLabel(&Player), PWFaction::Name(State->GetFaction()));

	// Someone who is dead gets the new body when their wait ends.
	const APWCharacter* Soldier = Player.GetPawn<APWCharacter>();
	if (Soldier && Soldier->IsAlive())
	{
		State->LastDeathLocation = Soldier->GetActorLocation();
		Respawn(&Player);
	}
}

int32 APWGameMode::GetBotFill() const
{
	int32 Fill = CVarBots.GetValueOnGameThread();
	if (Fill < 0 && !FParse::Value(FCommandLine::Get(), TEXT("PWBots="), Fill))
	{
		Fill = GetWorld()->WorldType == EWorldType::PIE ? 6 : 0;
	}
	return FMath::Min(Fill, 32);
}

void APWGameMode::UpdateBots()
{
	const int32 Fill = GetBotFill();
	for (const EPWFaction Faction : { EPWFaction::Compact, EPWFaction::Brood })
	{
		int32 Extra = CountSide(Faction) - Fill;
		for (; Extra < 0; ++Extra)
		{
			APWBotController* Bot = GetWorld()->SpawnActor<APWBotController>();
			if (!Bot || !Bot->Join(Faction, ++BotsMade))
			{
				return;
			}
			RestartPlayer(Bot);
			if (!Bot->GetPawn())
			{
				RespawnLater(Bot, 1.0f);
			}
		}
		if (Extra > 0)
		{
			for (TActorIterator<APWBotController> It(GetWorld()); It; ++It)
			{
				const APWPlayerState* State = It->GetPlayerState<APWPlayerState>();
				if (State && State->GetFaction() == Faction)
				{
					APawn* Body = It->GetPawn();
					It->Destroy();
					if (Body)
					{
						Body->Destroy();
					}
					break; // One each second is enough.
				}
			}
		}
	}
}

void APWGameMode::DefendHomes()
{
	constexpr float DamagePerHit = 20.0f;
	for (TActorIterator<APWCharacter> It(GetWorld()); It; ++It)
	{
		const EPWFaction Home = APWBattlefield::GetHomeAt(It->GetActorLocation());
		if (Home != EPWFaction::None && Home != It->GetFaction() && It->IsAlive() && !It->IsRiding())
		{
			It->TakeShot(DamagePerHit, nullptr);
		}
	}
	constexpr float SharePerHit = 0.1f;
	for (TActorIterator<APWVehicle> It(GetWorld()); It; ++It)
	{
		const EPWFaction Home = APWBattlefield::GetHomeAt(It->GetActorLocation());
		if (Home != EPWFaction::None && Home != It->GetFaction() && It->IsAlive())
		{
			It->TakeShot(SharePerHit * It->GetHealth()->GetMaxHealth(), nullptr);
		}
	}
}

void APWGameMode::PointTaken()
{
	APWGameState* State = GetGameState<APWGameState>();
	TArray<APWCapturePoint*> Points = APWCapturePoint::GetAll(GetWorld());
	Points.RemoveAll([](const APWCapturePoint* Point) { return !Point->IsMainBase(); });
	const EPWFaction Holder = Points[0]->GetState().Holder;
	for (const APWCapturePoint* Point : Points)
	{
		if (Point->GetState().Holder != Holder)
		{
			return;
		}
	}
	if (Holder == EPWFaction::None || State->Winner != EPWFaction::None)
	{
		return;
	}
	State->Winner = Holder;
	UE_LOG(LogWorldside, Display, TEXT("WAR WON: %s holds every main base"), PWFaction::Name(Holder));
	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle, this, &APWGameMode::RestartWar, RestartWarSeconds, false);
}

void APWGameMode::RestartWar()
{
	GetGameState<APWGameState>()->Winner = EPWFaction::None;
	APWBattlefield::RestoreBases(GetWorld());
	for (APWCapturePoint* Point : APWCapturePoint::GetAll(GetWorld()))
	{
		Point->ResetToStart();
	}
	UE_LOG(LogWorldside, Display, TEXT("WAR RESTARTED"));
}
