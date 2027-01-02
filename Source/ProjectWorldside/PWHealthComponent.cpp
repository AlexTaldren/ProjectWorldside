#include "PWHealthComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Net/UnrealNetwork.h"

UPWHealthComponent::UPWHealthComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UPWHealthComponent::SetMaxHealth(float NewMaxHealth)
{
	MaxHealth = NewMaxHealth;
	Health = NewMaxHealth;
}

void UPWHealthComponent::Heal(float Amount)
{
	if (GetOwner()->HasAuthority() && !IsDead())
	{
		Health = FMath::Min(MaxHealth, Health + Amount);
	}
}

void UPWHealthComponent::EnableRegeneration(float PerSecond, float DelaySeconds)
{
	RegenerationPerSecond = PerSecond;
	RegenerationDelay = DelaySeconds;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

void UPWHealthComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (GetOwner()->HasAuthority() && !IsDead() && Health < MaxHealth && GetWorld()->GetTimeSeconds() - LastDamageTime > RegenerationDelay)
	{
		Health = FMath::Min(MaxHealth, Health + RegenerationPerSecond * DeltaTime);
	}
}

void UPWHealthComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UPWHealthComponent, Health);
}

bool UPWHealthComponent::ApplyDamage(float Damage)
{
	if (!GetOwner()->HasAuthority() || IsDead() || Damage <= 0.0f)
	{
		return false;
	}
	Health = FMath::Max(0.0f, Health - Damage);
	LastDamageTime = GetWorld()->GetTimeSeconds();
	if (IsDead())
	{
		OnDied.Broadcast();
		return true;
	}
	return false;
}

void UPWHealthComponent::OnRep_Health(float OldHealth)
{
	if (OldHealth > 0.0f && IsDead())
	{
		OnDied.Broadcast();
	}
}

void UPWHealthComponent::HearOfDeath()
{
	if (!IsDead())
	{
		Health = 0.0f;
		OnDied.Broadcast();
	}
}
