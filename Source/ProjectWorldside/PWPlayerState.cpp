#include "PWPlayerState.h"
#include "Net/UnrealNetwork.h"

void APWPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APWPlayerState, Faction);
	DOREPLIFETIME_CONDITION(APWPlayerState, bSpawnNearVehicles, COND_OwnerOnly);
}
