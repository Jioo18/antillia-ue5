// Weltkarte und Gefecht.
// Auf der Weltkarte (Karibik von oben bis nah am Schiff) wird gesegelt, gehandelt und begegnet - nicht geschossen.
// Kommt eine fremde Flotte nahe, entscheidet der Spieler: angreifen, ausweichen oder vorbeisegeln.
// "Angreifen" laedt dieselbe Gegend als eigene Gefechtskarte (Kueste, Wind, Tageszeit, Wetter wie auf der Weltkarte):
// nur die beteiligten Schiffe, Kanonen frei, Linien-KI, Entern, Prisen. Danach geht es mit allen Folgen zurueck.
// Der Zustand haengt in diesem GameInstance-Subsystem und im Spielstand (die Flotte wird vor dem Gefecht gespeichert
// und nach dem Gefecht mit Schaeden, Verlusten und Prisen zurueckgeschrieben).
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "AntilliaSave.h"
#include "AntilliaBattle.generated.h"

UENUM()
enum class EBattleEnd : uint8 { None, Victory, Escaped, EnemyFled, Defeat };

UCLASS()
class ANTILLIA_API UAntilliaBattle : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	/** Laeuft gerade ein geladenes Gefecht? */
	UPROPERTY() bool bActive = false;
	/** Nach dem Gefecht: beim Laden der Weltkarte den Spielstand uebernehmen */
	UPROPERTY() bool bReturning = false;
	/** Ort der Begegnung (Weltkoordinaten) und Richtung, aus der der Gegner kam (Grad) */
	UPROPERTY() FVector2D Center = FVector2D::ZeroVector;
	UPROPERTY() float EnemyBearing = 0.f;
	/** Gegner: Schiffe mit Zustand, Nation und Rolle */
	UPROPERTY() TArray<FAntilliaSavedShip> Enemies;
	UPROPERTY() TArray<FName> EnemyNations;
	UPROPERTY() TArray<FName> EnemyRoles;
	UPROPERTY() FString EnemyText;
	/** Ergebnis fuer den Abschlussbericht */
	UPROPERTY() EBattleEnd End = EBattleEnd::None;
	UPROPERTY() FString Report;
	int32 Gold0 = 0, Prizes0 = 0, Crew0 = 0, Ships0 = 0;
	/** Gegner, die nach dem Gefecht auf der Weltkarte eine Weile Ruhe geben (Name) */
	TMap<FString, double> Spared;

	/** Name der Karte, auf der Weltkarte und Gefecht spielen */
	UPROPERTY() FString WorldMap = TEXT("/Game/Maps/Karibik");
};
