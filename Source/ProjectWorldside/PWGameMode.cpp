#include "PWGameMode.h"
#include "Engine/PlayerStartPIE.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/PlayerState.h"
#include "PWCharacter.h"
#include "PWGameState.h"
#include "PWHUD.h"
#include "PWPlayerController.h"
#include "PWTestArena.h"
#include "ProjectWorldside.h"
#include "TimerManager.h"

APWGameMode::APWGameMode()
{
	DefaultPawnClass = APWCharacter::StaticClass();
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
		SpawnTestArena();
	}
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

void APWGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);
	UE_LOG(LogWorldside, Display, TEXT("PLAYER JOINED: %s (%d online)"),
		*GetPlayerLabel(NewPlayer), GetNumPlayers());
}

void APWGameMode::Logout(AController* Exiting)
{
	if (Exiting)
	{
		UE_LOG(LogWorldside, Display, TEXT("PLAYER LEFT: %s"), *GetPlayerLabel(Exiting));
	}
	Super::Logout(Exiting);
}

FString APWGameMode::GetPlayerLabel(const AController* Controller)
{
	return Controller && Controller->PlayerState ? Controller->PlayerState->GetPlayerName() : FString(TEXT("unknown"));
}

AActor* APWGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	// Spawn as far as possible from everyone who is alive. This is a stand-in until each faction has its own bases.
	constexpr double FarEnough = 20000.0;
	constexpr double Variety = 1000.0;
	UWorld* World = GetWorld();
	const APWCharacter* SoldierToFit = GetDefault<APWCharacter>();
	AActor* Best = nullptr;
	double BestScore = -1.0;
	for (TActorIterator<APlayerStart> Start(World); Start; ++Start)
	{
		if (Start->IsA<APlayerStartPIE>())
		{
			return *Start; // "Play from here" in the editor.
		}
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
	return Best ? Best : Super::ChoosePlayerStart_Implementation(Player);
}

void APWGameMode::SoldierKilled(APWCharacter& Victim, AController* Killer)
{
	AController* VictimController = Victim.GetController();
	const FString KillerName = GetPlayerLabel(Killer);
	UE_LOG(LogWorldside, Display, TEXT("KILL: %s killed %s"), *KillerName, *GetPlayerLabel(VictimController));
	if (APWPlayerController* VictimPlayer = Cast<APWPlayerController>(VictimController))
	{
		VictimPlayer->ClientKilled(KillerName);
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
	if (APawn* Body = Controller->GetPawn())
	{
		Controller->UnPossess();
		Body->Destroy();
	}
	RestartPlayer(Controller);
	if (Controller->GetPawn())
	{
		UE_LOG(LogWorldside, Display, TEXT("RESPAWNED: %s"), *GetPlayerLabel(Controller));
	}
	else
	{
		RespawnLater(Controller, 1.0f); // Every start was blocked, so try again.
	}
}
