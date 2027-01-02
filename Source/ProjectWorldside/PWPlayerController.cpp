#include "PWPlayerController.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "PWCharacter.h"
#include "PWGameMode.h"
#include "PWHUD.h"
#include "PWMovementComponent.h"
#include "PWPlayerState.h"
#include "PWRiderComponent.h"
#include "PWUseComponent.h"
#include "PWWeaponComponent.h"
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
	Input->BindAction(MoveAction, ETriggerEvent::Completed, this, &APWPlayerController::StopMove);
	Input->BindAction(LookAction, ETriggerEvent::Triggered, this, &APWPlayerController::Look);
	Input->BindAction(JumpAction, ETriggerEvent::Started, this, &APWPlayerController::StartJump);
	Input->BindAction(JumpAction, ETriggerEvent::Completed, this, &APWPlayerController::StopJump);
	Input->BindAction(SprintAction, ETriggerEvent::Started, this, &APWPlayerController::StartSprint);
	Input->BindAction(SprintAction, ETriggerEvent::Completed, this, &APWPlayerController::StopSprint);
	Input->BindAction(CrouchAction, ETriggerEvent::Started, this, &APWPlayerController::StartCrouch);
	Input->BindAction(CrouchAction, ETriggerEvent::Completed, this, &APWPlayerController::StopCrouch);
	Input->BindAction(FireAction, ETriggerEvent::Started, this, &APWPlayerController::PressTrigger);
	Input->BindAction(FireAction, ETriggerEvent::Completed, this, &APWPlayerController::ReleaseTrigger);
	Input->BindAction(ReloadAction, ETriggerEvent::Started, this, &APWPlayerController::Reload);
	Input->BindAction(UseAction, ETriggerEvent::Started, this, &APWPlayerController::StartUse);
	Input->BindAction(UseAction, ETriggerEvent::Completed, this, &APWPlayerController::StopUse);
	Input->BindAction(SwitchFactionAction, ETriggerEvent::Started, this, &APWPlayerController::SwitchFaction);
	Input->BindAction(SwapSeatAction, ETriggerEvent::Started, this, &APWPlayerController::SwapSeat);
	Input->BindAction(ChangeSpawnAction, ETriggerEvent::Started, this, &APWPlayerController::ChangeSpawn);
}

void APWPlayerController::CreateInputBindings()
{
	const auto MakeAction = [this](const TCHAR* Name, EInputActionValueType ValueType)
	{
		UInputAction* Action = NewObject<UInputAction>(this, Name);
		Action->ValueType = ValueType;
		return Action;
	};
	MoveAction = MakeAction(TEXT("MoveAction"), EInputActionValueType::Axis2D);
	LookAction = MakeAction(TEXT("LookAction"), EInputActionValueType::Axis2D);
	JumpAction = MakeAction(TEXT("JumpAction"), EInputActionValueType::Boolean);
	SprintAction = MakeAction(TEXT("SprintAction"), EInputActionValueType::Boolean);
	CrouchAction = MakeAction(TEXT("CrouchAction"), EInputActionValueType::Boolean);
	FireAction = MakeAction(TEXT("FireAction"), EInputActionValueType::Boolean);
	ReloadAction = MakeAction(TEXT("ReloadAction"), EInputActionValueType::Boolean);
	UseAction = MakeAction(TEXT("UseAction"), EInputActionValueType::Boolean);
	SwitchFactionAction = MakeAction(TEXT("SwitchFactionAction"), EInputActionValueType::Boolean);
	SwapSeatAction = MakeAction(TEXT("SwapSeatAction"), EInputActionValueType::Boolean);
	ChangeSpawnAction = MakeAction(TEXT("ChangeSpawnAction"), EInputActionValueType::Boolean);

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
	InputContext->MapKey(SprintAction, EKeys::LeftShift);
	InputContext->MapKey(CrouchAction, EKeys::LeftControl);
	InputContext->MapKey(CrouchAction, EKeys::C);
	InputContext->MapKey(FireAction, EKeys::LeftMouseButton);
	InputContext->MapKey(ReloadAction, EKeys::R);
	InputContext->MapKey(UseAction, EKeys::E);
	InputContext->MapKey(SwitchFactionAction, EKeys::T);
	InputContext->MapKey(SwapSeatAction, EKeys::F);
	InputContext->MapKey(ChangeSpawnAction, EKeys::V);
}

APWCharacter* APWPlayerController::GetSoldier() const
{
	return GetPawn<APWCharacter>();
}

UPWRiderComponent* APWPlayerController::GetRider() const
{
	const APWCharacter* Soldier = GetSoldier();
	return Soldier && Soldier->IsRiding() ? Soldier->GetRider() : nullptr;
}

void APWPlayerController::Move(const FInputActionValue& Value)
{
	if (UPWRiderComponent* Rider = GetRider())
	{
		Rider->SetDrive(Value.Get<FVector2D>().Y, Value.Get<FVector2D>().X);
		return;
	}
	if (APWCharacter* Soldier = GetSoldier())
	{
		const FVector2D Direction = Value.Get<FVector2D>();
		Soldier->AddMovementInput(Soldier->GetActorForwardVector(), Direction.Y);
		Soldier->AddMovementInput(Soldier->GetActorRightVector(), Direction.X);
		// Sprinting only works forwards, and firing stops it.
		Soldier->GetSoldierMovement()->bWantsToSprint = bSprintHeld && Direction.Y > 0.5 && !Soldier->GetWeapon()->IsTriggerHeld();
	}
}

void APWPlayerController::StopMove()
{
	if (UPWRiderComponent* Rider = GetRider())
	{
		Rider->SetDrive(0.0, 0.0);
		return;
	}
	if (APWCharacter* Soldier = GetSoldier())
	{
		Soldier->GetSoldierMovement()->bWantsToSprint = false;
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
	if (UPWRiderComponent* Rider = GetRider())
	{
		Rider->SetClimb(1.0);
		return;
	}
	if (APWCharacter* Soldier = GetSoldier())
	{
		Soldier->Jump();
	}
}

void APWPlayerController::StopJump()
{
	if (UPWRiderComponent* Rider = GetRider())
	{
		Rider->SetClimb(0.0);
		return;
	}
	if (APWCharacter* Soldier = GetSoldier())
	{
		Soldier->StopJumping();
	}
}

void APWPlayerController::StartCrouch()
{
	if (UPWRiderComponent* Rider = GetRider())
	{
		Rider->SetClimb(-1.0);
		return;
	}
	if (APWCharacter* Soldier = GetSoldier())
	{
		Soldier->Crouch();
	}
}

void APWPlayerController::StopCrouch()
{
	if (UPWRiderComponent* Rider = GetRider())
	{
		Rider->SetClimb(0.0);
		return;
	}
	if (APWCharacter* Soldier = GetSoldier())
	{
		Soldier->UnCrouch();
	}
}

void APWPlayerController::PressTrigger()
{
	if (UPWRiderComponent* Rider = GetRider())
	{
		Rider->SetTriggerHeld(true);
		return;
	}
	if (APWCharacter* Soldier = GetSoldier())
	{
		Soldier->GetWeapon()->SetTriggerHeld(true);
	}
}

void APWPlayerController::ReleaseTrigger()
{
	if (UPWRiderComponent* Rider = GetRider())
	{
		Rider->SetTriggerHeld(false);
		return;
	}
	if (APWCharacter* Soldier = GetSoldier())
	{
		Soldier->GetWeapon()->SetTriggerHeld(false);
	}
}

void APWPlayerController::Reload()
{
	if (UPWRiderComponent* Rider = GetRider())
	{
		Rider->Reload();
		return;
	}
	if (APWCharacter* Soldier = GetSoldier())
	{
		Soldier->GetWeapon()->Reload();
	}
}

void APWPlayerController::StartUse()
{
	if (APWCharacter* Soldier = GetSoldier())
	{
		Soldier->GetUse()->SetHeld(true);
	}
}

void APWPlayerController::StopUse()
{
	if (APWCharacter* Soldier = GetSoldier())
	{
		Soldier->GetUse()->SetHeld(false);
	}
}

void APWPlayerController::SwapSeat()
{
	if (UPWRiderComponent* Rider = GetRider())
	{
		Rider->SwapSeat();
	}
}

void APWPlayerController::SwitchFaction()
{
	ServerSwitchFaction();
}

void APWPlayerController::ServerSwitchFaction_Implementation()
{
	if (APWGameMode* GameMode = GetWorld()->GetAuthGameMode<APWGameMode>())
	{
		GameMode->SwitchFaction(*this);
	}
}

void APWPlayerController::ChangeSpawn()
{
	ServerChangeSpawn();
}

void APWPlayerController::ServerChangeSpawn_Implementation()
{
	if (APWPlayerState* State = GetPlayerState<APWPlayerState>())
	{
		State->bSpawnNearVehicles = !State->bSpawnNearVehicles;
		State->ForceNetUpdate();
	}
}

void APWPlayerController::ClientKilled_Implementation(const FString& KillerName, bool bByOwnSide)
{
	if (APWHUD* HUD = GetHUD<APWHUD>())
	{
		HUD->ShowDeath(KillerName, bByOwnSide);
	}
}

void APWPlayerController::ClientRespawnDelayed_Implementation(float Seconds, const FString& BaseName)
{
	if (APWHUD* HUD = GetHUD<APWHUD>())
	{
		HUD->ShowRespawnDelay(Seconds, BaseName);
	}
}

void APWPlayerController::ClientKilledOwnSide_Implementation(const FString& VictimName)
{
	if (APWHUD* HUD = GetHUD<APWHUD>())
	{
		HUD->ShowTeamKill(VictimName);
	}
}

void APWPlayerController::NotifyHitLanded(bool bKilled)
{
	++HitsLanded;
	if (APWHUD* HUD = GetHUD<APWHUD>())
	{
		HUD->ShowHitMarker(bKilled);
	}
}
