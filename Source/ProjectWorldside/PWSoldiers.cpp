#include "PWSoldiers.h"
#include "PWHealthComponent.h"
#include "PWMovementComponent.h"
#include "PWRifleComponent.h"
#include "PWSpineLauncherComponent.h"

APWRifleman::APWRifleman(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UPWRifleComponent>(TEXT("Weapon")))
{
	Faction = EPWFaction::Compact;

	const FLinearColor Plate(0.13f, 0.15f, 0.18f);
	const FLinearColor Cloth(0.2f, 0.19f, 0.15f);
	const FLinearColor Ochre(0.75f, 0.42f, 0.06f);
	AddBodyBlock(TEXT("LegLeft"), FVector(0, -14, -52), FVector(0.24, 0.2, 0.76), Cloth);
	AddBodyBlock(TEXT("LegRight"), FVector(0, 14, -52), FVector(0.24, 0.2, 0.76), Cloth);
	AddBodyBlock(TEXT("Chest"), FVector(0, 0, 18), FVector(0.36, 0.5, 0.64), Plate);
	AddBodyBlock(TEXT("Shoulders"), FVector(0, 0, 42), FVector(0.3, 0.68, 0.14), Ochre);
	AddBodyBlock(TEXT("Head"), FVector(2, 0, 70), FVector(0.28, 0.26, 0.36), Plate);
	AddBodyBlock(TEXT("Visor"), FVector(15, 0, 72), FVector(0.06, 0.2, 0.08), Ochre);
	ShapeGun(FVector(0.8, 0.07, 0.12), FVector(45, 20, 30), FLinearColor(0.05f, 0.05f, 0.06f));
}

APWWarrior::APWWarrior(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UPWSpineLauncherComponent>(TEXT("Weapon")))
{
	Faction = EPWFaction::Brood;
	GetSoldierMovement()->SetSpeeds(500.0f, 800.0f);
	GetSoldierMovement()->JumpZVelocity = 560.0f;
	GetHealth()->EnableRegeneration(10.0f, 5.0f);

	// Hunched, wide and low in front, with a tail, so that its outline is nothing like a human's.
	const FLinearColor Chitin(0.015f, 0.012f, 0.02f);
	const FLinearColor Amber(1.0f, 0.4f, 0.03f);
	AddBodyBlock(TEXT("LegLeft"), FVector(-8, -26, -56), FVector(0.3, 0.16, 0.68), Chitin);
	AddBodyBlock(TEXT("LegRight"), FVector(-8, 26, -56), FVector(0.3, 0.16, 0.68), Chitin);
	AddBodyBlock(TEXT("Carapace"), FVector(-6, 0, 12), FVector(0.66, 0.78, 0.62), Chitin);
	AddBodyBlock(TEXT("Seam"), FVector(-6, 0, 20), FVector(0.68, 0.8, 0.07), Amber);
	AddBodyBlock(TEXT("Crest"), FVector(-14, 0, 56), FVector(0.5, 0.2, 0.3), Chitin);
	AddBodyBlock(TEXT("Head"), FVector(36, 0, 46), FVector(0.4, 0.34, 0.24), Chitin);
	AddBodyBlock(TEXT("Eyes"), FVector(57, 0, 50), FVector(0.04, 0.28, 0.07), Amber);
	AddBodyBlock(TEXT("Tail"), FVector(-64, 0, -12), FVector(0.64, 0.16, 0.16), Chitin);
	AddBodyBlock(TEXT("ArmLeft"), FVector(34, -44, 14), FVector(0.7, 0.14, 0.18), Chitin);
	ShapeGun(FVector(0.7, 0.14, 0.18), FVector(34, 44, 14), Chitin);
}
