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
#include "Components/CapsuleComponent.h"
#include "PWGameState.h"
#include "PWMovementComponent.h"
#include "PWRiderComponent.h"
#include "PWUseComponent.h"
#include "PWVehicle.h"
#include "PWWeaponComponent.h"

namespace
{
	constexpr double SightDistance = 7000.0;
	constexpr float TurnDegreesPerSecond = 270.0f;
}

bool FPWBotBrain::IsBlocked(const APWCharacter& Soldier, const FVector& From, const FVector& To, const AActor* Ignore)
{
	FHitResult Wall;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PWBotSight), false, &Soldier);
	Params.AddIgnoredActor(Ignore);
	if (Soldier.IsRiding())
	{
		Params.AddIgnoredActor(Soldier.GetRider()->GetVehicle());
	}
	return Soldier.GetWorld()->LineTraceSingleByChannel(Wall, From, To, ECC_Visibility, Params);
}

bool FPWBotBrain::IsTargetAlive(const AActor* Other)
{
	if (const APWVehicle* Vehicle = Cast<APWVehicle>(Other))
	{
		return Vehicle->IsAlive() && Vehicle->HasCrew();
	}
	const APWCharacter* Person = Cast<APWCharacter>(Other);
	return Person && Person->IsAlive() && !Person->IsRiding();
}

void FPWBotBrain::Tick(APWCharacter& Soldier, float DeltaSeconds)
{
	if (!Soldier.GetController() || !Soldier.IsAlive())
	{
		return;
	}
	if (LastSoldier.Get() != &Soldier)
	{
		const bool bKeepLovesVehicles = bLovesVehicles;
		const bool bKeepLovesSupplies = bLovesSupplies;
		*this = FPWBotBrain();
		bLovesVehicles = bKeepLovesVehicles;
		bLovesSupplies = bKeepLovesSupplies;
		bWantsVehicle = bLovesVehicles || bLovesSupplies || FMath::RandBool();
		OrbitAngle = FMath::FRandRange(0.0, 360.0);
		RouteTaste = FMath::Rand();
		LastSoldier = &Soldier;
		StuckCheckLocation = Soldier.GetActorLocation();
	}

	SecondsToNewGoal -= DeltaSeconds;
	SecondsToThink -= DeltaSeconds;
	SecondsOnFoot -= DeltaSeconds;
	if (SecondsToThink <= 0.0f)
	{
		SecondsToThink = FMath::FRandRange(0.25f, 0.45f);
		Think(Soldier);
	}

	if (Soldier.IsRiding())
	{
		TickInVehicle(Soldier, *Soldier.GetRider()->GetVehicle(), DeltaSeconds);
		return;
	}

	SecondsRiding = 0.0f;
	SecondsParked = 0.0f;
	const AActor* Enemy = IsTargetAlive(Target.Get()) ? Target.Get() : nullptr;
	const APWCapturePoint* Base = Goal.Get();
	const FPWUseTarget Usable = Soldier.GetUse()->FindTarget();
	const bool bAtConsole = Base && Usable.Point == Base && Usable.Door == INDEX_NONE && HasWorkAt(*Base, Soldier.GetFaction());
	const bool bAtDoor = !bAtConsole && IsAtLockedDoor(Soldier);
	// Get in with a fresh press of the key, as a person would. At a console, holding it does something else.
	APWVehicle* Vehicle = Ride.Get();
	const bool bAtVehicle = !bAtConsole && !bAtDoor && Vehicle && Soldier.GetRider()->FindVehicle() == Vehicle;
	Soldier.GetUse()->SetHeld(bAtConsole || bAtDoor || (bAtVehicle && !Soldier.GetUse()->IsHeld()));

	if (Enemy)
	{
		Shoot(Soldier, *Enemy, DeltaSeconds);
	}
	else
	{
		Soldier.GetWeapon()->SetTriggerHeld(false);
		if (Soldier.GetWeapon()->GetAmmo() < Soldier.GetWeapon()->GetMagazineSize() / 2)
		{
			Soldier.GetWeapon()->Reload();
		}
	}

	if (bAtDoor)
	{
		Soldier.GetSoldierMovement()->bWantsToSprint = false;
		return; // Stand still until it gives way.
	}
	const FVector Feet = GetFeet(Soldier);
	FVector Destination = Feet;
	const bool bToConsole = Base && HasWorkAt(*Base, Soldier.GetFaction());
	if (Base && !bAtConsole)
	{
		// Go to the console if there is something to do there. Otherwise guard it.
		Destination = bToConsole ? Base->GetConsoleLocation() : GuardPlace;
	}
	if (Vehicle && !bAtConsole)
	{
		Destination = Vehicle->GetActorLocation() - FVector(0.0, 0.0, Vehicle->GetDriveRules().Radius);
	}
	const double Near = Vehicle ? 100.0 : bToConsole ? APWCapturePoint::UseRange * 0.7 : 120.0;
	const bool bOtherFloor = !Vehicle && FMath::Abs(Destination.Z - Feet.Z) > 150.0;
	const bool bWalking = bOtherFloor || FVector::Dist2D(Destination, Feet) > Near;
	Soldier.GetSoldierMovement()->bWantsToSprint = bWalking && !Enemy;
	if (bWalking)
	{
		Walk(Soldier, Destination, DeltaSeconds);
	}
	else if (Enemy && !bAtConsole)
	{
		Soldier.AddMovementInput(Soldier.GetActorRightVector(), Side);
	}
}

void FPWBotBrain::Think(APWCharacter& Soldier)
{
	Target = FindTarget(Soldier, Soldier.IsRiding() ? SightDistance * 2.0 : SightDistance);
	Ride = Soldier.IsRiding() || SecondsOnFoot > 0.0f ? nullptr : ChooseVehicle(Soldier);
	ChooseGoal(Soldier);
}

void FPWBotBrain::ChooseGoal(const APWCharacter& Soldier)
{
	// Keep a goal for a while. Pick another when the time is up, or when this base is safe and there is nothing left to do.
	const EPWFaction Faction = Soldier.GetFaction();
	const APWCapturePoint* Current = Goal.Get();
	const bool bNothingToDo = Current && !HasWorkAt(*Current, Faction) && Current->GetState().Holder == Faction && Current->GetState().Attacker == EPWFaction::None;
	if (Current && !bNothingToDo && SecondsToNewGoal > 0.0f)
	{
		return;
	}
	APWCapturePoint* Best = nullptr;
	double BestScore = TNumericLimits<double>::Max();
	for (TActorIterator<APWCapturePoint> It(Soldier.GetWorld()); It; ++It)
	{
		const bool bOwnAttack = It->GetState().Attacker == Faction;
		if (It->IsGoalFor(Faction) || bOwnAttack || HasWorkAt(**It, Faction))
		{
			// The closest base usually wins. The random part spreads the bots out, but an attack needs them to stay together.
			double Share = bOwnAttack || *It == Current ? 0.5 : 1.0;
			if (It->IsMainBase() && It->GetState().Holder != Faction)
			{
				// Main bases win the war, and one soldier can't take one. So go where others of this side wait inside for help.
				const int32 Friends = It->CountInside(Faction);
				const bool bNeedsHelp = (Friends > 0 || bOwnAttack) && Friends <= It->GetAttackersNeeded();
				Share *= bNeedsHelp ? 0.3 : 0.6;
			}
			const double Score = FVector::Dist2D(It->GetActorLocation(), Soldier.GetActorLocation()) * FMath::FRandRange(0.5, 1.5) * Share;
			if (Score < BestScore)
			{
				BestScore = Score;
				Best = *It;
			}
		}
	}
	Goal = Best;
	SecondsToNewGoal = FMath::FRandRange(30.0f, 60.0f);
	if (!Best)
	{
		return;
	}
	// Give it time to get there first. Otherwise it would turn round half way.
	constexpr double RunningSpeed = 600.0;
	SecondsToNewGoal += static_cast<float>(FVector::Dist2D(Best->GetActorLocation(), Soldier.GetActorLocation()) / RunningSpeed);
	// Somewhere in or near the control room.
	constexpr double GuardRange = 1500.0;
	const FVector Console = Best->GetConsoleLocation();
	GuardPlace = Console;
	int32 Places = 0;
	for (const FPWRouteMap::FNode& Node : APWBattlefield::GetRoutes().GetNodes())
	{
		if (Node.Site == Best->GetIndex() && !Node.bOutside && FMath::Abs(Node.Place.Z - Console.Z) < 50.0
			&& FVector::Dist2D(Node.Place, Console) < GuardRange && FMath::RandHelper(++Places) == 0)
		{
			GuardPlace = Node.Place;
		}
	}
}

bool FPWBotBrain::HasWorkAt(const APWCapturePoint& Base, EPWFaction Faction)
{
	return Base.CanUse(Faction) || (APWCapturePoint::DoBotsRebuild() && Base.CanRebuild(Faction));
}

FVector FPWBotBrain::GetFeet(const APWCharacter& Soldier)
{
	return Soldier.GetActorLocation() - FVector(0.0, 0.0, Soldier.GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
}

bool FPWBotBrain::IsAtLockedDoor(const APWCharacter& Soldier) const
{
	if (Route.Num() == 0 || Route[0].Door == INDEX_NONE)
	{
		return false;
	}
	const FPWUseTarget Usable = Soldier.GetUse()->FindTarget();
	return Usable.Point && Usable.Point->GetIndex() == Route[0].Site && Usable.Door == Route[0].Door
		&& Usable.Point->IsDoorLockedTo(Usable.Door, Soldier.GetFaction());
}

FPWRouteStep FPWBotBrain::FollowRoute(const APWCharacter& Soldier, const FVector& Feet, const FVector& Destination, bool bVehicle, float DeltaSeconds)
{
	constexpr double SamePlace = 200.0;
	constexpr double SameFloor = 120.0;
	SecondsToNewRoute -= DeltaSeconds;
	if (Route.Num() == 0 || SecondsToNewRoute <= 0.0f || bVehicle != bRouteForVehicle || FVector::DistSquared(Destination, RouteEnd) > SamePlace * SamePlace)
	{
		SecondsToNewRoute = FMath::FRandRange(3.0f, 5.0f);
		RouteEnd = Destination;
		bRouteForVehicle = bVehicle;
		const TArray<APWCapturePoint*> Points = APWCapturePoint::GetAll(Soldier.GetWorld());
		const EPWFaction Faction = Soldier.GetFaction();
		FPWTraveller Traveller;
		Traveller.bVehicle = bVehicle;
		Traveller.Seed = RouteTaste;
		Traveller.DoorCost = [&Points, Faction](int32 Site, int32 Door)
		{
			constexpr double Hacking = 3500.0; // As far as someone runs in that time.
			return Points.IsValidIndex(Site) && Points[Site]->IsDoorLockedTo(Door, Faction) ? Hacking : 0.0;
		};
		Traveller.PassesShields = [&Points, Faction](int32 Site)
		{
			return !Points.IsValidIndex(Site) || Points[Site]->PassesShields(Faction);
		};
		if (!APWBattlefield::GetRoutes().Find(Feet, Destination, Traveller, Route))
		{
			FPWRouteStep Straight;
			Straight.Place = Destination;
			Route.Add(Straight);
		}
	}
	while (Route.Num() > 1)
	{
		const double Close = bVehicle ? 350.0 : Route[0].bInside ? 80.0 : 200.0;
		if (FMath::Abs(Route[0].Place.Z - Feet.Z) > SameFloor || FVector::DistSquared2D(Route[0].Place, Feet) > Close * Close)
		{
			break;
		}
		Route.RemoveAt(0);
	}
	return Route[0];
}

AActor* FPWBotBrain::FindTarget(const APWCharacter& Soldier, double Distance)
{
	const APWGameState* GameState = Soldier.GetWorld()->GetGameState<APWGameState>();
	AActor* Nearest = nullptr;
	double NearestSquared = Distance * Distance;
	// From inside a vehicle, look from its roof.
	const FVector Eye = Soldier.IsRiding()
		? Soldier.GetRider()->GetVehicle()->GetHullCenter() + FVector(0, 0, Soldier.GetRider()->GetVehicle()->GetHullHalfSize().Z)
		: Soldier.GetPawnViewLocation();
	for (TActorIterator<APWCharacter> It(Soldier.GetWorld()); It; ++It)
	{
		const double Squared = FVector::DistSquared(It->GetActorLocation(), Soldier.GetActorLocation());
		if (Squared < NearestSquared && It->IsAlive() && !It->IsRiding() && GameState && GameState->AreEnemies(Soldier, **It)
			&& !IsBlocked(Soldier, Eye, It->GetActorLocation(), *It))
		{
			NearestSquared = Squared;
			Nearest = *It;
		}
	}
	// A rifle does little to a vehicle, so soldiers on foot prefer other soldiers. Crews prefer vehicles.
	constexpr double OnFoot = 2.0;
	constexpr double InVehicle = 0.6;
	const double Reluctance = FMath::Square(Soldier.IsRiding() ? InVehicle : OnFoot);
	for (TActorIterator<APWVehicle> It(Soldier.GetWorld()); It; ++It)
	{
		const double Squared = FVector::DistSquared(It->GetHullCenter(), Soldier.GetActorLocation()) * Reluctance;
		if (Squared < NearestSquared && GameState && GameState->AreEnemies(Soldier, **It) && !IsBlocked(Soldier, Eye, It->GetHullCenter(), *It))
		{
			NearestSquared = Squared;
			Nearest = *It;
		}
	}
	return Nearest;
}

void FPWBotBrain::Aim(APWCharacter& Soldier, const FVector& At, float DeltaSeconds) const
{
	AController* Controller = Soldier.GetController();
	const FRotator Wanted = (At - Soldier.GetPawnViewLocation()).Rotation() + AimError;
	Controller->SetControlRotation(FMath::RInterpConstantTo(Controller->GetControlRotation(), Wanted, DeltaSeconds, TurnDegreesPerSecond));
}

void FPWBotBrain::Shoot(APWCharacter& Soldier, const AActor& Enemy, float DeltaSeconds)
{
	SecondsToNewAim -= DeltaSeconds;
	if (SecondsToNewAim <= 0.0f)
	{
		SecondsToNewAim = FMath::FRandRange(0.5f, 1.0f);
		AimError = FRotator(FMath::FRandRange(-1.2, 1.2), FMath::FRandRange(-2.2, 2.2), 0.0);
	}
	SecondsToNewSide -= DeltaSeconds;
	if (SecondsToNewSide <= 0.0f)
	{
		SecondsToNewSide = FMath::FRandRange(0.8f, 2.0f);
		Side = FMath::RandBool() ? 1.0 : -1.0;
	}
	SecondsToBurstChange -= DeltaSeconds;
	if (SecondsToBurstChange <= 0.0f)
	{
		bBurst = !bBurst;
		SecondsToBurstChange = bBurst ? FMath::FRandRange(0.4f, 0.9f) : FMath::FRandRange(0.5f, 1.2f);
	}

	const FVector At = Soldier.GetWeapon()->GetAimPoint(Enemy);
	Aim(Soldier, At, DeltaSeconds);

	// Don't shoot through friends: friendly fire does full damage.
	const FVector Eye = Soldier.GetPawnViewLocation();
	const FVector Forward = Soldier.GetController()->GetControlRotation().Vector();
	const double Distance = FVector::Dist(Eye, At);
	bool bFriendInTheWay = false;
	const APWGameState* GameState = Soldier.GetWorld()->GetGameState<APWGameState>();
	for (TActorIterator<APWCharacter> It(Soldier.GetWorld()); It && GameState; ++It)
	{
		const FVector ToFriend = It->GetActorLocation() - Eye;
		const double Along = FVector::DotProduct(ToFriend, Forward);
		if (*It != &Soldier && It->IsAlive() && !It->IsRiding() && !GameState->AreEnemies(Soldier, **It) && Along > 0.0 && Along < Distance
			&& FVector::DistSquared2D(ToFriend, Forward * Along) < FMath::Square(90.0))
		{
			bFriendInTheWay = true;
			break;
		}
	}
	const bool bOnTarget = FVector::DotProduct(Forward, (At - Eye).GetSafeNormal()) > FMath::Cos(FMath::DegreesToRadians(6.0));
	Soldier.GetWeapon()->SetTriggerHeld(bBurst && bOnTarget && !bFriendInTheWay && !IsBlocked(Soldier, Eye, Enemy.GetActorLocation(), &Enemy));
}

void FPWBotBrain::Walk(APWCharacter& Soldier, const FVector& FinalDestination, float DeltaSeconds)
{
	const FVector Location = Soldier.GetActorLocation();
	const FPWRouteStep Step = FollowRoute(Soldier, GetFeet(Soldier), FinalDestination, false, DeltaSeconds);
	const FVector Destination = Step.Place;
	const bool bInside = APWBattlefield::GetRoutes().FindSite(Location) != INDEX_NONE;

	// Someone who has hardly moved is caught on something. Jump, and try the other way round.
	bool bJump = false;
	SecondsToStuckCheck -= DeltaSeconds;
	if (SecondsToStuckCheck <= 0.0f)
	{
		SecondsToStuckCheck = 1.0f;
		if (FVector::Dist2D(Location, StuckCheckLocation) < 60.0)
		{
			bJump = true;
			Side = -Side;
			SecondsAside = bInside ? 0.5f : 0.0f;
		}
		StuckCheckLocation = Location;
	}
	if (bJump)
	{
		Soldier.Jump();
	}
	else
	{
		Soldier.StopJumping();
	}

	// Take the direction closest to the goal that is clear for the next few metres, trying the preferred side first.
	const FVector Straight = (Destination - Location).GetSafeNormal2D();
	const double LookAhead = FMath::Min(350.0, FVector::Dist2D(Destination, Location));
	FVector Direction = Straight;
	SecondsAside -= DeltaSeconds;
	if (bInside)
	{
		// The route is clear of walls, so only other soldiers can be in the way.
		if (SecondsAside > 0.0f)
		{
			Direction = Straight.RotateAngleAxis(70.0 * Side, FVector::UpVector);
		}
		WalkTowards(Soldier, Direction, DeltaSeconds);
		return;
	}
	for (const double Angle : { 0.0, 30.0, -30.0, 60.0, -60.0, 90.0, 120.0, -90.0, -120.0 })
	{
		const FVector Try = Straight.RotateAngleAxis(Angle * Side, FVector::UpVector);
		FHitResult Wall;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PWBotWalk), false, &Soldier);
		APWCapturePoint::IgnorePassableShields(Soldier.GetWorld(), Soldier.GetFaction(), Params);
		if (Ride.IsValid())
		{
			Params.AddIgnoredActor(Ride.Get()); // Walk right up to it.
		}
		if (!Soldier.GetWorld()->SweepSingleByChannel(Wall, Location, Location + Try * LookAhead, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(40.0f), Params))
		{
			Direction = Try;
			break;
		}
	}
	WalkTowards(Soldier, Direction, DeltaSeconds);
}

void FPWBotBrain::WalkTowards(APWCharacter& Soldier, const FVector& Direction, float DeltaSeconds)
{
	Soldier.AddMovementInput(Direction);
	if (!IsTargetAlive(Target.Get()))
	{
		AimError = FRotator::ZeroRotator;
		SecondsToNewAim = 0.0f;
		Aim(Soldier, Soldier.GetPawnViewLocation() + Direction * 1000.0, DeltaSeconds);
	}
}
