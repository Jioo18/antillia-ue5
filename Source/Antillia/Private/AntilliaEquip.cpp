// Seltenheit des Schiffs und eingebaute Teile wirken auf Fahrt, Rumpf, Geschuetze, Mannschaft und Laderaum.
#include "AntilliaShip.h"
#include "AntilliaShipDamage.h"
#include "AntilliaTimeOfDay.h"
#include "AntilliaPort.h"
#include "EngineUtils.h"
#include "AntilliaGunnery.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"
#include "GameFramework/PlayerController.h"

int32 AAntilliaShip::GetSlots() const
{
	return UAntilliaUpgrades::SlotsFor(HullLengthM, Rarity);
}

int32 AAntilliaShip::GetWeek() const
{
	for (TActorIterator<AAntilliaTimeOfDay> It(GetWorld()); It; ++It) return (It->Day - 1) / 7;
	return 0;
}

void AAntilliaShip::ApplyUpgrades(bool bFresh)
{
	UAntilliaUpgrades* Up = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaUpgrades>() : nullptr;
	// Stufe des Schiffs: bessere Hoelzer, sorgfaeltigere Arbeit
	static const float HullR[] = { 1.f, 1.06f, 1.12f, 1.2f };
	static const float RigR[] = { 1.f, 1.05f, 1.1f, 1.15f };
	static const float SpdR[] = { 1.f, 1.02f, 1.04f, 1.06f };
	static const float LeakR[] = { 1.f, 0.95f, 0.9f, 0.85f };
	const int32 R = FMath::Min<int32>(Rarity, 3);
	FShipMods M;
	M.Hull = M.Armor = HullR[R];
	M.Mast = M.Sail = RigR[R];
	M.Speed = M.Turn = SpdR[R];
	M.Leak = LeakR[R];

	// Teile: Prozentwerte addieren
	float P[(int32)EUpStat::Num] = {};
	if (Up)
	{
		const int32 Slots = GetSlots();
		if (Items.Num() > Slots) Items.SetNum(Slots);
		for (const FShipItem& It : Items)
		{
			for (int32 s = 0; s < (int32)EUpStat::Num; ++s) P[s] += Up->ItemStat(It, (EUpStat)s);
			if (It.Key == FName(TEXT("fernrohr"))) M.Sight *= 1.f + 0.15f * UAntilliaUpgrades::PosMult(It.Rarity);
		}
	}
	auto F = [&](EUpStat S) { return FMath::Max(0.1f, 1.f + P[(int32)S] / 100.f); };
	M.Speed *= F(EUpStat::Speed);
	M.Turn *= F(EUpStat::Turn);
	M.UpwindDeg = P[(int32)EUpStat::Upwind] * 0.25f; // 4 % ~ ein Grad hoeher an den Wind
	M.Hull *= F(EUpStat::Hull);
	M.Armor *= F(EUpStat::Armor);
	M.Leak *= F(EUpStat::Leak);
	M.Repair = F(EUpStat::Repair);
	M.Pump = F(EUpStat::Pump);
	M.Mast *= F(EUpStat::Mast);
	M.Sail *= F(EUpStat::Sail);
	M.Reload = 1.f / F(EUpStat::Reload);     // kuerzere Ladezeit
	M.Accuracy = 1.f / F(EUpStat::Accuracy); // engere Streuung
	M.Range = F(EUpStat::Range);
	M.GunDamage = F(EUpStat::GunDamage);
	M.Crew = F(EUpStat::Crew);
	M.Boarding = F(EUpStat::Boarding);
	M.BoardDef = F(EUpStat::BoardDef);
	M.Morale = F(EUpStat::Morale);
	M.Cargo = F(EUpStat::Cargo);
	M.Fire = F(EUpStat::Fire);
	M.Evasion = P[(int32)EUpStat::Evasion];
	Mods = M;

	if (Damage)
	{
		Damage->LeakMul = M.Leak; Damage->RepairMul = M.Repair; Damage->PumpMul = M.Pump;
		Damage->MastMul = M.Mast; Damage->SailMul = M.Sail; Damage->FireMul = M.Fire; Damage->MoraleMul = M.Morale;
		Damage->ApplyStructure(M.Hull, M.Armor, M.Crew);
		if (bFresh) Damage->Crew = Damage->MaxCrew;
	}
}

void AAntilliaShip::RollLoot(float Bonus)
{
	UAntilliaUpgrades* Up = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaUpgrades>() : nullptr;
	Rarity = UAntilliaUpgrades::RollRarity(Bonus);
	Items.Reset();
	if (Up)
	{
		const int32 N = FMath::RandRange(0, GetSlots());
		for (int32 i = 0; i < N; ++i)
		{
			const FShipItem It = Up->RandomItem(UAntilliaUpgrades::RollRarity(Bonus));
			if (It.Key.IsNone() || Items.ContainsByPredicate([&](const FShipItem& O) { return O.Key == It.Key; })) continue;
			Items.Add(It);
		}
	}
	ApplyUpgrades(true);
}

bool AAntilliaShip::HandleEquipInput(APlayerController* PC, AAntilliaPort* Port)
{
	bEquipOpen = false; // Bildschirm folgt mit dem Hafenbildschirm (Reiter Flotte & Design)
	return false;
}

void AAntilliaShip::EquipTest(APlayerController* PC)
{
	// -AntilliaPortTest: Port Royal, Hafenbildschirm mit allen Reitern als Bild; Ausruestung einbauen und Werte vergleichen
	static const bool bTest = FParse::Param(FCommandLine::Get(), TEXT("AntilliaPortTest"));
	if (!bTest || !Damage || EquipTestStep > 8) return;
	const float T = GetWorld()->GetTimeSeconds();
	AAntilliaPort* Port = nullptr;
	for (TActorIterator<AAntilliaPort> It(GetWorld()); It; ++It) if (It->PortId == FName(TEXT("portroyal"))) Port = *It;
	UAntilliaUpgrades* Up = GetGameInstance()->GetSubsystem<UAntilliaUpgrades>();
	if (!Port || !Up) return;
	static const TCHAR* Shots[5] = { TEXT("port_markt"), TEXT("port_werft"), TEXT("port_flotte"), TEXT("port_taverne"), TEXT("port_gouverneur") };
	if (EquipTestStep == 0 && T > 6.f)
	{
		SetActorLocation(Port->Anchorage); NearPort = Port; bPortOpen = true; bAnchored = true; PortTab = 0;
		Rarity = 2; Damage->Casualty(Damage->Crew / 4); Damage->Wounded = 0;
		const float R0 = Gunnery ? Gunnery->BaseReloadSeconds() : 0.f;
		const float S0 = MaxSpeedKnots * Mods.Speed, H0 = Damage->MaxHull;
		Items = { FShipItem{ TEXT("geschuetzlafetten"), 2 }, FShipItem{ TEXT("kupferbeschlag"), 1 } };
		ApplyUpgrades(false);
		UE_LOG(LogTemp, Display, TEXT("[Ausruestung] Episch, Lafetten (Episch) + Kupfer (Selten): Nachladen %.1f s -> %.1f s, Fahrt %.2f -> %.2f kn, Rumpf %.0f -> %.0f, Plaetze %d"),
			R0, Gunnery ? Gunnery->BaseReloadSeconds() : 0.f, S0, MaxSpeedKnots * Mods.Speed, H0, Damage->MaxHull, GetSlots());
		Up->Inventory = { FShipItem{ TEXT("fernrohr"), 0 }, FShipItem{ TEXT("enternetze"), 1 }, FShipItem{ TEXT("geisterschiff"), 3 } };
		++EquipTestStep;
	}
	else if (EquipTestStep >= 1 && EquipTestStep <= 5 && T > 6.f + EquipTestStep * 2.f)
	{
		PortTab = EquipTestStep - 1;
		FScreenshotRequest::RequestScreenshot(Shots[EquipTestStep - 1], true, false);
		++EquipTestStep;
	}
	else if (EquipTestStep == 6 && T > 19.f) { PortTab = 2; ++EquipTestStep; }
	else if (EquipTestStep == 7 && T > 21.f) { ++EquipTestStep; }
	else if (EquipTestStep == 8 && T > 22.f) { ++EquipTestStep; PC->ConsoleCommand(TEXT("quit")); }
}
