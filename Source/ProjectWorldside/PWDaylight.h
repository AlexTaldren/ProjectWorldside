#pragma once

#include "CoreMinimal.h"

class AActor;
class USceneComponent;

namespace PWDaylight
{
	/** Adds a sun, sky and sky light. Call it only from an actor's constructor. */
	void Add(AActor& Actor, USceneComponent* Parent);
}
