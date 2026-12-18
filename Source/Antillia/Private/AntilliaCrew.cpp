// Mannschaft und Schiffsbuch (Taste I).
// Jedes Schiff hat eine Sollstaerke (Klasse) und eine Iststaerke aus Matrosen, Marinesoldaten und Offizieren; Verwundete
// liegen im Lazarett und kommen langsam zurueck. Je Spieltag wird abgerechnet:
// - Heuer aus der Kasse (Matrose 0,25, Marinesoldat 0,35, Offizier 1,5 Taler am Tag); ohne Geld sinkt die Stimmung,
//   im Hafen laufen dann Leute davon.
// - Proviant (1,6 kg) und Trinkwasser (4,5 l) je Mann und Tag aus der Ladung; bei Mangel sinken Stimmung und Gesundheit.
// - Drill: steigt mit Seezeit (bis 75) und im Gefecht (jeder Schuss, jedes Entergefecht), neue Leute verduennen ihn.
//   Drill wirkt auf Nachladen, Wenden/Manoever und die Kampfkraft beim Entern.
// Anheuern im Hafen: Angebot nach Hafengroesse, Handgeld je Mann. Marinesoldaten nur in Haefen der eigenen Flagge.
// Prisenbesatzungen werden beim Nehmen einer Prise abgestellt und kehren beim naechsten Einlaufen zurueck.

#include "AntilliaShip.h"
#include "AntilliaShipDamage.h"
#include "AntilliaPort.h"
#include "AntilliaEconomy.h"
#include "AntilliaCareer.h"
#include "AntilliaTimeOfDay.h"
#include "AntilliaWindSubsystem.h"
#include "AntilliaTypes.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	constexpr float WageSailor = 0.25f, WageMarine = 0.35f, WageOfficer = 1.5f;

	const FPortRow* PortRowOf(const AAntilliaPort* Port)
	{
		return (Port && Port->PortTable) ? Port->PortTable->FindRow<FPortRow>(Port->PortId, TEXT("Mannschaft"), false) : nullptr;
	}
	int32 RandRound(float X)
	{
		int32 N = FMath::FloorToInt(X);
		if (FMath::FRand() < X - N) ++N;
		return N;
	}
	int32 CampaignDayOf(UWorld* W)
	{
		for (TActorIterator<AAntilliaTimeOfDay> It(W); It; ++It) return It->CampaignDay;
		return -1;
	}
	/** Matrosen = alle Gesunden ausser Marinesoldaten und Offizieren */
	int32 Sailors(const UAntilliaShipDamage* D) { return FMath::Max(0, D->Crew - D->Marines - D->Officers); }
}

int32 AAntilliaShip::GetOfficerTarget() const
{
	// Kommandant, Leutnants, Master, Arzt, Zahlmeister, Faehnriche: etwa 1 von 25 Mann
	return Damage ? FMath::Max(1, FMath::RoundToInt(Damage->MaxCrew * 0.04f)) : 1;
}

int32 AAntilliaShip::GetMarineTarget() const
{
	if (!Damage || ShipRole == TEXT("Trader") || Nation == TEXT("PIR")) return 0;
	// Royal Navy um 1800: ein Linienschiff 1. Rang fuehrte etwa 18 %, eine Fregatte 14 %, kleine Schiffe 8 %
	const float Share = GunCount >= 50 ? 0.18f : (GunCount >= 28 ? 0.14f : 0.08f);
	return FMath::RoundToInt(Damage->MaxCrew * Share);
}

void AAntilliaShip::InitCrewMix()
{
	if (!Damage) return;
	UAntilliaShipDamage* D = Damage;
	D->Officers = FMath::Min(GetOfficerTarget(), D->Crew);
	// Spieler-Schiffe beginnen ohne Marinesoldaten, wenn die Klasse keine vorsieht; Kriegsschiffe mit vollem Soll
	D->Marines = FMath::Min(GetMarineTarget(), D->Crew - D->Officers);
	D->Wounded = 0;
	D->MoraleCap = 100.f;
	// Ausbildung nach Rolle: Kriegsmarine eingespielt, Piraten kampferprobt, Handelsfahrer wenig an Geschuetzen geuebt
	if (ShipRole == TEXT("Trader")) D->Drill = 25.f;
	else if (ShipRole == TEXT("Pirate") || Nation == TEXT("PIR")) D->Drill = 55.f;
	else if (bPlayerFleet || IsPlayerControlled()) D->Drill = 45.f;
	else D->Drill = 65.f;
}

float AAntilliaShip::GetFleetWagesPerDay() const
{
	float W = 0.f;
	TArray<AAntilliaShip*> Fleet = GetPlayerFleet();
	if (Fleet.Num() == 0) Fleet.Add(const_cast<AAntilliaShip*>(this));
	for (const AAntilliaShip* S : Fleet)
	{
		if (!S->Damage) continue;
		const UAntilliaShipDamage* D = S->Damage;
		W += (Sailors(D) + D->Wounded) * WageSailor + D->Marines * WageMarine + D->Officers * WageOfficer;
	}
	return W;
}

int32 AAntilliaShip::GetFleetMen() const
{
	int32 N = 0;
	TArray<AAntilliaShip*> Fleet = GetPlayerFleet();
	if (Fleet.Num() == 0) Fleet.Add(const_cast<AAntilliaShip*>(this));
	for (const AAntilliaShip* S : Fleet) if (S->Damage) N += S->Damage->Crew + S->Damage->Wounded;
	return N;
}

int32 AAntilliaShip::SailorBounty(const AAntilliaPort* Port)
{
	// Handgeld: Bukaniere im Piratennest kommen fuer einen Anteil an der Beute fast umsonst
	const FPortRow* Row = PortRowOf(Port);
	return (Row && Row->PirateHaven) ? 4 : 8;
}

int32 AAntilliaShip::GetHireSailors(const AAntilliaPort* Port) const
{
	const UAntilliaCareer* Car = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaCareer>() : nullptr;
	if (!Port || !Car) return 0;
	const FPortRow* Row = PortRowOf(Port);
	const float Max = (12.f + (Row ? Row->Shipyard : 2) * 9.f) * ((Row && Row->PirateHaven) ? 1.5f : 1.f);
	const float Used = Car->HiredSailors.FindRef(Port->PortId);
	return FMath::Max(0, FMath::FloorToInt(Max - Used));
}

int32 AAntilliaShip::GetHireMarines(const AAntilliaPort* Port) const
{
	const UAntilliaCareer* Car = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaCareer>() : nullptr;
	if (!Port || !Car) return 0;
	// Seesoldaten stellt nur die eigene Nation, und Piraten bekommen keine
	if (Car->Career == ECareer::Pirate || Port->Nation != Car->GetPlayerFlag()) return 0;
	const FPortRow* Row = PortRowOf(Port);
	const float Max = 2.f + (Row ? Row->Shipyard : 2) * 2.f;
	const float Used = Car->HiredMarines.FindRef(Port->PortId);
	return FMath::Max(0, FMath::FloorToInt(Max - Used));
}

int32 AAntilliaShip::HireCrew(AAntilliaShip* S, AAntilliaPort* Port, bool bMarines)
{
	UAntilliaEconomy* Eco = GetGameInstance()->GetSubsystem<UAntilliaEconomy>();
	UAntilliaCareer* Car = GetGameInstance()->GetSubsystem<UAntilliaCareer>();
	if (!S || !S->Damage || !Port || !Eco || !Car) return 0;
	UAntilliaShipDamage* D = S->Damage;
	const int32 Room = D->MaxCrew - D->Crew - D->Wounded;
	if (Room <= 0) { Car->CrewNews = FString::Printf(TEXT("%s hat ihre Sollstaerke (%d Mann)."), *S->ShipName.ToString(), D->MaxCrew); return 0; }
	const FPortRow* Row = PortRowOf(Port);
	int32 N = 0, Price = 0;
	if (bMarines)
	{
		const int32 Want = FMath::Max(0, S->GetMarineTarget() - D->Marines);
		if (Want <= 0) { Car->CrewNews = TEXT("Die Marinesoldaten sind vollzaehlig (Soll nach Schiffsklasse)."); return 0; }
		N = FMath::Min3(Want, Room, GetHireMarines(Port));
		N = FMath::Min(N, Eco->Gold / MarineBounty);
		if (N <= 0) { Car->CrewNews = GetHireMarines(Port) <= 0 ? TEXT("Hier stellt niemand Marinesoldaten.") : TEXT("Zu wenig Geld fuer das Handgeld."); return 0; }
		Price = N * MarineBounty;
		D->Marines += N;
		Car->HiredMarines.FindOrAdd(Port->PortId) += N;
	}
	else
	{
		// Zuerst fehlende Offiziere (Steuerleute, Bootsmaenner aus dem Hafen), dann Matrosen bis zur Sollstaerke
		const int32 Off = FMath::Clamp(S->GetOfficerTarget() - D->Officers, 0, Room);
		const int32 OffN = FMath::Min(Off, Eco->Gold / OfficerBounty);
		D->Officers += OffN;
		Price += OffN * OfficerBounty;
		const int32 Bounty = SailorBounty(Port);
		N = FMath::Min3(Room - OffN, GetHireSailors(Port), (Eco->Gold - Price) / Bounty);
		N = FMath::Max(N, 0);
		if (N + OffN <= 0) { Car->CrewNews = GetHireSailors(Port) <= 0 ? TEXT("Im Hafen ist niemand mehr zu haben - in ein paar Tagen wieder.") : TEXT("Zu wenig Geld fuer das Handgeld."); return 0; }
		Price += N * Bounty;
		Car->HiredSailors.FindOrAdd(Port->PortId) += N;
		N += OffN;
	}
	// Neue Leute: im Piratennest kampferprobte Bukaniere, sonst Landratten und Seeleute aus der Handelsfahrt
	const float RecruitDrill = bMarines ? 55.f : ((Row && Row->PirateHaven) ? 40.f : 15.f);
	D->Drill = (D->Drill * D->Crew + RecruitDrill * N) / FMath::Max(1, D->Crew + N);
	D->Crew += N;
	Eco->Gold -= Price;
	Car->CrewNews = FString::Printf(TEXT("%d %s angeheuert fuer %d Taler Handgeld (%s: %d/%d Mann, Drill %.0f)."), N,
		bMarines ? TEXT("Marinesoldaten") : TEXT("Mann"), Price, *S->ShipName.ToString(), D->Crew + D->Wounded, D->MaxCrew, D->Drill);
	return N;
}

int32 AAntilliaShip::BuyStores(AAntilliaPort* Port, int32 Days)
{
	UAntilliaEconomy* Eco = GetGameInstance()->GetSubsystem<UAntilliaEconomy>();
	UAntilliaCareer* Car = GetGameInstance()->GetSubsystem<UAntilliaCareer>();
	if (!Port || !Eco || !Car) return 0;
	const int32 Men = GetFleetMen();
	const int32 NeedFood = FMath::Max(0, FMath::CeilToInt(Men * FoodPerManDay * Days) - Eco->Cargo.FindRef(TEXT("provisions")));
	const int32 NeedWater = FMath::Max(0, FMath::CeilToInt(Men * WaterPerManDay * Days) - Eco->Cargo.FindRef(TEXT("water")));
	const int32 Gold0 = Eco->Gold;
	const int32 F = NeedFood > 0 ? Eco->Buy(Port->PortId, TEXT("provisions"), NeedFood) : 0;
	const int32 W = NeedWater > 0 ? Eco->Buy(Port->PortId, TEXT("water"), NeedWater) : 0;
	Car->CrewNews = (F + W) > 0
		? FString::Printf(TEXT("Fuer %d Tage eingekauft: %d t Proviant, %d t Wasser (%d Taler)."), Days, F, W, Gold0 - Eco->Gold)
		: (NeedFood + NeedWater > 0 ? TEXT("Kein Platz im Laderaum oder zu wenig Geld.") : FString::Printf(TEXT("Proviant und Wasser reichen schon %d Tage."), Days));
	UpdateFleetCargo();
	return F + W;
}

int32 AAntilliaShip::DetachPrizeCrew(const AAntilliaShip* Prize)
{
	UAntilliaCareer* Car = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaCareer>() : nullptr;
	if (!Damage || !Prize || !Car) return 0;
	// Etwa jeder Zehnte der Prisen-Sollstaerke, mindestens 3 (ein Steuermann und zwei Mann), hoechstens 25;
	// das eigene Schiff behaelt mindestens 60 % seiner Leute
	const int32 PrizeMax = Prize->Damage ? Prize->Damage->MaxCrew : 20;
	int32 N = FMath::Clamp(FMath::RoundToInt(PrizeMax * 0.1f), 3, 25);
	N = FMath::Min(N, Sailors(Damage) - FMath::CeilToInt(Damage->MaxCrew * 0.6f) + Damage->Marines + Damage->Officers);
	N = FMath::Clamp(N, 0, Sailors(Damage));
	Damage->Crew -= N;
	Car->PrizeCrewAway += N;
	return N;
}

void AAntilliaShip::OnEnterPortCrew(AAntilliaPort* Port)
{
	UAntilliaCareer* Car = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaCareer>() : nullptr;
	if (!Car || !Port) return;
	FString News;
	// Prisenbesatzungen haben ihre Prisen abgeliefert und finden zur Flotte zurueck
	if (Car->PrizeCrewAway > 0)
	{
		int32 Left = Car->PrizeCrewAway;
		for (AAntilliaShip* S : GetPlayerFleet().Num() > 0 ? GetPlayerFleet() : TArray<AAntilliaShip*>{ this })
		{
			if (!S->Damage || Left <= 0) continue;
			const int32 Room = FMath::Max(0, S->Damage->MaxCrew - S->Damage->Crew - S->Damage->Wounded);
			const int32 N = FMath::Min(Room, Left);
			S->Damage->Crew += N;
			Left -= N;
		}
		News += FString::Printf(TEXT("%d Mann Prisenbesatzung zurueck an Bord%s. "), Car->PrizeCrewAway - Left, Left > 0 ? *FString::Printf(TEXT(", %d abgemustert (kein Platz)"), Left) : TEXT(""));
		Car->PrizeCrewAway = 0;
	}
	if (!News.IsEmpty()) Car->CrewNews = News.TrimEnd();
}

void AAntilliaShip::CrewDay(AAntilliaPort* Port, FString& News)
{
	UAntilliaEconomy* Eco = GetGameInstance()->GetSubsystem<UAntilliaEconomy>();
	UAntilliaCareer* Car = GetGameInstance()->GetSubsystem<UAntilliaCareer>();
	TArray<AAntilliaShip*> Fleet = GetPlayerFleet();
	if (Fleet.Num() == 0) Fleet.Add(this);

	// --- Heuer ---
	Car->WageAcc = FMath::Min(Car->WageAcc + GetFleetWagesPerDay(), GetFleetWagesPerDay() * 60.f); // Rueckstand hoechstens zwei Monate
	const int32 Due = FMath::FloorToInt(Car->WageAcc);
	bool bPaid = true;
	if (Due > 0)
	{
		if (Eco->Gold >= Due) { Eco->Gold -= Due; Car->WageAcc -= Due; Car->UnpaidDays = 0; }
		else { bPaid = false; ++Car->UnpaidDays; }
	}

	// --- Proviant und Wasser (ganze Tonnen aus der Ladung) ---
	const int32 Men = GetFleetMen();
	auto Consume = [&](float& Acc, float PerMan, const TCHAR* Good) -> bool
	{
		Acc += Men * PerMan;
		bool bShort = false;
		while (Acc >= 1.f)
		{
			Acc -= 1.f;
			int32* Have = Eco->Cargo.Find(Good);
			if (Have && *Have > 0) { if (--*Have <= 0) Eco->Cargo.Remove(Good); }
			else bShort = true;
		}
		// Auch eine angebrochene Tonne reicht nur, wenn noch etwas da ist
		if (Eco->Cargo.FindRef(Good) <= 0 && Acc > 0.05f && Men > 0) bShort = true;
		return bShort;
	};
	// Im Hafen gibt es frisches Wasser und Essen an Land: dann wird nichts verbraucht
	const bool bAshore = Port != nullptr && bPortOpen;
	Car->bHungry = bAshore ? false : Consume(Car->FoodAcc, FoodPerManDay, TEXT("provisions"));
	Car->bThirsty = bAshore ? false : Consume(Car->WaterAcc, WaterPerManDay, TEXT("water"));

	int32 Healed = 0, Died = 0, Deserted = 0, Sick = 0;
	for (AAntilliaShip* S : Fleet)
	{
		UAntilliaShipDamage* D = S->Damage;
		if (!D) continue;
		// --- Stimmung ---
		float Delta = 4.f;
		if (!bPaid) Delta -= 6.f + FMath::Min(Car->UnpaidDays, 6);
		if (Car->bHungry) Delta -= 10.f;
		if (Car->bThirsty) Delta -= 15.f;
		// Pumpen Tag und Nacht (Sickerwasser aus notduerftig gedichteten Schaeden) zehren an den Leuten
		if (!bAshore && D->Seep > 0.3f) Delta -= FMath::Min(6.f, D->Seep * 4.f);
		D->MoraleCap = FMath::Clamp(D->MoraleCap + Delta, 10.f, 100.f);
		D->Morale = FMath::Min(D->Morale, D->MoraleCap);

		// --- Gesundheit: Verwundete erholen sich (etwa jeder Zehnte am Tag), einige sterben am Wundfieber ---
		if (D->Wounded > 0)
		{
			const int32 Dead = RandRound(D->Wounded * 0.01f);
			const int32 Back = (Car->bHungry || Car->bThirsty) ? 0 : FMath::Min(D->Wounded - Dead, FMath::Max(1, RandRound(D->Wounded * 0.1f)));
			D->Wounded -= Dead + Back;
			D->Crew += Back;
			Healed += Back; Died += Dead;
		}
		// Hunger und Durst: Skorbut, Ruhr, Erschoepfung
		if (Car->bHungry || Car->bThirsty)
		{
			const int32 N = FMath::Min(Sailors(D), RandRound(D->Crew * (Car->bThirsty ? 0.04f : 0.02f)));
			const int32 Dead = RandRound(N * 0.25f);
			D->Crew -= N;
			D->Wounded += N - Dead;
			Sick += N; Died += Dead;
		}
		// --- Fahnenflucht im Hafen bei schlechter Stimmung oder ausstehender Heuer ---
		if (Port)
		{
			const float Rate = FMath::Clamp(0.025f * Car->UnpaidDays + FMath::Max(0.f, 45.f - D->MoraleCap) / 45.f * 0.08f, 0.f, 0.25f);
			if (Rate > 0.f)
			{
				const int32 Ns = FMath::Min(Sailors(D), RandRound(Sailors(D) * Rate));
				const int32 Nm = FMath::Min(D->Marines, RandRound(D->Marines * Rate * 0.3f));
				D->Crew -= Ns + Nm;
				D->Marines -= Nm;
				Deserted += Ns + Nm;
			}
		}
		// --- Drill: auf See jeden Tag Exerzieren an Kanonen und in der Takelage (bis 75, darueber nur im Gefecht) ---
		if (!Port && D->Drill < 75.f) D->AddDrill(FMath::Min(0.6f, 75.f - D->Drill));
	}

	// Angebot zum Anheuern erholt sich in allen Haefen (15 % am Tag)
	for (TPair<FName, float>& P : Car->HiredSailors) P.Value *= 0.85f;
	for (TPair<FName, float>& P : Car->HiredMarines) P.Value *= 0.85f;
	for (TPair<FName, float>& P : Car->HiredVeterans) P.Value *= 0.85f;
	for (TPair<FName, float>& P : Car->HiredOfficers) P.Value *= 0.85f;

	if (!bPaid) News += FString::Printf(TEXT("Heuer nicht bezahlt (%d Taler offen, %d Tage). "), FMath::FloorToInt(Car->WageAcc), Car->UnpaidDays);
	if (Car->bHungry) News += TEXT("Kein Proviant mehr an Bord! ");
	if (Car->bThirsty) News += TEXT("Das Trinkwasser ist aus! ");
	if (Sick > 0) News += FString::Printf(TEXT("%d krank. "), Sick);
	if (Died > 0) News += FString::Printf(TEXT("%d gestorben. "), Died);
	if (Deserted > 0) News += FString::Printf(TEXT("%d desertiert. "), Deserted);
	if (Healed > 0) News += FString::Printf(TEXT("%d genesen. "), Healed);
}

void AAntilliaShip::CrewDayTick(AAntilliaPort* Port)
{
	UAntilliaCareer* Car = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaCareer>() : nullptr;
	if (!Car || !IsPlayerControlled()) return;
	const int32 Today = CampaignDayOf(GetWorld());
	if (Today < 0) return;
	if (Car->CrewLastDay < 0 || Today < Car->CrewLastDay) { Car->CrewLastDay = Today; return; }
	const int32 Days = FMath::Min(Today - Car->CrewLastDay, 60);
	if (Days <= 0) return;
	Car->CrewLastDay = Today;
	// Im Hafen nur, wenn wirklich eingelaufen (sonst vor Anker auf Reede: es zaehlt wie See)
	AAntilliaPort* InPort = bPortOpen ? Port : nullptr;
	FString News;
	for (int32 d = 0; d < Days; ++d) CrewDay(InPort, News);
	UpdateFleetCargo();
	if (!News.IsEmpty())
	{
		Car->CrewNews = News.TrimEnd();
		const bool bBad = News.Contains(TEXT("nicht")) || News.Contains(TEXT("!")) || News.Contains(TEXT("desertiert")) || News.Contains(TEXT("gestorben"));
		if (GEngine && bBad) GEngine->AddOnScreenDebugMessage(24, 10.f, FColor(240, 150, 110), FString::Printf(TEXT("Schiffsbuch: %s"), *Car->CrewNews));
		UE_LOG(LogTemp, Display, TEXT("[Mannschaft] Tag %d: %s"), Today, *Car->CrewNews);
	}
}

bool AAntilliaShip::HandleLogInput(APlayerController* PC, AAntilliaPort* Port)
{
	TArray<AAntilliaShip*> Fleet = GetPlayerFleet();
	if (Fleet.Num() == 0) Fleet.Add(this);
	if (PC->WasInputKeyJustPressed(EKeys::I) || PC->WasInputKeyJustPressed(EKeys::Escape)) { bLogOpen = false; return true; }
	if (PC->WasInputKeyJustPressed(EKeys::W) || PC->WasInputKeyJustPressed(EKeys::Up)) LogSel = (LogSel + Fleet.Num() - 1) % Fleet.Num();
	if (PC->WasInputKeyJustPressed(EKeys::S) || PC->WasInputKeyJustPressed(EKeys::Down)) LogSel = (LogSel + 1) % Fleet.Num();
	LogSel = FMath::Clamp(LogSel, 0, Fleet.Num() - 1);
	// Umladen zwischen dem gewaehlten Schiff und dem Flaggschiff: im Hafen oder bei ruhiger See
	const bool bU = PC->WasInputKeyJustPressed(EKeys::U), bJ = PC->WasInputKeyJustPressed(EKeys::J);
	if ((bU || bJ) && Fleet.IsValidIndex(LogSel) && Fleet[LogSel] != Fleet[0])
	{
		UAntilliaEconomy* Eco = GetGameInstance()->GetSubsystem<UAntilliaEconomy>();
		const UAntilliaWindSubsystem* W = GetWorld()->GetSubsystem<UAntilliaWindSubsystem>();
		const bool bCalm = (Port && bPortOpen) || ((!W || W->GetWindKnots() < 16.f) && !IsBattleMode());
		if (!bCalm) { if (Eco) Eco->LastTradeText = TEXT("Zu viel Seegang zum Umladen."); }
		else
		{
			SyncHolds();
			AAntilliaShip* From = bU ? Fleet[LogSel] : Fleet[0];
			AAntilliaShip* To = bU ? Fleet[0] : Fleet[LogSel];
			int32 Moved = 0;
			TArray<FName> Ks; From->Hold.GetKeys(Ks);
			for (const FName& K : Ks) Moved += From->MoveHold(To, K, From->Hold.FindRef(K));
			if (UAntilliaCareer* Cr = GetGameInstance()->GetSubsystem<UAntilliaCareer>()) Cr->CrewNews = FString::Printf(TEXT("%d t von der %s in die %s umgeladen."), Moved, *From->ShipName.ToString(), *To->ShipName.ToString());
		}
	}
	// Im Hafen: H anheuern (Offiziere und Matrosen bis Soll), M Marinesoldaten, B Proviant und Wasser fuer 30 Tage
	if (Port && bPortOpen)
	{
		if (PC->WasInputKeyJustPressed(EKeys::B)) BuyStores(Port, 30);
	}
	return true;
}

void AAntilliaShip::CrewTest(APlayerController* PC)
{
	// -AntilliaCrewTest: Hafen, Verluste, Anheuern, Vorraete, zehn Tage ohne Heuer, drei Tage ohne Proviant, Prise, Einlaufen
	static const bool bTest = FParse::Param(FCommandLine::Get(), TEXT("AntilliaCrewTest"));
	if (!bTest || CrewTestStep > 6 || !Damage) return;
	UAntilliaEconomy* Eco = GetGameInstance()->GetSubsystem<UAntilliaEconomy>();
	UAntilliaCareer* Car = GetGameInstance()->GetSubsystem<UAntilliaCareer>();
	const float T = GetWorld()->GetTimeSeconds();
	AAntilliaPort* Port = nullptr;
	for (TActorIterator<AAntilliaPort> It(GetWorld()); It; ++It) if (It->PortId == FName(TEXT("portroyal"))) Port = *It;
	if (!Port) return;
	UAntilliaShipDamage* D = Damage;
	auto Log = [&](const TCHAR* What)
	{
		UE_LOG(LogTemp, Display, TEXT("[Mannschaft] %s: %d/%d Mann (Matrosen %d, Marinesoldaten %d, Offiziere %d, verwundet %d), Drill %.1f, Stimmung %.0f, Moral %.0f, Kasse %d, Proviant %d t, Wasser %d t, Heuer %.1f/Tag, offen %d Tage | %s"),
			What, D->Crew + D->Wounded, D->MaxCrew, Sailors(D), D->Marines, D->Officers, D->Wounded, D->Drill, D->MoraleCap, D->Morale, Eco->Gold,
			Eco->Cargo.FindRef(TEXT("provisions")), Eco->Cargo.FindRef(TEXT("water")), GetFleetWagesPerDay(), Car->UnpaidDays, *Car->CrewNews);
	};
	if (CrewTestStep == 0 && T > 7.f)
	{
		SetActorLocation(Port->Anchorage);
		NearPort = Port;
		bPortOpen = true; bAnchored = true; bLogOpen = true; LogSel = 0;
		Eco->Gold = 3000;
		// Ein schweres Gefecht hinter sich: ein Drittel getroffen, Drill niedrig
		D->Casualty(FMath::RoundToInt(D->MaxCrew * 0.35f));
		D->Drill = 30.f;
		Log(TEXT("nach dem Gefecht"));
		++CrewTestStep;
	}
	else if (CrewTestStep == 1 && T > 9.f)
	{
		HireCrew(this, Port, false);
		Log(TEXT("angeheuert"));
		HireCrew(this, Port, true);
		Log(TEXT("Marinesoldaten"));
		BuyStores(Port, 30);
		Log(TEXT("Vorraete"));
		++CrewTestStep;
	}
	else if (CrewTestStep == 2 && T > 15.f)
	{
		// Zehn Tage auf See ohne Geld
		bPortOpen = false; bLogOpen = true;
		Eco->Gold = 0;
		FString News;
		for (int32 d = 0; d < 10; ++d) CrewDay(nullptr, News);
		Car->CrewNews = News;
		Log(TEXT("10 Tage See ohne Heuer"));
		++CrewTestStep;
	}
	else if (CrewTestStep == 3 && T > 17.f)
	{
		// Vorraete ueber Bord: drei Tage Hunger und Durst
		Eco->Cargo.Remove(TEXT("provisions"));
		Eco->Cargo.Remove(TEXT("water"));
		FString News;
		for (int32 d = 0; d < 3; ++d) CrewDay(nullptr, News);
		Car->CrewNews = News;
		Log(TEXT("3 Tage ohne Proviant und Wasser"));
		++CrewTestStep;
	}
	else if (CrewTestStep == 4 && T > 19.f)
	{
		// Prise genommen: Prisenbesatzung abstellen
		const int32 N = DetachPrizeCrew(this);
		Car->CrewNews = FString::Printf(TEXT("Prisenbesatzung %d Mann abgestellt"), N);
		Log(TEXT("Prise"));
		++CrewTestStep;
	}
	else if (CrewTestStep == 5 && T > 20.f)
	{
		// Einlaufen ohne Geld: Prisenbesatzung kommt zurueck, ein Tag im Hafen mit offener Heuer -> Fahnenflucht
		bPortOpen = true;
		OnEnterPortCrew(Port);
		Log(TEXT("eingelaufen"));
		FString News;
		CrewDay(Port, News);
		Car->CrewNews = News;
		Log(TEXT("1 Tag im Hafen ohne Heuer"));
		++CrewTestStep;
	}
	else if (CrewTestStep == 6 && T > 22.f)
	{
		Eco->Gold = 5000;
		FString News;
		for (int32 d = 0; d < 3; ++d) CrewDay(Port, News);
		Car->CrewNews = News;
		Log(TEXT("Geld da, 3 Tage im Hafen"));
		++CrewTestStep;
	}
}
