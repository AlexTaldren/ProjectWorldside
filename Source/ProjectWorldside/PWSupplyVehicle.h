#pragma once

#include "CoreMinimal.h"
#include "PWVehicle.h"
#include "PWSupplyVehicle.generated.h"

class APWCapturePoint;

/**
 * An unarmed vehicle that carries energy to bases, after the ANT of Planetside 1. The driver stops and presses the fire button
 * to deploy it. In its side's home it then fills up, and in the courtyard of a base that its side holds it unloads. It stands
 * still until that is done or the driver presses again, and the driver can get out meanwhile. A loaded one blows up hard.
 * The kinds are in PWVehicles.h.
 */
UCLASS(Abstract)
class APWSupplyVehicle : public APWVehicle
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;

	/** As in Planetside 1, a full load is one and a half times what a base holds, so it can serve several. */
	static constexpr float MaxCargo = 1500.0f;
	static constexpr float LoadPerSecond = 50.0f;
	static constexpr float UnloadPerSecond = 50.0f;

	/** The explosion when it is destroyed with a full load. With less on board it is weaker. */
	static constexpr float BlastDamage = 300.0f;
	static constexpr double BlastRadius = 1200.0;

	float GetCargo() const { return Cargo; }
	bool IsDeployed() const { return bDeployed; }

	/** The base of its own side whose courtyard it is in, or null. */
	APWCapturePoint* FindBase() const;

	bool CanUnload() const;
	bool CanLoad() const;

	/** Server only. Does nothing if it can't be done. */
	void SetDeployed(bool bDeploy);

protected:
	virtual void BlowUp(AController* Shooter) override;
	virtual bool IsHeldStill() const override { return bDeployed; }

	/** For the constructors: a part that only shows while it is deployed. */
	void SetDeployedPart(UStaticMeshComponent* Part) { DeployedPart = Part; }

private:
	void PackUp();

	UPROPERTY(Replicated)
	float Cargo = 0.0f;

	UPROPERTY(Replicated)
	bool bDeployed = false;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> DeployedPart;

	/** Server only, for the log: how much went into the base since it started. */
	float Unloaded = 0.0f;
	FString UnloadedInto;
};
