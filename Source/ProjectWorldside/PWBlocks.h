#pragma once

#include "CoreMinimal.h"

class AActor;
class USceneComponent;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
struct FPWBox;

/** Helpers for placeholder art made of coloured cubes, until there are real models. */
namespace PWBlocks
{
	/** Adds a cube. Call it only from an actor's constructor. Solid blocks stop soldiers and bullets. */
	UStaticMeshComponent* Add(AActor& Actor, USceneComponent* Parent, const FName& Name, const FVector& Location, const FVector& SizeInMetres, bool bSolid);

	/** Adds an empty group of cubes that share a colour and are drawn together, for buildings. Call it only from an actor's constructor. */
	UInstancedStaticMeshComponent* AddGroup(AActor& Actor, USceneComponent* Parent, const FName& Name, bool bSolid);

	/** Puts the cubes of a group in place. Call it from OnConstruction. */
	void Fill(UInstancedStaticMeshComponent* Group, const TArray<FPWBox>& Boxes);

	/** Colours a cube or a group. Call it once the game is running, not from a constructor. */
	void Paint(UStaticMeshComponent* Block, const FLinearColor& Color);
}
