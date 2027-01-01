#pragma once

#include "CoreMinimal.h"
#include "PWFaction.generated.h"

/** The sides in the war. The Custodian Array comes after the prototype. */
UENUM()
enum class EPWFaction : uint8
{
	None,
	Compact,
	Brood
};

namespace PWFaction
{
	inline EPWFaction Other(EPWFaction Faction)
	{
		return Faction == EPWFaction::Compact ? EPWFaction::Brood : Faction == EPWFaction::Brood ? EPWFaction::Compact : EPWFaction::None;
	}

	inline const TCHAR* Name(EPWFaction Faction)
	{
		return Faction == EPWFaction::Compact ? TEXT("Meridian Compact") : Faction == EPWFaction::Brood ? TEXT("Veyl Brood") : TEXT("Nobody");
	}

	/** For the display and flags. The bodies are ochre and amber, which look too alike from far away to tell sides apart. */
	inline FLinearColor Color(EPWFaction Faction)
	{
		return Faction == EPWFaction::Compact ? FLinearColor(0.9f, 0.55f, 0.1f)
			: Faction == EPWFaction::Brood ? FLinearColor(0.65f, 0.08f, 0.6f) : FLinearColor(0.5f, 0.5f, 0.5f);
	}

	/** A lighter shade, for text that has to stand out against the sky. */
	inline FLinearColor TextColor(EPWFaction Faction)
	{
		return Faction == EPWFaction::Compact ? FLinearColor(1.0f, 0.7f, 0.25f)
			: Faction == EPWFaction::Brood ? FLinearColor(1.0f, 0.45f, 0.95f) : FLinearColor(0.9f, 0.9f, 0.9f);
	}
}
