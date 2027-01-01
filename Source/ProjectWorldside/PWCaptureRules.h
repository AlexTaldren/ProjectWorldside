#pragma once

#include "CoreMinimal.h"
#include "PWFaction.h"
#include "PWCaptureRules.generated.h"

/**
 * The rules of taking a base, kept free of actors so that they are easy to read and test. Times are in seconds.
 *
 * Someone holds the use key at the console (humans hack it, the Brood roots into it). That starts a timer.
 * The timer stands still while an enemy of the attackers is close by, and a defender can stop it at the console.
 * If it runs out, the base changes hands. A base can only be attacked from a base that is linked to it.
 */
USTRUCT()
struct FPWCaptureState
{
	GENERATED_BODY()

	/** Hacking is quick to start but slow to finish. Rooting is the other way round. */
	static constexpr float HoldSeconds(EPWFaction Faction) { return Faction == EPWFaction::Brood ? 6.0f : 4.0f; }
	static constexpr float TimerSeconds(EPWFaction Faction) { return Faction == EPWFaction::Brood ? 24.0f : 30.0f; }

	UPROPERTY()
	EPWFaction Holder = EPWFaction::None;

	/** The side whose timer is running, or None. */
	UPROPERTY()
	EPWFaction Attacker = EPWFaction::None;

	UPROPERTY()
	float SecondsLeft = 0.0f;

	/** True while an enemy of the attackers is close enough to stop the timer. */
	UPROPERTY()
	bool bContested = false;

	/** Whether holding the use key at the console would do anything for this side. */
	bool CanUse(EPWFaction Faction, bool bLinked) const
	{
		if (Faction == EPWFaction::None || Faction == Attacker)
		{
			return false;
		}
		return Faction == Holder ? Attacker != EPWFaction::None : bLinked;
	}

	/** Someone has held the key for long enough. Returns false if nothing changed. */
	bool Use(EPWFaction Faction, bool bLinked)
	{
		if (!CanUse(Faction, bLinked))
		{
			return false;
		}
		if (Faction == Holder)
		{
			StopAttack();
		}
		else
		{
			Attacker = Faction;
			SecondsLeft = TimerSeconds(Faction);
			bContested = false;
		}
		return true;
	}

	/** Runs the timer. Returns true at the moment the base changes hands. */
	bool Advance(float DeltaSeconds, bool bEnemyOfAttackerNear, bool bAttackerLinked)
	{
		if (Attacker == EPWFaction::None)
		{
			return false;
		}
		if (!bAttackerLinked)
		{
			StopAttack();
			return false;
		}
		bContested = bEnemyOfAttackerNear;
		if (bContested)
		{
			return false;
		}
		SecondsLeft -= DeltaSeconds;
		if (SecondsLeft > 0.0f)
		{
			return false;
		}
		Holder = Attacker;
		StopAttack();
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
		bContested = false;
	}
};
