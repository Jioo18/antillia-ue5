// Segelschiff als steuerbarer Pawn.
// Bewegung ist bewusst kinematisch (wie im Prototyp): Wind und Segelstellung bestimmen die Fahrt,
// das Ruder die Drehung. Seegang und Kraengung werden prozedural animiert, das UE5-Wasser ist die Optik.
// Fuer ein konkretes Schiff einen Blueprint davon ableiten und das Modell in "HullMesh" setzen.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "AntilliaTypes.h"
#include "AntilliaShip.generated.h"

class UBoxComponent;
class USceneComponent;
class UStaticMeshComponent;
class USpringArmComponent;
class UCameraComponent;
class UDataTable;
class UAntilliaShipGenerator;

UCLASS()
class ANTILLIA_API AAntilliaShip : public APawn
{
	GENERATED_BODY()

public:
	AAntilliaShip();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	// --- Komponenten ---
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schiff") TObjectPtr<UBoxComponent> Collision;
	/** Traeger fuer Seegang/Kraengung, damit die Kollisionsbox aufrecht bleibt */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schiff") TObjectPtr<USceneComponent> MotionRoot;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schiff") TObjectPtr<UStaticMeshComponent> HullMesh;
	/** Schiffswerft im Code: baut das Schiff aus seinen echten Massen, wenn kein Modell gesetzt ist */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schiff") TObjectPtr<UAntilliaShipGenerator> Generator;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schiff") TObjectPtr<USpringArmComponent> CameraBoom;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schiff") TObjectPtr<UCameraComponent> Camera;

	// --- Daten ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Schiff") TObjectPtr<UDataTable> ShipTable;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Schiff") TObjectPtr<UDataTable> WoodTable;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Schiff") FName ShipClass = TEXT("schooner");
	/** Historische Schiffe (DT_ShipDesigns) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Schiff") TObjectPtr<UDataTable> DesignTable;
	/** z. B. victory, santisima, constitution. Leer = nur Schiffsklasse */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Schiff") FName ShipDesign;
	/** Immer die Werft im Code nutzen, auch wenn die Klasse ein fertiges Modell hat */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Schiff") bool bAlwaysGenerate = false;
	/** Nation fuer Anstrich (ENG, ESP, FRA, NED, DAN, SWE, USA, PIR) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Schiff") FName Nation = TEXT("ENG");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Schiff") int32 Launched = 1780;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Schiff") FName FrameWood = TEXT("cedar");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Schiff") FName PlankWood = TEXT("cedar");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Schiff") FText ShipName = NSLOCTEXT("Antillia", "DefaultShip", "Fortuna");

	/** Modell ist in Zentimetern und zeigt mit dem Bug nach +X. Sonst hier korrigieren. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Schiff") FTransform MeshOffset;

	// --- Zustand ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Fahrt") ESailSetting Sails = ESailSetting::Battle;
	/** -1 (Backbord) .. +1 (Steuerbord) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Fahrt") float Rudder = 0.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Fahrt") float SpeedKnots = 0.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Fahrt") float Heel = 0.f;
	/** Rumpf-Trefferpunkte und Werte aus Klasse + Hoelzern */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Werte") float MaxHull = 1000.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Werte") float HullPoints = 1000.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Werte") float ArmorValue = 60.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Werte") float MaxSpeedKnots = 10.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Werte") float TurnRateDeg = 6.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Werte") bool bForeAftRig = true;

	/** Vor Anker: Segel werden gezeigt, das Schiff faehrt aber nicht (Schaustueck, Hafen) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Fahrt") bool bAnchored = false;
	/** Hoehe des Meeresspiegels in der Karte (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Fahrt") float SeaLevel = 0.f;
	/** Staerke des Seegangs (1 = normal) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Fahrt") float SwellScale = 1.f;
	/** Zeigt Fahrt, Wind und Datum oben links an */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Fahrt") bool bShowDebugHud = true;

	/** Segelleistung beim aktuellen Kurs (0..1) */
	UFUNCTION(BlueprintPure, Category = "Antillia|Fahrt") float GetPointOfSailFactor() const;
	/** "am Wind", "halber Wind", "raumschots", "vor dem Wind" ... */
	UFUNCTION(BlueprintPure, Category = "Antillia|Fahrt") FText GetPointOfSailName() const;
	UFUNCTION(BlueprintCallable, Category = "Antillia|Fahrt") void ApplyClassStats();

private:
	float RelativeWindDeg() const;
	/** Tastatur und Maus direkt abfragen, damit keine Input-Assets noetig sind */
	void HandleInput(float DeltaSeconds);
	void SetTimeScale(float Scale);
	void DrawDebugHud() const;

	float RudderInput = 0.f;
	float TimeScaleCache = 1.f;
	float SwellTime = 0.f;
	float YawRate = 0.f;
};
