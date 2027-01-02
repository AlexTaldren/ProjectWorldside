#include "PWRiderComponent.h"
#include "CollisionQueryParams.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "PWCharacter.h"
#include "PWMovementComponent.h"
#include "PWPlayerController.h"
#include "PWSupplyVehicle.h"
#include "PWVehicle.h"
#include "PWWeaponComponent.h"
#include "ProjectWorldside.h"

namespace
{
	constexpr float LongestMove = 0.1f;
	constexpr int32 MovesPerMessage = 8;
	constexpr double SecondsPerDriveMessage = 1.0 / 60.0;
	constexpr double SecondsPerState = 0.05;
	constexpr double SilentSeconds = 0.5;
	constexpr double LookDistance = 40000.0;
}

FPWDriveInput FPWDriveMove::ToInput() const
{
	FPWDriveInput Input;
	Input.Forward = FMath::Clamp(Forward / 127.0, -1.0, 1.0);
	Input.Right = FMath::Clamp(Right / 127.0, -1.0, 1.0);
	Input.Up = FMath::Clamp(Up / 127.0, -1.0, 1.0);
	Input.AimYaw = FRotator::DecompressAxisFromShort(AimYaw);
	Input.AimPitch = FRotator::NormalizeAxis(FRotator::DecompressAxisFromShort(AimPitch));
	return Input;
}

UPWRiderComponent::UPWRiderComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

void UPWRiderComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UPWRiderComponent, Ride);
}

APWCharacter* UPWRiderComponent::GetSoldier() const
{
	return CastChecked<APWCharacter>(GetOwner());
}

double UPWRiderComponent::Now() const
{
	return GetWorld()->GetTimeSeconds();
}

APWVehicle* UPWRiderComponent::FindVehicle() const
{
	const APWCharacter* Soldier = GetSoldier();
	if (!Soldier->IsAlive() || IsRiding())
	{
		return nullptr;
	}
	APWVehicle* Nearest = nullptr;
	double NearestDistance = APWVehicle::EnterRange;
	for (TActorIterator<APWVehicle> It(GetWorld()); It; ++It)
	{
		const double Distance = It->DistanceToHull(Soldier->GetActorLocation());
		if (Distance < NearestDistance && It->IsAlive() && It->GetFaction() == Soldier->GetFaction() && It->FindFreeSeat() != INDEX_NONE)
		{
			NearestDistance = Distance;
			Nearest = *It;
		}
	}
	return Nearest;
}

void UPWRiderComponent::SetRide(APWVehicle* Vehicle, int32 Seat, const FVector& Exit)
{
	Ride.Vehicle = Vehicle;
	Ride.Seat = static_cast<uint8>(Seat);
	Ride.Exit = Exit;
	DriveAllowance = 0.3;
	LastDriveTime = Now();
	ApplyRide();
	GetOwner()->ForceNetUpdate();
}

void UPWRiderComponent::ApplyRide()
{
	APWVehicle* Vehicle = Ride.Vehicle;
	if (bApplied == (Vehicle != nullptr) && AppliedVehicle.Get() == Vehicle && (!Vehicle || AppliedSeat == Ride.Seat))
	{
		return;
	}
	APWCharacter* Soldier = GetSoldier();
	UCharacterMovementComponent* Movement = Soldier->GetCharacterMovement();
	const bool bWasRiding = bApplied;
	const bool bNewVehicle = AppliedVehicle.Get() != Vehicle;
	if (APWVehicle* Old = AppliedVehicle.Get())
	{
		Old->RemoveTickPrerequisiteComponent(this);
		if (Old->GetLocalDriver() == this)
		{
			Old->SetLocalDriver(nullptr);
		}
	}
	bApplied = Vehicle != nullptr;
	AppliedVehicle = Vehicle;
	AppliedSeat = Ride.Seat;
	Controls = FPWDriveInput();
	Pending.Reset();
	bTriggerHeld = false;
	bTriggerWasHeld = false;
	bHasAimPoint = false;

	if (!Vehicle)
	{
		Soldier->SetActorLocation(Ride.Exit, false, nullptr, ETeleportType::TeleportPhysics);
		Soldier->SetActorEnableCollision(true);
		Soldier->SetActorHiddenInGame(false);
		Movement->SetComponentTickEnabled(true);
		Movement->SetMovementMode(MOVE_Falling);
		return;
	}

	if (!bWasRiding)
	{
		Soldier->GetWeapon()->SetTriggerHeld(false);
		Soldier->StopJumping();
		Soldier->UnCrouch();
		Soldier->SetActorEnableCollision(false);
		Soldier->SetActorHiddenInGame(true);
		Movement->StopMovementImmediately();
		Movement->DisableMovement();
		Movement->SetComponentTickEnabled(false);
	}
	// The vehicle fires and draws after its riders have steered and aimed.
	Vehicle->AddTickPrerequisiteComponent(this);
	if (Soldier->IsLocallyControlled())
	{
		Vehicle->StartUsingGun(Ride.Seat);
		if (Ride.Seat == 0)
		{
			Vehicle->SetLocalDriver(this);
		}
		if (bNewVehicle)
		{
			Soldier->GetController()->SetControlRotation(FRotator(0.0, Vehicle->GetActorRotation().Yaw, 0.0));
		}
	}
}

void UPWRiderComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	ApplyRide(); // Catches a vehicle that vanished.
	KeepWalkingClock();
	APWVehicle* Vehicle = Ride.Vehicle;
	if (!Vehicle)
	{
		return;
	}
	APWCharacter* Soldier = GetSoldier();
	DriveAllowance = FMath::Min(0.5, DriveAllowance + DeltaTime);
	if (Soldier->IsLocallyControlled())
	{
		if (Ride.Seat == 0)
		{
			UpdateDriving(DeltaTime);
		}
		UpdateAim(DeltaTime);
		UpdateGun();
	}
	else if (Soldier->HasAuthority() && Ride.Seat == 0 && Now() - LastDriveTime > SilentSeconds)
	{
		Vehicle->Coast(DeltaTime); // The driver's connection has gone quiet.
	}
	Soldier->SetActorLocation(Vehicle->GetActorLocation(), false, nullptr, ETeleportType::TeleportPhysics);
}

void UPWRiderComponent::KeepWalkingClock()
{
	// The player's PC sends no steps on foot during a ride. The server would take that for a gap in the connection, move the
	// soldier's clock ahead by as long as the ride took, and then refuse the real steps for being too old. So tell it that
	// all is well during the ride, and after it until the first new step arrives.
	constexpr double LongestWait = 1.0;
	const APWCharacter* Soldier = GetSoldier();
	if (!Soldier->HasAuthority() || Soldier->IsLocallyControlled() || (!IsRiding() && Now() > WaitForStepUntil))
	{
		return;
	}
	FNetworkPredictionData_Server_Character* Data = Soldier->GetCharacterMovement()->GetPredictionData_Server_Character();
	if (!Data)
	{
		return;
	}
	if (IsRiding())
	{
		WaitForStepUntil = Now() + LongestWait;
		LastStepStamp = Data->CurrentClientTimeStamp;
	}
	else if (Data->CurrentClientTimeStamp != LastStepStamp)
	{
		WaitForStepUntil = 0.0;
		return;
	}
	Data->ServerTimeStamp = GetWorld()->GetTimeSeconds();
}

// --- Driving ---

void UPWRiderComponent::UpdateDriving(float Seconds)
{
	const FRotator View = GetSoldier()->GetControlRotation();
	FPWDriveMove Move;
	Move.Seconds = FMath::Min(Seconds, LongestMove);
	Move.Forward = static_cast<int8>(FMath::RoundToInt32(FMath::Clamp(Controls.Forward, -1.0, 1.0) * 127.0));
	Move.Right = static_cast<int8>(FMath::RoundToInt32(FMath::Clamp(Controls.Right, -1.0, 1.0) * 127.0));
	Move.Up = static_cast<int8>(FMath::RoundToInt32(FMath::Clamp(Controls.Up, -1.0, 1.0) * 127.0));
	Move.AimYaw = FRotator::CompressAxisToShort(View.Yaw);
	Move.AimPitch = FRotator::CompressAxisToShort(View.Pitch);
	Ride.Vehicle->DriveStep(Move.ToInput(), Move.Seconds);
	if (GetOwner()->HasAuthority())
	{
		return; // A bot on the server, or a player without one.
	}

	Move.Number = ++LastNumber;
	Pending.Add({ Move, Ride.Vehicle->GetState() });
	if (Pending.Num() > 200)
	{
		Pending.RemoveAt(0);
	}
	if (Now() < NextDriveMessage)
	{
		return;
	}
	NextDriveMessage = Now() + SecondsPerDriveMessage * 0.9;
	// Each message repeats the last few steps, so a lost one seldom matters.
	TArray<FPWDriveMove> Moves;
	for (int32 Index = FMath::Max(0, Pending.Num() - MovesPerMessage); Index < Pending.Num(); ++Index)
	{
		Moves.Add(Pending[Index].Move);
	}
	ServerDrive(Moves);
}

void UPWRiderComponent::ServerDrive_Implementation(const TArray<FPWDriveMove>& Moves)
{
	APWVehicle* Vehicle = Ride.Vehicle;
	if (!Vehicle || Ride.Seat != 0 || !Vehicle->IsAlive())
	{
		return;
	}
	for (int32 Index = 0; Index < FMath::Min(Moves.Num(), MovesPerMessage); ++Index)
	{
		const FPWDriveMove& Move = Moves[Index];
		if (Move.Number <= LastServerNumber || !FMath::IsFinite(Move.Seconds))
		{
			continue;
		}
		LastServerNumber = Move.Number;
		const double Seconds = FMath::Clamp(Move.Seconds, 0.0f, LongestMove);
		if (Seconds > DriveAllowance)
		{
			continue;
		}
		DriveAllowance -= Seconds;
		Vehicle->DriveStep(Move.ToInput(), Seconds);
		LastDriveTime = Now();
	}
	if (Now() - LastStateTime >= SecondsPerState)
	{
		LastStateTime = Now();
		const FPWDriveState& State = Vehicle->GetState();
		ClientDriveState(LastServerNumber, State.Location, State.Velocity, State.Yaw);
	}
}

void UPWRiderComponent::ClientDriveState_Implementation(uint32 Number, FVector Location, FVector Velocity, double Yaw)
{
	constexpr double CloseEnough = 10.0;
	constexpr double SpeedCloseEnough = 50.0;
	constexpr double YawCloseEnough = 1.0;
	APWVehicle* Vehicle = Ride.Vehicle;
	const int32 Found = Pending.IndexOfByPredicate([Number](const FPendingMove& Move) { return Move.Move.Number == Number; });
	if (!Vehicle || Ride.Seat != 0 || Found == INDEX_NONE)
	{
		return;
	}
	const FPWDriveState Guess = Pending[Found].After;
	Pending.RemoveAt(0, Found + 1);
	if (FVector::DistSquared(Guess.Location, Location) < CloseEnough * CloseEnough
		&& FVector::DistSquared(Guess.Velocity, Velocity) < SpeedCloseEnough * SpeedCloseEnough
		&& FMath::Abs(PWVehicleMath::TurnBetween(Guess.Yaw, Yaw)) < YawCloseEnough)
	{
		return;
	}

	UE_LOG(LogWorldside, Verbose, TEXT("VEHICLE CORRECTED by %.0f cm"), FVector::Dist(Guess.Location, Location));
	const FVector Shown = Vehicle->GetState().Location;
	FPWDriveState State;
	State.Location = Location;
	State.Velocity = Velocity;
	State.Yaw = Yaw;
	Vehicle->SetState(State);
	for (FPendingMove& Move : Pending)
	{
		Vehicle->DriveStep(Move.Move.ToInput(), Move.Move.Seconds);
		Move.After = Vehicle->GetState();
	}
	Vehicle->HideJumpFrom(Shown);
}

// --- Guns ---

void UPWRiderComponent::UpdateAim(float Seconds)
{
	APWVehicle* Vehicle = Ride.Vehicle;
	const int32 Seat = Ride.Seat;
	if (!Vehicle->IsArmed(Seat))
	{
		bInCone = true;
		return; // Passengers only look around.
	}
	FVector Target = AimPoint;
	if (!bHasAimPoint)
	{
		// The camera is behind the vehicle, so find what is under the crosshair, and point the gun at that.
		const FRotator View = GetSoldier()->GetControlRotation();
		const FVector Camera = Vehicle->GetCameraLocation(View);
		const FVector Forward = View.Vector();
		const FVector Pivot = Vehicle->GetGunPivot(Seat);
		// Skip what is between the camera and the vehicle.
		const FVector Start = Camera + Forward * FMath::Max(0.0, FVector::DotProduct(Pivot - Camera, Forward));
		Target = Camera + Forward * LookDistance;
		FHitResult Hit;
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(PWVehicleAim), false, Vehicle);
		if (GetWorld()->LineTraceSingleByChannel(Hit, Start, Target, ECC_Visibility, Params))
		{
			Target = Hit.ImpactPoint;
		}
		if (FVector::Dist(Target, Pivot) < Vehicle->GetGun(Seat).Rules.Barrel + 100.0)
		{
			Target = Pivot + Forward * LookDistance; // Too close to point at.
		}
	}
	Aim = (Target - Vehicle->GetGunPivot(Seat)).GetSafeNormal(UE_SMALL_NUMBER, Vehicle->GetActorForwardVector());
	bInCone = Vehicle->CanPoint(Seat, Aim);
	Vehicle->SetAim(Seat, Aim);

	SecondsToAimMessage -= Seconds;
	if (SecondsToAimMessage <= 0.0f && !GetOwner()->HasAuthority())
	{
		SecondsToAimMessage = 1.0f / 15.0f;
		ServerAim(Aim);
	}
}

void UPWRiderComponent::ServerAim_Implementation(FVector_NetQuantizeNormal Direction)
{
	const FVector Wanted = Direction.GetSafeNormal();
	if (Ride.Vehicle && !Wanted.IsZero() && !Wanted.ContainsNaN())
	{
		Ride.Vehicle->SetAim(Ride.Seat, Wanted);
	}
}

void UPWRiderComponent::Reload()
{
	if (Ride.Vehicle && Ride.Vehicle->IsArmed(Ride.Seat) && Ride.Vehicle->GetGun(Ride.Seat).Local.TryReload(Now()))
	{
		ServerReload();
	}
}

void UPWRiderComponent::ServerReload_Implementation()
{
	if (Ride.Vehicle)
	{
		Ride.Vehicle->GetGun(Ride.Seat).Server.TryReload(Now());
	}
}

void UPWRiderComponent::UpdateGun()
{
	APWVehicle* Vehicle = Ride.Vehicle;
	const bool bPressed = bTriggerHeld && !bTriggerWasHeld;
	bTriggerWasHeld = bTriggerHeld;
	if (!Vehicle->GetGun(Ride.Seat).Rules.bArmed)
	{
		const APWSupplyVehicle* Supply = Cast<APWSupplyVehicle>(Vehicle);
		if (Supply && bPressed)
		{
			ServerSetDeployed(!Supply->IsDeployed());
		}
		return;
	}
	FPWWeaponState& Gun = Vehicle->GetGun(Ride.Seat).Local;
	Gun.Update(Now());
	if (Gun.Ammo <= 0)
	{
		Reload();
	}
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	if (!bTriggerHeld || !bInCone || !GameState || !Vehicle->IsAlive() || !Gun.TryFire(Now()))
	{
		return;
	}
	const FVector Origin = Vehicle->GetMuzzle(Ride.Seat, Aim);
	// See UPWWeaponComponent::Fire for the time.
	ServerFire(Origin, Aim, GameState->GetServerWorldTimeSeconds() - GetWorld()->GetDeltaSeconds());
	if (GetNetMode() != NM_DedicatedServer)
	{
		Vehicle->ShowOwnShot(Ride.Seat, Origin, Aim);
	}
}

void UPWRiderComponent::ServerFire_Implementation(FVector_NetQuantize10 Origin, FVector_NetQuantizeNormal Direction, double ShotTime)
{
	constexpr double MaxOriginError = 800.0;
	APWVehicle* Vehicle = Ride.Vehicle;
	const FVector Wanted = Direction.GetSafeNormal();
	if (!Vehicle || !Vehicle->IsAlive() || !Vehicle->IsArmed(Ride.Seat) || Wanted.IsZero() || Wanted.ContainsNaN() || Origin.ContainsNaN() || !FMath::IsFinite(ShotTime))
	{
		return;
	}
	// The driver's PC is a little ahead of the server in a turn, so the cone is wider here.
	FPWWeaponState& Gun = Vehicle->GetGun(Ride.Seat).Server;
	if (!Vehicle->CanPoint(Ride.Seat, Wanted, 15.0) || !Gun.TryFire(Now()))
	{
		ClientSetAmmo(Gun.Ammo);
		return;
	}

	// Use the gunner's own muzzle only if it is close to the server's and not on the far side of a wall.
	FVector Start = Origin;
	FHitResult Wall;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(PWVehicleShotOrigin), false, Vehicle);
	if (FVector::DistSquared(Start, Vehicle->GetMuzzle(Ride.Seat, Wanted)) > MaxOriginError * MaxOriginError
		|| GetWorld()->LineTraceSingleByChannel(Wall, Vehicle->GetGunPivot(Ride.Seat), Start, ECC_Visibility, Params))
	{
		Start = Vehicle->GetGunPivot(Ride.Seat);
	}
	Vehicle->SetAim(Ride.Seat, Wanted);
	Vehicle->Launch(Ride.Seat, GetSoldier()->GetController(), Start, Wanted, ShotTime);
}

void UPWRiderComponent::ClientSetAmmo_Implementation(int32 Ammo)
{
	if (Ride.Vehicle)
	{
		Ride.Vehicle->GetGun(Ride.Seat).Local.Ammo = Ammo;
	}
}

void UPWRiderComponent::ClientConfirmHit_Implementation(bool bKilled)
{
	if (APWPlayerController* Player = GetSoldier()->GetController<APWPlayerController>())
	{
		Player->NotifyHitLanded(bKilled);
	}
}

void UPWRiderComponent::ServerSetDeployed_Implementation(bool bDeploy)
{
	APWSupplyVehicle* Supply = Cast<APWSupplyVehicle>(Ride.Vehicle);
	if (Supply && Ride.Seat == 0)
	{
		Supply->SetDeployed(bDeploy);
	}
}

// --- Seats ---

void UPWRiderComponent::SwapSeat()
{
	if (Ride.Vehicle)
	{
		ServerSwapSeat();
	}
}

void UPWRiderComponent::ServerSwapSeat_Implementation()
{
	if (Ride.Vehicle)
	{
		Ride.Vehicle->SwapSeat(*GetSoldier());
	}
}
