#include "PWBlocks.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

UStaticMeshComponent* PWBlocks::Add(AActor& Actor, USceneComponent* Parent, const FName& Name, const FVector& Location, const FVector& SizeInMetres, bool bSolid)
{
	// The engine's cube is one metre wide, so a scale is a size in metres.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> PaintFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	UStaticMeshComponent* Block = Actor.CreateDefaultSubobject<UStaticMeshComponent>(Name);
	Block->SetupAttachment(Parent);
	Block->SetMobility(Parent->Mobility);
	Block->SetStaticMesh(CubeFinder.Object);
	Block->SetMaterial(0, PaintFinder.Object);
	Block->SetRelativeLocation(Location);
	Block->SetRelativeScale3D(SizeInMetres);
	if (bSolid)
	{
		Block->SetCollisionProfileName(TEXT("BlockAll"));
	}
	else
	{
		Block->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	return Block;
}

void PWBlocks::Paint(UStaticMeshComponent* Block, const FLinearColor& Color)
{
	if (!Block || Block->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	UMaterialInstanceDynamic* Material = Cast<UMaterialInstanceDynamic>(Block->GetMaterial(0));
	if (!Material)
	{
		Material = Block->CreateDynamicMaterialInstance(0);
	}
	if (Material)
	{
		Material->SetVectorParameterValue(TEXT("Color"), Color);
	}
}
