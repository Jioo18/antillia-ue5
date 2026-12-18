// Werft und eigene Flotte: Schiffe kaufen und verkaufen, Begleiter in Kiellinie hinter dem Flaggschiff
#include "AntilliaShip.h"
#include "AntilliaPort.h"
#include "AntilliaEconomy.h"
#include "AntilliaCareer.h"
#include "AntilliaShipDamage.h"
#include "AntilliaGunnery.h"
#include "AntilliaWindSubsystem.h"
#include "AntilliaWorldTerrain.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	/** Groesse einer Klasse fuer die Werft: kleine Werften bauen nur kleine Schiffe (DT_Ports.Shipyard 1-12) */
	int32 ClassTier(FName Cls)
	{
		static const TPair<const TCHAR*, int32> Tiers[] = {
			{ TEXT("cutter"), 1 }, { TEXT("sloop"), 2 }, { TEXT("schooner"), 2 }, { TEXT("brigantine"), 3 }, { TEXT("brig"), 3 },
			{ TEXT("fluyt"), 3 }, { TEXT("corvette"), 4 }, { TEXT("indiaman"), 5 }, { TEXT("frigate"), 5 }, { TEXT("galleon"), 6 },
			{ TEXT("fourth"), 7 }, { TEXT("third"), 9 }, { TEXT("first"), 12 } };
		for (const auto& T : Tiers) if (Cls == FName(T.Key)) return T.Value;
		return 5;
	}

	/** Preis: Klassenpreis, angepasst an Groesse/Kanonen des Entwurfs und das Holz der Werft */
	int32 PriceFor(const FShipClassRow& C, const FShipDesignRow* D, const FWoodRow* Wood, const FWoodRow* Frame = nullptr)
	{
		float P = (float)C.Price;
		if (D)
		{
			const float Size = D->Length > 0.f ? D->Length / FMath::Max(C.Length, 1.f) : 1.f;
			const float GunF = D->Guns > 0 ? FMath::Sqrt((float)D->Guns / FMath::Max(C.Guns, 1)) : 1.f;
			P *= FMath::Clamp(Size * Size, 0.5f, 2.f) * FMath::Clamp(GunF, 0.6f, 1.5f);
		}
		// Spanten sind der groessere Teil des Bauholzes (Kiel, Spanten, Balken), die Beplankung der kleinere
		if (Wood && Frame) P *= Frame->CostMul * 0.6f + Wood->CostMul * 0.4f;
		else if (Wood) P *= Wood->CostMul;
		return FMath::RoundToInt(P / 50.f) * 50;
	}
}

TArray<AAntilliaShip*> AAntilliaShip::GetPlayerFleet() const
{
	TArray<AAntilliaShip*> Fleet;
	for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
	{
		if (It->IsPlayerSide() && It->Team == Team && It->Damage && !It->Damage->bSinking) Fleet.Add(*It);
	}
	// Flaggschiff (gefahrenes Schiff) zuerst, dann nach Platz in der Linie
	Fleet.Sort([](const AAntilliaShip& A, const AAntilliaShip& B)
	{
		if (A.IsPlayerControlled() != B.IsPlayerControlled()) return A.IsPlayerControlled();
		return A.FleetIndex < B.FleetIndex;
	});
	return Fleet;
}

int32 AAntilliaShip::GetShipValue() const
{
	const FShipClassRow* C = ShipTable ? ShipTable->FindRow<FShipClassRow>(ShipClass, TEXT("Wert")) : nullptr;
	if (!C) return 0;
	const FShipDesignRow* D = (DesignTable && !ShipDesign.IsNone()) ? DesignTable->FindRow<FShipDesignRow>(ShipDesign, TEXT("Wert")) : nullptr;
	const FWoodRow* W = WoodTable ? WoodTable->FindRow<FWoodRow>(PlankWood, TEXT("Wert")) : nullptr;
	const float Condition = Damage ? FMath::Clamp(Damage->GetHullFraction(), 0.2f, 1.f) : 1.f;
	return FMath::RoundToInt(PriceFor(*C, D, W, WoodTable ? WoodTable->FindRow<FWoodRow>(FrameWood, TEXT("Wert")) : nullptr) * Condition);
}

TArray<FYardOffer> AAntilliaShip::GetYardOffers(const AAntilliaPort* Port) const
{
	TArray<FYardOffer> Offers;
	if (!Port || !Port->PortTable || !ShipTable || !DesignTable) return Offers;
	const FPortRow* Row = Port->PortTable->FindRow<FPortRow>(Port->PortId, TEXT("Werft"));
	if (!Row || Row->Shipyard <= 0) return Offers;
	const FName Wood = Row->Woods.Num() > 0 ? Row->Woods[0] : FName(TEXT("oak"));
	const FWoodRow* W = WoodTable ? WoodTable->FindRow<FWoodRow>(Wood, TEXT("Werft")) : nullptr;

	// Historische Schiffe gibt es nur einmal: was schon auf See ist, steht nicht zum Verkauf
	TSet<FName> AtSea;
	for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It) AtSea.Add(It->ShipDesign);
	if (const UAntilliaEconomy* Ec = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr)
		for (const FAntilliaYardOrder& Ord : Ec->YardOrders) AtSea.Add(Ord.Design); // schon auf der Helling

	auto Collect = [&](bool bNeutral)
	{
		for (const FName& Key : DesignTable->GetRowNames())
		{
			const FShipDesignRow* D = DesignTable->FindRow<FShipDesignRow>(Key, TEXT("Werft"));
			if (!D || AtSea.Contains(Key)) continue;
			if (ClassTier(D->ShipClass) > Row->Shipyard) continue;
			bool bOk;
			if (!bNeutral) bOk = Row->PirateHaven ? D->Nation == TEXT("PIR") : D->Nation == Port->Nation;
			else bOk = D->Nation != Port->Nation && D->Nation != TEXT("PIR") && !UAntilliaCareer::AtWar(Port->Nation, D->Nation);
			if (!bOk) continue;
			const FShipClassRow* C = ShipTable->FindRow<FShipClassRow>(D->ShipClass, TEXT("Werft"));
			if (!C) continue;
			FYardOffer O;
			O.Design = Key;
			O.ShipClass = D->ShipClass;
			O.Name = D->DisplayName.ToString();
			O.ClassName = C->DisplayName.ToString();
			O.Guns = D->Guns > 0 ? D->Guns : C->Guns;
			const float Size = D->Length > 0.f ? D->Length / FMath::Max(C->Length, 1.f) : 1.f;
			O.Cargo = FMath::Max(1, FMath::RoundToInt(C->Cargo * Size * Size));
			O.Price = PriceFor(*C, D, W);
			O.Wood = Wood;
			Offers.Add(O);
		}
	};
	Collect(false);
	// Wenige eigene Entwuerfe: auch Schiffe befreundeter Nationen (gekauft, gekapert, umgebaut)
	if (Offers.Num() < 4) Collect(true);
	Offers.Sort([](const FYardOffer& A, const FYardOffer& B) { return A.Price < B.Price; });
	if (Offers.Num() > 9) Offers.SetNum(9);
	return Offers;
}

void AAntilliaShip::UpdateFleetCargo()
{
	UAntilliaEconomy* Eco = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr;
	if (!Eco) return;
	int32 Sum = 0;
	for (const AAntilliaShip* S : GetPlayerFleet()) Sum += S->GetHoldCapacity();
	Eco->CargoCapacity = FMath::Max(Sum, GetHoldCapacity());
}

bool AAntilliaShip::BuyShip(const FYardOffer& Offer, bool bAsFlagship, AAntilliaPort* Port)
{
	UAntilliaEconomy* Eco = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr;
	UAntilliaCareer* Career = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaCareer>() : nullptr;
	if (!Eco || !Port) return false;
	TArray<AAntilliaShip*> Fleet = GetPlayerFleet();
	const int32 Escorts = Fleet.Num() - 1;
	// Als Flaggschiff wird das alte Schiff Begleiter: die Zahl der Begleiter waechst in beiden Faellen um eins
	if (Escorts >= MaxEscorts)
	{
		Eco->LastTradeText = FString::Printf(TEXT("Mehr als %d Begleitschiffe kann keine Mannschaft fuehren. Erst eines verkaufen."), MaxEscorts);
		return false;
	}
	if (Eco->Gold < Offer.Price)
	{
		Eco->LastTradeText = FString::Printf(TEXT("Die %s kostet %d Taler, in der Kasse sind %d."), *Offer.Name, Offer.Price, Eco->Gold);
		return false;
	}

	// Am Ankerplatz hinter dem eigenen Schiff zu Wasser lassen
	const FVector Back = -GetActorForwardVector().GetSafeNormal2D();
	const FVector Side = FVector(-Back.Y, Back.X, 0.f);
	FVector Spot = GetActorLocation() + Back * (LineSpacing * (Fleet.Num())) + Side * 4000.f;
	// Nur in Wasser, das fuer den Tiefgang reicht: sonst lag die gekaufte Fregatte vor Port Royal auf Grund
	{
		const FShipClassRow* C = ShipTable ? ShipTable->FindRow<FShipClassRow>(Offer.ShipClass, TEXT("Werft")) : nullptr;
		const float Need = ((C ? C->Draft : 5.f) * 1.25f + 3.f) * 100.f;
		for (TActorIterator<AAntilliaWorldTerrain> It(GetWorld()); It; ++It)
		{
			const FVector2D W = It->FindWaterNear(FVector2D(Spot.X, Spot.Y), Need, 300000.f);
			Spot.X = W.X;
			Spot.Y = W.Y;
			break;
		}
	}
	const FTransform Xf(GetActorRotation(), FVector(Spot.X, Spot.Y, GetActorLocation().Z));
	AAntilliaShip* S = GetWorld()->SpawnActorDeferred<AAntilliaShip>(AAntilliaShip::StaticClass(), Xf, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!S) return false;
	S->AutoPossessPlayer = EAutoReceiveInput::Disabled;
	S->AutoPossessAI = EAutoPossessAI::Disabled;
	S->ShipTable = ShipTable;
	S->WoodTable = WoodTable;
	S->DesignTable = DesignTable;
	S->ShipDesign = Offer.Design;
	S->FrameWood = Offer.Frame.IsNone() ? Offer.Wood : Offer.Frame;
	S->PlankWood = Offer.Wood;
	S->ForceNation = Nation; // unter der Flagge des Spielers
	S->bAlwaysGenerate = true;
	S->bAutoFire = true;
	S->bShowDebugHud = false;
	S->Team = Team;
	S->bPlayerFleet = true;
	S->LineSpacing = 22500.f; // Begleiter: Ziel 200-250 m hinter dem Vordermann
	S->TimeScaleCache = TimeScaleCache;
	S->FinishSpawning(Xf);

	Eco->Gold -= Offer.Price;
	// Stapellauf: die Seltenheit zeigt sich erst jetzt (grosse Werften etwas besser)
	{
		const FPortRow* PR = Port->PortTable ? Port->PortTable->FindRow<FPortRow>(Port->PortId, TEXT("Werft")) : nullptr;
		S->Rarity = UAntilliaUpgrades::RollRarity(PR ? FMath::Clamp((PR->Shipyard - 2) * 0.1f, 0.f, 0.5f) : 0.f);
		S->ApplyUpgrades(true);
	}
	bPlayerFleet = true;
	int32 MaxIdx = 0;
	for (const AAntilliaShip* F : Fleet) MaxIdx = FMath::Max(MaxIdx, F->FleetIndex);
	S->FleetIndex = MaxIdx + 1;
	S->Sails = ESailSetting::Furled;

	if (bAsFlagship)
	{
		// Das neue Schiff wird gefahren, das alte reiht sich als Begleiter ein
		APlayerController* PC = Cast<APlayerController>(GetController());
		S->FleetIndex = 0;
		FleetIndex = MaxIdx + 1;
		LineSpacing = 22500.f;
		S->NearPort = Port;
		S->bPortOpen = true;
		S->bYardOpen = true;
		S->bAnchored = true;
		S->YardSel = 0;
		bPortOpen = false;
		bYardOpen = false;
		bAnchored = false;
		RudderInput = 0.f;
		if (PC)
		{
			PC->Possess(S);
			S->bShowDebugHud = true;
			bShowDebugHud = false;
		}
		if (Offer.bLaunch) Eco->LastTradeText = FString::Printf(TEXT("Stapellauf der %s: neues Flaggschiff. %s folgt als Begleiter."), *Offer.Name, *ShipName.ToString());
		else
		Eco->LastTradeText = FString::Printf(TEXT("%s gekauft (%d Taler): neues Flaggschiff. %s folgt als Begleiter."), *Offer.Name, Offer.Price, *ShipName.ToString());
		S->UpdateFleetCargo();
	}
	else
	{
		if (Offer.bLaunch) Eco->LastTradeText = FString::Printf(TEXT("Stapellauf der %s: folgt als Begleiter in Kiellinie."), *Offer.Name);
		else
		Eco->LastTradeText = FString::Printf(TEXT("%s gekauft (%d Taler): folgt als Begleiter in Kiellinie."), *Offer.Name, Offer.Price);
		UpdateFleetCargo();
	}
	if (S->Rarity > 0) Eco->LastTradeText += FString::Printf(TEXT(" Beim Stapellauf zeigt sich: %s!"), *UAntilliaUpgrades::RarityName(S->Rarity));
	UE_LOG(LogTemp, Display, TEXT("[Werft] %s"), *Eco->LastTradeText);
	return true;
}

bool AAntilliaShip::SellEscort(AAntilliaShip* Escort)
{
	UAntilliaEconomy* Eco = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr;
	if (!Eco || !Escort || Escort == this || !Escort->bPlayerFleet) return false;
	// Ladung vorher auf die uebrigen Schiffe umladen
	int32 FreeOthers = 0;
	for (const AAntilliaShip* S : GetPlayerFleet()) if (S != Escort) FreeOthers += S->GetHoldFree();
	if (Escort->GetHoldUsed() > FreeOthers)
	{
		Eco->LastTradeText = FString::Printf(TEXT("Die %s hat noch Ladung an Bord: erst %d t verkaufen."), *Escort->ShipName.ToString(), Escort->GetHoldUsed() - FreeOthers);
		return false;
	}
	for (AAntilliaShip* S : GetPlayerFleet()) if (S != Escort) { TArray<FName> Ks; Escort->Hold.GetKeys(Ks); for (const FName& K : Ks) Escort->MoveHold(S, K, Escort->Hold.FindRef(K)); }
	const int32 Price = FMath::RoundToInt(Escort->GetShipValue() * 0.6f);
	Eco->Gold += Price;
	Eco->LastTradeText = FString::Printf(TEXT("%s an die Werft verkauft: %d Taler (60 %% des Wertes)."), *Escort->ShipName.ToString(), Price);
	UE_LOG(LogTemp, Display, TEXT("[Werft] %s"), *Eco->LastTradeText);
	Escort->bPlayerFleet = false;
	Escort->Destroy();
	// Uebrige Begleiter rÃ¼cken auf
	int32 Idx = 1;
	for (AAntilliaShip* S : GetPlayerFleet()) if (S != this && S != Escort) S->FleetIndex = Idx++;
	UpdateFleetCargo();
	return true;
}

bool AAntilliaShip::HandleYardInput(APlayerController* PC, AAntilliaPort* Port)
{
	// Werft: oben die Angebote, darunter die eigenen Begleiter. Enter kauft als Begleiter / verkauft,
	// Umschalt+Enter kauft als neues Flaggschiff, Y oder Esc zurueck zum Markt
	const TArray<FYardOffer> Offers = GetYardOffers(Port);
	TArray<AAntilliaShip*> Escorts = GetPlayerFleet();
	Escorts.Remove(this);
	const int32 N = Offers.Num() + Escorts.Num();
	if (PC->WasInputKeyJustPressed(EKeys::Up) || PC->WasInputKeyJustPressed(EKeys::W)) YardSel = (YardSel + N - 1) % FMath::Max(N, 1);
	if (PC->WasInputKeyJustPressed(EKeys::Down) || PC->WasInputKeyJustPressed(EKeys::S)) YardSel = (YardSel + 1) % FMath::Max(N, 1);
	YardSel = FMath::Clamp(YardSel, 0, FMath::Max(N - 1, 0));
	if (PC->WasInputKeyJustPressed(EKeys::Enter) || PC->WasInputKeyJustPressed(EKeys::B))
	{
		const bool bShift = PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift);
		if (Offers.IsValidIndex(YardSel)) BuyShip(Offers[YardSel], bShift, Port);
		else if (Escorts.IsValidIndex(YardSel - Offers.Num())) SellEscort(Escorts[YardSel - Offers.Num()]);
	}
	if (PC->WasInputKeyJustPressed(EKeys::Y) || PC->WasInputKeyJustPressed(EKeys::Escape)) bYardOpen = false;
	return true;
}

void AAntilliaShip::FleetTestTick(APlayerController* PC)
{
	// Werft- und Flottentest ohne Tastatur: -AntilliaFleetTest
	// 8 s Port Royal, Werft offen, Testgeld; 10/12 s zwei Begleiter; 14 s neues Flaggschiff; 17 s einen Begleiter verkaufen;
	// 20 s ablegen, Kurs auf Santiago; danach alle 15 s Lage der Flotte; 110 s Tab (Schiffswechsel)
	static const bool bTest = FParse::Param(FCommandLine::Get(), TEXT("AntilliaFleetTest"));
	static int32 Step = 0;
	static float NextLog = 30.f;
	if (!bTest || Step > 8) return;
	UAntilliaEconomy* Eco = GetGameInstance()->GetSubsystem<UAntilliaEconomy>();
	const float T = GetWorld()->GetTimeSeconds();
	auto FindPort = [&](const TCHAR* Id) -> AAntilliaPort*
	{
		for (TActorIterator<AAntilliaPort> It(GetWorld()); It; ++It) if (It->PortId == FName(Id)) return *It;
		return nullptr;
	};
	auto LogFleet = [&](const TCHAR* What)
	{
		const TArray<AAntilliaShip*> Fleet = GetPlayerFleet();
		UE_LOG(LogTemp, Display, TEXT("[Flotte] %s: %d Schiffe, Kasse %d, Laderaum %d"), What, Fleet.Num(), Eco->Gold, Eco->CargoCapacity);
		if (const AAntilliaShip* F0 = Fleet.Num() > 0 ? Fleet[0] : nullptr)
		{
			const FVector2D P0(F0->GetActorLocation().X, F0->GetActorLocation().Y);
			FString Wp;
			for (const FVector2D& W : F0->GetCourseWaypoints()) Wp += FString::Printf(TEXT(" (%.0f/%.0f %.1f km, %.0f Grad)"), W.X, W.Y, FVector2D::Distance(W, P0) / 100000.f, FMath::RadiansToDegrees(FMath::Atan2(W.Y - P0.Y, W.X - P0.X)));
			const UAntilliaWindSubsystem* Wind = F0->GetWorld()->GetSubsystem<UAntilliaWindSubsystem>();
			UE_LOG(LogTemp, Display, TEXT("[Flotte]   Kurs %s, Wind aus %.0f, Steuerkurs %.0f, Wegpunkte%s"), F0->HasCourse() ? TEXT("ja") : TEXT("nein"), Wind ? Wind->GetWindFromDeg() : -1.f, (float)F0->GetActorRotation().Yaw, *Wp);
		}
		for (const AAntilliaShip* S : Fleet)
		{
			UE_LOG(LogTemp, Display, TEXT("[Flotte]   %d %s (%s, %d Kanonen) %s %.0f m vom Flaggschiff, %.1f kn, Flagge %s, KI=%s"), S->FleetIndex, *S->ShipName.ToString(), *S->ShipClass.ToString(), S->GunCount,
				S->IsPlayerControlled() ? TEXT("[gefahren]") : TEXT(""), (float)FVector::Dist2D(S->GetActorLocation(), Fleet[0]->GetActorLocation()) / 100.f, S->SpeedKnots, *S->Nation.ToString(), *S->AIState);
		}
	};
	AAntilliaPort* Pr = FindPort(TEXT("portroyal"));
	if (Step == 0 && T > 8.f && Pr)
	{
		SetActorLocation(Pr->Anchorage); NearPort = Pr; SpeedKnots = 0.f;
		bPortOpen = true; bAnchored = true; bYardOpen = true; YardSel = 0;
		Eco->Gold += 60000;
		UE_LOG(LogTemp, Display, TEXT("[Flotte] Testgeld 60000 Taler, Werft Port Royal: %d Angebote"), GetYardOffers(Pr).Num());
		for (const FYardOffer& O : GetYardOffers(Pr)) UE_LOG(LogTemp, Display, TEXT("[Flotte]   %s (%s) %d Kanonen, %d t, %d Taler"), *O.Name, *O.ClassName, O.Guns, O.Cargo, O.Price);
		++Step;
	}
	else if ((Step == 1 && T > 10.f) || (Step == 2 && T > 12.f))
	{
		const TArray<FYardOffer> Offers = GetYardOffers(Pr);
		if (Offers.Num() > 0) BuyShip(Offers[0], false, Pr);
		YardSel = Step; // Auswahl sichtbar fuer das Bild
		++Step;
	}
	else if (Step == 3 && T > 14.f)
	{
		// Bestes bezahlbares Schiff als Flaggschiff
		const TArray<FYardOffer> Offers = GetYardOffers(Pr);
		const FYardOffer* Best = nullptr;
		for (const FYardOffer& O : Offers) if (O.Price <= Eco->Gold && (!Best || O.Price > Best->Price)) Best = &O;
		++Step;
		if (Best) BuyShip(*Best, true, Pr); // danach laeuft der Test auf dem neuen Schiff weiter (Step ist static)
		return;
	}
	else if (Step == 4 && T > 17.f)
	{
		LogFleet(TEXT("Nach dem Kauf"));
		TArray<AAntilliaShip*> Fleet = GetPlayerFleet();
		if (Fleet.Num() > 1) SellEscort(Fleet.Last());
		LogFleet(TEXT("Nach dem Verkauf"));
		YardSel = GetYardOffers(Pr).Num();
		++Step;
	}
	else if (Step == 5 && T > 20.f)
	{
		bYardOpen = false; bPortOpen = false; bAnchored = false;
		Sails = ESailSetting::Full;
		FString DestId = TEXT("montego");
		FParse::Value(FCommandLine::Get(), TEXT("AntilliaFleetDest="), DestId);
		if (AAntilliaPort* Dest = FindPort(*DestId)) SetCourse(FVector2D(Dest->Anchorage.X, Dest->Anchorage.Y));
		UE_LOG(LogTemp, Display, TEXT("[Flotte] abgelegt, Kurs %s: %s, %d Wegpunkte, gefahren: %s"), *DestId, bHasCourse ? TEXT("ja") : TEXT("nein"), CourseWaypoints.Num(), IsPlayerControlled() ? TEXT("ja") : TEXT("nein"));
		++Step;
	}
	else if (Step == 6)
	{
		if (T > NextLog) { NextLog += 15.f; LogFleet(TEXT("Unterwegs")); }
		static float TabTime = 110.f;
		static bool bTabRead = FParse::Value(FCommandLine::Get(), TEXT("AntilliaFleetTab="), TabTime);
		if (T > TabTime) ++Step;
	}
	else if (Step == 7)
	{
		SwitchToNextShip(PC);
		++Step;
	}
	else if (Step == 8)
	{
		LogFleet(TEXT("Nach Tab"));
		++Step;
	}
}
