// Schaeden zwischen den Gefechten und Reparatur.
// - Schaeden bleiben am Schiff und gehen mit in den Spielstand: Rumpf, Masten (Stumpf oder Notmast), Segel, Ruder,
//   abmontierte Kanonen, Wasser im Raum.
// - Auf See arbeiten die Zimmerleute (Weltkarte, nicht im Gefecht): Loecher dichten, Segel flicken, Ruder richten,
//   nach etwa einem halben Tag ein Notmast fuer jeden gebrochenen Mast. Das reicht nur fuer einen Teil:
//   Rumpf bis 70 %, Segel bis 75 %, Ruder bis 80 %; ein Notmast ist kuerzer und traegt weniger Segel.
// - Notduerftig gedichtete Rumpfschaeden lassen Wasser sickern: die Pumpen laufen Tag und Nacht (Stimmung, AntilliaCrew).
// - Beschaedigte Schiffe sind langsamer und laufen schlechter an den Wind.
// - Volle Reparatur nur im Hafen (Taste R): Einzelposten mit Preis nach Groesse und Holz, Dauer in Spieltagen.
//   Werft-Haefen arbeiten schneller und guenstiger, kleine Haefen nur Grundreparatur und keine neuen Masten.

#include "AntilliaShip.h"
#include "AntilliaShipDamage.h"
#include "AntilliaShipGenerator.h"
#include "AntilliaPort.h"
#include "AntilliaEconomy.h"
#include "AntilliaCareer.h"
#include "AntilliaTimeOfDay.h"
#include "AntilliaTypes.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"

// ---------------------------------------------------------------------------------------------
// Schadensmodell
// ---------------------------------------------------------------------------------------------

float UAntilliaShipDamage::GetPointingPenaltyDeg() const
{
	// Zerschossene Segel stehen nicht mehr sauber, ein Notmast traegt kein gutes Vorsegel: bis 15 Grad schlechter
	int32 Jury = 0;
	for (uint8 J : JuryMast) Jury += J ? 1 : 0;
	const float SailPen = (1.f - FMath::Clamp(Sails, 0.f, 1.f)) * 12.f;
	const float JuryPen = MastHealth.Num() > 0 ? 8.f * Jury / MastHealth.Num() : 0.f;
	return FMath::Min(15.f, SailPen + JuryPen);
}

void UAntilliaShipDamage::SetWaterTons(float Tons)
{
	Tons = FMath::Max(Tons, 0.f);
	WaterStarboard = WaterPort = Tons * 0.5f;
	WaterBow = WaterStern = Tons * 0.5f;
	Water = Tons;
}

float UAntilliaShipDamage::GetMastStand(int32 Index) const
{
	return Generator ? Generator->GetMastStanding(Index) : (MastHealth.IsValidIndex(Index) && MastHealth[Index] > 0.f ? 1.f : 0.f);
}

void UAntilliaShipDamage::SetMastStand(int32 Index, float Frac)
{
	if (Generator) Generator->SetMastStump(Index, Frac);
}

void UAntilliaShipDamage::SeaRepair(float GameHours)
{
	if (bSinking || bExploded || GameHours <= 0.f) return;
	const float CrewFrac = MaxCrew > 0 ? FMath::Clamp((float)Crew / MaxCrew, 0.f, 1.f) : 1.f;
	const float Work = GameHours * RepairMul * FMath::Clamp(CrewFrac * 1.4f, 0.2f, 1.f);
	// Loecher: auf See endgueltig gestopft
	for (FHole& H : Holes) H.Plug = 1.f;
	// Rumpf: Planken ueber die Schusslöcher, Spanten schienen: 2 % je Stunde bis 70 %
	const float SecMax = MaxHull / 6.f;
	for (float& H : HullSections)
	{
		if (H < SecMax * SeaHullCap) H = FMath::Min(SecMax * SeaHullCap, FMath::Max(H, 0.f) + SecMax * 0.02f * Work);
	}
	// Segel flicken (Reservetuch), Ruder notduerftig richten
	if (Sails < SeaSailCap) Sails = FMath::Min(SeaSailCap, Sails + 0.03f * Work);
	if (Rudder < SeaRudderCap) Rudder = FMath::Min(SeaRudderCap, Rudder + 0.04f * Work);
	// Notmast: aus einer Reservestenge oder Rah, etwa 12 Stunden Arbeit je Mast
	if (JuryMast.Num() != MastHealth.Num()) JuryMast.SetNumZeroed(MastHealth.Num());
	for (int32 i = 0; i < MastHealth.Num(); ++i)
	{
		if (MastHealth[i] > 0.f || JuryMast[i]) continue;
		JuryWork += Work;
		if (JuryWork < 12.f) break;
		JuryWork = 0.f;
		JuryMast[i] = 1;
		MastHealth[i] = 0.25f;
		SetMastStand(i, FMath::Max(GetMastStand(i), 0.55f));
		UE_LOG(LogTemp, Display, TEXT("[Reparatur] %s: Notmast %d gesetzt"), GetOwner() ? *GetOwner()->GetName() : TEXT("-"), i);
		break;
	}
}

void UAntilliaShipDamage::RepairFull(float HullTo, bool bMasts, bool bGuns)
{
	const float SecMax = MaxHull / 6.f;
	for (float& H : HullSections) H = FMath::Max(H, SecMax * HullTo);
	Holes.Reset();
	Seep = 0.f;
	SetWaterTons(0.f);
	Sails = FMath::Max(Sails, HullTo >= 1.f ? 1.f : 0.9f);
	Rudder = 1.f;
	Fire = 0.f;
	if (bMasts)
	{
		for (int32 i = 0; i < MastHealth.Num(); ++i)
		{
			if (MastHealth[i] >= 1.f && GetMastStand(i) >= 1.f && !(JuryMast.IsValidIndex(i) && JuryMast[i])) continue;
			MastHealth[i] = 1.f;
			if (JuryMast.IsValidIndex(i)) JuryMast[i] = 0;
			SetMastStand(i, 2.f);
		}
		JuryWork = 0.f;
	}
	if (bGuns) { GunsPort = GunsPerSide; GunsStarboard = GunsPerSide; }
}

// ---------------------------------------------------------------------------------------------
// Schiff: Zimmerleute auf See, Reparatur im Hafen
// ---------------------------------------------------------------------------------------------

void AAntilliaShip::SeaRepairTick(float Dt)
{
	if (!Damage || Damage->IsOutOfAction()) return;
	RepairAcc += Dt;
	if (RepairAcc < 1.f) return;
	const float Real = RepairAcc;
	RepairAcc = 0.f;
	// Sickerwasser aus notduerftig gedichteten Schaeden (auch im Gefecht)
	const float Hull = Damage->GetHullFraction();
	Damage->Seep = FMath::Max(0.f, 0.85f - Hull) * 2.2f;
	if (IsBattleMode() || IsBoarding() || bPortOpen || !IsWorldMap()) return;
	// Spielzeit: RealSecondsPerHour (20 s) je Stunde, mit der Zeitraffung
	float SecPerHour = 20.f;
	for (TActorIterator<AAntilliaTimeOfDay> It(GetWorld()); It; ++It) { SecPerHour = FMath::Max(It->RealSecondsPerHour, 0.1f); break; }
	Damage->SeaRepair(Real * TimeScaleCache / SecPerHour);
}

AAntilliaShip::FRepairQuote AAntilliaShip::GetRepairQuote(const AAntilliaShip* S, const AAntilliaPort* Port) const
{
	FRepairQuote Q;
	if (!S || !S->Damage) return Q;
	const UAntilliaShipDamage* D = S->Damage;
	const FPortRow* Row = (Port && Port->PortTable) ? Port->PortTable->FindRow<FPortRow>(Port->PortId, TEXT("Reparatur"), false) : nullptr;
	const int32 Yard = Row ? Row->Shipyard : 1;
	// Kleiner Hafen: nur Grundreparatur, keine neuen Masten; grosse Werft: schneller und guenstiger
	Q.HullTo = Yard <= 1 ? 0.9f : 1.f;
	Q.bMasts = Yard >= 2;
	const float PriceF = Yard >= 3 ? 0.85f : 1.f;
	const float DayF = Yard >= 3 ? 0.6f : (Yard <= 1 ? 1.4f : 1.f);
	// Holz: Teak und Mahagoni sind teurer zu ersetzen als Eiche oder Kiefer
	const FString W = S->PlankWood.ToString().ToLower();
	const float WoodF = W.Contains(TEXT("teak")) ? 1.5f : (W.Contains(TEXT("mahog")) || W.Contains(TEXT("cedar")) ? 1.25f : (W.Contains(TEXT("pine")) ? 0.8f : 1.f));
	const float Missing = FMath::Max(0.f, Q.HullTo - D->GetHullFraction());
	Q.Hull = FMath::RoundToInt(Missing * D->MaxHull * 1.2f * WoodF * PriceF);
	float Days = Missing * 12.f;
	for (int32 i = 0; i < D->MastHealth.Num(); ++i)
	{
		const bool bJury = D->JuryMast.IsValidIndex(i) && D->JuryMast[i];
		if (D->MastHealth[i] > 0.f && !bJury && D->GetMastStand(i) >= 1.f) continue;
		++Q.MastsBroken;
		if (!Q.bMasts) continue;
		Q.Masts += FMath::RoundToInt((40.f + S->HullLengthM * 6.f) * WoodF * PriceF);
		Days += 1.5f;
	}
	const float SailMiss = FMath::Max(0.f, 1.f - D->Sails);
	Q.Sails = FMath::RoundToInt(SailMiss * D->MaxHull * 0.35f * PriceF);
	Days += SailMiss * 3.f;
	Q.Rudder = FMath::RoundToInt(FMath::Max(0.f, 1.f - D->Rudder) * (60.f + S->HullLengthM * 3.f) * PriceF);
	Q.GunsMissing = FMath::Max(0, D->GunsPerSide - D->GunsPort) + FMath::Max(0, D->GunsPerSide - D->GunsStarboard);
	Q.Guns = FMath::RoundToInt(Q.GunsMissing * 55.f * PriceF);
	Days += Q.GunsMissing * 0.1f;
	Q.Total = Q.Hull + Q.Masts + Q.Sails + Q.Rudder + Q.Guns;
	Q.Days = Q.Total > 0 ? FMath::Max(0.5f, Days * DayF) : 0.f;
	return Q;
}

bool AAntilliaShip::DoRepair(AAntilliaShip* S, AAntilliaPort* Port)
{
	UAntilliaEconomy* Eco = GetGameInstance()->GetSubsystem<UAntilliaEconomy>();
	const FRepairQuote Q = GetRepairQuote(S, Port);
	if (!Eco || !S || Q.Total <= 0) return false;
	if (Eco->Gold < Q.Total)
	{
		Eco->LastTradeText = FString::Printf(TEXT("Zu wenig Geld: die Reparatur der %s kostet %d Taler."), *S->ShipName.ToString(), Q.Total);
		return false;
	}
	Eco->Gold -= Q.Total;
	S->Damage->RepairFull(Q.HullTo, Q.bMasts, true);
	S->HullPoints = S->MaxHull * S->Damage->GetHullFraction();
	// Liegezeit: die Tage vergehen (Heuer und Proviant laufen weiter)
	for (TActorIterator<AAntilliaTimeOfDay> It(GetWorld()); It; ++It)
	{
		float H = It->Hour + Q.Days * 24.f;
		while (H >= 24.f) { H -= 24.f; It->AdvanceDay(); }
		It->Hour = H;
		break;
	}
	Eco->LastTradeText = FString::Printf(TEXT("%s instand gesetzt: %d Taler, %.1f Tage in der Werft.%s"), *S->ShipName.ToString(), Q.Total, Q.Days,
		(!Q.bMasts && Q.MastsBroken > 0) ? TEXT(" Neue Masten gibt es nur in einem Hafen mit Werft.") : TEXT(""));
	UE_LOG(LogTemp, Display, TEXT("[Reparatur] %s"), *Eco->LastTradeText);
	CrewDayTick(Port);
	return true;
}

bool AAntilliaShip::HandleRepairInput(APlayerController* PC, AAntilliaPort* Port)
{
	const TArray<AAntilliaShip*> Fleet = GetPlayerFleet();
	const int32 N = Fleet.Num() + 1; // letzte Zeile: ganze Flotte
	if (PC->WasInputKeyJustPressed(EKeys::Escape) || PC->WasInputKeyJustPressed(EKeys::R)) { bRepairOpen = false; return true; }
	if (PC->WasInputKeyJustPressed(EKeys::Up) || PC->WasInputKeyJustPressed(EKeys::W)) RepairSel = (RepairSel + N - 1) % N;
	if (PC->WasInputKeyJustPressed(EKeys::Down) || PC->WasInputKeyJustPressed(EKeys::S)) RepairSel = (RepairSel + 1) % N;
	RepairSel = FMath::Clamp(RepairSel, 0, N - 1);
	if (PC->WasInputKeyJustPressed(EKeys::Enter))
	{
		if (RepairSel < Fleet.Num()) DoRepair(Fleet[RepairSel], Port);
		else for (AAntilliaShip* S : Fleet) DoRepair(S, Port);
	}
	return true;
}

void AAntilliaShip::RepairTest(APlayerController* PC)
{
	// -AntilliaRepairTest: Schaeden setzen (Rumpf 40 %, Mast gebrochen, Segel 30 %, 3 Kanonen verloren),
	// eine Woche auf See (Notreparatur), speichern/laden, dann im naechsten Hafen voll reparieren
	static const bool bTest = FParse::Param(FCommandLine::Get(), TEXT("AntilliaRepairTest"));
	if (!bTest || !Damage) return;
	const float T = GetWorld()->GetTimeSeconds();
	UAntilliaEconomy* Eco = GetGameInstance()->GetSubsystem<UAntilliaEconomy>();
	auto Log = [&](const TCHAR* What)
	{
		FString Masts;
		for (int32 i = 0; i < Damage->MastHealth.Num(); ++i) Masts += FString::Printf(TEXT("%.2f%s "), Damage->GetMastStand(i), Damage->JuryMast.IsValidIndex(i) && Damage->JuryMast[i] ? TEXT("N") : TEXT(""));
		UE_LOG(LogTemp, Display, TEXT("[Reparaturtest] %s: Rumpf %.0f %%, Segel %.0f %%, Ruder %.0f %%, Masten %s, Kanonen %d/%d, Wasser %.1f t, Sickern %.2f t/min, Fahrt x%.2f, Hoehe am Wind -%.0f Grad, Kasse %d"),
			What, Damage->GetHullFraction() * 100.f, Damage->Sails * 100.f, Damage->Rudder * 100.f, *Masts, Damage->GunsPort, Damage->GunsStarboard, Damage->Water, Damage->Seep,
			Damage->GetSpeedFactor(), Damage->GetPointingPenaltyDeg(), Eco ? Eco->Gold : -1);
	};
	if (RepairTestStep == 0 && T > 4.f)
	{
		for (float& H : Damage->HullSections) H = Damage->MaxHull / 6.f * 0.4f;
		Damage->DebugBreakMast(0, 0.3f, FVector(0, 1, 0));
		Damage->Sails = 0.3f; Damage->Rudder = 0.5f;
		Damage->GunsPort = FMath::Max(0, Damage->GunsPort - 2); Damage->GunsStarboard = FMath::Max(0, Damage->GunsStarboard - 1);
		Damage->Crew = Damage->MaxCrew;
		Log(TEXT("nach dem Gefecht"));
		++RepairTestStep;
	}
	else if (RepairTestStep == 1 && T > 8.f)
	{
		// Sieben Tage Zimmermannsarbeit in Schritten (wie auf See)
		for (int32 h = 0; h < 7 * 24; ++h) Damage->SeaRepair(1.f);
		SeaRepairTick(2.f);
		Log(TEXT("nach 7 Tagen auf See"));
		SaveGameState(TEXT("Reparaturtest"));
		++RepairTestStep;
	}
	else if (RepairTestStep == 2 && T > 10.f)
	{
		LoadGameState();
		++RepairTestStep;
	}
	else if (RepairTestStep == 3 && T > 16.f)
	{
		Log(TEXT("nach dem Laden"));
		AAntilliaPort* Best = nullptr;
		for (TActorIterator<AAntilliaPort> It(GetWorld()); It; ++It) if (!Best || FVector::Dist2D(It->GetActorLocation(), GetActorLocation()) < FVector::Dist2D(Best->GetActorLocation(), GetActorLocation())) Best = *It;
		if (Best)
		{
			const FRepairQuote Q = GetRepairQuote(this, Best);
			UE_LOG(LogTemp, Display, TEXT("[Reparaturtest] Angebot %s: Rumpf %d, Masten %d (%d gebrochen), Segel %d, Ruder %d, Kanonen %d (%d fehlen) = %d Taler, %.1f Tage"),
				*Best->PortName.ToString(), Q.Hull, Q.Masts, Q.MastsBroken, Q.Sails, Q.Rudder, Q.Guns, Q.GunsMissing, Q.Total, Q.Days);
			NearPort = Best;
		}
		FScreenshotRequest::RequestScreenshot(TEXT("rep_notmast"), true, false);
		++RepairTestStep;
	}
	else if (RepairTestStep == 4 && T > 18.f) { if (AAntilliaPort* P = NearPort.Get()) { SetActorLocation(P->Anchorage); SpeedKnots = 0.f; bAnchored = true; } bPortOpen = true; bRepairOpen = true; RepairSel = 0; ++RepairTestStep; }
	else if (RepairTestStep == 5 && T > 19.5f)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("rep_werft"), true, false);
		++RepairTestStep;
	}
	else if (RepairTestStep == 6 && T > 21.f)
	{
		if (AAntilliaPort* P = NearPort.Get()) DoRepair(this, P);
		Log(TEXT("nach der Werft"));
		bRepairOpen = false; bPortOpen = false;
		++RepairTestStep;
	}
	else if (RepairTestStep == 7 && T > 23.f)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("rep_repariert"), true, false);
		++RepairTestStep;
	}
	else if (RepairTestStep == 8 && T > 25.f) { ++RepairTestStep; PC->ConsoleCommand(TEXT("quit")); }
}
