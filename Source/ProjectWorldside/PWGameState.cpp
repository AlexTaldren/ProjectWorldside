#include "PWGameState.h"
#include "Engine/World.h"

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
