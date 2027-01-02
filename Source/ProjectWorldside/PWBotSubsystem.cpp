#include "PWBotSubsystem.h"
#include "CollisionQueryParams.h"
#include "Engine/GameInstance.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "Camera/CameraActor.h"
#include "EngineUtils.h"
#include "DynamicRHI.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PWBattlefield.h"
#include "PWCharacter.h"
#include "PWPlayerController.h"
#include "PWWeaponComponent.h"
#include "ProjectWorldside.h"
#include "RenderTimer.h"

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
	bFrameTimes = FParse::Param(FCommandLine::Get(), TEXT("PWBotFrameTimes"));
	bPhotos = FParse::Param(FCommandLine::Get(), TEXT("PWBotPhotos"));
	bTour = FParse::Param(FCommandLine::Get(), TEXT("PWBotTour"));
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
	if (bFrameTimes)
	{
		AddFrameTimes();
	}
	SecondsToNextPhoto -= DeltaSeconds;
	if ((bPhotos || bTour) && Player && SecondsToNextPhoto <= 0.0f)
	{
		SecondsToNextPhoto = 5.0f;
		Player->ConsoleCommand(bTour ? TEXT("Shot") : TEXT("Shot showui"));
	}
	if (bTour && Player)
	{
		Tour(*Player, DeltaSeconds);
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
		if (bFrameTimes)
		{
			LogFrameTimes();
		}
		const double Metres = DistanceMoved / 100.0;
		Finish(Metres > 2.0, FString::Printf(TEXT("played %.0f seconds, moved %.0f metres and landed %d hits at %.0f frames a second"),
			SecondsPlaying, Metres, Player ? Player->GetHitsLanded() : 0, FramesPlaying / SecondsPlaying));
	}
	return true;
}

void UPWBotSubsystem::Tour(APWPlayerController& Player, float DeltaSeconds)
{
	struct FView
	{
		int32 Site;
		FVector From;
		FRotator Look;
	};
	// Sites: 0 is the Compact's gate, 1 a tower, 3 the Crossing and 6 the Brood's gate. Places are from the middle of the site.
	static const FView Views[] = {
		{ 3, FVector(-7500, -6500, 3500), FRotator(-22, 41, 0) },   // A main base from above
		{ 0, FVector(-6500, 900, 250), FRotator(0, -5, 0) },        // A vehicle gate with its shield
		{ 0, FVector(-2900, -5500, 170), FRotator(0, 65, 0) },      // An outside door
		{ 0, FVector(-3600, 4250, 170), FRotator(0, 0, 0) },        // The outer corridor
		{ 0, FVector(-1200, 3900, 170), FRotator(0, 180, 0) },      // A room between the corridors
		{ 0, FVector(-1800, 2600, 170), FRotator(0, -45, 0) },      // The courtyard and the main door
		{ 0, FVector(-1200, -450, 170), FRotator(0, 20, 0) },       // The entrance hall
		{ 0, FVector(-1125, -500, 170), FRotator(10, -90, 0) },     // The stairs up
		{ 0, FVector(-900, 80, 570), FRotator(-5, -42, 0) },        // The control room
		{ 0, FVector(-300, -850, -230), FRotator(0, 0, 0) },        // The basement
		{ 0, FVector(700, -560, -230), FRotator(0, -65, 0) },       // A spawn room
		{ 6, FVector(-7500, 6500, 3500), FRotator(-22, -41, 0) },   // The hive from above
		{ 6, FVector(-5500, -2900, 250), FRotator(0, 12, 0) },      // Its vehicle gate
		{ 6, FVector(0, 3760, 170), FRotator(0, -160, 0) },         // Its tunnel, from the north door
		{ 6, FVector(-3650, 144, 170), FRotator(-5, 180, 0) },      // An egg chamber
		{ 6, FVector(-1500, 1900, 170), FRotator(0, -35, 0) },      // The door of its main building
		{ 6, FVector(0, 1000, 170), FRotator(-10, -90, 0) },        // The hall and the pit
		{ 6, FVector(-650, 900, 570), FRotator(-15, -50, 0) },      // The control room above the pit
		{ 6, FVector(0, -850, -230), FRotator(5, 90, 0) },          // The foot of the pit
		{ 6, FVector(480, -720, -230), FRotator(0, -3, 0) },        // A spawn chamber
		{ 4, FVector(-1500, -2800, 500), FRotator(3, 60, 0) },      // A spire, the Brood's tower
		{ 4, FVector(-430, -560, 170), FRotator(0, 50, 0) },        // Its ground floor
		{ 4, FVector(480, -440, 1370), FRotator(-5, 155, 0) },      // Its control room
		{ 1, FVector(-1500, -2600, 500), FRotator(3, 58, 0) },      // A tower
		{ 1, FVector(-500, -525, 170), FRotator(5, 0, 0) },         // Its ground floor
		{ 1, FVector(525, -560, 170), FRotator(12, 90, 0) },        // Its stairs
		{ 1, FVector(-525, -525, 970), FRotator(0, 20, 0) },        // Its spawn floor
		{ 1, FVector(-500, -450, 1370), FRotator(-5, 40, 0) },      // Its control room
	};
	constexpr float SecondsForEach = 4.0f;
	SecondsAtStop -= DeltaSeconds;
	if (SecondsAtStop <= 0.0f)
	{
		SecondsAtStop = SecondsForEach;
		++TourStop;
		SecondsToNextPhoto = SecondsForEach - 1.0f; // The picture needs a moment to settle.
		if (TourStop >= UE_ARRAY_COUNT(Views))
		{
			Finish(true, TEXT("saw every room"));
			return;
		}
	}
	const FView& View = Views[TourStop];
	const FPWSite Site = APWBattlefield::GetSites()[View.Site];
	const FRotator Look = View.Look + FRotator(0.0, Site.bTurned ? 180.0 : 0.0, 0.0);
	if (!TourCamera.IsValid())
	{
		TourCamera = Player.GetWorld()->SpawnActor<ACameraActor>();
	}
	TourCamera->SetActorLocationAndRotation(Site.ToWorld(View.From), Look);
	Player.SetViewTarget(TourCamera.Get()); // Every frame, because a respawn takes the camera back.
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

void UPWBotSubsystem::AddFrameTimes()
{
	constexpr float SecondsToSkip = 25.0f; // Shaders and the first look at everyone.
	if (SecondsPlaying > SecondsToSkip)
	{
		FrameMs.Add(static_cast<float>(FApp::GetDeltaTime() * 1000.0));
		GameMs += FPlatformTime::ToMilliseconds(GGameThreadTime);
		RenderMs += FPlatformTime::ToMilliseconds(GRenderThreadTime);
		GpuMs += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
	}
}

void UPWBotSubsystem::LogFrameTimes()
{
	if (FrameMs.IsEmpty())
	{
		return;
	}
	int32 Soldiers = 0;
	for (TActorIterator<APWCharacter> It(GetGameInstance()->GetWorld()); It; ++It)
	{
		++Soldiers;
	}
	double Total = 0.0;
	for (const float Ms : FrameMs)
	{
		Total += Ms;
	}
	FrameMs.Sort();
	const double Frames = FrameMs.Num();
	UE_LOG(LogWorldside, Display, TEXT("DRAW: seen=%d fps=%.0f frame50=%.1f frame95=%.1f frame99=%.1f game=%.1f render=%.1f gpu=%.1f"),
		Soldiers, Frames * 1000.0 / Total, FrameMs[FrameMs.Num() / 2], FrameMs[FrameMs.Num() * 95 / 100], FrameMs[FrameMs.Num() * 99 / 100],
		GameMs / Frames, RenderMs / Frames, GpuMs / Frames);
}

void UPWBotSubsystem::Finish(bool bPassed, const FString& Reason)
{
	bFinished = true;
	UE_LOG(LogWorldside, Display, TEXT("BOT RESULT: %s (%s)"), bPassed ? TEXT("PASS") : TEXT("FAIL"), *Reason);
	FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
}
