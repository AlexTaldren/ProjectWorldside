#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PWTestArena.generated.h"

class UDirectionalLightComponent;
class UMaterialInterface;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UStaticMesh;

/**
 * A blocky floor with cover, walls and daylight, built in code so that the project can be played
 * before it has a map. The server spawns it, and clients build the same parts from this class.
 */
UCLASS()
class APWTestArena : public AActor
{
	GENERATED_BODY()

public:
	APWTestArena();

	virtual void PostInitializeComponents() override;

private:
	void AddBlock(const TCHAR* Name, UStaticMesh* Cube, const FVector& Location, const FVector& SizeInMetres);

	UPROPERTY()
	TObjectPtr<UMaterialInterface> PaintMaterial;

	UPROPERTY()
	TObjectPtr<UDirectionalLightComponent> Sun;

	UPROPERTY()
	TObjectPtr<USkyAtmosphereComponent> Atmosphere;

	UPROPERTY()
	TObjectPtr<USkyLightComponent> SkyLight;
};
