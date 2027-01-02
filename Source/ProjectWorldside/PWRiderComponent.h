#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/NetSerialization.h"
#include "PWVehicleMath.h"
#include "PWRiderComponent.generated.h"

class APWCharacter;
class APWVehicle;

/** Which vehicle a soldier is in. Sent as one piece, so that the seat and the exit always belong together. */
USTRUCT()
struct FPWRide
{
	GENERATED_BODY()

	/** Null while on foot. */
	UPROPERTY()
	TObjectPtr<APWVehicle> Vehicle;

	UPROPERTY()
	uint8 Seat = 0;

	/** Where the soldier stood when they last got out. */
	UPROPERTY()
	FVector_NetQuantize10 Exit = FVector::ZeroVector;
};

/** One step of driving. The driver's PC rounds the controls to this before it uses them, so the server gets the same result. */
USTRUCT()
struct FPWDriveMove
{
	GENERATED_BODY()

	UPROPERTY()
	uint32 Number = 0;

	UPROPERTY()
	float Seconds = 0.0f;

	UPROPERTY()
	int8 Forward = 0;

	UPROPERTY()
	int8 Right = 0;

	UPROPERTY()
	int8 Up = 0;

	UPROPERTY()
	uint16 AimYaw = 0;

	UPROPERTY()
	uint16 AimPitch = 0;

	FPWDriveInput ToInput() const;
};

/**
 * What a soldier does inside a vehicle: steering, aiming and firing. It lives on the soldier, because a player's PC
 * can only send messages through things that the player owns.
 *
 * The driver's PC moves the vehicle at once and keeps the steps that the server hasn't confirmed. The server works out the
 * same steps and sends back where that leads. If the two differ, the PC goes back to the server's place and repeats the rest.
 */
UCLASS()
class UPWRiderComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPWRiderComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	APWVehicle* GetVehicle() const { return Ride.Vehicle; }
	int32 GetSeat() const { return Ride.Seat; }
	bool IsRiding() const { return Ride.Vehicle != nullptr; }
	bool IsDriving() const { return IsRiding() && Ride.Seat == 0; }

	/** Server only. Use the functions of APWVehicle instead, which check the seats. */
	void SetRide(APWVehicle* Vehicle, int32 Seat, const FVector& Exit);

	/** The closest vehicle that this soldier could get into from here, or null. */
	APWVehicle* FindVehicle() const;

	// The controls, for the player on their own PC or a bot.

	void SetDrive(double Forward, double Right) { Controls.Forward = Forward; Controls.Right = Right; }
	void SetClimb(double Up) { Controls.Up = Up; }
	void SetTriggerHeld(bool bHeld) { bTriggerHeld = bHeld; }
	void Reload();
	void SwapSeat();

	/** Bots aim at a place instead of through a camera. */
	void SetAimPoint(const FVector& Place) { AimPoint = Place; bHasAimPoint = true; }

	/** Whether the gun can point where this player is looking. */
	bool IsInCone() const { return bInCone; }

	UFUNCTION(Client, Reliable)
	void ClientConfirmHit(bool bKilled);

private:
	struct FPendingMove
	{
		FPWDriveMove Move;

		/** Where the vehicle was after it. */
		FPWDriveState After;
	};

	UFUNCTION()
	void OnRep_Ride() { ApplyRide(); }

	UFUNCTION(Server, Unreliable)
	void ServerDrive(const TArray<FPWDriveMove>& Moves);

	/** Where the vehicle was after a step, as the server worked it out. Losing one of these does no harm. */
	UFUNCTION(Client, Unreliable)
	void ClientDriveState(uint32 Number, FVector Location, FVector Velocity, double Yaw);

	UFUNCTION(Server, Unreliable)
	void ServerAim(FVector_NetQuantizeNormal Direction);

	/** ShotTime is the server time that the gunner's screen was showing. */
	UFUNCTION(Server, Reliable)
	void ServerFire(FVector_NetQuantize10 Origin, FVector_NetQuantizeNormal Direction, double ShotTime);

	UFUNCTION(Server, Reliable)
	void ServerReload();

	UFUNCTION(Server, Reliable)
	void ServerSwapSeat();

	/** The driver of a supply vehicle has pressed the fire button. */
	UFUNCTION(Server, Reliable)
	void ServerSetUnloading(bool bUnload);

	/** The server refused a shot, so the gunner's ammo count is corrected. */
	UFUNCTION(Client, Reliable)
	void ClientSetAmmo(int32 Ammo);

	APWCharacter* GetSoldier() const;
	double Now() const;

	/** Hides the soldier and stops their own movement, or puts them back on their feet. Does nothing if that is done already. */
	void ApplyRide();

	/** Server only. Stops a ride from looking like a break in the player's connection. */
	void KeepWalkingClock();

	void UpdateDriving(float Seconds);
	void UpdateAim(float Seconds);
	void UpdateGun();

	UPROPERTY(ReplicatedUsing = OnRep_Ride)
	FPWRide Ride;

	/** What ApplyRide last did on this PC. */
	TWeakObjectPtr<APWVehicle> AppliedVehicle;
	int32 AppliedSeat = 0;
	bool bApplied = false;

	FPWDriveInput Controls;
	FVector Aim = FVector::ForwardVector;
	FVector AimPoint = FVector::ZeroVector;
	bool bHasAimPoint = false;
	bool bInCone = true;
	bool bTriggerHeld = false;
	bool bTriggerWasHeld = false;
	float SecondsToAimMessage = 0.0f;

	/** For the driver's own PC. */
	TArray<FPendingMove> Pending;
	uint32 LastNumber = 0;
	double NextDriveMessage = 0.0;

	/** For the server. The allowance stops a cheating driver from sending more time than has passed. */
	uint32 LastServerNumber = 0;
	double DriveAllowance = 0.0;
	double LastDriveTime = 0.0;
	double LastStateTime = 0.0;
	double WaitForStepUntil = 0.0;
	float LastStepStamp = 0.0f;
};
