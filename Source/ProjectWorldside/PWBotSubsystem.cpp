#include "PWBotSubsystem.h"
#include "CollisionQueryParams.h"
#include "Engine/GameInstance.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PWCharacter.h"
#include "PWPlayerController.h"
#include "PWWeaponComponent.h"
#include "ProjectWorldside.h"

bool UPWBotSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return !IsRunningDedicatedServer() && FParse::Param(FCommandLine::Get(), TEXT("PWBot"));
}

void UPWBotSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	FParse::Value(FCommandLine::Get(), TEXT("PWBotSeconds="), PlaySeconds);
	FParse::Value(FCommandLine::Get(), TEXT("PWBotTimeout="), JoinTimeout);
	bFight = FParse::Param(FCommandLine::Get(), TEXT("PWBotFight"));
	Brain.bLovesVehicles = FParse::Param(FCommandLine::Get(), TEXT("PWBotVehicles"));
	Brain.bLovesSupplies = FParse::Param(FCommandLine::Get(), TEXT("PWBotSupply"));
	bCapture = Brain.bLovesVehicles || Brain.bLovesSupplies || FParse::Param(FCommandLine::Get(), TEXT("PWBotCapture"));
	bEasy = FParse::Param(FCommandLine::Get(), TEXT("PWBotEasy"));
	bPhotos = FParse::Param(FCommandLine::Get(), TEXT("PWBotPhotos"));
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UPWBotSubsystem::Tick));
	UE_LOG(LogWorldside, Display, TEXT("BOT STARTED"));
}

void UPWBotSubsystem::Deinitialize()
{
	FTSTicker::RemoveTicker(TickHandle);
	Super::Deinitialize();
}

bool UPWBotSubsystem::Tick(float DeltaSeconds)
{
	if (bFinished)
	{
		return false;
	}

	// Only a connected client counts. Before it connects, and after it loses the server,
	// the client sits in a local copy of the default map.
	const UWorld* World = GetGameInstance()->GetWorld();
	const bool bConnected = World && World->GetNetMode() == NM_Client;
	APWPlayerController* Player = bConnected ? Cast<APWPlayerController>(GetGameInstance()->GetFirstLocalPlayerController()) : nullptr;
	APWCharacter* Soldier = Player ? Player->GetPawn<APWCharacter>() : nullptr;

	if (!bJoined)
	{
		SecondsWaiting += DeltaSeconds;
		if (Soldier)
		{
			bJoined = true;
			UE_LOG(LogWorldside, Display, TEXT("BOT JOINED after %.1f seconds"), SecondsWaiting);
		}
		else if (SecondsWaiting > JoinTimeout)
		{
			Finish(false, TEXT("never got a soldier on the server"));
		}
		return true;
	}

	if (!bConnected)
	{
		Finish(false, TEXT("lost the connection to the server"));
		return true;
	}

	SecondsPlaying += DeltaSeconds;
	++FramesPlaying;
	SecondsToNextPhoto -= DeltaSeconds;
	if (bPhotos && Player && SecondsToNextPhoto <= 0.0f)
	{
		SecondsToNextPhoto = 5.0f;
		Player->ConsoleCommand(TEXT("Shot showui"));
	}
	if (Soldier && Soldier->GetActorLocation().Z < -500.0)
	{
		Finish(false, TEXT("fell through the floor"));
		return true;
	}
	if (Soldier && Soldier->IsAlive())
	{
		TrackDistance(*Soldier);
		if (bCapture)
		{
			Brain.Tick(*Soldier, DeltaSeconds);
		}
		else if (bFight)
		{
			Fight(*Soldier, DeltaSeconds);
		}
		else
		{
			Wander(*Soldier, DeltaSeconds);
		}
	}

	if (PlaySeconds > 0.0f && SecondsPlaying >= PlaySeconds)
	{
		const double Metres = DistanceMoved / 100.0;
		Finish(Metres > 2.0, FString::Printf(TEXT("played %.0f seconds, moved %.0f metres and landed %d hits at %.0f frames a second"),
			SecondsPlaying, Metres, Player ? Player->GetHitsLanded() : 0, FramesPlaying / SecondsPlaying));
	}
	return true;
}

void UPWBotSubsystem::TrackDistance(const APWCharacter& Soldier)
{
	// A respawn is a new soldier somewhere else, which is not movement.
	if (LastSoldier.Get() == &Soldier)
	{
		DistanceMoved += FVector::Dist2D(Soldier.GetActorLocation(), LastLocation);
	}
	LastSoldier = &Soldier;
	LastLocation = Soldier.GetActorLocation();
}

void UPWBotSubsystem::Wander(APWCharacter& Soldier, float DeltaSeconds)
{
	SecondsToNextTurn -= DeltaSeconds;
	if (SecondsToNextTurn <= 0.0f)
	{
		SecondsToNextTurn = FMath::FRandRange(1.0f, 3.0f);
		if (AController* Controller = Soldier.GetController())
		{
			Controller->SetControlRotation(FRotator(0.0, FMath::FRandRange(0.0, 360.0), 0.0));
		}
		Soldier.Jump();
	}
	else
	{
		Soldier.StopJumping();
	}
	Soldier.AddMovementInput(Soldier.GetActorForwardVector());
}

APWCharacter* UPWBotSubsystem::FindNearestTarget(const APWCharacter& Soldier)
{
	APWCharacter* Nearest = nullptr;
	double NearestSquared = TNumericLimits<double>::Max();
	for (TActorIterator<APWCharacter> It(Soldier.GetWorld()); It; ++It)
	{
		const double Squared = FVector::DistSquared(It->GetActorLocation(), Soldier.GetActorLocation());
		if (*It != &Soldier && It->IsAlive() && Squared < NearestSquared)
		{
			NearestSquared = Squared;
			Nearest = *It;
		}
	}
	return Nearest;
}

void UPWBotSubsystem::Fight(APWCharacter& Soldier, float DeltaSeconds)
{
	UPWWeaponComponent* Weapon = Soldier.GetWeapon();
	const APWCharacter* Target = FindNearestTarget(Soldier);
	AController* Controller = Soldier.GetController();
	if (!Target || !Controller)
	{
		Weapon->SetTriggerHeld(false);
		Wander(Soldier, DeltaSeconds);
		return;
	}

	constexpr double FiringDistance = 8000.0;
	const FVector Eye = Soldier.GetPawnViewLocation();
	const FVector Aim = Target->GetActorLocation();
	constexpr float BurstSeconds = 0.5f;
	SecondsToNextBurst -= DeltaSeconds;
	if (bEasy && SecondsToNextBurst <= 0.0f)
	{
		SecondsToNextBurst = FMath::FRandRange(1.5f, 2.5f);
		AimError = FRotator(FMath::FRandRange(-1.5, 1.5), FMath::FRandRange(-2.5, 2.5), 0.0);
	}
	Controller->SetControlRotation((Weapon->GetAimPoint(*Target) - Eye).Rotation() + AimError);

	FHitResult Wall;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(PWBotSight), false, &Soldier);
	const bool bBlocked = Soldier.GetWorld()->LineTraceSingleByChannel(Wall, Eye, Aim, ECC_Visibility, Params);
	const bool bShoot = !bBlocked && FVector::Dist(Eye, Aim) < FiringDistance;
	Weapon->SetTriggerHeld(bShoot && (!bEasy || SecondsToNextBurst < BurstSeconds));

	// Step to a random side while shooting, so that the server's check for lag gets a real test, and while something
	// is in the way. If two bots always stepped the same way, they could circle the same cover for ever.
	SecondsToNextSide -= DeltaSeconds;
	if (SecondsToNextSide <= 0.0f)
	{
		SecondsToNextSide = FMath::FRandRange(0.8f, 2.0f);
		Side = FMath::RandBool() ? 1.0 : -1.0;
	}
	if (bShoot || bBlocked)
	{
		Soldier.AddMovementInput(Soldier.GetActorRightVector(), Side);
	}
	if (!bShoot)
	{
		Soldier.AddMovementInput(Soldier.GetActorForwardVector());
	}
}

void UPWBotSubsystem::Finish(bool bPassed, const FString& Reason)
{
	bFinished = true;
	UE_LOG(LogWorldside, Display, TEXT("BOT RESULT: %s (%s)"), bPassed ? TEXT("PASS") : TEXT("FAIL"), *Reason);
	FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
}
