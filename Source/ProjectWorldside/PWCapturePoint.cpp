#include "PWCapturePoint.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/UnrealNetwork.h"
#include "PWBaseEnergyComponent.h"
#include "PWBattlefield.h"
#include "PWBlocks.h"
#include "PWCharacter.h"
#include "PWCost.h"
#include "PWCreep.h"
#include "PWGameMode.h"
#include "PWLayout.h"
#include "PWRiderComponent.h"
#include "PWVehicle.h"
#include "ProjectWorldside.h"

APWCapturePoint::APWCapturePoint()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(4.0f); // Anything that matters at once is sent with ForceNetUpdate.

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Static);
	Energy = CreateDefaultSubobject<UPWBaseEnergyComponent>(TEXT("Energy"));
}

void APWCapturePoint::BuildFrom(const FPWLayout& InLayout)
{
	Layout = &InLayout;
	for (int32 Paint = 0; Paint < static_cast<int32>(EPWPaint::Count); ++Paint)
	{
		Groups.Add(PWBlocks::AddGroup(*this, RootComponent, FName(TEXT("Blocks"), Paint + 1), true));
	}
	Paving = PWBlocks::AddGroup(*this, RootComponent, TEXT("Paving"), false);
	Console = PWBlocks::Add(*this, RootComponent, TEXT("Console"), Layout->Console + FVector(0, 0, 70), FVector(1.2, 1.2, 1.4), true);
	// It goes up through the roof, so that everyone outside can see who holds the place.
	Flag = PWBlocks::Add(*this, RootComponent, TEXT("Flag"), Layout->Console + FVector(0, 0, 820), FVector(0.6, 0.6, 13.6), false);

	for (int32 Door = 0; Door < Layout->Doors.Num(); ++Door)
	{
		const FPWBox& Box = Layout->Doors[Door];
		UStaticMeshComponent* Panel = PWBlocks::Add(*this, RootComponent, FName(TEXT("Door"), Door + 1), Box.GetCentre(), Box.GetSize() / 100.0, true);
		Panel->SetMobility(EComponentMobility::Movable);
		DoorPanels.Add(Panel);
	}
	HackedSecondsLeft.SetNumZeroed(Layout->Doors.Num());
	for (int32 Shield = 0; Shield < Layout->Shields.Num(); ++Shield)
	{
		const FPWBox& Box = Layout->Shields[Shield];
		UStaticMeshComponent* Wall = PWBlocks::Add(*this, RootComponent, FName(TEXT("Shield"), Shield + 1), Box.GetCentre(), Box.GetSize() / 100.0, true);
		Wall->SetVisibility(false);
		Wall->CanCharacterStepUpOn = ECB_No;
		ShieldWalls.Add(Wall);
	}
	ShieldBars = PWBlocks::AddGroup(*this, RootComponent, TEXT("ShieldBars"), false);
	ShieldBars->SetCastShadow(false);

	for (int32 Stage = 0; Stage < PWCreep::Stages && !Layout->bHive; ++Stage)
	{
		UInstancedStaticMeshComponent* Patches = PWBlocks::AddGroup(*this, RootComponent, FName(TEXT("Creep"), Stage + 1), false);
		Patches->SetVisibility(false);
		Patches->SetCastShadow(false);
		Creep.Add(Patches);
	}

	// The spawn machines don't block anything, so that nobody can get stuck where they appear.
	SpawnTubes = PWBlocks::AddGroup(*this, RootComponent, TEXT("SpawnTubes"), false);
	Nests = PWBlocks::AddGroup(*this, RootComponent, TEXT("Nests"), false);
	NestGlow = PWBlocks::AddGroup(*this, RootComponent, TEXT("NestGlow"), false);
}

void APWCapturePoint::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (!Layout)
	{
		return;
	}
	const auto MakeBox = [](const FVector& Centre, const FVector& Size)
	{
		FPWBox Box;
		Box.Min = Centre - Size * 0.5;
		Box.Max = Centre + Size * 0.5;
		return Box;
	};
	TArray<TArray<FPWBox>> ByPaint;
	ByPaint.SetNum(Groups.Num());
	TArray<FPWBox> Thin;
	for (const FPWBox& Box : Layout->Blocks)
	{
		(Box.bSolid ? ByPaint[static_cast<int32>(Box.Paint)] : Thin).Add(Box);
	}
	for (int32 Paint = 0; Paint < Groups.Num(); ++Paint)
	{
		PWBlocks::Fill(Groups[Paint], ByPaint[Paint]);
	}
	PWBlocks::Fill(Paving, Thin);

	TArray<FPWBox> Bars;
	for (const FPWBox& Shield : Layout->Shields)
	{
		constexpr double Spacing = 50.0;
		constexpr double Thickness = 6.0;
		const FVector Centre = Shield.GetCentre();
		const FVector Size = Shield.GetSize();
		for (double Height = Shield.Min.Z + Spacing / 2; Height < Shield.Max.Z; Height += Spacing)
		{
			Bars.Add(MakeBox(FVector(Centre.X, Centre.Y, Height), FVector(Thickness, Size.Y, Thickness)));
		}
	}
	PWBlocks::Fill(ShieldBars, Bars);

	TArray<FPWBox> Tubes;
	TArray<FPWBox> Mounds;
	TArray<FPWBox> Glow;
	for (const FVector& Place : Layout->SpawnMachines)
	{
		Tubes.Add(MakeBox(Place + FVector(0, 0, 130), FVector(90, 120, 260)));
		Mounds.Add(MakeBox(Place + FVector(0, 0, 50), FVector(90, 180, 100)));
		Glow.Add(MakeBox(Place + FVector(0, 0, 115), FVector(60, 80, 30)));
	}
	PWBlocks::Fill(SpawnTubes, Tubes);
	PWBlocks::Fill(Nests, Mounds);
	PWBlocks::Fill(NestGlow, Glow);
}

void APWCapturePoint::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APWCapturePoint, State);
	DOREPLIFETIME(APWCapturePoint, OpenDoors);
	DOREPLIFETIME(APWCapturePoint, HackedDoors);
	DOREPLIFETIME(APWCapturePoint, RebuildLeft);
	DOREPLIFETIME(APWCapturePoint, DisplayName);
	DOREPLIFETIME(APWCapturePoint, Index);
	DOREPLIFETIME(APWCapturePoint, LinkMask);
	DOREPLIFETIME(APWCapturePoint, AttackersNeeded);
	DOREPLIFETIME(APWCapturePoint, HomeOf);
}

void APWCapturePoint::SetUp(int32 InIndex, const FString& InName, EPWFaction InStartHolder, EPWFaction InHomeOf, const TArray<int32>& Links)
{
	Index = InIndex;
	DisplayName = InName;
	StartHolder = InStartHolder;
	int32 Given = INDEX_NONE;
	if (FParse::Value(FCommandLine::Get(), TEXT("PWCompactHolds="), Given) && Given == Index)
	{
		StartHolder = EPWFaction::Compact; // For tests of a captured hive.
	}
	HomeOf = InHomeOf;
	LinkMask = 0;
	for (const int32 Link : Links)
	{
		LinkMask |= 1 << Link;
	}
	ResetToStart();
}

void APWCapturePoint::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	Energy->OnPowerChanged.AddUObject(this, &APWCapturePoint::UpdateLook);
}

void APWCapturePoint::BeginPlay()
{
	Super::BeginPlay();
	if (!HasAuthority())
	{
		APWBattlefield::SetHive(Index, Layout->bHive); // The bots' route map needs it.
	}
	PWBlocks::Paint(SpawnTubes, FLinearColor(0.55f, 0.6f, 0.62f));
	PWBlocks::Paint(Nests, FLinearColor(0.02f, 0.015f, 0.025f));
	PWBlocks::Paint(NestGlow, FLinearColor(1.0f, 0.45f, 0.05f));
	if (GetNetMode() != NM_DedicatedServer)
	{
		AddLamps();
	}
	UpdateLook();
}

void APWCapturePoint::AddLamps()
{
	// Only for those who have a screen. They cast no shadows and go out far away, because there are many of them.
	for (const FVector& Place : Layout->Lamps)
	{
		UPointLightComponent* Lamp = NewObject<UPointLightComponent>(this);
		Lamp->SetMobility(EComponentMobility::Movable);
		Lamp->SetupAttachment(RootComponent);
		Lamp->SetRelativeLocation(Place);
		Lamp->SetCastShadows(false);
		// The lamps shine through walls, so the open ground around a building is left out.
		Lamp->SetLightingChannels(false, true, false);
		// Fades evenly instead of with the square of the distance. That way the ceiling right above isn't burnt out, and the corners aren't black.
		Lamp->SetUseInverseSquaredFalloff(false);
		Lamp->SetLightFalloffExponent(2.0f);
		Lamp->SetIntensity(Layout->bHive ? 1.8f : 2.5f);
		Lamp->SetAttenuationRadius(1100.0f);
		Lamp->SetLightColor(Layout->bHive ? FLinearColor(1.0f, 0.5f, 0.35f) : FLinearColor(1.0f, 0.9f, 0.75f));
		Lamp->MaxDrawDistance = 9000.0f;
		Lamp->MaxDistanceFadeRange = 1000.0f;
		Lamp->RegisterComponent();
	}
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
	if (!bMainBase)
	{
		return true;
	}
	bool bLinked = State.Holder == EPWFaction::None || Faction == HomeOf;
	bool bHasTower = false;
	for (TActorIterator<APWCapturePoint> It(GetWorld()); It; ++It)
	{
		if (IsLinkedTo(**It) && It->State.Holder == Faction)
		{
			(It->bMainBase ? bLinked : bHasTower) = true;
		}
	}
	return bLinked && bHasTower;
}

FVector APWCapturePoint::GetConsoleLocation() const
{
	return GetActorTransform().TransformPosition(Layout->Console);
}

bool APWCapturePoint::IsNearConsole(const FVector& Location, double Range) const
{
	constexpr double SameFloor = 200.0;
	constexpr double SoldierMiddle = 90.0;
	const FVector Place = GetConsoleLocation();
	return FMath::Abs(Location.Z - SoldierMiddle - Place.Z) < SameFloor && FVector::DistSquared2D(Location, Place) < Range * Range;
}

bool APWCapturePoint::IsDamagedHive() const
{
	return Layout->bHive && State.Holder != EPWFaction::None && State.Holder != EPWFaction::Brood;
}

float APWCapturePoint::GetRebuildSeconds() const
{
	float Seconds = bMainBase ? 300.0f : 90.0f;
	FParse::Value(FCommandLine::Get(), TEXT("PWRebuildSeconds="), Seconds); // For tests.
	return Seconds;
}

bool APWCapturePoint::DoBotsRebuild()
{
	static const bool bTest = FParse::Param(FCommandLine::Get(), TEXT("PWBotsRebuild"));
	return bTest;
}

bool APWCapturePoint::IsRebuildHeldUp() const
{
	return State.Attacker != EPWFaction::None || !Energy->IsPowered();
}

void APWCapturePoint::TakeOver(const APWCapturePoint& Old)
{
	State.Reset(Old.State.Holder);
	Energy->Spend(Old.Energy->GetMissing() - Energy->GetMissing());
	UpdateLook();
	ForceNetUpdate();
}

void APWCapturePoint::WorkOnRebuild(float DeltaSeconds)
{
	if (!IsRebuilding())
	{
		return;
	}
	SecondsToWork -= DeltaSeconds;
	if (SecondsToWork > 0.0f)
	{
		return;
	}
	SecondsToWork += 1.0f;
	if (IsRebuildHeldUp())
	{
		return;
	}
	if (bMainBase)
	{
		Energy->Spend(EnergyForRebuilding);
	}
	RebuildLeft -= 1.0f;
	if (RebuildLeft <= 0.0f)
	{
		RebuildLeft = 0.0f;
		UE_LOG(LogWorldside, Display, TEXT("BASE REBUILT: %s for %s, with %.0f energy missing"), *DisplayName, PWFaction::Name(State.Holder), Energy->GetMissing());
		APWBattlefield::Rebuild(*this, false); // This actor is destroyed now.
	}
}

bool APWCapturePoint::AreShieldsUp() const
{
	return State.Holder != EPWFaction::None && Energy->IsPowered() && !IsDamagedHive();
}

int32 APWCapturePoint::FindDoor(const FVector& Location, EPWFaction Faction) const
{
	constexpr double Reach = 200.0;
	if (Faction == EPWFaction::None || !AreDoorsLocked())
	{
		return INDEX_NONE;
	}
	const FVector Local = GetActorTransform().InverseTransformPosition(Location);
	for (int32 Door = 0; Door < Layout->Doors.Num(); ++Door)
	{
		const FPWBox& Box = Layout->Doors[Door];
		const double AwayX = FMath::Max3(0.0, Box.Min.X - Local.X, Local.X - Box.Max.X);
		const double AwayY = FMath::Max3(0.0, Box.Min.Y - Local.Y, Local.Y - Box.Max.Y);
		if (Local.Z > Box.Min.Z && Local.Z < Box.Max.Z && AwayX * AwayX + AwayY * AwayY < Reach * Reach
			&& IsDoorHacked(Door) == (Faction == State.Holder))
		{
			return Door;
		}
	}
	return INDEX_NONE;
}

void APWCapturePoint::UseDoor(int32 Door, EPWFaction Faction, const FString& PlayerName)
{
	if (!Layout->Doors.IsValidIndex(Door) || !AreDoorsLocked() || Faction == EPWFaction::None)
	{
		return;
	}
	const uint8 Bit = static_cast<uint8>(1 << Door);
	if (Faction == State.Holder)
	{
		HackedDoors &= static_cast<uint8>(~Bit);
		UE_LOG(LogWorldside, Display, TEXT("DOOR LOCKED: door %d of %s by %s"), Door + 1, *DisplayName, *PlayerName);
	}
	else
	{
		HackedDoors |= Bit;
		HackedSecondsLeft[Door] = HackedSeconds;
		UE_LOG(LogWorldside, Display, TEXT("DOOR HACKED: door %d of %s by %s"), Door + 1, *DisplayName, *PlayerName);
	}
	UpdateGates(0.0f);
	UpdateLook();
	ForceNetUpdate();
}

void APWCapturePoint::IgnorePassableShields(const UWorld* World, EPWFaction Faction, FCollisionQueryParams& Params)
{
	for (TActorIterator<APWCapturePoint> It(World); It; ++It)
	{
		if (It->PassesShields(Faction))
		{
			for (const UStaticMeshComponent* Wall : It->ShieldWalls)
			{
				Params.AddIgnoredComponent(Wall);
			}
		}
	}
}

void APWCapturePoint::UpdateGates(float Seconds)
{
	const FPWScopedCost Cost(EPWCost::Gates);
	FMemory::Memzero(Inside);
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	if (HasAuthority() && bMainBase && GameState)
	{
		AttackersNeeded = FPWCaptureState::GetAttackersNeeded(GameState->PlayerArray.Num());
		FParse::Value(FCommandLine::Get(), TEXT("PWAttackers="), AttackersNeeded);
	}
	constexpr double OpensAt = 350.0;
	constexpr double StaysOpenAt = 120.0;
	constexpr double Around = 1500.0;
	const FTransform Place = GetActorTransform();
	uint8 Wanted = AreDoorsLocked() ? HackedDoors : 0xFF;
	for (TActorIterator<APWCharacter> It(GetWorld()); It; ++It)
	{
		const FVector Local = Place.InverseTransformPosition(It->GetActorLocation());
		if (It->IsRiding() || FMath::Max(FMath::Abs(Local.X), FMath::Abs(Local.Y)) > Layout->HalfSize + Around)
		{
			continue;
		}
		const double FromMiddle = Layout->bHive ? Local.Size2D() : FMath::Max(FMath::Abs(Local.X), FMath::Abs(Local.Y));
		if (It->IsAlive() && FromMiddle < Layout->HalfSize)
		{
			++Inside[static_cast<int32>(It->GetFaction())];
		}
		for (UStaticMeshComponent* Wall : ShieldWalls)
		{
			It->GetCapsuleComponent()->IgnoreComponentWhenMoving(Wall, PassesShields(It->GetFaction()));
		}
		if (!HasAuthority() || !It->IsAlive())
		{
			continue;
		}
		for (int32 Door = 0; Door < Layout->Doors.Num(); ++Door)
		{
			const FPWBox& Box = Layout->Doors[Door];
			const double AwayX = FMath::Max3(0.0, Box.Min.X - Local.X, Local.X - Box.Max.X);
			const double AwayY = FMath::Max3(0.0, Box.Min.Y - Local.Y, Local.Y - Box.Max.Y);
			// An open door doesn't shut on anyone.
			const uint8 Bit = static_cast<uint8>(1 << Door);
			const double Range = It->GetFaction() == State.Holder ? OpensAt : (OpenDoors & Bit) != 0 ? StaysOpenAt : 0.0;
			if (Local.Z > Box.Min.Z && Local.Z < Box.Max.Z && AwayX * AwayX + AwayY * AwayY < Range * Range)
			{
				Wanted |= Bit;
			}
		}
	}
	if (!HasAuthority())
	{
		return;
	}
	for (int32 Door = 0; Door < HackedSecondsLeft.Num(); ++Door)
	{
		if (IsDoorHacked(Door))
		{
			HackedSecondsLeft[Door] -= Seconds;
			if (HackedSecondsLeft[Door] <= 0.0f)
			{
				HackedDoors &= static_cast<uint8>(~(1 << Door));
			}
		}
	}
	if (Wanted != OpenDoors)
	{
		OpenDoors = Wanted;
		UpdateLook();
		ForceNetUpdate();
	}
}

void APWCapturePoint::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	constexpr float SecondsBetweenGates = 0.1f;
	SecondsToGates -= DeltaSeconds;
	if (SecondsToGates <= 0.0f)
	{
		UpdateGates(SecondsBetweenGates - SecondsToGates);
		SecondsToGates = SecondsBetweenGates;
	}
	if (GetNetMode() != NM_DedicatedServer)
	{
		for (int32 Door = 0; Door < DoorPanels.Num(); ++Door)
		{
			// Doors slide up into the wall above them.
			constexpr double Rise = 235.0;
			constexpr float SlideSpeed = 900.0f;
			FVector Place = DoorPanels[Door]->GetRelativeLocation();
			const double Shut = Layout->Doors[Door].GetCentre().Z;
			const double Wanted = (OpenDoors & (1 << Door)) != 0 ? Shut + Rise : Shut;
			if (Place.Z != Wanted)
			{
				Place.Z = FMath::FInterpConstantTo(Place.Z, Wanted, DeltaSeconds, SlideSpeed);
				DoorPanels[Door]->SetRelativeLocation(Place);
			}
		}
	}

	if (HasAuthority() && State.Attacker != EPWFaction::None)
	{
		const EPWFaction Attacker = State.Attacker;
		if (State.Advance(DeltaSeconds, HasEnoughAttackers(Attacker)))
		{
			HandOver();
		}
		else if (State.Attacker == EPWFaction::None)
		{
			UE_LOG(LogWorldside, Display, TEXT("CAPTURE FAILED: too few of %s in %s"), PWFaction::Name(Attacker), *DisplayName);
			UpdateLook();
			ForceNetUpdate();
		}
	}

	UpdateCreep(DeltaSeconds);

	// The flag flashes in the attacker's colour.
	if (State.Attacker != EPWFaction::None && GetNetMode() != NM_DedicatedServer)
	{
		const bool bFlash = FMath::Fmod(GetWorld()->GetTimeSeconds(), 1.0) < 0.5;
		PWBlocks::Paint(Flag, PWFaction::Color(bFlash ? State.Attacker : State.Holder));
	}

	if (HasAuthority())
	{
		WorkOnRebuild(DeltaSeconds);
	}
}

void APWCapturePoint::Use(EPWFaction Faction, const FString& PlayerName)
{
	float Timer = bMainBase ? FPWCaptureState::MainBaseSeconds : 0.0f;
	if (bMainBase)
	{
		FParse::Value(FCommandLine::Get(), TEXT("PWHackSeconds="), Timer); // Tests can't wait for that long.
	}
	if (CanRebuild(Faction))
	{
		RebuildLeft = GetRebuildSeconds();
		UE_LOG(LogWorldside, Display, TEXT("BASE REBUILDING: %s by %s for %s"), *DisplayName, *PlayerName, PWFaction::Name(Faction));
		ForceNetUpdate();
		return;
	}
	const EPWFaction OldHolder = State.Holder;
	if (!CanUse(Faction) || !State.Use(Faction, IsReachableBy(Faction), Timer))
	{
		return;
	}
	const TCHAR* What = State.Attacker == EPWFaction::None && Faction == OldHolder ? TEXT("CAPTURE STOPPED") : TEXT("CAPTURE STARTED");
	UE_LOG(LogWorldside, Display, TEXT("%s: %s by %s for %s"), What, *DisplayName, *PlayerName, PWFaction::Name(Faction));
	if (State.Holder != OldHolder)
	{
		HandOver();
		return;
	}
	UpdateLook();
	ForceNetUpdate();
}

void APWCapturePoint::HandOver()
{
	UE_LOG(LogWorldside, Display, TEXT("POINT TAKEN: %s now belongs to %s"), *DisplayName, PWFaction::Name(State.Holder));
	HackedDoors = 0;
	RebuildLeft = 0.0f;
	UpdateLook();
	ForceNetUpdate();
	if (APWGameMode* GameMode = GetWorld()->GetAuthGameMode<APWGameMode>())
	{
		GameMode->PointTaken();
	}
}

void APWCapturePoint::ResetToStart()
{
	State.Reset(StartHolder);
	Energy->ResetToStart();
	RebuildLeft = 0.0f;
	HackedDoors = 0;
	UpdateLook();
	ForceNetUpdate();
}

void APWCapturePoint::PaintBuilding()
{
	constexpr int32 Paints = static_cast<int32>(EPWPaint::Count);
	static const FLinearColor Clean[Paints] = {
		FLinearColor(0.2f, 0.22f, 0.24f),  // Wall
		FLinearColor(0.34f, 0.35f, 0.35f), // Partition
		FLinearColor(0.15f, 0.15f, 0.16f), // Floor
		FLinearColor(0.5f, 0.3f, 0.08f),   // Trim
		FLinearColor(0.18f, 0.24f, 0.14f), // Cover
	};
	// The Brood doesn't rebuild what it takes. It grows over the walls, floors and ceilings.
	static const FLinearColor Infested[Paints] = {
		FLinearColor(0.13f, 0.07f, 0.12f),
		FLinearColor(0.24f, 0.13f, 0.17f),
		FLinearColor(0.1f, 0.05f, 0.08f),
		FLinearColor(0.38f, 0.2f, 0.06f),
		FLinearColor(0.2f, 0.11f, 0.08f),
	};
	// The Brood's own hive is darker and redder. In other hands it has dried out.
	static const FLinearColor Living[Paints] = {
		FLinearColor(0.11f, 0.035f, 0.07f),
		FLinearColor(0.19f, 0.07f, 0.09f),
		FLinearColor(0.17f, 0.1f, 0.09f),
		FLinearColor(0.55f, 0.45f, 0.3f), // Bone
		FLinearColor(0.35f, 0.2f, 0.06f), // Eggs
	};
	static const FLinearColor Dried[Paints] = {
		FLinearColor(0.16f, 0.13f, 0.11f),
		FLinearColor(0.22f, 0.18f, 0.15f),
		FLinearColor(0.18f, 0.16f, 0.14f),
		FLinearColor(0.45f, 0.42f, 0.36f),
		FLinearColor(0.16f, 0.14f, 0.1f),
	};
	const bool bBrood = State.Holder == EPWFaction::Brood;
	const FLinearColor* Colors = Layout->bHive ? (bBrood ? Living : Dried) : bBrood ? Infested : Clean;
	for (int32 Paint = 0; Paint < Groups.Num(); ++Paint)
	{
		PWBlocks::Paint(Groups[Paint], Colors[Paint]);
	}
	PWBlocks::Paint(Paving, Colors[static_cast<int32>(EPWPaint::Floor)]);
}

void APWCapturePoint::UpdateCreep(float DeltaSeconds)
{
	if (Creep.IsEmpty() || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	constexpr float SecondsForEach = 8.0f;
	int32 Wanted = 0;
	if (State.Holder == EPWFaction::Brood)
	{
		CreepSeconds += DeltaSeconds;
		Wanted = FMath::Min(Creep.Num(), 1 + FMath::FloorToInt32(CreepSeconds / SecondsForEach));
	}
	if (Wanted == CreepShown)
	{
		return;
	}
	if (Creep[0]->GetInstanceCount() == 0)
	{
		const TArray<TArray<FPWBox>> Patches = PWCreep::Grow(*Layout);
		for (int32 Stage = 0; Stage < Creep.Num(); ++Stage)
		{
			PWBlocks::Fill(Creep[Stage], Patches[Stage]);
			PWBlocks::Paint(Creep[Stage], Stage % 2 == 0 ? FLinearColor(0.16f, 0.02f, 0.08f) : FLinearColor(0.1f, 0.02f, 0.1f));
		}
	}
	CreepShown = Wanted;
	for (int32 Stage = 0; Stage < Creep.Num(); ++Stage)
	{
		Creep[Stage]->SetVisibility(Stage < CreepShown);
	}
}

void APWCapturePoint::UpdateLook()
{
	if (!PaintedFor.IsSet() || PaintedFor.GetValue() != State.Holder)
	{
		// What had been infested before this player came is overgrown already.
		constexpr float LongAgo = 1000000.0f;
		CreepSeconds = PaintedFor.IsSet() ? 0.0f : LongAgo;
		PaintedFor = State.Holder;
		PaintBuilding();
	}
	PWBlocks::Paint(Flag, PWFaction::Color(State.Holder));
	PWBlocks::Paint(Console, PWFaction::Color(State.Holder));
	SpawnTubes->SetVisibility(State.Holder == EPWFaction::Compact);
	Nests->SetVisibility(State.Holder == EPWFaction::Brood);
	NestGlow->SetVisibility(State.Holder == EPWFaction::Brood);

	const bool bShields = AreShieldsUp();
	PWBlocks::Paint(ShieldBars, PWFaction::Color(State.Holder) * 3.0f);
	ShieldBars->SetVisibility(bShields);
	for (UStaticMeshComponent* Wall : ShieldWalls)
	{
		Wall->SetCollisionEnabled(bShields ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	}
	for (int32 Door = 0; Door < DoorPanels.Num(); ++Door)
	{
		const bool bOpen = (OpenDoors & (1 << Door)) != 0;
		DoorPanels[Door]->SetCollisionEnabled(bOpen ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
		// A hacked door shows the colour of those who broke it open.
		PWBlocks::Paint(DoorPanels[Door], PWFaction::Color(IsDoorHacked(Door) ? PWFaction::Other(State.Holder) : State.Holder) * 0.7f);
	}
}
