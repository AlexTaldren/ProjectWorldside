#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PWTestArena.generated.h"

class UStaticMeshComponent;

/**
 * A small arena for the shoot tests, turned on with -PWArena on the server. It has no bases, and everyone is an enemy.
 * The battle map is APWBattlefield. This one is a blocky floor with cover, walls and daylight, built in code.
 * The server spawns it, and clients build the same parts from this class.
 */
UCLASS()
class APWTestArena : public AActor
{
	GENERATED_BODY()

public:
	APWTestArena();

	virtual void BeginPlay() override;

private:
	void AddBlock(const TCHAR* Name, const FVector& Location, const FVector& SizeInMetres);

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Blocks;
};
