#include "AntilliaShip.h"
#include "AntilliaWindSubsystem.h"
#include "AntilliaTimeOfDay.h"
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
}

void AAntilliaShip::ApplyClassStats()
{
	const FShipClassRow* C = ShipTable ? ShipTable->FindRow<FShipClassRow>(ShipClass, TEXT("ApplyClassStats")) : nullptr;
	const FWoodRow* F = WoodTable ? WoodTable->FindRow<FWoodRow>(FrameWood, TEXT("ApplyClassStats")) : nullptr;
	const FWoodRow* P = WoodTable ? WoodTable->FindRow<FWoodRow>(PlankWood, TEXT("ApplyClassStats")) : nullptr;
	if (!C) return;

	const FWoodRow Default;
	if (!F) F = &Default;
	if (!P) P = &Default;

	// Gleiche Formeln wie im Browser-Prototyp: Spanten tragen mehr zur Struktur bei, Beplankung mehr zur Panzerung.
	MaxHull = C->Hull * (F->HullMul * 0.6f + P->HullMul * 0.4f);
	ArmorValue = C->Armor * (F->ArmorMul * 0.4f + P->ArmorMul * 0.6f);
	MaxSpeedKnots = C->SpeedKn * (F->SpeedMul + P->SpeedMul) * 0.5f;
	TurnRateDeg = C->TurnRate * (F->TurnMul + P->TurnMul) * 0.5f;
	bForeAftRig = (C->Rig == TEXT("gaff") || C->Rig == TEXT("lateen"));

	// Kollisionsbox an Schiffsgroesse anpassen (Meter -> cm)
	Collision->SetBoxExtent(FVector(C->Length * 50.f, C->Beam * 50.f, C->Draft * 100.f));
	CameraBoom->TargetArmLength = FMath::Max(3000.f, C->Length * 180.f);

	if (!C->Mesh.IsNull())
	{
		if (UStaticMesh* M = C->Mesh.LoadSynchronous())
		{
			HullMesh->SetStaticMesh(M);
		}
	}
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

	const float Dt = DeltaSeconds * TimeScaleCache;
	const UAntilliaWindSubsystem* Wind = GetWorld()->GetSubsystem<UAntilliaWindSubsystem>();
	const float WindKn = Wind ? Wind->GetWindKnots() : 14.f;

	// --- Fahrt ---
	const float SailFactor = Sails == ESailSetting::Full ? 1.f : (Sails == ESailSetting::Battle ? 0.65f : 0.f);
	const float WindFactor = FMath::Clamp(WindKn / 14.f, 0.25f, 1.35f);
	const float HullFactor = 0.6f + 0.4f * HullPoints / FMath::Max(MaxHull, 1.f);
	const float TargetKn = MaxSpeedKnots * GetPointOfSailFactor() * SailFactor * WindFactor * HullFactor;
	// Grosse Schiffe beschleunigen traeger
	const float Accel = TargetKn > SpeedKnots ? 0.35f : 0.5f;
	SpeedKnots = FMath::FInterpTo(SpeedKnots, TargetKn, Dt, Accel);

	// --- Ruder und Drehung ---
	Rudder = FMath::FInterpTo(Rudder, RudderInput, Dt, 2.5f);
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
	const float Bob = (FMath::Sin(SwellTime * 0.9f) * 22.f + FMath::Sin(SwellTime * 1.7f + 1.f) * 9.f) * S;
	const float PitchWave = (FMath::Sin(SwellTime * 0.8f + 0.6f) * 1.6f + FMath::Sin(SwellTime * 1.9f) * 0.5f) * S;
	const float RollWave = (FMath::Sin(SwellTime * 0.65f + 2.f) * 2.2f + FMath::Sin(SwellTime * 1.4f) * 0.7f) * S;
	MotionRoot->SetRelativeLocationAndRotation(FVector(0.f, 0.f, Bob), FRotator(PitchWave, 0.f, Heel + RollWave));

	if (bShowDebugHud) DrawDebugHud();
}

void AAntilliaShip::DrawDebugHud() const
{
	if (!GEngine || !IsPlayerControlled()) return;
	const UAntilliaWindSubsystem* Wind = GetWorld()->GetSubsystem<UAntilliaWindSubsystem>();
	FString Time;
	for (TActorIterator<AAntilliaTimeOfDay> It(GetWorld()); It; ++It) { Time = It->GetDateText().ToString(); break; }

	static const TCHAR* SailNames[] = { TEXT("Gerefft"), TEXT("Gefechtssegel"), TEXT("Volle Segel") };
	const FString Line = FString::Printf(TEXT("%s  |  %.1f kn  |  %s  |  %s  |  Wind %s %.0f kn aus %.0f°  |  Ruder %+.0f%%  |  %s  |  Zeit x%.0f"),
		*ShipName.ToString(), SpeedKnots, SailNames[(int32)Sails], *GetPointOfSailName().ToString(),
		Wind ? *Wind->GetWindDescription().ToString() : TEXT("-"), Wind ? Wind->GetWindKnots() : 0.f,
		Wind ? FMath::Fmod(Wind->GetWindFromDeg() + 360.f, 360.f) : 0.f, Rudder * 100.f, *Time, TimeScaleCache);
	GEngine->AddOnScreenDebugMessage(1, 0.f, FColor(235, 220, 170), Line);
	GEngine->AddOnScreenDebugMessage(2, 0.f, FColor(180, 200, 210),
		TEXT("A/D Ruder  |  W/S Segel  |  1/2/3 Zeitraffer  |  rechte Maustaste: Kamera  |  Mausrad: Zoom"));
}
