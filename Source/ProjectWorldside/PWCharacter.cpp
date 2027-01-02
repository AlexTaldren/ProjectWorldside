#include "PWCharacter.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerState.h"
#include "PWBlocks.h"
#include "PWGameMode.h"
#include "PWHealthComponent.h"
#include "PWMovementComponent.h"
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
	if (IsRiding() || !Health->ApplyDamage(Damage))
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
