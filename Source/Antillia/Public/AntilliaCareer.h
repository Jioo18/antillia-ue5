// Laufbahn des Spielers und Diplomatie: wer mit wem im Krieg liegt, wer auf wen schiesst.
// - Freier Haendler: friedlich, nur Piraten greifen an. Wer neutrale Schiffe beschiesst, wird von deren Nation gejagt.
// - Freibeuter: Kaperbrief einer Nation; deren Feinde sind legitime Prisen, ihre Haefen kaufen die Prisen.
// - Pirat: alle Nationen sind Feinde, nur Piratennester und Freihaefen handeln noch.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "AntilliaTypes.h"
#include "AntilliaSave.h"
#include "AntilliaCareer.generated.h"

class AAntilliaShip;
class UTexture2D;

UCLASS()
class ANTILLIA_API UAntilliaCareer : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadWrite, Category = "Antillia|Laufbahn") ECareer Career = ECareer::Trader;
	/** Heimatnation des Spielers (Flagge als Haendler) bzw. Nation des Kaperbriefs */
	UPROPERTY(BlueprintReadWrite, Category = "Antillia|Laufbahn") FName PlayerNation = TEXT("ENG");
	/** Nationen, die den Spieler jagen (weil er ihre Schiffe angegriffen hat) */
	UPROPERTY(BlueprintReadOnly, Category = "Antillia|Laufbahn") TSet<FName> Wanted;
	UPROPERTY(BlueprintReadOnly, Category = "Antillia|Laufbahn") int32 Prizes = 0;

	/** Kriegszustand zwischen zwei Nationen (Grundeinstellung: England gegen Spanien und Frankreich, USA gegen England) */
	UFUNCTION(BlueprintPure, Category = "Antillia|Laufbahn") static bool AtWar(FName A, FName B);
	/** Flagge, unter der der Spieler segelt */
	UFUNCTION(BlueprintPure, Category = "Antillia|Laufbahn") FName GetPlayerFlag() const;
	UFUNCTION(BlueprintPure, Category = "Antillia|Laufbahn") FText GetCareerText() const;
	/** Darf der Spieler in diesem Hafen handeln? */
	UFUNCTION(BlueprintPure, Category = "Antillia|Laufbahn") bool IsPortOpen(FName PortNation, bool bPirateHaven, bool bFreePort) const;
	/** Spieler hat ein Schiff dieser Nation beschossen */
	void OnPlayerAttacked(FName VictimNation);

	/** Feindschaft zweier Schiffe (Testgefecht mit Teams, Spieler-Laufbahn, Kriege der Nationen) */
	static bool AreHostile(const AAntilliaShip* A, const AAntilliaShip* B);
	/** Deutscher Name einer Nation (ENG -> England) */
	static FString NationName(FName Code);

	// Eigene Flagge (Flaggen-Designer, Taste J im Hafen): Grundfarbe, Teilung, Zweitfarbe, Symbol, Symbolfarbe, Verwendung
	UPROPERTY() TArray<uint8> FlagDesign;
	static constexpr int32 FlagFields = 6;
	static int32 FlagNumValues(int32 Field);
	static FString FlagFieldName(int32 Field);
	static FString FlagValueName(int32 Field, int32 V);
	/** Verwendung: als Piratenflagge statt des Totenkopfs der Bruderschaft */
	bool UseFlagAsPirate() const { return FlagDesign.Num() == FlagFields && (FlagDesign[5] == 0 || FlagDesign[5] == 2); }
	/** Verwendung: als Hausflagge (Wimpel am Grossmast) */
	bool UseFlagAsHouse() const { return FlagDesign.Num() == FlagFields && (FlagDesign[5] == 1 || FlagDesign[5] == 2); }
	UTexture2D* GetCustomFlagTexture();
	UTexture2D* GetCustomPennantTexture();
	/** Texturen neu zeichnen (nach einer Aenderung) */
	void InvalidateFlag() { FlagTex = nullptr; PennantTex = nullptr; }
	/** Flagge in Pixel zeichnen (sRGB), auch fuer Vorschau und Test */
	static void RenderFlag(const TArray<uint8>& Design, bool bPennant, int32 W, int32 H, TArray<FColor>& Out);
	// Mannschaft der Flotte (Schiffsbuch): Abrechnung je Spieltag
	UPROPERTY() int32 CrewLastDay = -1;
	UPROPERTY() int32 UnpaidDays = 0;
	UPROPERTY() int32 PrizeCrewAway = 0;
	/** Offene Heuer (Taler, auch Rueckstand) und angebrochene Tonnen Proviant/Wasser */
	UPROPERTY() float WageAcc = 0.f;
	float FoodAcc = 0.f, WaterAcc = 0.f;
	bool bHungry = false, bThirsty = false;
	/** Angebot zum Anheuern je Hafen (erholt sich Tag fuer Tag) */
	TMap<FName, float> HiredSailors, HiredMarines, HiredVeterans, HiredOfficers;
	/** Letzte Nachricht aus dem Schiffsbuch */
	FString CrewNews;

	// Heimathafen: Lagerhaus und Liegeplatz (bis zu 3 Schiffe)
	UPROPERTY() FName HomePort;
	/** Name des Kapitaens (Titelbildschirm) */
	UPROPERTY() FString CaptainName;
	UPROPERTY() TMap<FName, int32> Warehouse;
	UPROPERTY() TArray<FAntilliaSavedShip> Docked;
private:
	UPROPERTY(Transient) TObjectPtr<UTexture2D> FlagTex;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> PennantTex;
};
