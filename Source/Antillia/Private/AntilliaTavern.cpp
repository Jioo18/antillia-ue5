// Taverne (Taste T im Hafen): Mannschaft wird nur hier angeheuert.
// - Landratten und Matrosen: viele, billig, wenig Erfahrung (im Piratennest kampferprobte Bukaniere).
// - Befahrene Seeleute: wenige, nur in groesseren Haefen oder Piratennestern, dreifaches Handgeld, gut ausgebildet.
// - Marinesoldaten: nur in Haefen der eigenen Flagge, nie fuer Piraten.
// - Offiziere (Steuerleute, Bootsmaenner): einer oder zwei je Hafen.
// Das Angebot haengt an Hafengroesse und Nation und waechst mit den Tagen nach (15 % am Tag).
// Am Tresen hoert man Geruechte: Schiffe, die wirklich in der Gegend unterwegs sind.

#include "AntilliaShip.h"
#include "AntilliaShipDamage.h"
#include "AntilliaPort.h"
#include "AntilliaEconomy.h"
#include "AntilliaCareer.h"
#include "AntilliaTypes.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"

namespace
{
	const FPortRow* TavernRow(const AAntilliaPort* Port)
	{
		return (Port && Port->PortTable) ? Port->PortTable->FindRow<FPortRow>(Port->PortId, TEXT("Taverne"), false) : nullptr;
	}
}

TArray<AAntilliaShip::FTavernOffer> AAntilliaShip::GetTavernOffers(const AAntilliaPort* Port) const
{
	TArray<FTavernOffer> Out;
	const UAntilliaCareer* Car = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaCareer>() : nullptr;
	if (!Port || !Car) return Out;
	const FPortRow* Row = TavernRow(Port);
	const int32 Yard = Row ? Row->Shipyard : 2;
	const bool bPirate = Row && Row->PirateHaven;
	const int32 Bounty = SailorBounty(Port);
	{
		FTavernOffer& O = Out.AddDefaulted_GetRef();
		O.Kind = 0; O.Name = bPirate ? TEXT("Bukaniere und Matrosen") : TEXT("Landratten und Matrosen");
		O.Available = GetHireSailors(Port); O.Bounty = Bounty; O.Drill = bPirate ? 40.f : 15.f;
	}
	{
		FTavernOffer& O = Out.AddDefaulted_GetRef();
		O.Kind = 1; O.Name = TEXT("Befahrene Seeleute");
		const float Max = (Yard >= 2 || bPirate) ? (3.f + Yard * 2.5f) * (bPirate ? 1.4f : 1.f) : 0.f;
		O.Available = FMath::Max(0, FMath::FloorToInt(Max - Car->HiredVeterans.FindRef(Port->PortId)));
		O.Bounty = Bounty * 3; O.Drill = 65.f;
	}
	{
		FTavernOffer& O = Out.AddDefaulted_GetRef();
		O.Kind = 2; O.Name = TEXT("Marinesoldaten");
		O.Available = GetHireMarines(Port); O.Bounty = MarineBounty; O.Drill = 55.f;
	}
	{
		FTavernOffer& O = Out.AddDefaulted_GetRef();
		O.Kind = 3; O.Name = TEXT("Offiziere (Steuermann, Bootsmann)");
		const float Max = FMath::Clamp(1.f + Yard / 4, 1.f, 3.f);
		O.Available = FMath::Max(0, FMath::FloorToInt(Max - Car->HiredOfficers.FindRef(Port->PortId)));
		O.Bounty = OfficerBounty; O.Drill = 70.f;
	}
	return Out;
}

int32 AAntilliaShip::HireFromTavern(AAntilliaShip* S, AAntilliaPort* Port, int32 Kind, int32 MaxN)
{
	UAntilliaEconomy* Eco = GetGameInstance()->GetSubsystem<UAntilliaEconomy>();
	UAntilliaCareer* Car = GetGameInstance()->GetSubsystem<UAntilliaCareer>();
	if (!S || !S->Damage || !Port || !Eco || !Car) return 0;
	const TArray<FTavernOffer> Offers = GetTavernOffers(Port);
	if (!Offers.IsValidIndex(Kind)) return 0;
	const FTavernOffer& O = Offers[Kind];
	UAntilliaShipDamage* D = S->Damage;
	const int32 Room = D->MaxCrew - D->Crew - D->Wounded;
	int32 Want = Room;
	if (Kind == 2) Want = FMath::Min(Room, S->GetMarineTarget() - D->Marines);
	if (Kind == 3) Want = FMath::Min(Room, S->GetOfficerTarget() + 1 - D->Officers);
	const int32 N = FMath::Max(0, FMath::Min(FMath::Min3(Want, O.Available, MaxN), Eco->Gold / FMath::Max(1, O.Bounty)));
	if (N <= 0)
	{
		Car->CrewNews = Room <= 0 ? FString::Printf(TEXT("Die %s hat ihre Sollstaerke (%d Mann)."), *S->ShipName.ToString(), D->MaxCrew)
			: (Want <= 0 ? FString(TEXT("Davon sind genug an Bord (Soll nach Schiffsklasse)."))
			: (O.Available <= 0 ? FString(TEXT("Niemand mehr zu haben - in ein paar Tagen wieder.")) : FString(TEXT("Zu wenig Geld fuer das Handgeld."))));
		return 0;
	}
	const int32 Price = N * O.Bounty;
	Eco->Gold -= Price;
	D->Drill = (D->Drill * D->Crew + O.Drill * N) / FMath::Max(1, D->Crew + N);
	D->Crew += N;
	if (Kind == 0) Car->HiredSailors.FindOrAdd(Port->PortId) += N;
	if (Kind == 1) Car->HiredVeterans.FindOrAdd(Port->PortId) += N;
	if (Kind == 2) { D->Marines += N; Car->HiredMarines.FindOrAdd(Port->PortId) += N; }
	if (Kind == 3) { D->Officers += N; Car->HiredOfficers.FindOrAdd(Port->PortId) += N; }
	// Neue Leute an Bord heben die Stimmung ein wenig (Handgeld in der Tasche)
	D->MoraleCap = FMath::Min(100.f, D->MoraleCap + 2.f);
	Car->CrewNews = FString::Printf(TEXT("%d %s angeheuert fuer %d Taler Handgeld (%s: %d/%d Mann, Drill %.0f)."), N, *O.Name, Price, *S->ShipName.ToString(), D->Crew + D->Wounded, D->MaxCrew, D->Drill);
	UE_LOG(LogTemp, Display, TEXT("[Taverne] %s"), *Car->CrewNews);
	return N;
}

TArray<FString> AAntilliaShip::GetRumors(const AAntilliaPort* Port) const
{
	// Echte Schiffe in der Gegend (bis 80 km), nach Tag gemischt; Nation und Klasse, wo sie zuletzt gesehen wurden
	TArray<FString> Out;
	if (!Port) return Out;
	struct FSeen { const AAntilliaShip* S; float D; };
	TArray<FSeen> Seen;
	for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
	{
		const AAntilliaShip* S = *It;
		if (S->IsPlayerSide() || !S->Damage || S->Damage->IsOutOfAction()) continue;
		const float D = (float)FVector::Dist2D(S->GetActorLocation(), Port->GetActorLocation());
		if (D < 8000000.f) Seen.Add({ S, D });
	}
	Seen.Sort([](const FSeen& A, const FSeen& B) { return A.D < B.D; });
	for (const FSeen& Sn : Seen)
	{
		if (Out.Num() >= 3) break;
		const AAntilliaPort* Near = nullptr;
		float Best = TNumericLimits<float>::Max();
		for (TActorIterator<AAntilliaPort> It(GetWorld()); It; ++It)
		{
			const float D = (float)FVector::Dist2D(It->GetActorLocation(), Sn.S->GetActorLocation());
			if (D < Best) { Best = D; Near = *It; }
		}
		const FString Where = Near ? FString::Printf(TEXT("%.0f km vor %s"), Best / 100000.f, *Near->PortName.ToString()) : FString(TEXT("auf See"));
		const FString Who = FString::Printf(TEXT("die %s (%s, %s)"), *Sn.S->ShipName.ToString(), *Sn.S->ShipClass.ToString(), *Sn.S->Nation.ToString());
		if (Sn.S->ShipRole == TEXT("Pirate")) Out.Add(FString::Printf(TEXT("Ein Fischer schwoert, %s lauere %s."), *Who, *Where));
		else if (Sn.S->ShipRole == TEXT("Trader")) Out.Add(FString::Printf(TEXT("Ein Schreiber erzaehlt, %s sei schwer beladen %s gesehen worden."), *Who, *Where));
		else Out.Add(FString::Printf(TEXT("Matrosen erzaehlen, %s kreuze %s."), *Who, *Where));
	}
	if (Out.Num() == 0) Out.Add(TEXT("Heute redet man nur ueber das Wetter."));
	return Out;
}

bool AAntilliaShip::HandleTavernInput(APlayerController* PC, AAntilliaPort* Port)
{
	TArray<AAntilliaShip*> Fleet = GetPlayerFleet();
	if (Fleet.Num() == 0) Fleet.Add(this);
	const int32 N = GetTavernOffers(Port).Num();
	if (PC->WasInputKeyJustPressed(EKeys::Escape) || PC->WasInputKeyJustPressed(EKeys::T)) { bTavernOpen = false; return true; }
	if (PC->WasInputKeyJustPressed(EKeys::Up) || PC->WasInputKeyJustPressed(EKeys::W)) TavernSel = (TavernSel + N - 1) % FMath::Max(N, 1);
	if (PC->WasInputKeyJustPressed(EKeys::Down) || PC->WasInputKeyJustPressed(EKeys::S)) TavernSel = (TavernSel + 1) % FMath::Max(N, 1);
	if (PC->WasInputKeyJustPressed(EKeys::Left) || PC->WasInputKeyJustPressed(EKeys::A)) TavernShip = (TavernShip + Fleet.Num() - 1) % Fleet.Num();
	if (PC->WasInputKeyJustPressed(EKeys::Right) || PC->WasInputKeyJustPressed(EKeys::D)) TavernShip = (TavernShip + 1) % Fleet.Num();
	TavernShip = FMath::Clamp(TavernShip, 0, Fleet.Num() - 1);
	if (PC->WasInputKeyJustPressed(EKeys::Enter)) HireFromTavern(Fleet[TavernShip], Port, TavernSel, 999);
	if (PC->WasInputKeyJustPressed(EKeys::SpaceBar)) HireFromTavern(Fleet[TavernShip], Port, TavernSel, 1);
	if (PC->WasInputKeyJustPressed(EKeys::B)) BuyStores(Port, 30);
	return true;
}

void AAntilliaShip::TavernTest(APlayerController* PC)
{
	// -AntilliaTavernTest: in Port Royal Verluste setzen, Taverne oeffnen (Bild), jede Sorte anheuern
	static const bool bTest = FParse::Param(FCommandLine::Get(), TEXT("AntilliaTavernTest"));
	if (!bTest || !Damage || TavernTestStep > 4) return;
	const float T = GetWorld()->GetTimeSeconds();
	AAntilliaPort* Port = nullptr;
	for (TActorIterator<AAntilliaPort> It(GetWorld()); It; ++It) if (It->PortId == FName(TEXT("portroyal"))) Port = *It;
	if (!Port) return;
	if (TavernTestStep == 0 && T > 6.f)
	{
		SetActorLocation(Port->Anchorage); NearPort = Port; bPortOpen = true; bAnchored = true; bTavernOpen = true;
		Damage->Casualty(Damage->Crew / 2); Damage->Wounded = 0;
		for (const FTavernOffer& O : GetTavernOffers(Port))
			UE_LOG(LogTemp, Display, TEXT("[Taverne] Angebot %s: %d zu haben, Handgeld %d, Drill %.0f"), *O.Name, O.Available, O.Bounty, O.Drill);
		for (const FString& R : GetRumors(Port)) UE_LOG(LogTemp, Display, TEXT("[Taverne] Geruecht: %s"), *R);
		UE_LOG(LogTemp, Display, TEXT("[Taverne] vorher %d/%d Mann, Drill %.1f"), Damage->Crew, Damage->MaxCrew, Damage->Drill);
		++TavernTestStep;
	}
	else if (TavernTestStep == 1 && T > 8.f) { FScreenshotRequest::RequestScreenshot(TEXT("tav_taverne"), true, false); ++TavernTestStep; }
	else if (TavernTestStep == 2 && T > 10.f)
	{
		HireFromTavern(this, Port, 1, 999);
		HireFromTavern(this, Port, 3, 999);
		HireFromTavern(this, Port, 2, 999);
		HireFromTavern(this, Port, 0, 999);
		HireFromTavern(this, Port, 0, 999);
		++TavernTestStep;
	}
	else if (TavernTestStep == 3 && T > 12.f) { FScreenshotRequest::RequestScreenshot(TEXT("tav_angeheuert"), true, false); ++TavernTestStep; }
	else if (TavernTestStep == 4 && T > 14.f) { ++TavernTestStep; PC->ConsoleCommand(TEXT("quit")); }
}
