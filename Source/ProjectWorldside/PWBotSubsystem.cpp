#include "PWBotSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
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
	const APlayerController* Player = bConnected ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr;
	APawn* Pawn = Player ? Player->GetPawn<APawn>() : nullptr;

	if (!bJoined)
	{
		SecondsWaiting += DeltaSeconds;
		if (Pawn)
		{
			bJoined = true;
			LastLocation = Pawn->GetActorLocation();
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
	if (Pawn)
	{
		Play(*Pawn, DeltaSeconds);
	}

	if (PlaySeconds > 0.0f && SecondsPlaying >= PlaySeconds)
	{
		const double Metres = DistanceMoved / 100.0;
		Finish(Metres > 2.0, FString::Printf(TEXT("played %.0f seconds and moved %.0f metres"), SecondsPlaying, Metres));
	}
	return true;
}

void UPWBotSubsystem::Play(APawn& Pawn, float DeltaSeconds)
{
	DistanceMoved += FVector::Dist2D(Pawn.GetActorLocation(), LastLocation);
	LastLocation = Pawn.GetActorLocation();

	SecondsToNextTurn -= DeltaSeconds;
	if (SecondsToNextTurn <= 0.0f)
	{
		SecondsToNextTurn = FMath::FRandRange(1.0f, 3.0f);
		if (AController* Controller = Pawn.GetController())
		{
			Controller->SetControlRotation(FRotator(0.0, FMath::FRandRange(0.0, 360.0), 0.0));
		}
		if (ACharacter* Character = Cast<ACharacter>(&Pawn))
		{
			Character->Jump();
		}
	}
	else if (ACharacter* Character = Cast<ACharacter>(&Pawn))
	{
		Character->StopJumping();
	}

	Pawn.AddMovementInput(Pawn.GetActorForwardVector());
}

void UPWBotSubsystem::Finish(bool bPassed, const FString& Reason)
{
	bFinished = true;
	UE_LOG(LogWorldside, Display, TEXT("BOT RESULT: %s (%s)"), bPassed ? TEXT("PASS") : TEXT("FAIL"), *Reason);
	FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
}
