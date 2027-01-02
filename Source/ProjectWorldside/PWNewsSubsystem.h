#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/ObjectKey.h"
#include "PWNewsSubsystem.generated.h"

class APWCharacter;
class APWPlayerController;
class UPackageMap;

/** One message to one player: where some soldiers are and what they fired. See UPWNewsSubsystem, which writes and reads it. */
USTRUCT()
struct FPWNews
{
	GENERATED_BODY()

	/** Small enough that one message always fits in one network packet. */
	static constexpr int32 MostBytes = 900;

	TArray<uint8> Bytes;

	bool NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess);
};

template <>
struct TStructOpsTypeTraits<FPWNews> : public TStructOpsTypeTraitsBase2<FPWNews>
{
	enum
	{
		WithNetSerializer = true
	};
};

/** A soldier as everyone else sees them. */
struct FPWSoldierNews
{
	FVector Location = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	float Yaw = 0.0f;
	bool bAlive = true;
	bool bCrouched = false;
	bool bFalling = false;
};

/**
 * Tells players about other soldiers, in place of Unreal's own replication, which takes too long in a big battle: it works
 * out what to send again for every pair of soldier and player.
 *
 * Here the server writes down everyone once in each frame. For each player it then picks the soldiers that matter most,
 * and sends them in a few bytes each. Those close by or near the crosshair come every time, and the others less often. What
 * doesn't fit in the messages waits, and waiting makes it matter more, so nobody is forgotten.
 *
 * Unreal still creates and removes soldiers, tells everyone when someone gets in or out of a vehicle, and tells each player
 * about their own soldier. For everyone else a soldier is dormant, which costs next to nothing.
 *
 * Run a server with -PWNews=0 to use only Unreal's replication, for comparison.
 */
UCLASS()
class UPWNewsSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;

	/** Every soldier calls these when they begin and end. On the server the first one gives them their number. */
	void AddSoldier(APWCharacter& Soldier);
	void RemoveSoldier(APWCharacter& Soldier);

	/** Server only. Shows a shot to the players near its path. Returns false if Unreal has to do it instead. */
	bool AddShot(const APWCharacter& Shooter, const FVector& Place, const FVector& Direction, double Length);

	/** On a player's PC: a message from the server has arrived. */
	void Read(const FPWNews& News);

	/** For scale tests: when this player was last sent news of this soldier, on the net driver's clock, or -1 if never. */
	double GetLastNewsTime(const APWPlayerController& Player, const APWCharacter& Soldier) const;

	/** How long a soldier stays visible on a player's PC without news. */
	static constexpr double SilentSeconds = 1.5;

private:
	static constexpr int32 MostSoldiers = 2048;

	/** One soldier in this frame. */
	struct FEntry
	{
		FVector Location;
		double RangeSquared;
		FVector3f Velocity;
		float Yaw;
		uint16 Id;
		uint8 Flags;
		int32 Group;
	};

	struct FShot
	{
		FVector Place;
		FVector Direction;
		FVector End;
		FVector ShooterLocation;
		double RangeSquared;
		uint16 Id;
		int32 Group;
	};

	/** What the server keeps for each player. */
	struct FReader
	{
		/** For each soldier's slot: how much news has piled up. At 1 it is time to send some. */
		TArray<float> Waiting;
		TArray<double> LastSent;

		TWeakObjectPtr<APWPlayerController> Player;
		FVector Eye = FVector::ZeroVector;
		FVector Aim = FVector::ForwardVector;
		uint16 OwnId = 0;
		int32 Group = INDEX_NONE;
		bool bActive = false;

		/** Each is an index in Entries or Shots, and how much it matters. */
		TArray<TPair<float, int32>> Picked;
		TArray<TPair<float, int32>> PickedShots;
		TArray<FPWNews> Messages;
	};

	bool CanSend() const;
	static int32 SlotOf(uint16 Id) { return Id % MostSoldiers; }
	static int32 GetGroup(const AActor* Soldier);

	void WriteDownSoldiers();
	void UpdateReaders();

	/** Runs for many players at once on different threads, so it may change nothing but the reader. */
	void Write(FReader& Reader, double Now) const;

	TArray<FEntry> Entries;
	TArray<FShot> Shots;
	TMap<TObjectKey<APWPlayerController>, TUniquePtr<FReader>> Readers;
	TArray<FReader*> Active;

	/** A soldier's number is their slot, plus how often the slot has been used, so that late news never goes to the next one. */
	TArray<int32> FreeSlots;
	TArray<uint8> TimesUsed;

	TMap<uint16, TWeakObjectPtr<APWCharacter>> Soldiers;
};
