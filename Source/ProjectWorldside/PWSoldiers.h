#pragma once

#include "CoreMinimal.h"
#include "PWCharacter.h"
#include "PWSoldiers.generated.h"

/** The Meridian Compact rifleman: gunmetal plate with ochre trim, and the service rifle. */
UCLASS()
class APWRifleman : public APWCharacter
{
	GENERATED_BODY()

public:
	APWRifleman(const FObjectInitializer& ObjectInitializer);
};

/**
 * The Brood Warrior: black chitin with amber seams, and spine launchers on its forearms.
 * It is a little faster than a human, jumps higher, and heals slowly when it is left alone.
 */
UCLASS()
class APWWarrior : public APWCharacter
{
	GENERATED_BODY()

public:
	APWWarrior(const FObjectInitializer& ObjectInitializer);
};
