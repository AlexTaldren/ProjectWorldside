#include "PWBases.h"
#include "PWBaseEnergyComponent.h"
#include "PWLayout.h"

APWMainBase::APWMainBase()
{
	const FPWLayout& Shape = FPWLayout::GetMainBase();
	BuildFrom(Shape);
	bMainBase = true;
	GetEnergy()->SetUnloadZone(Shape.TruckSpot, Shape.TruckSpotHalfSize);
}

APWHive::APWHive()
{
	const FPWLayout& Shape = FPWLayout::GetHive();
	BuildFrom(Shape);
	bMainBase = true;
	GetEnergy()->SetUnloadZone(Shape.TruckSpot, Shape.TruckSpotHalfSize);
}

APWTower::APWTower()
{
	BuildFrom(FPWLayout::GetTower());
	GetEnergy()->Disable();
}

APWSpire::APWSpire()
{
	BuildFrom(FPWLayout::GetSpire());
	GetEnergy()->Disable();
}
