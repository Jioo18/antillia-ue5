#include "AntilliaShip.h"
#include "AntilliaWindSubsystem.h"
#include "AntilliaTimeOfDay.h"
#include "AntilliaShipGenerator.h"
#include "AntilliaShipDamage.h"
#include "AntilliaGunnery.h"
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
#include "WaterBodyActor.h"
#include "WaterBodyComponent.h"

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
}

void AAntilliaShip::SetupCombat()
{
	const int32 Muzzles = Generator && Generator->IsVisible() ? Generator->GetGunMuzzles(1).Num() : 0;
	const int32 PerSide = Muzzles > 0 ? Muzzles : FMath::Max(GunCount / 2, 1);
	Damage->Setup(MaxHull, ArmorValue, CrewSize, PerSide, HullLengthM, HullBeamM, HullDraftM, GetDeckHeightCm(), Generator && Generator->IsVisible() ? Generator.Get() : nullptr);
	Gunnery->Setup(this, GunCaliber, PerSide);
	Gunnery->bAutoFire = bAutoFire;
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
	if (!Generator->WoodMaterial) Generator->WoodMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_ShipWood.M_ShipWood"));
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
	Bp.Paint = PaintForNation(Nation, Launched);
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
	return AntilliaRules::Polar(RelativeWindDeg(), bForeAftRig);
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
	TimeScaleCache = Scale;
	for (TActorIterator<AAntilliaTimeOfDay> It(GetWorld()); It; ++It)
	{
		It->TimeScale = Scale;
	}
}

void AAntilliaShip::SwitchToNextShip(APlayerController* PC)
{
	// Alle Schiffe in fester Reihenfolge (nach Name), damit Tab immer gleich durchschaltet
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

	// Ruder: A/D (oder Pfeiltasten)
	RudderInput = 0.f;
	if (PC->IsInputKeyDown(EKeys::A) || PC->IsInputKeyDown(EKeys::Left))  RudderInput -= 1.f;
	if (PC->IsInputKeyDown(EKeys::D) || PC->IsInputKeyDown(EKeys::Right)) RudderInput += 1.f;

	// Segel: W mehr, S weniger
	if (PC->WasInputKeyJustPressed(EKeys::W) || PC->WasInputKeyJustPressed(EKeys::Up))
	{
		Sails = Sails == ESailSetting::Furled ? ESailSetting::Battle : ESailSetting::Full;
	}
	if (PC->WasInputKeyJustPressed(EKeys::S) || PC->WasInputKeyJustPressed(EKeys::Down))
	{
		Sails = Sails == ESailSetting::Full ? ESailSetting::Battle : ESailSetting::Furled;
	}

	// Anker: G wirft oder lichtet den Anker (X ist Kettenkugeln)
	if (PC->WasInputKeyJustPressed(EKeys::G))
	{
		bAnchored = !bAnchored;
	}

	// Tab: das naechste Schiff auf der Karte uebernehmen (das alte geht vor Anker)
	if (PC->WasInputKeyJustPressed(EKeys::Tab))
	{
		SwitchToNextShip(PC);
		return;
	}

	// Gefecht: Q Backbord-, E Steuerbord-Breitseite; Munition Z/X/C/V
	if (Gunnery)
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
	if (Damage && (Team != 0 || bWreckTarget))
	{
		static const bool bBattleLog = FParse::Param(FCommandLine::Get(), TEXT("AntilliaBattleLog"));
		if (bBattleLog)
		{
			BattleLogTimer += DeltaSeconds;
			if (BattleLogTimer >= 10.f)
			{
				BattleLogTimer = 0.f;
				UE_LOG(LogTemp, Display, TEXT("[Gefecht] t=%.0f %s (Team %d) x=%.0f y=%.0f %.1f kn | %s | %s"),
					GetWorld()->GetTimeSeconds(), *ShipName.ToString(), Team, GetActorLocation().X, GetActorLocation().Y, SpeedKnots,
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
	const float TargetKn = (bAnchored || bOutOfAction) ? 0.f : MaxSpeedKnots * GetPointOfSailFactor() * SailFactor * WindFactor * DamageFactor;
	if (Damage) HullPoints = MaxHull * Damage->GetHullFraction();
	// Grosse Schiffe beschleunigen traeger
	const float Accel = TargetKn > SpeedKnots ? 0.35f : 0.5f;
	SpeedKnots = FMath::FInterpTo(SpeedKnots, TargetKn, Dt, Accel);

	// --- Ruder und Drehung ---
	const float RudderHealth = Damage ? FMath::Max(Damage->Rudder, 0.15f) : 1.f;
	Rudder = FMath::FInterpTo(Rudder, (bOutOfAction ? 0.f : RudderInput) * RudderHealth, Dt, 2.5f);
	const float Steerage = FMath::Clamp(SpeedKnots / 4.f, 0.15f, 1.f); // ohne Fahrt kaum Ruderwirkung
	YawRate = FMath::FInterpTo(YawRate, Rudder * TurnRateDeg * Steerage, Dt, 1.5f);

	FRotator Rot = GetActorRotation();
	Rot.Yaw += YawRate * Dt;
	Rot.Pitch = 0.f;
	Rot.Roll = 0.f;
	SetActorRotation(Rot);

	const FVector Move = Rot.Vector() * SpeedKnots * KnotsToCmPerSec * Dt;
	FVector Loc = GetActorLocation();
	Loc.Z = SeaLevel;
	FHitResult Hit;
	SetActorLocation(Loc + Move, true, &Hit);
	if (Hit.bBlockingHit)
	{
		SpeedKnots *= 0.3f; // auf Grund gelaufen
	}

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
		const float Fill = FMath::Abs(Rel) < 35.f ? -0.3f : FMath::Clamp(GetPointOfSailFactor() * WindFactor, 0.15f, 1.f);
		const float SetAmount = Sails == ESailSetting::Full ? 1.f : (Sails == ESailSetting::Battle ? 0.65f : 0.f);
		Generator->UpdateSails(Brace, Fill, SetAmount, Rel);
	}

	if (bShowDebugHud) DrawDebugHud();
}

void AAntilliaShip::DrawDebugHud() const
{
	if (!GEngine || !IsPlayerControlled()) return;
	const UAntilliaWindSubsystem* Wind = GetWorld()->GetSubsystem<UAntilliaWindSubsystem>();
	FString Time;
	for (TActorIterator<AAntilliaTimeOfDay> It(GetWorld()); It; ++It) { Time = It->GetDateText().ToString(); break; }

	static const TCHAR* SailNames[] = { TEXT("Gerefft"), TEXT("Gefechtssegel"), TEXT("Volle Segel") };
	const FString Line = FString::Printf(TEXT("%s  |  %.1f kn  |  %s  |  %s  |  Wind %s %.0f kn aus %.0fÂ°  |  Ruder %+.0f%%  |  %s  |  Zeit x%.0f"),
		*ShipName.ToString(), SpeedKnots, SailNames[(int32)Sails], *GetPointOfSailName().ToString(),
		Wind ? *Wind->GetWindDescription().ToString() : TEXT("-"), Wind ? Wind->GetWindKnots() : 0.f,
		Wind ? FMath::Fmod(Wind->GetWindFromDeg() + 360.f, 360.f) : 0.f, Rudder * 100.f, *Time, TimeScaleCache);
	GEngine->AddOnScreenDebugMessage(1, 0.f, FColor(235, 220, 170), Line);
	GEngine->AddOnScreenDebugMessage(2, 0.f, FColor(180, 200, 210),
		TEXT("A/D Ruder  |  W/S Segel  |  Q/E Breitseite Bb/Stb  |  Z Rund, X Ketten, C Kartaetschen, V Doppel  |  G Anker  |  Tab naechstes Schiff  |  1/2/3 Zeitraffer"));
	if (Damage) GEngine->AddOnScreenDebugMessage(3, 0.f, FColor(230, 170, 150), Damage->GetStatusText());
	if (Gunnery) GEngine->AddOnScreenDebugMessage(4, 0.f, FColor(200, 210, 170), Gunnery->GetStatusText());
}
