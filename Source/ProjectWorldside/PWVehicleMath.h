#pragma once

#include "CoreMinimal.h"

/**
 * How vehicles speed up, turn and fly, kept free of actors so that it is easy to read and test.
 * The driver's PC and the server both run this with the same numbers, so they agree on where a vehicle is.
 */

/** How one kind of vehicle moves. Speeds are in centimetres a second, and turning in degrees a second. */
struct FPWDriveRules
{
	bool bFlies = false;

	/** Forward follows the pilot's view up and down. Without this, only the climb keys change the height. */
	bool bFliesWhereItLooks = false;

	double TopSpeed = 0.0;
	double ReverseSpeed = 0.0;
	double StrafeSpeed = 0.0;
	double ClimbSpeed = 0.0;
	double Acceleration = 0.0;
	double Braking = 0.0;
	double TurnRate = 0.0;

	/** Vehicles are balls when they meet walls and the ground, so that turning never gets them stuck. */
	double Radius = 150.0;
};

/** What the driver is asking for. Each number is from -1 to 1. */
struct FPWDriveInput
{
	double Forward = 0.0;
	double Right = 0.0;
	double Up = 0.0;

	/** Where the pilot is looking, in degrees. Ground vehicles ignore it. */
	double AimYaw = 0.0;
	double AimPitch = 0.0;
};

struct FPWDriveState
{
	FVector Location = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	double Yaw = 0.0;
};

namespace PWVehicleMath
{
	constexpr double Gravity = 980.0;

	/** The shortest turn from one direction to another, from -180 to 180 degrees. */
	inline double TurnBetween(double From, double To)
	{
		double Turn = FMath::Fmod(To - From, 360.0);
		if (Turn > 180.0)
		{
			Turn -= 360.0;
		}
		else if (Turn < -180.0)
		{
			Turn += 360.0;
		}
		return Turn;
	}

	inline double Towards(double Current, double Wanted, double MaxChange)
	{
		return Current + FMath::Clamp(Wanted - Current, -MaxChange, MaxChange);
	}

	inline FVector Direction(double Yaw, double Pitch)
	{
		const double YawAngle = FMath::DegreesToRadians(Yaw);
		const double PitchAngle = FMath::DegreesToRadians(Pitch);
		return FVector(FMath::Cos(PitchAngle) * FMath::Cos(YawAngle), FMath::Cos(PitchAngle) * FMath::Sin(YawAngle), FMath::Sin(PitchAngle));
	}

	/** Changes the speed and direction for one step of time. Moving, and what gets in the way, come after this. */
	inline void Accelerate(const FPWDriveRules& Rules, const FPWDriveInput& Input, double Seconds, FPWDriveState& State)
	{
		const double ForwardSpeed = Input.Forward >= 0.0 ? Input.Forward * Rules.TopSpeed : Input.Forward * Rules.ReverseSpeed;
		if (Rules.bFlies)
		{
			const double MaxTurn = Rules.TurnRate * Seconds;
			State.Yaw = FRotator::NormalizeAxis(State.Yaw + FMath::Clamp(TurnBetween(State.Yaw, Input.AimYaw), -MaxTurn, MaxTurn));
			const FVector Wanted = Direction(State.Yaw, Rules.bFliesWhereItLooks ? Input.AimPitch : 0.0) * ForwardSpeed
				+ Direction(State.Yaw + 90.0, 0.0) * (Input.Right * Rules.StrafeSpeed)
				+ FVector(0.0, 0.0, Input.Up * Rules.ClimbSpeed);
			const FVector Change = Wanted - State.Velocity;
			const double Size = Change.Size();
			const double MaxChange = Rules.Acceleration * Seconds;
			State.Velocity = Size <= MaxChange ? Wanted : State.Velocity + Change * (MaxChange / Size);
			return;
		}

		State.Yaw = FRotator::NormalizeAxis(State.Yaw + Input.Right * Rules.TurnRate * Seconds);
		const FVector Forward = Direction(State.Yaw, 0.0);
		const double Speed = State.Velocity.X * Forward.X + State.Velocity.Y * Forward.Y;
		// Slowing down or changing direction uses the brakes.
		const bool bSpeedingUp = Speed * ForwardSpeed >= 0.0 && FMath::Abs(ForwardSpeed) > FMath::Abs(Speed);
		const double NewSpeed = Towards(Speed, ForwardSpeed, (bSpeedingUp ? Rules.Acceleration : Rules.Braking) * Seconds);
		// Tracks and legs grip, so there is no sideways slide.
		State.Velocity = FVector(Forward.X * NewSpeed, Forward.Y * NewSpeed, State.Velocity.Z - Gravity * Seconds);
	}

	/**
	 * Whether a straight line meets a box, and how far along it, from 0 at the start to 1 at the end.
	 * The box is turned around the vertical axis by Yaw. A line that starts inside the box meets it at 0.
	 */
	inline bool LineMeetsBox(const FVector& Start, const FVector& End, const FVector& Center, double Yaw, const FVector& HalfSize, double& OutAlong)
	{
		const FVector Forward = Direction(Yaw, 0.0);
		const auto ToLocal = [&](const FVector& Point)
		{
			const FVector Offset = Point - Center;
			return FVector(Offset.X * Forward.X + Offset.Y * Forward.Y, Offset.Y * Forward.X - Offset.X * Forward.Y, Offset.Z);
		};
		const FVector From = ToLocal(Start);
		const FVector Line = ToLocal(End) - From;
		double Enter = 0.0;
		double Leave = 1.0;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			if (FMath::Abs(Line[Axis]) < 1.e-6)
			{
				if (FMath::Abs(From[Axis]) > HalfSize[Axis])
				{
					return false;
				}
				continue;
			}
			const double First = (-HalfSize[Axis] - From[Axis]) / Line[Axis];
			const double Second = (HalfSize[Axis] - From[Axis]) / Line[Axis];
			Enter = FMath::Max(Enter, FMath::Min(First, Second));
			Leave = FMath::Min(Leave, FMath::Max(First, Second));
		}
		OutAlong = Enter;
		return Enter <= Leave;
	}

	/** How much of an explosion's damage reaches this far: all of it at the middle, none at the edge. */
	inline double SplashShare(double Distance, double Radius)
	{
		return Radius > 0.0 ? FMath::Clamp(1.0 - Distance / Radius, 0.0, 1.0) : 0.0;
	}
}
