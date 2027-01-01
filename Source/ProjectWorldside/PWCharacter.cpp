#include "PWCharacter.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PWGameMode.h"
#include "PWHealthComponent.h"
#include "PWMovementComponent.h"
#include "PWRifleComponent.h"
#include "UObject/ConstructorHelpers.h"

APWCharacter::APWCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UPWMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	GetCapsuleComponent()->InitCapsuleSize(34.0f, 90.0f);
	BaseEyeHeight = 70.0f;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(0, 0, BaseEyeHeight));
	Camera->bUsePawnControlRotation = true;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));

	PlaceholderBody = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlaceholderBody"));
	PlaceholderBody->SetupAttachment(GetCapsuleComponent());
	PlaceholderBody->SetRelativeScale3D(FVector(0.4, 0.6, 1.8));
	PlaceholderBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PlaceholderBody->SetOwnerNoSee(true);
	PlaceholderBody->SetStaticMesh(CubeFinder.Object);

	BodyGun = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyGun"));
	BodyGun->SetupAttachment(GetCapsuleComponent());
	BodyGun->SetRelativeLocation(FVector(45, 20, 30));
	BodyGun->SetRelativeScale3D(FVector(0.8, 0.07, 0.12));
	BodyGun->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BodyGun->SetOwnerNoSee(true);
	BodyGun->SetStaticMesh(CubeFinder.Object);

	ViewGun = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ViewGun"));
	ViewGun->SetupAttachment(Camera);
	ViewGun->SetRelativeLocation(FVector(55, 20, -20));
	ViewGun->SetRelativeScale3D(FVector(0.6, 0.06, 0.1));
	ViewGun->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ViewGun->SetOnlyOwnerSee(true);
	ViewGun->SetCastShadow(false);
	ViewGun->SetStaticMesh(CubeFinder.Object);

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> PaintFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	PaintMaterial = PaintFinder.Object;

	Health = CreateDefaultSubobject<UPWHealthComponent>(TEXT("Health"));
	Rifle = CreateDefaultSubobject<UPWRifleComponent>(TEXT("Rifle"));
}

void APWCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	// Bound here and not in BeginPlay, because a client can learn that a soldier is dead before BeginPlay runs.
	Health->OnDied.AddUObject(this, &APWCharacter::HandleDeath);

	const FLinearColor Ochre(0.8f, 0.35f, 0.05f);
	const FLinearColor Gunmetal(0.03f, 0.035f, 0.04f);
	SetBodyColor(Ochre);
	Paint(*ViewGun, Gunmetal);
	Paint(*BodyGun, Gunmetal);
}

void APWCharacter::SetBodyColor(const FLinearColor& Color)
{
	Paint(*PlaceholderBody, Color);
}

void APWCharacter::Paint(UStaticMeshComponent& Part, const FLinearColor& Color)
{
	// Painting the same part again reuses its material.
	UMaterialInstanceDynamic* Material = Cast<UMaterialInstanceDynamic>(Part.GetMaterial(0));
	if (!Material)
	{
		Material = Part.CreateDynamicMaterialInstance(0, PaintMaterial);
	}
	if (Material)
	{
		Material->SetVectorParameterValue(TEXT("Color"), Color);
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

FVector APWCharacter::GetMuzzleLocation() const
{
	// The cube reaches 50 cm from its centre before scaling.
	const UStaticMeshComponent* Gun = IsLocallyControlled() ? ViewGun : BodyGun;
	return Gun->GetComponentTransform().TransformPosition(FVector(50, 0, 0));
}

bool APWCharacter::TakeShot(float Damage, AController* Shooter)
{
	if (!Health->ApplyDamage(Damage))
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
	Rifle->SetTriggerHeld(false);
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

void APWCharacter::UpdatePose()
{
	const double HalfHeight = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	if (IsAlive())
	{
		Camera->SetRelativeLocation(FVector(0, 0, BaseEyeHeight));
		PlaceholderBody->SetRelativeScale3D(FVector(0.4, 0.6, HalfHeight / 50.0));
	}
	else
	{
		Camera->SetRelativeLocation(FVector(0, 0, 30.0 - HalfHeight));
		PlaceholderBody->SetRelativeLocationAndRotation(FVector(0, 0, 20.0 - HalfHeight), FRotator(90, 0, 0));
		PlaceholderBody->SetRelativeScale3D(FVector(0.4, 0.6, 1.8));
	}
}
