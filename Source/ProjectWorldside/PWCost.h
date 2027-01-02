#pragma once

#include "CoreMinimal.h"
#include "HAL/PlatformTime.h"

/** What UPWScaleTestSubsystem times separately, on the game thread. */
enum class EPWCost : uint8
{
	/** Bots deciding what to do. People don't cost this. */
	BotBrains,
	/** Soldiers walking and falling. */
	Walking,
	/** Remembering where everyone was. */
	History,
	/** Checking what shots hit. */
	Shots,
	/** Doors and shields working out who is near them. */
	Gates,
	/** Telling players about other soldiers. Packing the messages is part of it, and sending the packets is not. */
	News,
	Count
};

/** Adds the time it lives to one kind of cost. It does nothing unless a scale test is running. */
struct FPWScopedCost
{
	explicit FPWScopedCost(EPWCost InKind)
		: Kind(InKind)
		, Start(bMeasuring ? FPlatformTime::Cycles64() : 0)
	{
	}

	~FPWScopedCost()
	{
		if (Start != 0)
		{
			Cycles[static_cast<int32>(Kind)] += FPlatformTime::Cycles64() - Start;
			++Calls[static_cast<int32>(Kind)];
		}
	}

	FPWScopedCost(const FPWScopedCost&) = delete;
	FPWScopedCost& operator=(const FPWScopedCost&) = delete;

	static inline bool bMeasuring = false;
	static inline uint64 Cycles[static_cast<int32>(EPWCost::Count)] = {};
	static inline int64 Calls[static_cast<int32>(EPWCost::Count)] = {};

private:
	EPWCost Kind;
	uint64 Start;
};
