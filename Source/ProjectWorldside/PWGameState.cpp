#include "PWGameState.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "PWCharacter.h"
#include "PWVehicle.h"

void APWGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APWGameState, bFreeForAll);
	DOREPLIFETIME(APWGameState, Winner);
}

bool APWGameState::AreEnemies(const APWCharacter& A, const APWCharacter& B) const
{
	return &A != &B && (bFreeForAll || A.GetFaction() != B.GetFaction());
}

bool APWGameState::AreEnemies(const APWCharacter& Soldier, const APWVehicle& Vehicle) const
{
	return Vehicle.IsAlive() && Vehicle.HasCrew() && Vehicle.GetFaction() != Soldier.GetFaction();
}

void APWGameState::UpdateServerTimeSeconds()
{
	Super::UpdateServerTimeSeconds();
	ForceNetUpdate();
}

void APWGameState::OnRep_ReplicatedWorldTimeSecondsDouble()
{
	Super::OnRep_ReplicatedWorldTimeSecondsDouble();
	if (const UWorld* World = GetWorld())
	{
		Clock.Add(ReplicatedWorldTimeSecondsDouble, World->GetTimeSeconds());
	}
}

double APWGameState::GetServerWorldTimeSeconds() const
{
	// The server never receives its own clock, so there this is the plain world time.
	const UWorld* World = GetWorld();
	return World && Clock.IsReady() ? World->GetTimeSeconds() + Clock.GetOffset() : Super::GetServerWorldTimeSeconds();
}
