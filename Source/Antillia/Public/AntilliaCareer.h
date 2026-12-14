// Laufbahn des Spielers und Diplomatie: wer mit wem im Krieg liegt, wer auf wen schiesst.
// - Freier Haendler: friedlich, nur Piraten greifen an. Wer neutrale Schiffe beschiesst, wird von deren Nation gejagt.
// - Freibeuter: Kaperbrief einer Nation; deren Feinde sind legitime Prisen, ihre Haefen kaufen die Prisen.
// - Pirat: alle Nationen sind Feinde, nur Piratennester und Freihaefen handeln noch.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "AntilliaTypes.h"
#include "AntilliaCareer.generated.h"

class AAntilliaShip;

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
};
