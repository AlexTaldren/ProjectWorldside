#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "PWGameMode.generated.h"

class APWCharacter;

/** Server-side rules: who spawns where, what happens when a soldier dies, and logging of joins, leaves and kills. */
UCLASS()
class APWGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	APWGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;

	/** Called when a soldier dies. Starts the wait for a new one. */
	void SoldierKilled(APWCharacter& Victim, AController* Killer);

	/** The player's name, for logs and messages. */
	static FString GetPlayerLabel(const AController* Controller);

	static constexpr float RespawnSeconds = 5.0f;

protected:
	/** Unreal would put a player back at the same start every time. */
	virtual bool ShouldSpawnAtStartSpot(AController* Player) override { return false; }

private:
	void RespawnLater(AController* Controller, float Seconds);
	void Respawn(TWeakObjectPtr<AController> WeakController);

	/** Builds a test arena when the map has no player starts of its own. */
	void SpawnTestArena();
};
