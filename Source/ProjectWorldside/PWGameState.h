#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "PWFaction.h"
#include "PWShotMath.h"
#include "PWGameState.generated.h"

class APWCharacter;

/**
 * Keeps every client's idea of the server clock close to the truth, because shots are checked against it.
 * The server sends its clock as soon as it reads it, and clients smooth it with FPWServerClock.
 * It also holds what everyone needs to know about the war as a whole.
 */
UCLASS()
class APWGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	virtual double GetServerWorldTimeSeconds() const override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Whether these two soldiers should fight. In the test arena everyone should. */
	bool AreEnemies(const APWCharacter& A, const APWCharacter& B) const;

	/** True in the test arena, which has no sides and no bases. */
	UPROPERTY(Replicated)
	bool bFreeForAll = false;

	/** The side that has just taken every base, until the war starts again. */
	UPROPERTY(Replicated)
	EPWFaction Winner = EPWFaction::None;

protected:
	virtual void UpdateServerTimeSeconds() override;
	virtual void OnRep_ReplicatedWorldTimeSecondsDouble() override;

private:
	FPWServerClock Clock;
};
