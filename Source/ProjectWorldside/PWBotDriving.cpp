#include "PWBotBrain.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "PWBattlefield.h"
#include "PWCapturePoint.h"
#include "PWCharacter.h"
#include "PWGameState.h"
#include "PWRiderComponent.h"
#include "PWUseComponent.h"
#include "PWVehicle.h"

// How bots use vehicles. They press the same controls as a person, as on foot.

APWVehicle* FPWBotBrain::ChooseVehicle(const APWCharacter& Soldier) const
{
	constexpr double WalkToEmpty = 9000.0;
	constexpr double WalkToCrewed = 2500.0;
	constexpr double SlowEnough = 300.0;
	APWVehicle* Best = nullptr;
	double BestDistance = TNumericLimits<double>::Max();
	for (TActorIterator<APWVehicle> It(Soldier.GetWorld()); It; ++It)
	{
		if (!It->IsAlive() || It->GetFaction() != Soldier.GetFaction() || It->FindFreeSeat() == INDEX_NONE)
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
		else if (bWantsVehicle && Distance < WalkToEmpty)
		{
			// Leave one of each kind for people, unless this is a test.
			bWorthIt = bLovesVehicles;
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

void FPWBotBrain::TickInVehicle(APWCharacter& Soldier, APWVehicle& Vehicle, float DeltaSeconds)
{
	UPWRiderComponent& Rider = *Soldier.GetRider();
	const AActor* Enemy = IsTargetAlive(Target.Get()) ? Target.Get() : nullptr;

	// A gunner whose driver has gone waits a while, since a person may have got out to take a base. Then it takes the wheel.
	const bool bDriverless = Rider.GetSeat() != 0 && !Vehicle.IsSeatTaken(0);
	SecondsAlone = bDriverless ? SecondsAlone + DeltaSeconds : 0.0f;
	constexpr float TestRide = 30.0f;
	SecondsRiding += DeltaSeconds;
	const bool bEndTest = bLovesVehicles && SecondsRiding > TestRide && !Vehicle.Flies();
	// Each try is a fresh press of the key.
	Soldier.GetUse()->SetHeld((bEndTest || SecondsAlone > 20.0f) && !Soldier.GetUse()->IsHeld());
	SecondsOnFoot = 10.0f;
	if (SecondsAlone > 15.0f && SecondsAlone - DeltaSeconds <= 15.0f)
	{
		Rider.SwapSeat();
	}

	if (Rider.GetSeat() == 0)
	{
		const APWCapturePoint* Base = Goal.Get();
		const FVector Destination = Base ? Base->GetActorLocation() : Vehicle.GetActorLocation();
		if (Vehicle.Flies())
		{
			Fly(Soldier, Vehicle, Destination, Enemy, DeltaSeconds);
		}
		else
		{
			DriveOnGround(Soldier, Vehicle, Destination, DeltaSeconds);
		}
	}
	FireGun(Soldier, Vehicle, Enemy, DeltaSeconds);
}

void FPWBotBrain::DriveOnGround(APWCharacter& Soldier, APWVehicle& Vehicle, const FVector& Destination, float DeltaSeconds)
{
	constexpr double CloseEnough = 2600.0; // Support the base from outside its walls.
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
	const FVector Way = APWBattlefield::FindWay(Location, Destination);
	const FVector Straight = (Way - Location).GetSafeNormal2D();
	const double LookAhead = FMath::Min(1400.0, FVector::Dist2D(Way, Location));
	const FCollisionShape Ball = FCollisionShape::MakeSphere(static_cast<float>(Vehicle.GetDriveRules().Radius));
	FVector Direction = Straight;
	for (const double Angle : { 0.0, 20.0, -20.0, 40.0, -40.0, 65.0, -65.0, 90.0, -90.0 })
	{
		const FVector Try = Straight.RotateAngleAxis(Angle * Side, FVector::UpVector);
		FHitResult Wall;
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(PWBotDrive), false, &Vehicle);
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
	constexpr double CruiseHeight = 2800.0; // Well above the tallest block.
	constexpr double SafeHeight = 1300.0;
	constexpr double OrbitRadius = 4500.0;
	constexpr double OrbitDegreesPerSecond = 12.0;
	UPWRiderComponent& Rider = *Soldier.GetRider();
	const FVector Location = Vehicle.GetActorLocation();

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

void FPWBotBrain::FireGun(APWCharacter& Soldier, APWVehicle& Vehicle, const AActor* Enemy, float DeltaSeconds)
{
	UPWRiderComponent& Rider = *Soldier.GetRider();
	const int32 Seat = Rider.GetSeat();
	const FPWGunRules& Rules = Vehicle.GetGun(Seat).Rules;
	const FVector Pivot = Vehicle.GetGunPivot(Seat);
	if (!Enemy)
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
	const FVector Now = EnemyVehicle ? EnemyVehicle->GetHullCenter() : Enemy->GetActorLocation();
	const double Flight = FVector::Dist(Now, Pivot) / Rules.Speed;
	FVector At = Now + Enemy->GetVelocity() * Flight;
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
	Rider.SetTriggerHeld(bBurst && !bFriendInDanger && !IsBlocked(Soldier, Pivot, Now, Enemy));
}
