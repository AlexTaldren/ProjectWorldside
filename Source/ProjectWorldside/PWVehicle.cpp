#include "PWVehicle.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "Net/UnrealNetwork.h"
#include "PWBaseEnergyComponent.h"
#include "PWBattlefield.h"
#include "PWBlocks.h"
#include "PWCapturePoint.h"
#include "PWCharacter.h"
#include "PWGameMode.h"
#include "PWHealthComponent.h"
#include "PWHitRewindSubsystem.h"
#include "PWRiderComponent.h"
#include "ProjectWorldside.h"

namespace
{
	constexpr float WreckSeconds = 6.0f;
	constexpr float RepairSharePerSecond = 0.05f;
	constexpr float KillingDamage = 100000.0f;
}

APWVehicle::APWVehicle()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	// There are only a few vehicles, and they can be seen from far away.
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(30.0f);

	Ball = CreateDefaultSubobject<USphereComponent>(TEXT("Ball"));
	Ball->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Ball->SetCollisionObjectType(ECC_Vehicle);
	Ball->SetCollisionResponseToAllChannels(ECR_Ignore);
	Ball->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Block);
	Ball->SetGenerateOverlapEvents(false);
	RootComponent = Ball;

	Hull = CreateDefaultSubobject<UBoxComponent>(TEXT("Hull"));
	Hull->SetupAttachment(Ball);
	Hull->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Hull->SetCollisionObjectType(ECC_Vehicle);
	Hull->SetCollisionResponseToAllChannels(ECR_Ignore);
	Hull->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	Hull->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Hull->SetGenerateOverlapEvents(false);
	Hull->CanCharacterStepUpOn = ECB_No;

	Body = CreateDefaultSubobject<USceneComponent>(TEXT("Body"));
	Body->SetupAttachment(Ball);

	Health = CreateDefaultSubobject<UPWHealthComponent>(TEXT("Health"));
}

void APWVehicle::SetUp(EPWFaction InFaction, const FString& Name, float MaxHealth, float InSmallArmsShare, const FPWDriveRules& Rules)
{
	Faction = InFaction;
	DisplayName = Name;
	SmallArmsShare = InSmallArmsShare;
	Drive = Rules;
	Health->SetMaxHealth(MaxHealth);
	Ball->InitSphereRadius(static_cast<float>(Rules.Radius));
}

void APWVehicle::ShapeHull(const FVector& SizeInMetres, const FVector& Offset)
{
	HullHalfSize = SizeInMetres * 50.0;
	HullOffset = Offset;
	Hull->InitBoxExtent(HullHalfSize);
	Hull->SetRelativeLocation(Offset);
}

UStaticMeshComponent* APWVehicle::AddBlock(const FName& Name, const FVector& Location, const FVector& SizeInMetres, const FLinearColor& Color, USceneComponent* Parent)
{
	Blocks.Add(PWBlocks::Add(*this, Parent ? Parent : Body.Get(), Name, Location, SizeInMetres, false));
	BlockColors.Add(Color);
	return Blocks.Last();
}

USceneComponent* APWVehicle::AddSeat(const FPWGunRules& Rules)
{
	check(Guns.Num() < MaxGuns);
	FGun Gun;
	Gun.Rules = Rules;
	Gun.Local = Rules.Ammo;
	Gun.Local.Ammo = Gun.Local.MagazineSize;
	Gun.Server = Gun.Local;
	Gun.Server.Slack = 0.35;
	const int32 Seat = Guns.Add(Gun);
	AmmoLeft[Seat] = static_cast<uint8>(FMath::Min(255, Gun.Local.MagazineSize));

	USceneComponent* Part = CreateDefaultSubobject<USceneComponent>(Seat == 0 ? TEXT("FirstGun") : TEXT("SecondGun"));
	Part->SetupAttachment(Body);
	Part->SetRelativeLocation(Rules.Pivot);
	GunParts.Add(Part);
	return Part;
}

void APWVehicle::AddPassengers(int32 Count)
{
	check(Guns.Num() == MaxGuns && Guns.Num() + Count <= MaxSeats);
	FGun Gun;
	Gun.Rules.Name = TEXT("Passenger");
	Gun.Rules.bArmed = false;
	for (int32 Number = 0; Number < Count; ++Number)
	{
		Guns.Add(Gun);
	}
}

void APWVehicle::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APWVehicle, Net);
	DOREPLIFETIME(APWVehicle, TakenSeats);
	DOREPLIFETIME(APWVehicle, AmmoLeft);
}

void APWVehicle::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	// Bound here and not in BeginPlay, because a client can learn that a vehicle is a wreck before BeginPlay runs.
	Health->OnDied.AddUObject(this, &APWVehicle::HandleDestroyed);
	State.Location = GetActorLocation();
	State.Yaw = GetActorRotation().Yaw;
	for (FVector& Aim : Aims)
	{
		Aim = GetActorForwardVector();
	}
}

void APWVehicle::BeginPlay()
{
	Super::BeginPlay();
	for (int32 Index = 0; Index < Blocks.Num(); ++Index)
	{
		PWBlocks::Paint(Blocks[Index], IsAlive() ? BlockColors[Index] : FLinearColor(0.01f, 0.01f, 0.01f));
	}
}

void APWVehicle::EndPlay(const EEndPlayReason::Type Reason)
{
	if (HasAuthority() && Reason == EEndPlayReason::Destroyed)
	{
		for (int32 Seat = 0; Seat < MaxSeats; ++Seat)
		{
			if (APWCharacter* Rider = Riders[Seat])
			{
				Leave(*Rider);
			}
		}
	}
	Super::EndPlay(Reason);
}

bool APWVehicle::IsAlive() const
{
	return !Health->IsDead();
}

// --- Seats ---

int32 APWVehicle::FindFreeSeat(int32 After) const
{
	for (int32 Step = 1; Step <= Guns.Num(); ++Step)
	{
		const int32 Seat = (After + Step) % Guns.Num();
		if (!IsSeatTaken(Seat))
		{
			return Seat;
		}
	}
	return INDEX_NONE;
}

double APWVehicle::DistanceToHull(const FVector& Location) const
{
	const FVector Local = GetActorRotation().UnrotateVector(Location - GetHullCenter());
	const FVector Outside(
		FMath::Max(0.0, FMath::Abs(Local.X) - HullHalfSize.X),
		FMath::Max(0.0, FMath::Abs(Local.Y) - HullHalfSize.Y),
		FMath::Max(0.0, FMath::Abs(Local.Z) - HullHalfSize.Z));
	return Outside.Size();
}

void APWVehicle::UpdateTakenSeats()
{
	TakenSeats = 0;
	for (int32 Seat = 0; Seat < MaxSeats; ++Seat)
	{
		if (Riders[Seat])
		{
			TakenSeats = static_cast<uint8>(TakenSeats | (1 << Seat));
		}
	}
	ForceNetUpdate();
}

bool APWVehicle::Enter(APWCharacter& Soldier)
{
	const int32 Seat = FindFreeSeat();
	if (!HasAuthority() || !IsAlive() || !Soldier.IsAlive() || Soldier.IsRiding() || Soldier.GetFaction() != Faction
		|| Seat == INDEX_NONE || DistanceToHull(Soldier.GetActorLocation()) > EnterRange)
	{
		return false;
	}
	Riders[Seat] = &Soldier;
	UpdateTakenSeats();
	Soldier.GetRider()->SetRide(this, Seat, Soldier.GetActorLocation());
	UE_LOG(LogWorldside, Display, TEXT("VEHICLE ENTERED: %s took seat %d of a %s"),
		*APWGameMode::GetPlayerLabel(Soldier.GetController()), Seat + 1, *DisplayName);
	return true;
}

bool APWVehicle::SwapSeat(APWCharacter& Soldier)
{
	const int32 From = Soldier.GetRider()->GetSeat();
	const int32 To = FindFreeSeat(From);
	if (!HasAuthority() || Soldier.GetRider()->GetVehicle() != this || To == INDEX_NONE)
	{
		return false;
	}
	Riders[From] = nullptr;
	Riders[To] = &Soldier;
	UpdateTakenSeats();
	Soldier.GetRider()->SetRide(this, To, Soldier.GetActorLocation());
	return true;
}

void APWVehicle::Leave(APWCharacter& Soldier)
{
	if (!HasAuthority() || Soldier.GetRider()->GetVehicle() != this)
	{
		return;
	}
	Riders[Soldier.GetRider()->GetSeat()] = nullptr;
	UpdateTakenSeats();
	UE_LOG(LogWorldside, Display, TEXT("VEHICLE LEFT: %s got out of a %s"), *APWGameMode::GetPlayerLabel(Soldier.GetController()), *DisplayName);
	if (!Soldier.IsActorBeingDestroyed())
	{
		Soldier.GetRider()->SetRide(nullptr, 0, FindExit());
	}
}

FVector APWVehicle::FindExit() const
{
	constexpr float Radius = 34.0f;
	constexpr float HalfHeight = 90.0f;
	const FVector Center = GetHullCenter();
	const FRotator Facing = GetActorRotation();
	const double Side = HullHalfSize.Y + Radius + 20.0;
	const double End = HullHalfSize.X + Radius + 20.0;
	const double Top = HullHalfSize.Z + HalfHeight + 10.0;
	// Feet just above the bottom of the ball, which is where the ground is.
	const double Height = GetActorLocation().Z - Drive.Radius + HalfHeight + 5.0 - Center.Z;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(PWVehicleExit), false, this);
	FCollisionQueryParams WithHull(SCENE_QUERY_STAT(PWVehicleExit), false);
	const double Apart = 2.0 * Radius + 20.0; // Room for a whole squad that gets out at once.
	for (const FVector& Offset : { FVector(0, -Side, Height), FVector(0, Side, Height), FVector(-Apart, -Side, Height), FVector(-Apart, Side, Height),
		FVector(Apart, -Side, Height), FVector(Apart, Side, Height), FVector(-End, 0, Height), FVector(-End, -Apart, Height), FVector(-End, Apart, Height),
		FVector(End, 0, Height), FVector(0, 0, Top) })
	{
		const FVector Spot = Center + Facing.RotateVector(Offset);
		FHitResult Wall;
		if (!GetWorld()->LineTraceSingleByChannel(Wall, Center, Spot, ECC_Visibility, Params)
			&& !GetWorld()->OverlapBlockingTestByChannel(Spot, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Radius, HalfHeight), WithHull))
		{
			return Spot;
		}
	}
	return Center + FVector(0, 0, Top);
}

// --- Damage ---

FVector APWVehicle::GetHullCenter() const
{
	return GetActorLocation() + FRotator(0.0, GetActorRotation().Yaw, 0.0).RotateVector(HullOffset);
}

bool APWVehicle::TakeShot(float Damage, AController* Shooter)
{
	if (!Health->ApplyDamage(Damage))
	{
		return false;
	}
	UE_LOG(LogWorldside, Display, TEXT("VEHICLE DESTROYED: a %s of %s, by %s"), *DisplayName, PWFaction::Name(Faction),
		Shooter ? *APWGameMode::GetPlayerLabel(Shooter) : TEXT("the home defences"));
	for (int32 Seat = 0; Seat < MaxSeats; ++Seat)
	{
		if (APWCharacter* Rider = Riders[Seat])
		{
			Leave(*Rider);
			Rider->TakeShot(KillingDamage, Shooter);
		}
	}
	SetLifeSpan(WreckSeconds);
	BlowUp(Shooter);
	return true;
}

void APWVehicle::HandleDestroyed()
{
	for (UStaticMeshComponent* Block : Blocks)
	{
		PWBlocks::Paint(Block, FLinearColor(0.01f, 0.01f, 0.01f));
	}
	if (GetNetMode() != NM_DedicatedServer)
	{
		DrawDebugSphere(GetWorld(), GetHullCenter(), 500.0f, 12, FColor(255, 140, 30), false, 0.6f, 0, 6.0f);
	}
}

void APWVehicle::CrushEnemies()
{
	constexpr double CrushSpeed = 400.0;
	constexpr double Reach = 40.0;
	if (Drive.bFlies || State.Velocity.SizeSquared2D() < CrushSpeed * CrushSpeed)
	{
		return;
	}
	for (TActorIterator<APWCharacter> It(GetWorld()); It; ++It)
	{
		// Only what it drives towards: someone who runs into its side from behind is pushed away.
		if (It->IsAlive() && !It->IsRiding() && It->GetFaction() != Faction && DistanceToHull(It->GetActorLocation()) < Reach
			&& FVector::DotProduct(It->GetActorLocation() - GetHullCenter(), State.Velocity) > 0.0)
		{
			It->TakeShot(KillingDamage, Riders[0] ? Riders[0]->GetController() : nullptr);
		}
	}
}

// --- Movement ---

void APWVehicle::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (HasAuthority())
	{
		if (!Riders[0])
		{
			Coast(DeltaSeconds);
		}
		if (IsAlive())
		{
			CrushEnemies();
			if (APWBattlefield::GetHomeAt(State.Location) == Faction)
			{
				Health->Heal(Health->GetMaxHealth() * RepairSharePerSecond * DeltaSeconds);
			}
		}
		Net.Location = State.Location;
		Net.Velocity = State.Velocity;
		Net.Yaw = FRotator::CompressAxisToShort(State.Yaw);
		for (int32 Seat = 0; Seat < GunParts.Num(); ++Seat)
		{
			const FRotator Aim = Aims[Seat].Rotation();
			Net.AimYaw[Seat] = FRotator::CompressAxisToShort(Aim.Yaw);
			Net.AimPitch[Seat] = FRotator::CompressAxisToShort(Aim.Pitch);
			Guns[Seat].Server.Update(GetWorld()->GetTimeSeconds());
			AmmoLeft[Seat] = static_cast<uint8>(FMath::Min(255, Guns[Seat].Server.Ammo));
		}
	}
	else if (!LocalDriver.IsValid())
	{
		Follow(DeltaSeconds);
	}

	for (int32 Index = Rounds.Num() - 1; Index >= 0; --Index)
	{
		if (!Advance(Rounds[Index]))
		{
			Rounds.RemoveAtSwap(Index);
		}
	}
	if (GetNetMode() != NM_DedicatedServer)
	{
		UpdateLook(DeltaSeconds);
	}
}

void APWVehicle::SetState(const FPWDriveState& NewState)
{
	State = NewState;
	SetActorLocationAndRotation(State.Location, FRotator(0.0, State.Yaw, 0.0));
}

void APWVehicle::HideJumpFrom(const FVector& OldLocation)
{
	constexpr double TooFarToHide = 1000.0;
	JumpLeft += OldLocation - State.Location;
	if (JumpLeft.SizeSquared() > TooFarToHide * TooFarToHide)
	{
		JumpLeft = FVector::ZeroVector;
	}
}

void APWVehicle::DriveStep(const FPWDriveInput& Input, double Seconds)
{
	PWVehicleMath::Accelerate(Drive, IsHeldStill() ? FPWDriveInput() : Input, Seconds, State);
	MoveState(Seconds);
}

void APWVehicle::Coast(double Seconds)
{
	if (Drive.bFlies && !IsAlive())
	{
		State.Velocity.Z -= PWVehicleMath::Gravity * Seconds;
	}
	else
	{
		FPWDriveInput Input;
		Input.Up = -0.6;
		Input.AimYaw = State.Yaw;
		PWVehicleMath::Accelerate(Drive, Input, Seconds, State);
	}
	MoveState(Seconds);
}

bool APWVehicle::Sweep(const FVector& From, const FVector& Move, FHitResult& Hit) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PWVehicleMove), false, this);
	APWCapturePoint::IgnorePassableShields(GetWorld(), Faction, Params);
	FCollisionResponseParams Responses(ECR_Block);
	Responses.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	return GetWorld()->SweepSingleByChannel(Hit, From, From + Move, FQuat::Identity, ECC_Vehicle,
		FCollisionShape::MakeSphere(static_cast<float>(Drive.Radius)), Params, Responses);
}

void APWVehicle::MoveState(double Seconds)
{
	constexpr double Gap = 0.5; // Stay a little away from walls, so that the next step doesn't start inside one.
	constexpr double FloorSlope = 0.7;
	FHitResult Hit;

	// Ground vehicles first move level and then fall. Flyers do both at once.
	FVector Move = State.Velocity * Seconds;
	if (!Drive.bFlies)
	{
		Move.Z = 0.0;
	}
	for (int32 Try = 0; Try < 4 && !Move.IsNearlyZero(); ++Try)
	{
		if (!Sweep(State.Location, Move, Hit))
		{
			State.Location += Move;
			break;
		}
		FVector Away = Hit.Normal;
		if (!Drive.bFlies && Away.Z < FloorSlope)
		{
			Away = Away.GetSafeNormal2D();
		}
		if (Away.IsNearlyZero())
		{
			break;
		}
		if (Hit.bStartPenetrating)
		{
			State.Location += Away * (Hit.PenetrationDepth + Gap);
			continue;
		}
		State.Location = Hit.Location + Away * Gap;
		Move *= 1.0 - Hit.Time;
		const double Into = FVector::DotProduct(Move, Away);
		if (Into < 0.0)
		{
			Move -= Away * Into;
		}
		const double SpeedInto = FVector::DotProduct(State.Velocity, Away);
		if (SpeedInto < 0.0)
		{
			State.Velocity -= Away * SpeedInto;
		}
	}

	if (!Drive.bFlies)
	{
		const FVector Fall(0.0, 0.0, State.Velocity.Z * Seconds);
		if (!Sweep(State.Location, Fall, Hit))
		{
			State.Location += Fall;
		}
		else
		{
			if (!Hit.bStartPenetrating)
			{
				State.Location = Hit.Location;
			}
			State.Location.Z += Gap;
			State.Velocity.Z = 0.0;
		}
	}
	State.Location = APWBattlefield::KeepInside(State.Location, Drive.Radius);
	SetState(State);
}

void APWVehicle::OnRep_Net()
{
	NetTime = GetWorld()->GetTimeSeconds();
	for (int32 Seat = 0; Seat < GunParts.Num(); ++Seat)
	{
		Aims[Seat] = FRotator(FRotator::DecompressAxisFromShort(Net.AimPitch[Seat]), FRotator::DecompressAxisFromShort(Net.AimYaw[Seat]), 0.0).Vector();
	}
}

void APWVehicle::Follow(double Seconds)
{
	constexpr double LongestGuess = 0.25;
	constexpr double TooFar = 1500.0;
	constexpr double CatchUpRate = 15.0;
	if (NetTime <= 0.0)
	{
		return; // Nothing has arrived yet.
	}
	const double Age = FMath::Min(GetWorld()->GetTimeSeconds() - NetTime, LongestGuess);
	const FVector Place = Net.Location + Net.Velocity * Age;
	const double NetYaw = FRotator::DecompressAxisFromShort(Net.Yaw);
	const double Share = FVector::DistSquared(Place, State.Location) > TooFar * TooFar ? 1.0 : 1.0 - FMath::Exp(-CatchUpRate * Seconds);
	FPWDriveState Shown;
	// Move along at the vehicle's own speed, and blend away only the difference. Otherwise it would always lag behind.
	const FVector Ahead = State.Location + Net.Velocity * Seconds;
	Shown.Location = Ahead + (Place - Ahead) * Share;
	Shown.Velocity = Net.Velocity;
	Shown.Yaw = FRotator::NormalizeAxis(State.Yaw + PWVehicleMath::TurnBetween(State.Yaw, NetYaw) * Share);
	SetState(Shown);
}

void APWVehicle::UpdateLook(double Seconds)
{
	JumpLeft *= FMath::Exp(-10.0 * Seconds);
	FRotator WantedLean = FRotator::ZeroRotator;
	if (Drive.bFlies && IsAlive())
	{
		const FVector Local = GetActorRotation().UnrotateVector(State.Velocity);
		WantedLean.Pitch = Drive.bFliesWhereItLooks
			? FMath::RadiansToDegrees(FMath::Atan2(Local.Z, FMath::Max(500.0, FMath::Abs(Local.X)))) * 0.7
			: -LeanDegrees * Local.X / FMath::Max(1.0, Drive.TopSpeed);
		WantedLean.Roll = LeanDegrees * Local.Y / FMath::Max(1.0, Drive.StrafeSpeed);
	}
	Lean = FMath::RInterpTo(Lean, WantedLean, static_cast<float>(Seconds), 4.0f);
	Body->SetRelativeLocationAndRotation(GetActorRotation().UnrotateVector(JumpLeft), Lean);
	for (int32 Seat = 0; Seat < GunParts.Num(); ++Seat)
	{
		if (IsAlive())
		{
			GunParts[Seat]->SetWorldRotation(Aims[Seat].Rotation());
		}
	}
}

FVector APWVehicle::GetCameraLocation(const FRotator& View) const
{
	const FVector Start = Body->GetComponentLocation() + FVector(0.0, 0.0, CameraHeight);
	const FVector End = Start - View.Vector() * CameraDistance;
	FHitResult Wall;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PWVehicleCamera), false, this);
	APWCapturePoint::IgnorePassableShields(GetWorld(), Faction, Params);
	return GetWorld()->SweepSingleByChannel(Wall, Start, End, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(20.0f), Params)
		? Wall.Location : End;
}

// --- Guns ---

void APWVehicle::StartUsingGun(int32 Seat)
{
	if (!IsArmed(Seat))
	{
		return;
	}
	FPWWeaponState& Local = Guns[Seat].Local;
	Local.Ammo = FMath::Min<int32>(AmmoLeft[Seat], Local.MagazineSize);
	Local.ReloadEndTime = -1.0;
	Local.NextRegrowTime = GetWorld()->GetTimeSeconds() + Local.RegrowDelay;
}

FVector APWVehicle::GetGunPivot(int32 Seat) const
{
	return GetActorLocation() + FRotator(0.0, GetActorRotation().Yaw, 0.0).RotateVector(Guns[Seat].Rules.Pivot);
}

FVector APWVehicle::GetMuzzle(int32 Seat, const FVector& Direction) const
{
	return GetGunPivot(Seat) + Direction * Guns[Seat].Rules.Barrel;
}

bool APWVehicle::CanPoint(int32 Seat, const FVector& Direction, double ExtraDegrees) const
{
	const double Cone = Guns[Seat].Rules.Cone + ExtraDegrees;
	return Cone >= 180.0 || FVector::DotProduct(Direction, PWVehicleMath::Direction(State.Yaw, 0.0)) >= FMath::Cos(FMath::DegreesToRadians(Cone));
}

void APWVehicle::SetAim(int32 Seat, const FVector& Direction)
{
	if (Seat < MaxGuns && CanPoint(Seat, Direction))
	{
		Aims[Seat] = Direction;
	}
}

void APWVehicle::Launch(int32 Seat, AController* Shooter, const FVector& Origin, const FVector& Direction, double ShotTime)
{
	// As with spines: the round left when the gunner saw it leave, so it first catches up with the present.
	const double Now = GetWorld()->GetTimeSeconds();
	AddRound(Seat, Shooter, Origin, Direction, FMath::Clamp(ShotTime, Now - UPWHitRewindSubsystem::MaxRewindSeconds, Now), true);
	MulticastLaunch(static_cast<uint8>(Seat), Origin, Direction);
}

void APWVehicle::ShowOwnShot(int32 Seat, const FVector& Origin, const FVector& Direction)
{
	AddRound(Seat, nullptr, Origin, Direction, GetWorld()->GetTimeSeconds(), false);
}

void APWVehicle::MulticastLaunch_Implementation(uint8 Seat, FVector_NetQuantize10 Origin, FVector_NetQuantizeNormal Direction)
{
	if (GetNetMode() == NM_DedicatedServer || !Guns.IsValidIndex(Seat))
	{
		return;
	}
	// The gunner has already drawn their own shot.
	for (TActorIterator<APWCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsLocallyControlled() && It->GetRider()->GetVehicle() == this && It->GetRider()->GetSeat() == Seat)
		{
			return;
		}
	}
	AddRound(Seat, nullptr, Origin, Direction.GetSafeNormal(), GetWorld()->GetTimeSeconds(), false);
}

void APWVehicle::AddRound(int32 Seat, AController* Shooter, const FVector& Origin, const FVector& Direction, double StartTime, bool bReal)
{
	const FPWGunRules& Rules = Guns[Seat].Rules;
	FRound Round;
	Round.Gun = Seat;
	Round.Shooter = Shooter;
	Round.Position = Origin;
	Round.Velocity = Direction * Rules.Speed;
	Round.Time = StartTime;
	Round.EndTime = StartTime + Rules.FlightSeconds;
	Round.bReal = bReal;
	Rounds.Add(Round); // It starts to move in the next Tick.
}

bool APWVehicle::Advance(FRound& Round)
{
	constexpr double LongestStep = 1.0 / 30.0;
	const FPWGunRules& Rules = Guns[Round.Gun].Rules;
	const UPWHitRewindSubsystem* Hits = GetWorld()->GetSubsystem<UPWHitRewindSubsystem>();
	const double Target = FMath::Min(GetWorld()->GetTimeSeconds(), Round.EndTime);
	while (Round.Time < Target)
	{
		const double Step = FMath::Min(LongestStep, Target - Round.Time);
		const FVector Move = Round.Velocity * Step - FVector(0.0, 0.0, 0.5 * Rules.Gravity * Step * Step);
		const double Distance = Move.Size();
		const FVector Direction = Move / Distance;
		Round.Time += Step;
		Round.Velocity.Z -= Rules.Gravity * Step;

		const FPWShotResult Shot = Hits->TraceShot(*this, Round.Position, Direction, Distance, Round.Time);
		const bool bStopped = Shot.Victim || Shot.Vehicle || FVector::DistSquared(Shot.End, Round.Position + Move) > 1.0;
		if (Round.bReal)
		{
			if (bStopped)
			{
				Explode(Round, Direction, Shot);
			}
		}
		else
		{
			DrawDebugLine(GetWorld(), Round.Position, Shot.End, Rules.Color, false, 0.05f, 0, Rules.Thickness);
			if (bStopped && Rules.SplashRadius > 0.0)
			{
				DrawDebugSphere(GetWorld(), Shot.End, static_cast<float>(Rules.SplashRadius * 0.6), 8, Rules.Color, false, 0.3f, 0, 4.0f);
			}
			else if (bStopped)
			{
				DrawDebugPoint(GetWorld(), Shot.End, 10.0f, Rules.Color, false, 0.25f);
			}
		}
		if (bStopped)
		{
			return false;
		}
		Round.Position += Move;
	}
	return Round.Time < Round.EndTime;
}

void APWVehicle::Explode(const FRound& Round, const FVector& Direction, const FPWShotResult& Shot)
{
	const FPWGunRules& Rules = Guns[Round.Gun].Rules;
	AController* Shooter = Round.Shooter.Get();
	bool bHit = false;
	bool bKilled = false;
	if (Shot.Victim)
	{
		bHit = true;
		bKilled |= Shot.Victim->TakeShot(Rules.SoldierDamage, Shooter);
	}
	if (Shot.Vehicle && Shot.Vehicle->IsAlive())
	{
		bHit = true;
		UE_LOG(LogWorldside, Log, TEXT("VEHICLE HIT: %s hit a %s with a %s"), *APWGameMode::GetPlayerLabel(Shooter), *Shot.Vehicle->GetDisplayName(), *Rules.Name);
		bKilled |= Shot.Vehicle->TakeShot(Rules.VehicleDamage, Shooter);
	}
	if (UPWBaseEnergyComponent* Energy = UPWBaseEnergyComponent::FindFor(Shot.Wall))
	{
		Energy->TakeHeavyShot(Rules.VehicleDamage, Faction);
	}
	if (Rules.SplashRadius > 0.0)
	{
		const FVector Middle = Shot.End - Direction * 30.0; // Just outside whatever it hit.
		for (TActorIterator<APWCharacter> It(GetWorld()); It; ++It)
		{
			if (*It == Shot.Victim || !It->IsAlive() || It->IsRiding())
			{
				continue;
			}
			const float Damage = Rules.SplashDamage * static_cast<float>(PWVehicleMath::SplashShare(FVector::Dist(Middle, It->GetActorLocation()) - 34.0, Rules.SplashRadius));
			FHitResult Wall;
			const FCollisionQueryParams Params(SCENE_QUERY_STAT(PWSplash), false, *It);
			if (Damage > 0.0f && !GetWorld()->LineTraceSingleByChannel(Wall, Middle, It->GetActorLocation(), ECC_Visibility, Params))
			{
				bHit = true;
				bKilled |= It->TakeShot(Damage, Shooter);
			}
		}
		for (TActorIterator<APWVehicle> It(GetWorld()); It; ++It)
		{
			if (*It != Shot.Vehicle && *It != this && It->IsAlive())
			{
				const float Damage = Rules.SplashDamage * static_cast<float>(PWVehicleMath::SplashShare(It->DistanceToHull(Middle), Rules.SplashRadius));
				if (Damage > 0.0f)
				{
					bHit = true;
					bKilled |= It->TakeShot(Damage, Shooter);
				}
			}
		}
	}
	// The gunner may have got out, or even be somebody new by now.
	const APWCharacter* Gunner = bHit && Shooter ? Shooter->GetPawn<APWCharacter>() : nullptr;
	if (Gunner)
	{
		Gunner->GetRider()->ClientConfirmHit(bKilled);
	}
}
