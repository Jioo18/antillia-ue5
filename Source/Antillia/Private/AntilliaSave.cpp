// Spielstand: F5 speichert, F9 laedt, beim Einlaufen in einen Hafen wird automatisch gespeichert.
// Beim Start einer Seekarte wird ein vorhandener Spielstand geladen (-AntilliaNewGame: frischer Start).
// Testlaeufe (Schalter mit "Test") benutzen den Slot "AntilliaTest", damit sie keinen echten Spielstand ueberschreiben.
#include "AntilliaSave.h"
#include "AntilliaBattle.h"
#include "AntilliaShip.h"
#include "AntilliaPort.h"
#include "AntilliaEconomy.h"
#include "AntilliaCareer.h"
#include "AntilliaShipDamage.h"
#include "AntilliaTimeOfDay.h"
#include "AntilliaWindSubsystem.h"
#include "AntilliaWorldTerrain.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/DateTime.h"
#include "InputCoreTypes.h"

namespace
{
	FString SaveSlot()
	{
		return FString(FCommandLine::Get()).Contains(TEXT("Test")) ? TEXT("AntilliaTest") : UAntilliaSaveGame::SlotName;
	}

	AAntilliaTimeOfDay* FindTime(UWorld* W)
	{
		for (TActorIterator<AAntilliaTimeOfDay> It(W); It; ++It) return *It;
		return nullptr;
	}

	void SaveShip(const AAntilliaShip* S, FAntilliaSavedShip& O)
	{
		O.Design = S->ShipDesign;
		O.ShipClass = S->ShipClass;
		O.Name = S->ShipName.ToString();
		O.FrameWood = S->FrameWood;
		O.PlankWood = S->PlankWood;
		O.FleetIndex = S->FleetIndex;
		O.Location = S->GetActorLocation();
		O.Yaw = (float)S->GetActorRotation().Yaw;
		O.Sails = (uint8)S->Sails;
		O.bAnchored = S->bAnchored;
		O.TowFatigue = S->GetTowFatigue();
		O.Paint = S->PaintChoice;
		O.Rarity = S->Rarity;
		O.Items = S->Items;
		O.Hold = S->Hold;
		if (const UAntilliaShipDamage* D = S->Damage)
		{
			O.HullSections = D->HullSections;
			O.MastHealth = D->MastHealth;
			O.SailHealth = D->Sails;
			O.Rudder = D->Rudder;
			O.Crew = D->Crew;
			O.Morale = D->Morale;
			O.Water = D->Water;
			O.Marines = D->Marines;
			O.Officers = D->Officers;
			O.Wounded = D->Wounded;
			O.Drill = D->Drill;
			O.MoraleCap = D->MoraleCap;
			O.JuryMast = D->JuryMast;
			O.GunsPort = D->GunsPort;
			O.GunsStarboard = D->GunsStarboard;
			O.MastStand.Reset();
			for (int32 i = 0; i < D->MastHealth.Num(); ++i) O.MastStand.Add(D->GetMastStand(i));
		}
	}

	void ApplyShipDamage(AAntilliaShip* S, const FAntilliaSavedShip& O)
	{
		S->Rarity = O.Rarity;
		S->Items = O.Items;
		S->Hold = O.Hold;
		S->ApplyUpgrades(false);
		UAntilliaShipDamage* D = S->Damage;
		if (!D) return;
		// Gebrochene Masten wirklich brechen lassen (damit Rigg und Fahrt stimmen), danach die Werte setzen
		for (int32 i = 0; i < O.MastHealth.Num() && i < D->MastHealth.Num(); ++i)
		{
			if (O.MastStand.IsValidIndex(i)) { if (O.MastStand[i] < 1.f || D->GetMastStand(i) < 1.f) D->SetMastStand(i, O.MastStand[i]); }
			else if (O.MastHealth[i] <= 0.f && D->MastHealth[i] > 0.f) D->HitMast(i, 0.5f, 10.f, FVector(0.f, 1.f, 0.f));
			D->MastHealth[i] = O.MastHealth[i];
		}
		if (O.HullSections.Num() == D->HullSections.Num()) D->HullSections = O.HullSections;
		D->Sails = O.SailHealth;
		D->Rudder = O.Rudder;
		D->Crew = FMath::Clamp(O.Crew, 0, D->MaxCrew);
		D->Morale = O.Morale;
		D->SetWaterTons(O.Water);
		D->JuryMast = O.JuryMast;
		if (O.GunsPort >= 0) { D->GunsPort = FMath::Clamp(O.GunsPort, 0, D->GunsPerSide); D->GunsStarboard = FMath::Clamp(O.GunsStarboard, 0, D->GunsPerSide); }
		if (O.Officers >= 0)
		{
			D->Marines = FMath::Clamp(O.Marines, 0, D->Crew);
			D->Officers = FMath::Clamp(O.Officers, 0, D->Crew);
			D->Wounded = FMath::Max(0, O.Wounded);
			D->Drill = O.Drill;
			D->MoraleCap = O.MoraleCap;
		}
		S->HullPoints = S->MaxHull * D->GetHullFraction();
	}
}

void AntilliaSaveShip(const AAntilliaShip* S, FAntilliaSavedShip& O) { SaveShip(S, O); }
void AntilliaApplyShipDamage(AAntilliaShip* S, const FAntilliaSavedShip& O) { ApplyShipDamage(S, O); }

void UAntilliaEconomy::ExportState(UAntilliaSaveGame* S) const
{
	S->Gold = Gold;
	S->Cargo = Cargo;
	S->AvgCost = AvgCost;
	S->MarketDay = LastDay;
	S->YardOrders = YardOrders;
	S->Markets.Reset();
	for (const TPair<FName, TMap<FName, FStock>>& P : Markets)
	{
		for (const TPair<FName, FStock>& G : P.Value)
		{
			FAntilliaSavedStock& E = S->Markets.AddDefaulted_GetRef();
			E.Port = P.Key;
			E.Good = G.Key;
			E.Stock = G.Value.Stock;
			E.Target = G.Value.Target;
		}
	}
}

void UAntilliaEconomy::ImportState(const UAntilliaSaveGame* S)
{
	Gold = S->Gold;
	Cargo = S->Cargo;
	bCargoSynced = false;
	AvgCost = S->AvgCost;
	LastDay = S->MarketDay;
	YardOrders = S->YardOrders;
	for (const FAntilliaSavedStock& E : S->Markets)
	{
		EnsureMarket(E.Port); // Ziele und unbekannte Waren aus der Tabelle, dann die gespeicherten Bestaende
		FStock& St = Markets.FindOrAdd(E.Port).FindOrAdd(E.Good);
		St.Stock = E.Stock;
		St.Target = E.Target;
	}
}

FString AAntilliaShip::DescribeGameState() const
{
	const UAntilliaEconomy* Eco = GetGameInstance()->GetSubsystem<UAntilliaEconomy>();
	const UAntilliaCareer* Car = GetGameInstance()->GetSubsystem<UAntilliaCareer>();
	const UAntilliaWindSubsystem* Wind = GetWorld()->GetSubsystem<UAntilliaWindSubsystem>();
	const AAntilliaTimeOfDay* Time = FindTime(GetWorld());
	FString Out = FString::Printf(TEXT("Datum %s | Wind aus %.0f | Kasse %d | Ladung"),
		Time ? *Time->GetDateText().ToString() : TEXT("-"), Wind ? Wind->GetWindFromDeg() : -1.f, Eco ? Eco->Gold : -1);
	if (Eco)
	{
		TArray<FName> Keys;
		Eco->Cargo.GetKeys(Keys);
		Keys.Sort(FNameLexicalLess());
		for (const FName& K : Keys) Out += FString::Printf(TEXT(" %s=%d"), *K.ToString(), Eco->Cargo[K]);
		TArray<FPortMarketEntry> M = const_cast<UAntilliaEconomy*>(Eco)->GetMarket(TEXT("portroyal"));
		Out += TEXT(" | Markt Port Royal");
		for (int32 i = 0; i < M.Num() && i < 3; ++i) Out += FString::Printf(TEXT(" %s=%d"), *M[i].Good.ToString(), M[i].Stock);
	}
	if (Car)
	{
		TArray<FName> W = Car->Wanted.Array();
		W.Sort(FNameLexicalLess());
		FString Ws;
		for (const FName& N : W) Ws += N.ToString() + TEXT(" ");
		Out += FString::Printf(TEXT(" | Laufbahn %d %s, gesucht: %s, Prisen %d"), (int32)Car->Career, *Car->PlayerNation.ToString(), *Ws, Car->Prizes);
		FString Fd;
		for (uint8 B : Car->FlagDesign) Fd += FString::Printf(TEXT("%d"), B);
		Out += FString::Printf(TEXT(", Flagge [%s]"), *Fd);
	}
	for (const AAntilliaShip* S : GetPlayerFleet())
	{
		Out += FString::Printf(TEXT(" | %d %s (%s) bei %.0f/%.0f Kurs %.0f, Rumpf %.0f%%, Mannschaft %d"), S->FleetIndex, *S->ShipName.ToString(), *S->ShipDesign.ToString(),
			S->GetActorLocation().X / 1000.f, S->GetActorLocation().Y / 1000.f, (float)S->GetActorRotation().Yaw,
			S->Damage ? S->Damage->GetHullFraction() * 100.f : -1.f, S->Damage ? S->Damage->Crew : -1);
		FString Pc;
		for (int32 V : S->PaintChoice) Pc += FString::Printf(TEXT("%d "), V);
		Out += FString::Printf(TEXT(", Anstrich [%s]"), *Pc.TrimEnd());
	}
	return Out;
}

bool AAntilliaShip::SaveGameState(const TCHAR* Reason)
{
	UAntilliaEconomy* Eco = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr;
	UAntilliaCareer* Car = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaCareer>() : nullptr;
	if (!Eco || !Car) return false;
	UAntilliaSaveGame* S = Cast<UAntilliaSaveGame>(UGameplayStatics::CreateSaveGameObject(UAntilliaSaveGame::StaticClass()));
	S->SavedAt = FDateTime::Now().ToString(TEXT("%Y-%m-%d %H:%M"));
	S->Reason = Reason;
	S->Map = GetWorld()->GetMapName();
	if (const AAntilliaTimeOfDay* T = FindTime(GetWorld()))
	{
		S->Hour = T->Hour; S->Day = T->Day; S->Month = T->Month; S->Year = T->Year; S->CampaignDay = T->CampaignDay;
	}
	if (const UAntilliaWindSubsystem* W = GetWorld()->GetSubsystem<UAntilliaWindSubsystem>())
	{
		S->WindFromDeg = W->GetWindFromDeg();
		S->WindKnots = W->GetWindKnots();
	}
	// Flottenladung = was in den gespeicherten Schiffen liegt
	SyncHolds();
	Eco->Cargo.Reset();
	for (const AAntilliaShip* F : GetPlayerFleet()) for (const TPair<FName, int32>& P : F->Hold) Eco->Cargo.FindOrAdd(P.Key) += P.Value;
	Eco->CargoSnap = Eco->Cargo;
	Eco->ExportState(S);
	S->Career = (uint8)Car->Career;
	S->PlayerNation = Car->PlayerNation;
	S->Wanted = Car->Wanted.Array();
	S->Prizes = Car->Prizes;
	S->FlagDesign = Car->FlagDesign;
	S->CrewLastDay = Car->CrewLastDay;
	S->UnpaidDays = Car->UnpaidDays;
	S->PrizeCrewAway = Car->PrizeCrewAway;
	S->WageAcc = Car->WageAcc;
	S->HomePort = Car->HomePort;
	S->CaptainName = Car->CaptainName;
	S->Warehouse = Car->Warehouse;
	if (UAntilliaUpgrades* Up = GetGameInstance()->GetSubsystem<UAntilliaUpgrades>()) S->Inventory = Up->Inventory;
	S->Docked = Car->Docked;
	for (const AAntilliaShip* F : GetPlayerFleet()) SaveShip(F, S->Fleet.AddDefaulted_GetRef());
	S->bHasCourse = bHasCourse;
	S->CourseTarget = CourseTarget;

	const bool bOk = UGameplayStatics::SaveGameToSlot(S, SaveSlot(), 0);
	UE_LOG(LogTemp, Display, TEXT("[Spielstand] gespeichert (%s, Slot %s): %s"), Reason, *SaveSlot(), bOk ? TEXT("ok") : TEXT("FEHLER"));
	if (GEngine && IsPlayerControlled())
	{
		GEngine->AddOnScreenDebugMessage(23, 4.f, bOk ? FColor(240, 210, 120) : FColor(240, 120, 110), bOk ? FString::Printf(TEXT("Spielstand gespeichert (%s)"), Reason) : TEXT("Spielstand konnte nicht gespeichert werden"));
	}
	return bOk;
}

AAntilliaShip* AAntilliaShip::LoadGameState()
{
	if (!UGameplayStatics::DoesSaveGameExist(SaveSlot(), 0)) return nullptr;
	const UAntilliaSaveGame* S = Cast<UAntilliaSaveGame>(UGameplayStatics::LoadGameFromSlot(SaveSlot(), 0));
	UAntilliaEconomy* Eco = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr;
	UAntilliaCareer* Car = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaCareer>() : nullptr;
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!S || !Eco || !Car || !PC || S->Fleet.Num() == 0) return nullptr;

	if (AAntilliaTimeOfDay* T = FindTime(GetWorld()))
	{
		T->Hour = S->Hour; T->Day = S->Day; T->Month = S->Month; T->Year = S->Year; T->CampaignDay = S->CampaignDay;
	}
	if (UAntilliaWindSubsystem* W = GetWorld()->GetSubsystem<UAntilliaWindSubsystem>()) W->SetWind(S->WindFromDeg, S->WindKnots);
	Eco->ImportState(S);
	Car->Career = (ECareer)S->Career;
	Car->PlayerNation = S->PlayerNation;
	Car->Wanted = TSet<FName>(S->Wanted);
	Car->Prizes = S->Prizes;
	Car->FlagDesign = S->FlagDesign;
	Car->CrewLastDay = S->CrewLastDay;
	Car->UnpaidDays = S->UnpaidDays;
	Car->PrizeCrewAway = S->PrizeCrewAway;
	Car->WageAcc = S->WageAcc;
	Car->HomePort = S->HomePort;
	Car->CaptainName = S->CaptainName;
	Car->Warehouse = S->Warehouse;
	if (UAntilliaUpgrades* Up = GetGameInstance()->GetSubsystem<UAntilliaUpgrades>()) Up->Inventory = S->Inventory;
	Car->Docked = S->Docked;
	Car->InvalidateFlag();

	// Flotte: alle bisherigen Begleiter fort, das Flaggschiff behalten, wenn es dasselbe Schiff ist
	for (AAntilliaShip* F : GetPlayerFleet()) if (F != this) F->Destroy();
	auto Spawn = [&](const FAntilliaSavedShip& O, bool bFlag) -> AAntilliaShip* { return SpawnSavedShip(O, bFlag); };

	AAntilliaShip* Flag = this;
	const FAntilliaSavedShip& F0 = S->Fleet[0];
	if (F0.Design != ShipDesign || F0.ShipClass != ShipClass)
	{
		Flag = Spawn(F0, true);
		if (!Flag) return nullptr;
		PC->Possess(Flag);
		bShowDebugHud = false;
	}
	else
	{
		SetActorLocation(FVector(F0.Location.X, F0.Location.Y, GetActorLocation().Z));
		SetActorRotation(FRotator(0.f, F0.Yaw, 0.f));
		ShipName = FText::FromString(F0.Name);
		if (PaintChoice != F0.Paint) { PaintChoice = F0.Paint; RebuildLook(); }
	}
	Flag->bPlayerFleet = S->Fleet.Num() > 1;
	Flag->FleetIndex = 0;
	Flag->Sails = (ESailSetting)F0.Sails;
	Flag->bAnchored = F0.bAnchored;
	Flag->SpeedKnots = 0.f;
	Flag->bPortOpen = false;
	Flag->bYardOpen = false;
	Flag->TowFatigue = F0.TowFatigue;
	Flag->bTowing = false;
	ApplyShipDamage(Flag, F0);
	for (int32 i = 1; i < S->Fleet.Num(); ++i)
	{
		if (AAntilliaShip* E = Spawn(S->Fleet[i], false))
		{
			E->FleetIndex = S->Fleet[i].FleetIndex;
			E->Sails = (ESailSetting)S->Fleet[i].Sails;
			E->bAnchored = S->Fleet[i].bAnchored;
			E->TowFatigue = S->Fleet[i].TowFatigue;
			ApplyShipDamage(E, S->Fleet[i]);
		}
	}
	Flag->bHasCourse = false;
	if (S->bHasCourse) Flag->SetCourse(S->CourseTarget);
	Flag->SetFlagNation(Car->GetPlayerFlag());
	Flag->ApplyCustomFlags();
	Flag->UpdateFleetCargo();
	if (Flag != this) Destroy();

	UE_LOG(LogTemp, Display, TEXT("[Spielstand] geladen (gespeichert %s, %s, Slot %s)"), *S->SavedAt, *S->Reason, *SaveSlot());
	if (GEngine) GEngine->AddOnScreenDebugMessage(23, 5.f, FColor(240, 210, 120), FString::Printf(TEXT("Spielstand geladen (%s, %s)"), *S->SavedAt, *S->Reason));
	return Flag;
}

bool AAntilliaShip::SaveLoadTick(APlayerController* PC)
{
	// F5 speichern, F9 laden
	if (PC->WasInputKeyJustPressed(EKeys::F5)) SaveGameState(TEXT("F5"));
	if (PC->WasInputKeyJustPressed(EKeys::F9)) return LoadGameState() != nullptr;

	// Beim Start einer Seekarte einmal laden (nicht mit -AntilliaNewGame, nicht in Testlaeufen ohne -AntilliaLoadGame)
	static TWeakObjectPtr<UWorld> CheckedWorld;
	if (CheckedWorld.Get() != GetWorld() && GetWorld()->GetTimeSeconds() > 1.5f)
	{
		CheckedWorld = GetWorld();
		const TCHAR* Cmd = FCommandLine::Get();
		const bool bSea = TActorIterator<AAntilliaWorldTerrain>(GetWorld()) ? true : false;
		const bool bWant = FParse::Param(Cmd, TEXT("AntilliaLoadGame")) || (!FParse::Param(Cmd, TEXT("AntilliaNewGame")) && !FString(Cmd).Contains(TEXT("Test")));
		// Gefecht und Rueckkehr: die Flotte kommt immer aus dem Spielstand
		UAntilliaBattle* Bt = GetGameInstance()->GetSubsystem<UAntilliaBattle>();
		const bool bBattle = Bt && (Bt->bActive || Bt->bReturning);
		if (Bt && Bt->bReturning)
		{
			Bt->bReturning = false;
			UE_LOG(LogTemp, Display, TEXT("[Gefecht] Weltkarte wieder geladen: %s"), *Bt->Report.Replace(TEXT("\n"), TEXT(" | ")));
			if (Bt->End == EBattleEnd::Defeat) { RestartAtHome(PC); Destroy(); return true; }
			AAntilliaShip* F = LoadGameState();
			if (GEngine && F) GEngine->AddOnScreenDebugMessage(26, 10.f, FColor(240, 210, 120), Bt->Report.Left(Bt->Report.Find(TEXT("\n")) > 0 ? Bt->Report.Find(TEXT("\n")) : Bt->Report.Len()) + TEXT(": zurueck auf der Weltkarte."));
			return F != nullptr;
		}
		// Titelbildschirm wie in der ersten Spielversion (nicht in Testlaeufen, nicht mit -AntilliaNewGame/-AntilliaLoadGame)
		const bool bTitle = bSea && !bBattle && !FParse::Param(Cmd, TEXT("AntilliaNewGame")) && !FParse::Param(Cmd, TEXT("AntilliaLoadGame"))
			&& (!FString(Cmd).Contains(TEXT("Test")) || FParse::Param(Cmd, TEXT("AntilliaTitleTest")));
		if (bTitle) { bTitleOpen = true; return false; }
		if (bSea && (bWant || bBattle) && LoadGameState()) return true;
	}
	static bool bLoadLogged = false;
	if (!bLoadLogged && FParse::Param(FCommandLine::Get(), TEXT("AntilliaLoadGame")) && GetWorld()->GetTimeSeconds() > 4.f)
	{
		bLoadLogged = true;
		UE_LOG(LogTemp, Display, TEXT("[Spielstand] nach dem Start: %s"), *DescribeGameState());
	}

	// Speichertest: -AntilliaSaveTest
	static const bool bTest = FParse::Param(FCommandLine::Get(), TEXT("AntilliaSaveTest"));
	static int32 Step = 0;
	static FString Before;
	if (!bTest || Step > 2) return false;
	const float T = GetWorld()->GetTimeSeconds();
	UAntilliaEconomy* Eco = GetGameInstance()->GetSubsystem<UAntilliaEconomy>();
	UAntilliaCareer* Car = GetGameInstance()->GetSubsystem<UAntilliaCareer>();
	if (Step == 0 && T > 6.f)
	{
		// Einen Begleiter kaufen, Laufbahn und Ladung setzen, Schaden nehmen, dann speichern
		AAntilliaPort* Best = nullptr;
		for (TActorIterator<AAntilliaPort> It(GetWorld()); It; ++It) if (It->PortId == FName(TEXT("portroyal"))) Best = *It;
		Eco->Gold = 40000;
		if (Best) { TArray<FYardOffer> O = GetYardOffers(Best); if (O.Num() > 0) BuyShip(O[0], false, Best); }
		Eco->Gold = 12345;
		Eco->Cargo.Add(TEXT("sugar"), 20);
		Eco->Cargo.Add(TEXT("rum"), 7);
		Eco->Buy(TEXT("portroyal"), TEXT("coffee"), 5);
		Car->Prizes = 3;
		Car->Wanted.Add(TEXT("ESP"));
		if (Damage) { Damage->HullSections[0] *= 0.5f; Damage->Crew -= 11; }
		if (UAntilliaWindSubsystem* W = GetWorld()->GetSubsystem<UAntilliaWindSubsystem>()) W->SetWind(205.f, 9.f);
		// Anstrich je Schiff und eigene Flagge (Wimpel)
		PaintChoice = { 3, 3, 1, 1 }; RebuildLook();
		for (AAntilliaShip* F : GetPlayerFleet()) if (F != this) { F->PaintChoice = { 2, 1, 1, 0 }; F->RebuildLook(); }
		Car->FlagDesign = { 0, 6, 3, 1, 1, 2 }; Car->InvalidateFlag(); ApplyCustomFlags();
		Before = DescribeGameState();
		UE_LOG(LogTemp, Display, TEXT("[Spielstand] vorher: %s"), *Before);
		SaveGameState(TEXT("Test"));
		++Step;
	}
	else if (Step == 1 && T > 9.f)
	{
		// Alles verstellen
		for (AAntilliaShip* F : GetPlayerFleet()) if (F != this) F->Destroy();
		bPlayerFleet = false;
		Eco->Gold = 1;
		Eco->Sell(TEXT("portroyal"), TEXT("coffee"), 5);
		Eco->Cargo.Reset();
		Car->Prizes = 0;
		Car->Wanted.Reset();
		PaintChoice.Reset(); RebuildLook();
		Car->FlagDesign.Reset(); Car->InvalidateFlag();
		if (Damage) { Damage->HullSections[0] = Damage->HullSections[1]; Damage->Crew = Damage->MaxCrew; }
		if (UAntilliaWindSubsystem* W = GetWorld()->GetSubsystem<UAntilliaWindSubsystem>()) W->SetWind(20.f, 20.f);
		SetActorLocation(GetActorLocation() + FVector(300000.f, 0.f, 0.f));
		UE_LOG(LogTemp, Display, TEXT("[Spielstand] verstellt: %s"), *DescribeGameState());
		++Step;
	}
	else if (Step == 2 && T > 11.f)
	{
		++Step;
		AAntilliaShip* Flag = LoadGameState();
		const FString After = Flag ? Flag->DescribeGameState() : FString(TEXT("(nicht geladen)"));
		UE_LOG(LogTemp, Display, TEXT("[Spielstand] nachher: %s"), *After);
		UE_LOG(LogTemp, Display, TEXT("[Spielstand] Vergleich: %s"), After == Before ? TEXT("GLEICH") : TEXT("ABWEICHUNG"));
		return true;
	}
	return false;
}
