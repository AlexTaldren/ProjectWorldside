#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PWUseComponent.generated.h"

class APWCapturePoint;
class APWCharacter;

/** Lets a soldier hold the use key at a base's console, or press it to get in or out of a vehicle. The server measures how long it is held. */
UCLASS()
class UPWUseComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPWUseComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** For the player who owns this soldier, on their own PC, or for a bot on the server. */
	void SetHeld(bool bHeld);

	/** What SetHeld was last told. */
	bool IsHeld() const { return bWantsHeld; }

	/** The console within reach that this soldier can use now, or null. */
	APWCapturePoint* FindPoint() const;

	/** From 0 to 1. Only the server and the soldier's owner know this. */
	float GetProgress() const { return Progress; }

private:
	UFUNCTION(Server, Reliable)
	void ServerSetHeld(bool bHeld);

	APWCharacter* GetSoldier() const;

	UPROPERTY(Replicated)
	float Progress = 0.0f;

	/** Server only: what the progress is for. Walking to another console starts again. */
	TWeakObjectPtr<APWCapturePoint> UsedPoint;

	/** What this PC last asked for, and what the server was last told. */
	bool bWantsHeld = false;
	bool bServerHeld = false;

	/** Server only: when this soldier last got in or out of a vehicle. */
	double LastRideTime = -1000.0;
};
