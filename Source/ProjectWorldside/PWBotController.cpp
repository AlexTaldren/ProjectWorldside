#include "PWBotController.h"
#include "PWCharacter.h"
#include "PWCost.h"
#include "PWPlayerState.h"

APWBotController::APWBotController()
{
	PrimaryActorTick.bCanEverTick = true;
}

bool APWBotController::Join(EPWFaction Faction, int32 Number)
{
	InitPlayerState();
	APWPlayerState* State = GetPlayerState<APWPlayerState>();
	if (!State)
	{
		return false;
	}
	State->SetIsABot(true);
	State->SetFaction(Faction);
	State->SetPlayerName(FString::Printf(TEXT("%s %d"), Faction == EPWFaction::Brood ? TEXT("Warrior") : TEXT("Rifleman"), Number));
	return true;
}

void APWBotController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (APWCharacter* Soldier = GetPawn<APWCharacter>())
	{
		{
			const FPWScopedCost Cost(EPWCost::BotBrains);
			Brain.Tick(*Soldier, DeltaSeconds);
		}
		// Unreal turns the body to face the aim only for people.
		Soldier->FaceRotation(GetControlRotation(), DeltaSeconds);
	}
}
