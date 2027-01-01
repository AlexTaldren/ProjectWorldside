#include "PWPlayerController.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/Character.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "ProjectWorldside.h"

void APWPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(InputComponent);
	UEnhancedInputLocalPlayerSubsystem* InputSystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());
	if (!Input || !InputSystem)
	{
		UE_LOG(LogWorldside, Error, TEXT("Enhanced Input is not active, so the controls will not work. Check Config/DefaultInput.ini."));
		return;
	}

	CreateInputBindings();
	InputSystem->AddMappingContext(InputContext, 0);

	Input->BindAction(MoveAction, ETriggerEvent::Triggered, this, &APWPlayerController::Move);
	Input->BindAction(LookAction, ETriggerEvent::Triggered, this, &APWPlayerController::Look);
	Input->BindAction(JumpAction, ETriggerEvent::Started, this, &APWPlayerController::StartJump);
	Input->BindAction(JumpAction, ETriggerEvent::Completed, this, &APWPlayerController::StopJump);
}

void APWPlayerController::CreateInputBindings()
{
	MoveAction = NewObject<UInputAction>(this, TEXT("MoveAction"));
	MoveAction->ValueType = EInputActionValueType::Axis2D;
	LookAction = NewObject<UInputAction>(this, TEXT("LookAction"));
	LookAction->ValueType = EInputActionValueType::Axis2D;
	JumpAction = NewObject<UInputAction>(this, TEXT("JumpAction"));
	JumpAction->ValueType = EInputActionValueType::Boolean;

	InputContext = NewObject<UInputMappingContext>(this, TEXT("InputContext"));

	// A key press arrives as +1 on X (strafe right). Swizzle moves it to Y (forward), and Negate reverses it.
	const auto MapMoveKey = [this](const FKey& Key, bool bForwardAxis, bool bReverse)
	{
		FEnhancedActionKeyMapping& Mapping = InputContext->MapKey(MoveAction, Key);
		if (bForwardAxis)
		{
			Mapping.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(InputContext));
		}
		if (bReverse)
		{
			Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(InputContext));
		}
	};
	MapMoveKey(EKeys::W, true, false);
	MapMoveKey(EKeys::S, true, true);
	MapMoveKey(EKeys::D, false, false);
	MapMoveKey(EKeys::A, false, true);

	InputContext->MapKey(LookAction, EKeys::Mouse2D);
	InputContext->MapKey(JumpAction, EKeys::SpaceBar);
}

void APWPlayerController::Move(const FInputActionValue& Value)
{
	if (APawn* ControlledPawn = GetPawn())
	{
		const FVector2D Direction = Value.Get<FVector2D>();
		ControlledPawn->AddMovementInput(ControlledPawn->GetActorForwardVector(), Direction.Y);
		ControlledPawn->AddMovementInput(ControlledPawn->GetActorRightVector(), Direction.X);
	}
}

void APWPlayerController::Look(const FInputActionValue& Value)
{
	const FVector2D Delta = Value.Get<FVector2D>() * LookSensitivity;
	AddYawInput(Delta.X);
	AddPitchInput(Delta.Y);
}

void APWPlayerController::StartJump()
{
	if (ACharacter* ControlledCharacter = GetPawn<ACharacter>())
	{
		ControlledCharacter->Jump();
	}
}

void APWPlayerController::StopJump()
{
	if (ACharacter* ControlledCharacter = GetPawn<ACharacter>())
	{
		ControlledCharacter->StopJumping();
	}
}
