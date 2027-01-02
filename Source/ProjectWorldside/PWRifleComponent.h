#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "PWWeaponComponent.h"
#include "PWRifleComponent.generated.h"

/** The Meridian Compact service rifle: automatic, hits at once, hard-hitting, with a big magazine and strong recoil. */
UCLASS()
class UPWRifleComponent : public UPWWeaponComponent
{
	GENERATED_BODY()

public:
	UPWRifleComponent();

	virtual void ShowOthersShot(const FVector& Place, const FVector& Direction) override { DrawShot(Place); }

protected:
	virtual void ShowOwnShot(const FVector& Origin, const FVector& Direction) override;
	virtual void LaunchShot(const FVector& Origin, const FVector& Direction, double ShotTime) override;

private:
	void DrawShot(const FVector& End) const;

	/** Shows the shot to everyone else nearby, when UPWNewsSubsystem doesn't. Losing one of these does no harm. */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastShot(FVector_NetQuantize End);

	static constexpr double Range = 40000.0;
	static constexpr double RoundsPerMinute = 450.0;
};
