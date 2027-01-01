#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "PWGameState.generated.h"

/** Sends the server clock as soon as it is read. Shots are checked against this clock, so it must not arrive stale. */
UCLASS()
class APWGameState : public AGameStateBase
{
	GENERATED_BODY()

protected:
	virtual void UpdateServerTimeSeconds() override
	{
		Super::UpdateServerTimeSeconds();
		ForceNetUpdate();
	}
};
