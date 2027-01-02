#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PWCaptureRules.h"
#include "PWCapturePoint.generated.h"

class UInstancedStaticMeshComponent;
class UPWBaseEnergyComponent;
class UStaticMeshComponent;
struct FCollisionQueryParams;
struct FPWBox;
struct FPWLayout;

/**
 * A place that can be taken: a building with a console in its control room, and spawn tubes or nests for whoever holds it.
 * The kinds are in PWBases.h, and their shapes come from PWLayout. The actor stands at ground level in the middle of the place.
 * The rules are in FPWCaptureState. The server runs them, and everyone is told the state.
 *
 * Doors and shields work against enemies while the place has a holder. Shields also need power. Doors open by themselves for the holder's
 * soldiers, and enemies have to hack them. Shields let the holder's soldiers and vehicles through, but stop every shot.
 */
UCLASS(Abstract)
class APWCapturePoint : public AActor
{
	GENERATED_BODY()

public:
	APWCapturePoint();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Server only. Call it right after spawning. Links are the indexes of the main bases and towers next to this main base. */
	void SetUp(int32 InIndex, const FString& InName, EPWFaction InStartHolder, EPWFaction InHomeOf, const TArray<int32>& Links);

	/** Every base, in order of index. */
	static TArray<APWCapturePoint*> GetAll(const UWorld* World);

	const FPWCaptureState& GetState() const { return State; }

	/** Also the place's number in APWBattlefield::GetPlan and in the route map. */
	int32 GetIndex() const { return Index; }
	const FString& GetDisplayName() const { return DisplayName; }
	bool IsLinkedTo(const APWCapturePoint& Other) const { return (LinkMask & (1 << Other.Index)) != 0; }
	const FPWLayout& GetLayout() const { return *Layout; }

	/** What keeps the shields up and the spawn rooms working. */
	UPWBaseEnergyComponent* GetEnergy() const { return Energy; }

	/**
	 * Whether this side may attack here. Towers are outside the lattice, so anyone may at any time. At a main base the side has to hold
	 * a main base linked to it or have its home next to it, unless nobody holds this one. It also has to hold a tower next to it.
	 */
	bool IsReachableBy(EPWFaction Faction) const;

	/** The floor under the console, which is upstairs. */
	FVector GetConsoleLocation() const;

	/** Whether a soldier at this place can reach the console. */
	bool IsAtConsole(const FVector& Location) const { return IsNearConsole(Location, UseRange); }

	/** Whether there is something to do at the console for this side, if enough of its soldiers come. */
	bool IsGoalFor(EPWFaction Faction) const { return State.CanUse(Faction, IsReachableBy(Faction)); }

	/** Whether the use key at the console would do anything for this side right now. */
	bool CanUse(EPWFaction Faction) const { return IsGoalFor(Faction) && (Faction == State.Holder || HasEnoughAttackers(Faction)); }

	/** How many soldiers an attack takes, and how many of a side are on foot inside the walls. */
	int32 GetAttackersNeeded() const { return AttackersNeeded; }
	int32 CountInside(EPWFaction Faction) const { return Inside[static_cast<int32>(Faction)]; }
	bool HasEnoughAttackers(EPWFaction Faction) const { return !bMainBase || CountInside(Faction) >= AttackersNeeded; }

	/** Server only. A soldier has held the use key for long enough. */
	void Use(EPWFaction Faction, const FString& PlayerName);

	// Razing a hive, and building the holder's own kind of base in its place.

	/** A hive or spire that isn't the Brood's. Its shields don't work. */
	bool IsDamagedHive() const;
	bool IsRebuilding() const { return RebuildLeft > 0.0f; }
	float GetRebuildLeft() const { return RebuildLeft; }
	float GetRebuildSeconds() const;
	float GetRebuildCost() const { return bMainBase ? GetRebuildSeconds() * EnergyForRebuilding : 0.0f; }

	/** An attack, or an outage, makes the work stand still. */
	bool IsRebuildHeldUp() const;

	/** Whether holding the use key at the console would start it. Only people decide that. Bots do it only in tests. */
	bool CanRebuild(EPWFaction Faction) const { return Faction == State.Holder && IsDamagedHive() && !IsRebuilding() && State.Attacker == EPWFaction::None; }

	static bool DoBotsRebuild();

	/** Server only. This is the new building in the place of the old one. */
	void TakeOver(const APWCapturePoint& Old);

	/** Server only. Back to how the war began. */
	void ResetToStart();

	/** Main bases are part of the lattice, and taking one starts a long timer. Towers change hands at once. */
	bool IsMainBase() const { return bMainBase; }

	// Doors and shields.

	/** Shields need power. Doors only need someone who holds the place. */
	bool AreShieldsUp() const;
	bool AreDoorsLocked() const { return State.Holder != EPWFaction::None; }

	bool PassesShields(EPWFaction Faction) const { return !AreShieldsUp() || Faction == State.Holder; }
	bool IsDoorLockedTo(int32 Door, EPWFaction Faction) const { return AreDoorsLocked() && Faction != State.Holder && !IsDoorHacked(Door); }
	bool IsDoorHacked(int32 Door) const { return (HackedDoors & (1 << Door)) != 0; }

	/** The door next to this place that the use key would do something at, or -1. Enemies hack it, and the holder locks it again. */
	int32 FindDoor(const FVector& Location, EPWFaction Faction) const;

	/** Server only. A soldier has held the use key at a door for long enough. */
	void UseDoor(int32 Door, EPWFaction Faction, const FString& PlayerName);

	/** How long to hold the key at a door. */
	float GetDoorSeconds(EPWFaction Faction) const { return Faction == State.Holder ? 1.5f : 5.0f; }

	/** For movement and camera checks: leaves out every shield that this side can pass. */
	static void IgnorePassableShields(const UWorld* World, EPWFaction Faction, FCollisionQueryParams& Params);

	/** How close to the console a soldier must be to use it. */
	static constexpr double UseRange = 300.0;

protected:
	/** Call it from the constructor of each kind of place. */
	void BuildFrom(const FPWLayout& InLayout);

	bool bMainBase = false;

private:
	bool IsNearConsole(const FVector& Location, double Range) const;

	/** Server only. The place has just changed hands. */
	void HandOver();

	/** Runs a few times a second. Counts the soldiers inside. Lets the right soldiers through shields, and on the server opens and shuts doors. */
	void UpdateGates(float Seconds);

	/** Applies everything that can change to what is seen and what is solid. */
	void UpdateLook();

	/** The layout stays when a place is taken, but the building gets the look of whoever holds it. */
	void PaintBuilding();

	/** The Brood's creep on a building that isn't a hive. It spreads while people watch, and is complete for those who join later. */
	void UpdateCreep(float DeltaSeconds);

	void AddLamps();

	UFUNCTION()
	void OnRep_State() { UpdateLook(); }

	/** Server only. The last thing in a tick, because this actor is gone when the work is done. */
	void WorkOnRebuild(float DeltaSeconds);

	static constexpr float HackedSeconds = 90.0f;

	/** For each second. A supply truck brings enough for two and a half rebuilds. */
	static constexpr float EnergyForRebuilding = 2.0f;

	const FPWLayout* Layout = nullptr;

	UPROPERTY(ReplicatedUsing = OnRep_State)
	FPWCaptureState State;

	/** One bit for each door. */
	UPROPERTY(ReplicatedUsing = OnRep_State)
	uint8 OpenDoors = 0;

	UPROPERTY(ReplicatedUsing = OnRep_State)
	uint8 HackedDoors = 0;

	/** Seconds, or 0 when nobody is rebuilding. It changes once a second. */
	UPROPERTY(Replicated)
	float RebuildLeft = 0.0f;
	float SecondsToWork = 0.0f;

	UPROPERTY(Replicated)
	FString DisplayName;

	UPROPERTY(Replicated)
	int32 Index = 0;

	UPROPERTY(Replicated)
	int32 LinkMask = 0;

	/** The side whose home is next to this base. That side can always attack it. */
	UPROPERTY(Replicated)
	EPWFaction HomeOf = EPWFaction::None;

	UPROPERTY(Replicated)
	int32 AttackersNeeded = 1;

	/** Soldiers inside, by side. Everyone counts for themselves. Far from the base, a client doesn't know. */
	int32 Inside[3] = {};

	EPWFaction StartHolder = EPWFaction::None;

	/** Server only: when each hacked door locks itself again. */
	TArray<float> HackedSecondsLeft;
	float SecondsToGates = 0.0f;

	/** Whose look the building has now. */
	TOptional<EPWFaction> PaintedFor;

	/** Only where there is a screen: how many seconds the creep has been growing, and how many of its stages are seen. */
	float CreepSeconds = 0.0f;
	int32 CreepShown = 0;

	UPROPERTY(VisibleAnywhere, Category = "Worldside")
	TObjectPtr<UPWBaseEnergyComponent> Energy;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Flag;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Console;

	/** The building: one group of blocks for each EPWPaint. */
	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Groups;

	/** Thin coverings of the ground. */
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Paving;

	/** One for each stage of the creep. They are filled the first time the Brood takes the place. */
	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Creep;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> DoorPanels;

	/** Invisible walls. What is seen of the shields is the bars. */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> ShieldWalls;

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> ShieldBars;

	/** Shown while the Compact holds the base. */
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> SpawnTubes;

	/** Shown while the Brood holds the base. */
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Nests;

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> NestGlow;
};
