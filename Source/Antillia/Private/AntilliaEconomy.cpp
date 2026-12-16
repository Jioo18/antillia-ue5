#include "AntilliaEconomy.h"
#include "AntilliaTypes.h"
#include "Engine/DataTable.h"

void UAntilliaEconomy::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Goods = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DT_Goods.DT_Goods"));
	Ports = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DT_Ports.DT_Ports"));
	// Proviant und Trinkwasser (DT_Goods.csv); falls die Tabelle noch nicht neu eingelesen ist, hier ergaenzen
	if (Goods)
	{
		auto Ensure = [this](const TCHAR* Id, const TCHAR* Name, int32 Price)
		{
			if (Goods->FindRow<FGoodRow>(Id, TEXT("Economy"), false)) return;
			FGoodRow R;
			R.DisplayName = FText::FromString(Name);
			R.BasePrice = Price;
			Goods->AddRow(Id, R);
		};
		Ensure(TEXT("provisions"), TEXT("Proviant"), 14);
		Ensure(TEXT("water"), TEXT("Trinkwasser"), 2);
	}
}

void UAntilliaEconomy::EnsureMarket(FName Port)
{
	if (!Goods) return;
	// Auch nach dem Laden aelterer Spielstaende: neue Waren (Proviant, Wasser) nachtragen
	if (const TMap<FName, FStock>* Have = Markets.Find(Port); Have && Have->Num() >= Goods->GetRowNames().Num()) return;
	const FPortRow* Row = Ports ? Ports->FindRow<FPortRow>(Port, TEXT("Economy")) : nullptr;
	TMap<FName, FStock>& M = Markets.FindOrAdd(Port);
	FRandomStream Rng(GetTypeHash(Port));
	for (const FName& G : Goods->GetRowNames())
	{
		if (M.Contains(G)) continue;
		FStock S;
		const bool bProd = Row && Row->Produces.Contains(G);
		const bool bDem = Row && Row->Demands.Contains(G);
		// Freihaefen und Piratennester haben von allem etwas, aber wenig
		S.Target = bProd ? 260.f : (bDem ? 15.f : 60.f);
		if (Row && (Row->FreePort || Row->PirateHaven)) S.Target = FMath::Max(S.Target, 50.f);
		if (G == TEXT("silver")) S.Target = bProd ? 40.f : 4.f;
		// Schiffsbedarf gibt es in jedem Hafen reichlich (Wasser aus Brunnen und Zisternen)
		if (G == TEXT("provisions")) S.Target = 240.f;
		if (G == TEXT("water")) S.Target = 600.f;
		S.Stock = S.Target * Rng.FRandRange(0.7f, 1.3f);
		M.Add(G, S);
	}
}

float UAntilliaEconomy::UnitPrice(FName Port, FName Good) const
{
	const FGoodRow* G = Goods ? Goods->FindRow<FGoodRow>(Good, TEXT("Economy")) : nullptr;
	const TMap<FName, FStock>* M = Markets.Find(Port);
	const FStock* S = M ? M->Find(Good) : nullptr;
	if (!G || !S) return 0.f;
	const FPortRow* Row = Ports ? Ports->FindRow<FPortRow>(Port, TEXT("Economy")) : nullptr;
	// Knappheit: wenig auf Lager -> teuer. Dazu Grundaufschlag fuer gefragte, Abschlag fuer erzeugte Waren.
	const float Scarcity = FMath::Pow(FMath::Clamp((S->Target + 30.f) / (S->Stock + 30.f), 0.3f, 4.f), 0.55f);
	float Mul = 1.f;
	if (Row && Row->Produces.Contains(Good)) Mul *= 0.72f;
	if (Row && Row->Demands.Contains(Good)) Mul *= 1.35f;
	return G->BasePrice * Mul * Scarcity;
}

TArray<FPortMarketEntry> UAntilliaEconomy::GetMarket(FName Port)
{
	EnsureMarket(Port);
	TArray<FPortMarketEntry> Out;
	const TMap<FName, FStock>* M = Markets.Find(Port);
	const FPortRow* Row = Ports ? Ports->FindRow<FPortRow>(Port, TEXT("Economy")) : nullptr;
	if (!M) return Out;
	for (const TPair<FName, FStock>& P : *M)
	{
		FPortMarketEntry E;
		E.Good = P.Key;
		if (const FGoodRow* G = Goods->FindRow<FGoodRow>(P.Key, TEXT("Economy"))) E.Name = G->DisplayName;
		E.Stock = FMath::FloorToInt(P.Value.Stock);
		const float U = UnitPrice(Port, P.Key);
		E.BuyPrice = FMath::Max(1, FMath::RoundToInt(U * 1.06f));
		E.SellPrice = FMath::Max(1, FMath::RoundToInt(U * 0.94f));
		E.OnBoard = Cargo.FindRef(P.Key);
		E.bProduced = Row && Row->Produces.Contains(P.Key);
		E.bDemanded = Row && Row->Demands.Contains(P.Key);
		Out.Add(E);
	}
	return Out;
}

int32 UAntilliaEconomy::GetCargoUsed() const
{
	int32 N = 0;
	for (const TPair<FName, int32>& C : Cargo) N += C.Value;
	return N;
}

int32 UAntilliaEconomy::Buy(FName Port, FName Good, int32 Count)
{
	EnsureMarket(Port);
	FStock* S = Markets.Find(Port) ? Markets[Port].Find(Good) : nullptr;
	if (!S) return 0;
	int32 Done = 0;
	float Spent = 0.f;
	// Stueck fuer Stueck, damit der Preis mit jeder Einheit steigt
	for (int32 i = 0; i < Count; ++i)
	{
		if (S->Stock < 1.f || GetCargoUsed() >= CargoCapacity) break;
		const int32 Price = FMath::Max(1, FMath::RoundToInt(UnitPrice(Port, Good) * 1.06f));
		if (Gold < Price) break;
		Gold -= Price;
		Spent += Price;
		S->Stock -= 1.f;
		Cargo.FindOrAdd(Good) += 1;
		++Done;
	}
	if (Done > 0)
	{
		const int32 Have = Cargo.FindRef(Good);
		float& Avg = AvgCost.FindOrAdd(Good);
		Avg = (Avg * (Have - Done) + Spent) / FMath::Max(Have, 1);
		LastTradeText = FString::Printf(TEXT("%d gekauft fuer %d Taler"), Done, FMath::RoundToInt(Spent));
	}
	return Done;
}

int32 UAntilliaEconomy::Sell(FName Port, FName Good, int32 Count)
{
	EnsureMarket(Port);
	FStock* S = Markets.Find(Port) ? Markets[Port].Find(Good) : nullptr;
	int32* Have = Cargo.Find(Good);
	if (!S || !Have) return 0;
	int32 Done = 0;
	float Got = 0.f;
	for (int32 i = 0; i < Count && *Have > 0; ++i)
	{
		const int32 Price = FMath::Max(1, FMath::RoundToInt(UnitPrice(Port, Good) * 0.94f));
		Gold += Price;
		Got += Price;
		S->Stock += 1.f;
		*Have -= 1;
		++Done;
	}
	if (Done > 0)
	{
		const float Cost = AvgCost.FindRef(Good) * Done;
		LastTradeText = FString::Printf(TEXT("%d verkauft fuer %d Taler (Gewinn %+d)"), Done, FMath::RoundToInt(Got), FMath::RoundToInt(Got - Cost));
	}
	if (*Have <= 0) { Cargo.Remove(Good); AvgCost.Remove(Good); }
	return Done;
}

void UAntilliaEconomy::SyncDay(int32 CampaignDay)
{
	if (LastDay < 0) { LastDay = CampaignDay; return; }
	const int32 Days = FMath::Clamp(CampaignDay - LastDay, 0, 60);
	LastDay = CampaignDay;
	// Lager bewegen sich je Tag um 8 % auf ihren Normalstand zu (Ernte, Verbrauch, andere Haendler)
	for (TPair<FName, TMap<FName, FStock>>& M : Markets)
	{
		for (TPair<FName, FStock>& S : M.Value)
		{
			for (int32 d = 0; d < Days; ++d) S.Value.Stock += (S.Value.Target - S.Value.Stock) * 0.08f;
		}
	}
}
