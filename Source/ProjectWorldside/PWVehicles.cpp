#include "PWVehicles.h"

// All numbers here are first guesses. A tank and a siege beast should need about eight seconds to destroy each other.

namespace
{
	const FLinearColor Plate(0.13f, 0.15f, 0.18f);
	const FLinearColor Ochre(0.75f, 0.42f, 0.06f);
	const FLinearColor Dark(0.04f, 0.04f, 0.05f);
	const FLinearColor Glass(0.1f, 0.25f, 0.3f);
	const FLinearColor Chitin(0.015f, 0.012f, 0.02f);
	const FLinearColor Shell(0.09f, 0.03f, 0.1f);
	const FLinearColor Amber(1.0f, 0.4f, 0.03f);
	const FLinearColor EnergyBlue(0.05f, 0.5f, 0.9f);

	FPWWeaponState Magazine(int32 Size, double RoundsPerMinute, double ReloadSeconds)
	{
		FPWWeaponState Rules;
		Rules.MagazineSize = Size;
		Rules.SecondsPerShot = 60.0 / RoundsPerMinute;
		Rules.ReloadSeconds = ReloadSeconds;
		return Rules;
	}

	FPWWeaponState Regrowing(int32 Size, double RoundsPerMinute, double SecondsPerRound, double Delay)
	{
		FPWWeaponState Rules;
		Rules.MagazineSize = Size;
		Rules.SecondsPerShot = 60.0 / RoundsPerMinute;
		Rules.SecondsPerRegrow = SecondsPerRound;
		Rules.RegrowDelay = Delay;
		return Rules;
	}
}

APWTank::APWTank()
{
	FPWDriveRules Rules;
	Rules.TopSpeed = 1300.0;
	Rules.ReverseSpeed = 600.0;
	Rules.Acceleration = 500.0;
	Rules.Braking = 1400.0;
	Rules.TurnRate = 65.0;
	Rules.Radius = 160.0;
	SetUp(EPWFaction::Compact, TEXT("Tank"), 1000.0f, 0.2f, Rules);
	ShapeHull(FVector(5.4, 3.4, 2.0), FVector(0, 0, -55));
	SetCamera(1250.0, 340.0);

	AddBlock(TEXT("Chassis"), FVector(0, 0, -70), FVector(5.2, 2.4, 1.0), Plate);
	AddBlock(TEXT("Nose"), FVector(200, 0, -45), FVector(1.2, 2.2, 0.6), Ochre);
	AddBlock(TEXT("TrackLeft"), FVector(0, -140, -105), FVector(5.4, 0.6, 1.0), Dark);
	AddBlock(TEXT("TrackRight"), FVector(0, 140, -105), FVector(5.4, 0.6, 1.0), Dark);

	FPWGunRules Cannon;
	Cannon.Name = TEXT("Cannon");
	Cannon.Ammo = Magazine(1, 60.0, 2.5);
	Cannon.SoldierDamage = 200.0f;
	Cannon.VehicleDamage = 350.0f;
	Cannon.SplashDamage = 90.0f;
	Cannon.SplashRadius = 400.0;
	Cannon.Speed = 16000.0;
	Cannon.Gravity = 490.0;
	Cannon.Pivot = FVector(-20, 0, 20);
	Cannon.Barrel = 420.0;
	Cannon.Color = FColor(255, 200, 90);
	Cannon.Thickness = 9.0f;
	USceneComponent* Turret = AddSeat(Cannon);
	AddBlock(TEXT("Turret"), FVector(-10, 0, 0), FVector(2.4, 2.0, 0.8), Plate, Turret);
	AddBlock(TEXT("TurretBand"), FVector(-10, 0, 20), FVector(2.45, 2.05, 0.15), Ochre, Turret);
	AddBlock(TEXT("Barrel"), FVector(250, 0, 0), FVector(3.2, 0.25, 0.25), Dark, Turret);

	FPWGunRules Roof;
	Roof.Name = TEXT("Machine gun");
	Roof.Ammo = Magazine(100, 600.0, 4.0);
	Roof.SoldierDamage = 16.0f;
	Roof.VehicleDamage = 6.0f;
	Roof.Speed = 30000.0;
	Roof.Gravity = 490.0;
	Roof.FlightSeconds = 1.5;
	Roof.Pivot = FVector(-60, 50, 90);
	Roof.Barrel = 130.0;
	Roof.Color = FColor(255, 220, 120);
	USceneComponent* RoofGun = AddSeat(Roof);
	AddBlock(TEXT("RoofMount"), FVector(0, 0, 0), FVector(0.6, 0.4, 0.4), Ochre, RoofGun);
	AddBlock(TEXT("RoofBarrel"), FVector(70, 0, 5), FVector(1.1, 0.1, 0.1), Dark, RoofGun);
}

APWGunship::APWGunship()
{
	FPWDriveRules Rules;
	Rules.bFlies = true;
	Rules.TopSpeed = 2400.0;
	Rules.ReverseSpeed = 1100.0;
	Rules.StrafeSpeed = 1300.0;
	Rules.ClimbSpeed = 1000.0;
	Rules.Acceleration = 1400.0;
	Rules.TurnRate = 90.0;
	Rules.Radius = 170.0;
	SetUp(EPWFaction::Compact, TEXT("Gunship"), 600.0f, 0.4f, Rules);
	ShapeHull(FVector(6.4, 3.0, 2.2), FVector(0, 0, -20));
	SetCamera(1200.0, 300.0);
	LeanDegrees = 14.0;

	AddBlock(TEXT("Cabin"), FVector(40, 0, -10), FVector(4.2, 1.8, 1.8), Plate);
	AddBlock(TEXT("Window"), FVector(240, 0, 15), FVector(0.9, 1.4, 1.0), Glass);
	AddBlock(TEXT("Tail"), FVector(-260, 0, 30), FVector(2.4, 0.7, 0.7), Plate);
	AddBlock(TEXT("Fin"), FVector(-350, 0, 90), FVector(0.8, 0.2, 1.4), Ochre);
	AddBlock(TEXT("Wing"), FVector(0, 0, 50), FVector(1.4, 6.4, 0.25), Ochre);
	AddBlock(TEXT("EngineLeft"), FVector(0, -330, 50), FVector(2.2, 1.1, 1.1), Dark);
	AddBlock(TEXT("EngineRight"), FVector(0, 330, 50), FVector(2.2, 1.1, 1.1), Dark);
	AddBlock(TEXT("SkidLeft"), FVector(0, -90, -155), FVector(3.0, 0.2, 0.2), Dark);
	AddBlock(TEXT("SkidRight"), FVector(0, 90, -155), FVector(3.0, 0.2, 0.2), Dark);

	FPWGunRules Rockets;
	Rockets.Name = TEXT("Rockets");
	Rockets.Ammo = Magazine(8, 240.0, 5.0);
	Rockets.SoldierDamage = 80.0f;
	Rockets.VehicleDamage = 80.0f;
	Rockets.SplashDamage = 45.0f;
	Rockets.SplashRadius = 300.0;
	Rockets.Speed = 9000.0;
	Rockets.FlightSeconds = 4.0;
	Rockets.Cone = 30.0;
	Rockets.Pivot = FVector(60, 0, -20);
	Rockets.Barrel = 330.0;
	Rockets.Color = FColor(255, 150, 60);
	Rockets.Thickness = 7.0f;
	AddSeat(Rockets);

	FPWGunRules Nose;
	Nose.Name = TEXT("Nose turret");
	Nose.Ammo = Magazine(120, 600.0, 4.0);
	Nose.SoldierDamage = 14.0f;
	Nose.VehicleDamage = 8.0f;
	Nose.Speed = 30000.0;
	Nose.Gravity = 490.0;
	Nose.FlightSeconds = 1.5;
	Nose.Cone = 120.0;
	Nose.Pivot = FVector(210, 0, -120);
	Nose.Barrel = 130.0;
	Nose.Color = FColor(255, 220, 120);
	USceneComponent* Turret = AddSeat(Nose);
	AddBlock(TEXT("NoseMount"), FVector(0, 0, 0), FVector(0.5, 0.5, 0.5), Ochre, Turret);
	AddBlock(TEXT("NoseBarrel"), FVector(70, 0, 0), FVector(1.1, 0.12, 0.12), Dark, Turret);
}

APWSiegeBeast::APWSiegeBeast()
{
	FPWDriveRules Rules;
	Rules.TopSpeed = 1100.0;
	Rules.ReverseSpeed = 500.0;
	Rules.Acceleration = 900.0;
	Rules.Braking = 1800.0;
	Rules.TurnRate = 90.0;
	Rules.Radius = 180.0;
	SetUp(EPWFaction::Brood, TEXT("Siege Beast"), 1200.0f, 0.2f, Rules);
	ShapeHull(FVector(5.8, 3.4, 2.8), FVector(0, 0, -35));
	SetCamera(1300.0, 380.0);

	AddBlock(TEXT("Carapace"), FVector(-20, 0, 0), FVector(4.6, 2.8, 1.6), Chitin);
	AddBlock(TEXT("Ridge"), FVector(-40, 0, 90), FVector(3.6, 1.6, 0.5), Shell);
	AddBlock(TEXT("SeamLeft"), FVector(-20, -142, 10), FVector(3.8, 0.06, 0.25), Amber);
	AddBlock(TEXT("SeamRight"), FVector(-20, 142, 10), FVector(3.8, 0.06, 0.25), Amber);
	AddBlock(TEXT("Head"), FVector(260, 0, -40), FVector(1.4, 1.6, 1.1), Shell);
	AddBlock(TEXT("Eyes"), FVector(332, 0, -20), FVector(0.06, 1.3, 0.2), Amber);
	AddBlock(TEXT("TuskLeft"), FVector(360, -60, -80), FVector(1.0, 0.2, 0.25), Chitin);
	AddBlock(TEXT("TuskRight"), FVector(360, 60, -80), FVector(1.0, 0.2, 0.25), Chitin);
	int32 Number = 0;
	for (const double Along : { -170.0, 0.0, 170.0 })
	{
		for (const double Side : { -1.0, 1.0 })
		{
			AddBlock(FName(TEXT("Leg"), ++Number), FVector(Along, Side * 150.0, -110), FVector(0.5, 0.5, 1.4), Chitin);
		}
	}

	FPWGunRules Bile;
	Bile.Name = TEXT("Bile");
	Bile.Ammo = Regrowing(3, 60.0, 2.2, 1.2);
	Bile.SoldierDamage = 130.0f;
	Bile.VehicleDamage = 260.0f;
	Bile.SplashDamage = 80.0f;
	Bile.SplashRadius = 600.0;
	Bile.Speed = 6500.0;
	Bile.Gravity = 980.0;
	Bile.FlightSeconds = 5.0;
	Bile.Pivot = FVector(40, 0, 110);
	Bile.Barrel = 230.0;
	Bile.Color = FColor(160, 230, 40);
	Bile.Thickness = 14.0f;
	USceneComponent* Sac = AddSeat(Bile);
	AddBlock(TEXT("Sac"), FVector(-20, 0, 10), FVector(1.4, 1.3, 1.0), Amber, Sac);
	AddBlock(TEXT("Throat"), FVector(110, 0, 10), FVector(1.6, 0.6, 0.6), Shell, Sac);

	FPWGunRules Spines;
	Spines.Name = TEXT("Back spines");
	Spines.Ammo = Regrowing(60, 540.0, 0.1, 1.2);
	Spines.SoldierDamage = 16.0f;
	Spines.VehicleDamage = 7.0f;
	Spines.Speed = 12000.0;
	Spines.Gravity = 490.0;
	Spines.FlightSeconds = 2.0;
	Spines.Pivot = FVector(-150, 0, 140);
	Spines.Barrel = 120.0;
	Spines.Color = FColor(255, 120, 20);
	USceneComponent* Organ = AddSeat(Spines);
	AddBlock(TEXT("Organ"), FVector(0, 0, 0), FVector(0.7, 0.7, 0.5), Shell, Organ);
	AddBlock(TEXT("Spout"), FVector(60, 0, 0), FVector(0.9, 0.25, 0.25), Amber, Organ);
}

APWWyrm::APWWyrm()
{
	FPWDriveRules Rules;
	Rules.bFlies = true;
	Rules.bFliesWhereItLooks = true;
	Rules.TopSpeed = 3200.0;
	Rules.ReverseSpeed = 700.0;
	Rules.StrafeSpeed = 1000.0;
	Rules.ClimbSpeed = 1000.0;
	Rules.Acceleration = 2200.0;
	Rules.TurnRate = 130.0;
	Rules.Radius = 140.0;
	SetUp(EPWFaction::Brood, TEXT("Wyrm"), 450.0f, 0.45f, Rules);
	ShapeHull(FVector(6.0, 2.6, 1.6), FVector(-40, 0, 0));
	SetCamera(1100.0, 260.0);
	LeanDegrees = 25.0;

	AddBlock(TEXT("Chest"), FVector(30, 0, 0), FVector(2.2, 1.4, 1.1), Chitin);
	AddBlock(TEXT("Neck"), FVector(180, 0, 20), FVector(1.2, 0.6, 0.6), Shell);
	AddBlock(TEXT("Head"), FVector(265, 0, 25), FVector(0.9, 0.8, 0.5), Chitin);
	AddBlock(TEXT("Eyes"), FVector(311, 0, 35), FVector(0.05, 0.7, 0.12), Amber);
	AddBlock(TEXT("TailFront"), FVector(-160, 0, 0), FVector(1.8, 0.7, 0.6), Shell);
	AddBlock(TEXT("TailBack"), FVector(-310, 0, 0), FVector(1.6, 0.35, 0.3), Chitin);
	AddBlock(TEXT("WingLeft"), FVector(20, -260, 30), FVector(1.8, 4.0, 0.12), Shell);
	AddBlock(TEXT("WingRight"), FVector(20, 260, 30), FVector(1.8, 4.0, 0.12), Shell);
	AddBlock(TEXT("WingEdgeLeft"), FVector(110, -260, 32), FVector(0.15, 4.0, 0.16), Amber);
	AddBlock(TEXT("WingEdgeRight"), FVector(110, 260, 32), FVector(0.15, 4.0, 0.16), Amber);

	FPWGunRules Acid;
	Acid.Name = TEXT("Acid");
	Acid.Ammo = Regrowing(24, 300.0, 0.25, 1.0);
	Acid.SoldierDamage = 24.0f;
	Acid.VehicleDamage = 28.0f;
	Acid.SplashDamage = 12.0f;
	Acid.SplashRadius = 200.0;
	Acid.Speed = 11000.0;
	Acid.Gravity = 200.0;
	Acid.FlightSeconds = 3.0;
	Acid.Cone = 40.0;
	Acid.Pivot = FVector(200, 0, 20);
	Acid.Barrel = 150.0;
	Acid.Color = FColor(170, 240, 50);
	Acid.Thickness = 7.0f;
	AddSeat(Acid);
}

APWTroopCarrier::APWTroopCarrier()
{
	FPWDriveRules Rules;
	Rules.TopSpeed = 1900.0;
	Rules.ReverseSpeed = 700.0;
	Rules.Acceleration = 700.0;
	Rules.Braking = 1600.0;
	Rules.TurnRate = 75.0;
	Rules.Radius = 160.0;
	SetUp(EPWFaction::Compact, TEXT("Troop Carrier"), 800.0f, 0.3f, Rules);
	ShapeHull(FVector(6.4, 3.0, 2.4), FVector(0, 0, -35));
	SetCamera(1300.0, 360.0);

	AddBlock(TEXT("Hull"), FVector(-30, 0, -30), FVector(5.6, 2.6, 1.5), Plate);
	AddBlock(TEXT("Nose"), FVector(275, 0, -55), FVector(0.9, 2.4, 0.9), Plate);
	AddBlock(TEXT("Windscreen"), FVector(255, 0, 20), FVector(0.1, 2.0, 0.4), Glass);
	AddBlock(TEXT("Band"), FVector(-30, 0, 20), FVector(5.65, 2.65, 0.2), Ochre);
	AddBlock(TEXT("Ramp"), FVector(-318, 0, -40), FVector(0.15, 2.0, 1.2), Ochre);
	int32 Number = 0;
	for (const double Along : { -210.0, -70.0, 70.0, 210.0 })
	{
		for (const double Side : { -1.0, 1.0 })
		{
			AddBlock(FName(TEXT("Wheel"), ++Number), FVector(Along, Side * 135.0, -115), FVector(0.9, 0.4, 0.9), Dark);
		}
	}

	FPWGunRules Driver;
	Driver.Name = TEXT("Driver");
	Driver.bArmed = false;
	AddSeat(Driver);

	FPWGunRules Roof;
	Roof.Name = TEXT("Machine gun");
	Roof.Ammo = Magazine(100, 600.0, 4.0);
	Roof.SoldierDamage = 14.0f;
	Roof.VehicleDamage = 6.0f;
	Roof.Speed = 30000.0;
	Roof.Gravity = 490.0;
	Roof.FlightSeconds = 1.5;
	Roof.Pivot = FVector(80, 0, 85);
	Roof.Barrel = 130.0;
	Roof.Color = FColor(255, 220, 120);
	USceneComponent* RoofGun = AddSeat(Roof);
	AddBlock(TEXT("RoofMount"), FVector(0, 0, 0), FVector(0.7, 0.5, 0.4), Ochre, RoofGun);
	AddBlock(TEXT("RoofBarrel"), FVector(70, 0, 5), FVector(1.1, 0.1, 0.1), Dark, RoofGun);
	AddPassengers(6);
}

APWBroodback::APWBroodback()
{
	FPWDriveRules Rules;
	Rules.TopSpeed = 1800.0;
	Rules.ReverseSpeed = 700.0;
	Rules.Acceleration = 1000.0;
	Rules.Braking = 2000.0;
	Rules.TurnRate = 95.0;
	Rules.Radius = 170.0;
	SetUp(EPWFaction::Brood, TEXT("Broodback"), 900.0f, 0.3f, Rules);
	ShapeHull(FVector(6.4, 3.0, 2.6), FVector(0, 0, -35));
	SetCamera(1350.0, 400.0);

	AddBlock(TEXT("Spine"), FVector(-20, 0, -10), FVector(5.4, 1.6, 1.0), Chitin);
	AddBlock(TEXT("Cradle"), FVector(-60, 0, 45), FVector(4.2, 2.4, 0.3), Shell);
	AddBlock(TEXT("RibLeft"), FVector(-60, -115, 75), FVector(4.2, 0.15, 0.6), Shell);
	AddBlock(TEXT("RibRight"), FVector(-60, 115, 75), FVector(4.2, 0.15, 0.6), Shell);
	AddBlock(TEXT("Glow"), FVector(-20, 0, -62), FVector(4.6, 1.2, 0.1), Amber);
	AddBlock(TEXT("Head"), FVector(290, 0, 0), FVector(1.1, 1.0, 0.7), Shell);
	AddBlock(TEXT("Eyes"), FVector(347, 0, 10), FVector(0.06, 0.8, 0.15), Amber);
	int32 Number = 0;
	for (const double Along : { -200.0, -70.0, 70.0, 200.0 })
	{
		for (const double Side : { -1.0, 1.0 })
		{
			AddBlock(FName(TEXT("Leg"), ++Number), FVector(Along, Side * 125.0, -95), FVector(0.3, 0.3, 1.5), Chitin);
		}
	}

	FPWGunRules Handler;
	Handler.Name = TEXT("Handler");
	Handler.bArmed = false;
	AddSeat(Handler);

	FPWGunRules Spines;
	Spines.Name = TEXT("Back spines");
	Spines.Ammo = Regrowing(60, 540.0, 0.1, 1.2);
	Spines.SoldierDamage = 14.0f;
	Spines.VehicleDamage = 6.0f;
	Spines.Speed = 12000.0;
	Spines.Gravity = 490.0;
	Spines.FlightSeconds = 2.0;
	Spines.Pivot = FVector(120, 0, 120);
	Spines.Barrel = 120.0;
	Spines.Color = FColor(255, 120, 20);
	USceneComponent* Organ = AddSeat(Spines);
	AddBlock(TEXT("Organ"), FVector(0, 0, 0), FVector(0.6, 0.6, 0.5), Shell, Organ);
	AddBlock(TEXT("Spout"), FVector(60, 0, 0), FVector(0.9, 0.25, 0.25), Amber, Organ);
	AddPassengers(6);
}

APWSupplyTruck::APWSupplyTruck()
{
	FPWDriveRules Rules;
	Rules.TopSpeed = 1100.0;
	Rules.ReverseSpeed = 500.0;
	Rules.Acceleration = 500.0;
	Rules.Braking = 1400.0;
	Rules.TurnRate = 65.0;
	Rules.Radius = 160.0;
	SetUp(EPWFaction::Compact, TEXT("Supply Truck"), 800.0f, 0.3f, Rules);
	ShapeHull(FVector(6.0, 3.0, 2.6), FVector(0, 0, -25));
	SetCamera(1250.0, 380.0);

	AddBlock(TEXT("Frame"), FVector(0, 0, -95), FVector(6.0, 2.4, 0.4), Dark);
	AddBlock(TEXT("Cab"), FVector(215, 0, -15), FVector(1.6, 2.6, 1.6), Plate);
	AddBlock(TEXT("Windscreen"), FVector(298, 0, 20), FVector(0.06, 2.2, 0.6), Glass);
	AddBlock(TEXT("TankFront"), FVector(70, 0, 0), FVector(0.9, 2.4, 1.9), Ochre);
	AddBlock(TEXT("TankMiddle"), FVector(-60, 0, 0), FVector(1.5, 2.2, 1.7), EnergyBlue);
	AddBlock(TEXT("TankBack"), FVector(-210, 0, 0), FVector(1.3, 2.4, 1.9), Ochre);
	int32 Number = 0;
	for (const double Along : { -210.0, -90.0, 210.0 })
	{
		for (const double Side : { -1.0, 1.0 })
		{
			AddBlock(FName(TEXT("Wheel"), ++Number), FVector(Along, Side * 130.0, -115), FVector(0.9, 0.4, 0.9), Dark);
		}
	}
	SetDeployedPart(AddBlock(TEXT("Mast"), FVector(-60, 0, 260), FVector(0.4, 0.4, 3.6), EnergyBlue));

	FPWGunRules Seat;
	Seat.Name = TEXT("Energy");
	Seat.bArmed = false;
	AddSeat(Seat);
}

APWBearer::APWBearer()
{
	FPWDriveRules Rules;
	Rules.TopSpeed = 1000.0;
	Rules.ReverseSpeed = 500.0;
	Rules.Acceleration = 800.0;
	Rules.Braking = 1800.0;
	Rules.TurnRate = 85.0;
	Rules.Radius = 170.0;
	SetUp(EPWFaction::Brood, TEXT("Bearer"), 900.0f, 0.3f, Rules);
	ShapeHull(FVector(5.6, 3.2, 3.0), FVector(0, 0, -15));
	SetCamera(1300.0, 400.0);

	AddBlock(TEXT("Belly"), FVector(0, 0, -40), FVector(4.4, 2.4, 1.2), Chitin);
	AddBlock(TEXT("Head"), FVector(260, 0, -60), FVector(1.0, 1.2, 0.8), Shell);
	AddBlock(TEXT("Eyes"), FVector(312, 0, -45), FVector(0.06, 0.9, 0.15), Amber);
	AddBlock(TEXT("SacLow"), FVector(-30, 0, 45), FVector(3.2, 2.2, 0.8), EnergyBlue);
	AddBlock(TEXT("SacHigh"), FVector(-30, 0, 105), FVector(2.2, 1.5, 0.5), EnergyBlue);
	int32 Number = 0;
	for (const double Along : { -160.0, 0.0, 160.0 })
	{
		for (const double Side : { -1.0, 1.0 })
		{
			AddBlock(FName(TEXT("Leg"), ++Number), FVector(Along, Side * 135.0, -110), FVector(0.45, 0.45, 1.2), Chitin);
		}
	}
	SetDeployedPart(AddBlock(TEXT("Stalk"), FVector(-30, 0, 270), FVector(0.5, 0.5, 3.2), EnergyBlue));

	FPWGunRules Seat;
	Seat.Name = TEXT("Energy");
	Seat.bArmed = false;
	AddSeat(Seat);
}
