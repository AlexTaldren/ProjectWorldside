#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/NetSerialization.h"
#include "PWShotMath.h"
#include "PWWeaponComponent.generated.h"

class APWCharacter;
class APWVehicle;

/**
 * What every hand-held weapon shares: the trigger, ammo, and the server's checks. Each weapon decides what a shot does.
 *
 * The player's PC fires straight away, so shooting never waits for the network. It tells the server where it aimed
 * and when. The server checks ammo, fire rate and position, follows the shot itself, and alone decides what was hit.
 */
UCLASS(Abstract)
class UPWWeaponComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPWWeaponComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** These are for the player who holds the weapon, on their own PC. */
	void SetTriggerHeld(bool bHeld) { bTriggerHeld = bHeld; }
	bool IsTriggerHeld() const { return bTriggerHeld; }
	void Reload();
	int32 GetAmmo() const { return LocalState.Ammo; }
	int32 GetMagazineSize() const { return LocalState.MagazineSize; }
	bool IsReloading() const;
	bool Regrows() const { return LocalState.Regrows(); }

	/** On a player's PC: someone else fired this weapon. What Place is depends on the weapon, and comes from LaunchShot. */
	virtual void ShowOthersShot(const FVector& Place, const FVector& Direction) {}

	/** Where to aim to hit this target, allowing for the time the shot takes to fly and how far it drops. For bots. */
	virtual FVector GetAimPoint(const AActor& Target) const;

protected:
	/** Call this from the constructor of each weapon, with its magazine size and times. */
	void SetUp(const FPWWeaponState& Rules);

	/** On the shooter's own PC: shows their shot at once. */
	virtual void ShowOwnShot(const FVector& Origin, const FVector& Direction) {}

	/** On the server: a shot that passed the checks. ShotTime is the server time that the shooter's screen was showing. */
	virtual void LaunchShot(const FVector& Origin, const FVector& Direction, double ShotTime) {}

	/** On the server: hurts a soldier that a shot hit, and tells the shooter. */
	void HitSoldier(APWCharacter& Victim, double Distance, double RewindSeconds);

	/** On the server: hurts a vehicle that a shot hit, as far as its armour lets through, and tells the shooter. */
	void HitVehicle(APWVehicle& Vehicle);

	double Now() const;
	APWCharacter* GetSoldier() const;

	float Damage = 0.0f;

	/** How far the aim jumps with each shot, in degrees. */
	double RecoilPitch = 0.0;
	double RecoilYaw = 0.0;

private:
	void Fire();

	/** ShotTime is the server time that the shooter's screen was showing. */
	UFUNCTION(Server, Reliable)
	void ServerFire(FVector_NetQuantize10 Origin, FVector_NetQuantizeNormal Direction, double ShotTime);

	UFUNCTION(Server, Reliable)
	void ServerReload();

	/** The server refused a shot, so the player's ammo count is corrected. */
	UFUNCTION(Client, Reliable)
	void ClientSetAmmo(int32 Ammo);

	UFUNCTION(Client, Reliable)
	void ClientConfirmHit(bool bKilled);

	/** How far the claimed firing position can be from where the server has the shooter. */
	static constexpr double MaxOriginError = 200.0;

	/** The server uses ServerState, and the player's own PC uses LocalState. A player who hosts has both. */
	FPWWeaponState ServerState;
	FPWWeaponState LocalState;
	bool bTriggerHeld = false;
};
