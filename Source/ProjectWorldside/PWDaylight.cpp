#include "PWDaylight.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "GameFramework/Actor.h"

void PWDaylight::Add(AActor& Actor, USceneComponent* Parent)
{
	UDirectionalLightComponent* Sun = Actor.CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(Parent);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetRelativeRotation(FRotator(-45, 35, 0));
	Sun->bAtmosphereSunLight = true;

	USkyAtmosphereComponent* Atmosphere = Actor.CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Atmosphere"));
	Atmosphere->SetupAttachment(Parent);

	USkyLightComponent* SkyLight = Actor.CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(Parent);
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->bRealTimeCapture = true;
	// Strong light from every direction, so that soldiers in the shade can still be seen.
	SkyLight->Intensity = 3.0f;
	SkyLight->bLowerHemisphereIsBlack = false;
}
