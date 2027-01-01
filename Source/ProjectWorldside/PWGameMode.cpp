#include "PWGameMode.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/PlayerState.h"
#include "PWCharacter.h"
#include "PWPlayerController.h"
#include "PWTestArena.h"
#include "ProjectWorldside.h"

APWGameMode::APWGameMode()
{
	DefaultPawnClass = APWCharacter::StaticClass();
	PlayerControllerClass = APWPlayerController::StaticClass();
}

void APWGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	// A real map brings its own player starts, and then this does nothing.
	if (!TActorIterator<APlayerStart>(GetWorld()))
	{
		SpawnTestArena();
	}
}

void APWGameMode::SpawnTestArena()
{
	UWorld* World = GetWorld();
	World->SpawnActor<APWTestArena>();

	// One start for each of the 64 players in the prototype.
	constexpr int32 StartsPerSide = 8;
	constexpr double Spacing = 300.0;
	constexpr double FirstOffset = -Spacing * (StartsPerSide - 1) / 2.0;
	for (int32 X = 0; X < StartsPerSide; ++X)
	{
		for (int32 Y = 0; Y < StartsPerSide; ++Y)
		{
			const FVector Location(FirstOffset + X * Spacing, FirstOffset + Y * Spacing, 120.0);
			World->SpawnActor<APlayerStart>(Location, FRotator::ZeroRotator);
		}
	}
	UE_LOG(LogWorldside, Display, TEXT("Map has no player starts, so the test arena was built."));
}

void APWGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);
	UE_LOG(LogWorldside, Display, TEXT("PLAYER JOINED: %s (%d online)"),
		NewPlayer->PlayerState ? *NewPlayer->PlayerState->GetPlayerName() : TEXT("unknown"), GetNumPlayers());
}

void APWGameMode::Logout(AController* Exiting)
{
	if (Exiting)
	{
		UE_LOG(LogWorldside, Display, TEXT("PLAYER LEFT: %s"),
			Exiting->PlayerState ? *Exiting->PlayerState->GetPlayerName() : TEXT("unknown"));
	}
	Super::Logout(Exiting);
}
