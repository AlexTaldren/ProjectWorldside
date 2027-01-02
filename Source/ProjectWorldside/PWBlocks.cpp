#include "PWBlocks.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PWLayout.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	void SetUpBlock(UStaticMeshComponent& Block, USceneComponent& Parent, bool bSolid)
	{
		// The engine's cube is one metre wide, so a scale is a size in metres.
		static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
		static ConstructorHelpers::FObjectFinder<UMaterialInterface> PaintFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		Block.SetupAttachment(&Parent);
		Block.SetMobility(Parent.Mobility);
		Block.SetStaticMesh(CubeFinder.Object);
		Block.SetMaterial(0, PaintFinder.Object);
		Block.LightingChannels.bChannel1 = true; // Lit by the lamps in buildings too.
		if (bSolid)
		{
			Block.SetCollisionProfileName(TEXT("BlockAll"));
		}
		else
		{
			Block.SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
}

UStaticMeshComponent* PWBlocks::Add(AActor& Actor, USceneComponent* Parent, const FName& Name, const FVector& Location, const FVector& SizeInMetres, bool bSolid)
{
	UStaticMeshComponent* Block = Actor.CreateDefaultSubobject<UStaticMeshComponent>(Name);
	SetUpBlock(*Block, *Parent, bSolid);
	Block->SetRelativeLocation(Location);
	Block->SetRelativeScale3D(SizeInMetres);
	return Block;
}

UInstancedStaticMeshComponent* PWBlocks::AddGroup(AActor& Actor, USceneComponent* Parent, const FName& Name, bool bSolid)
{
	UInstancedStaticMeshComponent* Group = Actor.CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
	SetUpBlock(*Group, *Parent, bSolid);
	return Group;
}

void PWBlocks::Fill(UInstancedStaticMeshComponent* Group, const TArray<FPWBox>& Boxes)
{
	TArray<FTransform> Places;
	Places.Reserve(Boxes.Num());
	for (const FPWBox& Box : Boxes)
	{
		Places.Add(FTransform(FQuat::Identity, Box.GetCentre(), Box.GetSize() / 100.0));
	}
	Group->ClearInstances();
	Group->AddInstances(Places, false);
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
