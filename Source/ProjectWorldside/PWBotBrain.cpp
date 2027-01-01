#include "PWBotBrain.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "PWCapturePoint.h"
#include "PWCharacter.h"
#include "PWGameState.h"
#include "PWMovementComponent.h"
#include "PWUseComponent.h"
#include "PWWeaponComponent.h"

namespace
{
	constexpr double SightDistance = 7000.0;
	constexpr float TurnDegreesPerSecond = 270.0f;

	bool CanSee(const APWCharacter& Soldier, const APWCharacter& Other)
	{
		FHitResult Wall;
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(PWBotSight), false, &Soldier);
		return !Soldier.GetWorld()->LineTraceSingleByChannel(Wall, Soldier.GetPawnViewLocation(), Other.GetActorLocation(), ECC_Visibility, Params);
	}
}

void FPWBotBrain::Tick(APWCharacter& Soldier, float DeltaSeconds)
{
	if (!Soldier.GetController() || !Soldier.IsAlive())
	{
		return;
	}
	if (LastSoldier.Get() != &Soldier)
	{
		*this = FPWBotBrain();
		LastSoldier = &Soldier;
		StuckCheckLocation = Soldier.GetActorLocation();
	}

	SecondsToNewGoal -= DeltaSeconds;
	SecondsToThink -= DeltaSeconds;
	if (SecondsToThink <= 0.0f)
	{
		SecondsToThink = FMath::FRandRange(0.25f, 0.45f);
		Think(Soldier);
	}

	const APWCharacter* Enemy = Target.Get();
	if (Enemy && !Enemy->IsAlive())
	{
		Enemy = nullptr;
	}
	const APWCapturePoint* Base = Goal.Get();
	const bool bAtConsole = Base && Soldier.GetUse()->FindPoint() == Base;
	Soldier.GetUse()->SetHeld(bAtConsole);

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

	FVector Destination = Soldier.GetActorLocation();
	if (Base && !bAtConsole)
	{
		// Go to the console if there is something to do there. Otherwise guard the base.
		Destination = Base->GetActorLocation() + (Base->CanUse(Soldier.GetFaction()) ? FVector::ZeroVector : GuardOffset);
	}
	const double Near = Base && Base->CanUse(Soldier.GetFaction()) ? APWCapturePoint::UseRange * 0.7 : 300.0;
	const bool bWalking = FVector::Dist2D(Destination, Soldier.GetActorLocation()) > Near;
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
	Target = FindTarget(Soldier);

	// Keep a goal for a while. Pick another when the time is up, or when this base is safe and there is nothing left to do.
	const EPWFaction Faction = Soldier.GetFaction();
	const APWCapturePoint* Current = Goal.Get();
	const bool bNothingToDo = Current && Current->GetState().Holder == Faction && Current->GetState().Attacker == EPWFaction::None;
	if (Current && !bNothingToDo && SecondsToNewGoal > 0.0f)
	{
		return;
	}
	SecondsToNewGoal = FMath::FRandRange(30.0f, 60.0f);
	GuardOffset = FRotator(0.0, FMath::FRandRange(0.0, 360.0), 0.0).Vector() * 1300.0;
	APWCapturePoint* Best = nullptr;
	double BestScore = TNumericLimits<double>::Max();
	for (TActorIterator<APWCapturePoint> It(Soldier.GetWorld()); It; ++It)
	{
		if (It->CanUse(Faction) || It->GetState().Attacker == Faction)
		{
			// The closest base usually wins. The random part spreads the bots out.
			const double Score = FVector::Dist2D(It->GetActorLocation(), Soldier.GetActorLocation()) * FMath::FRandRange(0.5, 1.5);
			if (Score < BestScore)
			{
				BestScore = Score;
				Best = *It;
			}
		}
	}
	Goal = Best;
}

APWCharacter* FPWBotBrain::FindTarget(const APWCharacter& Soldier)
{
	const APWGameState* GameState = Soldier.GetWorld()->GetGameState<APWGameState>();
	APWCharacter* Nearest = nullptr;
	double NearestSquared = SightDistance * SightDistance;
	for (TActorIterator<APWCharacter> It(Soldier.GetWorld()); It; ++It)
	{
		const double Squared = FVector::DistSquared(It->GetActorLocation(), Soldier.GetActorLocation());
		if (Squared < NearestSquared && It->IsAlive() && GameState && GameState->AreEnemies(Soldier, **It) && CanSee(Soldier, **It))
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

void FPWBotBrain::Shoot(APWCharacter& Soldier, const APWCharacter& Enemy, float DeltaSeconds)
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

	FVector At = Enemy.GetActorLocation();
	if (const double Speed = Soldier.GetWeapon()->GetShotSpeed(); Speed > 0.0)
	{
		At += Enemy.GetVelocity() * (FVector::Dist(At, Soldier.GetActorLocation()) / Speed);
	}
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
		if (*It != &Soldier && It->IsAlive() && !GameState->AreEnemies(Soldier, **It) && Along > 0.0 && Along < Distance
			&& FVector::DistSquared2D(ToFriend, Forward * Along) < FMath::Square(90.0))
		{
			bFriendInTheWay = true;
			break;
		}
	}
	const bool bOnTarget = FVector::DotProduct(Forward, (At - Eye).GetSafeNormal()) > FMath::Cos(FMath::DegreesToRadians(6.0));
	Soldier.GetWeapon()->SetTriggerHeld(bBurst && bOnTarget && !bFriendInTheWay && CanSee(Soldier, Enemy));
}

void FPWBotBrain::Walk(APWCharacter& Soldier, const FVector& Destination, float DeltaSeconds)
{
	const FVector Location = Soldier.GetActorLocation();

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
	for (const double Angle : { 0.0, 30.0, -30.0, 60.0, -60.0, 90.0, 120.0, -90.0, -120.0 })
	{
		const FVector Try = Straight.RotateAngleAxis(Angle * Side, FVector::UpVector);
		FHitResult Wall;
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(PWBotWalk), false, &Soldier);
		if (!Soldier.GetWorld()->SweepSingleByChannel(Wall, Location, Location + Try * LookAhead, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(40.0f), Params))
		{
			Direction = Try;
			break;
		}
	}
	Soldier.AddMovementInput(Direction);
	if (!Target.IsValid() || !Target->IsAlive())
	{
		AimError = FRotator::ZeroRotator;
		SecondsToNewAim = 0.0f;
		Aim(Soldier, Soldier.GetPawnViewLocation() + Direction * 1000.0, DeltaSeconds);
	}
}
