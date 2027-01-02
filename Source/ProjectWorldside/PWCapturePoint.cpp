#include "PWCapturePoint.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "PWBaseEnergyComponent.h"
#include "PWBlocks.h"
#include "PWCharacter.h"
#include "PWGameMode.h"
#include "PWRiderComponent.h"
#include "PWVehicle.h"
#include "ProjectWorldside.h"

APWCapturePoint::APWCapturePoint()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(10.0f);

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Static);
	Energy = CreateDefaultSubobject<UPWBaseEnergyComponent>(TEXT("Energy"));

	Console = PWBlocks::Add(*this, RootComponent, TEXT("Console"), FVector(0, 0, 70), FVector(1.2, 1.2, 1.4), true);
	Flag = PWBlocks::Add(*this, RootComponent, TEXT("Flag"), FVector(0, 0, 820), FVector(0.6, 0.6, 13.6), false);

	// Cover on all four sides, with wide gaps at the corners.
	Walls.Add(PWBlocks::Add(*this, RootComponent, TEXT("WallNorth"), FVector(900, 0, 75), FVector(1, 7, 1.5), true));
	Walls.Add(PWBlocks::Add(*this, RootComponent, TEXT("WallSouth"), FVector(-900, 0, 75), FVector(1, 7, 1.5), true));
	Walls.Add(PWBlocks::Add(*this, RootComponent, TEXT("WallEast"), FVector(0, 900, 125), FVector(7, 1, 2.5), true));
	Walls.Add(PWBlocks::Add(*this, RootComponent, TEXT("WallWest"), FVector(0, -900, 125), FVector(7, 1, 2.5), true));

	// The spawn buildings don't block anything, so that nobody can get stuck where they appear.
	int32 Number = 0;
	for (const double Side : { -1.0, 1.0 })
	{
		for (const double Offset : { -300.0, 0.0, 300.0 })
		{
			const FVector Spot(Offset, Side * 1700.0, 0.0);
			SpawnTubes.Add(PWBlocks::Add(*this, RootComponent, FName(TEXT("Tube"), ++Number), Spot + FVector(0, 0, 130), FVector(1.2, 1.2, 2.6), false));
			Nest.Add(PWBlocks::Add(*this, RootComponent, FName(TEXT("Nest"), Number), Spot + FVector(0, 0, 50), FVector(2.4, 1.8, 1), false));
			Nest.Add(PWBlocks::Add(*this, RootComponent, FName(TEXT("NestGlow"), Number), Spot + FVector(0, 0, 110), FVector(0.8, 0.6, 0.5), false));
		}
	}
	// Roots that lead from the nests to the console.
	Nest.Add(PWBlocks::Add(*this, RootComponent, TEXT("RootA"), FVector(450, 0, 5), FVector(0.8, 30, 0.1), false));
	Nest.Add(PWBlocks::Add(*this, RootComponent, TEXT("RootB"), FVector(-450, 0, 5), FVector(0.8, 30, 0.1), false));
	Nest.Add(PWBlocks::Add(*this, RootComponent, TEXT("RootC"), FVector(0, 0, 5), FVector(10, 1.2, 0.1), false));
}

void APWCapturePoint::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APWCapturePoint, State);
	DOREPLIFETIME(APWCapturePoint, DisplayName);
	DOREPLIFETIME(APWCapturePoint, Index);
	DOREPLIFETIME(APWCapturePoint, LinkMask);
	DOREPLIFETIME(APWCapturePoint, HomeOf);
}

void APWCapturePoint::SetUp(int32 InIndex, const FString& InName, EPWFaction InStartHolder, EPWFaction InHomeOf, const TArray<int32>& Links)
{
	Index = InIndex;
	DisplayName = InName;
	StartHolder = InStartHolder;
	HomeOf = InHomeOf;
	LinkMask = 0;
	for (const int32 Link : Links)
	{
		LinkMask |= 1 << Link;
	}
	ResetToStart();
}

void APWCapturePoint::BeginPlay()
{
	Super::BeginPlay();
	for (UStaticMeshComponent* Wall : Walls)
	{
		PWBlocks::Paint(Wall, FLinearColor(0.22f, 0.24f, 0.26f));
	}
	for (UStaticMeshComponent* Tube : SpawnTubes)
	{
		PWBlocks::Paint(Tube, FLinearColor(0.55f, 0.6f, 0.62f));
	}
	for (UStaticMeshComponent* Part : Nest)
	{
		const bool bGlow = Part->GetName().StartsWith(TEXT("NestGlow"));
		PWBlocks::Paint(Part, bGlow ? FLinearColor(1.0f, 0.45f, 0.05f) : FLinearColor(0.02f, 0.015f, 0.025f));
	}
	UpdateLook();
}

TArray<APWCapturePoint*> APWCapturePoint::GetAll(const UWorld* World)
{
	TArray<APWCapturePoint*> Points;
	for (TActorIterator<APWCapturePoint> It(World); It; ++It)
	{
		Points.Add(*It);
	}
	Points.Sort([](const APWCapturePoint& A, const APWCapturePoint& B) { return A.Index < B.Index; });
	return Points;
}

bool APWCapturePoint::IsReachableBy(EPWFaction Faction) const
{
	if (Faction == EPWFaction::None)
	{
		return false;
	}
	if (Faction == HomeOf)
	{
		return true;
	}
	for (TActorIterator<APWCapturePoint> It(GetWorld()); It; ++It)
	{
		if (IsLinkedTo(**It) && It->State.Holder == Faction)
		{
			return true;
		}
	}
	return false;
}

bool APWCapturePoint::IsEnemyOfAttackerNear() const
{
	for (TActorIterator<APWCharacter> It(GetWorld()); It; ++It)
	{
		// Someone high above doesn't hold up a capture, but a tank's crew does.
		const bool bFlying = It->IsRiding() && It->GetRider()->GetVehicle()->Flies();
		if (It->IsAlive() && !bFlying && It->GetFaction() != State.Attacker
			&& FVector::DistSquared2D(It->GetActorLocation(), GetActorLocation()) < ContestRange * ContestRange)
		{
			return true;
		}
	}
	return false;
}

void APWCapturePoint::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (HasAuthority() && State.Attacker != EPWFaction::None)
	{
		const EPWFaction Attacker = State.Attacker;
		const bool bTaken = State.Advance(DeltaSeconds, IsEnemyOfAttackerNear(), IsReachableBy(Attacker));
		if (bTaken)
		{
			UE_LOG(LogWorldside, Display, TEXT("POINT TAKEN: %s now belongs to %s"), *DisplayName, PWFaction::Name(State.Holder));
			Energy->HandOver();
			UpdateLook();
			ForceNetUpdate();
			if (APWGameMode* GameMode = GetWorld()->GetAuthGameMode<APWGameMode>())
			{
				GameMode->PointTaken();
			}
		}
		else if (State.Attacker == EPWFaction::None)
		{
			UE_LOG(LogWorldside, Display, TEXT("CAPTURE CUT OFF: %s lost its link to %s"), PWFaction::Name(Attacker), *DisplayName);
			UpdateLook();
			ForceNetUpdate();
		}
	}

	// The flag flashes in the attacker's colour.
	if (State.Attacker != EPWFaction::None && GetNetMode() != NM_DedicatedServer)
	{
		const bool bFlash = FMath::Fmod(GetWorld()->GetTimeSeconds(), 1.0) < 0.5;
		PWBlocks::Paint(Flag, PWFaction::Color(bFlash ? State.Attacker : State.Holder));
	}
}

void APWCapturePoint::Use(EPWFaction Faction, const FString& PlayerName)
{
	if (!State.Use(Faction, IsReachableBy(Faction)))
	{
		return;
	}
	const TCHAR* What = State.Attacker == EPWFaction::None ? TEXT("CAPTURE STOPPED") : TEXT("CAPTURE STARTED");
	UE_LOG(LogWorldside, Display, TEXT("%s: %s by %s for %s"), What, *DisplayName, *PlayerName, PWFaction::Name(Faction));
	UpdateLook();
	ForceNetUpdate();
}

void APWCapturePoint::ResetToStart()
{
	State.Reset(StartHolder);
	Energy->ResetToStart();
	UpdateLook();
	ForceNetUpdate();
}

void APWCapturePoint::UpdateLook()
{
	PWBlocks::Paint(Flag, PWFaction::Color(State.Holder));
	PWBlocks::Paint(Console, PWFaction::Color(State.Holder));
	for (UStaticMeshComponent* Tube : SpawnTubes)
	{
		Tube->SetVisibility(State.Holder == EPWFaction::Compact);
	}
	for (UStaticMeshComponent* Part : Nest)
	{
		Part->SetVisibility(State.Holder == EPWFaction::Brood);
	}
}
