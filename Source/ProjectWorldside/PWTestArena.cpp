#include "PWTestArena.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

APWTestArena::APWTestArena()
{
	bReplicates = true;
	bAlwaysRelevant = true;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Static);

	// The engine's cube is one metre wide, so a scale is a size in metres.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cube = CubeFinder.Object;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> PaintFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	PaintMaterial = PaintFinder.Object;

	AddBlock(TEXT("Floor"), Cube, FVector(0, 0, -50), FVector(200, 200, 1));
	AddBlock(TEXT("WallNorth"), Cube, FVector(10000, 0, 250), FVector(1, 200, 5));
	AddBlock(TEXT("WallSouth"), Cube, FVector(-10000, 0, 250), FVector(1, 200, 5));
	AddBlock(TEXT("WallEast"), Cube, FVector(0, 10000, 250), FVector(200, 1, 5));
	AddBlock(TEXT("WallWest"), Cube, FVector(0, -10000, 250), FVector(200, 1, 5));
	AddBlock(TEXT("Cover1"), Cube, FVector(2500, 1500, 100), FVector(2, 8, 2));
	AddBlock(TEXT("Cover2"), Cube, FVector(-2500, -1500, 100), FVector(2, 8, 2));
	AddBlock(TEXT("Cover3"), Cube, FVector(1500, -3000, 150), FVector(6, 2, 3));
	AddBlock(TEXT("Cover4"), Cube, FVector(-1500, 3000, 150), FVector(6, 2, 3));
	AddBlock(TEXT("Tower"), Cube, FVector(5000, 5000, 400), FVector(6, 6, 8));

	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(RootComponent);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetRelativeRotation(FRotator(-45, 35, 0));
	Sun->bAtmosphereSunLight = true;

	Atmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Atmosphere"));
	Atmosphere->SetupAttachment(RootComponent);

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(RootComponent);
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->bRealTimeCapture = true;
}

void APWTestArena::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	TInlineComponentArray<UStaticMeshComponent*> Blocks(this);
	for (UStaticMeshComponent* Block : Blocks)
	{
		const FString BlockName = Block->GetName();
		const FLinearColor Color = BlockName == TEXT("Floor") ? FLinearColor(0.12f, 0.16f, 0.08f)
			: BlockName.StartsWith(TEXT("Wall")) ? FLinearColor(0.25f, 0.27f, 0.3f) : FLinearColor(0.35f, 0.32f, 0.27f);
		if (UMaterialInstanceDynamic* Material = Block->CreateDynamicMaterialInstance(0, PaintMaterial))
		{
			Material->SetVectorParameterValue(TEXT("Color"), Color);
		}
	}
}

void APWTestArena::AddBlock(const TCHAR* Name, UStaticMesh* Cube, const FVector& Location, const FVector& SizeInMetres)
{
	UStaticMeshComponent* Block = CreateDefaultSubobject<UStaticMeshComponent>(Name);
	Block->SetupAttachment(RootComponent);
	Block->SetMobility(EComponentMobility::Static);
	Block->SetStaticMesh(Cube);
	Block->SetRelativeLocation(Location);
	Block->SetRelativeScale3D(SizeInMetres);
	Block->SetCollisionProfileName(TEXT("BlockAll"));
}
