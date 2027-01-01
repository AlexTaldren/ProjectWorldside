#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "PWCharacter.generated.h"

class UCameraComponent;
class UStaticMeshComponent;

/** A soldier on foot: first-person camera, and a placeholder body that only other players see. */
UCLASS()
class APWCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	APWCharacter();

private:
	UPROPERTY(VisibleAnywhere, Category = "Worldside")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(VisibleAnywhere, Category = "Worldside")
	TObjectPtr<UStaticMeshComponent> PlaceholderBody;
};
