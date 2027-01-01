#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "PWShotMath.h"
#include "PWGameState.generated.h"

/**
 * Keeps every client's idea of the server clock close to the truth, because shots are checked against it.
 * The server sends its clock as soon as it reads it, and clients smooth it with FPWServerClock.
 */
UCLASS()
class APWGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	virtual double GetServerWorldTimeSeconds() const override;

protected:
	virtual void UpdateServerTimeSeconds() override;
	virtual void OnRep_ReplicatedWorldTimeSecondsDouble() override;

private:
	FPWServerClock Clock;
};
