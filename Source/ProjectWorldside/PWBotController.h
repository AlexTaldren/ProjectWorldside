#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Controller.h"
#include "PWBotBrain.h"
#include "PWFaction.h"
#include "PWBotController.generated.h"

/** A bot that lives on the server, to fill out both sides. pw.Bots or -PWBots= sets how many. See FPWBotBrain. */
UCLASS()
class APWBotController : public AController
{
	GENERATED_BODY()

public:
	APWBotController();

	virtual void Tick(float DeltaSeconds) override;

	/** Gives the bot a name and a side. Call it right after spawning. Returns false if that failed. */
	bool Join(EPWFaction Faction, int32 Number);

private:
	FPWBotBrain Brain;
};
