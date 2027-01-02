#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PWHealthComponent.generated.h"

DECLARE_MULTICAST_DELEGATE(FPWOnDied);

/** Health for anything that can be shot. Only the server changes it, and everyone is told the result. */
UCLASS()
class UPWHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPWHealthComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Call it from an actor's constructor for bodies that heal by themselves, after a time without damage. */
	void EnableRegeneration(float PerSecond, float DelaySeconds);

	/** Call it from an actor's constructor for bodies that are tougher than a soldier. */
	void SetMaxHealth(float NewMaxHealth);

	/** Server only. Repairs or heals, up to the maximum. The dead stay dead. */
	void Heal(float Amount);

	/** Server only. Returns true if this damage was the killing blow. */
	bool ApplyDamage(float Damage);

	/** On a player's PC: the server says that this soldier is dead. Health itself is sent only to the soldier's owner. */
	void HearOfDeath();

	float GetHealth() const { return Health; }
	float GetMaxHealth() const { return MaxHealth; }
	bool IsDead() const { return Health <= 0.0f; }

	/** Runs once on the server and on each client when health reaches zero. */
	FPWOnDied OnDied;

private:
	UFUNCTION()
	void OnRep_Health(float OldHealth);

	/** Fixed for each kind of body, so every PC knows it without being told. */
	float MaxHealth = 100.0f;

	UPROPERTY(ReplicatedUsing = OnRep_Health)
	float Health = 100.0f;

	float RegenerationPerSecond = 0.0f;
	float RegenerationDelay = 0.0f;
	double LastDamageTime = -1000.0;
};
