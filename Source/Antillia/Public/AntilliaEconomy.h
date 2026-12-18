// Handel: Lager und Preise je Hafen und Ware, Kasse und Ladung des Spielers.
// Preise folgen Angebot und Nachfrage: was ein Hafen erzeugt, ist billig und reichlich, was er braucht, teuer.
// Kauft der Spieler viel, steigt der Preis; verkauft er viel, faellt er. Die Lager erholen sich Tag fuer Tag.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "AntilliaEconomy.generated.h"

class UDataTable;

USTRUCT(BlueprintType)
struct FPortMarketEntry
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FName Good;
	UPROPERTY(BlueprintReadOnly) FText Name;
	UPROPERTY(BlueprintReadOnly) int32 Stock = 0;
	UPROPERTY(BlueprintReadOnly) int32 BuyPrice = 0;   // was der Spieler zahlt
	UPROPERTY(BlueprintReadOnly) int32 SellPrice = 0;  // was der Spieler bekommt
	UPROPERTY(BlueprintReadOnly) int32 OnBoard = 0;
	UPROPERTY(BlueprintReadOnly) bool bProduced = false;
	UPROPERTY(BlueprintReadOnly) bool bDemanded = false;
};

/** Bauauftrag in einer Werft: bezahlt, laeuft am ReadyDay (Feldzugstag) vom Stapel */
USTRUCT()
struct FAntilliaYardOrder
{
	GENERATED_BODY()
	UPROPERTY() FName Port;
	UPROPERTY() FName Design;
	UPROPERTY() FName Frame;
	UPROPERTY() FName Plank;
	UPROPERTY() FString Name;
	UPROPERTY() int32 Price = 0;
	UPROPERTY() int32 OrderDay = 0;
	UPROPERTY() int32 ReadyDay = 0;
	UPROPERTY() bool bFlagship = false;
};

UCLASS()
class ANTILLIA_API UAntilliaEconomy : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** Marktliste eines Hafens */
	UFUNCTION(BlueprintCallable, Category = "Antillia|Handel") TArray<FPortMarketEntry> GetMarket(FName Port);
	/** Kaufen/Verkaufen; gibt die tatsaechlich gehandelte Menge zurueck */
	UFUNCTION(BlueprintCallable, Category = "Antillia|Handel") int32 Buy(FName Port, FName Good, int32 Count);
	UFUNCTION(BlueprintCallable, Category = "Antillia|Handel") int32 Sell(FName Port, FName Good, int32 Count);
	/** Tage vergehen lassen (vom Kalender): Lager gleichen sich aus */
	UFUNCTION(BlueprintCallable, Category = "Antillia|Handel") void SyncDay(int32 CampaignDay);

	UFUNCTION(BlueprintPure, Category = "Antillia|Handel") int32 GetCargoUsed() const;

	/** Spielstand */
	void ExportState(class UAntilliaSaveGame* S) const;
	void ImportState(const class UAntilliaSaveGame* S);

	UPROPERTY(BlueprintReadWrite, Category = "Antillia|Handel") int32 Gold = 2500;
	UPROPERTY(BlueprintReadWrite, Category = "Antillia|Handel") int32 CargoCapacity = 90;
	UPROPERTY(BlueprintReadOnly, Category = "Antillia|Handel") TMap<FName, int32> Cargo;
	/** Laderaum je Schiff: Stand der Ladung beim letzten Abgleich mit den Schiffen (AAntilliaShip::SyncHolds) */
	TMap<FName, int32> CargoSnap;
	bool bCargoSynced = false;
	/** Bauauftraege in den Werften */
	UPROPERTY() TArray<FAntilliaYardOrder> YardOrders;
	/** Schiff fuer Kauf und Verkauf (Platz in der Flotte) */
	int32 TradeShip = 0;
	/** Gewinn des letzten Verkaufs (fuer die Anzeige) */
	UPROPERTY(BlueprintReadOnly, Category = "Antillia|Handel") FString LastTradeText;

private:
	struct FStock { float Stock = 0.f; float Target = 0.f; };
	TMap<FName, TMap<FName, FStock>> Markets;
	/** Mittlerer Einkaufspreis der Ladung, fuer Gewinnanzeige */
	TMap<FName, float> AvgCost;
	UPROPERTY() TObjectPtr<UDataTable> Goods;
	UPROPERTY() TObjectPtr<UDataTable> Ports;
	int32 LastDay = -1;

	void EnsureMarket(FName Port);
	float UnitPrice(FName Port, FName Good) const;
};
