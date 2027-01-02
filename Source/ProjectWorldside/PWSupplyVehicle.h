#pragma once

#include "CoreMinimal.h"
#include "PWVehicle.h"
#include "PWSupplyVehicle.generated.h"

class APWCapturePoint;

/**
 * An unarmed vehicle that carries energy to bases. It fills up in its side's home. In the courtyard of a base that its side
 * holds, the driver stops and presses the fire button. It then stands still and unloads until it is empty, the base is full,
 * or the driver presses again. The driver can get out meanwhile. The kinds are in PWVehicles.h.
 */
UCLASS(Abstract)
class APWSupplyVehicle : public APWVehicle
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;

	/** A full load is half of what a base holds, and takes 20 seconds to unload. */
	static constexpr float MaxCargo = 500.0f;
	static constexpr float LoadPerSecond = 50.0f;
	static constexpr float UnloadPerSecond = 25.0f;

	float GetCargo() const { return Cargo; }
	bool IsUnloading() const { return bUnloading; }

	/** The base of its own side whose courtyard it is in, or null. */
	APWCapturePoint* FindBase() const;

	/** Whether pressing the button would start to unload, apart from having to stop first. */
	bool CanUnload() const;

	/** Server only. Does nothing if it can't be done. */
	void SetUnloading(bool bUnload);

protected:
	virtual bool IsHeldStill() const override { return bUnloading; }

	/** For the constructors: a part that only shows while it unloads. */
	void SetUnloadingPart(UStaticMeshComponent* Part) { UnloadingPart = Part; }

private:
	void StopUnloading();

	UPROPERTY(Replicated)
	float Cargo = MaxCargo;

	UPROPERTY(Replicated)
	bool bUnloading = false;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> UnloadingPart;

	/** Server only, for the log: how much went into the base since it started. */
	float Unloaded = 0.0f;
	FString UnloadedInto;
};
