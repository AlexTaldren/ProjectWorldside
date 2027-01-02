#include "PWBotBrain.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "PWBaseEnergyComponent.h"
#include "PWBattlefield.h"
#include "PWCapturePoint.h"
#include "PWCharacter.h"
#include "PWGameState.h"
#include "PWLayout.h"
#include "PWRiderComponent.h"
#include "PWSupplyVehicle.h"
#include "PWUseComponent.h"
#include "PWVehicle.h"

// How bots use vehicles. They press the same controls as a person, as on foot.

APWVehicle* FPWBotBrain::ChooseVehicle(const APWCharacter& Soldier) const
{
	constexpr double WalkToEmpty = 30000.0; // From a tower to the pads at its main base.
	constexpr double WalkToCrewed = 2500.0;
	constexpr double SlowEnough = 300.0;
	const bool bFar = IsGoalFar(Soldier.GetActorLocation());
	// A test of supplies needs the bots to walk there from anywhere.
	const double WalkToFree = bLovesSupplies ? TNumericLimits<double>::Max() : WalkToEmpty;
	APWVehicle* Best = nullptr;
	double BestDistance = TNumericLimits<double>::Max();
	constexpr float Hungry = 0.6f;
	const bool bSuppliesNeeded = FindHungryBase(Soldier, bLovesSupplies ? 1.0f : Hungry) != nullptr;
	for (TActorIterator<APWVehicle> It(Soldier.GetWorld()); It; ++It)
	{
		if (!It->IsAlive() || It->GetFaction() != Soldier.GetFaction() || It->FindFreeSeat() == INDEX_NONE)
		{
			continue;
		}
		const bool bSupplies = It->IsA<APWSupplyVehicle>();
		if (bSupplies ? !bSuppliesNeeded : bLovesSupplies)
		{
			continue;
		}
		// Nobody needs a lift to a place close by, and a test of vehicles is about those that fight.
		if (It->IsTransport() && (!bFar || bLovesVehicles))
		{
			continue;
		}
		const double Distance = FVector::Dist2D(It->GetActorLocation(), Soldier.GetActorLocation());
		const bool bOnGround = FMath::Abs(It->GetActorLocation().Z - Soldier.GetActorLocation().Z) < 400.0;
		bool bWorthIt = false;
		if (It->HasCrew())
		{
			// Anyone close by helps out a driver who has stopped, which is how a person gets a gunner.
			bWorthIt = Distance < WalkToCrewed && bOnGround && It->GetVelocity().SizeSquared() < SlowEnough * SlowEnough;
		}
		else if ((bWantsVehicle || bFar) && Distance < WalkToFree)
		{
			// Leave one of each kind for people, unless this is a test.
			bWorthIt = bLovesVehicles || bLovesSupplies;
			for (TActorIterator<APWVehicle> Other(Soldier.GetWorld()); Other && !bWorthIt; ++Other)
			{
				bWorthIt = *Other != *It && Other->GetClass() == It->GetClass() && Other->IsAlive() && !Other->HasCrew();
			}
		}
		if (bWorthIt && Distance < BestDistance)
		{
			BestDistance = Distance;
			Best = *It;
		}
	}
	return Best;
}

bool FPWBotBrain::IsGoalFar(const FVector& From) const
{
	constexpr double TooFarToWalk = 40000.0;
	const APWCapturePoint* Base = Goal.Get();
	return Base && FVector::Dist2D(Base->GetActorLocation(), From) > TooFarToWalk;
}

bool FPWBotBrain::RideTransport(APWCharacter& Soldier, APWVehicle& Vehicle, float DeltaSeconds)
{
	constexpr float WaitForFriends = 15.0f;
	constexpr float LongestStop = 30.0f;
	constexpr double DropOff = 1500.0;
	constexpr double NearBase = 15000.0;
	UPWRiderComponent& Rider = *Soldier.GetRider();
	const FVector Location = Vehicle.GetActorLocation();
	const bool bSlow = Vehicle.GetVelocity().SizeSquared2D() < 200.0 * 200.0;
	SecondsRiding += DeltaSeconds;
	SecondsParked = bSlow ? SecondsParked + DeltaSeconds : 0.0f;
	bool bGetOut = false;
	if (Rider.GetSeat() == 0)
	{
		const APWCapturePoint* Base = Goal.Get();
		const FVector Place = Base ? FindFiringPlace(*Base, Location) : Location;
		const bool bThere = Base && FVector::Dist2D(Place, Location) < DropOff;
		// Wait a little at the start, so that others can get in.
		if (!Base || bThere || (SecondsRiding < WaitForFriends && Vehicle.FindFreeSeat() != INDEX_NONE))
		{
			Rider.SetDrive(0.0, 0.0);
		}
		else
		{
			DriveOnGround(Soldier, Vehicle, Place, DropOff * 0.8, DeltaSeconds);
		}
		bGetOut = (bThere && bSlow) || SecondsParked > LongestStop;
	}
	else
	{
		// Out where there is something to do, or when nobody drives on. A person at the wheel may stop anywhere.
		if (bSlow && SecondsRiding > 3.0f)
		{
			for (TActorIterator<APWCapturePoint> It(Soldier.GetWorld()); It && !bGetOut; ++It)
			{
				bGetOut = It->IsGoalFor(Soldier.GetFaction()) && FVector::Dist2D(It->GetActorLocation(), Location) < NearBase;
			}
		}
		bGetOut |= SecondsParked > LongestStop;
	}
	// Each try is a fresh press of the key.
	Soldier.GetUse()->SetHeld(bGetOut && !Soldier.GetUse()->IsHeld());
	SecondsOnFoot = 30.0f;
	return Rider.GetSeat() != 1;
}

void FPWBotBrain::TickInVehicle(APWCharacter& Soldier, APWVehicle& Vehicle, float DeltaSeconds)
{
	if (APWSupplyVehicle* Supply = Cast<APWSupplyVehicle>(&Vehicle))
	{
		DriveSupplies(Soldier, *Supply, DeltaSeconds);
		return;
	}
	UPWRiderComponent& Rider = *Soldier.GetRider();
	const AActor* Enemy = IsTargetAlive(Target.Get()) ? Target.Get() : nullptr;

	if (Vehicle.IsTransport())
	{
		if (!RideTransport(Soldier, Vehicle, DeltaSeconds))
		{
			FireGun(Soldier, Vehicle, Enemy, DeltaSeconds);
		}
		return;
	}

	// A gunner whose driver has gone waits a while, since a person may have got out to take a base. Then it takes the wheel.
	const bool bDriverless = Rider.GetSeat() != 0 && !Vehicle.IsSeatTaken(0);
	SecondsAlone = bDriverless ? SecondsAlone + DeltaSeconds : 0.0f;
	constexpr float TestRide = 150.0f; // Long enough to meet the other side on the way.
	SecondsRiding += DeltaSeconds;
	const bool bEndTest = bLovesVehicles && SecondsRiding > TestRide && !Vehicle.Flies();
	// A vehicle can't take a base. Fire at it for a while, then walk in.
	constexpr float Siege = 45.0f;
	constexpr float InfantryTime = 90.0f;
	const bool bWaiting = Rider.GetSeat() == 0 && !Vehicle.Flies() && !Enemy && Vehicle.GetVelocity().SizeSquared2D() < 100.0 * 100.0;
	SecondsParked = bWaiting ? SecondsParked + DeltaSeconds : 0.0f;
	const bool bWalkIn = SecondsParked > Siege;
	// Each try is a fresh press of the key.
	Soldier.GetUse()->SetHeld((bEndTest || bWalkIn || SecondsAlone > 20.0f) && !Soldier.GetUse()->IsHeld());
	SecondsOnFoot = bWalkIn ? InfantryTime : 10.0f;
	if (SecondsAlone > 15.0f && SecondsAlone - DeltaSeconds <= 15.0f)
	{
		Rider.SwapSeat();
	}

	if (Rider.GetSeat() == 0)
	{
		const APWCapturePoint* Base = Goal.Get();
		FVector Destination = Base ? Base->GetActorLocation() : Vehicle.GetActorLocation();
		if (Vehicle.Flies())
		{
			Fly(Soldier, Vehicle, Destination, Enemy, DeltaSeconds);
		}
		else
		{
			constexpr double CloseEnough = 800.0;
			if (Base)
			{
				Destination = FindFiringPlace(*Base, Vehicle.GetActorLocation());
			}
			DriveOnGround(Soldier, Vehicle, Destination, CloseEnough, DeltaSeconds);
		}
	}
	FireGun(Soldier, Vehicle, Enemy, DeltaSeconds);
}

FVector FPWBotBrain::FindFiringPlace(const APWCapturePoint& Base, const FVector& From)
{
	// Outside the walls, in front of the closest vehicle entrance or beside the tower.
	constexpr double FromTheWall = 2500.0;
	const double Away = Base.GetLayout().HalfSize + FromTheWall;
	const double Side = Base.GetActorTransform().InverseTransformPosition(From).X < 0.0 ? -1.0 : 1.0;
	return Base.GetActorTransform().TransformPosition(FVector(Side * Away, Base.GetLayout().GateOffset, 0.0));
}

APWCapturePoint* FPWBotBrain::FindHungryBase(const APWCharacter& Soldier, float BelowShare)
{
	APWCapturePoint* Best = nullptr;
	float Least = BelowShare;
	for (TActorIterator<APWCapturePoint> It(Soldier.GetWorld()); It; ++It)
	{
		const UPWBaseEnergyComponent& Energy = *It->GetEnergy();
		if (It->GetState().Holder == Soldier.GetFaction() && Energy.IsInUse() && Energy.GetShare() < Least)
		{
			Least = Energy.GetShare();
			Best = *It;
		}
	}
	return Best;
}

void FPWBotBrain::DriveSupplies(APWCharacter& Soldier, APWSupplyVehicle& Vehicle, float DeltaSeconds)
{
	constexpr float WorthATrip = 0.9f;
	UPWRiderComponent& Rider = *Soldier.GetRider();
	const APWCapturePoint* Base = HungryBase.Get();
	if (!Base || Base->GetState().Holder != Soldier.GetFaction() || Base->GetEnergy()->GetMissing() <= 0.0f)
	{
		HungryBase = FindHungryBase(Soldier, WorthATrip);
		Base = HungryBase.Get();
	}
	const bool bHome = APWBattlefield::GetHomeAt(Vehicle.GetActorLocation()) == Soldier.GetFaction();
	bool bPress = false;
	bool bGetOut = false;
	const bool bSlow = Vehicle.GetVelocity().SizeSquared2D() < 100.0 * 100.0;
	if (Vehicle.IsDeployed())
	{
		Rider.SetDrive(0.0, 0.0);
	}
	else if (Vehicle.CanLoad())
	{
		Rider.SetDrive(0.0, 0.0);
		bPress = bSlow;
	}
	else if (Base && Vehicle.GetCargo() > 0.0f)
	{
		if (Vehicle.FindBase() == Base)
		{
			Rider.SetDrive(0.0, 0.0);
			bPress = bSlow;
		}
		else
		{
			DriveOnGround(Soldier, Vehicle, Base->GetEnergy()->GetUnloadCentre(), 300.0, DeltaSeconds);
		}
	}
	else if (!bHome)
	{
		DriveOnGround(Soldier, Vehicle, APWBattlefield::GetHomeCentre(Soldier.GetFaction()), 300.0, DeltaSeconds);
	}
	else
	{
		Rider.SetDrive(0.0, 0.0);
		bGetOut = true; // Full, and no base needs it.
	}

	// Each try is a fresh press. A message takes time to arrive, so wait a little before the next one.
	constexpr float SecondsBetweenPresses = 1.0f;
	SecondsToBurstChange -= DeltaSeconds;
	bPressing = bPress && SecondsToBurstChange <= 0.0f;
	if (bPressing)
	{
		SecondsToBurstChange = SecondsBetweenPresses;
	}
	Rider.SetTriggerHeld(bPressing);
	Rider.SetAimPoint(Vehicle.GetActorLocation() + Vehicle.GetActorForwardVector() * 5000.0);
	Soldier.GetUse()->SetHeld(bGetOut && !Soldier.GetUse()->IsHeld());
	SecondsOnFoot = 10.0f;
}

void FPWBotBrain::DriveOnGround(APWCharacter& Soldier, APWVehicle& Vehicle, const FVector& Destination, double CloseEnough, float DeltaSeconds)
{
	UPWRiderComponent& Rider = *Soldier.GetRider();
	const FVector Location = Vehicle.GetActorLocation();
	const double Yaw = Vehicle.GetState().Yaw;
	if (FVector::Dist2D(Destination, Location) < CloseEnough)
	{
		Rider.SetDrive(0.0, 0.0);
		StuckCheckLocation = Location;
		SecondsToStuckCheck = 3.0f;
		return;
	}

	if (SecondsReversing > 0.0f)
	{
		SecondsReversing -= DeltaSeconds;
		Rider.SetDrive(-1.0, Side);
		return;
	}
	SecondsToStuckCheck -= DeltaSeconds;
	if (SecondsToStuckCheck <= 0.0f)
	{
		SecondsToStuckCheck = 3.0f;
		if (FVector::Dist2D(Location, StuckCheckLocation) < 200.0)
		{
			SecondsReversing = 1.5f;
			Side = -Side;
		}
		StuckCheckLocation = Location;
	}

	// As on foot: take the direction closest to the goal that is clear, trying the preferred side first.
	const FVector Ground(0.0, 0.0, Vehicle.GetDriveRules().Radius);
	const FVector Way = FollowRoute(Soldier, Location - Ground, FVector(Destination.X, Destination.Y, 0.0), true, DeltaSeconds).Place;
	const FVector Straight = (Way - Location).GetSafeNormal2D();
	const double LookAhead = FMath::Min(1400.0, FVector::Dist2D(Way, Location));
	const FCollisionShape Ball = FCollisionShape::MakeSphere(static_cast<float>(Vehicle.GetDriveRules().Radius));
	FVector Direction = Straight;
	for (const double Angle : { 0.0, 20.0, -20.0, 40.0, -40.0, 65.0, -65.0, 90.0, -90.0 })
	{
		const FVector Try = Straight.RotateAngleAxis(Angle * Side, FVector::UpVector);
		FHitResult Wall;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PWBotDrive), false, &Vehicle);
		APWCapturePoint::IgnorePassableShields(Soldier.GetWorld(), Soldier.GetFaction(), Params);
		const FVector Lift(0.0, 0.0, 15.0); // Clear of the ground.
		if (!Soldier.GetWorld()->SweepSingleByChannel(Wall, Location + Lift, Location + Lift + Try * LookAhead, FQuat::Identity, ECC_Visibility, Ball, Params))
		{
			Direction = Try;
			break;
		}
	}
	const double Turn = PWVehicleMath::TurnBetween(Yaw, Direction.Rotation().Yaw);
	Rider.SetDrive(FMath::Abs(Turn) < 25.0 ? 1.0 : FMath::Abs(Turn) < 60.0 ? 0.4 : 0.0, FMath::Clamp(Turn / 15.0, -1.0, 1.0));
}

void FPWBotBrain::Fly(APWCharacter& Soldier, APWVehicle& Vehicle, const FVector& Destination, const AActor* Enemy, float DeltaSeconds)
{
	// Over a fight, and above the hills on the way there.
	constexpr double FightHeight = 2800.0;
	constexpr double TravelHeight = 6000.0;
	constexpr double SafeToFight = 2000.0; // Above the towers.
	constexpr double SafeToTravel = 4800.0;
	constexpr double Around = 15000.0;
	constexpr double OrbitRadius = 4500.0;
	constexpr double OrbitDegreesPerSecond = 12.0;
	UPWRiderComponent& Rider = *Soldier.GetRider();
	const FVector Location = Vehicle.GetActorLocation();

	const bool bTravel = FVector::Dist2D(Location, Destination) > Around;
	const double CruiseHeight = bTravel ? TravelHeight : FightHeight;
	const double SafeHeight = bTravel ? SafeToTravel : SafeToFight;

	// Circle the base, and face the enemy when there is one.
	OrbitAngle = FMath::Fmod(OrbitAngle + OrbitDegreesPerSecond * DeltaSeconds, 360.0);
	const FVector Place = FVector(Destination.X, Destination.Y, CruiseHeight) + PWVehicleMath::Direction(OrbitAngle, 0.0) * OrbitRadius;
	const FVector Way = Place - Location;
	const FVector Facing = Enemy ? Enemy->GetActorLocation() - Location : Way;
	FRotator View = Facing.Rotation();
	if (!Enemy)
	{
		View.Pitch = 0.0; // The climb control does the rest.
	}
	AController* Controller = Soldier.GetController();
	Controller->SetControlRotation(FMath::RInterpConstantTo(Controller->GetControlRotation(), View, DeltaSeconds, 120.0f));

	// Climb first: everything dangerous is near the ground.
	const double Distance = Way.Size2D();
	const double Effort = Location.Z < SafeHeight ? 0.0 : FMath::Clamp(Distance / 1500.0, 0.0, 1.0);
	const FVector Local = FRotator(0.0, Vehicle.GetState().Yaw, 0.0).UnrotateVector(Way.GetSafeNormal2D()) * Effort;
	Rider.SetDrive(Local.X, Local.Y);
	Rider.SetClimb(FMath::Clamp((CruiseHeight - Location.Z) / 500.0, -1.0, 1.0));
}

bool FPWBotBrain::FindBasePart(const APWCharacter& Soldier, const APWVehicle& Vehicle, const FVector& Pivot, const FPWGunRules& Rules, FVector& OutPlace) const
{
	constexpr double Range = 7000.0;
	constexpr double AimHeight = 200.0;
	const APWCapturePoint* Base = Goal.Get();
	if (!Base || Rules.VehicleDamage < FPWEnergyState::HeavyDamage || Base->GetState().Holder != PWFaction::Other(Soldier.GetFaction())
		|| !Base->GetEnergy()->IsInUse() || !Base->GetEnergy()->IsPowered() || FVector::Dist2D(Base->GetActorLocation(), Pivot) > Range)
	{
		return false;
	}
	// Whatever part of it is first in the way: a wall, a shield or a building. Cover in between is no use.
	FHitResult Hit;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(PWBotSiege), false, &Vehicle);
	if (!Soldier.GetWorld()->LineTraceSingleByChannel(Hit, Pivot, Base->GetActorLocation() + FVector(0.0, 0.0, AimHeight), ECC_Visibility, Params)
		|| UPWBaseEnergyComponent::FindFor(Hit.GetActor()) != Base->GetEnergy())
	{
		return false;
	}
	OutPlace = Hit.ImpactPoint;
	return true;
}

void FPWBotBrain::FireGun(APWCharacter& Soldier, APWVehicle& Vehicle, const AActor* Enemy, float DeltaSeconds)
{
	UPWRiderComponent& Rider = *Soldier.GetRider();
	const int32 Seat = Rider.GetSeat();
	const FPWGunRules& Rules = Vehicle.GetGun(Seat).Rules;
	const FVector Pivot = Vehicle.GetGunPivot(Seat);
	// With nobody to shoot at, heavy guns wear down the energy of an enemy base.
	FVector BasePart = FVector::ZeroVector;
	const bool bAtBase = !Enemy && FindBasePart(Soldier, Vehicle, Pivot, Rules, BasePart);
	if (!Enemy && !bAtBase)
	{
		Rider.SetTriggerHeld(false);
		Rider.SetAimPoint(Pivot + Vehicle.GetActorForwardVector() * 5000.0);
		return;
	}

	SecondsToNewAim -= DeltaSeconds;
	if (SecondsToNewAim <= 0.0f)
	{
		SecondsToNewAim = FMath::FRandRange(0.6f, 1.2f);
		AimError = FRotator(FMath::FRandRange(-0.8, 0.8), FMath::FRandRange(-1.8, 1.8), 0.0);
	}
	SecondsToBurstChange -= DeltaSeconds;
	if (SecondsToBurstChange <= 0.0f)
	{
		bBurst = !bBurst;
		SecondsToBurstChange = bBurst ? FMath::FRandRange(0.8f, 1.6f) : FMath::FRandRange(0.6f, 1.4f);
	}

	// Aim at where the enemy will be when the shot arrives, and above it by as much as the shot will drop.
	const APWVehicle* EnemyVehicle = Cast<APWVehicle>(Enemy);
	const FVector Now = bAtBase ? BasePart : EnemyVehicle ? EnemyVehicle->GetHullCenter() : Enemy->GetActorLocation();
	const double Flight = FVector::Dist(Now, Pivot) / Rules.Speed;
	FVector At = bAtBase ? Now : Now + Enemy->GetVelocity() * Flight;
	At.Z += 0.5 * Rules.Gravity * Flight * Flight;
	const FVector Line = (At - Pivot).Rotation().Vector().RotateAngleAxis(AimError.Yaw, FVector::UpVector) + FVector(0, 0, FMath::Sin(FMath::DegreesToRadians(AimError.Pitch)));
	Rider.SetAimPoint(Pivot + Line * FVector::Dist(At, Pivot));

	// Hold fire while a friend is in the way or would be caught in the explosion.
	const double Distance = FVector::Dist(At, Pivot);
	const FVector Forward = (At - Pivot).GetSafeNormal();
	const double Blast = Rules.SplashRadius + 50.0;
	bool bFriendInDanger = Distance < Rules.SplashRadius;
	const APWGameState* GameState = Soldier.GetWorld()->GetGameState<APWGameState>();
	const auto IsInDanger = [&](const FVector& Place, double Size)
	{
		const double Along = FVector::DotProduct(Place - Pivot, Forward);
		return FVector::Dist(Place, Now) < Blast + Size
			|| (Along > 0.0 && Along < Distance && FVector::Dist(Place, Pivot + Forward * Along) < Size + 60.0);
	};
	for (TActorIterator<APWCharacter> It(Soldier.GetWorld()); It && GameState && !bFriendInDanger; ++It)
	{
		bFriendInDanger = *It != &Soldier && It->IsAlive() && !It->IsRiding() && !GameState->AreEnemies(Soldier, **It) && IsInDanger(It->GetActorLocation(), 50.0);
	}
	for (TActorIterator<APWVehicle> It(Soldier.GetWorld()); It && !bFriendInDanger; ++It)
	{
		bFriendInDanger = *It != &Vehicle && It->IsAlive() && It->GetFaction() == Soldier.GetFaction() && IsInDanger(It->GetHullCenter(), 300.0);
	}
	Rider.SetTriggerHeld(bBurst && !bFriendInDanger && (bAtBase || !IsBlocked(Soldier, Pivot, Now, Enemy)));
}
