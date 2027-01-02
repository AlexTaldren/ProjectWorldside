#pragma once

#include "CoreMinimal.h"
#include "PWEnergyRules.generated.h"

/**
 * The rules of a base's energy, kept free of actors so that they are easy to read and test. All numbers are first guesses.
 *
 * Heavy fire and spawning use energy up. At zero the power fails: the shields drop, soldiers
 * respawn there more slowly, and its pad makes no vehicles. Only losing the base stops its spawn rooms.
 * A supply truck that unloads in the courtyard brings it back. Soldiers in a home never need energy.
 */
USTRUCT()
struct FPWEnergyState
{
	GENERATED_BODY()

	static constexpr float Max = 1000.0f;

	/** After a power failure the base needs this much before anything works again, so that shields don't flicker. */
	static constexpr float Restart = 100.0f;

	/** A base that has just been taken has at least this much, so that its new owners can hold it until a truck comes. */
	static constexpr float Reserve = 250.0f;

	static constexpr float SoldierCost = 5.0f;
	static constexpr float VehicleCost = 50.0f;

	/** Energy lost for each point of damage that the shot would do to a vehicle. A tank shell costs about 10. */
	static constexpr float CostPerDamage = 0.03f;

	/** Guns weaker than this don't trouble a base. Machine guns are, and cannons, bile, rockets and acid are not. */
	static constexpr float HeavyDamage = 20.0f;

	UPROPERTY()
	float Energy = Max;

	UPROPERTY()
	bool bPowered = true;

	float GetMissing() const { return Max - Energy; }

	void Spend(float Amount) { Set(Energy - Amount); }
	void Add(float Amount) { Set(Energy + Amount); }

	void Set(float NewEnergy)
	{
		Energy = FMath::Clamp(NewEnergy, 0.0f, Max);
		bPowered = Energy > 0.0f && (bPowered || Energy >= Restart);
	}
};
