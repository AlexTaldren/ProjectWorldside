#include "PWHUD.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "PWCharacter.h"
#include "PWGameMode.h"
#include "PWHealthComponent.h"
#include "PWRifleComponent.h"

void APWHUD::ShowHitMarker(bool bKilled)
{
	HitTime = GetWorld()->GetTimeSeconds();
	bHitKilled = bKilled;
}

void APWHUD::ShowDeath(const FString& InKillerName)
{
	DeathTime = GetWorld()->GetTimeSeconds();
	KillerName = InKillerName;
}

void APWHUD::DrawHUD()
{
	Super::DrawHUD();

	const APWCharacter* Soldier = Cast<APWCharacter>(GetOwningPawn());
	if (!Canvas || !Soldier)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	const float Scale = Canvas->ClipY / 1080.0f;

	const float Health = Soldier->GetHealth()->GetHealth();
	if (Health < LastHealth)
	{
		HurtTime = Now;
	}
	LastHealth = Health;
	const float HurtFade = 1.0f - static_cast<float>(Now - HurtTime) / 0.3f;
	if (HurtTime >= 0.0 && HurtFade > 0.0f)
	{
		DrawRect(FLinearColor(0.6f, 0.0f, 0.0f, 0.25f * HurtFade), 0.0f, 0.0f, Canvas->ClipX, Canvas->ClipY);
	}

	if (Soldier->IsAlive())
	{
		DrawCrosshair(Scale);
		DrawStatus(*Soldier, Scale);
	}
	else
	{
		DrawDeath(Scale);
	}
}

void APWHUD::DrawCrosshair(float Scale)
{
	const float X = Canvas->ClipX / 2.0f;
	const float Y = Canvas->ClipY / 2.0f;
	const float Gap = 5.0f * Scale;
	const float End = 14.0f * Scale;
	const float Thickness = 2.0f * Scale;
	const FLinearColor Color(1.0f, 1.0f, 1.0f, 0.85f);
	DrawLine(X - End, Y, X - Gap, Y, Color, Thickness);
	DrawLine(X + Gap, Y, X + End, Y, Color, Thickness);
	DrawLine(X, Y - End, X, Y - Gap, Color, Thickness);
	DrawLine(X, Y + Gap, X, Y + End, Color, Thickness);

	const double HitMarkerSeconds = bHitKilled ? 0.4 : 0.15;
	if (HitTime >= 0.0 && GetWorld()->GetTimeSeconds() - HitTime < HitMarkerSeconds)
	{
		const FLinearColor HitColor = bHitKilled ? FLinearColor(1.0f, 0.1f, 0.05f) : FLinearColor::White;
		const float In = 8.0f * Scale;
		const float Out = 18.0f * Scale;
		DrawLine(X - Out, Y - Out, X - In, Y - In, HitColor, Thickness);
		DrawLine(X + Out, Y - Out, X + In, Y - In, HitColor, Thickness);
		DrawLine(X - Out, Y + Out, X - In, Y + In, HitColor, Thickness);
		DrawLine(X + Out, Y + Out, X + In, Y + In, HitColor, Thickness);
	}
}

void APWHUD::DrawStatus(const APWCharacter& Soldier, float Scale)
{
	UFont* Font = GEngine->GetLargeFont();
	const float TextScale = 2.0f * Scale;
	const float Margin = 50.0f * Scale;
	const float BarWidth = 300.0f * Scale;
	const float BarHeight = 18.0f * Scale;
	const float BarY = Canvas->ClipY - Margin - BarHeight;

	const UPWHealthComponent& Health = *Soldier.GetHealth();
	const float Fraction = Health.GetHealth() / Health.GetMaxHealth();
	DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.5f), Margin, BarY, BarWidth, BarHeight);
	DrawRect(Fraction > 0.3f ? FLinearColor(0.75f, 0.6f, 0.2f) : FLinearColor(0.8f, 0.1f, 0.05f), Margin, BarY, BarWidth * Fraction, BarHeight);
	DrawShadowedText(FString::Printf(TEXT("%d"), FMath::CeilToInt32(Health.GetHealth())), FLinearColor::White, Margin, BarY - 50.0f * Scale, TextScale);

	const UPWRifleComponent& Rifle = *Soldier.GetRifle();
	const FString Ammo = Rifle.IsReloading() ? FString(TEXT("RELOADING")) : FString::Printf(TEXT("%d / %d"), Rifle.GetAmmo(), Rifle.GetMagazineSize());
	float Width = 0.0f;
	float Height = 0.0f;
	GetTextSize(Ammo, Width, Height, Font, TextScale);
	DrawShadowedText(Ammo, FLinearColor::White, Canvas->ClipX - Margin - Width, Canvas->ClipY - Margin - Height, TextScale);
}

void APWHUD::DrawDeath(float Scale)
{
	const double SecondsLeft = DeathTime + APWGameMode::RespawnSeconds - GetWorld()->GetTimeSeconds();
	DrawCentredText(FString::Printf(TEXT("KILLED BY %s"), *KillerName), FLinearColor(1.0f, 0.1f, 0.05f), Canvas->ClipY * 0.4f, 2.0f * Scale);
	DrawCentredText(FString::Printf(TEXT("Respawning in %d"), FMath::Max(0, FMath::CeilToInt32(SecondsLeft))), FLinearColor::White, Canvas->ClipY * 0.4f + 60.0f * Scale, 1.5f * Scale);
}

void APWHUD::DrawShadowedText(const FString& Text, const FLinearColor& Color, float X, float Y, float Scale)
{
	UFont* Font = GEngine->GetLargeFont();
	const float Offset = FMath::Max(1.0f, 1.5f * Scale);
	DrawText(Text, FLinearColor(0.0f, 0.0f, 0.0f, 0.9f), X + Offset, Y + Offset, Font, Scale);
	DrawText(Text, Color, X, Y, Font, Scale);
}

void APWHUD::DrawCentredText(const FString& Text, const FLinearColor& Color, float Y, float Scale)
{
	UFont* Font = GEngine->GetLargeFont();
	float Width = 0.0f;
	float Height = 0.0f;
	GetTextSize(Text, Width, Height, Font, Scale);
	DrawShadowedText(Text, Color, (Canvas->ClipX - Width) / 2.0f, Y, Scale);
}
