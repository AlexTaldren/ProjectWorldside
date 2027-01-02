#include "PWNewsSubsystem.h"
#include "Async/ParallelFor.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "GameFramework/PlayerState.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PWCharacter.h"
#include "PWCost.h"
#include "PWMovementComponent.h"
#include "PWPlayerController.h"
#include "PWWeaponComponent.h"
#include "ProjectWorldside.h"

namespace
{
	constexpr int32 MessagesPerFrame = 2;
	constexpr int32 MostShots = 20;

	// A message: the place that the others are measured from, how many soldiers and shots, the soldiers, the shots.
	constexpr int32 HeaderBytes = 3 * sizeof(int32) + 2;
	constexpr int32 SoldierBytes = 2 + 3 * 2 + 3 + 1 + 1;
	constexpr int32 ShotBytes = 2 + 3 * 2 + 2 * 2;

	// In centimetres. A shot can end further away than soldiers can be seen.
	constexpr double SoldierStep = 1.0;
	constexpr double ShotStep = 2.0;
	constexpr double SpeedStep = 16.0;

	enum ENewsFlags : uint8
	{
		AliveFlag = 1,
		CrouchedFlag = 2,
		FallingFlag = 4
	};

	/** The part of the server's frames in which a soldier is sent, if there is room for everyone. */
	float GetShare(double DistanceSquared)
	{
		constexpr double CloseBy = 3000.0;
		constexpr double Halfway = 6000.0;
		constexpr double FarOff = 10000.0;
		return DistanceSquared < CloseBy * CloseBy ? 1.0f : DistanceSquared < Halfway * Halfway ? 0.5f : DistanceSquared < FarOff * FarOff ? 0.34f : 0.2f;
	}

	struct FWriter
	{
		uint8* At;

		template <typename T>
		void Put(T Value)
		{
			FMemory::Memcpy(At, &Value, sizeof(T));
			At += sizeof(T);
		}

		void PutPlace(const FVector& Offset, double Step)
		{
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				Put(static_cast<int16>(FMath::Clamp(FMath::RoundToInt32(Offset[Axis] / Step), -32767, 32767)));
			}
		}
	};

	struct FReadout
	{
		const uint8* At;

		template <typename T>
		T Take()
		{
			T Value;
			FMemory::Memcpy(&Value, At, sizeof(T));
			At += sizeof(T);
			return Value;
		}

		FVector TakePlace(double Step)
		{
			const double X = Take<int16>() * Step;
			const double Y = Take<int16>() * Step;
			const double Z = Take<int16>() * Step;
			return FVector(X, Y, Z);
		}
	};
}

bool FPWNews::NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess)
{
	uint16 Count = static_cast<uint16>(Bytes.Num());
	Ar << Count;
	if (Ar.IsLoading())
	{
		if (Ar.IsError() || Count > MostBytes)
		{
			Ar.SetError();
			bOutSuccess = false;
			return true;
		}
		Bytes.SetNumUninitialized(Count);
	}
	Ar.Serialize(Bytes.GetData(), Count);
	bOutSuccess = !Ar.IsError();
	return true;
}

TStatId UPWNewsSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPWNewsSubsystem, STATGROUP_Tickables);
}

void UPWNewsSubsystem::Deinitialize()
{
	Readers.Reset();
	Active.Reset();
	Soldiers.Reset();
	Super::Deinitialize();
}

bool UPWNewsSubsystem::CanSend() const
{
	static const bool bWanted = []
	{
		int32 Wanted = 1;
		FParse::Value(FCommandLine::Get(), TEXT("PWNews="), Wanted);
		return Wanted != 0;
	}();
	const UWorld* World = GetWorld();
	const UNetDriver* Driver = World->GetNetDriver();
	// Iris has no dormancy for single players.
	return bWanted && Driver && Driver->IsServer() && !Driver->IsUsingIrisReplication();
}

int32 UPWNewsSubsystem::GetGroup(const AActor* Soldier)
{
	const APawn* Pawn = Cast<APawn>(Soldier);
	const APlayerState* State = APWCharacter::ScaleTestGroups > 1 && Pawn ? Pawn->GetPlayerState() : nullptr;
	return State ? State->GetPlayerId() % APWCharacter::ScaleTestGroups : INDEX_NONE;
}

void UPWNewsSubsystem::AddSoldier(APWCharacter& Soldier)
{
	if (Soldier.HasAuthority() && CanSend())
	{
		if (TimesUsed.IsEmpty())
		{
			TimesUsed.SetNumZeroed(MostSoldiers);
			for (int32 Slot = MostSoldiers - 1; Slot > 0; --Slot) // Number 0 means none.
			{
				FreeSlots.Add(Slot);
			}
		}
		if (FreeSlots.IsEmpty())
		{
			return; // Unreal's own replication takes care of this one.
		}
		const int32 Slot = FreeSlots.Pop();
		constexpr int32 Rounds = 65536 / MostSoldiers;
		TimesUsed[Slot] = (TimesUsed[Slot] + 1) % Rounds;
		for (const auto& Pair : Readers)
		{
			Pair.Value->Waiting[Slot] = 1.0f;
			Pair.Value->LastSent[Slot] = -1.0;
		}
		Soldier.StartNews(static_cast<uint16>(TimesUsed[Slot] * MostSoldiers + Slot));
	}
	if (Soldier.GetNewsId() != 0)
	{
		Soldiers.Add(Soldier.GetNewsId(), &Soldier);
	}
}

void UPWNewsSubsystem::RemoveSoldier(APWCharacter& Soldier)
{
	const uint16 Id = Soldier.GetNewsId();
	const TWeakObjectPtr<APWCharacter>* Known = Soldiers.Find(Id);
	if (Id == 0 || !Known || Known->Get(true) != &Soldier)
	{
		return;
	}
	Soldiers.Remove(Id);
	if (Soldier.HasAuthority())
	{
		// At the other end, so that it is used again as late as possible.
		FreeSlots.Insert(SlotOf(Id), 0);
	}
}

bool UPWNewsSubsystem::AddShot(const APWCharacter& Shooter, const FVector& Place, const FVector& Direction, double Length)
{
	if (Shooter.GetNewsId() == 0)
	{
		return false;
	}
	FShot& Shot = Shots.AddDefaulted_GetRef();
	Shot.Place = Place;
	Shot.Direction = Direction;
	Shot.ShooterLocation = Shooter.GetActorLocation();
	Shot.End = Shot.ShooterLocation + Direction * Length;
	Shot.RangeSquared = Shooter.GetNetCullDistanceSquared();
	Shot.Id = Shooter.GetNewsId();
	Shot.Group = GetGroup(&Shooter);
	return true;
}

void UPWNewsSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!CanSend())
	{
		return;
	}
	const FPWScopedCost Cost(EPWCost::News);
	WriteDownSoldiers();
	UpdateReaders();
	const double Now = GetWorld()->GetNetDriver()->GetElapsedTime();
	ParallelFor(Active.Num(), [this, Now](int32 Index)
	{
		Write(*Active[Index], Now);
	});
	for (FReader* Reader : Active)
	{
		APWPlayerController* Player = Reader->Player.Get();
		for (const FPWNews& Message : Reader->Messages)
		{
			if (Player && !Message.Bytes.IsEmpty())
			{
				Player->ClientNews(Message);
			}
		}
	}
	Shots.Reset();
}

void UPWNewsSubsystem::WriteDownSoldiers()
{
	Entries.Reset();
	for (const TPair<uint16, TWeakObjectPtr<APWCharacter>>& Pair : Soldiers)
	{
		const APWCharacter* Soldier = Pair.Value.Get();
		if (!Soldier || Soldier->IsRiding())
		{
			continue; // Inside a vehicle they can't be seen.
		}
		FEntry& Entry = Entries.AddDefaulted_GetRef();
		Entry.Location = Soldier->GetActorLocation();
		Entry.RangeSquared = Soldier->GetNetCullDistanceSquared();
		Entry.Velocity = FVector3f(Soldier->GetVelocity());
		Entry.Yaw = static_cast<float>(Soldier->GetActorRotation().Yaw);
		Entry.Id = Pair.Key;
		Entry.Flags = static_cast<uint8>((Soldier->IsAlive() ? AliveFlag : 0) | (Soldier->IsCrouched() ? CrouchedFlag : 0)
			| (Soldier->GetSoldierMovement()->IsFalling() ? FallingFlag : 0));
		Entry.Group = GetGroup(Soldier);
	}
}

void UPWNewsSubsystem::UpdateReaders()
{
	for (const auto& Pair : Readers)
	{
		Pair.Value->bActive = false;
	}
	Active.Reset();
	for (UNetConnection* Connection : GetWorld()->GetNetDriver()->ClientConnections)
	{
		APWPlayerController* Player = Connection ? Cast<APWPlayerController>(Connection->PlayerController) : nullptr;
		if (!Player || Connection->GetConnectionState() != USOCK_Open || !Player->HasClientLoadedCurrentWorld())
		{
			continue;
		}
		TUniquePtr<FReader>& Reader = Readers.FindOrAdd(Player);
		if (!Reader)
		{
			Reader = MakeUnique<FReader>();
			Reader->Player = Player;
			Reader->Waiting.Init(1.0f, MostSoldiers);
			Reader->LastSent.Init(-1.0, MostSoldiers);
			Reader->Messages.SetNum(MessagesPerFrame);
		}
		FRotator View;
		Player->GetPlayerViewPoint(Reader->Eye, View);
		Reader->Aim = View.Vector();
		const AActor* Target = Player->GetViewTarget();
		const APWCharacter* Own = Cast<APWCharacter>(Target);
		Reader->OwnId = Own ? Own->GetNewsId() : 0;
		Reader->Group = GetGroup(Target);
		Reader->bActive = true;
		Active.Add(Reader.Get());
	}
	for (auto It = Readers.CreateIterator(); It; ++It)
	{
		if (!It->Value->bActive)
		{
			It.RemoveCurrent();
		}
	}
}

void UPWNewsSubsystem::Write(FReader& Reader, double Now) const
{
	const auto MattersMore = [](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key > B.Key; };
	// The angle around the crosshair in which soldiers are always sent, as the square of its cosine. It is about 4 degrees.
	constexpr double AimConeSquared = 0.995;

	Reader.Picked.Reset();
	for (int32 Index = 0; Index < Entries.Num(); ++Index)
	{
		const FEntry& Entry = Entries[Index];
		const FVector Offset = Entry.Location - Reader.Eye;
		const double DistanceSquared = Offset.SizeSquared();
		if (DistanceSquared > Entry.RangeSquared || Entry.Id == Reader.OwnId || Entry.Group != Reader.Group)
		{
			continue;
		}
		const double Along = FVector::DotProduct(Offset, Reader.Aim);
		const bool bAimedAt = Along > 0.0 && Along * Along > AimConeSquared * DistanceSquared;
		float& Waiting = Reader.Waiting[SlotOf(Entry.Id)];
		Waiting += bAimedAt ? 1.0f : GetShare(DistanceSquared);
		if (Waiting >= 1.0f)
		{
			Reader.Picked.Emplace(Waiting, Index);
		}
	}

	Reader.PickedShots.Reset();
	for (int32 Index = 0; Index < Shots.Num(); ++Index)
	{
		const FShot& Shot = Shots[Index];
		if (Shot.Id != Reader.OwnId && Shot.Group == Reader.Group && FVector::DistSquared(Shot.ShooterLocation, Reader.Eye) < Shot.RangeSquared)
		{
			// The closer its path, the more it matters.
			Reader.PickedShots.Emplace(static_cast<float>(-FMath::PointDistToSegmentSquared(Reader.Eye, Shot.ShooterLocation, Shot.End)), Index);
		}
	}
	if (Reader.PickedShots.Num() > MostShots)
	{
		Reader.PickedShots.Sort(MattersMore);
		Reader.PickedShots.SetNum(MostShots, EAllowShrinking::No);
	}

	constexpr int32 Room = FPWNews::MostBytes - HeaderBytes;
	constexpr int32 MostSoldiersEach = Room / SoldierBytes;
	const int32 ShotCount = Reader.PickedShots.Num();
	const int32 FirstRoom = (Room - ShotCount * ShotBytes) / SoldierBytes;
	const int32 MostPicked = FirstRoom + (MessagesPerFrame - 1) * MostSoldiersEach;
	if (Reader.Picked.Num() > MostPicked)
	{
		Reader.Picked.Sort(MattersMore);
		Reader.Picked.SetNum(MostPicked, EAllowShrinking::No);
	}

	const FIntVector Origin(FMath::RoundToInt32(Reader.Eye.X), FMath::RoundToInt32(Reader.Eye.Y), FMath::RoundToInt32(Reader.Eye.Z));
	int32 Next = 0;
	for (int32 Number = 0; Number < MessagesPerFrame; ++Number)
	{
		TArray<uint8>& Bytes = Reader.Messages[Number].Bytes;
		const int32 ShotsHere = Number == 0 ? ShotCount : 0;
		const int32 SoldiersHere = FMath::Min(Reader.Picked.Num() - Next, Number == 0 ? FirstRoom : MostSoldiersEach);
		if (ShotsHere + SoldiersHere == 0)
		{
			Bytes.Reset();
			continue;
		}
		Bytes.SetNumUninitialized(HeaderBytes + SoldiersHere * SoldierBytes + ShotsHere * ShotBytes, EAllowShrinking::No);
		FWriter Writer{ Bytes.GetData() };
		Writer.Put<int32>(Origin.X);
		Writer.Put<int32>(Origin.Y);
		Writer.Put<int32>(Origin.Z);
		Writer.Put<uint8>(static_cast<uint8>(SoldiersHere));
		Writer.Put<uint8>(static_cast<uint8>(ShotsHere));
		for (const int32 End = Next + SoldiersHere; Next < End; ++Next)
		{
			const FEntry& Entry = Entries[Reader.Picked[Next].Value];
			Writer.Put<uint16>(Entry.Id);
			Writer.PutPlace(Entry.Location - FVector(Origin), SoldierStep);
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				Writer.Put<int8>(static_cast<int8>(FMath::Clamp(FMath::RoundToInt32(Entry.Velocity[Axis] / SpeedStep), -127, 127)));
			}
			Writer.Put<uint8>(FRotator::CompressAxisToByte(Entry.Yaw));
			Writer.Put<uint8>(Entry.Flags);
			const int32 Slot = SlotOf(Entry.Id);
			Reader.Waiting[Slot] = 0.0f;
			Reader.LastSent[Slot] = Now;
		}
		for (int32 Index = 0; Index < ShotsHere; ++Index)
		{
			const FShot& Shot = Shots[Reader.PickedShots[Index].Value];
			const FRotator Direction = Shot.Direction.Rotation();
			Writer.Put<uint16>(Shot.Id);
			Writer.PutPlace(Shot.Place - FVector(Origin), ShotStep);
			Writer.Put<uint16>(FRotator::CompressAxisToShort(Direction.Yaw));
			Writer.Put<uint16>(FRotator::CompressAxisToShort(Direction.Pitch));
		}
		check(Writer.At == Bytes.GetData() + Bytes.Num());
	}
}

void UPWNewsSubsystem::Read(const FPWNews& News)
{
	if (News.Bytes.Num() < HeaderBytes)
	{
		return;
	}
	FReadout Readout{ News.Bytes.GetData() };
	const int32 X = Readout.Take<int32>();
	const int32 Y = Readout.Take<int32>();
	const int32 Z = Readout.Take<int32>();
	const FVector Origin(X, Y, Z);
	const int32 SoldierCount = Readout.Take<uint8>();
	const int32 ShotCount = Readout.Take<uint8>();
	if (News.Bytes.Num() != HeaderBytes + SoldierCount * SoldierBytes + ShotCount * ShotBytes)
	{
		return;
	}
	for (int32 Index = 0; Index < SoldierCount; ++Index)
	{
		const uint16 Id = Readout.Take<uint16>();
		FPWSoldierNews Soldier;
		Soldier.Location = Origin + Readout.TakePlace(SoldierStep);
		const double VelocityX = Readout.Take<int8>() * SpeedStep;
		const double VelocityY = Readout.Take<int8>() * SpeedStep;
		const double VelocityZ = Readout.Take<int8>() * SpeedStep;
		Soldier.Velocity = FVector(VelocityX, VelocityY, VelocityZ);
		Soldier.Yaw = static_cast<float>(FRotator::DecompressAxisFromByte(Readout.Take<uint8>()));
		const uint8 Flags = Readout.Take<uint8>();
		Soldier.bAlive = (Flags & AliveFlag) != 0;
		Soldier.bCrouched = (Flags & CrouchedFlag) != 0;
		Soldier.bFalling = (Flags & FallingFlag) != 0;
		// Unreal may not have created this soldier here yet.
		if (APWCharacter* Known = Soldiers.FindRef(Id).Get())
		{
			Known->HearNews(Soldier);
		}
	}
	for (int32 Index = 0; Index < ShotCount; ++Index)
	{
		const uint16 Id = Readout.Take<uint16>();
		const FVector Place = Origin + Readout.TakePlace(ShotStep);
		const double Yaw = FRotator::DecompressAxisFromShort(Readout.Take<uint16>());
		const double Pitch = FRotator::DecompressAxisFromShort(Readout.Take<uint16>());
		APWCharacter* Shooter = Soldiers.FindRef(Id).Get();
		if (Shooter && !Shooter->IsUnseen() && !Shooter->IsRiding() && !Shooter->IsLocallyControlled())
		{
			Shooter->GetWeapon()->ShowOthersShot(Place, FRotator(Pitch, Yaw, 0.0).Vector());
		}
	}
}

double UPWNewsSubsystem::GetLastNewsTime(const APWPlayerController& Player, const APWCharacter& Soldier) const
{
	const TUniquePtr<FReader>* Reader = Readers.Find(&Player);
	return Reader && Soldier.GetNewsId() != 0 ? (*Reader)->LastSent[SlotOf(Soldier.GetNewsId())] : -1.0;
}
