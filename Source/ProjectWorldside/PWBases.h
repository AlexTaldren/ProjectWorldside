#pragma once

#include "CoreMinimal.h"
#include "PWCapturePoint.h"
#include "PWBases.generated.h"

/**
 * A fortress: an outer wall with two shielded vehicle entrances and four locked doors, a ring of corridors and rooms, a courtyard
 * with a vehicle pad, and a main building with the control room upstairs and the spawn rooms in the basement. Its shape is in PWLayout.cpp.
 */
UCLASS()
class APWMainBase : public APWCapturePoint
{
	GENERATED_BODY()

public:
	APWMainBase();
};

/** The Brood's fortress: a round mound with winding tunnels instead of corridors. The same things are in it, in other places. */
UCLASS()
class APWHive : public APWCapturePoint
{
	GENERATED_BODY()

public:
	APWHive();
};

/** An outpost that is fought over from floor to floor. Whoever holds it can spawn there, close to the next main base. It needs no energy. */
UCLASS()
class APWTower : public APWCapturePoint
{
	GENERATED_BODY()

public:
	APWTower();
};

/** The Brood's outpost tower: a round spire. */
UCLASS()
class APWSpire : public APWCapturePoint
{
	GENERATED_BODY()

public:
	APWSpire();
};
