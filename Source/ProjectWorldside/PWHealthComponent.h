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

	/** Server only. Returns true if this damage was the killing blow. */
	bool ApplyDamage(float Damage);

	float GetHealth() const { return Health; }
	float GetMaxHealth() const { return MaxHealth; }
	bool IsDead() const { return Health <= 0.0f; }

	/** Runs once on the server and on each client when health reaches zero. */
	FPWOnDied OnDied;

private:
	UFUNCTION()
	void OnRep_Health(float OldHealth);

	static constexpr float MaxHealth = 100.0f;

	UPROPERTY(ReplicatedUsing = OnRep_Health)
	float Health = MaxHealth;
};
