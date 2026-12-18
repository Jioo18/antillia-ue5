#include "AntilliaUpgrades.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	// Bei Leck und Feuer ist weniger besser
	bool Inverse(EUpStat S) { return S == EUpStat::Leak || S == EUpStat::Fire; }

	// Eine CSV-Zeile mit Anfuehrungszeichen zerlegen
	TArray<FString> SplitCsv(const FString& Line)
	{
		TArray<FString> Out;
		FString Cur;
		bool bQ = false;
		for (int32 i = 0; i < Line.Len(); ++i)
		{
			const TCHAR C = Line[i];
			if (C == '"') { if (bQ && i + 1 < Line.Len() && Line[i + 1] == '"') { Cur += '"'; ++i; } else bQ = !bQ; }
			else if (C == ',' && !bQ) { Out.Add(Cur); Cur.Reset(); }
			else Cur += C;
		}
		Out.Add(Cur);
		return Out;
	}
}

void UAntilliaUpgrades::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LoadCsv();
}

void UAntilliaUpgrades::LoadCsv()
{
	FString Text;
	const FString Path = FPaths::ProjectContentDir() / TEXT("Data/DT_Upgrades.csv");
	if (!FFileHelper::LoadFileToString(Text, *Path)) { UE_LOG(LogTemp, Warning, TEXT("[Ausruestung] %s nicht gefunden"), *Path); return; }
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	static const TMap<FString, uint8> Rar = { {TEXT("Common"), 0}, {TEXT("Rare"), 1}, {TEXT("Epic"), 2}, {TEXT("Legendary"), 3} };
	for (int32 l = 1; l < Lines.Num(); ++l)
	{
		const TArray<FString> F = SplitCsv(Lines[l]);
		if (F.Num() < 4 + (int32)EUpStat::Num) continue;
		FUpgradeDef D;
		D.Key = FName(*F[0].TrimStartAndEnd());
		D.Name = F[1]; D.Category = F[2];
		const uint8* R = Rar.Find(F[3].TrimStartAndEnd());
		D.MinRarity = R ? *R : 0;
		for (int32 s = 0; s < (int32)EUpStat::Num; ++s) D.Stat[s] = FCString::Atof(*F[4 + s]);
		if (F.Num() > 4 + (int32)EUpStat::Num) D.Note = F[4 + (int32)EUpStat::Num];
		Order.Add(D.Key);
		Defs.Add(D.Key, D);
	}
	UE_LOG(LogTemp, Display, TEXT("[Ausruestung] %d Verbesserungen geladen"), Defs.Num());
}

FString UAntilliaUpgrades::RarityName(uint8 R)
{
	static const TCHAR* N[] = { TEXT("Gewoehnlich"), TEXT("Selten"), TEXT("Episch"), TEXT("Legendaer") };
	return N[FMath::Min<int32>(R, 3)];
}

FLinearColor UAntilliaUpgrades::RarityColor(uint8 R)
{
	switch (R)
	{
	case 1: return FLinearColor(0.15f, 0.42f, 1.f, 1.f);   // blau
	case 2: return FLinearColor(0.55f, 0.18f, 0.85f, 1.f); // lila
	case 3: return FLinearColor(1.f, 0.62f, 0.08f, 1.f);   // orange-gold
	default: return FLinearColor(0.55f, 0.55f, 0.55f, 1.f); // grau
	}
}

float UAntilliaUpgrades::PosMult(uint8 R) { static const float M[] = { 1.f, 1.6f, 2.3f, 3.2f }; return M[FMath::Min<int32>(R, 3)]; }
float UAntilliaUpgrades::NegMult(uint8 R) { static const float M[] = { 1.f, 0.8f, 0.6f, 0.4f }; return M[FMath::Min<int32>(R, 3)]; }

uint8 UAntilliaUpgrades::RollRarity(float Bonus)
{
	const float X = FMath::FRand();
	const float B = 1.f + Bonus;
	if (X < 0.01f * B) return 3;
	if (X < (0.01f + 0.06f) * B) return 2;
	if (X < (0.01f + 0.06f + 0.25f) * B) return 1;
	return 0;
}

int32 UAntilliaUpgrades::SlotsFor(float HullLengthM, uint8 ShipRarity)
{
	const int32 Base = HullLengthM < 26.f ? 1 : (HullLengthM < 36.f ? 2 : 3);
	return Base + FMath::Min<int32>(ShipRarity, 3);
}

const TCHAR* UAntilliaUpgrades::StatName(EUpStat S)
{
	static const TCHAR* N[] = { TEXT("Fahrt"), TEXT("Hoehe am Wind"), TEXT("Wendigkeit"), TEXT("Rumpf"), TEXT("Panzerung"), TEXT("Leckrate"), TEXT("Reparatur"),
		TEXT("Pumpen"), TEXT("Masten"), TEXT("Segel"), TEXT("Nachladen"), TEXT("Treffsicherheit"), TEXT("Reichweite"), TEXT("Geschuetzwirkung"), TEXT("Mannschaft"),
		TEXT("Entern"), TEXT("Abwehr beim Entern"), TEXT("Moral"), TEXT("Laderaum"), TEXT("Brandgefahr"), TEXT("Ausweichen/Tarnung") };
	return N[FMath::Min<int32>((int32)S, (int32)EUpStat::Num - 1)];
}

float UAntilliaUpgrades::ItemStat(const FShipItem& It, EUpStat S) const
{
	const FUpgradeDef* D = Defs.Find(It.Key);
	if (!D) return 0.f;
	const float V = D->Stat[(int32)S];
	const bool bGood = Inverse(S) ? V < 0.f : V > 0.f;
	return V * (bGood ? PosMult(It.Rarity) : NegMult(It.Rarity));
}

FString UAntilliaUpgrades::ItemName(const FShipItem& It) const
{
	const FUpgradeDef* D = Defs.Find(It.Key);
	return D ? D->Name : It.Key.ToString();
}

void UAntilliaUpgrades::ItemEffects(const FShipItem& It, TArray<FString>& Good, TArray<FString>& Bad) const
{
	for (int32 s = 0; s < (int32)EUpStat::Num; ++s)
	{
		const float V = ItemStat(It, (EUpStat)s);
		if (FMath::IsNearlyZero(V)) continue;
		const bool bGood = Inverse((EUpStat)s) ? V < 0.f : V > 0.f;
		(bGood ? Good : Bad).Add(FString::Printf(TEXT("%+.0f %% %s"), V, StatName((EUpStat)s)));
	}
	if (It.Key == FName(TEXT("fernrohr"))) Good.Add(FString::Printf(TEXT("+%.0f %% Sichtweite"), 15.f * PosMult(It.Rarity)));
}

int32 UAntilliaUpgrades::ItemPrice(const FShipItem& It) const
{
	static const float M[] = { 1.f, 4.f, 15.f, 60.f };
	float Sum = 0.f;
	for (int32 s = 0; s < (int32)EUpStat::Num; ++s)
	{
		const float V = ItemStat(It, (EUpStat)s);
		Sum += Inverse((EUpStat)s) ? -V : V;
	}
	return FMath::RoundToInt((150.f + FMath::Max(0.f, Sum) * 12.f) * M[FMath::Min<int32>(It.Rarity, 3)] / 10.f) * 10;
}

FShipItem UAntilliaUpgrades::RandomItem(uint8 Rarity) const
{
	TArray<FName> Pool;
	for (const FName& K : Order) if (Defs[K].MinRarity <= Rarity) Pool.Add(K);
	FShipItem It;
	if (Pool.Num() == 0) return It;
	It.Key = Pool[FMath::RandRange(0, Pool.Num() - 1)];
	It.Rarity = Rarity;
	return It;
}

TArray<FShipItem> UAntilliaUpgrades::GetShopOffers(FName PortId, int32 Shipyard, int32 Week)
{
	if (ShopWeek.FindRef(PortId) != Week + 1 || !Shops.Contains(PortId))
	{
		// Woechentlich neu: groessere Haefen haben mehr und bessere Ware
		ShopWeek.Add(PortId, Week + 1);
		TArray<FShipItem>& S = Shops.FindOrAdd(PortId);
		S.Reset();
		const int32 N = FMath::Clamp(2 + Shipyard / 3, 2, 6);
		for (int32 i = 0; i < N; ++i)
		{
			const FShipItem It = RandomItem(RollRarity(FMath::Clamp(Shipyard * 0.05f, 0.f, 0.6f)));
			if (!It.Key.IsNone() && !S.Contains(It)) S.Add(It);
		}
	}
	return Shops.FindRef(PortId);
}

void UAntilliaUpgrades::RemoveShopOffer(FName PortId, int32 Week, const FShipItem& It)
{
	if (TArray<FShipItem>* S = Shops.Find(PortId)) S->RemoveSingle(It);
}

FLinearColor UAntilliaUpgrades::RarityInk(uint8 R)
{
	switch (R)
	{
	case 1: return FLinearColor(0.008f, 0.05f, 0.36f, 1.f);  // blau
	case 2: return FLinearColor(0.17f, 0.01f, 0.30f, 1.f);   // lila
	case 3: return FLinearColor(0.42f, 0.13f, 0.0f, 1.f);    // orange-gold
	default: return FLinearColor(0.05f, 0.04f, 0.03f, 1.f);  // grau
	}
}
