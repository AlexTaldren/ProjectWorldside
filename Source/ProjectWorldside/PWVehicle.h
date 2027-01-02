#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/Actor.h"
#include "PWFaction.h"
#include "PWShotMath.h"
#include "PWVehicleMath.h"
#include "PWVehicle.generated.h"

class APWCharacter;
class UBoxComponent;
class UPWHealthComponent;
class UPWRiderComponent;
class USceneComponent;
class USphereComponent;
class UStaticMeshComponent;
struct FPWShotResult;

/** One gun of a vehicle, and what its shots do. Every vehicle shot takes time to fly. */
struct FPWGunRules
{
	FString Name;

	/** False for the seat of a vehicle without a gun. */
	bool bArmed = true;

	/** Magazine, fire rate, and reloading or regrowing. */
	FPWWeaponState Ammo;

	float SoldierDamage = 0.0f;
	float VehicleDamage = 0.0f;

	/** The explosion. It hurts less further out, and walls stop it. */
	float SplashDamage = 0.0f;
	double SplashRadius = 0.0;

	double Speed = 10000.0;
	double Gravity = 0.0;
	double FlightSeconds = 3.0;

	/** How far from straight ahead it can point, in degrees. 180 is all the way round. */
	double Cone = 180.0;

	/** Where it turns, measured from the middle of the vehicle, and how far the barrel reaches from there. */
	FVector Pivot = FVector::ZeroVector;
	double Barrel = 200.0;

	FColor Color = FColor::Yellow;
	float Thickness = 4.0f;
};

/** What everyone is told about where a vehicle is and where its guns point. */
USTRUCT()
struct FPWVehicleNet
{
	GENERATED_BODY()

	UPROPERTY()
	FVector_NetQuantize10 Location = FVector::ZeroVector;

	UPROPERTY()
	FVector_NetQuantize10 Velocity = FVector::ZeroVector;

	UPROPERTY()
	uint16 Yaw = 0;

	UPROPERTY()
	uint16 AimYaw[2] = { 0, 0 };

	UPROPERTY()
	uint16 AimPitch[2] = { 0, 0 };
};

/**
 * A vehicle, or a creature big enough to ride. The kinds are in PWVehicles.h, which picks their numbers and looks.
 *
 * Seat 0 steers and has the first gun. Seat 1, if there is one, has the second gun. Any others are for passengers. Whoever rides stays the same soldier,
 * hidden and carried along, and UPWRiderComponent passes their controls on. The driver's PC moves the vehicle straight
 * away, the server works out the same movement itself, and everyone else sees a smoothed copy.
 */
UCLASS(Abstract)
class APWVehicle : public AActor
{
	GENERATED_BODY()

public:
	APWVehicle();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual FVector GetVelocity() const override { return State.Velocity; }

	/** One bit of TakenSeats each. */
	static constexpr int32 MaxSeats = 8;

	/** Only the first seats can have a gun. The replicated arrays below and in FPWVehicleNet have this size too. */
	static constexpr int32 MaxGuns = 2;

	/** How close to the hull a soldier must be to get in. */
	static constexpr double EnterRange = 250.0;

	const FString& GetDisplayName() const { return DisplayName; }
	EPWFaction GetFaction() const { return Faction; }
	UPWHealthComponent* GetHealth() const { return Health; }
	bool IsAlive() const;
	bool Flies() const { return Drive.bFlies; }
	const FPWDriveRules& GetDriveRules() const { return Drive; }

	int32 GetSeatCount() const { return Guns.Num(); }
	bool IsSeatTaken(int32 Seat) const { return (TakenSeats & (1 << Seat)) != 0; }
	bool HasCrew() const { return TakenSeats != 0; }

	/** The first free seat after this one, going round, or -1. */
	int32 FindFreeSeat(int32 After = -1) const;

	/** Whether someone in this seat can shoot. */
	bool IsArmed(int32 Seat) const { return Guns[Seat].Rules.bArmed; }

	/** Made to bring soldiers to a fight. */
	bool IsTransport() const { return Guns.Num() > MaxGuns; }

	/** How far a place is from the outside of the hull. */
	double DistanceToHull(const FVector& Location) const;

	/** Server only. Each returns false if it can't be done. */
	bool Enter(APWCharacter& Soldier);
	bool SwapSeat(APWCharacter& Soldier);
	void Leave(APWCharacter& Soldier);

	/** Server only. Returns true if the damage destroyed this vehicle. Shooter is null when nobody fired. */
	bool TakeShot(float Damage, AController* Shooter);

	/** The box that shots are checked against. */
	FVector GetHullCenter() const;
	FVector GetHullHalfSize() const { return HullHalfSize; }

	/** Filled in by UPWHitRewindSubsystem on the server. */
	FPWHitHistory HitHistory;

	// Driving. The server and the driver's own PC call these.

	const FPWDriveState& GetState() const { return State; }

	/** One step of driving, including what gets in the way. */
	void DriveStep(const FPWDriveInput& Input, double Seconds);

	/** One step with nobody steering: ground vehicles brake, and flyers sink to the ground. */
	void Coast(double Seconds);

	/** On the driver's PC: start again from what the server said. */
	void SetState(const FPWDriveState& NewState);

	/** On the driver's PC: after a correction, hide the jump and let the picture catch up. */
	void HideJumpFrom(const FVector& OldLocation);

	/** On the driver's PC: this PC moves the vehicle, so what the server sends about its place is not used. */
	void SetLocalDriver(UPWRiderComponent* Rider) { LocalDriver = Rider; }
	const UPWRiderComponent* GetLocalDriver() const { return LocalDriver.Get(); }

	// Guns.

	struct FGun
	{
		FPWGunRules Rules;

		/** As with a soldier's weapon, the server uses one and the gunner's own PC uses the other. */
		FPWWeaponState Server;
		FPWWeaponState Local;
	};
	FGun& GetGun(int32 Seat) { return Guns[Seat]; }
	const FGun& GetGun(int32 Seat) const { return Guns[Seat]; }

	/** The gunner's own PC starts with the ammo that the last gunner left. */
	void StartUsingGun(int32 Seat);

	/** The gun's middle and the end of its barrel, when it points this way. */
	FVector GetGunPivot(int32 Seat) const;
	FVector GetMuzzle(int32 Seat, const FVector& Direction) const;

	/** Whether the gun can point this way. */
	bool CanPoint(int32 Seat, const FVector& Direction, double ExtraDegrees = 0.0) const;

	/** Points the gun. The server tells everyone else. */
	void SetAim(int32 Seat, const FVector& Direction);

	/** Server only: a shot that passed the checks. */
	void Launch(int32 Seat, AController* Shooter, const FVector& Origin, const FVector& Direction, double ShotTime);

	/** On the gunner's own PC: shows their shot at once. */
	void ShowOwnShot(int32 Seat, const FVector& Origin, const FVector& Direction);

	/** Where a rider's camera goes: behind and above, looking the way they look. */
	FVector GetCameraLocation(const FRotator& View) const;

protected:
	// For the constructors of the kinds of vehicle.

	void SetUp(EPWFaction InFaction, const FString& Name, float MaxHealth, float InSmallArmsShare, const FPWDriveRules& Rules);

	/** The box that stops soldiers and shots, in metres. Offset is from the middle of the vehicle. */
	void ShapeHull(const FVector& SizeInMetres, const FVector& Offset);

	/** Adds a coloured block. It hangs from the body, or from a gun so that it turns along. */
	UStaticMeshComponent* AddBlock(const FName& Name, const FVector& Location, const FVector& SizeInMetres, const FLinearColor& Color, USceneComponent* Parent = nullptr);

	/** Adds a seat with a gun, and returns the part that turns with it. */
	USceneComponent* AddSeat(const FPWGunRules& Rules);

	/** Adds seats without guns. Call it after AddSeat. */
	void AddPassengers(int32 Count);

	void SetCamera(double Distance, double Height) { CameraDistance = Distance; CameraHeight = Height; }

	/** Server only. Runs once when this vehicle is destroyed, after its riders are dead. */
	virtual void BlowUp(AController* Shooter) {}

	/** While this is true, the driver's controls do nothing and the vehicle brakes. */
	virtual bool IsHeldStill() const { return false; }

	/** How far flyers lean into their movement, in degrees. */
	double LeanDegrees = 0.0;

private:
	struct FRound
	{
		int32 Gun = 0;
		TWeakObjectPtr<AController> Shooter;
		FVector Position = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		double Time = 0.0;
		double EndTime = 0.0;

		/** The server's copy can hurt. The others are only for show. */
		bool bReal = false;
	};

	/** Shows the shot to everyone else nearby. Losing one of these does no harm. */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastLaunch(uint8 Seat, FVector_NetQuantize10 Origin, FVector_NetQuantizeNormal Direction);

	UFUNCTION()
	void OnRep_Net();

	void AddRound(int32 Seat, AController* Shooter, const FVector& Origin, const FVector& Direction, double StartTime, bool bReal);

	/** Flies a round up to now. Returns false once it has hit something or gone too far. */
	bool Advance(FRound& Round);

	/** Server only. */
	void Explode(const FRound& Round, const FVector& Direction, const FPWShotResult& Shot);

	bool Sweep(const FVector& From, const FVector& Move, FHitResult& Hit) const;

	/** Moves State along its velocity, sliding along whatever is in the way. */
	void MoveState(double Seconds);

	/** Server only. Runs over enemies on foot. */
	void CrushEnemies();

	/** Client only, for vehicles that someone else drives: glides towards where the server says it is. */
	void Follow(double Seconds);

	void UpdateLook(double Seconds);
	void HandleDestroyed();
	void UpdateTakenSeats();

	/** Somewhere next to the vehicle with room to stand. */
	FVector FindExit() const;

	/** The ball that meets walls, the ground and other vehicles. It is the root, and its middle is the vehicle's location. */
	UPROPERTY(VisibleAnywhere, Category = "Worldside")
	TObjectPtr<USphereComponent> Ball;

	/** Stops soldiers on foot, and hides what is behind it. */
	UPROPERTY(VisibleAnywhere, Category = "Worldside")
	TObjectPtr<UBoxComponent> Hull;

	/** Everything that is drawn hangs from this. */
	UPROPERTY(VisibleAnywhere, Category = "Worldside")
	TObjectPtr<USceneComponent> Body;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Blocks;

	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> GunParts;

	UPROPERTY(VisibleAnywhere, Category = "Worldside")
	TObjectPtr<UPWHealthComponent> Health;

	UPROPERTY(ReplicatedUsing = OnRep_Net)
	FPWVehicleNet Net;

	/** One bit for each seat. */
	UPROPERTY(Replicated)
	uint8 TakenSeats = 0;

	UPROPERTY(Replicated)
	uint8 AmmoLeft[2] = { 0, 0 };

	/** Server only: who sits where. */
	UPROPERTY()
	TObjectPtr<APWCharacter> Riders[8];

	TWeakObjectPtr<UPWRiderComponent> LocalDriver;

	TArray<FGun> Guns;
	TArray<FRound> Rounds;
	TArray<FLinearColor> BlockColors;
	FVector Aims[MaxGuns] = { FVector::ForwardVector, FVector::ForwardVector };

	FString DisplayName;
	EPWFaction Faction = EPWFaction::None;
	FPWDriveRules Drive;
	FPWDriveState State;
	FVector HullHalfSize = FVector(100.0);
	FVector HullOffset = FVector::ZeroVector;

	/** How much of a rifle's damage gets through. */
	float SmallArmsShare = 1.0f;

	double CameraDistance = 900.0;
	double CameraHeight = 250.0;

	/** When the newest Net arrived, and the picture's distance from the real place after a correction. */
	double NetTime = 0.0;
	FVector JumpLeft = FVector::ZeroVector;
	FRotator Lean = FRotator::ZeroRotator;

public:
	float GetSmallArmsShare() const { return SmallArmsShare; }
};
