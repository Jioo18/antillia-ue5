// Seltenheit und Schiffsverbesserungen.
// - Vier Stufen fuer Schiffe und Teile: Gewoehnlich (grau), Selten (blau), Episch (lila), Legendaer (orange-gold).
// - Teile kommen aus Content/Data/DT_Upgrades.csv (Werte in Prozent auf Stufe Gewoehnlich). Je Stufe werden Vorteile
//   staerker (x1,0/1,6/2,3/3,2) und Nachteile schwaecher (x1,0/0,8/0,6/0,4). Ein Teil gibt es erst ab seiner MinRarity.
// - Ein Schiff hat Plaetze nach Groesse (1 bis 3) plus 0-3 nach seiner eigenen Stufe; jedes Teil hoechstens einmal.
// - Das Subsystem haelt die Teiletabelle, das Lager der Flotte und die Angebote der Haendler (woechentlich neu).
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "AntilliaUpgrades.generated.h"

/** Werte eines Teils in der Reihenfolge der CSV-Spalten */
UENUM()
enum class EUpStat : uint8 { Speed, Upwind, Turn, Hull, Armor, Leak, Repair, Pump, Mast, Sail, Reload, Accuracy, Range, GunDamage, Crew, Boarding, BoardDef, Morale, Cargo, Fire, Evasion, Num };

USTRUCT()
struct FShipItem
{
	GENERATED_BODY()
	UPROPERTY() FName Key;
	UPROPERTY() uint8 Rarity = 0;
	bool operator==(const FShipItem& O) const { return Key == O.Key && Rarity == O.Rarity; }
};

struct FUpgradeDef
{
	FName Key;
	FString Name, Category, Note;
	uint8 MinRarity = 0;
	float Stat[(int32)EUpStat::Num] = {};
};

/** Gesammelte Wirkung von Schiffsstufe und eingebauten Teilen: Faktoren (1 = unveraendert) bzw. Prozent */
struct FShipMods
{
	float Speed = 1.f, Turn = 1.f, Hull = 1.f, Armor = 1.f, Leak = 1.f, Repair = 1.f, Pump = 1.f, Mast = 1.f, Sail = 1.f;
	float Reload = 1.f, Accuracy = 1.f, Range = 1.f, GunDamage = 1.f, Crew = 1.f, Boarding = 1.f, BoardDef = 1.f, Morale = 1.f, Cargo = 1.f, Fire = 1.f;
	float UpwindDeg = 0.f;   // Grad besser am Wind
	float Evasion = 0.f;     // Prozent: Ausweichen und schwerer zu sichten
	float Sight = 1.f;       // Sichtweite (Fernrohr)
};

UCLASS()
class ANTILLIA_API UAntilliaUpgrades : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	static FString RarityName(uint8 R);
	static FLinearColor RarityColor(uint8 R);
	/** Dunkle Schriftfarbe der Seltenheit (lesbar auf Pergament) */
	static FLinearColor RarityInk(uint8 R);
	static float PosMult(uint8 R);
	static float NegMult(uint8 R);
	/** Stufe auswuerfeln: meist gewoehnlich, selten ~25 %, episch ~6 %, legendaer ~1 % (Bonus: groessere Werft/Hafen) */
	static uint8 RollRarity(float Bonus = 0.f);
	/** Plaetze: Kutter/Schoner 1, Brigg/Korvette 2, Fregatte und groesser 3, plus Stufe */
	static int32 SlotsFor(float HullLengthM, uint8 ShipRarity);
	static const TCHAR* StatName(EUpStat S);

	const FUpgradeDef* Find(FName Key) const { return Defs.Find(Key); }
	const TMap<FName, FUpgradeDef>& GetDefs() const { return Defs; }
	/** Wert eines Teils auf seiner Stufe (Prozent) */
	float ItemStat(const FShipItem& It, EUpStat S) const;
	FString ItemName(const FShipItem& It) const;
	/** Beschreibung der Wirkungen, z. B. "+6 % Fahrt  -3 % Wendigkeit"; Vorteile/Nachteile getrennt */
	void ItemEffects(const FShipItem& It, TArray<FString>& Good, TArray<FString>& Bad) const;
	int32 ItemPrice(const FShipItem& It) const;
	/** Zufaelliges Teil einer Stufe (nur Teile mit MinRarity <= Stufe) */
	FShipItem RandomItem(uint8 Rarity) const;

	/** Lager der Flotte (ausgebaute oder erbeutete Teile) */
	UPROPERTY() TArray<FShipItem> Inventory;
	/** Angebote der Haendler je Hafen und Woche */
	TArray<FShipItem> GetShopOffers(FName PortId, int32 Shipyard, int32 Week);
	void RemoveShopOffer(FName PortId, int32 Week, const FShipItem& It);

private:
	TMap<FName, FUpgradeDef> Defs;
	TArray<FName> Order;
	TMap<FName, TArray<FShipItem>> Shops;
	TMap<FName, int32> ShopWeek;
	void LoadCsv();
};
