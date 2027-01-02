#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "PWMovementComponent.generated.h"

/**
 * Unreal's walking movement plus sprinting. Sprint travels with each move the player sends, as jump and crouch do,
 * so the player sees it at once and the server still works out the movement itself.
 */
UCLASS()
class UPWMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UPWMovementComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual float GetMaxSpeed() const override;
	virtual void UpdateFromCompressedFlags(uint8 Flags) override;
	virtual FNetworkPredictionData_Client* GetPredictionData_Client() const override;

	bool IsSprinting() const;

	/** Call it from a soldier's constructor. */
	void SetSpeeds(float Walk, float Sprint);

	bool bWantsToSprint = false;

	/** Set on death. The body can still fall, but it can't walk. */
	bool bImmobile = false;

private:
	UPROPERTY(EditDefaultsOnly, Category = "Worldside")
	float SprintSpeed = 700.0f;
};
