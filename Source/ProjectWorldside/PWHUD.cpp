#include "PWHUD.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerState.h"
#include "PWBaseEnergyComponent.h"
#include "PWBattlefield.h"
#include "PWCapturePoint.h"
#include "PWCharacter.h"
#include "PWGameMode.h"
#include "PWGameState.h"
#include "PWHealthComponent.h"
#include "PWPlayerState.h"
#include "PWRiderComponent.h"
#include "PWSupplyVehicle.h"
#include "PWUseComponent.h"
#include "PWVehicle.h"
#include "PWWeaponComponent.h"

namespace
{
	const FLinearColor EnergyFullColor(0.2f, 0.9f, 0.3f);
	const FLinearColor EnergyLowColor(1.0f, 0.85f, 0.1f);
	const FLinearColor NoPowerColor(1.0f, 0.1f, 0.05f);
}

void APWHUD::ShowHitMarker(bool bKilled)
{
	HitTime = GetWorld()->GetTimeSeconds();
	bHitKilled = bKilled;
}

void APWHUD::ShowDeath(const FString& InKillerName, bool bInByOwnSide)
{
	bByOwnSide = bInByOwnSide;
	RespawnTime = GetWorld()->GetTimeSeconds() + APWGameMode::RespawnSeconds;
	SlowBase.Empty();
	KillerName = InKillerName;
}

void APWHUD::ShowRespawnDelay(float Seconds, const FString& BaseName)
{
	RespawnTime = GetWorld()->GetTimeSeconds() + Seconds;
	SlowBase = BaseName;
}

void APWHUD::ShowTeamKill(const FString& VictimName)
{
	TeamKillTime = GetWorld()->GetTimeSeconds();
	TeamKillVictim = VictimName;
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

	// The screen flashes red when the soldier is hurt, or the vehicle around them.
	const APWVehicle* Vehicle = Soldier->GetRider()->GetVehicle();
	const float Health = Vehicle ? Vehicle->GetHealth()->GetHealth() : Soldier->GetHealth()->GetHealth();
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

	DrawBases(Scale);
	DrawWarnings(*Soldier, Scale);
	if (Soldier->IsRiding())
	{
		DrawMarkers(*Soldier, Scale);
		DrawRide(*Soldier, Scale);
	}
	else if (Soldier->IsAlive())
	{
		DrawMarkers(*Soldier, Scale);
		DrawUse(*Soldier, Scale);
		DrawCrosshair(FLinearColor(1.0f, 1.0f, 1.0f, 0.85f), Scale);
		DrawStatus(*Soldier, Scale);
	}
	else
	{
		DrawDeath(Scale);
	}
}

void APWHUD::DrawCrosshair(const FLinearColor& Color, float Scale)
{
	const float X = Canvas->ClipX / 2.0f;
	const float Y = Canvas->ClipY / 2.0f;
	const float Gap = 5.0f * Scale;
	const float End = 14.0f * Scale;
	const float Thickness = 2.0f * Scale;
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

void APWHUD::DrawBar(float Value, float Max, float Scale)
{
	const float TextScale = 2.0f * Scale;
	const float Margin = 50.0f * Scale;
	const float BarWidth = 300.0f * Scale;
	const float BarHeight = 18.0f * Scale;
	const float BarY = Canvas->ClipY - Margin - BarHeight;

	const float Fraction = Value / Max;
	DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.5f), Margin, BarY, BarWidth, BarHeight);
	DrawRect(Fraction > 0.3f ? FLinearColor(0.75f, 0.6f, 0.2f) : FLinearColor(0.8f, 0.1f, 0.05f), Margin, BarY, BarWidth * Fraction, BarHeight);
	DrawShadowedText(FString::Printf(TEXT("%d"), FMath::CeilToInt32(Value)), FLinearColor::White, Margin, BarY - 50.0f * Scale, TextScale);
}

void APWHUD::DrawAmmo(const FString& Text, float Scale)
{
	const float TextScale = 2.0f * Scale;
	const float Margin = 50.0f * Scale;
	float Width = 0.0f;
	float Height = 0.0f;
	GetTextSize(Text, Width, Height, GEngine->GetLargeFont(), TextScale);
	DrawShadowedText(Text, FLinearColor::White, Canvas->ClipX - Margin - Width, Canvas->ClipY - Margin - Height, TextScale);
}

void APWHUD::DrawRide(const APWCharacter& Soldier, float Scale)
{
	const UPWRiderComponent& Rider = *Soldier.GetRider();
	const APWVehicle& Vehicle = *Rider.GetVehicle();
	const APWVehicle::FGun& Gun = Vehicle.GetGun(Rider.GetSeat());
	const double Now = GetWorld()->GetTimeSeconds();

	if (const APWSupplyVehicle* Supply = Cast<APWSupplyVehicle>(&Vehicle))
	{
		DrawSupplies(*Supply, Scale);
	}
	else if (Gun.Rules.bArmed)
	{
		// Red means that the gun can't point there.
		DrawCrosshair(Rider.IsInCone() ? FLinearColor(1.0f, 1.0f, 1.0f, 0.85f) : FLinearColor(1.0f, 0.1f, 0.05f, 0.85f), Scale);
		DrawAmmo(FString::Printf(TEXT("%s  %s"), *Gun.Rules.Name, Gun.Local.IsReloading(Now)
			? TEXT("RELOADING") : *FString::Printf(TEXT("%d / %d"), Gun.Local.Ammo, Gun.Local.MagazineSize)), Scale);
	}
	else
	{
		int32 Aboard = 0;
		for (int32 Seat = 0; Seat < Vehicle.GetSeatCount(); ++Seat)
		{
			Aboard += Vehicle.IsSeatTaken(Seat) ? 1 : 0;
		}
		DrawAmmo(FString::Printf(TEXT("%s  %d / %d aboard"), *Gun.Rules.Name, Aboard, Vehicle.GetSeatCount()), Scale);
	}
	DrawBar(Vehicle.GetHealth()->GetHealth(), Vehicle.GetHealth()->GetMaxHealth(), Scale);

	FString Keys;
	if (Rider.GetSeat() == 0)
	{
		Keys = Vehicle.Flies() ? TEXT("Mouse: steer    WASD: fly    Space, C: up, down    ") : TEXT("W, S: drive    A, D: turn    ");
	}
	if (Vehicle.GetSeatCount() > 1)
	{
		Keys += Vehicle.FindFreeSeat() == INDEX_NONE ? TEXT("(no other seat free)    ") : TEXT("F: change seat    ");
	}
	// Above the health bar, so that nothing covers the vehicle.
	DrawShadowedText(FString::Printf(TEXT("%s    %sE: get out"), *Vehicle.GetDisplayName(), *Keys), FLinearColor::White, 50.0f * Scale, Canvas->ClipY - 165.0f * Scale, 1.3f * Scale);
	if (Vehicle.Flies())
	{
		DrawShadowedText(FString::Printf(TEXT("%.0f m high"), (Vehicle.GetActorLocation().Z - Vehicle.GetDriveRules().Radius) / 100.0), FLinearColor::White, 370.0f * Scale, Canvas->ClipY - 82.0f * Scale, 1.5f * Scale);
	}
}

void APWHUD::DrawSupplies(const APWSupplyVehicle& Vehicle, float Scale)
{
	DrawAmmo(FString::Printf(TEXT("Energy  %d / %d"), FMath::CeilToInt32(Vehicle.GetCargo()), FMath::RoundToInt32(APWSupplyVehicle::MaxCargo)), Scale);
	const APWCapturePoint* Base = Vehicle.FindBase();
	FString Text;
	if (Vehicle.IsDeployed() && Base)
	{
		Text = FString::Printf(TEXT("Unloading: %s has %d%%    Left mouse: stop"), *Base->GetDisplayName(), FMath::FloorToInt32(Base->GetEnergy()->GetShare() * 100.0f));
	}
	else if (Vehicle.CanLoad())
	{
		Text = Vehicle.IsDeployed() ? TEXT("Filling up    Left mouse: stop") : TEXT("Stop, then left mouse: fill up");
	}
	else if (Vehicle.GetCargo() <= 0.0f)
	{
		Text = TEXT("Empty: drive home to fill up");
	}
	else if (Vehicle.CanUnload())
	{
		Text = TEXT("Stop, then left mouse: unload here");
	}
	else
	{
		Text = Base ? FString::Printf(TEXT("%s is full"), *Base->GetDisplayName()) : FString(TEXT("Drive into one of your bases to unload"));
	}
	DrawCentredText(Text, FLinearColor::White, Canvas->ClipY * 0.72f, 1.4f * Scale);
}

void APWHUD::DrawStatus(const APWCharacter& Soldier, float Scale)
{
	DrawBar(Soldier.GetHealth()->GetHealth(), Soldier.GetHealth()->GetMaxHealth(), Scale);
	const UPWWeaponComponent& Weapon = *Soldier.GetWeapon();
	const FString Ammo = Weapon.IsReloading() ? FString(TEXT("RELOADING")) : FString::Printf(TEXT("%s%d / %d"), Weapon.Regrows() ? TEXT("Spines ") : TEXT(""), Weapon.GetAmmo(), Weapon.GetMagazineSize());
	DrawAmmo(Ammo, Scale);
}

void APWHUD::DrawDeath(float Scale)
{
	const double SecondsLeft = RespawnTime - GetWorld()->GetTimeSeconds();
	DrawCentredText(FString::Printf(TEXT("KILLED BY %s%s"), *KillerName, bByOwnSide ? TEXT(" (your own side)") : TEXT("")), FLinearColor(1.0f, 0.1f, 0.05f), Canvas->ClipY * 0.4f, 2.0f * Scale);
	DrawCentredText(FString::Printf(TEXT("Respawning in %d"), FMath::Max(0, FMath::CeilToInt32(SecondsLeft))), FLinearColor::White, Canvas->ClipY * 0.4f + 60.0f * Scale, 1.5f * Scale);
	const APWPlayerState* State = GetOwningPlayerController()->GetPlayerState<APWPlayerState>();
	if (State)
	{
		DrawCentredText(State->bSpawnNearVehicles ? TEXT("At the closest main base, near vehicles    V: at the front instead")
			: TEXT("At the front    V: at a main base with vehicles instead"), FLinearColor::White, Canvas->ClipY * 0.4f + 160.0f * Scale, 1.3f * Scale);
	}
	if (!SlowBase.IsEmpty())
	{
		DrawCentredText(FString::Printf(TEXT("%s has no power, so this takes longer"), *SlowBase), NoPowerColor, Canvas->ClipY * 0.4f + 110.0f * Scale, 1.3f * Scale);
	}
}

void APWHUD::DrawBases(float Scale)
{
	TArray<APWCapturePoint*> Points = APWCapturePoint::GetAll(GetWorld());
	// From west to east, as on the map.
	Points.Sort([](const APWCapturePoint& A, const APWCapturePoint& B) { return A.GetActorLocation().X < B.GetActorLocation().X; });
	const float Width = 175.0f * Scale;
	const float Height = 34.0f * Scale;
	const float Middle = Canvas->ClipX / 2.0f;
	constexpr float TowerRow = 92.0f;

	// The main bases in the top row with the lattice links between them, and the towers below.
	TArray<FVector2D> Places;
	for (const bool bMain : { true, false })
	{
		const float Gap = (bMain ? 70.0f : 8.0f) * Scale;
		const int32 Count = Points.FilterByPredicate([bMain](const APWCapturePoint* Point) { return Point->IsMainBase() == bMain; }).Num();
		float X = Middle - (Count * (Width + Gap) - Gap) / 2.0f;
		Places.SetNum(Points.Num());
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			if (Points[Index]->IsMainBase() == bMain)
			{
				Places[Index] = FVector2D(X, (bMain ? 24.0f : TowerRow) * Scale);
				X += Width + Gap;
			}
		}
	}
	for (int32 A = 0; A < Points.Num(); ++A)
	{
		for (int32 B = A + 1; B < Points.Num(); ++B)
		{
			if (Points[A]->IsMainBase() && Points[B]->IsMainBase() && Points[A]->IsLinkedTo(*Points[B]))
			{
				const float Start = Places[A].X + Width;
				DrawRect(FLinearColor(1.0f, 1.0f, 1.0f, 0.7f), Start, Places[A].Y + Height / 2.0f - 2.0f * Scale, Places[B].X - Start, 4.0f * Scale);
			}
		}
	}

	for (int32 Index = 0; Index < Points.Num(); ++Index)
	{
		const APWCapturePoint* Point = Points[Index];
		const float X = Places[Index].X;
		const float Y = Places[Index].Y;
		const FPWCaptureState& State = Point->GetState();
		FLinearColor Color = PWFaction::Color(State.Holder);
		Color.A = 0.75f;
		DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.8f), X - 3.0f * Scale, Y - 3.0f * Scale, Width + 6.0f * Scale, Height + 6.0f * Scale);
		DrawRect(Color, X, Y, Width, Height);
		DrawTextAt(Point->GetDisplayName(), FLinearColor::White, X + Width / 2.0f, Y + 4.0f * Scale, 1.2f * Scale);
		const UPWBaseEnergyComponent& Energy = *Point->GetEnergy();
		if (Energy.IsInUse() && State.Holder != EPWFaction::None)
		{
			// A strip along the bottom of the box. It turns red when the power is out.
			const float Strip = 5.0f * Scale;
			DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.7f), X, Y + Height - Strip, Width, Strip);
			const FLinearColor Level = Energy.GetShare() > 0.5f ? EnergyFullColor : Energy.GetShare() > 0.2f ? EnergyLowColor : NoPowerColor;
			DrawRect(Energy.IsPowered() ? Level : NoPowerColor, X, Y + Height - Strip, Width * (Energy.IsPowered() ? Energy.GetShare() : 1.0f), Strip);
			if (!Energy.IsPowered() && State.Attacker == EPWFaction::None)
			{
				DrawTextAt(TEXT("no power"), NoPowerColor, X + Width / 2.0f, Y + Height + 12.0f * Scale, 1.2f * Scale);
			}
		}
		if (State.Attacker == EPWFaction::None && Energy.IsPowered() && Point->IsDamagedHive())
		{
			const int32 Left = FMath::CeilToInt32(Point->GetRebuildLeft());
			DrawTextAt(Point->IsRebuilding() ? FString::Printf(TEXT("rebuilding %d:%02d"), Left / 60, Left % 60) : FString(TEXT("damaged")),
				FLinearColor::White, X + Width / 2.0f, Y + Height + 12.0f * Scale, 1.2f * Scale);
		}
		if (State.Attacker != EPWFaction::None)
		{
			const float Done = 1.0f - State.SecondsLeft / FMath::Max(1.0f, State.SecondsInAll);
			DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.6f), X, Y + Height, Width, 8.0f * Scale);
			DrawRect(PWFaction::Color(State.Attacker), X, Y + Height, Width * FMath::Clamp(Done, 0.0f, 1.0f), 8.0f * Scale);
			const FString Text = FString::Printf(TEXT("%d:%02d%s"), FMath::CeilToInt32(State.SecondsLeft) / 60, FMath::CeilToInt32(State.SecondsLeft) % 60,
				State.bLosing ? TEXT(", too few") : TEXT(""));
			DrawTextAt(Text, FLinearColor::White, X + Width / 2.0f, Y + Height + 12.0f * Scale, 1.2f * Scale);
		}
	}
}

void APWHUD::DrawMarkers(const APWCharacter& Soldier, float Scale)
{
	const APWGameState* GameState = GetWorld()->GetGameState<APWGameState>();
	if (!GameState || GameState->bFreeForAll)
	{
		return;
	}
	const FLinearColor Color = PWFaction::Color(Soldier.GetFaction());
	constexpr double NameDistance = 4000.0;
	for (TActorIterator<APWCharacter> It(GetWorld()); It; ++It)
	{
		if (*It == &Soldier || !It->IsAlive() || It->IsRiding() || GameState->AreEnemies(Soldier, **It))
		{
			continue;
		}
		const FVector Screen = Project(It->GetActorLocation() + FVector(0, 0, 125));
		if (Screen.Z <= 0.0)
		{
			continue; // Behind the camera.
		}
		const float Size = 8.0f * Scale;
		DrawRect(Color, Screen.X - Size / 2.0f, Screen.Y - Size / 2.0f, Size, Size);
		const APlayerState* State = It->GetPlayerState();
		if (State && FVector::Dist(It->GetActorLocation(), Soldier.GetActorLocation()) < NameDistance)
		{
			DrawTextAt(State->GetPlayerName(), PWFaction::TextColor(Soldier.GetFaction()), Screen.X, Screen.Y - 40.0f * Scale, 1.5f * Scale);
		}
	}
	// Vehicles of this side.
	constexpr double VehicleNameDistance = 10000.0;
	for (TActorIterator<APWVehicle> It(GetWorld()); It; ++It)
	{
		if (!It->IsAlive() || It->GetFaction() != Soldier.GetFaction() || *It == Soldier.GetRider()->GetVehicle())
		{
			continue;
		}
		const FVector Screen = Project(It->GetHullCenter() + FVector(0, 0, It->GetHullHalfSize().Z + 120.0));
		const double Distance = FVector::Dist(It->GetActorLocation(), Soldier.GetActorLocation());
		if (Screen.Z > 0.0 && Distance < VehicleNameDistance)
		{
			const bool bRoom = It->FindFreeSeat() != INDEX_NONE;
			DrawTextAt(FString::Printf(TEXT("%s%s  %.0f m"), *It->GetDisplayName(), !It->HasCrew() ? TEXT(" (empty)") : bRoom ? TEXT("") : TEXT(" (full)"), Distance / 100.0),
				PWFaction::TextColor(Soldier.GetFaction()), Screen.X, Screen.Y, 1.3f * Scale);
		}
	}
	// A supply vehicle fills up at home, which is a long way off.
	const APWSupplyVehicle* Supply = Cast<APWSupplyVehicle>(Soldier.GetRider()->GetVehicle());
	if (Supply && Supply->GetCargo() <= 0.0f && APWBattlefield::GetHomeAt(Soldier.GetActorLocation()) != Soldier.GetFaction())
	{
		const FVector Home = APWBattlefield::GetHomeCentre(Soldier.GetFaction());
		const FVector Screen = Project(Home + FVector(0, 0, 600));
		if (Screen.Z > 0.0)
		{
			DrawTextAt(FString::Printf(TEXT("HOME  %.0f m"), FVector::Dist2D(Home, Soldier.GetActorLocation()) / 100.0),
				PWFaction::TextColor(Soldier.GetFaction()), Screen.X, FMath::Max(Screen.Y, 165.0 * Scale), 1.3f * Scale);
		}
	}
	// A marker that would land on another one moves down below it.
	const float MarkerWidth = 340.0f * Scale;
	const float MarkerHeight = 34.0f * Scale;
	TArray<FVector2D> Placed;
	const bool bSupplies = Cast<APWSupplyVehicle>(Soldier.GetRider()->GetVehicle()) != nullptr;
	for (TActorIterator<APWCapturePoint> It(GetWorld()); It; ++It)
	{
		const bool bHungry = bSupplies && It->GetState().Holder == Soldier.GetFaction() && It->GetEnergy()->GetMissing() > 0.0f;
		if (!It->IsGoalFor(Soldier.GetFaction()) && !bHungry)
		{
			continue;
		}
		const FVector Screen = Project(It->GetConsoleLocation() + FVector(0, 0, 250));
		if (Screen.Z > 0.0)
		{
			const FString What = bHungry ? FString::Printf(TEXT("SUPPLY (%d%%)"), FMath::FloorToInt32(It->GetEnergy()->GetShare() * 100.0f))
				: FString(It->GetState().Holder == Soldier.GetFaction() ? TEXT("DEFEND") : TEXT("TAKE"));
			const double Metres = FVector::Dist2D(It->GetConsoleLocation(), Soldier.GetActorLocation()) / 100.0;
			// Below the row of bases, even when the base is up close.
			FVector2D Spot(Screen.X, FMath::Max(Screen.Y, 165.0 * Scale));
			for (int32 Index = 0; Index < Placed.Num(); ++Index)
			{
				if (FMath::Abs(Placed[Index].X - Spot.X) < MarkerWidth && FMath::Abs(Placed[Index].Y - Spot.Y) < MarkerHeight)
				{
					Spot.Y = Placed[Index].Y + MarkerHeight + 1.0;
					Index = -1; // It may now be on top of another one.
				}
			}
			Placed.Add(Spot);
			DrawTextAt(FString::Printf(TEXT("%s %s  %.0f m"), *What, *It->GetDisplayName(), Metres), FLinearColor::White, Spot.X, Spot.Y, 1.3f * Scale);
		}
	}
}

void APWHUD::DrawUse(const APWCharacter& Soldier, float Scale)
{
	const FPWUseTarget Target = Soldier.GetUse()->FindTarget();
	const APWCapturePoint* Point = Target.Point;
	if (!Point)
	{
		for (TActorIterator<APWCapturePoint> It(GetWorld()); It; ++It)
		{
			// At a console that does nothing yet, say why.
			const EPWFaction Faction = Soldier.GetFaction();
			if (!It->IsAtConsole(Soldier.GetActorLocation()) || It->GetState().Holder == Faction || It->GetState().Attacker == Faction)
			{
				continue;
			}
			const FString Why = It->IsGoalFor(Faction)
				? FString::Printf(TEXT("%d of the %d soldiers needed are in this base"), It->CountInside(Faction), It->GetAttackersNeeded())
				: FString(TEXT("Your side first needs a tower next to this base, and a main base linked to it"));
			DrawCentredText(Why, FLinearColor::White, Canvas->ClipY * 0.62f, 1.4f * Scale);
			return;
		}
		if (const APWVehicle* Vehicle = Soldier.GetRider()->FindVehicle())
		{
			const int32 Seat = Vehicle->FindFreeSeat();
			const TCHAR* What = Seat >= APWVehicle::MaxGuns ? TEXT("ride in") : Seat > 0 ? TEXT("be the gunner of") : Vehicle->Flies() ? TEXT("fly") : TEXT("drive");
			DrawCentredText(FString::Printf(TEXT("Press E to %s the %s"), What, *Vehicle->GetDisplayName()), FLinearColor::White, Canvas->ClipY * 0.62f, 1.4f * Scale);
		}
		return;
	}
	if (Target.Door == INDEX_NONE && Point->CanRebuild(Soldier.GetFaction()))
	{
		const int32 Seconds = FMath::RoundToInt32(Point->GetRebuildSeconds());
		const int32 Cost = FMath::RoundToInt32(Point->GetRebuildCost());
		DrawCentredText(FString::Printf(TEXT("It takes %d:%02d%s, and the shields are down until then"), Seconds / 60, Seconds % 60,
			Cost > 0 ? *FString::Printf(TEXT(" and %d energy"), Cost) : TEXT("")), FLinearColor::White, Canvas->ClipY * 0.62f - 40.0f * Scale, 1.2f * Scale);
	}
	const bool bBrood = Soldier.GetFaction() == EPWFaction::Brood;
	const bool bOwn = Point->GetState().Holder == Soldier.GetFaction();
	const TCHAR* What = bOwn ? (Target.Door != INDEX_NONE ? TEXT("lock") : Point->CanRebuild(Soldier.GetFaction()) ? TEXT("raze and rebuild") : TEXT("stop the capture of")) : bBrood ? TEXT("root into") : TEXT("hack");
	const float Y = Canvas->ClipY * 0.62f;
	const FString Name = Target.Door == INDEX_NONE ? Point->GetDisplayName() : FString(TEXT("the door"));
	DrawCentredText(FString::Printf(TEXT("Hold E to %s %s"), What, *Name), FLinearColor::White, Y, 1.4f * Scale);
	const float Progress = FMath::Clamp(Soldier.GetUse()->GetProgress(), 0.0f, 1.0f);
	if (Progress > 0.0f)
	{
		const float Width = 320.0f * Scale;
		const float X = (Canvas->ClipX - Width) / 2.0f;
		DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.5f), X, Y + 44.0f * Scale, Width, 14.0f * Scale);
		DrawRect(PWFaction::Color(Soldier.GetFaction()), X, Y + 44.0f * Scale, Width * Progress, 14.0f * Scale);
	}
}

void APWHUD::DrawWarnings(const APWCharacter& Soldier, float Scale)
{
	const APWGameState* GameState = GetWorld()->GetGameState<APWGameState>();
	if (!GameState || GameState->bFreeForAll)
	{
		return;
	}
	const FLinearColor Red(1.0f, 0.1f, 0.05f);
	if (GameState->Winner != EPWFaction::None)
	{
		DrawCentredText(FString::Printf(TEXT("%s HOLDS EVERY BASE"), *FString(PWFaction::Name(GameState->Winner)).ToUpper()),
			PWFaction::TextColor(GameState->Winner), Canvas->ClipY * 0.2f, 2.2f * Scale);
		DrawCentredText(TEXT("The war starts again in a moment"), FLinearColor::White, Canvas->ClipY * 0.2f + 60.0f * Scale, 1.3f * Scale);
	}
	const EPWFaction Home = APWBattlefield::GetHomeAt(Soldier.GetActorLocation());
	if (Soldier.IsAlive() && Home != EPWFaction::None && Home != Soldier.GetFaction())
	{
		DrawCentredText(TEXT("TURN BACK: this is the enemy's home"), Red, Canvas->ClipY * 0.3f, 1.8f * Scale);
	}
	for (TActorIterator<APWCapturePoint> It(GetWorld()); It; ++It)
	{
		constexpr float Notice = 20.0f;
		const FVector Local = It->GetActorTransform().InverseTransformPosition(Soldier.GetActorLocation());
		if (It->IsRebuilding() && It->GetRebuildLeft() < Notice && FMath::Max(FMath::Abs(Local.X), FMath::Abs(Local.Y)) < It->GetLayout().HalfSize)
		{
			DrawCentredText(FString::Printf(TEXT("This hive comes down in %d. Everyone in it will be moved outside."), FMath::CeilToInt32(It->GetRebuildLeft())),
				FLinearColor::White, Canvas->ClipY * 0.3f, 1.6f * Scale);
		}
	}
	if (TeamKillTime >= 0.0 && GetWorld()->GetTimeSeconds() - TeamKillTime < 4.0)
	{
		DrawCentredText(FString::Printf(TEXT("You killed %s, who is on your side"), *TeamKillVictim), Red, Canvas->ClipY * 0.72f, 1.4f * Scale);
	}
	DrawShadowedText(FString::Printf(TEXT("%s    T: switch sides"), PWFaction::Name(Soldier.GetFaction())), PWFaction::TextColor(Soldier.GetFaction()),
		50.0f * Scale, 100.0f * Scale, 1.3f * Scale); // Below the row of bases.
}

void APWHUD::DrawShadowedText(const FString& Text, const FLinearColor& Color, float X, float Y, float Scale)
{
	UFont* Font = GEngine->GetLargeFont();
	const float Offset = FMath::Max(1.0f, 1.5f * Scale);
	DrawText(Text, FLinearColor(0.0f, 0.0f, 0.0f, 0.9f), X + Offset, Y + Offset, Font, Scale);
	DrawText(Text, Color, X, Y, Font, Scale);
}

void APWHUD::DrawTextAt(const FString& Text, const FLinearColor& Color, float CentreX, float Y, float Scale)
{
	UFont* Font = GEngine->GetLargeFont();
	float Width = 0.0f;
	float Height = 0.0f;
	GetTextSize(Text, Width, Height, Font, Scale);
	DrawShadowedText(Text, Color, CentreX - Width / 2.0f, Y, Scale);
}

void APWHUD::DrawCentredText(const FString& Text, const FLinearColor& Color, float Y, float Scale)
{
	DrawTextAt(Text, Color, Canvas->ClipX / 2.0f, Y, Scale);
}
