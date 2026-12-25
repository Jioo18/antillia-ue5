// Segelschiff als steuerbarer Pawn.
// Bewegung ist bewusst kinematisch (wie im Prototyp): Wind und Segelstellung bestimmen die Fahrt,
// das Ruder die Drehung. Seegang und Kraengung werden prozedural animiert, das UE5-Wasser ist die Optik.
// Fuer ein konkretes Schiff einen Blueprint davon ableiten und das Modell in "HullMesh" setzen.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "AntilliaTypes.h"
#include "AntilliaUpgrades.h"
#include "AntilliaShip.generated.h"

class UBoxComponent;
class USceneComponent;
class UStaticMeshComponent;
class USpringArmComponent;
class UCameraComponent;
class UDataTable;
class UAntilliaShipGenerator;
class UAntilliaShipDamage;
class UAntilliaGunnery;
struct FShipPaint;

/** Angebot der Werft: ein historischer Entwurf zum Kaufpreis */
struct FYardOffer
{
	FName Design;
	FName ShipClass;
	FString Name;
	FString ClassName;
	int32 Guns = 0;
	int32 Cargo = 0;
	int32 Price = 0;
	FName Wood;
	/** Spantenholz (leer = wie Wood, das Plankenholz) */
	FName Frame;
	/** Stapellauf eines bezahlten Bauauftrags (kein Preis mehr) */
	bool bLaunch = false;
};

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
	/** Schadensmodell: Rumpf, Lecks, Masten, Crew, Moral, Feuer, Sinken */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schiff") TObjectPtr<UAntilliaShipDamage> Damage;
	/** Batterien: Laden, Munition, Breitseiten */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Schiff") TObjectPtr<UAntilliaGunnery> Gunnery;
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

	/** Seite im Gefecht: gleiche Zahl = verbuendet */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Gefecht") int32 Team = 0;
	/** KI-Schiff: feuert selbststaendig, wenn ein Gegner querab liegt */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Gefecht") bool bAutoFire = false;
	/** KI steuert das Schiff, wenn es nicht vom Spieler gefahren wird und einem Team (1+) angehoert */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Gefecht") bool bAIControl = true;
	/** Rolle auf See: leer (Testgefecht/Schaustueck), Trader, Patrol, Pirate */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Gefecht") FName ShipRole;
	/** Nation erzwingen (z. B. Piraten auf einem erbeuteten Entwurf); leer = aus dem Entwurf */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Schiff") FName ForceNation;
	/** Gestrichenes Feindschiff in Reichweite, das als Prise genommen werden kann */
	UFUNCTION(BlueprintPure, Category = "Antillia|Gefecht") AAntilliaShip* GetPrizeInReach() const { return PrizeInReach.Get(); }
	/** Flagge neu setzen (Laufbahnwechsel) */
	UFUNCTION(BlueprintCallable, Category = "Antillia|Schiff") void SetFlagNation(FName NewNation);
	/** Platz in der Kiellinie (0 = Spitzenschiff) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Gefecht") int32 LineIndex = 0;
	/** Abstand zum Vordermann in der Linie (cm). Historisch etwa eine Kabellaenge (185 m). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Gefecht") float LineSpacing = 18500.f;
	/** Was die KI gerade tut (fuer Anzeige und Tests) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Gefecht") FString AIState;
	/** Linienschiff (mind. 50 Kanonen) oder Unterstuetzung (Fregatten und Kleinere) */
	UFUNCTION(BlueprintPure, Category = "Antillia|Gefecht") bool IsLineShip() const { return GunCount >= 50; }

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

	/** Laenge, Breite, Tiefgang (cm) */
	UFUNCTION(BlueprintPure, Category = "Antillia|Schiff") FVector GetHullSizeCm() const { return FVector(HullLengthM, HullBeamM, HullDraftM) * 100.f; }
	/** Hoehe des Oberdecks ueber der Wasserlinie (cm) */
	UFUNCTION(BlueprintPure, Category = "Antillia|Schiff") float GetDeckHeightCm() const;
	/** Hoehe der hoechsten Masttoppen ueber der Wasserlinie (cm) */
	UFUNCTION(BlueprintPure, Category = "Antillia|Schiff") float GetRigTopCm() const;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Werte") float GunCaliber = 12.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Werte") int32 GunCount = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Werte") int32 CrewSize = 100;
	/** Laderaum (Tonnen = Fass/Kiste) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Werte") int32 CargoTons = 90;

	// --- Hafen und Handel ---
	/** Hafen in Reichweite (Ankerplatz naeher als 3 km) */
	UFUNCTION(BlueprintPure, Category = "Antillia|Hafen") class AAntilliaPort* GetNearPort() const { return NearPort.Get(); }
	UFUNCTION(BlueprintPure, Category = "Antillia|Hafen") bool IsPortScreenOpen() const { return bPortOpen; }
	UFUNCTION(BlueprintPure, Category = "Antillia|Hafen") int32 GetMarketSelection() const { return MarketSel; }

	// --- Werft und eigene Flotte ---
	/** Gehoert zur Flotte des Spielers (Flaggschiff oder Begleiter) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Flotte") bool bPlayerFleet = false;
	/** Platz in der eigenen Kiellinie (0 = Flaggschiff) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Flotte") int32 FleetIndex = 0;
	/** Vom Spieler gefahren oder Teil seiner Flotte */
	bool IsPlayerSide() const { return IsPlayerControlled() || bPlayerFleet; }
	bool IsYardOpen() const { return bPortOpen && bYardOpen; }
	/** Ton-Regler (Taste O) */
	bool IsSoundPanelOpen() const { return bSoundPanel; }
	int32 GetSoundSel() const { return SoundSel; }
	int32 GetYardSelection() const { return YardSel; }
	/** Kaufbare Entwuerfe der Werft dieses Hafens (leer, wenn der Hafen keine Werft hat) */
	TArray<FYardOffer> GetYardOffers(const class AAntilliaPort* Port) const;
	/** Werft: Preis, Bauzeit (Spieltage) und Werte eines Entwurfs mit gewaehltem Spanten- und Plankenholz */
	int32 YardPrice(const FYardOffer& O, FName Frame, FName Plank) const;
	int32 YardDays(const FYardOffer& O, FName Frame, FName Plank, const class AAntilliaPort* Port) const;
	void YardStats(const FYardOffer& O, FName Frame, FName Plank, float& OutHull, float& OutArmor, float& OutSpeed, float& OutTurn) const;
	/** Bauparameter fuer die 3D-Vorschau der Werft (Anstrich der eigenen Flagge, Deck im Plankenholz) */
	bool YardBuildParams(const FYardOffer& O, FName Plank, struct FShipBuildParams& Bp) const;
	/** Bauauftrag: bezahlen, nach der Bauzeit in diesem Hafen vom Stapel lassen */
	bool OrderShip(const FYardOffer& O, FName Frame, FName Plank, bool bAsFlagship, class AAntilliaPort* Port);
	bool LaunchOrder(int32 Index, class AAntilliaPort* Port);
	/** Im Hafen bis zur Fertigstellung warten (Tage vergehen) */
	void WaitForOrder(int32 Index);
	int32 GetCampaignDay() const;
	void YardTest(APlayerController* PC);
	void StudioTest(APlayerController* PC);
	/** Flotte des Spielers, Flaggschiff zuerst */
	TArray<AAntilliaShip*> GetPlayerFleet() const;
	/** Schaetzwert dieses Schiffs (Kaufpreis der Klasse, Holz, Kanonen, Zustand) */
	int32 GetShipValue() const;
	static constexpr int32 MaxEscorts = 3;
	/** Spielstand (Slot "Antillia"): F5 speichern, F9 laden, automatisch beim Einlaufen */
	bool SaveGameState(const TCHAR* Reason);
	/** Laedt den Spielstand; gibt das (evtl. neue) Flaggschiff zurueck */
	AAntilliaShip* LoadGameState();
	FString DescribeGameState() const;
	/** Verholen: Boote schleppen das Schiff (Fahrt in Knoten) */
	float GetTowKnots() const;
	bool IsTowing() const { return bTowing; }

	// --- Entern ---
	/** Zustand eines Entergefechts (gefuehrt vom Angreifer; der Verteidiger liest ihn dort) */
	struct FBoardingInfo
	{
		FString AttackerName, DefenderName;
		int32 Phase = 0;          // 0 Enterhaken, Schiffe werden laengsseits geholt; 1 Nahkampf an Deck; 2 vorbei
		float Time = 0.f;         // Spielsekunden seit den Enterhaken
		float AtkMen = 0.f, AtkMen0 = 0.f, AtkMarines = 0.f; // Enterer (Teil der Mannschaft) und davon Marinesoldaten
		float DefMen = 0.f, DefMen0 = 0.f, DefMarines = 0.f;
		int32 AtkSwivels = 0, DefSwivels = 0;
		float AtkPower = 0.f, DefPower = 0.f; // Kampfkraft (Leute x Ausbildung x Moral x Lage)
		float AtkMorale = 100.f, DefMorale = 100.f;
		int32 AtkLoss = 0, DefLoss = 0;
		FString PhaseText, Result;
		bool bAttackerIsPlayer = false, bDefenderIsPlayer = false;
	};
	bool IsBoarding() const { return BoardFoe.IsValid(); }
	/** Gefecht, an dem dieses Schiff beteiligt ist (oder das eben zu Ende ging); sonst nullptr */
	const FBoardingInfo* GetBoardingInfo() const;
	/** Hinweis fuer die Anzeige: wen B entern wuerde oder warum es noch nicht geht (leer = kein Gegner nah) */
	const FString& GetBoardHint() const { return BoardHint; }
	bool CanBoardNow() const { return BoardCandidate.IsValid(); }
	float GetTowFatigue() const { return TowFatigue; }

	// --- Seekarte und Kurs ---
	UFUNCTION(BlueprintPure, Category = "Antillia|Karte") bool IsChartOpen() const { return bChartOpen; }
	/** Kurs auf einen Punkt (Welt); das Schiff steuert selbst, kreuzt gegen den Wind */
	UFUNCTION(BlueprintCallable, Category = "Antillia|Karte") void SetCourse(FVector2D WorldXY);
	/** Wegpunkte des Seewegs um Land herum (letzter = Ziel) */
	const TArray<FVector2D>& GetCourseWaypoints() const { return CourseWaypoints; }
	UFUNCTION(BlueprintCallable, Category = "Antillia|Karte") void ClearCourse() { bHasCourse = false; }
	UFUNCTION(BlueprintPure, Category = "Antillia|Karte") bool HasCourse() const { return bHasCourse; }
	UFUNCTION(BlueprintPure, Category = "Antillia|Karte") FVector2D GetCourseTarget() const { return CourseTarget; }

private:
	float RelativeWindDeg() const;
	/** Tastatur und Maus direkt abfragen, damit keine Input-Assets noetig sind */
	void HandleInput(float DeltaSeconds);
	/** Handelsbildschirm: Tasten abfragen; true = Eingabe verbraucht */
	bool HandlePortInput(class APlayerController* PC);
	TWeakObjectPtr<class AAntilliaPort> NearPort;
	bool bPortOpen = false;
	bool bSoundPanel = false;
	int32 SoundSel = 0;
	float SoundPanelIdle = 0.f;
	/** Ton-Regler: O oeffnet, Pfeile hoch/runter waehlen, links/rechts oder +/- stellen. +/- allein: Gesamt. */
	bool HandleSoundInput(APlayerController* PC, float Dt);
	int32 MarketSel = 0;
	bool bYardOpen = false;
	int32 YardSel = 0;
	bool HandleYardInput(class APlayerController* PC, class AAntilliaPort* Port);
	bool BuyShip(const FYardOffer& Offer, bool bAsFlagship, class AAntilliaPort* Port);
	bool SellEscort(AAntilliaShip* Escort);
	void UpdateFleetCargo();
	void FleetTestTick(class APlayerController* PC);
	bool bBattleCam = false;
	// Verholen (Boote schleppen das Schiff)
	bool bTowing = false;
	bool bAutoTow = false;
	float TowFatigue = 0.f;
	float TowSlowTime = 0.f;
	float TowCheck = 0.f;
	float TowProgressTimer = 0.f, TowLastAimDist = -1.f, CourseAimDist = 0.f;
	bool bTowStuck = false;
	float TowTime = 0.f, TowBlockedTime = 0.f;
	void UpdateTowing(float Dt, float WindTargetKn);
	bool SaveLoadTick(class APlayerController* PC);
	void UpdateTowBoats(float Dt);
	// Entern
	TWeakObjectPtr<AAntilliaShip> BoardFoe, BoardCandidate, BoardResultFoe;
	bool bBoardAttacker = false;
	FBoardingInfo Board;
	float BoardResultTime = 0.f, BoardCooldown = 0.f, BoardAICheck = 0.f, BoardMeshTimer = 0.f, BoardPrizeTimer = -1.f;
	float BoardSide = 1.f, BoardAlong = 0.f, BoardSettled = 0.f, BoardAtkAcc = 0.f, BoardDefAcc = 0.f;
	float AtkQuality = 1.f, DefQuality = 1.f, AtkHeight = 1.f, DefHeight = 1.f;
	bool bBoardFlip = false;
	FString BoardHint;
	float BoardTestTimer = 0.f; int32 BoardTestStep = 0;
	UPROPERTY(Transient) TObjectPtr<class UProceduralMeshComponent> BoardMesh;
	void UpdateBoarding(float Dt);
	void StartBoarding(AAntilliaShip* Foe);
	void EndBoarding(int32 Outcome);
	void ApplyBoardLock(float Dt);
	void UpdateBoardMesh(float Dt);
	void BoardingTest(float Dt);
	/** Abstand der Bordwaende (cm) und Fahrt gegeneinander (kn) */
	float BoardGapCm(const AAntilliaShip* O) const;
	float BoardRelKnots(const AAntilliaShip* O) const;
	/** KI (vor allem Piraten): laengsseits gehen, wenn das Entern lohnt. true = Kurs und Segel gesetzt */
	bool BoardingApproach(const TArray<AAntilliaShip*>& Enemies, float& OutYaw, ESailSetting& OutSails, FString& OutState);
	// Aufkreuzen (KI)
	int32 BeatSide = 0, BeatTacks = 0, BeatTestStep = 0;
	float BeatLegTime = 0.f, BeatTurnTime = 0.f, BeatTestTimer = 0.f, BeatLogTimer = 0.f;
	/** Ziel im Wind: Kurs fuer den aktuellen Schlag am Wind (sonst DesiredYaw unveraendert) */
	float BeatCourse(float DesiredYaw, float DistCm, float WindFrom, float Dt, bool& bBeating);
	bool MayTackThroughWind() const;
	void BeatTest(float Dt);
	void ChaseTest(float Dt, bool bFlee);
	// Abfangkurs und Jagd
	TWeakObjectPtr<AAntilliaShip> ChaseTarget;
	float ChaseTime = 0.f, ChaseStartDist = 0.f, ChaseLogTimer = 0.f;
	TMap<TWeakObjectPtr<AAntilliaShip>, float> ChaseIgnore;
	float PotentialKnots(float CourseYaw) const;
	bool InterceptCourse(const AAntilliaShip* T, float& OutYaw, float& OutSec) const;
	bool UpdateChase(AAntilliaShip* T, float Dt, float& InOutYaw, FString& OutState);
	void TickChaseIgnore(float Dt);
	bool IsChaseIgnored(const AAntilliaShip* T) const;
public:
	/** Winkel zum Wind mit der besten Hoehe (VMG) nach der Polare */
	float GetBeatAngle() const;
private:
	UPROPERTY(Transient) TObjectPtr<class UProceduralMeshComponent> TowMesh;
	float TowAnim = 0.f, TowBuildTimer = 0.f;
	bool bOutOfActionCache = false;
	void SetTowing(bool bOn, const TCHAR* Why);
	bool EnemyNear(float RangeCm) const;
	bool bBattleCamActive = false;
	float PortCheckTimer = 0.f;
	TWeakObjectPtr<AAntilliaShip> PrizeInReach;
	/** KI auf See ohne Gegner: Reise zum Zielhafen */
	void UpdateVoyage(float DeltaSeconds);
	/** Gestrichenes Schiff entern: Beute an Kasse und Ladung, die Prise segelt davon */
	void TakePrize(AAntilliaShip* Prize);
	/** Laufbahn am Hafen: Marque (Kaperbrief), Pirate (schwarze Flagge), Pardon (Begnadigung). true wenn ausgefuehrt */
	bool CareerAction(FName Action, class AAntilliaPort* Port);
	int32 SeaTestStep = 0;
	TWeakObjectPtr<AAntilliaShip> PrizeTest;
	FName VoyagePort;
	bool bChartOpen = false;
	bool bHasCourse = false;
	FVector2D CourseTarget = FVector2D::ZeroVector;
	TArray<FVector2D> CourseWaypoints;
	/** Kreuzen: aktueller Bug (-1/+1), Zeit auf diesem Schlag */
	int32 TackSide = 0;
	float TackTimer = 0.f;
	float TackTimerMax = 0.f;
	bool HandleChartInput(class APlayerController* PC);
	/** Autopilot zum Kursziel; gibt den Ruderausschlag zurueck */
	float CourseRudder(float DeltaSeconds);
	void SwitchToNextShip(class APlayerController* PC);

	TWeakObjectPtr<class UWaterBodyComponent> WaterBody;
	float BattleLogTimer = 0.f;
	int32 LogFrames = 0;
	double LogRealSeconds = 0.0;
	bool bWreckTestDone = false, bWreckTarget = false;
	float LeadParallelYaw = 0.f; bool bHasLeadParallel = false; // Spitzenschiff: gewaehlte Richtung entlang der Gegnerlinie (Hysterese)
	float WaveZ = 0.f;
	/** KI: Kurs nach Linie, Gegner und Wind */
	void UpdateAI(float DeltaSeconds);
	/** Kielwasser-Spur (Weltpositionen), damit die Hinterleute genau im Kielwasser folgen */
	TArray<FVector> Trail;
	float TrailTimer = 0.f;
	bool bExplosionShown = false;
	float WavePitch = 0.f;
	float WaveRoll = 0.f;
	void SetTimeScale(float Scale);
	void DrawDebugHud() const;

	void SetupCombat();

	float HullLengthM = 27.f, HullBeamM = 7.5f, HullDraftM = 3.f;
	TWeakObjectPtr<class AAntilliaWorldTerrain> WorldTerrain;
	bool bTerrainSearched = false;
	float ShoalCheck = 0.f, ShoalOffset = 0.f;
	float SteerClearOfShoals(float Desired, float WindFrom, float NoGo, float DeltaSeconds, bool& bAvoided);
	bool bGrounded = false;
	float GroundTime = 0.f; // wie lange schon fest (KI setzt die Segel back und treibt achteraus)
	bool bHitBlocked = false;
	FVector KedgeDir = FVector::ZeroVector;
	float KedgeTime = 0.f;
	float TravelTestMul = 1.f;
	int32 TradeTestStep = 0;
	int32 ChartTestStep = 0;
	float ChartTestLog = 0.f, ChartTestGameMin = 0.f;
	float RudderInput = 0.f;
	float TimeScaleCache = 1.f;
	float SwellTime = 0.f;
	float YawRate = 0.f;

public:
	// Lackierung (Werft, Taste U): je Feld ein Farbindex, leer = Anstrich der Nation
	UPROPERTY() TArray<int32> PaintChoice;
	bool IsPaintOpen() const { return bPortOpen && bPaintOpen; }
	int32 GetPaintSel() const { return PaintSel; }
	int32 GetPaintIndex(int32 Slot) const;
	int32 GetPaintCost() const;
	FString GetPaintPresetName() const;
	static int32 NumPaintSlots() { return 4; }
	static int32 NumPaintOptions(int32 Slot);
	static FString PaintOptionName(int32 Slot, int32 Idx);
	static FLinearColor PaintOptionColor(int32 Slot, int32 Idx);
	static FString PaintSlotName(int32 Slot);
	// Flaggen-Designer (Taste J)
	bool IsFlagDesignerOpen() const { return bPortOpen && bFlagOpen; }
	int32 GetFlagSel() const { return FlagSel; }
	/** Eigene Flagge (Piraten) und Hausflagge (Wimpel) auf die Schiffe der Flotte bringen */
	void ApplyCustomFlags();
private:
	bool bPaintOpen = false, bFlagOpen = false;
	int32 PaintSel = 0, PaintPreset = -1, FlagSel = 0;
	TArray<int32> PaintOrig;
	TArray<uint8> FlagOrig;
	int32 LiveryTestStep = 0;
	void ApplyPaintChoice(FShipPaint& Pt) const;
	void RebuildLook();
	void SetPaintPreset(int32 Preset);
	bool HandlePaintInput(APlayerController* PC, class AAntilliaPort* Port);
	bool HandleFlagInput(APlayerController* PC, class AAntilliaPort* Port);
	void LiveryTest(APlayerController* PC);

	// --- Mannschaft und Schiffsbuch (Taste I, AntilliaCrew.cpp) ---
public:
	bool IsLogOpen() const { return bLogOpen; }
	int32 GetLogSel() const { return LogSel; }
	/** Zusammensetzung nach Schiffsklasse und Rolle (Offiziere, Marinesoldaten, Drill); nach Setup */
	void InitCrewMix();
	/** Soll an Offizieren und Marinesoldaten fuer dieses Schiff */
	int32 GetOfficerTarget() const;
	int32 GetMarineTarget() const;
	/** Heuer der ganzen Flotte je Tag (Taler) */
	float GetFleetWagesPerDay() const;
	/** Koepfe an Bord der Flotte (gesund und verwundet) */
	int32 GetFleetMen() const;
	/** Verbrauch je Mann und Tag (Tonnen): 1,6 kg Zwieback, Poekelfleisch, Erbsen; 4,5 l Wasser */
	static constexpr float FoodPerManDay = 0.0016f;
	static constexpr float WaterPerManDay = 0.0045f;
	/** Angebot an Seeleuten / Marinesoldaten im Hafen (0, wenn keine) */
	int32 GetHireSailors(const class AAntilliaPort* Port) const;
	int32 GetHireMarines(const class AAntilliaPort* Port) const;
	static int32 SailorBounty(const class AAntilliaPort* Port);
	static constexpr int32 MarineBounty = 15;
	static constexpr int32 OfficerBounty = 60;
	/** Prisenbesatzung abstellen (beim Nehmen einer Prise) */
	int32 DetachPrizeCrew(const AAntilliaShip* Prize);
	/** Beim Einlaufen: Prisenbesatzungen kehren zurueck, Fahnenflucht bei schlechter Stimmung */
	void OnEnterPortCrew(class AAntilliaPort* Port);
private:
	bool bLogOpen = false;
	int32 LogSel = 0;
	int32 CrewTestStep = 0;
	void CrewDayTick(class AAntilliaPort* Port);
	void CrewDay(class AAntilliaPort* Port, FString& News);
	bool HandleLogInput(APlayerController* PC, class AAntilliaPort* Port);
	int32 HireCrew(AAntilliaShip* S, class AAntilliaPort* Port, bool bMarines);
	int32 BuyStores(class AAntilliaPort* Port, int32 Days);
	void CrewTest(APlayerController* PC);

	// --- Heimathafen (Taste V, AntilliaHome.cpp) ---
public:
	bool IsHomeOpen() const { return bPortOpen && bHomeOpen; }
	int32 GetHomeSel() const { return HomeSel; }
	/** Zeilen der Heimathafen-Liste: Waren (Lager und Ladung), dann Schiffe der Flotte, dann abgelegte Schiffe */
	struct FHomeRow { int32 Kind = 0; FName Good; int32 Index = -1; };
	TArray<FHomeRow> GetHomeRows() const;
	static int32 HomePortPrice(const class AAntilliaPort* Port);
	static constexpr int32 MaxDocked = 3;
	/** Schiff aus einem Spielstand-Eintrag bauen (Laden, Liegeplatz, Neubeginn) */
	AAntilliaShip* SpawnSavedShip(const struct FAntilliaSavedShip& O, bool bFlag, FName EnemyNation = NAME_None, FName EnemyRole = NAME_None);
private:
	bool bHomeOpen = false;
	int32 HomeSel = 0;
	float LostTimer = 0.f;
	int32 HomeTestStep = 0;
	bool HandleHomeInput(APlayerController* PC, class AAntilliaPort* Port);
	/** Flaggschiff verloren: naechstes Schiff der Flotte uebernehmen oder im Heimathafen neu beginnen */
	bool CheckShipLost(APlayerController* PC, float Dt);
	void RestartAtHome(APlayerController* PC);
	void HomeTest(APlayerController* PC);

	// --- Weltkarte (AntilliaWorldMap.cpp): Kamera von nah am Schiff bis hoch ueber die Karibik, Kurs per Rechtsklick ---
public:
	/** Karibik als Weltkarte: segeln, handeln, begegnen - nicht schiessen */
	bool IsWorldMap() const;
	/** Geladenes Gefecht auf derselben Karte */
	bool IsBattleMode() const;
	const AAntilliaShip* GetFollowShip() const { return FollowShip.Get(); }
	const class AAntilliaPort* GetFollowPort() const { return FollowPort.Get(); }
	/** Hoehe der Kamera ueber dem Wasser (cm) */
	float GetCameraHeight() const;
private:
	void WorldCameraTick(APlayerController* PC, float Dt);
	/** Weltkarte: aus der Hoehe Flaggschiffe uebergross (Mindestgroesse auf dem Bild), Begleiter ausgeblendet */
	void WorldScaleTick();
	int8 WorldMapCache = -1;
public:
	/** Weltkarte: Sichtweite dieses Schiffs auf ein Ziel (cm) und ob ein fremdes Schiff gerade gesichtet ist (0..1, sanft) */
	float GetSightRange(const AAntilliaShip* Target) const;
	float GetSightAlpha() const { return SightAlpha; }
private:
	float WorldModelScale = 1.f;
	bool bWorldHidden = false, bSighted = true;
	float SightAlpha = 1.f, SightCheck = 0.f;
	/** Maus: rechts kurz = Kurs/ansteuern, rechts oder Mitte ziehen = drehen, Rad = Zoom */
	bool HandleWorldMouse(APlayerController* PC, float Dt);
	void SetMouseMode(APlayerController* PC, bool bCursor);
	bool bRightDown = false, bRightDrag = false, bMidDown = false, bCursorMode = false;
	FVector2D RightDownPos = FVector2D::ZeroVector, LastMouse = FVector2D::ZeroVector;
	double RightDownTime = 0.0;
	float CamPitchUser = 0.f;
	bool bWorldCamInit = false;
	bool bUserRotated = false, bNorthSnap = false;
	TWeakObjectPtr<AAntilliaShip> FollowShip;
	TWeakObjectPtr<class AAntilliaPort> FollowPort;
	float FollowTimer = 0.f;
	int32 WorldTestStep = 0;
	void WorldTest(APlayerController* PC);

	// --- Begegnung und Gefecht (AntilliaEncounter.cpp) ---
public:
	bool IsEncounterOpen() const { return EncounterShip.IsValid(); }
	AAntilliaShip* GetEncounterShip() const { return EncounterShip.Get(); }
	/** Schiffe der fremden Gruppe (Konvoi, Geschwader) */
	TArray<AAntilliaShip*> GetEncounterGroup() const;
	/** Chance, einem feindlichen Verband auszuweichen (0..1) */
	float GetEscapeChance() const;
	bool IsEncounterHostile() const;
	bool IsBattleResultOpen() const { return bBattleResult; }
	FString GetBattleStatus() const;
private:
	TWeakObjectPtr<AAntilliaShip> EncounterShip;
	float EncounterCheck = 0.f;
	bool bBattleSetupDone = false, bBattleResult = false;
	float BattleTime = 0.f, BattleCalm = 0.f;
	int32 EncounterTestStep = 0;
	double TestShotTime = 0.0;
	void CheckEncounter(float Dt);
	bool HandleEncounterInput(APlayerController* PC);
	void StartBattle();
	bool BattleTick(APlayerController* PC, float Dt);
	void SetupBattle();
	void EndBattle(uint8 How);
	void ReturnToWorld();
	void EncounterTest(APlayerController* PC);

	// --- Reparatur (AntilliaRepair.cpp): auf See nur notduerftig, im Hafen Taste R ---
public:
	struct FRepairQuote { int32 Hull = 0, Masts = 0, Sails = 0, Rudder = 0, Guns = 0, Total = 0; float Days = 0.f; float HullTo = 1.f; bool bMasts = true; int32 MastsBroken = 0, GunsMissing = 0; };
	FRepairQuote GetRepairQuote(const AAntilliaShip* S, const class AAntilliaPort* Port) const;
	bool IsRepairOpen() const { return bPortOpen && bRepairOpen; }
	int32 GetRepairSel() const { return RepairSel; }
private:
	bool bRepairOpen = false;
	int32 RepairSel = 0;
	float RepairAcc = 0.f;
	int32 RepairTestStep = 0;
	bool HandleRepairInput(APlayerController* PC, class AAntilliaPort* Port);
	bool DoRepair(AAntilliaShip* S, class AAntilliaPort* Port);
	void SeaRepairTick(float Dt);
	void RepairTest(APlayerController* PC);

	// --- Taverne (AntilliaTavern.cpp): Mannschaft wird nur hier angeheuert, dazu Geruechte ---
public:
	struct FTavernOffer { int32 Kind = 0; FString Name; int32 Available = 0; int32 Bounty = 0; float Drill = 15.f; };
	TArray<FTavernOffer> GetTavernOffers(const class AAntilliaPort* Port) const;
	TArray<FString> GetRumors(const class AAntilliaPort* Port) const;
	bool IsTavernOpen() const { return bPortOpen && bTavernOpen; }
	int32 GetTavernSel() const { return TavernSel; }
	int32 GetTavernShip() const { return TavernShip; }
private:
	bool bTavernOpen = false;
	int32 TavernSel = 0, TavernShip = 0, TavernTestStep = 0;
	bool HandleTavernInput(APlayerController* PC, class AAntilliaPort* Port);
	int32 HireFromTavern(AAntilliaShip* S, class AAntilliaPort* Port, int32 Kind, int32 MaxN);
	void TavernTest(APlayerController* PC);

	// --- Seltenheit und Ausruestung (AntilliaEquip.cpp) ---
public:
	/** Stufe dieses Schiffs (0 gewoehnlich .. 3 legendaer) und eingebaute Teile */
	UPROPERTY() uint8 Rarity = 0;
	UPROPERTY() TArray<FShipItem> Items;
	FShipMods Mods;
	int32 GetSlots() const;
	/** Wirkung von Stufe und Teilen neu berechnen und an Schaden, Geschuetze, Fahrt weitergeben */
	void ApplyUpgrades(bool bFresh = false);
	/** KI-Schiffe: zufaellige Stufe und 0..Plaetze Teile */
	void RollLoot(float Bonus);
	float GetTimeScale() const { return TimeScaleCache; }
	// Flottenkommando im Gefecht wie in der ersten Spielversion (AntilliaCommand.cpp):
	// Schiffe waehlen (Klick, Rahmen, 1-6), Rechtsklick = Ziel / Wegpunkt / Kiellinie, Befehlsleiste, freie Kamera
	uint8 CmdOrder = 0; // 0 kein Befehl, 1 Wegpunkt, 2 Angriff, 3 Kiellinie hinter
	FVector CmdPoint = FVector::ZeroVector;
	TWeakObjectPtr<AAntilliaShip> CmdTarget;
	int32 CmdFollowK = 1;
	bool bCmdFree = true, bHoldFire = false, bCmdInit = false;
	// Schlachtlinie: die Begleiter folgen dem Flaggschiff, bis man sie loest; Formation am Flaggschiff
	bool bInLine = true, bCmdTogether = false;
	uint8 CmdForm = 0; float CmdGap = 15000.f;
	uint8 LineForm = 0, LineGap = 1; bool bLineTogether = false;
	TWeakObjectPtr<AAntilliaShip> CmdFireTarget;
	TArray<FVector> CmdWake;
	void ReformLine();
	ESailSetting CmdSails = ESailSetting::Battle;
	TArray<TWeakObjectPtr<AAntilliaShip>> CmdSel;
	TWeakObjectPtr<AAntilliaShip> CmdInspect, CmdCamFollow;
	FVector CmdCamFocus = FVector::ZeroVector;
	float CmdCamYaw = 0.f, CmdCamPitch = -32.f, CmdCamArm = 16000.f, BattleSpeed = 1.f, BattlePausedSpeed = 1.f;
	FVector2D CmdDownPos = FVector2D::ZeroVector, CmdRDownPos = FVector2D::ZeroVector, CmdLastMouse = FVector2D::ZeroVector;
	bool bCmdLeftDown = false, bCmdBox = false, bCmdRightDown = false, bCmdRightDrag = false;
	int32 CmdTestStep = 0;
	bool IsCmdSelected(const AAntilliaShip* S) const;
	TArray<AAntilliaShip*> GetCmdSelection() const;
	bool CommandSteer(float MyYaw, float WindFrom, float NoGo, float& DesiredYaw, ESailSetting& WantSails, FString& State);
	void HandleBattleCommand(APlayerController* PC, float Dt);
	void OnBattleButton(FName Id, int32 Arg, APlayerController* PC);
	AAntilliaShip* PickBattleShip(APlayerController* PC, const FVector2D& Screen) const;
	AAntilliaShip* FindBoardTarget(const AAntilliaShip* S) const;
	AAntilliaShip* FindPrizeNear() const;
	FString GetOrderText() const;
	void BattleCmdTest(APlayerController* PC);
	// Beute nach dem Sieg zur Auswahl (Waren, Gold, Ausruestungsteile, Prisen behalten/verkaufen/versenken)
	bool bLootOpen = false;
	TArray<FShipItem> LootItems;
	TArray<uint8> LootPick;
	TArray<TWeakObjectPtr<AAntilliaShip>> LootPrizes;
	TArray<uint8> LootPrizeMode; // 0 behalten, 1 verkaufen, 2 versenken
	int32 RepSunk = 0, RepPrize = 0, RepStruck = 0; // Zahlen im Gefechtsbericht, nach der Beuteauswahl berichtigt
	// Laderaum je Schiff (AntilliaHold.cpp): Waren und Proviant liegen in einem bestimmten Schiff; die Kasse der Ladung
	// (UAntilliaEconomy::Cargo) ist die Summe der Flotte. Aenderungen dort werden auf die Schiffe verteilt.
	UPROPERTY() TMap<FName, int32> Hold;
	int32 GetHoldCapacity() const;
	int32 GetHoldUsed() const;
	int32 GetHoldFree() const { return FMath::Max(0, GetHoldCapacity() - GetHoldUsed()); }
	/** In dieses Schiff laden (zaehlt auch in der Flottenladung); gibt die geladene Menge zurueck */
	int32 LoadHold(FName Good, int32 N);
	/** Zwischen eigenen Schiffen umladen */
	int32 MoveHold(AAntilliaShip* To, FName Good, int32 N);
	/** Schiff verlaesst die Flotte (Liegeplatz) oder kommt hinzu: Ladung aus der / in die Flottenladung */
	void UnregisterHold();
	void RegisterHold();
	void SyncHolds();
	AAntilliaShip* GetTradeShip() const;
	int32 LootTarget = 0;
	TMap<FName, int32> LootLoaded;
	TWeakObjectPtr<AAntilliaShip> BoardAim; // Ziel des Enter-Anlaufs (andere Schiffe derselben Seite suchen sich dann ein anderes)
	int32 LootGold = 0;
	TMap<FName, int32> LootCargo;
	void OpenLoot();
	void OnLootButton(FName Id, int32 Arg);
	void ApplyLoot();
	// Titelbildschirm wie in der ersten Spielversion (AntilliaTitle.cpp)
	bool bTitleOpen = false;
	int32 TitleCareer = 0, TitleField = 0, TitleTestStep = 0;
	FName TitlePatron = TEXT("ENG"), TitleHome = TEXT("portroyal");
	FString TitleCaptain = TEXT("Kapitaen Morgenstern"), TitleShip = TEXT("Fortuna");
	float TitleYaw = 0.f;
	bool HasSaveGame() const;
	TArray<class AAntilliaPort*> GetTitleHomes() const;
	void TitleTick(APlayerController* PC, float Dt);
	void OnTitleButton(FName Id, int32 Arg, APlayerController* PC);
	// Hafenbildschirm mit Reitern wie in der ersten Spielversion (AntilliaPortScreen.cpp)
	int32 PortTab = 0, PortFleetSel = 0, PortYardSel = 0, PortTavShip = 0;
	// Werft: gewaehltes Spanten- und Plankenholz (Index in den Hoelzern des Hafens)
	int32 PortFrameSel = 0, PortPlankSel = 0;
	int32 YardTestStep = 0;
	bool bStudioPortsOpen = false;
	/** Studio: Segel killen lassen (Wind von vorn), um das Flattern im Bild zu pruefen */
	bool bStudioLuff = false;
	void OnPortButton(FName Id, int32 Arg, class AAntilliaPort* Port);
	bool IsPortSubmenuOpen() const { return bLogOpen || bHomeOpen || bPaintOpen || bFlagOpen || bYardOpen || bRepairOpen || bTavernOpen; }
	/** Linksklick auf eine Schaltflaeche des HUD */
	void OnHudButton(FName Id, int32 Arg, APlayerController* PC);
	bool IsEquipOpen() const { return bPortOpen && bEquipOpen; }
	int32 GetEquipCol() const { return EquipCol; }
	int32 GetEquipSel() const { return EquipSel; }
	int32 GetEquipShip() const { return EquipShip; }
	int32 GetWeek() const;
private:
	bool bEquipOpen = false;
	// Weltkarte: Ansicht verschieben (Linksziehen), F zurueck zur Flotte; Pause mit der Leertaste
	FVector2D CamPan = FVector2D::ZeroVector, PanAtDown = FVector2D::ZeroVector, LeftDownPos = FVector2D::ZeroVector;
	bool bLeftDown = false, bLeftDrag = false, bBoomAbs = false, bWantEnter = false, bWantChart = false;
	float BoomRelZ = 0.f, PausedScale = 1.f;
	int32 EquipCol = 0, EquipSel = 0, EquipShip = 0, EquipTestStep = 0;
	bool HandleEquipInput(APlayerController* PC, class AAntilliaPort* Port);
	void EquipTest(APlayerController* PC);
};
