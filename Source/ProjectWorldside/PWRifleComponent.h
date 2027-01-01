#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/NetSerialization.h"
#include "PWShotMath.h"
#include "PWRifleComponent.generated.h"

class APWCharacter;

/**
 * The Meridian Compact service rifle: automatic, hits at once, hard-hitting, with a big magazine and strong recoil.
 *
 * The player's PC fires straight away, so shooting never waits for the network. It tells the server where it aimed
 * and when. The server checks ammo, fire rate and position, traces the bullet itself, and alone decides what was hit.
 */
UCLASS()
class UPWRifleComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPWRifleComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** These are for the player who holds the rifle, on their own PC. */
	void SetTriggerHeld(bool bHeld) { bTriggerHeld = bHeld; }
	bool IsTriggerHeld() const { return bTriggerHeld; }
	void Reload();
	int32 GetAmmo() const { return LocalState.Ammo; }
	int32 GetMagazineSize() const { return LocalState.MagazineSize; }
	bool IsReloading() const;

private:
	void Fire();
	void DrawShot(const FVector& End) const;
	double Now() const;
	APWCharacter* GetSoldier() const;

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

	/** Shows the shot to everyone else nearby. Losing one of these does no harm. */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastShot(FVector_NetQuantize End);

	static constexpr float Damage = 25.0f;
	static constexpr double Range = 40000.0;
	static constexpr double RoundsPerMinute = 450.0;
	static constexpr double RecoilPitch = 0.6;
	static constexpr double RecoilYaw = 0.25;

	/** How far the claimed firing position can be from where the server has the shooter. */
	static constexpr double MaxOriginError = 200.0;

	/** The server uses ServerState, and the player's own PC uses LocalState. A player who hosts has both. */
	FPWRifleState ServerState;
	FPWRifleState LocalState;
	bool bTriggerHeld = false;
};
