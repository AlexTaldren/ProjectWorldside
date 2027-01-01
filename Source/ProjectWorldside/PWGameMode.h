#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "PWGameMode.generated.h"

/** Server-side rules. For now: put everyone who joins into a soldier, and log joins and leaves. */
UCLASS()
class APWGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	APWGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;

private:
	/** Builds a test arena when the map has no player starts of its own. */
	void SpawnTestArena();
};
