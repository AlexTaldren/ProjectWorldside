#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PWCaptureRules.h"
#include "PWCapturePoint.generated.h"

class UPWBaseEnergyComponent;
class UStaticMeshComponent;

/**
 * A base that can be taken: a console, some cover, and spawn tubes or a nest for whoever holds it.
 * The rules are in FPWCaptureState. The server runs them, and everyone is told the state.
 */
UCLASS()
class APWCapturePoint : public AActor
{
	GENERATED_BODY()

public:
	APWCapturePoint();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Server only. Call it right after spawning. Links are the indexes of the bases next to this one. */
	void SetUp(int32 InIndex, const FString& InName, EPWFaction InStartHolder, EPWFaction InHomeOf, const TArray<int32>& Links);

	/** Every base, in order of index. */
	static TArray<APWCapturePoint*> GetAll(const UWorld* World);

	const FPWCaptureState& GetState() const { return State; }
	int32 GetIndex() const { return Index; }
	const FString& GetDisplayName() const { return DisplayName; }
	bool IsLinkedTo(const APWCapturePoint& Other) const { return (LinkMask & (1 << Other.Index)) != 0; }

	/** What keeps the shields up and the spawn rooms working. */
	UPWBaseEnergyComponent* GetEnergy() const { return Energy; }

	/** Whether this side holds a base next to this one, or has its home next to it. */
	bool IsReachableBy(EPWFaction Faction) const;

	/** Whether the use key at the console would do anything for this side. */
	bool CanUse(EPWFaction Faction) const { return State.CanUse(Faction, IsReachableBy(Faction)); }

	/** Server only. A soldier has held the use key for long enough. */
	void Use(EPWFaction Faction, const FString& PlayerName);

	/** Server only. Back to how the war began. */
	void ResetToStart();

	/** How close to the console a soldier must be to use it, and to hold up the other side's timer. */
	static constexpr double UseRange = 300.0;
	static constexpr double ContestRange = 2000.0;

private:
	bool IsEnemyOfAttackerNear() const;
	void UpdateLook();

	UFUNCTION()
	void OnRep_State() { UpdateLook(); }

	UPROPERTY(ReplicatedUsing = OnRep_State)
	FPWCaptureState State;

	UPROPERTY(Replicated)
	FString DisplayName;

	UPROPERTY(Replicated)
	int32 Index = 0;

	UPROPERTY(Replicated)
	int32 LinkMask = 0;

	/** The side whose home is next to this base. That side can always attack it. */
	UPROPERTY(Replicated)
	EPWFaction HomeOf = EPWFaction::None;

	EPWFaction StartHolder = EPWFaction::None;

	UPROPERTY(VisibleAnywhere, Category = "Worldside")
	TObjectPtr<UPWBaseEnergyComponent> Energy;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Flag;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Console;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Walls;

	/** Shown while the Compact holds the base. */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> SpawnTubes;

	/** Shown while the Brood holds the base. */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Nest;
};
