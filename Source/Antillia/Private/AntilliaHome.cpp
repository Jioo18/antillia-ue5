// Heimathafen (Taste V im Hafen): einmal gegen Gebuehr einrichten, dann
// - Lagerhaus: Waren ein- und auslagern (bleiben auch nach einem Schiffsverlust erhalten),
// - Liegeplatz: bis zu drei Schiffe abgelegt (aufgelegt mit Wache an Bord, ohne Heuer fuer die Flotte),
// - Neubeginn: geht das letzte Schiff verloren, beginnt der Spieler im Heimathafen neu -
//   mit dem ersten abgelegten Schiff oder, wenn keines liegt, mit einer kleinen Schaluppe.
// Alles steht im Spielstand (UAntilliaCareer: HomePort, Warehouse, Docked).

#include "AntilliaShip.h"
#include "AntilliaShipDamage.h"
#include "AntilliaPort.h"
#include "AntilliaEconomy.h"
#include "AntilliaCareer.h"
#include "AntilliaSave.h"
#include "AntilliaBattle.h"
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
	AAntilliaPort* FindPort(UWorld* W, FName Id)
	{
		for (TActorIterator<AAntilliaPort> It(W); It; ++It) if (It->PortId == Id) return *It;
		return nullptr;
	}
}

AAntilliaShip* AAntilliaShip::SpawnSavedShip(const FAntilliaSavedShip& O, bool bFlag, FName EnemyNation, FName EnemyRole)
{
	UAntilliaCareer* Car = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaCareer>() : nullptr;
	const FTransform Xf(FRotator(0.f, O.Yaw, 0.f), FVector(O.Location.X, O.Location.Y, GetActorLocation().Z));
	AAntilliaShip* N = GetWorld()->SpawnActorDeferred<AAntilliaShip>(AAntilliaShip::StaticClass(), Xf, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!N) return nullptr;
	N->AutoPossessPlayer = EAutoReceiveInput::Disabled;
	N->AutoPossessAI = EAutoPossessAI::Disabled;
	N->ShipTable = ShipTable;
	N->WoodTable = WoodTable;
	N->DesignTable = DesignTable;
	N->ShipDesign = O.Design;
	N->ShipClass = O.ShipClass;
	N->FrameWood = O.FrameWood;
	N->PlankWood = O.PlankWood;
	N->PaintChoice = O.Paint;
	N->ForceNation = Car ? Car->GetPlayerFlag() : Nation;
	N->bAlwaysGenerate = true;
	N->bAutoFire = !bFlag;
	N->bShowDebugHud = bFlag;
	N->Team = Team;
	N->bPlayerFleet = true;
	if (!EnemyNation.IsNone())
	{
		// Gegner im geladenen Gefecht: eigene Flagge und Rolle (wie aus dem Seeverkehr)
		N->ForceNation = EnemyNation;
		N->ShipRole = EnemyRole;
		N->bAutoFire = EnemyRole != TEXT("Trader");
		N->bShowDebugHud = false;
		N->Team = 0;
		N->bPlayerFleet = false;
	}
	N->LineSpacing = 22500.f;
	N->TimeScaleCache = TimeScaleCache;
	N->FinishSpawning(Xf);
	if (!O.Name.IsEmpty()) N->ShipName = FText::FromString(O.Name);
	return N;
}

int32 AAntilliaShip::HomePortPrice(const AAntilliaPort* Port)
{
	// Kontor, Lagerhaus und Liegeplatz pachten: groessere Haefen sind teurer
	const FPortRow* Row = (Port && Port->PortTable) ? Port->PortTable->FindRow<FPortRow>(Port->PortId, TEXT("Heimathafen"), false) : nullptr;
	return 500 + (Row ? Row->Shipyard : 2) * 150;
}

TArray<AAntilliaShip::FHomeRow> AAntilliaShip::GetHomeRows() const
{
	TArray<FHomeRow> Rows;
	const UAntilliaCareer* Car = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaCareer>() : nullptr;
	const UAntilliaEconomy* Eco = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr;
	const AAntilliaPort* Port = NearPort.Get();
	if (!Car || !Eco || !Port) return Rows;
	if (Car->HomePort != Port->PortId) { Rows.Add({ 0, NAME_None, -1 }); return Rows; }
	// Waren: alles, was an Bord oder im Lager ist
	TSet<FName> Goods;
	for (const TPair<FName, int32>& P : Eco->Cargo) Goods.Add(P.Key);
	for (const TPair<FName, int32>& P : Car->Warehouse) Goods.Add(P.Key);
	TArray<FName> Sorted = Goods.Array();
	Sorted.Sort(FNameLexicalLess());
	for (const FName& G : Sorted) Rows.Add({ 1, G, -1 });
	// Begleitschiffe (ablegen) und abgelegte Schiffe (holen)
	const TArray<AAntilliaShip*> Fleet = GetPlayerFleet();
	for (int32 i = 1; i < Fleet.Num(); ++i) Rows.Add({ 2, NAME_None, i });
	for (int32 i = 0; i < Car->Docked.Num(); ++i) Rows.Add({ 3, NAME_None, i });
	return Rows;
}

bool AAntilliaShip::HandleHomeInput(APlayerController* PC, AAntilliaPort* Port)
{
	UAntilliaEconomy* Eco = GetGameInstance()->GetSubsystem<UAntilliaEconomy>();
	UAntilliaCareer* Car = GetGameInstance()->GetSubsystem<UAntilliaCareer>();
	if (!Eco || !Car) return false;
	if (PC->WasInputKeyJustPressed(EKeys::V) || PC->WasInputKeyJustPressed(EKeys::Escape)) { bHomeOpen = false; return true; }
	TArray<FHomeRow> Rows = GetHomeRows();
	if (Rows.Num() == 0) { bHomeOpen = false; return true; }
	if (PC->WasInputKeyJustPressed(EKeys::W) || PC->WasInputKeyJustPressed(EKeys::Up)) HomeSel = (HomeSel + Rows.Num() - 1) % Rows.Num();
	if (PC->WasInputKeyJustPressed(EKeys::S) || PC->WasInputKeyJustPressed(EKeys::Down)) HomeSel = (HomeSel + 1) % Rows.Num();
	HomeSel = FMath::Clamp(HomeSel, 0, Rows.Num() - 1);
	const FHomeRow Row = Rows[HomeSel];
	const bool bEnter = PC->WasInputKeyJustPressed(EKeys::Enter);
	const bool bLeft = PC->WasInputKeyJustPressed(EKeys::Left) || PC->WasInputKeyJustPressed(EKeys::A);
	const bool bRight = PC->WasInputKeyJustPressed(EKeys::Right) || PC->WasInputKeyJustPressed(EKeys::D);

	if (Row.Kind == 0 && bEnter)
	{
		const int32 Price = HomePortPrice(Port);
		if (Eco->Gold < Price) { Eco->LastTradeText = FString::Printf(TEXT("Kontor und Liegeplatz kosten %d Taler."), Price); return true; }
		Eco->Gold -= Price;
		// Ein Umzug nimmt das Lager mit (es wird verschifft), abgelegte Schiffe verholen dorthin
		Car->HomePort = Port->PortId;
		Eco->LastTradeText = FString::Printf(TEXT("%s ist jetzt dein Heimathafen (%d Taler): Lagerhaus und Liegeplatz fuer %d Schiffe."), *Port->PortName.ToString(), Price, MaxDocked);
		SaveGameState(TEXT("Heimathafen"));
		HomeSel = 0;
		return true;
	}
	if (Row.Kind == 1 && (bLeft || bRight || bEnter))
	{
		int32& Lager = Car->Warehouse.FindOrAdd(Row.Good);
		const int32 Bord = Eco->Cargo.FindRef(Row.Good);
		if (bRight || bEnter)
		{
			// Einlagern: Pfeil rechts 10, Eingabe alles
			const int32 N = FMath::Min(Bord, bEnter ? Bord : 10);
			if (N > 0)
			{
				Lager += N;
				if (Bord - N > 0) Eco->Cargo.Add(Row.Good, Bord - N); else Eco->Cargo.Remove(Row.Good);
				Eco->LastTradeText = FString::Printf(TEXT("%d %s eingelagert."), N, *Row.Good.ToString());
			}
		}
		else
		{
			const int32 Space = FMath::Max(0, Eco->CargoCapacity - Eco->GetCargoUsed());
			const int32 N = FMath::Min3(Lager, 10, Space);
			if (N > 0)
			{
				Lager -= N;
				Eco->Cargo.FindOrAdd(Row.Good) += N;
				Eco->LastTradeText = FString::Printf(TEXT("%d %s ausgelagert."), N, *Row.Good.ToString());
			}
			else if (Space <= 0) Eco->LastTradeText = TEXT("Der Laderaum ist voll.");
		}
		if (Lager <= 0) Car->Warehouse.Remove(Row.Good);
		return true;
	}
	if (Row.Kind == 2 && bEnter)
	{
		// Begleiter ablegen: mit Wache an Bord aufgelegt
		if (Car->Docked.Num() >= MaxDocked) { Eco->LastTradeText = FString::Printf(TEXT("Am Liegeplatz ist nur Platz fuer %d Schiffe."), MaxDocked); return true; }
		TArray<AAntilliaShip*> Fleet = GetPlayerFleet();
		if (!Fleet.IsValidIndex(Row.Index)) return true;
		AAntilliaShip* S = Fleet[Row.Index];
		FAntilliaSavedShip& O = Car->Docked.AddDefaulted_GetRef();
		AntilliaSaveShip(S, O);
		const int32 Cap = Eco->CargoCapacity - S->CargoTons;
		S->UnregisterHold(); // die Ladung bleibt an Bord des aufgelegten Schiffs
		S->bPlayerFleet = false;
		S->Destroy();
		int32 Idx = 1;
		for (AAntilliaShip* F : GetPlayerFleet()) if (F != this) F->FleetIndex = Idx++;
		bPlayerFleet = GetPlayerFleet().Num() > 1;
		UpdateFleetCargo();
		// Was nicht mehr in die Flotte passt, kommt ins Lagerhaus
		FString Over;
		int32 Excess = Eco->GetCargoUsed() - FMath::Max(Cap, Eco->CargoCapacity);
		TArray<FName> Keys; Eco->Cargo.GetKeys(Keys);
		for (const FName& G : Keys)
		{
			if (Excess <= 0) break;
			const int32 N = FMath::Min(Excess, Eco->Cargo[G]);
			Car->Warehouse.FindOrAdd(G) += N;
			if ((Eco->Cargo[G] -= N) <= 0) Eco->Cargo.Remove(G);
			Excess -= N;
			Over = TEXT(" Uebrige Ladung ins Lagerhaus.");
		}
		Eco->LastTradeText = FString::Printf(TEXT("%s am Liegeplatz abgelegt.%s"), *O.Name, *Over);
		HomeSel = 0;
		return true;
	}
	if (Row.Kind == 3 && bEnter)
	{
		if (GetPlayerFleet().Num() - 1 >= MaxEscorts) { Eco->LastTradeText = FString::Printf(TEXT("Mehr als %d Begleitschiffe kann keine Mannschaft fuehren."), MaxEscorts); return true; }
		if (!Car->Docked.IsValidIndex(Row.Index)) return true;
		FAntilliaSavedShip O = Car->Docked[Row.Index];
		// Achteraus vom Flaggschiff zu Wasser
		const FVector Back = GetActorLocation() - GetActorForwardVector() * 9000.f * (GetPlayerFleet().Num());
		O.Location = Back;
		O.Yaw = (float)GetActorRotation().Yaw;
		O.bAnchored = true;
		if (AAntilliaShip* N = SpawnSavedShip(O, false))
		{
			AntilliaApplyShipDamage(N, O);
			N->FleetIndex = GetPlayerFleet().Num();
			N->RegisterHold();
			N->bAnchored = true;
			bPlayerFleet = true;
			Car->Docked.RemoveAt(Row.Index);
			UpdateFleetCargo();
			ApplyCustomFlags();
			Eco->LastTradeText = FString::Printf(TEXT("%s vom Liegeplatz geholt: segelt als Begleiter."), *O.Name);
		}
		HomeSel = 0;
		return true;
	}
	return true;
}

bool AAntilliaShip::CheckShipLost(APlayerController* PC, float Dt)
{
	if (!IsPlayerControlled() || !Damage || !Damage->IsOutOfAction()) { LostTimer = 0.f; return false; }
	// Nur in der Karibik (mit Haefen), nicht in Testgefechten
	if (!TActorIterator<AAntilliaPort>(GetWorld())) return false;
	if (LostTimer <= 0.f && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(25, 10.f, FColor(240, 150, 110), Damage->bStruck ? TEXT("Die Flagge ist gestrichen: das Schiff ist verloren.") : TEXT("Das Schiff ist verloren."));
	}
	LostTimer += Dt;
	if (LostTimer < 10.f) return true;
	LostTimer = 0.f;
	// Ein anderes Schiff der Flotte uebernimmt die Fuehrung
	TArray<AAntilliaShip*> Fleet = GetPlayerFleet();
	Fleet.RemoveAll([this](const AAntilliaShip* S) { return S == this || !S->Damage || S->Damage->IsOutOfAction(); });
	if (Fleet.Num() > 0)
	{
		AAntilliaShip* Next = Fleet[0];
		bPlayerFleet = false;
		bShowDebugHud = false;
		const float Scale0 = TimeScaleCache;
		PC->Possess(Next);
		Next->bShowDebugHud = true;
		Next->TimeScaleCache = Scale0;
		Next->bAnchored = false;
		int32 Idx = 0;
		for (AAntilliaShip* F : Next->GetPlayerFleet()) F->FleetIndex = Idx++;
		Next->bPlayerFleet = Idx > 1;
		Next->UpdateFleetCargo();
		if (GEngine) GEngine->AddOnScreenDebugMessage(25, 10.f, FColor(240, 210, 120), FString::Printf(TEXT("Die %s fuehrt jetzt die Flotte."), *Next->ShipName.ToString()));
		return true;
	}
	// Im Gefecht: verloren - Abschlussbericht, dann Neubeginn auf der Weltkarte
	if (IsBattleMode()) { EndBattle((uint8)EBattleEnd::Defeat); return true; }
	RestartAtHome(PC);
	return true;
}

void AAntilliaShip::RestartAtHome(APlayerController* PC)
{
	UAntilliaEconomy* Eco = GetGameInstance()->GetSubsystem<UAntilliaEconomy>();
	UAntilliaCareer* Car = GetGameInstance()->GetSubsystem<UAntilliaCareer>();
	if (!Eco || !Car || !PC) return;
	// Heimathafen, sonst der naechste Hafen, der uns hereinlaesst
	AAntilliaPort* Port = Car->HomePort.IsNone() ? nullptr : FindPort(GetWorld(), Car->HomePort);
	if (!Port)
	{
		float Best = TNumericLimits<float>::Max();
		for (TActorIterator<AAntilliaPort> It(GetWorld()); It; ++It)
		{
			const FPortRow* R = It->PortTable ? It->PortTable->FindRow<FPortRow>(It->PortId, TEXT("Neubeginn"), false) : nullptr;
			if (!Car->IsPortOpen(It->Nation, R && R->PirateHaven, R && R->FreePort)) continue;
			const float D = (float)FVector::Dist2D(It->Anchorage, GetActorLocation());
			if (D < Best) { Best = D; Port = *It; }
		}
	}
	if (!Port) return;

	FAntilliaSavedShip O;
	bool bFromDock = false;
	if (Car->HomePort == Port->PortId && Car->Docked.Num() > 0)
	{
		O = Car->Docked[0];
		Car->Docked.RemoveAt(0);
		bFromDock = true;
	}
	else
	{
		// Eine kleine Bermuda-Schaluppe, mit dem letzten Geld ausgeruestet
		O.ShipClass = TEXT("sloop");
		O.Name = TEXT("Hoffnung");
	}
	O.Location = Port->Anchorage;
	O.Yaw = (float)GetActorRotation().Yaw;
	AAntilliaShip* N = SpawnSavedShip(O, true);
	if (!N) return;
	if (bFromDock) AntilliaApplyShipDamage(N, O);
	else if (N->Damage)
	{
		// Wer nach einem Schiffbruch anheuert, ist frisch und mit wenig Hoffnung
		N->Damage->Drill = 20.f;
		N->Damage->MoraleCap = 70.f;
		N->Damage->Morale = 70.f;
	}
	// Ladung und Prisenbesatzungen sind verloren, die Haelfte der Kasse war an Bord
	const int32 Lost = Eco->Gold / 2;
	Eco->Gold -= Lost;
	Eco->Cargo.Reset();
	Eco->CargoSnap.Reset();
	if (bFromDock) N->RegisterHold(); else N->Hold.Reset();
	Car->PrizeCrewAway = 0;
	Car->WageAcc = 0.f;
	Car->UnpaidDays = 0;
	bPlayerFleet = false;
	bShowDebugHud = false;
	bLogOpen = bHomeOpen = bPortOpen = false;
	const float Scale0 = TimeScaleCache;
	PC->Possess(N);
	N->bShowDebugHud = true;
	N->TimeScaleCache = Scale0;
	N->FleetIndex = 0;
	N->HomeTestStep = HomeTestStep; N->CrewTestStep = CrewTestStep; N->LiveryTestStep = LiveryTestStep;
	N->bPlayerFleet = false;
	N->NearPort = Port;
	N->bPortOpen = true;
	N->bAnchored = true;
	N->SetFlagNation(Car->GetPlayerFlag());
	N->ApplyCustomFlags();
	N->UpdateFleetCargo();
	Eco->LastTradeText = FString::Printf(TEXT("Neubeginn in %s mit der %s. Ladung verloren, %d Taler gingen mit dem Schiff unter."), *Port->PortName.ToString(), *N->ShipName.ToString(), Lost);
	if (GEngine) GEngine->AddOnScreenDebugMessage(25, 12.f, FColor(240, 210, 120), Eco->LastTradeText);
	UE_LOG(LogTemp, Display, TEXT("[Heimathafen] %s"), *Eco->LastTradeText);
	N->SaveGameState(TEXT("Neubeginn"));
}

void AAntilliaShip::HomeTest(APlayerController* PC)
{
	// -AntilliaHomeTest: Begleiter kaufen, Heimathafen Port Royal, einlagern, Begleiter ablegen, speichern/laden,
	// Schiff versenken -> Neubeginn mit dem abgelegten Schiff
	static const bool bTest = FParse::Param(FCommandLine::Get(), TEXT("AntilliaHomeTest"));
	if (!bTest || HomeTestStep > 6 || !IsPlayerControlled()) return;
	UAntilliaEconomy* Eco = GetGameInstance()->GetSubsystem<UAntilliaEconomy>();
	UAntilliaCareer* Car = GetGameInstance()->GetSubsystem<UAntilliaCareer>();
	AAntilliaPort* Port = FindPort(GetWorld(), TEXT("portroyal"));
	if (!Port) return;
	const float T = GetWorld()->GetTimeSeconds();
	auto Log = [&](const TCHAR* What)
	{
		FString W, Dk;
		for (const TPair<FName, int32>& P : Car->Warehouse) W += FString::Printf(TEXT("%s=%d "), *P.Key.ToString(), P.Value);
		for (const FAntilliaSavedShip& D : Car->Docked) Dk += D.Name + TEXT(" ");
		UE_LOG(LogTemp, Display, TEXT("[Heimathafen] %s: Heimat %s, Flotte %d, Lager [%s], Liegeplatz [%s], Kasse %d, Ladung %d/%d | %s"), What,
			*Car->HomePort.ToString(), GetPlayerFleet().Num(), *W.TrimEnd(), *Dk.TrimEnd(), Eco->Gold, Eco->GetCargoUsed(), Eco->CargoCapacity, *Eco->LastTradeText);
	};
	if (HomeTestStep == 0 && T > 7.f)
	{
		SetActorLocation(Port->Anchorage);
		NearPort = Port;
		bPortOpen = true; bAnchored = true;
		Eco->Gold = 40000;
		TArray<FYardOffer> Offers = GetYardOffers(Port);
		if (Offers.Num() > 0) BuyShip(Offers[0], false, Port);
		Eco->Cargo.Add(TEXT("sugar"), 30);
		Eco->Cargo.Add(TEXT("rum"), 12);
		Car->HomePort = NAME_None;
		Car->Warehouse.Reset();
		Car->Docked.Reset();
		bHomeOpen = true; HomeSel = 0;
		Log(TEXT("vorher"));
		++HomeTestStep;
	}
	else if (HomeTestStep == 1 && T > 9.f)
	{
		// Heimathafen einrichten (Zeile 0, Eingabe) - direkt ueber die Daten, ohne Tastatur
		const int32 Price = HomePortPrice(Port);
		Eco->Gold -= Price;
		Car->HomePort = Port->PortId;
		Car->Warehouse.Add(TEXT("sugar"), 20);
		Eco->Cargo.Add(TEXT("sugar"), 10);
		Eco->LastTradeText = FString::Printf(TEXT("Heimathafen fuer %d Taler, 20 Zucker eingelagert"), Price);
		Log(TEXT("eingerichtet"));
		++HomeTestStep;
	}
	else if (HomeTestStep == 2 && T > 11.f)
	{
		// Begleiter ablegen wie mit der Eingabetaste in seiner Zeile
		TArray<AAntilliaShip*> Fleet = GetPlayerFleet();
		if (Fleet.Num() > 1)
		{
			FAntilliaSavedShip& O = Car->Docked.AddDefaulted_GetRef();
			AntilliaSaveShip(Fleet[1], O);
			Fleet[1]->UnregisterHold();
			Fleet[1]->bPlayerFleet = false;
			Fleet[1]->Destroy();
			bPlayerFleet = false;
			UpdateFleetCargo();
			Eco->LastTradeText = FString::Printf(TEXT("%s abgelegt"), *O.Name);
		}
		Log(TEXT("Begleiter abgelegt"));
		SaveGameState(TEXT("Test Heimathafen"));
		Car->HomePort = NAME_None; Car->Warehouse.Reset(); Car->Docked.Reset();
		++HomeTestStep;
	}
	else if (HomeTestStep == 3 && T > 13.f)
	{
		++HomeTestStep;
		AAntilliaShip* F = LoadGameState();
		Log(TEXT("geladen"));
		if (F && F != this) { F->HomeTestStep = HomeTestStep; HomeTestStep = 99; }
	}
	else if (HomeTestStep == 4 && T > 15.f)
	{
		// Auf See versenken: 10 s spaeter Neubeginn im Heimathafen mit dem abgelegten Schiff
		bPortOpen = false; bHomeOpen = false;
		SetActorLocation(Port->Anchorage + FVector(400000.f, 0.f, 0.f));
		if (Damage) { Damage->Water = 1.0e5f; Damage->bSinking = true; }
		Log(TEXT("Schiff sinkt"));
		++HomeTestStep;
	}
	else if (HomeTestStep == 5 && T > 28.f)
	{
		++HomeTestStep;
		Log(TEXT("nach dem Untergang (altes Schiff)"));
	}
}
