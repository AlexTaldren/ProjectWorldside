#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "PWShotMath.h"
#include "PWCharacter.generated.h"

class UCameraComponent;
class UMaterialInterface;
class UPWHealthComponent;
class UPWMovementComponent;
class UPWRifleComponent;
class UStaticMeshComponent;

/** A soldier on foot: first-person camera, health, a rifle, and a placeholder body that only other players see. */
UCLASS()
class APWCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	APWCharacter(const FObjectInitializer& ObjectInitializer);

	virtual void PostInitializeComponents() override;
	virtual void OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;

	UPWHealthComponent* GetHealth() const { return Health; }
	UPWRifleComponent* GetRifle() const { return Rifle; }
	UPWMovementComponent* GetSoldierMovement() const;
	bool IsAlive() const;

	/** Colours the placeholder body. This only changes what this PC shows, so call it on every client. */
	void SetBodyColor(const FLinearColor& Color);

	/** The end of the barrel: the one the player sees on their own screen, or the one on the body that others see. */
	FVector GetMuzzleLocation() const;

	/** Server only. Returns true if the damage killed this soldier. */
	bool TakeShot(float Damage, AController* Shooter);

	/** Filled in by UPWHitRewindSubsystem on the server. */
	FPWHitHistory HitHistory;

protected:
	virtual bool CanJumpInternal_Implementation() const override;

private:
	void HandleDeath();
	void Paint(UStaticMeshComponent& Part, const FLinearColor& Color);

	/** Fits the camera and the placeholder body to standing, crouching or lying dead. */
	void UpdatePose();

	UPROPERTY(VisibleAnywhere, Category = "Worldside")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(VisibleAnywhere, Category = "Worldside")
	TObjectPtr<UStaticMeshComponent> PlaceholderBody;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> PaintMaterial;

	/** The gun in the player's own view. */
	UPROPERTY(VisibleAnywhere, Category = "Worldside")
	TObjectPtr<UStaticMeshComponent> ViewGun;

	/** The gun that other players see. */
	UPROPERTY(VisibleAnywhere, Category = "Worldside")
	TObjectPtr<UStaticMeshComponent> BodyGun;

	UPROPERTY(VisibleAnywhere, Category = "Worldside")
	TObjectPtr<UPWHealthComponent> Health;

	UPROPERTY(VisibleAnywhere, Category = "Worldside")
	TObjectPtr<UPWRifleComponent> Rifle;
};
