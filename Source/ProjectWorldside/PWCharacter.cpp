#include "PWCharacter.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Engine/NetDriver.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "PWBlocks.h"
#include "PWGameMode.h"
#include "PWHealthComponent.h"
#include "PWMovementComponent.h"
#include "PWNewsSubsystem.h"
#include "PWRiderComponent.h"
#include "PWUseComponent.h"
#include "PWVehicle.h"
#include "PWWeaponComponent.h"

int32 APWCharacter::ScaleTestGroups = 1;

APWCharacter::APWCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UPWMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	GetCapsuleComponent()->InitCapsuleSize(34.0f, 90.0f);
	BaseEyeHeight = 70.0f;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(0, 0, BaseEyeHeight));
	Camera->bUsePawnControlRotation = true;

	Body = CreateDefaultSubobject<USceneComponent>(TEXT("Body"));
	Body->SetupAttachment(GetCapsuleComponent());

	BodyGun = PWBlocks::Add(*this, Body, TEXT("BodyGun"), FVector::ZeroVector, FVector::OneVector, false);
	BodyGun->SetOwnerNoSee(true);

	ViewGun = PWBlocks::Add(*this, Camera, TEXT("ViewGun"), FVector(55, 16, -20), FVector::OneVector, false);
	ViewGun->SetOnlyOwnerSee(true);
	ViewGun->SetCastShadow(false);

	Health = CreateDefaultSubobject<UPWHealthComponent>(TEXT("Health"));
	// Each kind of soldier says which weapon this is.
	Weapon = CreateDefaultSubobject<UPWWeaponComponent>(TEXT("Weapon"));
	Use = CreateDefaultSubobject<UPWUseComponent>(TEXT("Use"));
	Rider = CreateDefaultSubobject<UPWRiderComponent>(TEXT("Rider"));
}

UStaticMeshComponent* APWCharacter::AddBodyBlock(const FName& Name, const FVector& Location, const FVector& SizeInMetres, const FLinearColor& Color)
{
	UStaticMeshComponent* Block = PWBlocks::Add(*this, Body, Name, Location, SizeInMetres, false);
	Block->SetOwnerNoSee(true);
	BodyBlocks.Add(Block);
	BodyColors.Add(Color);
	return Block;
}

void APWCharacter::ShapeGun(const FVector& SizeInMetres, const FVector& BodyLocation, const FLinearColor& Color)
{
	BodyGun->SetRelativeLocation(BodyLocation);
	BodyGun->SetRelativeScale3D(SizeInMetres);
	// Long and thin, so that its near end is out of view below the screen.
	ViewGun->SetRelativeScale3D(FVector(0.7, SizeInMetres.Y * 0.6, SizeInMetres.Z * 0.5));
	GunColor = Color;
}

void APWCharacter::BeginPlay()
{
	Super::BeginPlay();
	for (int32 Index = 0; Index < BodyBlocks.Num(); ++Index)
	{
		PWBlocks::Paint(BodyBlocks[Index], BodyColors[Index]);
	}
	PWBlocks::Paint(BodyGun, GunColor);
	PWBlocks::Paint(ViewGun, GunColor);
	LastNewsTime = GetWorld()->GetTimeSeconds();
	if (UPWNewsSubsystem* News = GetWorld()->GetSubsystem<UPWNewsSubsystem>())
	{
		News->AddSoldier(*this);
	}
}

void APWCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (NewsId != 0 && GetLocalRole() == ROLE_SimulatedProxy && !IsRiding()
		&& GetWorld()->GetTimeSeconds() - LastNewsTime > UPWNewsSubsystem::SilentSeconds)
	{
		SetUnseen(true);
	}
}

void APWCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	// Bound here and not in BeginPlay, because a client can learn that a soldier is dead before BeginPlay runs.
	Health->OnDied.AddUObject(this, &APWCharacter::HandleDeath);
}

void APWCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
	// Someone who switches sides or quits leaves their seat to others.
	if (HasAuthority() && IsRiding())
	{
		Rider->GetVehicle()->Leave(*this);
	}
	if (UPWNewsSubsystem* News = GetWorld()->GetSubsystem<UPWNewsSubsystem>())
	{
		News->RemoveSoldier(*this);
	}
	Super::EndPlay(Reason);
}

void APWCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	if (IsRiding())
	{
		OutResult.Rotation = GetControlRotation();
		OutResult.Location = Rider->GetVehicle()->GetCameraLocation(OutResult.Rotation);
	}
}

UPWMovementComponent* APWCharacter::GetSoldierMovement() const
{
	return CastChecked<UPWMovementComponent>(GetCharacterMovement());
}

bool APWCharacter::IsAlive() const
{
	return !Health->IsDead();
}

bool APWCharacter::IsRiding() const
{
	return Rider->IsRiding();
}

FVector APWCharacter::GetMuzzleLocation() const
{
	// The cube reaches 50 cm from its centre before scaling.
	const UStaticMeshComponent* Gun = IsLocallyControlled() ? ViewGun : BodyGun;
	return Gun->GetComponentTransform().TransformPosition(FVector(50, 0, 0));
}

bool APWCharacter::TakeShot(float Damage, AController* Shooter)
{
	if (IsRiding())
	{
		return false;
	}
	const bool bKilled = Health->ApplyDamage(Damage);
	if (UNetDriver* Driver = NewsId != 0 ? GetNetDriver() : nullptr)
	{
		Driver->ForceNetUpdate(this); // The soldier's own player should see it at once. Everyone else gets the news.
	}
	if (!bKilled)
	{
		return false;
	}
	if (APWGameMode* GameMode = GetWorld()->GetAuthGameMode<APWGameMode>())
	{
		GameMode->SoldierKilled(*this, Shooter);
	}
	return true;
}

bool APWCharacter::CanJumpInternal_Implementation() const
{
	return IsAlive() && Super::CanJumpInternal_Implementation();
}

void APWCharacter::HandleDeath()
{
	GetSoldierMovement()->bImmobile = true;
	Weapon->SetTriggerHeld(false);
	// The body still lands on the ground, but it no longer blocks other soldiers.
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	ViewGun->SetVisibility(false);
	BodyGun->SetVisibility(false);
	UpdatePose();
}

void APWCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	UpdatePose();
}

void APWCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	UpdatePose();
}

void APWCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(APWCharacter, NewsId, COND_InitialOnly);
}

void APWCharacter::StartNews(uint16 Id)
{
	NewsId = Id;
	// Only this soldier's own player still gets Unreal's updates, and these hold just their health and the like.
	SetNetUpdateFrequency(10.0f);
	SetNetDormancy(DORM_DormantPartial);
}

void APWCharacter::PreReplication(IRepChangedPropertyTracker& ChangedPropertyTracker)
{
	// Super notes down the place, speed and aim, for other players only. The news has those, and a soldier can become dormant
	// only once nothing changes any more, so they stay as they were.
	if (NewsId == 0)
	{
		Super::PreReplication(ChangedPropertyTracker);
	}
}

bool APWCharacter::GetNetDormancy(const FVector& ViewPos, const FVector& ViewDir, AActor* Viewer, AActor* ViewTarget, UActorChannel* InChannel, float Time, bool bLowBandwidth)
{
	return NewsId != 0 && ViewTarget != this && Viewer != GetController();
}

void APWCharacter::HearNews(const FPWSoldierNews& News)
{
	if (GetLocalRole() != ROLE_SimulatedProxy || IsRiding())
	{
		return;
	}
	LastNewsTime = GetWorld()->GetTimeSeconds();
	SetUnseen(false);
	if (!News.bAlive)
	{
		Health->HearOfDeath();
	}
	// Crouching moves the middle of the body, so it comes before the place.
	if (IsCrouched() != News.bCrouched)
	{
		SetIsCrouched(News.bCrouched);
		OnRep_IsCrouched();
	}
	UPWMovementComponent* Movement = GetSoldierMovement();
	SetActorLocationAndRotation(News.Location, FRotator(0.0, News.Yaw, 0.0), false, nullptr, ETeleportType::TeleportPhysics);
	const EMovementMode Mode = News.bFalling ? MOVE_Falling : MOVE_Walking;
	if (Movement->MovementMode != Mode)
	{
		Movement->SetMovementMode(Mode);
	}
	Movement->bNetworkMovementModeChanged = false;
	Movement->Velocity = News.Velocity;
	// Between two messages Unreal keeps the soldier moving, but only if this looks as if it had sent the news itself.
	FRepMovement& Sent = GetReplicatedMovement_Mutable();
	Sent.Location = News.Location;
	Sent.Rotation = GetActorRotation();
	Sent.LinearVelocity = News.Velocity;
	Movement->bJustTeleported = true; // Looks for the floor again.
	Movement->bNetworkUpdateReceived = true;
}

void APWCharacter::ResetNews()
{
	LastNewsTime = GetWorld()->GetTimeSeconds();
	bUnseen = false;
}

void APWCharacter::SetUnseen(bool bNewUnseen)
{
	if (bUnseen == bNewUnseen)
	{
		return;
	}
	bUnseen = bNewUnseen;
	SetActorHiddenInGame(bUnseen);
	SetActorEnableCollision(!bUnseen);
	GetSoldierMovement()->SetComponentTickEnabled(!bUnseen);
	if (bUnseen)
	{
		GetSoldierMovement()->StopMovementImmediately();
	}
}

bool APWCharacter::IsNetRelevantFor(const AActor* RealViewer, const AActor* ViewTarget, const FVector& SrcLocation) const
{
	if (ScaleTestGroups > 1 && IsInOtherScaleTestGroup(ViewTarget))
	{
		return false;
	}
	return Super::IsNetRelevantFor(RealViewer, ViewTarget, SrcLocation);
}

bool APWCharacter::IsInOtherScaleTestGroup(const AActor* ViewTarget) const
{
	const APawn* Viewer = Cast<APawn>(ViewTarget);
	const APlayerState* Mine = GetPlayerState();
	const APlayerState* Theirs = Viewer ? Viewer->GetPlayerState() : nullptr;
	return Mine && Theirs && Mine->GetPlayerId() % ScaleTestGroups != Theirs->GetPlayerId() % ScaleTestGroups;
}

void APWCharacter::UpdatePose()
{
	const double HalfHeight = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	if (IsAlive())
	{
		Camera->SetRelativeLocation(FVector(0, 0, BaseEyeHeight));
		Body->SetRelativeScale3D(FVector(1, 1, HalfHeight / 90.0));
	}
	else
	{
		Camera->SetRelativeLocation(FVector(0, 0, 30.0 - HalfHeight));
		Body->SetRelativeLocationAndRotation(FVector(0, 0, 20.0 - HalfHeight), FRotator(90, 0, 0));
		Body->SetRelativeScale3D(FVector::OneVector);
	}
}
