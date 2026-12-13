// Antillia - War in the Caribbean
// Datenstrukturen fuer die DataTables in Content/Data (aus dem Browser-Prototyp uebernommen).

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "AntilliaTypes.generated.h"

class UStaticMesh;

UENUM(BlueprintType)
enum class ESailSetting : uint8
{
	Furled    UMETA(DisplayName = "Gerefft"),
	Battle    UMETA(DisplayName = "Gefechtssegel"),
	Full      UMETA(DisplayName = "Volle Segel")
};

/** Munitionsarten */
UENUM(BlueprintType)
enum class EAmmoType : uint8
{
	Round   UMETA(DisplayName = "Rundkugel"),
	Chain   UMETA(DisplayName = "Kettenkugel"),
	Grape   UMETA(DisplayName = "Kartaetsche"),
	Double  UMETA(DisplayName = "Doppelkugel")
};

UENUM(BlueprintType)
enum class ECareer : uint8
{
	Trader     UMETA(DisplayName = "Freier Haendler"),
	Privateer  UMETA(DisplayName = "Freibeuter"),
	Pirate     UMETA(DisplayName = "Pirat")
};

/** Handelsware (DT_Goods.csv) */
USTRUCT(BlueprintType)
struct FGoodRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 BasePrice = 0;
};

/** Bauholz fuer Spanten und Beplankung (DT_Woods.csv) */
USTRUCT(BlueprintType)
struct FWoodRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float HullMul = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float ArmorMul = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float SpeedMul = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float TurnMul = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float CostMul = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float CrewMul = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FText Note;
};

/** Schiffsklasse (DT_Ships.csv). Masse in Metern, Geschwindigkeit in Knoten. */
USTRUCT(BlueprintType)
struct FShipClassRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float Length = 30.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float Beam = 8.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float Draft = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Guns = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Caliber = 6;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Crew = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Cargo = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Hull = 1000;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Armor = 60;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float SpeedKn = 10.f;
	/** Wendigkeit in Grad pro Sekunde bei voller Fahrt */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float TurnRate = 6.f;
	/** square, gaff, lateen, brigantine, galleon */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Rig;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Masts = 3;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Decks = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Price = 0;
	/** Schiffsmodell, im Editor zuweisen (siehe Docs/Assets.md) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TSoftObjectPtr<UStaticMesh> Mesh;
};

/** Historisches Schiff (DT_ShipDesigns.csv): echte Masse, gehoert zu einer Schiffsklasse fuer Fahrwerte */
USTRUCT(BlueprintType)
struct FShipDesignRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) FText DisplayName;
	/** Zeile in DT_Ships (Fahrwerte, Takelung, Decks) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName ShipClass;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Nation;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Launched = 1750;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Guns = 0;
	/** Laenge Batteriedeck und Breite in Metern */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float Length = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float Beam = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Crew = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FText Note;
};

/** Hafen (DT_Ports.csv). Lon/Lat in Grad. */
USTRUCT(BlueprintType)
struct FPortRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float Lon = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float Lat = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Nation;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> Produces;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> Demands;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> Woods;
	/** Werftgroesse: groesste baubare Schiffsklasse (Index in DT_Ships) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Shipyard = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) bool PirateHaven = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) bool FreePort = false;
};

/** Nation (DT_Nations.csv) */
USTRUCT(BlueprintType)
struct FNationRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FText Adjective;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString ColorHex;
};

/** Hilfsfunktionen, die die Regeln des Prototyps abbilden. */
namespace AntilliaRules
{
	/** Segelleistung (0..1) abhaengig vom Winkel zwischen Kurs und Windrichtung (Grad, 0 = direkt gegen den Wind). */
	inline float Polar(float RelDeg, bool bForeAft)
	{
		static const float A[8]  = { 0, 30, 45, 60, 90, 120, 150, 180 };
		static const float SQ[8] = { .05f, .08f, .32f, .62f, .9f, 1.f, .96f, .86f };
		static const float FA[8] = { .05f, .2f, .62f, .86f, 1.f, .94f, .8f, .7f };
		const float* T = bForeAft ? FA : SQ;
		const float X = FMath::Clamp(FMath::Abs(RelDeg), 0.f, 180.f);
		for (int32 i = 1; i < 8; ++i)
		{
			if (X <= A[i])
			{
				return FMath::Lerp(T[i - 1], T[i], (X - A[i - 1]) / (A[i] - A[i - 1]));
			}
		}
		return T[7];
	}

	/** Weltposition (cm) aus Laengen-/Breitengrad. 1 Grad = 40 km Spielmassstab wie im Prototyp, skaliert. */
	inline FVector2D GeoToWorld(float Lon, float Lat, float CmPerDegree = 400000.f)
	{
		return FVector2D((Lon + 78.5f) * CmPerDegree, (19.f - Lat) * CmPerDegree);
	}
}
