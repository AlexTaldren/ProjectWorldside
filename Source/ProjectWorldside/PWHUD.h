#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "PWHUD.generated.h"

class APWCharacter;
class APWSupplyVehicle;
class APWVehicle;

/** A plain on-screen display drawn in code: crosshair, health, ammo, bases, friends and messages. */
UCLASS()
class APWHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

	void ShowHitMarker(bool bKilled);
	void ShowDeath(const FString& InKillerName, bool bInByOwnSide);
	void ShowRespawnDelay(float Seconds, const FString& BaseName);
	void ShowTeamKill(const FString& VictimName);

private:
	void DrawCrosshair(const FLinearColor& Color, float Scale);
	void DrawStatus(const APWCharacter& Soldier, float Scale);
	void DrawBar(float Value, float Max, float Scale);
	void DrawAmmo(const FString& Text, float Scale);

	/** The vehicle's health, this seat's gun, and the keys. */
	void DrawRide(const APWCharacter& Soldier, float Scale);
	void DrawDeath(float Scale);

	/** What the driver of a supply vehicle carries, and what to do with it. */
	void DrawSupplies(const APWSupplyVehicle& Vehicle, float Scale);

	/** The row of bases at the top: who holds each one, and who is taking it. */
	void DrawBases(float Scale);

	/** Names of friends, and of the bases that this soldier's side can take or should save. */
	void DrawMarkers(const APWCharacter& Soldier, float Scale);

	/** What the use key would do here, and how far along it is. */
	void DrawUse(const APWCharacter& Soldier, float Scale);

	void DrawWarnings(const APWCharacter& Soldier, float Scale);
	void DrawTextAt(const FString& Text, const FLinearColor& Color, float CentreX, float Y, float Scale);
	void DrawShadowedText(const FString& Text, const FLinearColor& Color, float X, float Y, float Scale);
	void DrawCentredText(const FString& Text, const FLinearColor& Color, float Y, float Scale);

	FString KillerName;
	FString TeamKillVictim;
	double TeamKillTime = -1.0;
	bool bByOwnSide = false;
	double RespawnTime = 0.0;

	/** The base without power that the player is waiting for, if that is why it takes longer. */
	FString SlowBase;
	double HitTime = -1.0;
	double HurtTime = -1.0;
	float LastHealth = 0.0f;
	bool bHitKilled = false;
};
