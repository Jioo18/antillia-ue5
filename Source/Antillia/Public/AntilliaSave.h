// Spielstand (Slot "Antillia"): Zeit, Wind, Kasse, Ladung, Maerkte, Laufbahn und die eigene Flotte mit Schaeden
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "AntilliaUpgrades.h"
#include "AntilliaEconomy.h"
#include "AntilliaSave.generated.h"

USTRUCT()
struct FAntilliaSavedStock
{
	GENERATED_BODY()
	UPROPERTY() FName Port;
	UPROPERTY() FName Good;
	UPROPERTY() float Stock = 0.f;
	UPROPERTY() float Target = 0.f;
};

USTRUCT()
struct FAntilliaSavedShip
{
	GENERATED_BODY()
	UPROPERTY() FName Design;
	UPROPERTY() FName ShipClass;
	UPROPERTY() FString Name;
	UPROPERTY() FName FrameWood;
	UPROPERTY() FName PlankWood;
	UPROPERTY() int32 FleetIndex = 0;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() float Yaw = 0.f;
	UPROPERTY() uint8 Sails = 0;
	UPROPERTY() bool bAnchored = false;
	// Schaeden und Mannschaft
	UPROPERTY() TArray<float> HullSections;
	UPROPERTY() TArray<float> MastHealth;
	UPROPERTY() float SailHealth = 1.f;
	UPROPERTY() float Rudder = 1.f;
	// Schaeden ueber das Gefecht hinaus: Mast-Stumpf (Anteil der Hoehe, >1 = ganz), Notmasten, Kanonen je Seite (-1 = alter Spielstand)
	UPROPERTY() TArray<float> MastStand;
	UPROPERTY() TArray<uint8> JuryMast;
	UPROPERTY() uint8 Rarity = 0;
	UPROPERTY() TArray<FShipItem> Items;
	UPROPERTY() TMap<FName, int32> Hold;
	UPROPERTY() int32 GunsPort = -1;
	UPROPERTY() int32 GunsStarboard = -1;
	UPROPERTY() int32 Crew = 0;
	UPROPERTY() float Morale = 100.f;
	UPROPERTY() float Water = 0.f;
	UPROPERTY() float TowFatigue = 0.f;
	// Mannschaft im Einzelnen (Schiffsbuch); Officers < 0 = alter Spielstand, nach Klasse setzen
	UPROPERTY() int32 Marines = 0;
	UPROPERTY() int32 Officers = -1;
	UPROPERTY() int32 Wounded = 0;
	UPROPERTY() float Drill = 50.f;
	UPROPERTY() float MoraleCap = 100.f;
	// Lackierung aus der Werft (leer = Anstrich der Nation)
	UPROPERTY() TArray<int32> Paint;
};

UCLASS()
class ANTILLIA_API UAntilliaSaveGame : public USaveGame
{
	GENERATED_BODY()
public:
	static constexpr const TCHAR* SlotName = TEXT("Antillia");

	UPROPERTY() int32 Version = 1;
	UPROPERTY() FString SavedAt;
	UPROPERTY() FString Reason;
	UPROPERTY() FString Map;

	// Zeit
	UPROPERTY() float Hour = 14.f;
	UPROPERTY() int32 Day = 1;
	UPROPERTY() int32 Month = 3;
	UPROPERTY() int32 Year = 1715;
	UPROPERTY() int32 CampaignDay = 0;
	// Wind
	UPROPERTY() float WindFromDeg = 70.f;
	UPROPERTY() float WindKnots = 14.f;
	// Handel
	UPROPERTY() int32 Gold = 0;
	UPROPERTY() TMap<FName, int32> Cargo;
	UPROPERTY() TMap<FName, float> AvgCost;
	UPROPERTY() TArray<FAntilliaSavedStock> Markets;
	UPROPERTY() int32 MarketDay = -1;
	// Bauauftraege der Werften
	UPROPERTY() TArray<FAntilliaYardOrder> YardOrders;
	// Laufbahn
	UPROPERTY() uint8 Career = 0;
	UPROPERTY() FName PlayerNation;
	UPROPERTY() TArray<FName> Wanted;
	UPROPERTY() int32 Prizes = 0;
	// Eigene Flagge
	UPROPERTY() TArray<uint8> FlagDesign;
	// Mannschaft der Flotte
	UPROPERTY() int32 CrewLastDay = -1;
	UPROPERTY() int32 UnpaidDays = 0;
	UPROPERTY() int32 PrizeCrewAway = 0;
	UPROPERTY() float WageAcc = 0.f;
	// Heimathafen: Lagerhaus und abgelegte Schiffe
	UPROPERTY() FName HomePort;
	UPROPERTY() FString CaptainName;
	UPROPERTY() TMap<FName, int32> Warehouse;
	UPROPERTY() TArray<FShipItem> Inventory;
	UPROPERTY() TArray<FAntilliaSavedShip> Docked;
	// Flotte: Eintrag 0 ist das Flaggschiff
	UPROPERTY() TArray<FAntilliaSavedShip> Fleet;
	// Kurs des Rudergaengers (Ziel auf der Seekarte)
	UPROPERTY() bool bHasCourse = false;
	UPROPERTY() FVector2D CourseTarget = FVector2D::ZeroVector;
};

class AAntilliaShip;
/** Zustand eines Schiffs in einen Spielstand-Eintrag schreiben bzw. auf ein gebautes Schiff anwenden (Laden, Liegeplatz, Werft) */
ANTILLIA_API void AntilliaSaveShip(const AAntilliaShip* S, FAntilliaSavedShip& O);
ANTILLIA_API void AntilliaApplyShipDamage(AAntilliaShip* S, const FAntilliaSavedShip& O);
