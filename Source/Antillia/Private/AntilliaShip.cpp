#include "AntilliaShip.h"
#include "AntilliaAudio.h"
#include "AntilliaWindSubsystem.h"
#include "AntilliaTimeOfDay.h"
#include "AntilliaShipGenerator.h"
#include "AntilliaShipDamage.h"
#include "AntilliaGunnery.h"
#include "AntilliaBattleFX.h"
#include "AntilliaPort.h"
#include "AntilliaHUD.h"
#include "AntilliaCareer.h"
#include "AntilliaWorldTerrain.h"
#include "AntilliaEconomy.h"
#include "Engine/GameInstance.h"
#include "Materials/MaterialInterface.h"
#include "Engine/Texture2D.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/PlayerController.h"
#include "Camera/CameraComponent.h"
#include "Engine/DataTable.h"
#include "Engine/StaticMesh.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/App.h"
#include "RenderTimer.h"
#include "DynamicRHI.h"
#include "WaterBodyActor.h"
#include "WaterBodyComponent.h"
#include "AntilliaWorldTerrain.h"

namespace
{
	constexpr float KnotsToCmPerSec = 51.4444f;
}

AAntilliaShip::AAntilliaShip()
{
	PrimaryActorTick.bCanEverTick = true;
	AutoPossessPlayer = EAutoReceiveInput::Player0;

	Collision = CreateDefaultSubobject<UBoxComponent>(TEXT("Collision"));
	Collision->SetBoxExtent(FVector(1300.f, 380.f, 300.f));
	Collision->SetCollisionProfileName(TEXT("Pawn"));
	RootComponent = Collision;

	MotionRoot = CreateDefaultSubobject<USceneComponent>(TEXT("MotionRoot"));
	MotionRoot->SetupAttachment(Collision);

	HullMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HullMesh"));
	HullMesh->SetupAttachment(MotionRoot);
	HullMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Generator = CreateDefaultSubobject<UAntilliaShipGenerator>(TEXT("Generator"));
	Generator->SetupAttachment(MotionRoot);

	Damage = CreateDefaultSubobject<UAntilliaShipDamage>(TEXT("Damage"));
	Gunnery = CreateDefaultSubobject<UAntilliaGunnery>(TEXT("Gunnery"));

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(Collision);
	CameraBoom->TargetArmLength = 6000.f;
	CameraBoom->SetRelativeRotation(FRotator(-18.f, 0.f, 0.f));
	CameraBoom->bDoCollisionTest = false;
	CameraBoom->bInheritPitch = false;
	CameraBoom->bInheritRoll = false;
	CameraBoom->bEnableCameraLag = true;
	CameraBoom->CameraLagSpeed = 4.f;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(CameraBoom);
	Camera->SetFieldOfView(60.f);
	// Keine Bewegungsunschaerfe: beim Verschieben, Folgen und im Zeitraffer verschwamm sonst das ganze Bild
	Camera->PostProcessSettings.bOverride_MotionBlurAmount = true;
	Camera->PostProcessSettings.MotionBlurAmount = 0.f;
}

void AAntilliaShip::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	HullMesh->SetRelativeTransform(MeshOffset);
	ApplyClassStats();
}

void AAntilliaShip::BeginPlay()
{
	Super::BeginPlay();
	ApplyClassStats();
	HullPoints = MaxHull;
	SetupCombat();
	// Nur fuer Tests der Kartenstreams: -AntilliaTravelTest=20 laesst das Spielerschiff 20-mal so weit fahren
	FParse::Value(FCommandLine::Get(), TEXT("AntilliaTravelTest="), TravelTestMul);
}

void AAntilliaShip::SetupCombat()
{
	const int32 Muzzles = Generator && Generator->IsVisible() ? Generator->GetGunMuzzles(1).Num() : 0;
	const int32 PerSide = Muzzles > 0 ? Muzzles : FMath::Max(GunCount / 2, 1);
	Damage->Setup(MaxHull, ArmorValue, CrewSize, PerSide, HullLengthM, HullBeamM, HullDraftM, GetDeckHeightCm(), Generator && Generator->IsVisible() ? Generator.Get() : nullptr);
	Gunnery->Setup(this, GunCaliber, PerSide);
	Gunnery->bAutoFire = bAutoFire;
	ApplyUpgrades(true);
	InitCrewMix();
}

float AAntilliaShip::GetDeckHeightCm() const
{
	if (Generator && Generator->IsVisible() && Generator->GetDeckHeight() > 0.f) return Generator->GetDeckHeight();
	return HullDraftM * 100.f * 0.8f;
}

float AAntilliaShip::GetRigTopCm() const
{
	float Top = 0.f;
	if (Generator && Generator->IsVisible())
	{
		for (int32 i = 0; i < Generator->GetMastCount(); ++i)
		{
			Top = FMath::Max(Top, Generator->GetMastBase(i).Z + Generator->GetMastHeight(i) * Generator->GetMastStanding(i));
		}
	}
	return Top > 0.f ? Top : GetDeckHeightCm() + HullLengthM * 90.f;
}

namespace
{
	FShipPaint PaintForNation(FName Nation, int32 Launched)
	{
		FShipPaint Pt;
		const FLinearColor Black(0.018f, 0.016f, 0.014f), Ochre(0.40f, 0.25f, 0.055f), Red(0.20f, 0.022f, 0.016f);
		const FLinearColor White(0.52f, 0.50f, 0.44f), Wood(0.16f, 0.09f, 0.045f);
		Pt.Hull = Black; Pt.Strake = Ochre; Pt.Lids = Black; Pt.Trim = Red;
		if (Nation == TEXT("ESP")) { Pt.Hull = FLinearColor(0.16f, 0.02f, 0.014f); Pt.Strake = White; Pt.Lids = Pt.Hull; }
		else if (Nation == TEXT("FRA")) { Pt.Strake = FLinearColor(0.30f, 0.05f, 0.035f); }
		else if (Nation == TEXT("NED")) { Pt.Hull = Wood; Pt.Trim = FLinearColor(0.08f, 0.22f, 0.10f); }
		else if (Nation == TEXT("DAN")) { Pt.Strake = White; }
		else if (Nation == TEXT("SWE")) { Pt.Hull = Wood; Pt.Strake = FLinearColor(0.05f, 0.16f, 0.36f); Pt.Lids = Pt.Strake; }
		else if (Nation == TEXT("USA")) { Pt.Strake = White; }
		else if (Nation == TEXT("PIR")) { Pt.Hull = FLinearColor(0.05f, 0.04f, 0.035f); Pt.Strake = FLinearColor(0.16f, 0.10f, 0.06f); Pt.Sail = FLinearColor(0.30f, 0.27f, 0.22f); }
		Pt.Deck = FLinearColor(0.17f, 0.12f, 0.07f);
		if (Nation != TEXT("PIR")) Pt.Sail = FLinearColor(0.50f, 0.45f, 0.36f);
		Pt.bCoppered = Launched >= 1780;
		if (Launched < 1760) Pt.Sail = Pt.Sail * 0.92f;
		return Pt;
	}
}

namespace
{
	/** Farbe des Decks nach dem Plankenholz (gescheuert, etwas heller als das rohe Holz) */
	bool AsWoodTint(FName W, FLinearColor& Out)
	{
		static const TPair<const TCHAR*, FLinearColor> T[] = {
			{ TEXT("pine"), FLinearColor(0.24f, 0.18f, 0.11f) }, { TEXT("fir"), FLinearColor(0.25f, 0.20f, 0.13f) },
			{ TEXT("cedar"), FLinearColor(0.21f, 0.12f, 0.07f) }, { TEXT("larch"), FLinearColor(0.22f, 0.15f, 0.08f) },
			{ TEXT("mahog"), FLinearColor(0.15f, 0.065f, 0.035f) }, { TEXT("oak"), FLinearColor(0.17f, 0.12f, 0.07f) },
			{ TEXT("woak"), FLinearColor(0.20f, 0.15f, 0.09f) }, { TEXT("teak"), FLinearColor(0.18f, 0.115f, 0.055f) },
			{ TEXT("sabicu"), FLinearColor(0.13f, 0.07f, 0.04f) }, { TEXT("live"), FLinearColor(0.14f, 0.10f, 0.06f) } };
		for (const auto& E : T) if (W == FName(E.Key)) { Out = E.Value; return true; }
		return false;
	}
}

void AAntilliaShip::ApplyClassStats()
{
	// Historischer Entwurf ueberschreibt Klasse, Masse, Kanonen, Nation
	const FShipDesignRow* Design = (DesignTable && !ShipDesign.IsNone()) ? DesignTable->FindRow<FShipDesignRow>(ShipDesign, TEXT("ApplyClassStats")) : nullptr;
	if (Design)
	{
		ShipClass = Design->ShipClass;
		Nation = Design->Nation;
		Launched = Design->Launched;
		ShipName = Design->DisplayName;
	}
	if (!ForceNation.IsNone()) Nation = ForceNation;

	const FShipClassRow* C = ShipTable ? ShipTable->FindRow<FShipClassRow>(ShipClass, TEXT("ApplyClassStats")) : nullptr;
	const FWoodRow* F = WoodTable ? WoodTable->FindRow<FWoodRow>(FrameWood, TEXT("ApplyClassStats")) : nullptr;
	const FWoodRow* P = WoodTable ? WoodTable->FindRow<FWoodRow>(PlankWood, TEXT("ApplyClassStats")) : nullptr;
	if (!C) return;

	const FWoodRow Default;
	if (!F) F = &Default;
	if (!P) P = &Default;

	const float LengthM = (Design && Design->Length > 0.f) ? Design->Length : C->Length;
	const float BeamM = (Design && Design->Beam > 0.f) ? Design->Beam : C->Beam;
	const float DraftM = C->Draft * LengthM / FMath::Max(C->Length, 1.f);
	const int32 Guns = (Design && Design->Guns > 0) ? Design->Guns : C->Guns;
	const float SizeFactor = LengthM / FMath::Max(C->Length, 1.f);
	HullLengthM = LengthM;
	HullBeamM = BeamM;
	HullDraftM = DraftM;
	GunCount = Guns;
	// Kaliber: Hauptbatterie. Schwere Fregatten und Linienschiffe der Entwuerfe richten sich nach der Klasse.
	GunCaliber = C->Caliber;
	CrewSize = (Design && Design->Crew > 0) ? Design->Crew : C->Crew;
	CargoTons = FMath::Max(1, FMath::RoundToInt(C->Cargo * SizeFactor * SizeFactor));

	// Gleiche Formeln wie im Browser-Prototyp: Spanten tragen mehr zur Struktur bei, Beplankung mehr zur Panzerung.
	MaxHull = C->Hull * SizeFactor * SizeFactor * (F->HullMul * 0.6f + P->HullMul * 0.4f);
	ArmorValue = C->Armor * (F->ArmorMul * 0.4f + P->ArmorMul * 0.6f);
	MaxSpeedKnots = C->SpeedKn * (F->SpeedMul + P->SpeedMul) * 0.5f;
	TurnRateDeg = C->TurnRate * (F->TurnMul + P->TurnMul) * 0.5f;
	bForeAftRig = (C->Rig == TEXT("gaff") || C->Rig == TEXT("lateen"));

	// Kollisionsbox an Schiffsgroesse anpassen (Meter -> cm)
	Collision->SetBoxExtent(FVector(LengthM * 50.f, BeamM * 50.f, DraftM * 100.f));
	CameraBoom->TargetArmLength = FMath::Max(3000.f, LengthM * 180.f);

	UStaticMesh* Model = (!bAlwaysGenerate && !Design && !C->Mesh.IsNull()) ? C->Mesh.LoadSynchronous() : nullptr;
	if (!Model && !bAlwaysGenerate && !Design && HullMesh->GetStaticMesh() && HullMesh->GetStaticMesh()->GetName() != TEXT("Cube"))
	{
		Model = HullMesh->GetStaticMesh(); // im Editor gesetztes Modell behalten
	}

	if (Model)
	{
		HullMesh->SetStaticMesh(Model);
		HullMesh->SetVisibility(true);
		Generator->ClearAllMeshSections();
		Generator->SetVisibility(false);
		return;
	}

	// Schiffswerft im Code
	HullMesh->SetVisibility(false);
	Generator->SetVisibility(true);
	{
		// Diagnose: -AntilliaShadowTest=1 schaltet den Schattenwurf des ganzen Schiffs ab
		int32 ShadowTest = 0;
		if (FParse::Value(FCommandLine::Get(), TEXT("AntilliaShadowTest="), ShadowTest) && ShadowTest == 1) Generator->SetCastShadow(false);
	}
	if (!Generator->WoodMaterial) Generator->WoodMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_ShipWood.M_ShipWood"));
	if (!Generator->HullMaterial) Generator->HullMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_ShipHull.M_ShipHull"));
	if (!Generator->FoamMaterial) Generator->FoamMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Foam.M_Foam"));
	// Segeltuch mit Bahnen, Naehten und Reffbaendern; das alte M_Sail (nur Farbe) nur noch als Rueckfall
	if (!Generator->SailMaterial || Generator->SailMaterial->GetName() == TEXT("M_Sail"))
	{
		if (UMaterialInterface* Cloth = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_SailCloth.M_SailCloth"))) Generator->SailMaterial = Cloth;
	}
	if (!Generator->SailMaterial) Generator->SailMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Sail.M_Sail"));
	if (!Generator->FlagMaterial) Generator->FlagMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Flag.M_Flag"));

	FShipBuildParams Bp;
	Bp.Length = LengthM;
	Bp.Beam = BeamM;
	Bp.Draft = DraftM;
	Bp.Guns = Guns;
	Bp.Masts = C->Masts;
	Bp.Rig = C->Rig;
	Bp.GunDecks = Guns >= 50 ? C->Decks : (Guns >= 28 ? 1 : 0);
	Bp.Castle = C->Rig == TEXT("galleon") ? 1.f : (Launched < 1720 ? 0.6f : 0.25f);
	Bp.Year = Launched;
	Bp.Style = ShipClass;
	Bp.Paint = PaintForNation(Nation, Launched);
	ApplyPaintChoice(Bp.Paint); // eigener Anstrich aus der Werft
	AsWoodTint(PlankWood, Bp.Paint.Deck); // Deck im Holz der Beplankung
	Bp.Seed = GetTypeHash(ShipDesign.IsNone() ? ShipClass : ShipDesign);
	{
		// Flagge nach Nation und Epoche (Frankreich: Lilienbanner bis 1790, danach Trikolore)
		FString FlagName = Nation.ToString();
		if (Nation == TEXT("FRA") && Launched < 1790) FlagName = TEXT("FRA_Royal");
		const FString Path = FString::Printf(TEXT("/Game/Textures/Flags/T_Flag_%s.T_Flag_%s"), *FlagName, *FlagName);
		Bp.FlagTexture = LoadObject<UTexture2D>(nullptr, *Path);
		Bp.PennantTexture = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Textures/Flags/T_Pennant.T_Pennant"));
	}
	Generator->BuildShip(Bp);
	{
		int32 ShadowTest = 0;
		FParse::Value(FCommandLine::Get(), TEXT("AntilliaShadowTest="), ShadowTest);
		if (ShadowTest == 2) { Generator->SetMeshSectionVisible(2, false); Generator->SetMeshSectionVisible(3, false); Generator->SetMeshSectionVisible(6, false); }
		if (ShadowTest == 3) Generator->SetMeshSectionVisible(3, false);
		if (ShadowTest == 4) Generator->SetMeshSectionVisible(2, false);
		if (ShadowTest == 5 && Generator->GetRiggingMesh()) Generator->GetRiggingMesh()->SetVisibility(false);
		if (ShadowTest == 6) { Generator->SetMeshSectionVisible(4, false); }
		if (ShadowTest == 7) Generator->SetMeshSectionVisible(6, false);
	}
}

bool AAntilliaShip::YardBuildParams(const FYardOffer& O, FName Plank, FShipBuildParams& Bp) const
{
	const FShipClassRow* C = ShipTable ? ShipTable->FindRow<FShipClassRow>(O.ShipClass, TEXT("Werft")) : nullptr;
	const FShipDesignRow* D = DesignTable ? DesignTable->FindRow<FShipDesignRow>(O.Design, TEXT("Werft")) : nullptr;
	if (!C) return false;
	const float LengthM = (D && D->Length > 0.f) ? D->Length : C->Length;
	const int32 Guns = (D && D->Guns > 0) ? D->Guns : C->Guns;
	const int32 Year = D ? D->Launched : 1715;
	Bp.Length = LengthM;
	Bp.Beam = (D && D->Beam > 0.f) ? D->Beam : C->Beam;
	Bp.Draft = C->Draft * LengthM / FMath::Max(C->Length, 1.f);
	Bp.Guns = Guns;
	Bp.Masts = C->Masts;
	Bp.Rig = C->Rig;
	Bp.GunDecks = Guns >= 50 ? C->Decks : (Guns >= 28 ? 1 : 0);
	Bp.Castle = C->Rig == TEXT("galleon") ? 1.f : (Year < 1720 ? 0.6f : 0.25f);
	Bp.Year = Year;
	Bp.Style = O.ShipClass;
	Bp.Paint = PaintForNation(Nation, Year); // gebaut wird unter der eigenen Flagge
	ApplyPaintChoice(Bp.Paint);
	AsWoodTint(Plank, Bp.Paint.Deck);
	Bp.Seed = GetTypeHash(O.Design);
	FString FlagName = Nation.ToString();
	if (Nation == TEXT("FRA") && Year < 1790) FlagName = TEXT("FRA_Royal");
	const FString Path = FString::Printf(TEXT("/Game/Textures/Flags/T_Flag_%s.T_Flag_%s"), *FlagName, *FlagName);
	Bp.FlagTexture = LoadObject<UTexture2D>(nullptr, *Path);
	Bp.PennantTexture = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Textures/Flags/T_Pennant.T_Pennant"));
	return true;
}

float AAntilliaShip::RelativeWindDeg() const
{
	const UAntilliaWindSubsystem* Wind = GetWorld() ? GetWorld()->GetSubsystem<UAntilliaWindSubsystem>() : nullptr;
	const float From = Wind ? Wind->GetWindFromDeg() : 70.f;
	// 0 = Bug zeigt in den Wind, 180 = Wind genau von achtern
	return FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, From);
}

float AAntilliaShip::GetPointOfSailFactor() const
{
	// Zerschossene Segel und Notmasten: das Schiff laeuft schlechter an den Wind (Polare um einige Grad verschoben)
	const float Rel = RelativeWindDeg();
	const float Pen = (Damage ? Damage->GetPointingPenaltyDeg() : 0.f) - Mods.UpwindDeg; // Verbesserungen (Takelage) laufen hoeher an den Wind
	const float Abs = FMath::Abs(Rel);
	return AntilliaRules::Polar(FMath::Sign(Rel) * (Abs < 150.f ? FMath::Max(0.f, Abs - Pen * (150.f - Abs) / 150.f) : Abs), bForeAftRig);
}

FText AAntilliaShip::GetPointOfSailName() const
{
	const float A = FMath::Abs(RelativeWindDeg());
	if (A < 40.f)  return NSLOCTEXT("Antillia", "PoS0", "im Wind");
	if (A < 70.f)  return NSLOCTEXT("Antillia", "PoS1", "am Wind");
	if (A < 110.f) return NSLOCTEXT("Antillia", "PoS2", "halber Wind");
	if (A < 155.f) return NSLOCTEXT("Antillia", "PoS3", "raumschots");
	return NSLOCTEXT("Antillia", "PoS4", "vor dem Wind");
}

void AAntilliaShip::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	// Eingaben werden in HandleInput direkt abgefragt.
}

void AAntilliaShip::SetTimeScale(float Scale)
{
	// Alle Schiffe laufen im Zeitraffer mit, nicht nur das eigene
	for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It) It->TimeScaleCache = Scale;
	for (TActorIterator<AAntilliaTimeOfDay> It(GetWorld()); It; ++It)
	{
		It->TimeScale = Scale;
	}
}

void AAntilliaShip::SwitchToNextShip(APlayerController* PC)
{
	// Auf See mit eigener Flotte: nur zwischen den eigenen Schiffen wechseln; das neue wird Flaggschiff,
	// das alte segelt als Begleiter an dessen Platz in der Linie weiter
	if (Team == 0 && GetPlayerFleet().Num() > 1)
	{
		TArray<AAntilliaShip*> Fleet = GetPlayerFleet(); // Flaggschiff (dieses) zuerst
		AAntilliaShip* Next = Fleet[1];
		const int32 Idx = Next->FleetIndex;
		Next->FleetIndex = 0;
		// Das bisherige Flaggschiff reiht sich hinten ein, die anderen ruecken auf
		for (AAntilliaShip* S : Fleet) if (S != this && S != Next && S->FleetIndex > Idx) --S->FleetIndex;
		FleetIndex = Fleet.Num() - 1;
		LineSpacing = 22500.f;
		bPlayerFleet = true;
		bPortOpen = false;
		bYardOpen = false;
		bAnchored = false;
		RudderInput = 0.f;
		const float Scale0 = TimeScaleCache;
		PC->Possess(Next);
		Next->bShowDebugHud = true;
		bShowDebugHud = false;
		Next->TimeScaleCache = Scale0;
		Next->bAnchored = false;
		return;
	}

	// Testgefecht: alle Schiffe in fester Reihenfolge (nach Name), damit Tab immer gleich durchschaltet
	TArray<AAntilliaShip*> Ships;
	for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It) Ships.Add(*It);
	if (Ships.Num() < 2) return;
	Ships.Sort([](const AAntilliaShip& A, const AAntilliaShip& B) { return A.GetName() < B.GetName(); });
	AAntilliaShip* Next = Ships[(Ships.IndexOfByKey(this) + 1) % Ships.Num()];

	bAnchored = true;
	RudderInput = 0.f;
	const float Scale = TimeScaleCache;
	PC->Possess(Next);
	Next->bShowDebugHud = true;
	Next->TimeScaleCache = Scale;
}

void AAntilliaShip::HandleInput(float DeltaSeconds)
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) { RudderInput = 0.f; return; }
	if (SaveLoadTick(PC)) { RudderInput = 0.f; return; } // geladen: evtl. ist jetzt ein anderes Schiff das Flaggschiff
	if (bTitleOpen) { TitleTick(PC, DeltaSeconds); RudderInput = 0.f; return; }

	if (HandlePortInput(PC)) { RudderInput = 0.f; return; }
	if (HandleChartInput(PC)) return; // Rudergaenger steuert bei offener Karte weiter (Ruder dort gesetzt)
	if (HandleSoundInput(PC, DeltaSeconds)) { RudderInput = 0.f; return; }
	if (IsBattleMode()) { HandleBattleCommand(PC, DeltaSeconds); return; } // Flottenkommando statt Direktsteuerung

	// Ruder: A/D (oder Pfeiltasten)
	RudderInput = 0.f;
	if (PC->IsInputKeyDown(EKeys::A) || PC->IsInputKeyDown(EKeys::Left))  RudderInput -= 1.f;
	if (PC->IsInputKeyDown(EKeys::D) || PC->IsInputKeyDown(EKeys::Right)) RudderInput += 1.f;
	// Manuelles Ruder hebt den Kurs auf, sonst steuert der Rudergaenger zum Ziel auf der Seekarte
	if (RudderInput != 0.f) bHasCourse = false;
	else if (bHasCourse) RudderInput = CourseRudder(DeltaSeconds * TimeScaleCache);

	// Segel: W mehr, S weniger
	if (PC->WasInputKeyJustPressed(EKeys::W) || PC->WasInputKeyJustPressed(EKeys::Up))
	{
		Sails = Sails == ESailSetting::Furled ? ESailSetting::Battle : ESailSetting::Full;
	}
	if (PC->WasInputKeyJustPressed(EKeys::S) || PC->WasInputKeyJustPressed(EKeys::Down))
	{
		Sails = Sails == ESailSetting::Full ? ESailSetting::Battle : ESailSetting::Furled;
	}

	// Verholen: H bringt die Boote aus (nur bei wenig Fahrt) oder holt sie wieder ein
	if (PC->WasInputKeyJustPressed(EKeys::H))
	{
		if (bTowing) SetTowing(false, TEXT("Befehl"));
		else if (SpeedKnots >= 3.f) { if (GEngine) GEngine->AddOnScreenDebugMessage(22, 4.f, FColor(240, 140, 110), TEXT("Zu viel Fahrt fuer die Boote (unter 3 kn)")); }
		else if (EnemyNear(200000.f)) { if (GEngine) GEngine->AddOnScreenDebugMessage(22, 4.f, FColor(240, 140, 110), TEXT("Feind in Sicht: keine Boote aussetzen")); }
		else SetTowing(true, TEXT("Befehl"));
	}

	// Anker: G wirft oder lichtet den Anker (X ist Kettenkugeln)
	if (PC->WasInputKeyJustPressed(EKeys::G))
	{
		bAnchored = !bAnchored;
	}
	// B: Enterhaken werfen (Gegner unter 40 m, weniger als 3 kn Fahrt gegeneinander)
	if (PC->WasInputKeyJustPressed(EKeys::B) && !IsBoarding())
	{
		if (AAntilliaShip* C = BoardCandidate.Get()) StartBoarding(C);
		else if (GEngine) GEngine->AddOnScreenDebugMessage(23, 4.f, FColor(240, 210, 120), BoardHint.IsEmpty() ? FString(TEXT("Kein Gegner nah genug zum Entern")) : BoardHint);
	}

	// Tab: das naechste Schiff auf der Karte uebernehmen (das alte geht vor Anker)
	if (PC->WasInputKeyJustPressed(EKeys::Tab))
	{
		SwitchToNextShip(PC);
		return;
	}

	// Gefecht: Q Backbord-, E Steuerbord-Breitseite; Munition Z/X/C/V
	if (Gunnery && !IsWorldMap())
	{
		auto FireSide = [this](int32 Side)
		{
			// Auf den naechsten Gegner querab richten, sonst flach auf ca. 300 m
			const AAntilliaShip* Target = Gunnery->FindTarget(Side, 150000.f);
			FVector Aim = FVector::ZeroVector;
			if (Target)
			{
				Aim = Target->GetActorLocation();
				Aim.Z += Gunnery->Ammo == EAmmoType::Chain ? Target->GetDeckHeightCm() + 900.f : Target->GetDeckHeightCm() * 0.4f;
			}
			Gunnery->FireBroadside(Side, Aim, Target != nullptr);
		};
		if (PC->WasInputKeyJustPressed(EKeys::Q)) FireSide(-1);
		if (PC->WasInputKeyJustPressed(EKeys::E)) FireSide(1);
		if (PC->WasInputKeyJustPressed(EKeys::Z)) Gunnery->SetAmmo(EAmmoType::Round);
		if (PC->WasInputKeyJustPressed(EKeys::X)) Gunnery->SetAmmo(EAmmoType::Chain);
		if (PC->WasInputKeyJustPressed(EKeys::C)) Gunnery->SetAmmo(EAmmoType::Grape);
		if (PC->WasInputKeyJustPressed(EKeys::V)) Gunnery->SetAmmo(EAmmoType::Double);
	}

	// Zeitraffer 1/2/3
	if (PC->WasInputKeyJustPressed(EKeys::One))   SetTimeScale(1.f);
	if (PC->WasInputKeyJustPressed(EKeys::Two))   SetTimeScale(4.f);
	if (PC->WasInputKeyJustPressed(EKeys::Three)) SetTimeScale(16.f);

	// Gefechtskamera (R): ueber die eigene Schulter auf den naechsten Gegner, so dass beide Schiffe im Bild sind
	{
		static const bool bCamParam = FParse::Param(FCommandLine::Get(), TEXT("AntilliaBattleCam"));
		if (PC->WasInputKeyJustPressed(EKeys::R)) bBattleCam = !bBattleCam;
		if (bCamParam) bBattleCam = true;
		const AAntilliaShip* Foe = nullptr;
		if (bBattleCam)
		{
			float Best = 300000.f;
			for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
			{
				if (*It == this || !It->Damage || It->Damage->bSinking || !UAntilliaCareer::AreHostile(this, *It)) continue;
				const float D = (float)FVector::Dist2D(It->GetActorLocation(), GetActorLocation());
				if (D < Best) { Best = D; Foe = *It; }
			}
		}
		if (Foe)
		{
			const FVector To = Foe->GetActorLocation() - GetActorLocation();
			const float Rel = FRotator::NormalizeAxis((float)To.Rotation().Yaw - (float)GetActorRotation().Yaw);
			const FRotator Want(-9.f, Rel, 0.f);
			CameraBoom->SetRelativeRotation(FMath::RInterpTo(CameraBoom->GetRelativeRotation(), Want, DeltaSeconds, 1.5f));
			const float WantArm = FMath::Clamp((float)To.Size2D() * 0.3f, HullLengthM * 180.f, 30000.f);
			CameraBoom->TargetArmLength = FMath::FInterpTo(CameraBoom->TargetArmLength, WantArm, DeltaSeconds, 1.5f);
			bBattleCamActive = true;
		}
		else if (bBattleCamActive)
		{
			// Zurueck hinter das Schiff
			bBattleCamActive = false;
			CameraBoom->SetRelativeRotation(FRotator(-18.f, 0.f, 0.f));
			CameraBoom->TargetArmLength = FMath::Max(3000.f, HullLengthM * 180.f);
		}
	}
	// Feste Kamera fuer Testbilder: -AntilliaCam=Gier_Neigung_ArmInMetern[_VersatzNachVornInMetern]
	{
		static FString CamStr;
		static const bool bCamFix = FParse::Value(FCommandLine::Get(), TEXT("AntilliaCam="), CamStr);
		TArray<FString> Pp;
		if (bCamFix && !bBattleCamActive && CamStr.ParseIntoArray(Pp, TEXT("_")) >= 3)
		{
			CameraBoom->SetRelativeRotation(FRotator(FCString::Atof(*Pp[1]), FCString::Atof(*Pp[0]), 0.f));
			CameraBoom->TargetArmLength = FCString::Atof(*Pp[2]) * 100.f;
			if (Pp.Num() >= 4) CameraBoom->SetRelativeLocation(FVector(FCString::Atof(*Pp[3]) * 100.f, 0.f, CameraBoom->GetRelativeLocation().Z));
			CameraBoom->bEnableCameraLag = false;
		}
	}

	// Weltkarte und Gefecht in der Karibik: Zeiger sichtbar, rechts kurz = Kurs, rechts/Mitte ziehen = drehen, Rad = Zoom
	if (WorldTerrain.IsValid() || IsWorldMap() || IsBattleMode())
	{
		HandleWorldMouse(PC, DeltaSeconds);
		static const bool bCamFixed = FString(FCommandLine::Get()).Contains(TEXT("AntilliaCam="));
		if (!bCamFixed && !bBattleCamActive) WorldCameraTick(PC, DeltaSeconds);
		return;
	}
	// Kamera: rechte Maustaste halten und ziehen, Mausrad zoomt
	if (PC->IsInputKeyDown(EKeys::RightMouseButton))
	{
		float DX = 0.f, DY = 0.f;
		PC->GetInputMouseDelta(DX, DY);
		FRotator R = CameraBoom->GetRelativeRotation();
		R.Yaw += DX * 2.f;
		R.Pitch = FMath::Clamp(R.Pitch + DY * 2.f, -75.f, -3.f);
		CameraBoom->SetRelativeRotation(R);
	}
	if (PC->WasInputKeyJustPressed(EKeys::MouseScrollUp))
	{
		CameraBoom->TargetArmLength = FMath::Max(1200.f, CameraBoom->TargetArmLength * 0.88f);
	}
	if (PC->WasInputKeyJustPressed(EKeys::MouseScrollDown))
	{
		CameraBoom->TargetArmLength = FMath::Min(40000.f, CameraBoom->TargetArmLength * 1.14f);
	}
}

void AAntilliaShip::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	HandleInput(DeltaSeconds);
	SeaRepairTick(DeltaSeconds);
	WorldScaleTick();


	// Kielwasser-Spur fuer die Kiellinie
	TrailTimer += DeltaSeconds * TimeScaleCache;
	if (TrailTimer > 1.5f)
	{
		TrailTimer = 0.f;
		Trail.Add(GetActorLocation());
		if (Trail.Num() > 300) Trail.RemoveAt(0);
	}
	// Kielwasser fuer die Schlachtlinie (auch das direkt gesteuerte Flaggschiff): Hintermaenner wenden an derselben Stelle
	// und fahren, wenn sie zurueckhaengen, der Spur nach statt ueber Untiefen abzukuerzen
	if (IsBattleMode() && (CmdWake.Num() == 0 || FVector::Dist2D(CmdWake.Last(), GetActorLocation()) > 1500.f)) { CmdWake.Add(GetActorLocation()); if (CmdWake.Num() > 160) CmdWake.RemoveAt(0); }
	if ((!IsPlayerControlled() || IsBattleMode()) && bAIControl && (Team != 0 || !ShipRole.IsNone() || bPlayerFleet || IsBattleMode()) && !bAnchored) UpdateAI(DeltaSeconds * TimeScaleCache);

	// Schadenstest (-AntilliaWreckTest=<Entwurf>): nach 5 s bricht der Grossmast dieses Schiffs,
	// dazu Treffer an Steuerbord unter der Wasserlinie -> es laeuft voll, kraengt und sinkt.
	if (Damage && !bWreckTestDone)
	{
		static FString WreckKey;
		static const bool bParsed = FParse::Value(FCommandLine::Get(), TEXT("AntilliaWreckTest="), WreckKey);
		if (!bParsed || WreckKey.IsEmpty() || ShipDesign != FName(*WreckKey)) bWreckTestDone = true;
		else bWreckTarget = true;
		if (bWreckTarget && GetWorld()->GetTimeSeconds() > 5.f)
		{
			bWreckTestDone = true;
			Damage->DebugBreakMast(1, 0.4f, FVector(0.f, 1.f, 0.f));
			const FVector Ext = Collision->GetUnscaledBoxExtent();
			for (int32 i = 0; i < 30; ++i)
			{
				const FVector P(FMath::FRandRange(-0.6f, 0.6f) * Ext.X, Ext.Y * 0.95f, -FMath::FRandRange(20.f, 120.f));
				Damage->ApplyHit(P, FVector(0.f, -1.f, -0.05f), 32.f, 40000.f, EAmmoType::Round);
			}
			UE_LOG(LogTemp, Display, TEXT("[Gefecht] Schadenstest %s: %s"), *ShipName.ToString(), *Damage->GetStatusText());
		}
	}

	// Gefechtsprotokoll fuer Tests (-AntilliaBattleLog): alle 10 Spielsekunden Zustand jedes Gefechtsschiffs
	if (Damage && (Team != 0 || bWreckTarget || IsPlayerSide() || !ShipRole.IsNone()))
	{
		static const bool bBattleLog = FParse::Param(FCommandLine::Get(), TEXT("AntilliaBattleLog"));
		if (bBattleLog)
		{
			BattleLogTimer += DeltaSeconds;
			LogFrames += 1; LogRealSeconds += FApp::GetDeltaTime(); // FPS als Mittel ueber das Intervall, nicht ein Einzelbild
			if (BattleLogTimer >= 10.f)
			{
				BattleLogTimer = 0.f;
				const double AvgFps = LogFrames / FMath::Max(LogRealSeconds, 1e-3);
				LogFrames = 0; LogRealSeconds = 0.0;
				UE_LOG(LogTemp, Display, TEXT("[Gefecht] t=%.0f fps=%.0f (Spiel %.1f ms, Render %.1f ms, GPU %.1f ms) %s (Team %d) x=%.0f y=%.0f Kurs %.0f Wind %.0f %.1f kn KI=%s%s | %s | %s"),
					GetWorld()->GetTimeSeconds(), AvgFps,
					FPlatformTime::ToMilliseconds(GGameThreadTime), FPlatformTime::ToMilliseconds(GRenderThreadTime), FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()), *ShipName.ToString(), Team, GetActorLocation().X, GetActorLocation().Y,
					GetActorRotation().Yaw, RelativeWindDeg(), SpeedKnots, *AIState, bGrounded ? TEXT(" AUF GRUND") : TEXT(""),
					*Damage->GetStatusText(), Gunnery ? *Gunnery->GetStatusText() : TEXT("-"));
			}
		}
	}

	const float Dt = DeltaSeconds * TimeScaleCache;
	const UAntilliaWindSubsystem* Wind = GetWorld()->GetSubsystem<UAntilliaWindSubsystem>();
	const float WindKn = Wind ? Wind->GetWindKnots() : 14.f;

	// --- Fahrt ---
	const float SailFactor = Sails == ESailSetting::Full ? 1.f : (Sails == ESailSetting::Battle ? 0.65f : 0.f);
	const float WindFactor = FMath::Clamp(WindKn / 14.f, 0.25f, 1.35f);
	const float DamageFactor = Damage ? Damage->GetSpeedFactor() : 1.f;
	// Gestrichene Flagge: beidrehen; sinkend: keine Fahrt mehr
	const bool bOutOfAction = Damage && Damage->IsOutOfAction();
	float TargetKn = (bAnchored || bOutOfAction) ? 0.f : MaxSpeedKnots * GetPointOfSailFactor() * SailFactor * WindFactor * DamageFactor * Mods.Speed;
	UpdateTowing(Dt, TargetKn);
	bOutOfActionCache = bOutOfAction;
	UpdateTowBoats(Dt);
	if (bTowing && !bAnchored && !bOutOfAction) TargetKn = FMath::Max(TargetKn, GetTowKnots());
	// Entern: die Schiffe liegen vertaeut beieinander und treiben aus
	UpdateBoarding(Dt);
	const bool bBoardLocked = IsBoarding();
	if (bBoardLocked) { TargetKn = 0.f; RudderInput = 0.f; }
	if (Damage) HullPoints = MaxHull * Damage->GetHullFraction();
	// Grosse Schiffe beschleunigen traeger
	const float Accel = TargetKn > SpeedKnots ? 0.35f : 0.5f;
	SpeedKnots = FMath::FInterpTo(SpeedKnots, TargetKn, Dt, Accel);
	if (bBoardLocked) SpeedKnots = FMath::FInterpTo(SpeedKnots, 0.f, Dt, 0.8f);

	// --- Ruder und Drehung ---
	const float RudderHealth = Damage ? FMath::Max(Damage->Rudder, 0.15f) : 1.f;
	Rudder = FMath::FInterpTo(Rudder, (bOutOfAction ? 0.f : RudderInput) * RudderHealth, Dt, 2.5f);
	// ohne Fahrt kaum Ruderwirkung; beim Schleppen ziehen die Boote den Bug in die gewuenschte Richtung
	const float Steerage = bTowing ? FMath::Max(0.6f, FMath::Clamp(SpeedKnots / 4.f, 0.15f, 1.f)) : FMath::Clamp(SpeedKnots / 4.f, 0.15f, 1.f);
	// In den Wind geraten ("in irons"): ohne Fahrt wirkt das Ruder nicht. Wie damals Vorsegel back setzen: der Wind
	// drueckt den Bug herum, bis das Schiff abfaellt und wieder Fahrt aufnimmt. Im Test lag sonst die Victory
	// nach dem Wenden minutenlang mit dem Bug im Wind fest.
	float IronsYaw = 0.f;
	if (!bAnchored && !bOutOfAction && !bTowing && Sails != ESailSetting::Furled && SpeedKnots < 2.f)
	{
		const float RelW = RelativeWindDeg();
		if (FMath::Abs(RelW) < (bForeAftRig ? 40.f : 55.f)) IronsYaw = -(RelW >= 0.f ? 1.f : -1.f) * TurnRateDeg * 0.5f;
	}
	const float Handling = (Damage ? Damage->GetHandlingFactor() : 1.f) * Mods.Turn; // Ausbildung und Haende an den Brassen
	YawRate = FMath::FInterpTo(YawRate, Rudder * TurnRateDeg * Steerage * Handling + IronsYaw, Dt, 1.5f * Handling);

	FRotator Rot = GetActorRotation();
	Rot.Yaw += YawRate * Dt;
	// Am Warpanker schwingt der Bug zum Anker herum (Richtung tiefes Wasser)
	if (bTowing && !KedgeDir.IsNearlyZero()) { Rot.Yaw = FMath::FixedTurn((float)Rot.Yaw, (float)KedgeDir.Rotation().Yaw, 4.f * Dt); YawRate = 0.f; }
	Rot.Pitch = 0.f;
	Rot.Roll = 0.f;
	SetActorRotation(Rot);

	FVector Move = Rot.Vector() * SpeedKnots * KnotsToCmPerSec * Dt * (IsPlayerControlled() ? TravelTestMul : 1.f);
	FVector Loc = GetActorLocation();
	Loc.Z = SeaLevel;

	// Grundberuehrung nach der Seekarte: Kiel am Bug unter dem Meeresboden -> das Schiff sitzt fest und kommt nicht weiter
	// in das Flache. Drehen und Zurueckfallen ins Tiefe bleibt moeglich. Vorher schob die Kollision den Rumpf bis auf den Strand.
	if (!bTerrainSearched)
	{
		bTerrainSearched = true;
		for (TActorIterator<AAntilliaWorldTerrain> It(GetWorld()); It; ++It) { WorldTerrain = *It; break; }
	}
	if (AAntilliaWorldTerrain* Ter = WorldTerrain.Get())
	{
		const FVector Bow = Loc + Move + Rot.Vector() * HullLengthM * 45.f;
		const float Keel = SeaLevel - HullDraftM * 100.f;
		const float BedAhead = Ter->GetHeightAt(FVector2D(Bow.X, Bow.Y));
		const float BedHere = Ter->GetHeightAt(FVector2D(Loc.X + Rot.Vector().X * HullLengthM * 45.f, Loc.Y + Rot.Vector().Y * HullLengthM * 45.f));
		bGrounded = BedAhead > Keel && BedAhead >= BedHere;
		if (bGrounded)
		{
			Move = FVector::ZeroVector;
			SpeedKnots *= FMath::Pow(0.05f, Dt);
			if (SpeedKnots < 0.05f) SpeedKnots = 0.f;
		}
		GroundTime = bGrounded ? GroundTime + Dt : 0.f;
		// KI-Schiffe (nicht das gesteuerte Flaggschiff): nach 3 s Segel back, das Schiff treibt langsam achteraus ins Tiefere,
		// solange dort genug Wasser ist. Vorher drehte ein festgelaufener Begleiter 100 s mit 0,7 kn auf der Stelle.
		if (bGrounded && GroundTime > 3.f && !IsPlayerControlled() && !bTowing)
		{
			const FVector Stern = Loc - Rot.Vector() * HullLengthM * 60.f;
			if (Ter->GetHeightAt(FVector2D(Stern.X, Stern.Y)) < Keel)
				Move = -Rot.Vector() * 1.5f * KnotsToCmPerSec * Dt;
		}
		// Warpanker: die Boote bringen den Anker ins tiefe Wasser, die Mannschaft holt das Schiff daran heraus, auch
		// achteraus oder seitlich (die Richtung sucht UpdateTowing)
		if (bTowing && !KedgeDir.IsNearlyZero()) { SpeedKnots = GetTowKnots() * 0.6f; Move = KedgeDir * SpeedKnots * KnotsToCmPerSec * Dt; }
	}
	FHitResult Hit;
	SetActorLocation(Loc + Move, true, &Hit);
	bHitBlocked = Hit.bBlockingHit;
	if (Hit.bBlockingHit)
	{
		if (Cast<AAntilliaShip>(Hit.GetActor()) && bBoardLocked) { SetActorLocation(Loc + Move, false); } // vertaeut: kein Wegdruecken
		else if (Cast<AAntilliaShip>(Hit.GetActor()))
		{
			// Zwei Schiffe aneinander: vorher blieben sie fuer immer verkeilt (jedes Bild Fahrt * 0.3). Jetzt treiben sie
			// langsam auseinander und reiben dabei Fahrt ab, wie zwei Rumpfe, die sich gegenseitig wegdruecken.
			AddActorWorldOffset(Hit.Normal.GetSafeNormal2D() * 60.f * Dt, false);
			SpeedKnots *= FMath::Pow(0.5f, Dt);
		}
		else if (WorldTerrain.IsValid() && (!bGrounded || GroundTime > 3.f || (bTowing && !KedgeDir.IsNearlyZero())) && !Move.IsNearlyZero())
		{
			// Kollision mit dem Gelaende, aber die Seekarte sagt: unter dem Bug ist genug Wasser. Dann darf das Schiff
			// weiter (z. B. rueckwaerts oder seitlich vom Ufer weg). Sonst blieb ein festgelaufenes Schiff fuer immer am
			// Ufer kleben, auch beim Verholen (Test -AntilliaWarpTest).
			SetActorLocation(Loc + Move, false);
		}
		else SpeedKnots *= 0.3f; // auf Grund gelaufen
	}

	if (bBoardLocked) ApplyBoardLock(Dt);

	// --- Seegang und Kraengung (nur Optik) ---
	SwellTime += Dt;
	const float Rel = RelativeWindDeg();
	const float SideWind = FMath::Sin(FMath::DegreesToRadians(Rel)); // + Wind von Steuerbord
	const float TargetHeel = -SideWind * SailFactor * FMath::Clamp(WindKn / 20.f, 0.f, 1.2f) * (bForeAftRig ? 9.f : 6.f) - YawRate * 0.5f;
	Heel = FMath::FInterpTo(Heel, TargetHeel, Dt, 0.8f);

	const float S = SwellScale;
	float Bob = (FMath::Sin(SwellTime * 0.9f) * 22.f + FMath::Sin(SwellTime * 1.7f + 1.f) * 9.f) * S;
	float PitchWave = (FMath::Sin(SwellTime * 0.8f + 0.6f) * 1.6f + FMath::Sin(SwellTime * 1.9f) * 0.5f) * S;
	float RollWave = (FMath::Sin(SwellTime * 0.65f + 2.f) * 2.2f + FMath::Sin(SwellTime * 1.4f) * 0.7f) * S;

	// Auf den echten Wellen des Ozeans reiten: Wasserhoehe an Bug, Heck und beiden Seiten abfragen.
	// Sonst laufen die Wellen ueber die Bordwand und man sieht den Rumpf durchs Wasser schimmern.
	if (!WaterBody.IsValid())
	{
		for (TActorIterator<AWaterBody> It(GetWorld()); It; ++It) { WaterBody = It->GetWaterBodyComponent(); break; }
	}
	if (UWaterBodyComponent* WB = WaterBody.Get())
	{
		const FVector Ext = Collision->GetUnscaledBoxExtent();
		const FVector Fwd = GetActorForwardVector(), Right = GetActorRightVector(), C = GetActorLocation();
		auto WaterZ = [WB](const FVector& P, float Fallback)
		{
			FVector Surf, Normal, Vel; float Depth = 0.f;
			return WB->GetWaterSurfaceInfoAtLocation(P, Surf, Normal, Vel, Depth) ? (float)Surf.Z : Fallback;
		};
		const float Zb = WaterZ(C + Fwd * Ext.X * 0.75f, SeaLevel), Zs = WaterZ(C - Fwd * Ext.X * 0.75f, SeaLevel);
		const float Zp = WaterZ(C - Right * Ext.Y * 0.9f, SeaLevel), Zr = WaterZ(C + Right * Ext.Y * 0.9f, SeaLevel);
		const float Zm = WaterZ(C, SeaLevel);
		const float TargetZ = (Zb + Zs + Zp + Zr + 2.f * Zm) / 6.f - SeaLevel;
		const float TargetPitch = FMath::RadiansToDegrees(FMath::Atan2(Zb - Zs, Ext.X * 1.5f));
		const float TargetRoll = -FMath::RadiansToDegrees(FMath::Atan2(Zr - Zp, Ext.Y * 1.8f));
		// Schwere Schiffe folgen den Wellen gedaempft
		WaveZ = FMath::FInterpTo(WaveZ, TargetZ, DeltaSeconds, 3.f);
		WavePitch = FMath::FInterpTo(WavePitch, TargetPitch, DeltaSeconds, 2.f);
		WaveRoll = FMath::FInterpTo(WaveRoll, TargetRoll, DeltaSeconds, 2.f);
		Bob = WaveZ + Bob * 0.25f;
		PitchWave = WavePitch + PitchWave * 0.25f;
		RollWave = WaveRoll + RollWave * 0.25f;
	}

	// Wasser im Schiff: tiefer liegen, Schlagseite, Trimm; beim Untergang Kentern oder ueber den Bug wegsacken
	float SinkZ = 0.f, ListDeg = 0.f, TrimDeg = 0.f, Calm = 1.f;
	if (Damage)
	{
		SinkZ = Damage->GetSinkOffset();
		ListDeg = Damage->GetListDeg();
		TrimDeg = Damage->GetTrimDeg();
		Calm = 1.f - 0.7f * Damage->GetSinkProgress(); // ein volles Wrack rollt traeger
		if (Damage->GetSinkProgress() > 0.4f) Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	MotionRoot->SetRelativeLocationAndRotation(FVector(0.f, 0.f, Bob * Calm + SinkZ), FRotator(PitchWave * Calm - TrimDeg, 0.f, Heel + RollWave * Calm + ListDeg));

	// Segel: Rahen brassen, Fuellung nach Kurs zum Wind
	if (Generator && Generator->IsVisible())
	{
		const float Brace = FMath::Clamp(-FMath::Sign(Rel) * (180.f - FMath::Abs(Rel)) * 0.4f, -35.f, 35.f);
		const float Fill0 = FMath::Abs(Rel) < 35.f ? -0.3f : FMath::Clamp(GetPointOfSailFactor() * WindFactor, 0.15f, 1.f);
		const float Fill = bStudioLuff ? 0.04f : Fill0;
		const float SetAmount = Sails == ESailSetting::Full ? 1.f : (Sails == ESailSetting::Battle ? 0.65f : 0.f);
		Generator->UpdateSails(Brace, Fill, SetAmount, Rel);
		Generator->UpdateWake(SpeedKnots);
		Generator->UpdateLOD();
		// Stueckpforten: auf See zu, im Gefecht offen mit ausgerannten Kanonen
		Generator->SetPortsOpen(IsBattleMode() || bStudioPortsOpen);
		Generator->SetSternName(ShipName.ToString());
	}

	// Brand und Explosion sichtbar machen
	if (Damage)
	{
		if (UAntilliaBattleFX* FX = GetWorld()->GetSubsystem<UAntilliaBattleFX>())
		{
			const FVector Deck = GetActorLocation() + FVector(0.f, 0.f, GetDeckHeightCm() + 150.f + SinkZ);
			if (Damage->Fire > 0.f && !Damage->bSinking) FX->AddFireSmoke(Deck + GetActorForwardVector() * FMath::FRandRange(-0.3f, 0.3f) * HullLengthM * 100.f, Damage->Fire, DeltaSeconds);
			if (Damage->bExploded && !bExplosionShown)
			{
				bExplosionShown = true;
				FX->AddExplosion(Deck, FMath::Clamp(HullLengthM / 50.f, 0.4f, 1.5f));
			}
		}
	}

	if (bShowDebugHud) DrawDebugHud();
}

void AAntilliaShip::DrawDebugHud() const
{
	if (!GEngine || !IsPlayerControlled() || IsBattleMode()) return;
	const UAntilliaWindSubsystem* Wind = GetWorld()->GetSubsystem<UAntilliaWindSubsystem>();
	FString Time;
	for (TActorIterator<AAntilliaTimeOfDay> It(GetWorld()); It; ++It) { Time = It->GetDateText().ToString(); break; }

	static const TCHAR* SailNames[] = { TEXT("Gerefft"), TEXT("Gefechtssegel"), TEXT("Volle Segel") };
	const FString Line = FString::Printf(TEXT("%s  |  %.1f kn  |  %s  |  %s  |  Wind %s %.0f kn aus %.0f\u00B0  |  Ruder %+.0f%%  |  %s  |  Zeit x%.0f"),
		*ShipName.ToString(), SpeedKnots, SailNames[(int32)Sails], *GetPointOfSailName().ToString(),
		Wind ? *Wind->GetWindDescription().ToString() : TEXT("-"), Wind ? Wind->GetWindKnots() : 0.f,
		Wind ? FMath::Fmod(Wind->GetWindFromDeg() + 360.f, 360.f) : 0.f, Rudder * 100.f, *Time, TimeScaleCache);
	GEngine->AddOnScreenDebugMessage(1, 0.f, FColor(235, 220, 170), Line);
	GEngine->AddOnScreenDebugMessage(2, 0.f, FColor(180, 200, 210),
		TEXT("A/D Ruder  |  W/S Segel  |  Q/E Breitseite Bb/Stb  |  Z Rund, X Ketten, C Kartaetschen, V Doppel  |  G Anker  |  Tab naechstes Schiff  |  1/2/3 Zeitraffer"));
	if (Damage) GEngine->AddOnScreenDebugMessage(3, 0.f, FColor(230, 170, 150), Damage->GetStatusText());
	if (Gunnery) GEngine->AddOnScreenDebugMessage(4, 0.f, FColor(200, 210, 170), Gunnery->GetStatusText());
}

void AAntilliaShip::UpdateAI(float DeltaSeconds)
{
	// Linientaktik um 1800:
	// - Linienschiffe fahren in Kiellinie, jedes im Kielwasser seines Vordermanns, etwa eine Kabellaenge Abstand.
	// - Das Spitzenschiff fuehrt die Linie an den Gegner heran und dann parallel zu ihm (auf ca. 300-400 m).
	// - Fregatten fahren nicht in der Linie, sondern auf der dem Feind abgewandten Seite (Signale wiederholen).
	// - Niemand steuert in den Wind: Rahsegler kommen nur ca. 65 Grad, Gaffelschiffe ca. 50 Grad an den Wind.
	if (!Damage || !Generator) return;
	if (Damage->IsOutOfAction())
	{
		RudderInput = 0.f;
		AIState = Damage->bStruck ? TEXT("Flagge gestrichen") : TEXT("sinkt");
		return;
	}
	if (IsBoarding())
	{
		RudderInput = 0.f;
		Sails = ESailSetting::Furled;
		AIState = bBoardAttacker ? TEXT("entert") : TEXT("wird geentert");
		return;
	}
	TickChaseIgnore(DeltaSeconds);
	const UAntilliaWindSubsystem* Wind = GetWorld()->GetSubsystem<UAntilliaWindSubsystem>();
	const float WindFrom = Wind ? Wind->GetWindFromDeg() : 70.f;
	const float NoGo = bForeAftRig ? 50.f : 65.f;
	const float MyYaw = (float)GetActorRotation().Yaw;
	const FVector Me = GetActorLocation();

	TArray<AAntilliaShip*> OwnLine, OwnAll, Enemies;
	for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
	{
		AAntilliaShip* Other = *It;
		if (!Other->Damage || Other->Damage->IsOutOfAction()) continue;
		if (UAntilliaCareer::AreHostile(this, Other))
		{
			// Auf See nur Gegner in Sichtweite (5 km); im Testgefecht alle
			const float Do = (float)FVector::Dist2D(Other->GetActorLocation(), GetActorLocation());
			// aufgegebene Jagd: das Ziel 10 Minuten nicht mehr verfolgen, ausser es kommt von selbst nah heran
			if (Team > 0 || (Do < 500000.f && !(IsChaseIgnored(Other) && Do > 150000.f))) Enemies.Add(Other);
		}
		else if (Other == this || (Other->Team == Team && (Team > 0 || Other->Nation == Nation)))
		{
			OwnAll.Add(Other);
			if (Other->IsLineShip() && !Other->bAnchored) OwnLine.Add(Other);
		}
	}

	// Lage des Gegners
	FVector EnemyCenter = FVector::ZeroVector, EnemyHeading = FVector::ZeroVector;
	for (const AAntilliaShip* E : Enemies) { EnemyCenter += E->GetActorLocation(); EnemyHeading += E->GetActorForwardVector(); }
	const bool bEnemy = Enemies.Num() > 0;
	if (bEnemy) EnemyCenter /= Enemies.Num();
	// Flottenkommando im Gefecht: Befehle des Spielers gehen vor (AntilliaCommand.cpp)
	const bool bCmd = IsBattleMode() && IsPlayerSide() && (CmdOrder != 0 || !bCmdFree);

	// Keine Gegner auf See: Reise fortsetzen
	// Begleiter der eigenen Flotte folgen dem Flaggschiff in Kiellinie, auch ohne Gegner
	const bool bEscort = bPlayerFleet && !IsPlayerControlled() && !IsBattleMode();
	if (!bEnemy && Team == 0 && !bEscort && !bCmd)
	{
		UpdateVoyage(DeltaSeconds);
		return;
	}

	// Kurs fuer ein fuehrendes Schiff: heran, dann parallel
	auto LeadCourse = [&](float& OutYaw, FString& OutState)
	{
		if (!bEnemy) { OutYaw = MyYaw; OutState = TEXT("haelt Kurs"); return; }
		const FVector To = EnemyCenter - Me;
		const float Dist = (float)To.Size2D();
		const float BearingYaw = (float)To.Rotation().Yaw;
		const float EnemyYaw = EnemyHeading.IsNearlyZero() ? BearingYaw : (float)EnemyHeading.Rotation().Yaw;
		// Parallel zum Gegner: gleiche oder Gegenrichtung, je nachdem was naeher am eigenen Kurs liegt
		// Richtung entlang der feindlichen Linienachse: die zuletzt gewaehlte beibehalten (Hysterese). Vorher wurde jedes Bild
		// die zum eigenen Kurs naechste genommen; wendete der Gegner, kippte auch unsere Wahl, und beide Spitzenschiffe
		// drehten im Test immer wieder umeinander herum.
		const float RefYaw = bHasLeadParallel ? LeadParallelYaw : MyYaw;
		float Parallel = EnemyYaw;
		if (FMath::Abs(FMath::FindDeltaAngleDegrees(RefYaw, EnemyYaw + 180.f)) < FMath::Abs(FMath::FindDeltaAngleDegrees(RefYaw, EnemyYaw))) Parallel = EnemyYaw + 180.f;
		// Nach dem Passieren auf Gegenkurs liegt der Gegner achteraus: die Linie wendet nacheinander
		// (das Spitzenschiff dreht, die Hinterleute folgen seinem Kielwasser) und greift auf gleichem Kurs erneut an
		{
			const FVector ParDirNow = FRotator(0.f, Parallel, 0.f).Vector();
			if ((float)FVector::DotProduct(To, ParDirNow) < -30000.f) Parallel += 180.f;
		}
		LeadParallelYaw = FRotator::NormalizeAxis(Parallel);
		bHasLeadParallel = true;
		const float TowardSign = FMath::Sign(FMath::FindDeltaAngleDegrees(Parallel, BearingYaw));
		if (Dist > 150000.f) { OutYaw = Parallel + TowardSign * 40.f; OutState = TEXT("naehert sich dem Gegner"); return; }

		// Gefechtsabstand quer zur Linie messen (nicht zur Mitte der feindlichen Linie, die liegt schraeg voraus/achteraus):
		// Ziel 300-400 m, wie bei den meisten Linienschlachten (Nahkampf "Rah an Rah" war die Ausnahme)
		const AAntilliaShip* Nearest = nullptr;
		float NearestD = TNumericLimits<float>::Max();
		for (const AAntilliaShip* E : Enemies)
		{
			const float De = (float)FVector::Dist2D(E->GetActorLocation(), Me);
			if (De < NearestD) { NearestD = De; Nearest = E; }
		}
		const FVector ParDir = FRotator(0.f, Parallel, 0.f).Vector();
		const FVector ParRight(-ParDir.Y, ParDir.X, 0.f); // Steuerbord dieses Kurses
		const FVector ToN = Nearest ? Nearest->GetActorLocation() - Me : To;
		const float Lateral = (float)FVector::DotProduct(ToN, ParRight);
		const float Gap = FMath::Abs(Lateral);
		const float Side = Lateral >= 0.f ? 1.f : -1.f;
		constexpr float WantGap = 35000.f;
		OutYaw = Parallel + Side * FMath::Clamp((Gap - WantGap) / 15000.f * 20.f, -25.f, 35.f);
		OutState = Gap > WantGap + 15000.f ? TEXT("naehert sich dem Gegner") : (Gap < WantGap - 10000.f ? TEXT("vergroessert Abstand") : TEXT("im Gefecht, parallel zum Gegner"));
	};

	float DesiredYaw = MyYaw;
	ESailSetting WantSails = ESailSetting::Battle;
	AAntilliaShip* Ahead = nullptr;

	if (bCmd) CommandSteer(MyYaw, WindFrom, NoGo, DesiredYaw, WantSails, AIState);
	else if (ShipRole == TEXT("Trader") && bEnemy)
	{
		// Handelsschiff: abdrehen und mit allem Tuch fliehen
		const AAntilliaShip* Near = Enemies[0];
		for (const AAntilliaShip* E : Enemies) if (FVector::Dist2D(E->GetActorLocation(), Me) < FVector::Dist2D(Near->GetActorLocation(), Me)) Near = E;
		DesiredYaw = (float)(Me - Near->GetActorLocation()).Rotation().Yaw;
		WantSails = ESailSetting::Full;
		AIState = FString::Printf(TEXT("flieht vor %s"), *Near->ShipName.ToString());
	}
	else if ((Team > 0 && IsLineShip()) || bEscort)
	{
		if (bEscort)
		{
			// Vordermann: der Begleiter mit dem naechstkleineren Platz, sonst das Flaggschiff
			for (AAntilliaShip* O : GetPlayerFleet())
			{
				if (O == this) break;
				Ahead = O;
			}
		}
		else for (AAntilliaShip* O : OwnLine)
		{
			if (O != this && O->LineIndex < LineIndex && (!Ahead || O->LineIndex > Ahead->LineIndex)) Ahead = O;
		}
		if (!Ahead)
		{
			LeadCourse(DesiredYaw, AIState);
			AIState = TEXT("Spitzenschiff: ") + AIState;
			// Hoch am Wind oder auf dem Weg zum Gegner reichen Gefechtssegel nicht: mehr Tuch setzen,
			// sonst kriecht die ganze Linie mit 1-2 Knoten und die Hinterleute laufen auf
			if (SpeedKnots < 3.5f || AIState.Contains(TEXT("naehert"))) WantSails = ESailSetting::Full;
		}
		else
		{
			// Station im Kielwasser des Vordermanns: auf seiner Spur eine Kabellaenge zurueck
			FVector Station = Ahead->GetActorLocation() - Ahead->GetActorForwardVector() * LineSpacing;
			int32 StationIdx = -1;
			{
				float Walked = 0.f;
				FVector Prev = Ahead->GetActorLocation();
				for (int32 i = Ahead->Trail.Num() - 1; i >= 0; --i)
				{
					const float Seg = (float)FVector::Dist2D(Prev, Ahead->Trail[i]);
					if (Walked + Seg >= LineSpacing)
					{
						Station = FMath::Lerp(Prev, Ahead->Trail[i], (LineSpacing - Walked) / FMath::Max(Seg, 1.f));
						StationIdx = i;
						break;
					}
					Walked += Seg;
					Prev = Ahead->Trail[i];
				}
			}
			const FVector ToStation = Station - Me;
			const float StationDist = (float)ToStation.Size2D();
			const float AheadYaw = (float)Ahead->GetActorRotation().Yaw;
			// Weit weg: direkt hin; nahe: Kurs des Vordermanns plus kleine Korrektur
			const float Blend = FMath::Clamp((StationDist - 3000.f) / 12000.f, 0.f, 1.f);
			const float Correction = FMath::Clamp(FMath::FindDeltaAngleDegrees(AheadYaw, (float)ToStation.Rotation().Yaw), -25.f, 25.f) * FMath::Clamp(StationDist / 6000.f, 0.f, 1.f);
			DesiredYaw = AheadYaw + Correction + FMath::FindDeltaAngleDegrees(AheadYaw + Correction, (float)ToStation.Rotation().Yaw) * Blend; // Winkel ueber den kurzen Weg mischen
			// Im Kielwasser bleiben: dem Weg des Vordermanns folgen statt direkt auf die Station zu halten. Wendet die Linie,
			// laeuft jeder Hinterlemann erst bis zum Wendepunkt weiter und dreht dort (Wenden nacheinander). Vorher schnitten
			// die Hinterleute die Kurve ab, liefen dem zurueckkommenden Spitzenschiff in die Seite und verkeilten sich.
			if (StationIdx > 0)
			{
				const TArray<FVector>& T = Ahead->Trail;
				int32 Best = -1; float BestD = TNumericLimits<float>::Max();
				for (int32 i = 0; i <= StationIdx; ++i)
				{
					const float D = (float)FVector::Dist2D(T[i], Me);
					if (D < BestD) { BestD = D; Best = i; }
				}
				if (Best >= 0 && BestD < 30000.f)
				{
					const float LookAhead = FMath::Max(6000.f, BestD * 1.5f);
					FVector Aim = Station, P = T[Best];
					float W = 0.f;
					for (int32 i = Best + 1; i < T.Num(); ++i)
					{
						const float S = (float)FVector::Dist2D(P, T[i]);
						if (W + S >= LookAhead) { Aim = FMath::Lerp(P, T[i], (LookAhead - W) / FMath::Max(S, 1.f)); break; }
						W += S; P = T[i];
					}
					DesiredYaw = (float)(Aim - Me).Rotation().Yaw;
				}
			}
			// Ist die Station vor mir (zu weit zurueck) -> mehr Segel, hinter mir (aufgelaufen) -> weniger
			const float Along = (float)FVector::DotProduct(ToStation, GetActorForwardVector());
			// Nur bremsen, wenn der Vordermann vor uns in gleicher Richtung laeuft. Beim Wenden kommt er auf
			// Gegenkurs dicht vorbei; vorher bargen die Hinterleute dann alle Segel, lagen mit 0 kn fest und
			// konnten ohne Fahrt nicht mehr drehen (im Test minutenlang).
			const bool bSameWay = FMath::Abs(FMath::FindDeltaAngleDegrees(MyYaw, AheadYaw)) < 70.f;
			const bool bAheadInFront = (float)FVector::DotProduct(Ahead->GetActorLocation() - Me, GetActorForwardVector()) > 0.f;
			// Abstand zum Vordermann hat Vorrang vor der Station: sonst setzten die Hinterleute nach dem Wenden
			// volle Segel (Station "voraus") und liefen bis auf 30-70 m auf
			const float GapAhead = (float)FVector::Dist2D(Me, Ahead->GetActorLocation());
			if (bSameWay && bAheadInFront && GapAhead < LineSpacing * 0.85f) WantSails = ESailSetting::Furled; // 0.75/0.9 ergab im Test im Mittel nur 110-150 m
			else if (bSameWay && bAheadInFront && GapAhead < LineSpacing) WantSails = ESailSetting::Battle;
			// Auf dem Weg zum Wendepunkt (noch Gegenkurs), waehrend der Vordermann dort langsam abfaellt: nicht mit vollen
			// Segeln heranstuermen. Im Test kroch die beschaedigte Bucentaure nach der Wende mit 1 kn hoch am Wind, und die
			// Trinidad lief mit Kurs auf den Wendepunkt bis auf 25 m an sie heran.
			// Nur wenn er wirklich vor dem Bug liegt: kommt das gewendete Spitzenschiff seitlich auf Gegenkurs vorbei
			// (Kontermarsch), weiterlaufen. Sonst lagen Temeraire und Bellerophon eine Minute lang still.
			else if (!bSameWay && FMath::Abs(FMath::FindDeltaAngleDegrees(MyYaw, (float)(Ahead->GetActorLocation() - Me).Rotation().Yaw)) < 30.f)
			{
				if (GapAhead < LineSpacing * 0.5f) WantSails = ESailSetting::Furled;
				else if (GapAhead < LineSpacing) WantSails = ESailSetting::Battle;
				else if (Along > 4000.f) WantSails = ESailSetting::Full;
			}
			else if (Along > 4000.f) WantSails = ESailSetting::Full;
			else if (bSameWay && Along < -4000.f) WantSails = ESailSetting::Furled;
			AIState = FString::Printf(TEXT("Linie Platz %d, %.0f m hinter %s"), (bEscort ? FleetIndex : LineIndex) + 1, (float)FVector::Dist2D(Me, Ahead->GetActorLocation()) / 100.f, *Ahead->ShipName.ToString());
		}
	}
	else
	{
		if (OwnLine.Num() > 0 && bEnemy && Team > 0)
		{
			// Unterstuetzung: auf der abgewandten Seite der eigenen Linie, auf Hoehe ihrer Mitte
			FVector LineCenter = FVector::ZeroVector, LineFwd = FVector::ZeroVector;
			for (const AAntilliaShip* L : OwnLine) { LineCenter += L->GetActorLocation(); LineFwd += L->GetActorForwardVector(); }
			LineCenter /= OwnLine.Num();
			LineFwd = LineFwd.GetSafeNormal2D();
			FVector Away = (LineCenter - EnemyCenter).GetSafeNormal2D();
			const FVector Station = LineCenter + Away * 45000.f;
			const FVector ToStation = Station - Me;
			const float LineYaw = LineFwd.IsNearlyZero() ? MyYaw : (float)LineFwd.Rotation().Yaw;
			const float Blend = FMath::Clamp(((float)ToStation.Size2D() - 5000.f) / 15000.f, 0.f, 1.f);
			DesiredYaw = LineYaw + FMath::FindDeltaAngleDegrees(LineYaw, (float)ToStation.Rotation().Yaw) * Blend;
			const float Along = (float)FVector::DotProduct(ToStation, GetActorForwardVector());
			WantSails = Along > 6000.f ? ESailSetting::Full : (Along < -6000.f ? ESailSetting::Furled : ESailSetting::Battle);
			AIState = TEXT("Wiederholer auf der abgewandten Seite");
		}
		else
		{
			// Einzelschiff oder nur Fregatten: selbst den Gegner angreifen
			LeadCourse(DesiredYaw, AIState);
		}
	}

	// Auf See: ein fernes Ziel (ueber 1,5 km) abfangen statt hinterherzufahren; aussichtslose Jagd abbrechen
	if (bEnemy && Team == 0 && !bEscort && !Ahead && !bCmd && ShipRole != TEXT("Trader"))
	{
		AAntilliaShip* Tgt = nullptr;
		float Dn = TNumericLimits<float>::Max();
		for (AAntilliaShip* E : Enemies) { const float D = (float)FVector::Dist2D(E->GetActorLocation(), Me); if (D < Dn) { Dn = D; Tgt = E; } }
		if (Tgt && Dn > 150000.f)
		{
			float Y = DesiredYaw; FString S;
			UpdateChase(Tgt, DeltaSeconds, Y, S);
			DesiredYaw = Y; AIState = S; WantSails = ESailSetting::Full;
		}
		else ChaseTarget = nullptr;
	}

	// Entern: Piraten (und weit ueberlegene Einzelschiffe auf See) gehen laengsseits, wenn es sich lohnt
	if (bEnemy && !bEscort && !bCmd && Team == 0 && ShipRole != TEXT("Trader"))
	{
		float BY = DesiredYaw; ESailSetting BS = WantSails; FString BState;
		if (BoardingApproach(Enemies, BY, BS, BState)) { DesiredYaw = BY; WantSails = BS; AIState = BState; }
	}

	// Begleiter: mindestens 150 m zu jedem Schiff der eigenen Flotte, das vor uns liegt (nicht nur zum Vordermann).
	// Im Test lief die Cruizer bis auf 28 m an das Flaggschiff heran.
	if (bEscort)
	{
		for (AAntilliaShip* O : GetPlayerFleet())
		{
			if (O == this) continue;
			const FVector ToO = O->GetActorLocation() - Me;
			if ((float)ToO.Size2D() < 15000.f && FVector::DotProduct(ToO, GetActorForwardVector()) > 0.f)
			{
				WantSails = ESailSetting::Furled;
				DesiredYaw = MyYaw + (FVector::DotProduct(ToO, GetActorRightVector()) >= 0.f ? -35.f : 35.f);
				AIState += FString::Printf(TEXT(" (Abstand zu %s halten)"), *O->ShipName.ToString());
				break;
			}
		}
	}

	// Ziel im Wind: aufkreuzen (Spitzenschiffe, Einzelfahrer, Piraten; nicht wer im Kielwasser folgt)
	BeatTurnTime -= DeltaSeconds;
	if (!bTowing && !Ahead && !bEscort && !(bCmd && CmdOrder == 3))
	{
		float Dist = 100000.f;
		for (const AAntilliaShip* E : Enemies) Dist = FMath::Min(Dist, (float)FVector::Dist2D(E->GetActorLocation(), Me));
		bool bBeat = false;
		DesiredYaw = BeatCourse(DesiredYaw, Dist, WindFrom, DeltaSeconds, bBeat);
		if (bBeat) AIState += FString::Printf(TEXT(" (kreuzt auf, %s, %d Wenden)"), BeatSide > 0 ? TEXT("Backbordbug") : TEXT("Steuerbordbug"), BeatTacks);
	}

	// Untiefen meiden (auf See): liegt auf dem Wunschkurs zu flaches Wasser, den naechsten freien und segelbaren Kurs
	// waehlen. Vorher liefen Piraten im Gefecht vor Port Royal auf Grund.
	if (Team == 0)
	{
		bool bAvoided = false;
		DesiredYaw = SteerClearOfShoals(DesiredYaw, WindFrom, bTowing ? 0.f : NoGo + 6.f, DeltaSeconds, bAvoided);
		if (bAvoided) AIState += TEXT(" (Untiefe voraus)");
	}
	// Schleppende Schiffe muessen nicht kreuzen; ist der Wunschkurs wieder segelbar, Boote einholen
	if (bTowing && bAutoTow && TowTime > 60.f && FMath::Abs(FMath::FindDeltaAngleDegrees(DesiredYaw, WindFrom)) >= NoGo + 16.f) SetTowing(false, TEXT("Kurs wieder segelbar"));
	if (!bTowing)
	// Nicht in den Wind steuern
	{
		const float Rel = FMath::FindDeltaAngleDegrees(DesiredYaw, WindFrom);
		// "Voll und bei": ein paar Grad Luft zur Grenze. Genau an der Grenze pendelten Schiffe um 55 Grad am Wind
		// und krochen mit gut 1 kn (Polare 0.52 statt 0.72 bei 70 Grad).
		const float Limit = NoGo + 6.f;
		if (FMath::Abs(Rel) < Limit)
		{
			DesiredYaw = WindFrom - (Rel >= 0.f ? 1.f : -1.f) * Limit;
			AIState += TEXT(" (hoch am Wind)");
		}
	}

	// Drehen: bei grossen Kursaenderungen nicht durch den Wind wenden, sondern halsen
	float Delta = FMath::FindDeltaAngleDegrees(MyYaw, DesiredYaw);
	// Den ganzen Drehbogen pruefen (vorher nur seine Mitte): fuehrt er durch den Wind, andersherum drehen (halsen)
	if (FMath::Abs(Delta) > 30.f)
	{
		bool bThroughWind = false;
		for (float S = 0.15f; S < 1.f; S += 0.15f)
		{
			if (FMath::Abs(FMath::FindDeltaAngleDegrees(MyYaw + Delta * S, WindFrom)) < NoGo - 10.f) { bThroughWind = true; break; }
		}
		if (bThroughWind && !MayTackThroughWind()) Delta -= FMath::Sign(Delta) * 360.f; // halsen; nach einem Kreuzschlag darf gewendet werden
	}
	RudderInput = FMath::Clamp(Delta / 25.f, -1.f, 1.f);

	// Zusammenstoesse vermeiden: Schiff direkt voraus -> abdrehen, Segel nur kuerzen, wenn es vor uns herlaeuft.
	// Vorher wurden hier immer alle Segel geborgen. Im Test drehte die Victory um und lag dann bug an bug
	// mit der Temeraire: beide sahen das andere Schiff voraus, beide bargen die Segel, beide lagen mit 0 kn
	// fest (ohne Fahrt keine Ruderwirkung) und kamen nie wieder frei.
	for (const AAntilliaShip* O : OwnAll)
	{
		if (O == this) continue;
		const FVector To = O->GetActorLocation() - Me;
		const float D = (float)To.Size2D();
		if (D > HullLengthM * 250.f) continue;
		const float Ang = FMath::FindDeltaAngleDegrees(MyYaw, (float)To.Rotation().Yaw);
		if (FMath::Abs(Ang) < 30.f)
		{
			const float Facing = FMath::Abs(FMath::FindDeltaAngleDegrees(MyYaw, (float)O->GetActorRotation().Yaw));
			if (Facing > 90.f)
			{
				// Entgegenkommend: Ausweichregel, beide nach Steuerbord, mit Fahrt (sonst wirkt das Ruder nicht)
				RudderInput = 1.f;
				WantSails = ESailSetting::Battle;
			}
			else
			{
				// Er laeuft vor uns her: zur Seite halten, nur ganz nah die Segel bergen
				RudderInput = FMath::Clamp(RudderInput - FMath::Sign(Ang == 0.f ? 1.f : Ang) * 0.8f, -1.f, 1.f);
				// Liegt er still, bringt Segelbergen nichts: mit Fahrt drumherum steuern
				WantSails = (D < HullLengthM * 130.f && O->SpeedKnots > 1.f) ? ESailSetting::Furled : ESailSetting::Battle;
			}
		}
	}
	// Ohne Fahrt wirkt das Ruder nicht: muss das Schiff noch drehen, nicht mit geborgenen Segeln liegen bleiben
	if (WantSails == ESailSetting::Furled && SpeedKnots < 1.5f && FMath::Abs(Delta) > 20.f) WantSails = ESailSetting::Battle;
	Sails = WantSails;
}

bool AAntilliaShip::HandlePortInput(APlayerController* PC)
{
	UAntilliaEconomy* Eco = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr;
	if (!Eco) return false;
	UpdateFleetCargo();
	SyncHolds();
	FleetTestTick(PC);
	LiveryTest(PC);
	CrewTest(PC);
	HomeTest(PC);
	EncounterTest(PC);
	BattleCmdTest(PC);
	RepairTest(PC);
	TavernTest(PC);
	EquipTest(PC);
	YardTest(PC);
	StudioTest(PC);
	WorldTest(PC);
	// Gefecht (geladen): Aufstellung, Lage, Ende und Bericht
	if (BattleTick(PC, GetWorld()->GetDeltaSeconds())) return true;
	if (CheckShipLost(PC, GetWorld()->GetDeltaSeconds())) return true;
	if (IsBattleMode()) return false;
	// Weltkarte: Begegnung mit fremden Schiffen
	if (HandleEncounterInput(PC)) return true;
	CheckEncounter(GetWorld()->GetDeltaSeconds());

	// Automatischer Handelstest ohne Tastatur (offscreen): -AntilliaTradeTest=<Zielhafen>
	// 8 s: im naechsten Hafen einlaufen, 30 Zucker kaufen; 25 s: zum Zielhafen versetzen; 30 s: allen Zucker verkaufen.
	{
		static FString TestTarget;
		static const bool bTradeTest = FParse::Value(FCommandLine::Get(), TEXT("AntilliaTradeTest="), TestTarget);
		const float T = GetWorld()->GetTimeSeconds();
		if (bTradeTest && TradeTestStep < 5)
		{
			auto Report = [&](const TCHAR* What)
			{
				UE_LOG(LogTemp, Display, TEXT("[Handel] %s: Hafen %s, Kasse %d Taler, Zucker an Bord %d, Laderaum %d/%d, %s"), What,
					NearPort.IsValid() ? *NearPort->PortName.ToString() : TEXT("-"), Eco->Gold, Eco->Cargo.FindRef(TEXT("sugar")), Eco->GetCargoUsed(), Eco->CargoCapacity, *Eco->LastTradeText);
			};
			if (TradeTestStep == 0 && T > 8.f && NearPort.IsValid())
			{
				bPortOpen = true; bAnchored = true; MarketSel = 0; ++TradeTestStep;
				Report(TEXT("Eingelaufen"));
			}
			else if (TradeTestStep == 1 && T > 10.f)
			{
				for (int32 k = 0; k < 3; ++k) Eco->Buy(NearPort->PortId, TEXT("sugar"), 10);
				++TradeTestStep;
				Report(TEXT("Gekauft"));
			}
			else if (TradeTestStep == 2 && T > 25.f)
			{
				bPortOpen = false;
				for (TActorIterator<AAntilliaPort> It(GetWorld()); It; ++It)
				{
					if (It->PortId == FName(*TestTarget)) { SetActorLocation(It->Anchorage); NearPort = *It; PortCheckTimer = 0.f; }
				}
				++TradeTestStep;
			}
			else if (TradeTestStep == 3 && T > 30.f && NearPort.IsValid())
			{
				bPortOpen = true; bAnchored = true;
				const TArray<FPortMarketEntry> M = Eco->GetMarket(NearPort->PortId);
				for (int32 i = 0; i < M.Num(); ++i) if (M[i].Good == TEXT("sugar")) MarketSel = i;
				Report(TEXT("Am Ziel"));
				++TradeTestStep;
			}
			else if (TradeTestStep == 4 && T > 32.f)
			{
				Eco->Sell(NearPort->PortId, TEXT("sugar"), 1000);
				++TradeTestStep;
				Report(TEXT("Verkauft"));
			}
		}
	}

	// Testablauf Laufbahn ohne Tastatur: -AntilliaSeaTest
	// 95 s Pirat streicht, Spieler laeuft heran, 97 s Prise; 100 s Port Royal Kaperbrief; 110 s Tortuga schwarze Flagge;
	// 124 s Port Royal verweigert, Begnadigung; 128 s Angriff auf ein niederlaendisches Schiff -> gesucht
	{
		static const bool bSeaTest = FParse::Param(FCommandLine::Get(), TEXT("AntilliaSeaTest"));
		UAntilliaCareer* Car = GetGameInstance()->GetSubsystem<UAntilliaCareer>();
		const float T = GetWorld()->GetTimeSeconds();
		auto FindPort = [&](const TCHAR* Id) -> AAntilliaPort*
		{
			for (TActorIterator<AAntilliaPort> It(GetWorld()); It; ++It) if (It->PortId == FName(Id)) return *It;
			return nullptr;
		};
		auto Status = [&](const TCHAR* What)
		{
			FString W;
			for (const FName& N : Car->Wanted) W += N.ToString() + TEXT(" ");
			UE_LOG(LogTemp, Display, TEXT("[Laufbahn] %s: %s, Flagge %s, Kasse %d, Prisen %d, gesucht von [%s], %s"), What, *Car->GetCareerText().ToString(), *Nation.ToString(), Eco->Gold, Car->Prizes, *W, *Eco->LastTradeText);
		};
		if (bSeaTest && Car && SeaTestStep < 7)
		{
			if (SeaTestStep == 0 && T > 95.f)
			{
				for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
				{
					if (*It != this && It->Nation == TEXT("PIR") && It->Damage && !It->Damage->bSinking)
					{
						It->Damage->bStruck = true;
						const FVector Off = (GetActorLocation() - It->GetActorLocation()).GetSafeNormal2D() * 40000.f;
						SetActorLocation(It->GetActorLocation() + Off);
						PrizeTest = *It;
						UE_LOG(LogTemp, Display, TEXT("[Laufbahn] %s streicht die Flagge, Spieler 400 m daneben"), *It->ShipName.ToString());
						break;
					}
				}
				if (!PrizeTest.IsValid()) UE_LOG(LogTemp, Display, TEXT("[Laufbahn] kein Pirat in der Naehe"));
				++SeaTestStep;
			}
			else if (SeaTestStep == 1 && T > 97.f)
			{
				if (PrizeTest.IsValid()) { UE_LOG(LogTemp, Display, TEXT("[Laufbahn] Prise in Reichweite: %s"), GetPrizeInReach() ? TEXT("ja") : TEXT("nein")); TakePrize(PrizeTest.Get()); }
				Status(TEXT("Nach der Prise"));
				++SeaTestStep;
			}
			else if (SeaTestStep == 2 && T > 100.f)
			{
				if (AAntilliaPort* Pr = FindPort(TEXT("portroyal")))
				{
					SetActorLocation(Pr->Anchorage); NearPort = Pr; SpeedKnots = 0.f;
					bPortOpen = true; bAnchored = true;
					CareerAction(TEXT("Marque"), Pr);
					Status(TEXT("Port Royal, Kaperbrief"));
				}
				++SeaTestStep;
			}
			else if (SeaTestStep == 3 && T > 110.f)
			{
				if (AAntilliaPort* To = FindPort(TEXT("tortuga")))
				{
					SetActorLocation(To->Anchorage); NearPort = To;
					bPortOpen = true; bAnchored = true;
					CareerAction(TEXT("Pirate"), To);
					Status(TEXT("Tortuga, schwarze Flagge"));
				}
				++SeaTestStep;
			}
			else if (SeaTestStep == 4 && T > 124.f)
			{
				if (AAntilliaPort* Pr = FindPort(TEXT("portroyal")))
				{
					bPortOpen = false;
					SetActorLocation(Pr->Anchorage); NearPort = Pr;
					UE_LOG(LogTemp, Display, TEXT("[Laufbahn] Port Royal laesst ein: %s"), Car->IsPortOpen(Pr->Nation, false, false) ? TEXT("ja") : TEXT("nein (verweigert)"));
					if (Eco->Gold < 2000) { UE_LOG(LogTemp, Display, TEXT("[Laufbahn] Testgeld: %d Taler dazu"), 2000 - Eco->Gold); Eco->Gold = 2000; }
					CareerAction(TEXT("Pardon"), Pr);
					Status(TEXT("Begnadigung"));
					UE_LOG(LogTemp, Display, TEXT("[Laufbahn] Port Royal laesst ein: %s"), Car->IsPortOpen(Pr->Nation, false, false) ? TEXT("ja") : TEXT("nein"));
					bAnchored = false; Sails = ESailSetting::Battle;
				}
				++SeaTestStep;
			}
			else if (SeaTestStep == 5 && T > 128.f)
			{
				Car->OnPlayerAttacked(TEXT("NED"));
				Status(TEXT("Nach Angriff auf ein niederlaendisches Schiff"));
				++SeaTestStep;
			}
		}
	}

	// Naechsten Hafen suchen (zweimal pro Sekunde)
	PortCheckTimer -= GetWorld()->GetDeltaSeconds();
	if (PortCheckTimer <= 0.f)
	{
		PortCheckTimer = 0.5f;
		AAntilliaPort* Best = nullptr;
		float BestD = 300000.f; // 3 km
		for (TActorIterator<AAntilliaPort> It(GetWorld()); It; ++It)
		{
			const float Dp = (float)FVector::Dist2D(It->Anchorage, GetActorLocation());
			if (Dp < BestD) { BestD = Dp; Best = *It; }
		}
		NearPort = Best;
		for (TActorIterator<AAntilliaTimeOfDay> It(GetWorld()); It; ++It) { Eco->SyncDay(It->CampaignDay); break; }
	}
	CrewDayTick(NearPort.Get());

	AAntilliaPort* Port = NearPort.Get();
	UAntilliaCareer* Career = GetGameInstance()->GetSubsystem<UAntilliaCareer>();
	const FPortRow* PortRow = (Port && Port->PortTable) ? Port->PortTable->FindRow<FPortRow>(Port->PortId, TEXT("Hafen")) : nullptr;
	const bool bPortOpenToUs = !Career || !Port || Career->IsPortOpen(Port->Nation, PortRow && PortRow->PirateHaven, PortRow && PortRow->FreePort);

	// I: Schiffsbuch (Mannschaft, Vorraete, Kanonen, Schaeden; im Hafen Anheuern)
	if (bLogOpen) return HandleLogInput(PC, Port);
	if (PC->WasInputKeyJustPressed(EKeys::I)) { bLogOpen = true; LogSel = 0; if (Career) Career->CrewNews.Reset(); return true; }

	if (!bPortOpen)
	{
		// Prise: gestrichenes Feindschiff in Reichweite (600 m), T = entern und Prisenbesatzung uebersetzen
		AAntilliaShip* Prize = nullptr;
		for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
		{
			if (*It == this || !It->Damage || !It->Damage->bStruck || It->Damage->bSinking) continue;
			if (FVector::Dist2D(It->GetActorLocation(), GetActorLocation()) < 60000.f) { Prize = *It; break; }
		}
		PrizeInReach = Prize;
		if (Prize && PC->WasInputKeyJustPressed(EKeys::T)) TakePrize(Prize);

		// Gesperrter Hafen: mit L vor der Festung um Begnadigung bitten (sonst kaeme ein Pirat nie mehr hinein)
		if (Port && !bPortOpenToUs && PC->WasInputKeyJustPressed(EKeys::L) && CareerAction(TEXT("Pardon"), Port))
		{
			if (GEngine) GEngine->AddOnScreenDebugMessage(21, 8.f, FColor(240, 210, 120), Eco->LastTradeText);
		}

		// F: einlaufen, wenn langsam genug und der Hafen uns hereinlaesst
		// Weltkarte: E oder Knopf "anlaufen" (wie in der ersten Spielversion), sonst langsam und F
		const bool bEnter = IsWorldMap() ? (PC->WasInputKeyJustPressed(EKeys::E) || bWantEnter) : (SpeedKnots < 2.f && PC->WasInputKeyJustPressed(EKeys::F));
		bWantEnter = false;
		if (Port && bEnter)
		{
			if (!bPortOpenToUs)
			{
				if (GEngine) GEngine->AddOnScreenDebugMessage(21, 6.f, FColor(240, 140, 110), FString::Printf(TEXT("%s verweigert die Einfahrt: die Festung hisst Warnflaggen. L: um Begnadigung bitten (2000 Taler)"), *Port->PortName.ToString()));
				return false;
			}
			bPortOpen = true;
			bAnchored = true;
			if (IsWorldMap()) { ClearCourse(); Sails = ESailSetting::Furled; SpeedKnots = 0.f; FollowPort = nullptr; FollowShip = nullptr; }
			MarketSel = 0;
			Eco->LastTradeText.Reset();
			OnEnterPortCrew(Port);
			SaveGameState(*FString::Printf(TEXT("Einlaufen in %s"), *Port->PortName.ToString()));
		}
		return false;
	}
	if (!Port) { bPortOpen = false; bYardOpen = false; return false; }
	// Hafenbildschirm: Linksklick auf Reiter und Knoepfe (AntilliaPortScreen.cpp)
	if (!IsPortSubmenuOpen())
	{
		SetMouseMode(PC, true);
		if (PC->WasInputKeyJustReleased(EKeys::LeftMouseButton))
		{
			float Mx = 0.f, My = 0.f;
			AAntilliaHUD* H = Cast<AAntilliaHUD>(PC->GetHUD());
			if (H && PC->GetMousePosition(Mx, My)) if (const AAntilliaHUD::FHudButton* B = H->HitButton(FVector2D(Mx, My))) { OnPortButton(B->Id, B->Arg, Port); return true; }
		}
		// Alte Tasten fuehren zu den Reitern
		if (PC->WasInputKeyJustPressed(EKeys::T)) { PortTab = 3; return true; }
		if (PC->WasInputKeyJustPressed(EKeys::Y) || PC->WasInputKeyJustPressed(EKeys::R)) { PortTab = 1; return true; }
		if (PC->WasInputKeyJustPressed(EKeys::G)) { PortTab = 2; return true; }
		if (PC->WasInputKeyJustPressed(EKeys::K) || PC->WasInputKeyJustPressed(EKeys::P) || PC->WasInputKeyJustPressed(EKeys::L)) PortTab = 4;
		if (PC->WasInputKeyJustPressed(EKeys::Tab)) { PortTab = (PortTab + 1) % 5; return true; }
	}

	// Y: Werft (nur in Haefen mit Werft)
	if (bYardOpen) return HandleYardInput(PC, Port);
	// U: Anstrich (Werft), J: eigene Flagge (Segelmacher, in jedem Hafen)
	if (bHomeOpen) return HandleHomeInput(PC, Port);
	if (bRepairOpen) return HandleRepairInput(PC, Port);
	if (bTavernOpen) return HandleTavernInput(PC, Port);
	if (bPaintOpen) return HandlePaintInput(PC, Port);
	if (bFlagOpen) return HandleFlagInput(PC, Port);
	if (PC->WasInputKeyJustPressed(EKeys::U))
	{
		if (GetYardOffers(Port).Num() > 0) { PaintOrig = PaintChoice; bPaintOpen = true; PaintSel = 0; Eco->LastTradeText.Reset(); return true; }
		Eco->LastTradeText = FString::Printf(TEXT("%s hat keine Werft zum Streichen."), *Port->PortName.ToString());
	}
	if (PC->WasInputKeyJustPressed(EKeys::J))
	{
		if (UAntilliaCareer* Car = GetGameInstance()->GetSubsystem<UAntilliaCareer>())
		{
			if (Car->FlagDesign.Num() != UAntilliaCareer::FlagFields) Car->FlagDesign = { 0, 0, 2, 1, 1, 3 };
			FlagOrig = Car->FlagDesign; bFlagOpen = true; FlagSel = 0; Eco->LastTradeText.Reset();
			ApplyCustomFlags();
			return true;
		}
	}
	// V: Heimathafen (einrichten; Lagerhaus und Liegeplatz)
	if (PC->WasInputKeyJustPressed(EKeys::V)) { bHomeOpen = true; HomeSel = 0; Eco->LastTradeText.Reset(); return true; }
	if (PC->WasInputKeyJustPressed(EKeys::R)) { bRepairOpen = true; RepairSel = 0; Eco->LastTradeText.Reset(); return true; }
	if (PC->WasInputKeyJustPressed(EKeys::T)) { bTavernOpen = true; TavernSel = 0; TavernShip = 0; if (Career) Career->CrewNews.Reset(); return true; }
	if (PC->WasInputKeyJustPressed(EKeys::Y))
	{
		if (GetYardOffers(Port).Num() > 0 || GetPlayerFleet().Num() > 1) { bYardOpen = true; YardSel = 0; Eco->LastTradeText.Reset(); return true; }
		Eco->LastTradeText = FString::Printf(TEXT("%s hat keine Werft."), *Port->PortName.ToString());
	}

	// Laufbahn im Hafen: K Kaperbrief dieser Nation (1000 Taler), P unter schwarzer Flagge (nur Piratennest),
	// L wieder freier Haendler (Amnestie, 2000 Taler, nicht bei Piraten)
	if (PC->WasInputKeyJustPressed(EKeys::K)) CareerAction(TEXT("Marque"), Port);
	if (PC->WasInputKeyJustPressed(EKeys::P)) CareerAction(TEXT("Pirate"), Port);
	if (PC->WasInputKeyJustPressed(EKeys::L)) CareerAction(TEXT("Pardon"), Port);

	const int32 NumGoods = Eco->GetMarket(Port->PortId).Num();
	if (PC->WasInputKeyJustPressed(EKeys::Up) || PC->WasInputKeyJustPressed(EKeys::W)) MarketSel = (MarketSel + NumGoods - 1) % FMath::Max(NumGoods, 1);
	if (PC->WasInputKeyJustPressed(EKeys::Down) || PC->WasInputKeyJustPressed(EKeys::S)) MarketSel = (MarketSel + 1) % FMath::Max(NumGoods, 1);
	const bool bMany = PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift);
	const TArray<FPortMarketEntry> Market = Eco->GetMarket(Port->PortId);
	if (Market.IsValidIndex(MarketSel))
	{
		if (PC->WasInputKeyJustPressed(EKeys::B) || PC->WasInputKeyJustPressed(EKeys::Right)) Eco->Buy(Port->PortId, Market[MarketSel].Good, bMany ? 10 : 1);
		if (PC->WasInputKeyJustPressed(EKeys::N) || PC->WasInputKeyJustPressed(EKeys::Left)) Eco->Sell(Port->PortId, Market[MarketSel].Good, bMany ? 10 : 1);
	}
	if (PC->WasInputKeyJustPressed(EKeys::F) || PC->WasInputKeyJustPressed(EKeys::Enter))
	{
		bPortOpen = false;
		bAnchored = false;
	}
	return true;
}

bool AAntilliaShip::HandleChartInput(APlayerController* PC)
{
	// Testablauf ohne Tastatur: -AntilliaChartTest=<Hafen> oeffnet nach 5 s die Karte, setzt Kurs auf den Hafen,
	// schliesst sie nach 15 s und schaltet Zeitraffer 16 ein; alle 30 s eine Zeile ins Log
	{
		static FString ChartTarget;
		static const bool bChartTest = FParse::Value(FCommandLine::Get(), TEXT("AntilliaChartTest="), ChartTarget);
		const float T = GetWorld()->GetTimeSeconds();
		if (bChartTest)
		{
			if (ChartTestStep == 0 && T > 5.f)
			{
				for (TActorIterator<AAntilliaPort> It(GetWorld()); It; ++It)
				{
					if (It->PortId == FName(*ChartTarget)) { SetCourse(FVector2D(It->Anchorage.X, It->Anchorage.Y)); Sails = ESailSetting::Full; bAnchored = false; }
				}
				bChartOpen = true; ++ChartTestStep;
			}
			else if (ChartTestStep == 1 && T > 15.f) { bChartOpen = false; SetTimeScale(16.f); ++ChartTestStep; }
			if (T - ChartTestLog > 30.f)
			{
				ChartTestLog = T;
				UE_LOG(LogTemp, Display, TEXT("[Kurs] t=%.0f Spielzeit %.0f min, x=%.0f y=%.0f, Ziel noch %.1f km, Kurs %.0f, Wind von %.0f, %.1f kn, Schlag %d, Wegpunkte %d, %s%s"),
					T, ChartTestGameMin, GetActorLocation().X, GetActorLocation().Y, bHasCourse ? FVector2D::Distance(CourseTarget, FVector2D(GetActorLocation())) / 100000.f : 0.f,
					GetActorRotation().Yaw, GetWorld()->GetSubsystem<UAntilliaWindSubsystem>() ? GetWorld()->GetSubsystem<UAntilliaWindSubsystem>()->GetWindFromDeg() : 0.f,
					SpeedKnots, TackSide, CourseWaypoints.Num(), bHasCourse ? TEXT("unterwegs") : TEXT("angekommen/kein Kurs"), bGrounded ? TEXT(", AUF GRUND") : TEXT(""));
			}
			ChartTestGameMin += GetWorld()->GetDeltaSeconds() * TimeScaleCache / 60.f;
		}
	}

	if (PC->WasInputKeyJustPressed(EKeys::M) || bWantChart)
	{
		bWantChart = false;
		bChartOpen = !bChartOpen;
		PC->bShowMouseCursor = bChartOpen;
		// Klicks muessen das Spiel erreichen, ohne dass die Maus eingefangen und der Zeiger versteckt wird
		if (bChartOpen)
		{
			FInputModeGameAndUI Mode;
			Mode.SetHideCursorDuringCapture(false);
			Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			PC->SetInputMode(Mode);
		}
		else { PC->SetInputMode(FInputModeGameOnly()); bCursorMode = false; }
	}
	if (!bChartOpen) return false;

	// Klick auf die Karte setzt den Kurs, Rechtsklick hebt ihn auf
	AAntilliaHUD* Hud = Cast<AAntilliaHUD>(PC->GetHUD());
	AAntilliaWorldTerrain* Terrain = nullptr;
	for (TActorIterator<AAntilliaWorldTerrain> It(GetWorld()); It; ++It) { Terrain = *It; break; }
	float Mx = 0.f, My = 0.f;
	if (Hud && Terrain && PC->GetMousePosition(Mx, My) && PC->WasInputKeyJustReleased(EKeys::RightMouseButton))
	{
		const FBox2D R = Hud->ChartRect;
		if (R.bIsValid && Mx >= R.Min.X && Mx <= R.Max.X && My >= R.Min.Y && My <= R.Max.Y)
		{
			const FVector2D Uv((Mx - R.Min.X) / (R.Max.X - R.Min.X), (My - R.Min.Y) / (R.Max.Y - R.Min.Y));
			const FVector2D Wp = Terrain->ChartToWorld(Uv);
			if (Terrain->GetHeightAt(Wp) < Terrain->SeaLevel - 300.f)
			{
				SetCourse(Wp);
				// Mit Kurs unter Segel gehen
				if (Sails == ESailSetting::Furled) Sails = ESailSetting::Full;
				bAnchored = false;
			}
		}
	}
	if (PC->WasInputKeyJustPressed(EKeys::Delete) || PC->WasInputKeyJustPressed(EKeys::BackSpace)) ClearCourse();
	// Ruder und Segel bleiben bedienbar? Nein: Karte ist offen, das Schiff segelt mit dem Rudergaenger weiter
	RudderInput = bHasCourse ? CourseRudder(GetWorld()->GetDeltaSeconds() * TimeScaleCache) : 0.f;
	return true;
}

void AAntilliaShip::SetCourse(FVector2D WorldXY)
{
	CourseTarget = WorldXY;
	bHasCourse = true;
	TackSide = 0;
	CourseWaypoints.Reset();
	// Seeweg um Inseln und Untiefen: Kiel plus 2 m Wasser darunter
	for (TActorIterator<AAntilliaWorldTerrain> It(GetWorld()); It; ++It)
	{
		CourseWaypoints = It->FindSeaRoute(FVector2D(GetActorLocation()), WorldXY, HullDraftM * 100.f + 200.f);
		break;
	}
	if (CourseWaypoints.Num() == 0) CourseWaypoints.Add(WorldXY);
}

float AAntilliaShip::CourseRudder(float DeltaSeconds)
{
	const FVector2D Me(GetActorLocation().X, GetActorLocation().Y);
	// Zwischenziele abhaken: nah dran, oder das naechste ist schon frei sichtbar
	while (CourseWaypoints.Num() > 1)
	{
		bool bPass = FVector2D::Distance(CourseWaypoints[0], Me) < 60000.f;
		if (!bPass && WorldTerrain.IsValid()) bPass = WorldTerrain->IsSeaLineClear(Me, CourseWaypoints[1], HullDraftM * 100.f + 200.f) && FVector2D::Distance(CourseWaypoints[0], Me) < 200000.f;
		if (!bPass) break;
		CourseWaypoints.RemoveAt(0);
		TackSide = 0;
	}
	const FVector2D Aim = CourseWaypoints.Num() > 0 ? CourseWaypoints[0] : CourseTarget;
	const FVector2D To = Aim - Me;
	if (CourseWaypoints.Num() <= 1 && FVector2D::Distance(CourseTarget, Me) < 150000.f)
	{
		// angekommen (1,5 km): Segel bergen
		bHasCourse = false;
		Sails = ESailSetting::Furled;
		return 0.f;
	}
	const UAntilliaWindSubsystem* Wind = GetWorld()->GetSubsystem<UAntilliaWindSubsystem>();
	const float WindFrom = Wind ? Wind->GetWindFromDeg() : 70.f;
	const float NoGo = (bForeAftRig ? 50.f : 65.f) + 6.f;
	const float MyYaw = (float)GetActorRotation().Yaw;
	float Desired = FMath::RadiansToDegrees(FMath::Atan2(To.Y, To.X));
	// Beim Schleppen spielt der Wind keine Rolle: direkt zum Ziel. Ist der Kurs wieder segelbar, die Boote einholen.
	if (bTowing && bAutoTow && TowTime > 60.f && FMath::Abs(FMath::FindDeltaAngleDegrees(Desired, WindFrom)) >= NoGo + 4.f) SetTowing(false, TEXT("Kurs wieder segelbar"));
	const float Rel = FMath::FindDeltaAngleDegrees(Desired, WindFrom);
	if (!bTowing && FMath::Abs(Rel) < NoGo)
	{
		// Ziel liegt im Wind: kreuzen, Schlaege von einigen Minuten abwechselnd auf beiden Bugen
		TackTimer -= DeltaSeconds;
		if (TackSide == 0) TackSide = Rel >= 0.f ? 1 : -1;
		// Laeuft der Schlag auf flaches Wasser zu: frueher wenden (nicht oefter als alle 20 s).
		// Vorher kreuzte die Pallas in der Bucht vor Port Royal nicht heraus, sondern lag im Wind fest.
		if (TackTimer < TackTimerMax - 20.f && WorldTerrain.IsValid())
		{
			const FVector D3 = FRotator(0.f, WindFrom - TackSide * NoGo, 0.f).Vector();
			const FVector2D D(D3.X, D3.Y);
			if (!WorldTerrain->IsSeaLineClear(Me + D * HullLengthM * 60.f, Me + D * 40000.f, HullDraftM * 100.f + 200.f)) TackTimer = 0.f;
		}
		if (TackTimer <= 0.f)
		{
			TackSide = -TackSide;
			TackTimer = TackTimerMax = FMath::Clamp((float)To.Size() / 200000.f * 60.f, 60.f, 300.f);
		}
		Desired = WindFrom - TackSide * NoGo;
	}
	else
	{
		TackSide = 0;
	}
	// Untiefen voraus? Naechsten freien, segelbaren Kurs nehmen. Vorher drehte das Schiff bei Flachwasser voraus
	// jedes Bild 45 Grad weg; vor Port Royal schaukelte sich die Pallas so in den Wind und lag mit 0,1 kn fest.
	bool bAvoided = false;
	Desired = SteerClearOfShoals(Desired, WindFrom, bTowing ? 0.f : NoGo, DeltaSeconds, bAvoided);
	CourseAimDist = (float)To.Size();
	return FMath::Clamp(FMath::FindDeltaAngleDegrees(MyYaw, Desired) / 25.f, -1.f, 1.f);
}

float AAntilliaShip::SteerClearOfShoals(float Desired, float WindFrom, float NoGo, float DeltaSeconds, bool& bAvoided)
{
	bAvoided = false;
	if (!WorldTerrain.IsValid()) return Desired;
	ShoalCheck -= DeltaSeconds;
	if (ShoalCheck <= 0.f)
	{
		ShoalCheck = 0.5f;
		const float MinDepth = HullDraftM * 100.f + 200.f; // Tiefgang plus 2 m
		const FVector2D From(GetActorLocation().X, GetActorLocation().Y);
		// Vorausschau: gut eine Minute Fahrt, mindestens 300 m (enge Hafeneinfahrten), hoechstens 1,2 km
		const float Look = FMath::Clamp(SpeedKnots * 51.44f * 80.f, 30000.f, 120000.f);
		auto Clear = [&](float Yaw)
		{
			const FVector D3 = FRotator(0.f, Yaw, 0.f).Vector();
			const FVector2D D(D3.X, D3.Y);
			// ab dem Bug pruefen: liegt das Schiff selbst schon in flachem Wasser, zaehlt nur, wohin es faehrt
			return WorldTerrain->IsSeaLineClear(From + D * HullLengthM * 60.f, From + D * Look, MinDepth);
		};
		auto Sailable = [&](float Yaw) { return FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, WindFrom)) >= NoGo; };
		ShoalOffset = 0.f;
		if (!Clear(Desired))
		{
			const float First = FMath::FindDeltaAngleDegrees((float)GetActorRotation().Yaw, Desired) >= 0.f ? 1.f : -1.f;
			bool bFound = false;
			for (int32 Pass = 0; Pass < 2 && !bFound; ++Pass)
			{
				for (float Off = 15.f; Off <= 165.f && !bFound; Off += 15.f)
				{
					for (float S : { First, -First })
					{
						const float Y = Desired + S * Off;
						if ((Pass == 1 || Sailable(Y)) && Clear(Y)) { ShoalOffset = S * Off; bFound = true; break; }
					}
				}
			}
		}
	}
	bAvoided = ShoalOffset != 0.f;
	return Desired + ShoalOffset;
}

void AAntilliaShip::TakePrize(AAntilliaShip* Prize)
{
	UAntilliaEconomy* Eco = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr;
	UAntilliaCareer* Career = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaCareer>() : nullptr;
	if (!Eco || !Prize) return;
	// Beute nach Groesse: Kasse und ein Teil der Ladung; das Schiff segelt mit Prisenbesatzung davon
	const int32 Loot = FMath::RoundToInt(Prize->GunCount * FMath::FRandRange(25.f, 60.f) + (Prize->ShipRole == TEXT("Trader") ? FMath::FRandRange(400.f, 1500.f) : 0.f));
	Eco->Gold += Loot;
	FString CargoTxt;
	static const TCHAR* LootGoods[] = { TEXT("sugar"), TEXT("rum"), TEXT("tobacco"), TEXT("coffee"), TEXT("cocoa"), TEXT("cotton"), TEXT("cloth"), TEXT("silver") };
	const FName G = LootGoods[FMath::RandRange(0, UE_ARRAY_COUNT(LootGoods) - 1)];
	const int32 Space = FMath::Max(0, Eco->CargoCapacity - Eco->GetCargoUsed());
	const int32 Taken = FMath::Min(Space, FMath::RandRange(5, G == TEXT("silver") ? 8 : 40));
	if (Taken > 0) { Eco->Cargo.FindOrAdd(G) += Taken; CargoTxt = FString::Printf(TEXT(" und %d %s"), Taken, *G.ToString()); }
	Eco->LastTradeText = FString::Printf(TEXT("Prise %s genommen: %d Taler%s"), *Prize->ShipName.ToString(), Loot, *CargoTxt);
	if (Career) Career->Prizes++;
	if (const int32 Pc = DetachPrizeCrew(Prize); Pc > 0) Eco->LastTradeText += FString::Printf(TEXT(", %d Mann Prisenbesatzung abgestellt"), Pc);
	Prize->SetLifeSpan(2.f);
	PrizeInReach = nullptr;
	if (GEngine) GEngine->AddOnScreenDebugMessage(20, 8.f, FColor(240, 210, 120), Eco->LastTradeText);
}

bool AAntilliaShip::CareerAction(FName Action, AAntilliaPort* Port)
{
	UAntilliaEconomy* Eco = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr;
	UAntilliaCareer* Career = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaCareer>() : nullptr;
	if (!Eco || !Career || !Port) return false;
	const FPortRow* PortRow = Port->PortTable ? Port->PortTable->FindRow<FPortRow>(Port->PortId, TEXT("Hafen")) : nullptr;
	const bool bPirateHaven = PortRow && PortRow->PirateHaven;
	if (Action == TEXT("Marque"))
	{
		// Kaperbrief dieser Nation (1000 Taler); nicht in Piratennestern und nicht fuer Piraten
		if (bPirateHaven || Port->Nation == TEXT("PIR") || Career->Career == ECareer::Pirate) return false;
		if (Eco->Gold < 1000) { Eco->LastTradeText = TEXT("Ein Kaperbrief kostet 1000 Taler."); return false; }
		Eco->Gold -= 1000;
		Career->Career = ECareer::Privateer;
		Career->PlayerNation = Port->Nation;
		Career->Wanted.Remove(Port->Nation);
		SetFlagNation(Port->Nation);
		Eco->LastTradeText = FString::Printf(TEXT("Kaperbrief von %s erhalten: ihre Feinde sind jetzt rechtmaessige Prisen."), *UAntilliaCareer::NationName(Port->Nation));
		return true;
	}
	if (Action == TEXT("Pirate"))
	{
		if (!bPirateHaven || Career->Career == ECareer::Pirate) return false;
		Career->Career = ECareer::Pirate;
		SetFlagNation(TEXT("PIR"));
		Eco->LastTradeText = TEXT("Die schwarze Flagge ist gehisst. Jedes Schiff ist jetzt Beute - und jeder Jaeger hinter dir her.");
		return true;
	}
	if (Action == TEXT("Pardon"))
	{
		if (bPirateHaven || Port->Nation == TEXT("PIR")) return false;
		if (Career->Career == ECareer::Privateer)
		{
			Career->Career = ECareer::Trader;
			Eco->LastTradeText = TEXT("Kaperbrief zurueckgegeben: wieder freier Haendler.");
			return true;
		}
		// Piraten und Gesuchte kaufen sich beim Gouverneur frei (2000 Taler)
		if (Career->Career != ECareer::Pirate && !Career->Wanted.Contains(Port->Nation)) return false;
		if (Eco->Gold < 2000) { Eco->LastTradeText = TEXT("Die Begnadigung kostet 2000 Taler."); return false; }
		Eco->Gold -= 2000;
		if (Career->Career == ECareer::Pirate)
		{
			Career->Career = ECareer::Trader;
			Career->PlayerNation = Port->Nation;
			Career->Wanted.Reset();
			SetFlagNation(Port->Nation);
		}
		else Career->Wanted.Remove(Port->Nation);
		Eco->LastTradeText = FString::Printf(TEXT("Begnadigung durch den Gouverneur von %s gekauft."), *Port->PortName.ToString());
		return true;
	}
	return false;
}

void AAntilliaShip::SetFlagNation(FName NewNation)
{
	FString FlagName = NewNation.ToString();
	if (NewNation == TEXT("FRA") && Launched < 1790) FlagName = TEXT("FRA_Royal");
	UTexture2D* Tex = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Textures/Flags/T_Flag_%s.T_Flag_%s"), *FlagName, *FlagName));
	if (Tex && Generator) Generator->SetFlagTexture(Tex);
	Nation = NewNation;
	// Die ganze eigene Flotte fuehrt dieselbe Flagge
	if (IsPlayerControlled())
	{
		for (AAntilliaShip* S : GetPlayerFleet())
		{
			if (S == this) continue;
			if (Tex && S->Generator) S->Generator->SetFlagTexture(Tex);
			S->Nation = NewNation;
		}
	}
}

void AAntilliaShip::UpdateVoyage(float DeltaSeconds)
{
	// Handelsfahrt bzw. Patrouille: Ziel ist ein Hafen der eigenen oder einer befreundeten Nation in der Naehe
	if (!bHasCourse)
	{
		// Ziele: befreundete Haefen bis 40 km (die Karte misst 4 km je Grad; 10 km reichten oft fuer keinen Hafen,
		// die Schiffe "trieben" dann). Sonst die drei naechsten befreundeten.
		TArray<TPair<float, AAntilliaPort*>> Friendly;
		AAntilliaPort* Here = nullptr;
		float HereD = TNumericLimits<float>::Max();
		for (TActorIterator<AAntilliaPort> It(GetWorld()); It; ++It)
		{
			const float Dp = (float)FVector::Dist2D(It->Anchorage, GetActorLocation());
			if (Dp < HereD) { HereD = Dp; Here = *It; }
			const bool bOk = Nation == TEXT("PIR") ? true : !UAntilliaCareer::AtWar(Nation, It->Nation);
			if (bOk) Friendly.Add({ Dp, *It });
		}
		Friendly.Sort([](const TPair<float, AAntilliaPort*>& A, const TPair<float, AAntilliaPort*>& B) { return A.Key < B.Key; });
		TArray<AAntilliaPort*> Options;
		for (const TPair<float, AAntilliaPort*>& F : Friendly)
		{
			if (F.Value == Here && HereD < 300000.f) continue; // nicht zum Hafen, aus dem es gerade kommt
			if (F.Key < 4000000.f || Options.Num() < 3) Options.Add(F.Value);
		}
		if (Options.Num() > 0)
		{
			AAntilliaPort* Dest = Options[FMath::RandRange(0, Options.Num() - 1)];
			VoyagePort = Dest->PortId;
			SetCourse(FVector2D(Dest->Anchorage.X, Dest->Anchorage.Y));
		}
		else
		{
			AIState = TEXT("treibt");
			RudderInput = 0.f;
			return;
		}
	}
	RudderInput = CourseRudder(DeltaSeconds);
	if (!bHasCourse && ShipRole == TEXT("Trader"))
	{
		// Im Hafen angekommen: Ladung loeschen (verschwindet aus der Welt)
		SetLifeSpan(1.f);
		return;
	}
	Sails = ShipRole == TEXT("Trader") ? ESailSetting::Full : ESailSetting::Battle;
	AIState = FString::Printf(TEXT("%s nach %s"), ShipRole == TEXT("Trader") ? TEXT("Handelsfahrt") : (ShipRole == TEXT("Pirate") ? TEXT("auf Beutefahrt") : TEXT("Patrouille")), *VoyagePort.ToString());
}

bool AAntilliaShip::HandleSoundInput(APlayerController* PC, float Dt)
{
	UAntilliaAudio* Au = GetWorld()->GetSubsystem<UAntilliaAudio>();
	if (!Au) return false;
	if (PC->WasInputKeyJustPressed(EKeys::O)) { bSoundPanel = !bSoundPanel; SoundPanelIdle = 0.f; }
	// Testbild: -AntilliaSoundPanel haelt das Fenster offen
	static const bool bPanelTest = FParse::Param(FCommandLine::Get(), TEXT("AntilliaSoundPanel"));
	if (bPanelTest) { bSoundPanel = true; SoundPanelIdle = 0.f; SoundSel = UAntilliaAudio::GCannon; }
	const bool bPlus = PC->WasInputKeyJustPressed(EKeys::Add) || PC->WasInputKeyJustPressed(EKeys::Equals);
	const bool bMinus = PC->WasInputKeyJustPressed(EKeys::Subtract) || PC->WasInputKeyJustPressed(EKeys::Hyphen);
	if (!bSoundPanel)
	{
		// +/- ohne Fenster: Gesamtlautstaerke, kurz das Fenster zeigen
		if (!bPlus && !bMinus) return false;
		Au->SetUserVol(UAntilliaAudio::GMaster, Au->GetUserVol(UAntilliaAudio::GMaster) + (bPlus ? 0.1f : -0.1f));
		bSoundPanel = true;
		SoundSel = UAntilliaAudio::GMaster;
		SoundPanelIdle = 0.f;
		return false;
	}
	// Fenster offen: Pfeile und W/S/A/D bedienen die Regler, das Schiff haelt Kurs (Ruder mittschiffs)
	if (PC->WasInputKeyJustPressed(EKeys::Up) || PC->WasInputKeyJustPressed(EKeys::W)) { SoundSel = (SoundSel + UAntilliaAudio::GNum - 1) % UAntilliaAudio::GNum; SoundPanelIdle = 0.f; }
	if (PC->WasInputKeyJustPressed(EKeys::Down) || PC->WasInputKeyJustPressed(EKeys::S)) { SoundSel = (SoundSel + 1) % UAntilliaAudio::GNum; SoundPanelIdle = 0.f; }
	const bool bUp = bPlus || PC->WasInputKeyJustPressed(EKeys::Right) || PC->WasInputKeyJustPressed(EKeys::D);
	const bool bDown = bMinus || PC->WasInputKeyJustPressed(EKeys::Left) || PC->WasInputKeyJustPressed(EKeys::A);
	if (bUp || bDown) { Au->SetUserVol(SoundSel, Au->GetUserVol(SoundSel) + (bUp ? 0.1f : -0.1f)); SoundPanelIdle = 0.f; }
	if (PC->WasInputKeyJustPressed(EKeys::Escape) || PC->WasInputKeyJustPressed(EKeys::Enter)) bSoundPanel = false;
	// schliesst sich nach 6 s ohne Eingabe (Echtzeit) von selbst
	SoundPanelIdle += Dt / FMath::Max(TimeScaleCache, 0.01f);
	if (SoundPanelIdle > 6.f) bSoundPanel = false;
	return bSoundPanel;
}
