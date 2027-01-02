#include "PWBases.h"
#include "PWBaseEnergyComponent.h"
#include "PWLayout.h"

APWMainBase::APWMainBase()
{
	const FPWLayout& Shape = FPWLayout::GetMainBase();
	BuildFrom(Shape);
	bSpawnsDuringCapture = true;
	GetEnergy()->SetUnloadZone(Shape.TruckSpot, Shape.TruckSpotHalfSize);
}

APWTower::APWTower()
{
	BuildFrom(FPWLayout::GetTower());
	GetEnergy()->Disable();
}
