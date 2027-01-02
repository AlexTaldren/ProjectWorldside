#pragma once

#include "CoreMinimal.h"
#include "PWFaction.h"
#include "PWCaptureRules.generated.h"

/**
 * The rules of taking a place, kept free of actors so that they are easy to read and test. Times are in seconds.
 *
 * Someone holds the use key at the console for a while (humans hack it, the Brood roots into it).
 * - A tower changes hands at once. Anyone can take one at any time.
 * - At a main base that starts a timer of 15 minutes. The defenders have that long to take the control room back and use the
 *   console themselves. When it runs out, the base changes hands. A main base can only be attacked by a side that holds a main
 *   base linked to it and a tower next to it.
 * - A few soldiers can't take a main base by themselves. Starting the timer needs a number of attackers inside the walls. While
 *   fewer are there, it goes backwards, and the attack has failed once it is back at the start.
 */
USTRUCT()
struct FPWCaptureState
{
	GENERATED_BODY()

	/** How long to hold the key at a console. */
	static constexpr float HoldSeconds = 15.0f;
	static constexpr float MainBaseSeconds = 15.0f * 60.0f;

	/** Attackers that a main base takes in a full match. A smaller one needs this share of everyone in it, so that it still works. */
	static constexpr int32 AttackersInFullMatch = 5;
	static constexpr float ShareInSmallMatch = 0.25f;

	static int32 GetAttackersNeeded(int32 PlayersInMatch)
	{
		return FMath::Clamp(FMath::CeilToInt32(PlayersInMatch * ShareInSmallMatch), 1, AttackersInFullMatch);
	}

	UPROPERTY()
	EPWFaction Holder = EPWFaction::None;

	/** The side whose timer is running, or None. */
	UPROPERTY()
	EPWFaction Attacker = EPWFaction::None;

	UPROPERTY()
	float SecondsLeft = 0.0f;

	/** What the timer started from. */
	UPROPERTY()
	float SecondsInAll = 0.0f;

	/** The timer is going backwards, because too few attackers are in the base. */
	UPROPERTY()
	bool bLosing = false;

	/** Whether holding the use key at the console would do anything for this side. */
	bool CanUse(EPWFaction Faction, bool bLinked) const
	{
		if (Faction == EPWFaction::None || Faction == Attacker)
		{
			return false;
		}
		return Faction == Holder ? Attacker != EPWFaction::None : bLinked;
	}

	/** Someone has held the key for long enough. Timer is how long an attack then takes here, or 0. Returns false if nothing changed. */
	bool Use(EPWFaction Faction, bool bLinked, float Timer)
	{
		if (!CanUse(Faction, bLinked))
		{
			return false;
		}
		if (Faction == Holder)
		{
			StopAttack();
		}
		else if (Timer <= 0.0f)
		{
			Reset(Faction);
		}
		else
		{
			Attacker = Faction;
			SecondsLeft = Timer;
			SecondsInAll = Timer;
		}
		return true;
	}

	/** Runs the timer. Returns true at the moment the base changes hands. Attacker is None afterwards if the attack has failed. */
	bool Advance(float DeltaSeconds, bool bEnoughAttackers)
	{
		if (Attacker == EPWFaction::None)
		{
			return false;
		}
		bLosing = !bEnoughAttackers;
		if (bLosing)
		{
			SecondsLeft += DeltaSeconds;
			if (SecondsLeft >= SecondsInAll)
			{
				StopAttack();
			}
			return false;
		}
		SecondsLeft -= DeltaSeconds;
		if (SecondsLeft > 0.0f)
		{
			return false;
		}
		Reset(Attacker);
		return true;
	}

	void Reset(EPWFaction NewHolder)
	{
		Holder = NewHolder;
		StopAttack();
	}

private:
	void StopAttack()
	{
		Attacker = EPWFaction::None;
		SecondsLeft = 0.0f;
		SecondsInAll = 0.0f;
		bLosing = false;
	}
};
