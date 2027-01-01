#pragma once

#include "CoreMinimal.h"

/**
 * The rules behind shooting, kept free of actors so that they are easy to read and test.
 * Times are in seconds and distances in centimetres, like the rest of Unreal.
 */

/** Where one soldier or vehicle was over the last moments. The server uses it to check a shot against what the shooter saw. */
struct FPWHitHistory
{
	struct FSample
	{
		double Time = 0.0;
		FVector Center = FVector::ZeroVector;
		double HalfHeight = 0.0;

		/** Which way a vehicle faced, in degrees. Soldiers are round, so theirs is not recorded. */
		double Yaw = 0.0;
	};

	/** 64 samples at least 10 ms apart reach back 0.64 seconds or more. */
	static constexpr int32 Capacity = 64;
	static constexpr double MinSpacing = 0.01;

	void Add(double Time, const FVector& Center, double HalfHeight, double Yaw = 0.0)
	{
		if (Count > 0 && Time - Newest(0).Time < MinSpacing)
		{
			return;
		}
		Next = (Next + 1) % Capacity;
		Samples[Next].Time = Time;
		Samples[Next].Center = Center;
		Samples[Next].HalfHeight = HalfHeight;
		Samples[Next].Yaw = Yaw;
		if (Count < Capacity)
		{
			++Count;
		}
	}

	/** The position at a time, blended between samples. Times outside the history use its nearest end. False if it is empty. */
	bool At(double Time, FSample& Out) const
	{
		if (Count == 0)
		{
			return false;
		}
		Out = Newest(0);
		for (int32 Age = 0; Age < Count; ++Age)
		{
			const FSample& Older = Newest(Age);
			if (Older.Time <= Time)
			{
				if (Age > 0)
				{
					const FSample& Newer = Newest(Age - 1);
					const double Alpha = (Time - Older.Time) / (Newer.Time - Older.Time);
					Out.Time = Time;
					Out.Center = Older.Center + (Newer.Center - Older.Center) * Alpha;
					Out.HalfHeight = Older.HalfHeight + (Newer.HalfHeight - Older.HalfHeight) * Alpha;
					Out.Yaw = Older.Yaw + FRotator::NormalizeAxis(Newer.Yaw - Older.Yaw) * Alpha;
				}
				return true;
			}
			Out = Older;
		}
		return true;
	}

private:
	/** 0 is the newest sample, 1 the one before it, and so on. */
	const FSample& Newest(int32 Age) const { return Samples[(Next - Age + Capacity) % Capacity]; }

	FSample Samples[Capacity];
	int32 Next = 0;
	int32 Count = 0;
};

/**
 * A client's estimate of the server's clock. Each time the server sends its clock, the client notes the difference
 * from its own. The middle value of the last second or so is used, so a stutter on either side can't pull it away.
 * Unreal's own estimate averages up to 250 readings, so one stutter can leave it wrong for many seconds.
 */
struct FPWServerClock
{
	static constexpr int32 Capacity = 11;

	void Add(double ServerTime, double LocalTime)
	{
		Offsets[Next] = ServerTime - LocalTime;
		Next = (Next + 1) % Capacity;
		if (Count < Capacity)
		{
			++Count;
		}

		// Sort a copy by insertion, and take the middle.
		double Sorted[Capacity];
		for (int32 Index = 0; Index < Count; ++Index)
		{
			int32 Slot = Index;
			for (; Slot > 0 && Sorted[Slot - 1] > Offsets[Index]; --Slot)
			{
				Sorted[Slot] = Sorted[Slot - 1];
			}
			Sorted[Slot] = Offsets[Index];
		}
		Offset = Sorted[Count / 2];
	}

	bool IsReady() const { return Count > 0; }
	double GetOffset() const { return Offset; }

private:
	double Offsets[Capacity] = {};
	double Offset = 0.0;
	int32 Next = 0;
	int32 Count = 0;
};

/**
 * Ammo, fire rate and reloading for one weapon. The player's PC and the server each keep their own copy.
 * Human weapons reload a whole magazine. Brood weapons have no reload: their spines grow back one at a time.
 * The server allows some Slack, because shots that left evenly spaced can arrive bunched up.
 * Slack never raises the average fire rate.
 */
struct FPWWeaponState
{
	int32 MagazineSize = 0;
	double SecondsPerShot = 0.0;
	double ReloadSeconds = 0.0;
	double Slack = 0.0;

	/** For weapons that regrow: the time for each round, and the wait after firing. Zero means it reloads instead. */
	double SecondsPerRegrow = 0.0;
	double RegrowDelay = 0.0;

	int32 Ammo = 0;
	double NextShotTime = 0.0;
	double ReloadEndTime = -1.0;
	double NextRegrowTime = 0.0;

	bool Regrows() const { return SecondsPerRegrow > 0.0; }

	bool IsReloading(double Now) const { return ReloadEndTime >= 0.0 && Now + Slack < ReloadEndTime; }

	/** Puts the new magazine in once the reload time has passed, or adds what has grown back. */
	void Update(double Now)
	{
		if (ReloadEndTime >= 0.0 && !IsReloading(Now))
		{
			Ammo = MagazineSize;
			ReloadEndTime = -1.0;
		}
		while (Regrows() && Ammo < MagazineSize && Now + Slack >= NextRegrowTime)
		{
			++Ammo;
			NextRegrowTime += SecondsPerRegrow;
		}
	}

	bool TryReload(double Now)
	{
		Update(Now);
		if (Regrows() || ReloadEndTime >= 0.0 || Ammo >= MagazineSize)
		{
			return false;
		}
		ReloadEndTime = Now + ReloadSeconds;
		return true;
	}

	bool TryFire(double Now)
	{
		Update(Now);
		if (ReloadEndTime >= 0.0 || Ammo <= 0 || Now + Slack < NextShotTime)
		{
			return false;
		}
		--Ammo;
		NextRegrowTime = Now + RegrowDelay;
		// A shot that is a little late doesn't delay the next one, so the fire rate doesn't depend on the frame rate.
		const bool bKeepRhythm = Now - NextShotTime < SecondsPerShot;
		NextShotTime = (bKeepRhythm ? NextShotTime : Now) + SecondsPerShot;
		return true;
	}
};
