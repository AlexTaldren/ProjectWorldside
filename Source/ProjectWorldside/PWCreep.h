#pragma once

#include "CoreMinimal.h"

struct FPWBox;
struct FPWLayout;

/**
 * What the Brood grows over a building that someone else has built: patches on the walls and floors, and lumps that hang from the ceilings.
 * Only to look at. Like the layouts it is worked out from plain numbers, so it is the same for everyone and nothing is sent.
 */
namespace PWCreep
{
	/** It spreads from the console outwards in this many steps. */
	constexpr int32 Stages = 6;

	/** One list of boxes for each stage. */
	TArray<TArray<FPWBox>> Grow(const FPWLayout& Layout);
}
