#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "PWFaction.h"
#include "PWPlayerState.generated.h"

/** What everyone knows about a player or bot, and what the server remembers between their lives. */
UCLASS()
class APWPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	EPWFaction GetFaction() const { return Faction; }

	/** Server only. Takes effect at the next spawn. */
	void SetFaction(EPWFaction NewFaction) { Faction = NewFaction; }

	/** Server only. New soldiers appear at the base closest to this. */
	FVector LastDeathLocation = FVector::ZeroVector;

	/** Server only: when that was. Less than 0 before the first death. */
	double LastDeathTime = -1000.0;

	/** Appear at the closest main base, where vehicles are, instead of at a tower at the front. */
	UPROPERTY(Replicated)
	bool bSpawnNearVehicles = false;

	/** Server only. When and where the last life began, as the base's number, and a base where a bot just died right after that. */
	double LastSpawnTime = -1000.0;
	int32 LastSpawnBase = INDEX_NONE;
	int32 BesiegedBase = INDEX_NONE;

	/** Server only. */
	double LastSwitchTime = -1000.0;

private:
	UPROPERTY(Replicated)
	EPWFaction Faction = EPWFaction::None;
};
