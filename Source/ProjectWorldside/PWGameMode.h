#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "PWFaction.h"
#include "PWGameMode.generated.h"

class APWCharacter;

/** Server-side rules: sides, bots, who spawns where, deaths, and what happens when every base is taken. */
UCLASS()
class APWGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	APWGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;
	virtual void BeginPlay() override;
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	virtual void RestartPlayerAtPlayerStart(AController* NewPlayer, AActor* StartSpot) override;
	virtual UClass* GetDefaultPawnClassForController_Implementation(AController* Controller) override;

	/** Called when a soldier dies. Starts the wait for a new one. */
	void SoldierKilled(APWCharacter& Victim, AController* Killer);

	/** Called when a base changes hands. */
	void PointTaken();

	/** Moves a player to the other side, with a new soldier. */
	void SwitchFaction(AController& Player);

	/** The player's name, for logs and messages. */
	static FString GetPlayerLabel(const AController* Controller);

	static constexpr float RespawnSeconds = 5.0f;

	/** The same at a base whose energy has run out. */
	static constexpr float NoPowerRespawnSeconds = 15.0f;

protected:
	/** Unreal would put a player back at the same start every time. */
	virtual bool ShouldSpawnAtStartSpot(AController* Player) override { return false; }

private:
	void RespawnLater(AController* Controller, float Seconds);
	void Respawn(TWeakObjectPtr<AController> WeakController);

	/** The small arena without bases, for the shoot tests. */
	void SpawnTestArena();

	AActor* ChooseArenaStart();
	AActor* ChooseBattleStart(AController* Player);

	/** How many players and bots a side has. */
	int32 CountSide(EPWFaction Faction) const;

	/** Fills both sides with bots up to the number that is asked for, or sends bots away. Runs every second. */
	void UpdateBots();
	int32 GetBotFill() const;

	/** Hurts soldiers who walk into the other side's home, so that nobody can be trapped where they spawn. */
	void DefendHomes();

	void RestartWar();

	/** Far more than a fair fight needs, for the scale test. */
	static constexpr int32 MaxBotFill = 500;

	static constexpr float RestartWarSeconds = 15.0f;
	static constexpr float SwitchFactionSeconds = 5.0f;

	int32 BotsMade = 0;
};
