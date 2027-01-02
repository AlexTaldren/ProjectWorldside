#include "PWPlayerState.h"
#include "Net/UnrealNetwork.h"

APWPlayerState::APWPlayerState()
{
	// Names and sides seldom change, so nothing is sent or even looked at until SetFaction or SetPlayerName asks for it.
	NetDormancy = DORM_DormantAll;
}

void APWPlayerState::SetFaction(EPWFaction NewFaction)
{
	Faction = NewFaction;
	FlushNetDormancy();
}

void APWPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APWPlayerState, Faction);
}
