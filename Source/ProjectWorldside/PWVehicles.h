#pragma once

#include "CoreMinimal.h"
#include "PWSupplyVehicle.h"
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

/** Meridian Compact: a fast, lightly armoured carrier for a squad of eight. The driver is unarmed, and the gunner has a machine gun. */
UCLASS()
class APWTroopCarrier : public APWVehicle
{
	GENERATED_BODY()

public:
	APWTroopCarrier();
};

/** Veyl Brood: a long-legged runner that carries eight on its back. One of them fires spines. */
UCLASS()
class APWBroodback : public APWVehicle
{
	GENERATED_BODY()

public:
	APWBroodback();
};

/** Meridian Compact: a slow, unarmed truck that brings energy to bases. */
UCLASS()
class APWSupplyTruck : public APWSupplyVehicle
{
	GENERATED_BODY()

public:
	APWSupplyTruck();
};

/** Veyl Brood: a plodding creature with a sac of energy on its back. It does the same job as the truck. */
UCLASS()
class APWBearer : public APWSupplyVehicle
{
	GENERATED_BODY()

public:
	APWBearer();
};
