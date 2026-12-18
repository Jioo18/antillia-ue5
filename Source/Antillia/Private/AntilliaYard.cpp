// Werft: Bauauftraege mit eigener Holzwahl (Spanten und Planken getrennt), Bauzeit in Spieltagen, Stapellauf
// mit Seltenheit erst beim Zuwasserlassen. Bezahlt wird beim Auftrag; das Schiff wartet in seiner Werft.
#include "AntilliaShip.h"
#include "AntilliaPort.h"
#include "AntilliaEconomy.h"
#include "AntilliaTimeOfDay.h"
#include "AntilliaTypes.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HighResScreenshot.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	int32 YdTier(FName Cls)
	{
		static const TPair<const TCHAR*, int32> Tiers[] = {
			{ TEXT("cutter"), 1 }, { TEXT("sloop"), 2 }, { TEXT("schooner"), 2 }, { TEXT("brigantine"), 3 }, { TEXT("brig"), 3 },
			{ TEXT("fluyt"), 3 }, { TEXT("corvette"), 4 }, { TEXT("indiaman"), 5 }, { TEXT("frigate"), 5 }, { TEXT("galleon"), 6 },
			{ TEXT("fourth"), 7 }, { TEXT("third"), 9 }, { TEXT("first"), 12 } };
		for (const auto& T : Tiers) if (Cls == FName(T.Key)) return T.Value;
		return 5;
	}

	const FPortRow* YdPortRow(const AAntilliaPort* Port)
	{
		return (Port && Port->PortTable) ? Port->PortTable->FindRow<FPortRow>(Port->PortId, TEXT("Werft")) : nullptr;
	}
}

int32 AAntilliaShip::GetCampaignDay() const
{
	for (TActorIterator<AAntilliaTimeOfDay> It(GetWorld()); It; ++It) return It->CampaignDay;
	return 0;
}

int32 AAntilliaShip::YardPrice(const FYardOffer& O, FName Frame, FName Plank) const
{
	const FWoodRow* W0 = WoodTable ? WoodTable->FindRow<FWoodRow>(O.Wood, TEXT("Werft")) : nullptr;
	const FWoodRow* F = WoodTable ? WoodTable->FindRow<FWoodRow>(Frame, TEXT("Werft")) : nullptr;
	const FWoodRow* P = WoodTable ? WoodTable->FindRow<FWoodRow>(Plank, TEXT("Werft")) : nullptr;
	// Angebotspreis gilt fuer das Standardholz der Werft; andere Hoelzer im Verhaeltnis ihres Preises
	const float Base = (float)O.Price / FMath::Max(W0 ? W0->CostMul : 1.f, 0.1f);
	const float Mul = (F ? F->CostMul : 1.f) * 0.6f + (P ? P->CostMul : 1.f) * 0.4f;
	return FMath::RoundToInt(Base * Mul / 50.f) * 50;
}

int32 AAntilliaShip::YardDays(const FYardOffer& O, FName Frame, FName Plank, const AAntilliaPort* Port) const
{
	// Bauzeit nach Groesse; harte Hoelzer sind schwerer zu bearbeiten, grosse Werften haben mehr Zimmerleute.
	// (Gestaucht: ein Kutter in wenigen Tagen, ein Linienschiff in gut einem Monat, statt Monaten und Jahren)
	const FWoodRow* F = WoodTable ? WoodTable->FindRow<FWoodRow>(Frame, TEXT("Werft")) : nullptr;
	const FWoodRow* P = WoodTable ? WoodTable->FindRow<FWoodRow>(Plank, TEXT("Werft")) : nullptr;
	const float Hard = (F ? F->HullMul : 1.f) * 0.6f + (P ? P->HullMul : 1.f) * 0.4f;
	const FPortRow* Row = YdPortRow(Port);
	const int32 Yard = Row ? Row->Shipyard : 3;
	const float YardF = Yard >= 8 ? 0.8f : (Yard >= 4 ? 0.9f : 1.f);
	return FMath::Max(2, FMath::RoundToInt((2.f + YdTier(O.ShipClass) * 3.f) * Hard * YardF));
}

void AAntilliaShip::YardStats(const FYardOffer& O, FName Frame, FName Plank, float& OutHull, float& OutArmor, float& OutSpeed, float& OutTurn) const
{
	// Dieselben Formeln wie ApplyClassStats
	const FShipClassRow* C = ShipTable ? ShipTable->FindRow<FShipClassRow>(O.ShipClass, TEXT("Werft")) : nullptr;
	const FShipDesignRow* D = DesignTable ? DesignTable->FindRow<FShipDesignRow>(O.Design, TEXT("Werft")) : nullptr;
	const FWoodRow Def;
	const FWoodRow* F = WoodTable ? WoodTable->FindRow<FWoodRow>(Frame, TEXT("Werft")) : nullptr;
	const FWoodRow* P = WoodTable ? WoodTable->FindRow<FWoodRow>(Plank, TEXT("Werft")) : nullptr;
	if (!F) F = &Def;
	if (!P) P = &Def;
	OutHull = OutArmor = OutSpeed = OutTurn = 0.f;
	if (!C) return;
	const float LengthM = (D && D->Length > 0.f) ? D->Length : C->Length;
	const float Size = LengthM / FMath::Max(C->Length, 1.f);
	OutHull = C->Hull * Size * Size * (F->HullMul * 0.6f + P->HullMul * 0.4f);
	OutArmor = C->Armor * (F->ArmorMul * 0.4f + P->ArmorMul * 0.6f);
	OutSpeed = C->SpeedKn * (F->SpeedMul + P->SpeedMul) * 0.5f;
	OutTurn = C->TurnRate * (F->TurnMul + P->TurnMul) * 0.5f;
}

bool AAntilliaShip::OrderShip(const FYardOffer& O, FName Frame, FName Plank, bool bAsFlagship, AAntilliaPort* Port)
{
	UAntilliaEconomy* Eco = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr;
	if (!Eco || !Port) return false;
	for (const FAntilliaYardOrder& E : Eco->YardOrders)
	{
		if (E.Port == Port->PortId)
		{
			Eco->LastTradeText = FString::Printf(TEXT("Auf der Helling liegt schon die %s. Erst vom Stapel lassen."), *E.Name);
			return false;
		}
	}
	const int32 Price = YardPrice(O, Frame, Plank);
	if (Eco->Gold < Price)
	{
		Eco->LastTradeText = FString::Printf(TEXT("Der Bau kostet %d Taler, in der Kasse sind %d."), Price, Eco->Gold);
		return false;
	}
	const int32 Today = GetCampaignDay();
	FAntilliaYardOrder& N = Eco->YardOrders.AddDefaulted_GetRef();
	N.Port = Port->PortId;
	N.Design = O.Design;
	N.Frame = Frame;
	N.Plank = Plank;
	N.Name = O.Name;
	N.Price = Price;
	N.OrderDay = Today;
	N.ReadyDay = Today + YardDays(O, Frame, Plank, Port);
	N.bFlagship = bAsFlagship;
	Eco->Gold -= Price;
	Eco->LastTradeText = FString::Printf(TEXT("Kiel der %s gestreckt (%d Taler). Stapellauf in %d Tagen hier in %s."), *O.Name, Price, N.ReadyDay - Today, *Port->PortName.ToString());
	UE_LOG(LogTemp, Display, TEXT("[Werft] %s Spanten %s, Planken %s"), *Eco->LastTradeText, *Frame.ToString(), *Plank.ToString());
	return true;
}

void AAntilliaShip::WaitForOrder(int32 Index)
{
	UAntilliaEconomy* Eco = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr;
	if (!Eco || !Eco->YardOrders.IsValidIndex(Index)) return;
	const int32 Left = Eco->YardOrders[Index].ReadyDay - GetCampaignDay();
	if (Left <= 0) return;
	for (TActorIterator<AAntilliaTimeOfDay> It(GetWorld()); It; ++It) { for (int32 i = 0; i < Left; ++i) It->AdvanceDay(); break; }
	Eco->LastTradeText = FString::Printf(TEXT("%d Tage im Hafen gewartet. Die %s ist fertig zum Stapellauf."), Left, *Eco->YardOrders[Index].Name);
}

bool AAntilliaShip::LaunchOrder(int32 Index, AAntilliaPort* Port)
{
	UAntilliaEconomy* Eco = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr;
	if (!Eco || !Port || !Eco->YardOrders.IsValidIndex(Index)) return false;
	const FAntilliaYardOrder Ord = Eco->YardOrders[Index];
	if (Ord.Port != Port->PortId) { Eco->LastTradeText = TEXT("Das Schiff liegt in einer anderen Werft."); return false; }
	const int32 Left = Ord.ReadyDay - GetCampaignDay();
	if (Left > 0) { Eco->LastTradeText = FString::Printf(TEXT("Die %s ist erst in %d Tagen fertig."), *Ord.Name, Left); return false; }
	const FShipDesignRow* D = DesignTable ? DesignTable->FindRow<FShipDesignRow>(Ord.Design, TEXT("Werft")) : nullptr;
	if (!D) return false;
	FYardOffer O;
	O.Design = Ord.Design;
	O.ShipClass = D->ShipClass;
	O.Name = Ord.Name;
	O.Wood = Ord.Plank;
	O.Frame = Ord.Frame;
	O.Price = 0;
	O.bLaunch = true;
	if (!BuyShip(O, Ord.bFlagship, Port)) return false; // z. B. zu viele Begleiter: das Schiff wartet weiter
	Eco->YardOrders.RemoveAt(Index);
	return true;
}

void AAntilliaShip::YardTest(APlayerController* PC)
{
	// -AntilliaYardTest: Port Royal, Werft: Entwurf waehlen, Hoelzer wechseln (Bilder), Auftrag, warten, Stapellauf
	static const bool bTest = FParse::Param(FCommandLine::Get(), TEXT("AntilliaYardTest"));
	if (!bTest || YardTestStep > 9) return;
	const float T = GetWorld()->GetTimeSeconds();
	AAntilliaPort* Port = nullptr;
	for (TActorIterator<AAntilliaPort> It(GetWorld()); It; ++It) if (It->PortId == FName(TEXT("portroyal"))) Port = *It;
	UAntilliaEconomy* Eco = GetGameInstance()->GetSubsystem<UAntilliaEconomy>();
	if (!Port || !Eco) return;
	const FPortRow* Row = YdPortRow(Port);
	auto WoodIdx = [&](const TCHAR* W) { return Row ? FMath::Max(0, Row->Woods.IndexOfByKey(FName(W))) : 0; };
	if (YardTestStep == 0 && T > 6.f)
	{
		SetActorLocation(Port->Anchorage); NearPort = Port; SpeedKnots = 0.f; bPortOpen = true; bAnchored = true; PortTab = 1;
		Eco->Gold += 40000;
		const TArray<FYardOffer> Offers = GetYardOffers(Port);
		PortYardSel = FMath::Min(3, Offers.Num() - 1);
		PortFrameSel = WoodIdx(TEXT("oak")); PortPlankSel = WoodIdx(TEXT("oak"));
		for (const FYardOffer& O : Offers)
		{
			float H, A, S, Tr; YardStats(O, TEXT("pine"), TEXT("pine"), H, A, S, Tr);
			float H2, A2, S2, Tr2; YardStats(O, TEXT("mahog"), TEXT("mahog"), H2, A2, S2, Tr2);
			UE_LOG(LogTemp, Display, TEXT("[Werft-Test] %s (%s): Kiefer %d Taler %d Tage Rumpf %.0f %.1f kn | Mahagoni %d Taler %d Tage Rumpf %.0f %.1f kn"), *O.Name, *O.ClassName,
				YardPrice(O, TEXT("pine"), TEXT("pine")), YardDays(O, TEXT("pine"), TEXT("pine"), Port), H, S, YardPrice(O, TEXT("mahog"), TEXT("mahog")), YardDays(O, TEXT("mahog"), TEXT("mahog"), Port), H2, S2);
		}
		++YardTestStep;
	}
	else if (YardTestStep == 1 && T > 9.f) { FScreenshotRequest::RequestScreenshot(TEXT("werft_vorschau"), true, false); ++YardTestStep; }
	else if (YardTestStep == 2 && T > 10.f) { PortFrameSel = WoodIdx(TEXT("mahog")); PortPlankSel = WoodIdx(TEXT("pine")); ++YardTestStep; }
	else if (YardTestStep == 3 && T > 13.f) { FScreenshotRequest::RequestScreenshot(TEXT("werft_holz"), true, false); ++YardTestStep; }
	else if (YardTestStep == 4 && T > 14.f)
	{
		const TArray<FYardOffer> Offers = GetYardOffers(Port);
		if (Offers.IsValidIndex(PortYardSel) && Row)
			OrderShip(Offers[PortYardSel], Row->Woods[PortFrameSel], Row->Woods[PortPlankSel], false, Port);
		OrderShip(Offers[0], TEXT("pine"), TEXT("pine"), false, Port); // zweiter Auftrag im selben Hafen: abgelehnt
		UE_LOG(LogTemp, Display, TEXT("[Werft-Test] Zweiter Auftrag: %s"), *Eco->LastTradeText);
		++YardTestStep;
	}
	else if (YardTestStep == 5 && T > 16.f)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("werft_auftrag"), true, false);
		const bool bEarly = LaunchOrder(0, Port);
		UE_LOG(LogTemp, Display, TEXT("[Werft-Test] Stapellauf zu frueh: %s (%s)"), bEarly ? TEXT("ja (FEHLER)") : TEXT("nein"), *Eco->LastTradeText);
		++YardTestStep;
	}
	else if (YardTestStep == 6 && T > 18.f)
	{
		const int32 D0 = GetCampaignDay();
		WaitForOrder(0);
		UE_LOG(LogTemp, Display, TEXT("[Werft-Test] Gewartet: Tag %d -> %d. %s"), D0, GetCampaignDay(), *Eco->LastTradeText);
		const bool bOk = LaunchOrder(0, Port);
		UE_LOG(LogTemp, Display, TEXT("[Werft-Test] Stapellauf: %s (%s), offene Auftraege %d"), bOk ? TEXT("ja") : TEXT("nein"), *Eco->LastTradeText, Eco->YardOrders.Num());
		for (const AAntilliaShip* S : GetPlayerFleet())
			UE_LOG(LogTemp, Display, TEXT("[Werft-Test]   %s (%s) Spanten %s, Planken %s, Seltenheit %d, Rumpf %.0f, %.1f kn"), *S->ShipName.ToString(), *S->ShipClass.ToString(),
				*S->FrameWood.ToString(), *S->PlankWood.ToString(), (int32)S->Rarity, S->MaxHull, S->MaxSpeedKnots);
		++YardTestStep;
	}
	else if (YardTestStep == 7 && T > 20.f) { FScreenshotRequest::RequestScreenshot(TEXT("werft_stapellauf"), true, false); ++YardTestStep; }
	else if (YardTestStep == 8 && T > 21.f) { ++YardTestStep; }
	else if (YardTestStep == 9 && T > 22.f) { ++YardTestStep; PC->ConsoleCommand(TEXT("quit")); }
}
