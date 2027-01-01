#include "PWHealthComponent.h"
#include "GameFramework/Actor.h"
#include "Net/UnrealNetwork.h"

UPWHealthComponent::UPWHealthComponent()
{
	SetIsReplicatedByDefault(true);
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
