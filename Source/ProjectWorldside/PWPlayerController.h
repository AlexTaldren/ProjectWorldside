#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "PWNewsSubsystem.h"
#include "PWPlayerController.generated.h"

class APWCharacter;
class UInputAction;
class UInputMappingContext;
class UPWRiderComponent;
struct FInputActionValue;

/** Turns keyboard and mouse into movement and shooting. The key bindings are made in code, so there are no input assets yet. */
UCLASS()
class APWPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	APWPlayerController();

	/** Where other soldiers are. Losing one of these does little harm, because the next is never far behind. */
	UFUNCTION(Client, Unreliable)
	void ClientNews(const FPWNews& News);

	/** Tells this player that their soldier died. */
	UFUNCTION(Client, Reliable)
	void ClientKilled(const FString& KillerName, bool bByOwnSide);

	/** The base where this player would appear has no power, so the wait is longer. */
	UFUNCTION(Client, Reliable)
	void ClientRespawnDelayed(float Seconds, const FString& BaseName);

	/** Tells this player that they killed someone on their own side. */
	UFUNCTION(Client, Reliable)
	void ClientKilledOwnSide(const FString& VictimName);

	/** Runs on this player's PC when the server confirms that one of their shots hit. */
	void NotifyHitLanded(bool bKilled);

	int32 GetHitsLanded() const { return HitsLanded; }

protected:
	virtual void SetupInputComponent() override;

private:
	void CreateInputBindings();

	void Move(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	void StartJump();
	void StopJump();
	void StopMove();
	void StartSprint() { bSprintHeld = true; }
	void StopSprint() { bSprintHeld = false; }
	void StartCrouch();
	void StopCrouch();
	void PressTrigger();
	void ReleaseTrigger();
	void Reload();
	void StartUse();
	void StopUse();
	void SwitchFaction();
	void SwapSeat();

	UFUNCTION(Server, Reliable)
	void ServerSwitchFaction();

	APWCharacter* GetSoldier() const;

	/** The controls of the vehicle that this player is in, or null on foot. */
	UPWRiderComponent* GetRider() const;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> InputContext;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> JumpAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> SprintAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> CrouchAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> FireAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ReloadAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> UseAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> SwitchFactionAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> SwapSeatAction;

	UPROPERTY(EditDefaultsOnly, Category = "Worldside")
	float LookSensitivity = 2.5f;

	int32 HitsLanded = 0;
	bool bSprintHeld = false;
};
