#include "PWMovementComponent.h"
#include "GameFramework/Character.h"
#include "PWCost.h"

namespace
{
	/** One move that the client has made and the server has not confirmed yet, with sprint added. */
	class FPWSavedMove : public FSavedMove_Character
	{
	public:
		virtual void Clear() override
		{
			FSavedMove_Character::Clear();
			bSprint = false;
		}

		virtual void SetMoveFor(ACharacter* Character, float InDeltaTime, FVector const& NewAccel, FNetworkPredictionData_Client_Character& ClientData) override
		{
			FSavedMove_Character::SetMoveFor(Character, InDeltaTime, NewAccel, ClientData);
			bSprint = CastChecked<UPWMovementComponent>(Character->GetCharacterMovement())->bWantsToSprint;
		}

		virtual bool CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* Character, float MaxDelta) const override
		{
			return bSprint == static_cast<const FPWSavedMove*>(NewMove.Get())->bSprint
				&& FSavedMove_Character::CanCombineWith(NewMove, Character, MaxDelta);
		}

		virtual uint8 GetCompressedFlags() const override
		{
			uint8 Flags = FSavedMove_Character::GetCompressedFlags();
			if (bSprint)
			{
				Flags |= FLAG_Custom_0;
			}
			return Flags;
		}

	private:
		bool bSprint = false;
	};

	class FPWPredictionData : public FNetworkPredictionData_Client_Character
	{
	public:
		explicit FPWPredictionData(const UCharacterMovementComponent& ClientMovement)
			: FNetworkPredictionData_Client_Character(ClientMovement)
		{
		}

		virtual FSavedMovePtr AllocateNewMove() override
		{
			return FSavedMovePtr(new FPWSavedMove());
		}
	};
}

UPWMovementComponent::UPWMovementComponent()
{
	MaxWalkSpeed = 450.0f;
	MaxWalkSpeedCrouched = 225.0f;
	SetCrouchedHalfHeight(60.0f);
	GetNavAgentPropertiesRef().bCanCrouch = true;
}

void UPWMovementComponent::SetSpeeds(float Walk, float Sprint)
{
	MaxWalkSpeed = Walk;
	SprintSpeed = Sprint;
}

void UPWMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	const FPWScopedCost Cost(EPWCost::Walking);
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
}

bool UPWMovementComponent::IsSprinting() const
{
	return bWantsToSprint && !bImmobile && !IsCrouching();
}

float UPWMovementComponent::GetMaxSpeed() const
{
	if (bImmobile)
	{
		return 0.0f;
	}
	// Falling counts too, so that a sprinting jump keeps its speed.
	if (IsSprinting() && (IsMovingOnGround() || IsFalling()))
	{
		return SprintSpeed;
	}
	return Super::GetMaxSpeed();
}

void UPWMovementComponent::UpdateFromCompressedFlags(uint8 Flags)
{
	Super::UpdateFromCompressedFlags(Flags);
	bWantsToSprint = (Flags & FSavedMove_Character::FLAG_Custom_0) != 0;
}

FNetworkPredictionData_Client* UPWMovementComponent::GetPredictionData_Client() const
{
	if (!ClientPredictionData)
	{
		UPWMovementComponent* MutableThis = const_cast<UPWMovementComponent*>(this);
		MutableThis->ClientPredictionData = new FPWPredictionData(*this);
	}
	return ClientPredictionData;
}
