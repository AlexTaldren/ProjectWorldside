#include "PWTestArena.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "PWBlocks.h"
#include "PWDaylight.h"

APWTestArena::APWTestArena()
{
	bReplicates = true;
	bAlwaysRelevant = true;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Static);

	AddBlock(TEXT("Floor"), FVector(0, 0, -50), FVector(200, 200, 1));
	AddBlock(TEXT("WallNorth"), FVector(10000, 0, 250), FVector(1, 200, 5));
	AddBlock(TEXT("WallSouth"), FVector(-10000, 0, 250), FVector(1, 200, 5));
	AddBlock(TEXT("WallEast"), FVector(0, 10000, 250), FVector(200, 1, 5));
	AddBlock(TEXT("WallWest"), FVector(0, -10000, 250), FVector(200, 1, 5));
	AddBlock(TEXT("Cover1"), FVector(2500, 1500, 100), FVector(2, 8, 2));
	AddBlock(TEXT("Cover2"), FVector(-2500, -1500, 100), FVector(2, 8, 2));
	AddBlock(TEXT("Cover3"), FVector(1500, -3000, 150), FVector(6, 2, 3));
	AddBlock(TEXT("Cover4"), FVector(-1500, 3000, 150), FVector(6, 2, 3));
	AddBlock(TEXT("Tower"), FVector(5000, 5000, 400), FVector(6, 6, 8));

	PWDaylight::Add(*this, RootComponent);
}

void APWTestArena::BeginPlay()
{
	Super::BeginPlay();
	for (UStaticMeshComponent* Block : Blocks)
	{
		const FString BlockName = Block->GetName();
		PWBlocks::Paint(Block, BlockName == TEXT("Floor") ? FLinearColor(0.12f, 0.16f, 0.08f)
			: BlockName.StartsWith(TEXT("Wall")) ? FLinearColor(0.25f, 0.27f, 0.3f) : FLinearColor(0.35f, 0.32f, 0.27f));
	}
}

void APWTestArena::AddBlock(const TCHAR* Name, const FVector& Location, const FVector& SizeInMetres)
{
	Blocks.Add(PWBlocks::Add(*this, RootComponent, Name, Location, SizeInMetres, true));
}
