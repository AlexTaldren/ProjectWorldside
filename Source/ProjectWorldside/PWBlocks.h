#pragma once

#include "CoreMinimal.h"

class AActor;
class USceneComponent;
class UStaticMeshComponent;

/** Helpers for placeholder art made of coloured cubes, until there are real models. */
namespace PWBlocks
{
	/** Adds a cube. Call it only from an actor's constructor. Solid blocks stop soldiers and bullets. */
	UStaticMeshComponent* Add(AActor& Actor, USceneComponent* Parent, const FName& Name, const FVector& Location, const FVector& SizeInMetres, bool bSolid);

	/** Colours a cube. Call it once the game is running, not from a constructor. */
	void Paint(UStaticMeshComponent* Block, const FLinearColor& Color);
}
