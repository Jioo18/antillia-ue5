// Schiffswerft im Code: erzeugt ein Segelschiff aus seinen historischen Daten.
// Rumpf (Spantenloft mit Kimmung, Sprung, Einzug), Stueckpforten und Kanonen je Deck,
// Heckspiegel mit Fensterreihen, Masten, Rahen, Bugspriet, Segel (gesetzt oder aufgegeit) und Takelage.
// Koordinaten: Bug zeigt nach +X, Steuerbord +Y, Wasserlinie bei Z = 0. Einheiten: cm.

#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "AntilliaShipGenerator.generated.h"

class UMaterialInterface;
class UTexture2D;
class UMaterialInstanceDynamic;

/** Anstrich nach Nation und Epoche */
USTRUCT(BlueprintType)
struct FShipPaint
{
	GENERATED_BODY()

	/** Rumpf zwischen den Pfortenbaendern */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FLinearColor Hull = FLinearColor(0.035f, 0.03f, 0.025f);
	/** Band auf Hoehe der Stueckpforten (z. B. Ocker beim "Nelson-Schachbrett") */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FLinearColor Strake = FLinearColor(0.62f, 0.42f, 0.12f);
	/** Pfortendeckel */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FLinearColor Lids = FLinearColor(0.035f, 0.03f, 0.025f);
	/** Schanzkleid innen, Heckverzierung */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FLinearColor Trim = FLinearColor(0.45f, 0.06f, 0.04f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FLinearColor Deck = FLinearColor(0.42f, 0.33f, 0.22f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FLinearColor Sail = FLinearColor(0.80f, 0.74f, 0.62f);
	/** Kupferbeschlag unter Wasser (ab ca. 1780 ueblich), sonst helles Unterwasserschiff */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bCoppered = true;
	/** Unterwasserschiff aus der Werft: -1 nach bCoppered, 0 Kupfer, 1 Teer, 2 weisse Bleifarbe ("white stuff") */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Bottom = -1;
};

/** Bauparameter, die aus Schiffsklasse und historischem Entwurf entstehen */
USTRUCT(BlueprintType)
struct FShipBuildParams
{
	GENERATED_BODY()

	/** Laenge Batteriedeck, Breite, Tiefgang in Metern */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Length = 27.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Beam = 7.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Draft = 3.f;
	/** Anzahl geschlossener Batteriedecks (0 = Kanonen nur auf dem Oberdeck) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 GunDecks = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Guns = 12;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Masts = 2;
	/** square, gaff, brigantine, galleon */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Rig = TEXT("gaff");
	/** Hohe Achterkastelle (Galeone, fruehe Schiffe) 0..1 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Castle = 0.3f;
	/** Stapellauf: Stilmerkmale nach Epoche (z. B. ab 1800 geschlossene Heckgalerien) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Year = 1780;
	/** Klasse (z. B. fluyt, galleon, cutter): klassentypische Rumpf- und Ausstattungsmerkmale */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Style;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FShipPaint Paint;
	/** Flagge der Nation (Heckflagge) und Wimpel am Grossmast */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<UTexture2D> FlagTexture;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<UTexture2D> PennantTexture;
	/** Zufallssaat fuer kleine Abweichungen zwischen Schwesterschiffen */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Seed = 1;
};

UCLASS(ClassGroup = (Antillia), meta = (BlueprintSpawnableComponent))
class ANTILLIA_API UAntilliaShipGenerator : public UProceduralMeshComponent
{
	GENERATED_BODY()

public:
	UAntilliaShipGenerator(const FObjectInitializer& ObjectInitializer);

	/** Material fuer Holz, Farbe und Tauwerk: nutzt Vertex-Farbe (RGB) und Rauheit (Alpha) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Werft") TObjectPtr<UMaterialInterface> WoodMaterial;
	/** Rumpf mit Plankengaengen und Maserung (optional, sonst WoodMaterial) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Werft") TObjectPtr<UMaterialInterface> HullMaterial;
	/** Schaum der Bugwelle und des Kielwassers (durchscheinend, Vertex-Alpha = Deckkraft) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Werft") TObjectPtr<UMaterialInterface> FoamMaterial;
	/** Segeltuch: zweiseitig, durchscheinend */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Werft") TObjectPtr<UMaterialInterface> SailMaterial;
	/** Flaggentuch: weht per Material (Parameter FlagTex) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Werft") TObjectPtr<UMaterialInterface> FlagMaterial;

	/** Baut das ganze Schiff neu */
	UFUNCTION(BlueprintCallable, Category = "Antillia|Werft") void BuildShip(const FShipBuildParams& InParams);

	/**
	 * Segel aktualisieren.
	 * @param BraceDeg  Brassen der Rahen um den Mast (Grad, + = nach Steuerbord gedreht)
	 * @param Fill      Wie prall der Wind die Segel fuellt (0..1), negativ = back
	 * @param SetAmount 0 = aufgegeit, 0.65 = Gefechtssegel (ohne Untersegel), 1 = volle Segel
	 */
	UFUNCTION(BlueprintCallable, Category = "Antillia|Werft") void UpdateSails(float BraceDeg, float Fill, float SetAmount, float WindRelDeg = 180.f);
	/** Bugwelle, Schaum entlang der Bordwand, auseinanderlaufende Wellenarme und Kielwasser nach Fahrt (Knoten) */
	void UpdateWake(float Knots);
	/** Detailstufen nach Kameraabstand: 0 voll, 1 ohne Decksausruestung und Webleinen, 2 zusaetzlich seltenerer Segelneubau ohne Killen, 3 zusaetzlich ohne Tauwerk */
	void UpdateLOD();
	int32 GetLODLevel() const { return LODLevel; }

	/** Hoehe des Oberdecks ueber der Wasserlinie (cm), fuer Kamera und Effekte */
	UFUNCTION(BlueprintPure, Category = "Antillia|Werft") float GetDeckHeight() const { return DeckZ; }
	/** Positionen der Stueckpforten (lokal), fuer Muendungsfeuer und Rauch. Seite: +1 Steuerbord, -1 Backbord */
	UFUNCTION(BlueprintPure, Category = "Antillia|Werft") TArray<FVector> GetGunMuzzles(int32 Side) const;

	// --- Masten fuer das Schadensmodell ---
	UFUNCTION(BlueprintPure, Category = "Antillia|Werft") int32 GetMastCount() const { return MastList.Num(); }
	/** Lokale Position des Mastfusses auf Deck */
	UFUNCTION(BlueprintPure, Category = "Antillia|Werft") FVector GetMastBase(int32 Index) const;
	UFUNCTION(BlueprintPure, Category = "Antillia|Werft") float GetMastHeight(int32 Index) const { return MastList.IsValidIndex(Index) ? MastList[Index].Height : 0.f; }
	/** Wie viel des Mastes noch steht (0..1) */
	UFUNCTION(BlueprintPure, Category = "Antillia|Werft") float GetMastRadius(int32 Index) const;
	/** Gebaute Laenge, Breite und Tiefgang in cm */
	UFUNCTION(BlueprintPure, Category = "Antillia|Werft") FVector GetHullSize() const { return FVector(P.Length * 100.f, P.Beam * 100.f, P.Draft * 100.f); }
	UFUNCTION(BlueprintPure, Category = "Antillia|Werft") float GetMastStanding(int32 Index) const { return MastList.IsValidIndex(Index) ? FMath::Min(1.f, MastList[Index].BrokenAt) : 0.f; }
	/**
	 * Mast bricht bei Frac (0..1 der Hoehe). Der obere Teil faellt als eigenes Wrackteil mit Physik
	 * in Richtung FallDirLocal (lokal) ueber Bord, Rahen, Segel und Takelage darueber verschwinden vom Schiff.
	 */
	/** Andere Flagge hissen */
	UFUNCTION(BlueprintCallable, Category = "Antillia|Werft") void SetFlagTexture(UTexture2D* Tex);
	void SetPennantTexture(UTexture2D* Tex);
	UFUNCTION(BlueprintCallable, Category = "Antillia|Werft") void BreakMast(int32 Index, float Frac, FVector FallDirLocal);
	/** Mast ohne Wrackteil auf Hoehe Frac setzen (Stumpf nach dem Laden, Notmast; >1 = ganz) */
	void SetMastStump(int32 Index, float Frac);
	/** Tauwerk (eigenes Mesh ohne Schattenwurf) */
	UProceduralMeshComponent* GetRiggingMesh() const { return LadderMesh; }
	/** Stueckpforten: zu (Deckel geschlossen, Kanonen eingeholt) auf See, offen mit ausgerannten Kanonen im Gefecht */
	void SetPortsOpen(bool bOpen);
	bool ArePortsOpen() const { return bPortsOpen; }
	/** Name am Heck (goldene Buchstaben unter den Kajuetfenstern) */
	void SetSternName(const FString& Name);

private:
	struct FMastInfo
	{
		float X = 0.f;          // Position laengs (cm)
		float Height = 0.f;     // Hoehe ueber Deck (cm)
		float Radius = 20.f;    // Mastdicke unten (cm)
		bool bSquare = true;    // Rahsegel?
		bool bSpanker = false;  // Gaffelsegel hinten am Mast
		TArray<float> YardZ;    // Hoehe der Rahen
		TArray<float> YardHalf; // halbe Rahlaenge
		float BrokenAt = 2.f;   // Anteil der Hoehe, ab dem der Mast abgebrochen ist (>1 = steht)
	};

	float HalfBeamAt(float U, float Z) const;
	float KeelDepthAt(float U) const;
	float RailHeightAt(float U) const;
	/** Sprung: Anhebung von Pforten, Baendern und Barkhoelzern zu den Enden hin (cm) */
	float SheerAt(float U) const;
	/** Hoehe der Pfortenmitte einer Batterie (k = 0 unterste) */
	float GunRowZ(int32 K) const;
	/** Hoehen der Heckfensterreihen (Kajueten); dieselben Hoehen fuer die Seitengalerien */
	TArray<float> SternTierZ() const;
	/** Galion: Punkt auf der Vorderkante des Kniees (T 0 = Wasserlinie am Steven, 1 = Spitze unter der Galionsfigur) */
	FVector KneePoint(float T) const;
	/** Hoehe, in der der Bugspriet ueber den Vorsteven geht */
	float BowspritStemZ() const;
	float StemX(float Z) const;
	/** Flaggenstock am Heck: Fuss und Spitze */
	void FlagStaff(FVector& OutFoot, FVector& OutTop) const;
	/** Heckspiegel: X der (querschiffs gewoelbten) Spiegelflaeche in Hoehe Z, querab Y */
	float SternSurfaceX(float Z, float Y) const;
	/** Geschlossene Heckgalerien: ab etwa 1800 ueblich; Erstraten werden im Zustand ihrer letzten Umbauten gezeigt (Victory 1803) */
	bool ClosedGalleries() const { return P.Year >= 1800 || (P.Guns >= 100 && P.Year >= 1760); }
	float SternBulge() const { return FMath::Clamp(0.035f * B, 12.f, 70.f); }
	/** Fregatten (ein Batteriedeck): offene Kuhl zwischen Achterdeck und Back, Hauptbatterie auf dem Deck darunter */
	static constexpr float WaistU0 = -0.12f;
	static constexpr float WaistU1 = 0.45f;
	bool InWaist(float U) const { return P.GunDecks == 1 && U > WaistU0 && U < WaistU1; }
	float WaistFloorZ(float U) const { return GunRowZ(0) + SheerAt(U) - 58.f; }
	float GangwayWidth() const { return FMath::Clamp(0.16f * B, 130.f, 260.f); }
	float GangwayInnerY(float U) const { return FMath::Max(HalfBeamAt(U, RailHeightAt(U) - 110.f) - 14.f - GangwayWidth(), 20.f); }
	void BuildFittings();

	void BuildHull();
	void BuildGuns();
	void BuildStern();
	void BuildSpars();
	void BuildRigging();
	void BuildSailGeometry(bool bCreate);

	FShipBuildParams P;
	TArray<FMastInfo> MastList;
	TArray<FVector> MuzzlesPort, MuzzlesStarboard;
	float L = 2700.f, B = 750.f, D = 300.f, DeckZ = 200.f, BowspritLen = 0.f;
	FVector BowspritTip = FVector::ZeroVector;
	FVector BowspritRoot = FVector::ZeroVector;

	float CurBrace = 0.f, CurFill = 0.6f, CurSet = 0.65f, CurWindRel = 180.f;
	/** Stand der zuletzt gebauten Segel und Zeit seitdem (Segel nur neu bauen, wenn sich sichtbar etwas geaendert hat) */
	float BuiltBrace = 0.f, BuiltFill = 0.6f, BuiltSet = 0.65f, SinceSailBuild = 0.f;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FlagMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> PennantMID;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> LadderMesh;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> WakeMesh;
	float BuiltWakeKn = -1.f;
	float SinceWake = 0.f;
	int32 LODLevel = 0;
	void BuildFlags(bool bCreate);
	int32 SailVertexCount = 0;
	int32 YardVertexCount = 0;
	bool bSailsFurledBuilt = false;
	bool bPortsOpen = false;
	FString SternNameShown, SternNameRaw;
	UPROPERTY(Transient) TObjectPtr<class UTextRenderComponent> SternNameText;
};
