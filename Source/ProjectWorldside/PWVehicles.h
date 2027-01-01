#pragma once

#include "CoreMinimal.h"
#include "PWVehicle.h"
#include "PWVehicles.generated.h"

/** Meridian Compact: a slow, tough tank. The driver has the cannon, and the gunner has a machine gun on the roof. */
UCLASS()
class APWTank : public APWVehicle
{
	GENERATED_BODY()

public:
	APWTank();
};

/** Meridian Compact: a gunship that hovers. The pilot fires rockets forwards, and the gunner has a turret under the nose. */
UCLASS()
class APWGunship : public APWVehicle
{
	GENERATED_BODY()

public:
	APWGunship();
};

/** Veyl Brood: a beast on six legs. Its handler lobs bile that bursts, and a second rider fires spines from its back. */
UCLASS()
class APWSiegeBeast : public APWVehicle
{
	GENERATED_BODY()

public:
	APWSiegeBeast();
};

/** Veyl Brood: a fast flying predator for one. It flies where its rider looks, and spits acid forwards. */
UCLASS()
class APWWyrm : public APWVehicle
{
	GENERATED_BODY()

public:
	APWWyrm();
};
