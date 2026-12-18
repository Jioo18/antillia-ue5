// Schadensmodell eines Segelschiffs: Rumpfabschnitte, Lecks und Wasser im Raum, Pumpen,
// Masten, Segel, Ruder, Kanonen je Seite, Besatzung, Moral, Feuer und Pulverkammer.
// Liefert Tiefgang, Schlagseite und Trimm fuer realistisches Sinken.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AntilliaTypes.h"
#include "AntilliaShipDamage.generated.h"

class UAntilliaShipGenerator;
class AActor;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnShipEvent, AActor*, Ship);

UCLASS(ClassGroup = (Antillia), meta = (BlueprintSpawnableComponent))
class ANTILLIA_API UAntilliaShipDamage : public UActorComponent
{
	GENERATED_BODY()

public:
	UAntilliaShipDamage();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Werte setzen (aus Schiffsklasse und Entwurf). Masse in Metern. */
	void Setup(float InMaxHull, float InArmor, int32 InCrew, int32 InGunsPerSide, float LengthM, float BeamM, float DraftM, float DeckHeightCm, UAntilliaShipGenerator* InGenerator);

	/**
	 * Treffer einer Kugel.
	 * @param LocalPoint  Einschlag im Schiffskoordinatensystem (cm, Bug +X, Steuerbord +Y, Wasserlinie Z=0)
	 * @param LocalDir    Flugrichtung der Kugel im Schiffssystem
	 * @param Pounds      Kugelgewicht in Pfund
	 * @param Speed       Geschwindigkeit beim Einschlag (cm/s)
	 */
	UFUNCTION(BlueprintCallable, Category = "Antillia|Schaden") void ApplyHit(FVector LocalPoint, FVector LocalDir, float Pounds, float Speed, EAmmoType Ammo);

	// --- Zustand (fuer Anzeige und KI) ---
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schaden") float MaxHull = 1000.f;
	/** Rumpfabschnitte: 0-2 Backbord (Bug, Mitte, Heck), 3-5 Steuerbord */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schaden") TArray<float> HullSections;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schaden") float Armor = 60.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schaden") float Sails = 1.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schaden") TArray<float> MastHealth;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schaden") float Rudder = 1.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schaden") int32 Crew = 100;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schaden") int32 MaxCrew = 100;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schaden") float Morale = 100.f;
	// Mannschaft im Einzelnen (Teil von Crew): Marinesoldaten und Offiziere; Verwundete zaehlen nicht zu Crew
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Mannschaft") int32 Marines = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Mannschaft") int32 Officers = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Mannschaft") int32 Wounded = 0;
	/** Ausbildung 0..100: Geschuetzdrill, Segelmanoever, Entern */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Mannschaft") float Drill = 50.f;
	/** Stimmung an Bord (Heuer, Proviant, Wasser): die Gefechtsmoral erholt sich nur bis hierhin */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Mannschaft") float MoraleCap = 100.f;
	/** Faktor fuer Wenden und Manoever (Ausbildung, genug Haende an den Brassen) */
	float GetHandlingFactor() const;
	/** Faktor fuer die Kampfkraft beim Entern (Ausbildung) */
	float GetDrillCombatFactor() const { return 0.85f + 0.3f * FMath::Clamp(Drill, 0.f, 100.f) / 100.f; }
	/** Ausbildung steigt (Gefecht, Seezeit), hoechstens bis 100 */
	void AddDrill(float D) { Drill = FMath::Clamp(Drill + D, 0.f, 100.f); }
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schaden") int32 GunsPort = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schaden") int32 GunsStarboard = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schaden") int32 GunsPerSide = 0;
	/** Wasser im Raum (Tonnen) und Zufluss durch Lecks (Tonnen pro Minute) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schaden") float Water = 0.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schaden") float LeakRate = 0.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schaden") float Fire = 0.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schaden") bool bSinking = false;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schaden") bool bStruck = false;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schaden") bool bExploded = false;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schaden") int32 Casualties = 0;

	UPROPERTY(BlueprintAssignable, Category = "Antillia|Schaden") FOnShipEvent OnStruck;
	UPROPERTY(BlueprintAssignable, Category = "Antillia|Schaden") FOnShipEvent OnSunk;
	UPROPERTY(BlueprintAssignable, Category = "Antillia|Schaden") FOnShipEvent OnExploded;

	// --- Auswirkungen ---
	UFUNCTION(BlueprintPure, Category = "Antillia|Schaden") float GetHullFraction() const;
	UFUNCTION(BlueprintPure, Category = "Antillia|Schaden") float GetWaterFraction() const { return ReserveTons > 0.f ? Water / ReserveTons : 0.f; }
	/** Faktor fuer die Hoechstgeschwindigkeit */
	UFUNCTION(BlueprintPure, Category = "Antillia|Schaden") float GetSpeedFactor() const;
	/** Faktor fuer Nachladezeit (1 = normal, groesser = langsamer) */
	UFUNCTION(BlueprintPure, Category = "Antillia|Schaden") float GetReloadFactor() const;
	/** Absenkung (cm, negativ), Schlagseite (Grad, + nach Steuerbord) und Trimm (Grad, + Bug tiefer) */
	UFUNCTION(BlueprintPure, Category = "Antillia|Schaden") float GetSinkOffset() const;
	UFUNCTION(BlueprintPure, Category = "Antillia|Schaden") float GetListDeg() const;
	UFUNCTION(BlueprintPure, Category = "Antillia|Schaden") float GetTrimDeg() const;
	UFUNCTION(BlueprintPure, Category = "Antillia|Schaden") bool IsOutOfAction() const { return bSinking || bStruck || bExploded; }
	/** Text fuer die Anzeige, z. B. "Rumpf 64 %  Wasser 12 t (+3 t/min)  ..." */
	UFUNCTION(BlueprintPure, Category = "Antillia|Schaden") FString GetStatusText() const;

	/** Wieviel Prozent des Wracks schon gesunken sind (0..1) */
	UFUNCTION(BlueprintPure, Category = "Antillia|Schaden") float GetSinkProgress() const { return SinkProgress; }
	/** Offene Lecks (noch nicht gestopft) */
	UFUNCTION(BlueprintPure, Category = "Antillia|Schaden") int32 GetOpenLeaks() const;

	// --- Seltenheit und Verbesserungen (AntilliaUpgrades): Faktoren, 1 = unveraendert ---
	float LeakMul = 1.f, RepairMul = 1.f, PumpMul = 1.f, MastMul = 1.f, SailMul = 1.f, FireMul = 1.f, MoraleMul = 1.f;
	float BaseMaxHull = 1000.f, BaseArmor = 60.f;
	int32 BaseMaxCrew = 100;
	/** Rumpf, Panzerung und Sollstaerke neu setzen; der Zustand bleibt anteilig erhalten */
	void ApplyStructure(float HullMul, float ArmorMul, float CrewMul)
	{
		const float NewMax = FMath::Max(100.f, BaseMaxHull * HullMul);
		const float K = NewMax / FMath::Max(MaxHull, 1.f);
		for (float& H : HullSections) H *= K;
		MaxHull = NewMax;
		Armor = BaseArmor * ArmorMul;
		MaxCrew = FMath::Max(1, FMath::RoundToInt(BaseMaxCrew * CrewMul));
		Crew = FMath::Min(Crew, MaxCrew);
	}

	// --- Schaeden zwischen den Gefechten (AntilliaRepair.cpp) ---
	/** Notmast (1) statt des gebrochenen Mastes: kuerzer, weniger Segelflaeche */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schaden") TArray<uint8> JuryMast;
	/** Stunden Arbeit der Zimmerleute am naechsten Notmast */
	float JuryWork = 0.f;
	/** Sickerwasser durch notduerftig gestopfte Loecher (t/min), Pumpen laufen Tag und Nacht */
	float Seep = 0.f;
	/** Auf See kommen Rumpf, Segel und Ruder nur bis hierher (Rest braucht eine Werft) */
	static constexpr float SeaHullCap = 0.7f;
	static constexpr float SeaSailCap = 0.75f;
	static constexpr float SeaRudderCap = 0.8f;
	/** Schlechter am Wind mit zerschossener Takelage oder Notmast (Grad) */
	float GetPointingPenaltyDeg() const;
	/** Zimmerleute auf See arbeiten Spielstunden ab (Lecks, Segel flicken, Ruder, Notmast) */
	void SeaRepair(float GameHours);
	/** Wasser im Raum setzen (beim Laden) */
	void SetWaterTons(float Tons);
	/** Mast als Stumpf oder Notmast wiederherstellen (beim Laden, ohne Wrackteil) */
	void SetMastStand(int32 Index, float Frac);
	float GetMastStand(int32 Index) const;
	/** Werft: alles instand (Masten neu, Rumpf, Segel, Ruder, Kanonen) */
	void RepairFull(float HullTo, bool bMasts, bool bGuns);

	/** Nur fuer Tests: Mast Index sofort brechen (Hoehe 0..1, Fallrichtung im Schiffssystem) */
	UFUNCTION(BlueprintCallable, Category = "Antillia|Schaden") void DebugBreakMast(int32 Index, float Height01, FVector LocalDir) { HitMast(Index, Height01, 1.0e6f, LocalDir); }

	void HitMast(int32 Index, float Height01, float Damage, const FVector& LocalDir);
	/** Tote und Verwundete (druecken die Moral) */
	void Casualty(int32 Count);
	/** Verluste durch Kartaetschen in den letzten Minuten (klingt mit 2 min Halbwertszeit ab): erschuettert die Mannschaft vor dem Entern */
	float GrapeShock = 0.f;
private:
	struct FHole
	{
		FVector Local;      // Lage im Schiff (cm)
		float AreaM2 = 0.f; // Querschnitt
		float Plug = 0.f;   // 0 offen .. 1 gestopft
		bool bBeingPlugged = false; // nur waehrend der Zuteilung der Zimmermannstrupps
	};
	TArray<FHole> Holes;
	/** Wasser je Seite und Ende, fuer Schlagseite und Trimm (Tonnen) */
	float WaterStarboard = 0.f, WaterPort = 0.f, WaterBow = 0.f, WaterStern = 0.f;
	float PumpTonsPerMin = 2.f;



	TObjectPtr<UAntilliaShipGenerator> Generator;
	float LengthCm = 3000.f, BeamCm = 800.f, DraftCm = 300.f, DeckCm = 200.f;
	float ReserveTons = 200.f;
	float SinkProgress = 0.f;
	float FireTime = 0.f;
	float WreckDragTime = 0.f;
	float CapsizeSide = 1.f;
};
