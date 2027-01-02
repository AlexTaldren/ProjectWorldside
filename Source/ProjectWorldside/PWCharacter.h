#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "PWFaction.h"
#include "PWShotMath.h"
#include "PWCharacter.generated.h"

class UCameraComponent;
class UPWHealthComponent;
class UPWMovementComponent;
class UPWRiderComponent;
class UPWUseComponent;
class UPWWeaponComponent;
class USceneComponent;
class UStaticMeshComponent;

/**
 * A soldier on foot: first-person camera, health, a weapon, and a placeholder body that only other players see.
 * Each kind of soldier is a class of its own in PWSoldiers.h, which picks the weapon, speed and looks.
 */
UCLASS(Abstract)
class APWCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	APWCharacter(const FObjectInitializer& ObjectInitializer);

	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
	virtual void OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual bool IsNetRelevantFor(const AActor* RealViewer, const AActor* ViewTarget, const FVector& SrcLocation) const override;

	/** For scale tests only, see UPWScaleTestSubsystem. Above 1, soldiers are in this many groups that are never told of each other. */
	static int32 ScaleTestGroups;
	bool IsInOtherScaleTestGroup(const AActor* ViewTarget) const;

	UPWHealthComponent* GetHealth() const { return Health; }
	UPWWeaponComponent* GetWeapon() const { return Weapon; }
	UPWUseComponent* GetUse() const { return Use; }
	UPWRiderComponent* GetRider() const { return Rider; }
	EPWFaction GetFaction() const { return Faction; }
	UPWMovementComponent* GetSoldierMovement() const;
	bool IsAlive() const;

	/** Whether this soldier is inside a vehicle. Then they are hidden, and nothing can hurt them but the loss of the vehicle. */
	bool IsRiding() const;

	/** The end of the barrel: the one the player sees on their own screen, or the one on the body that others see. */
	FVector GetMuzzleLocation() const;

	/** Server only. Returns true if the damage killed this soldier. Shooter is null when nobody fired, as in an enemy home. */
	bool TakeShot(float Damage, AController* Shooter);

	/** Filled in by UPWHitRewindSubsystem on the server. */
	FPWHitHistory HitHistory;

protected:
	virtual bool CanJumpInternal_Implementation() const override;

	/** Adds a coloured block to the body that other players see. Call it from a constructor. The body is 180 cm tall, centred on zero. */
	UStaticMeshComponent* AddBodyBlock(const FName& Name, const FVector& Location, const FVector& SizeInMetres, const FLinearColor& Color);

	/** Sets the size, place and colour of both copies of the weapon. Call it from a constructor. */
	void ShapeGun(const FVector& SizeInMetres, const FVector& BodyLocation, const FLinearColor& Color);

	/** Fixed for each kind of body, so every PC knows it without being told. */
	EPWFaction Faction = EPWFaction::None;

private:
	void HandleDeath();

	/** Fits the camera and the placeholder body to standing, crouching or lying dead. */
	void UpdatePose();

	UPROPERTY(VisibleAnywhere, Category = "Worldside")
	TObjectPtr<UCameraComponent> Camera;

	/** Everything that other players see of the body hangs from this. */
	UPROPERTY(VisibleAnywhere, Category = "Worldside")
	TObjectPtr<USceneComponent> Body;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> BodyBlocks;

	TArray<FLinearColor> BodyColors;
	FLinearColor GunColor = FLinearColor::Gray;

	/** The gun in the player's own view. */
	UPROPERTY(VisibleAnywhere, Category = "Worldside")
	TObjectPtr<UStaticMeshComponent> ViewGun;

	/** The gun that other players see. */
	UPROPERTY(VisibleAnywhere, Category = "Worldside")
	TObjectPtr<UStaticMeshComponent> BodyGun;

	UPROPERTY(VisibleAnywhere, Category = "Worldside")
	TObjectPtr<UPWHealthComponent> Health;

	UPROPERTY(VisibleAnywhere, Category = "Worldside")
	TObjectPtr<UPWWeaponComponent> Weapon;

	UPROPERTY(VisibleAnywhere, Category = "Worldside")
	TObjectPtr<UPWUseComponent> Use;

	UPROPERTY(VisibleAnywhere, Category = "Worldside")
	TObjectPtr<UPWRiderComponent> Rider;
};
