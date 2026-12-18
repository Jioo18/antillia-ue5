// Laderaum je Schiff. Waren, Proviant und Wasser liegen in einem bestimmten Schiff der Flotte.
// UAntilliaEconomy::Cargo bleibt die Summe der Flotte (Markt, Proviant, Anzeige rechnen damit weiter);
// was sich dort aendert (Kauf, Verbrauch, Beute), verteilt SyncHolds auf die Schiffe:
// Zugaenge zuerst ins Handelsschiff (im Markt gewaehlt), dann Flaggschiff, dann Begleiter;
// Abgaenge zuerst aus dem Handelsschiff, dann von hinten nach vorn. Sinkt ein Schiff, ist seine Ladung fort.
// Groesse: Tonnage der Klasse (Handelsschiffe haben bei gleicher Groesse weit mehr Raum), Seltenheit und Teile.

#include "AntilliaShip.h"
#include "AntilliaEconomy.h"
#include "AntilliaShipDamage.h"
#include "EngineUtils.h"

int32 AAntilliaShip::GetHoldCapacity() const
{
	static const float RarityCargo[4] = { 1.f, 1.05f, 1.1f, 1.15f };
	return FMath::Max(1, FMath::RoundToInt(CargoTons * Mods.Cargo * RarityCargo[FMath::Min<int32>(Rarity, 3)]));
}

int32 AAntilliaShip::GetHoldUsed() const
{
	int32 N = 0;
	for (const TPair<FName, int32>& P : Hold) N += P.Value;
	return N;
}

namespace
{
	UAntilliaEconomy* HoldEco(const AActor* A) { return A && A->GetGameInstance() ? A->GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr; }
}

int32 AAntilliaShip::LoadHold(FName Good, int32 N)
{
	UAntilliaEconomy* Eco = HoldEco(this);
	const int32 Take = FMath::Min(N, GetHoldFree());
	if (!Eco || Take <= 0) return 0;
	Hold.FindOrAdd(Good) += Take;
	Eco->Cargo.FindOrAdd(Good) += Take;
	Eco->CargoSnap.FindOrAdd(Good) += Take;
	return Take;
}

int32 AAntilliaShip::MoveHold(AAntilliaShip* To, FName Good, int32 N)
{
	if (!To || To == this) return 0;
	int32* Have = Hold.Find(Good);
	const int32 M = FMath::Min3(N, Have ? *Have : 0, To->GetHoldFree());
	if (M <= 0) return 0;
	*Have -= M;
	if (*Have <= 0) Hold.Remove(Good);
	To->Hold.FindOrAdd(Good) += M;
	return M;
}

void AAntilliaShip::UnregisterHold()
{
	UAntilliaEconomy* Eco = HoldEco(this);
	if (!Eco) return;
	for (const TPair<FName, int32>& P : Hold)
	{
		for (TMap<FName, int32>* Mp : { &Eco->Cargo, &Eco->CargoSnap })
			if (int32* V = Mp->Find(P.Key)) { *V -= P.Value; if (*V <= 0) Mp->Remove(P.Key); }
	}
}

void AAntilliaShip::RegisterHold()
{
	UAntilliaEconomy* Eco = HoldEco(this);
	if (!Eco) return;
	for (const TPair<FName, int32>& P : Hold) { Eco->Cargo.FindOrAdd(P.Key) += P.Value; Eco->CargoSnap.FindOrAdd(P.Key) += P.Value; }
}

AAntilliaShip* AAntilliaShip::GetTradeShip() const
{
	const UAntilliaEconomy* Eco = HoldEco(this);
	const TArray<AAntilliaShip*> Fleet = GetPlayerFleet();
	if (Fleet.Num() == 0) return const_cast<AAntilliaShip*>(this);
	return Fleet[FMath::Clamp(Eco ? Eco->TradeShip : 0, 0, Fleet.Num() - 1)];
}

void AAntilliaShip::SyncHolds()
{
	UAntilliaEconomy* Eco = HoldEco(this);
	if (!Eco || !IsPlayerControlled() || GetWorld()->GetTimeSeconds() < 1.f) return;

	// Gesunkene eigene Schiffe: die Ladung ist fort
	for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
	{
		AAntilliaShip* S = *It;
		if (S->Hold.Num() > 0 && S->IsPlayerSide() && S->Damage && (S->Damage->bSinking || S->Damage->bExploded))
		{
			UE_LOG(LogTemp, Display, TEXT("[Laderaum] %s gesunken: %d t Ladung verloren"), *S->ShipName.ToString(), S->GetHoldUsed());
			S->UnregisterHold();
			S->Hold.Reset();
		}
	}

	TArray<AAntilliaShip*> Fleet = GetPlayerFleet();
	if (Fleet.Num() == 0) Fleet.Add(this);
	if (!Eco->bCargoSynced)
	{
		// Erster Abgleich nach Start oder Laden: stehen schon Waren in den Schiffen, passt die Summe;
		// sonst (alter Spielstand, neues Spiel) wird die ganze Flottenladung verteilt
		Eco->bCargoSynced = true;
		bool bAny = false;
		for (const AAntilliaShip* S : Fleet) bAny |= S->Hold.Num() > 0;
		if (bAny) Eco->CargoSnap = Eco->Cargo; else Eco->CargoSnap.Reset();
	}

	// Aenderungen der Flottenladung seit dem letzten Abgleich
	TSet<FName> Keys;
	for (const TPair<FName, int32>& P : Eco->Cargo) Keys.Add(P.Key);
	for (const TPair<FName, int32>& P : Eco->CargoSnap) Keys.Add(P.Key);
	AAntilliaShip* Trade = GetTradeShip();
	TArray<AAntilliaShip*> AddOrder = { Trade };
	for (AAntilliaShip* S : Fleet) AddOrder.AddUnique(S);
	TArray<AAntilliaShip*> RemoveOrder = { Trade };
	for (int32 i = Fleet.Num() - 1; i >= 0; --i) RemoveOrder.AddUnique(Fleet[i]);
	for (const FName& K : Keys)
	{
		int32 D = Eco->Cargo.FindRef(K) - Eco->CargoSnap.FindRef(K);
		if (D > 0)
		{
			for (AAntilliaShip* S : AddOrder)
			{
				const int32 T = FMath::Min(D, S->GetHoldFree());
				if (T > 0) { S->Hold.FindOrAdd(K) += T; D -= T; }
				if (D <= 0) break;
			}
			if (D > 0)
			{
				// Passt nicht mehr: bleibt zurueck
				int32& C = Eco->Cargo.FindOrAdd(K);
				C -= D;
				if (C <= 0) Eco->Cargo.Remove(K);
				Eco->LastTradeText = FString::Printf(TEXT("Laderaum voll: %d %s zurueckgelassen."), D, *K.ToString());
			}
		}
		else if (D < 0)
		{
			for (AAntilliaShip* S : RemoveOrder)
			{
				int32* H = S->Hold.Find(K);
				if (!H) continue;
				const int32 T = FMath::Min(-D, *H);
				*H -= T; D += T;
				if (*H <= 0) S->Hold.Remove(K);
				if (D >= 0) break;
			}
		}
	}
	Eco->CargoSnap = Eco->Cargo;
}
