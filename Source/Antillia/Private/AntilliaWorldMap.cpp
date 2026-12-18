// Weltkarte: die Karibik-Karte als offene Welt, von nah am Schiff bis hoch ueber die Inseln.
// - Mausrad zoomt stufenlos von etwa 60 m bis 60 km; die Kamera neigt sich dabei von schraeg hinten bis fast senkrecht.
// - Rechte oder mittlere Maustaste gedrueckt halten und ziehen dreht die Kamera.
// - Kurzer Rechtsklick: aufs Wasser = Kurs (Seeweg um Inseln), auf einen Hafen = anlaufen (bei Ankunft einlaufen),
//   auf ein Schiff = verfolgen. Linksklick bleibt fuer die Bedienung.
// - Hafennamen und Schiffsmarker zeichnet das HUD (AntilliaHUD: DrawWorldMarkers), aus grosser Hoehe gut lesbar.
// Auf der Weltkarte wird nicht geschossen: feindliche Begegnungen fuehren in ein geladenes Gefecht (AntilliaEncounter.cpp).

#include "AntilliaShip.h"
#include "AntilliaBattle.h"
#include "AntilliaHUD.h"
#include "AntilliaPort.h"
#include "AntilliaShipDamage.h"
#include "AntilliaWorldTerrain.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "AntilliaShipGenerator.h"
#include "AntilliaCareer.h"
#include "AntilliaTimeOfDay.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"

namespace
{
	constexpr float MinArmWorld = 6000.f;       // 60 m
	constexpr float MaxArmWorld = 6000000.f;    // 60 km
	constexpr float MaxArmBattle = 250000.f;    // 2,5 km im Gefecht
}

bool AAntilliaShip::IsBattleMode() const
{
	const UAntilliaBattle* B = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaBattle>() : nullptr;
	return B && B->bActive;
}

bool AAntilliaShip::IsWorldMap() const
{
	if (IsBattleMode()) return false;
	if (WorldTerrain.IsValid()) return true;
	return TActorIterator<AAntilliaWorldTerrain>(GetWorld()) ? true : false;
}

float AAntilliaShip::GetCameraHeight() const
{
	return Camera ? (float)Camera->GetComponentLocation().Z : 0.f;
}

void AAntilliaShip::SetMouseMode(APlayerController* PC, bool bCursor)
{
	if (!PC || bCursorMode == bCursor) return;
	bCursorMode = bCursor;
	PC->bShowMouseCursor = bCursor;
	if (bCursor)
	{
		// Klicks muessen das Spiel erreichen, ohne dass die Maus eingefangen und der Zeiger versteckt wird
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
	}
	else PC->SetInputMode(FInputModeGameOnly());
}

void AAntilliaShip::WorldCameraTick(APlayerController* PC, float Dt)
{
	if (!CameraBoom) return;
	const bool bBattle = IsBattleMode();
	const float MaxArm = bBattle ? MaxArmBattle : MaxArmWorld;
	float Arm = CameraBoom->TargetArmLength;
	// Erster Blick auf der Weltkarte: etwas Abstand (sonst klebt die Kamera am Heck)
	if (!bWorldCamInit) { bWorldCamInit = true; if (Arm < 9000.f) Arm = bBattle ? 9000.f : 14000.f; }
	if (PC->WasInputKeyJustPressed(EKeys::MouseScrollUp)) Arm *= 0.84f;
	if (PC->WasInputKeyJustPressed(EKeys::MouseScrollDown)) Arm *= 1.19f;
	Arm = FMath::Clamp(Arm, FMath::Min(MinArmWorld, FMath::Max(3000.f, HullLengthM * 120.f)), MaxArm);
	CameraBoom->TargetArmLength = Arm;
	// Neigung: nah schraeg von hinten, hoch oben fast senkrecht (stufenlos, ohne Umschalten)
	const float T = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(FMath::Loge(Arm / 6000.f) / FMath::Loge(500.f), 0.f, 1.f));
	const float AutoPitch = -(12.f + 66.f * T);
	if (!bBattle)
	{
		// Weltkarte: immer Norden oben wie auf einer Seekarte, die Kamera dreht nicht mit dem Kurs
		if (!CameraBoom->IsUsingAbsoluteRotation()) CameraBoom->SetUsingAbsoluteRotation(true);
		CameraBoom->SetWorldRotation(FRotator(FMath::Clamp(AutoPitch + CamPitchUser, -86.f, -3.f), -90.f, 0.f));
		// Verschobene Ansicht (Linksziehen): der Ausleger steht ueber dem Punkt neben der Flotte
		if (!bBoomAbs) { bBoomAbs = true; BoomRelZ = CameraBoom->GetRelativeLocation().Z; CameraBoom->SetUsingAbsoluteLocation(true); }
		CameraBoom->SetWorldLocation(GetActorLocation() * FVector(1, 1, 0) + FVector(CamPan.X, CamPan.Y, GetActorLocation().Z + BoomRelZ));
	}
	else
	{
		if (bBoomAbs) { bBoomAbs = false; CamPan = FVector2D::ZeroVector; CameraBoom->SetUsingAbsoluteLocation(false); CameraBoom->SetRelativeLocation(FVector(0.f, 0.f, BoomRelZ)); }
		if (CameraBoom->IsUsingAbsoluteRotation()) { CameraBoom->SetUsingAbsoluteRotation(false); CameraBoom->SetRelativeRotation(FRotator(-20.f, 0.f, 0.f)); }
		FRotator R = CameraBoom->GetRelativeRotation();
		R.Pitch = FMath::Clamp(AutoPitch + CamPitchUser, -86.f, -3.f);
		CameraBoom->SetRelativeRotation(R);
	}
	// Kameranachlauf nur nah am Schiff (aus der Hoehe wuerde er das Bild schwimmen lassen)
	CameraBoom->bEnableCameraLag = Arm < 40000.f;

	// Gelaende: Sichtweite mit der Hoehe, fern grob aufgeloest
	if (!WorldTerrain.IsValid()) for (TActorIterator<AAntilliaWorldTerrain> It(GetWorld()); It; ++It) { WorldTerrain = *It; break; }
	if (AAntilliaWorldTerrain* Tr = WorldTerrain.Get())
	{
		const float H = FMath::Max(GetCameraHeight(), 0.f);
		Tr->ViewRadius = FMath::Clamp(H * 3.f + Arm * 0.5f, 2500000.f, 22000000.f);
	}
}

bool AAntilliaShip::HandleWorldMouse(APlayerController* PC, float Dt)
{
	SetMouseMode(PC, true);
	float Mx = 0.f, My = 0.f;
	if (!PC->GetMousePosition(Mx, My)) return false;
	const FVector2D M(Mx, My);
	const double Now = FPlatformTime::Seconds();

	if (PC->WasInputKeyJustPressed(EKeys::RightMouseButton)) { bRightDown = true; bRightDrag = false; RightDownPos = M; RightDownTime = Now; LastMouse = M; }
	if (PC->WasInputKeyJustPressed(EKeys::MiddleMouseButton)) { bMidDown = true; LastMouse = M; }
	// Linke Maustaste: Schaltflaechen des HUD bedienen, ziehen verschiebt die Ansicht (wie in der ersten Spielversion)
	if (!IsBattleMode())
	{
		AAntilliaHUD* H0 = Cast<AAntilliaHUD>(PC->GetHUD());
		if (PC->WasInputKeyJustPressed(EKeys::LeftMouseButton)) { bLeftDown = true; bLeftDrag = false; LeftDownPos = M; PanAtDown = CamPan; }
		if (bLeftDown && FVector2D::Distance(M, LeftDownPos) > 6.f && !(H0 && H0->HitButton(LeftDownPos))) bLeftDrag = true;
		if (bLeftDown && bLeftDrag && CameraBoom)
		{
			int32 Vx = 0, Vy = 0; PC->GetViewportSize(Vx, Vy);
			const float K = CameraBoom->TargetArmLength / FMath::Max(Vy, 1) * 1.1f;
			const float SinP = FMath::Max(0.3f, FMath::Abs(FMath::Sin(FMath::DegreesToRadians((float)CameraBoom->GetComponentRotation().Pitch))));
			const FVector2D D = M - LeftDownPos;
			CamPan = PanAtDown - FVector2D(D.X * K, D.Y * K / SinP);
		}
		if (PC->WasInputKeyJustReleased(EKeys::LeftMouseButton))
		{
			if (bLeftDown && !bLeftDrag && H0) if (const AAntilliaHUD::FHudButton* B = H0->HitButton(M)) OnHudButton(B->Id, B->Arg, PC);
			bLeftDown = false; bLeftDrag = false;
		}
		if (PC->WasInputKeyJustPressed(EKeys::F)) CamPan = FVector2D::ZeroVector;
		if (PC->WasInputKeyJustPressed(EKeys::SpaceBar)) OnHudButton(TEXT("Speed"), TimeScaleCache > 0.f ? 0 : -1, PC);
	}
	if (bRightDown && FVector2D::Distance(M, RightDownPos) > 6.f) bRightDrag = true;
	if ((bRightDown && bRightDrag) || bMidDown)
	{
		const FVector2D D = M - LastMouse;
		if (IsBattleMode())
		{
			FRotator R = CameraBoom->GetRelativeRotation();
			R.Yaw += D.X * 0.3f;
			CameraBoom->SetRelativeRotation(R);
		}
		CamPitchUser = FMath::Clamp(CamPitchUser - D.Y * 0.2f, -40.f, 40.f);
	}
	LastMouse = M;
	if (PC->WasInputKeyJustReleased(EKeys::MiddleMouseButton)) bMidDown = false;
	bool bClick = false;
	if (PC->WasInputKeyJustReleased(EKeys::RightMouseButton))
	{
		bClick = bRightDown && !bRightDrag && (Now - RightDownTime) < 0.6;
		bRightDown = false; bRightDrag = false;
	}

	// Verfolgen: Kurs alle paar Sekunden auf das Ziel nachfuehren
	FollowTimer -= Dt;
	if (AAntilliaShip* F = FollowShip.Get())
	{
		if (!F->Damage || F->Damage->bSinking) FollowShip = nullptr;
		else if (FollowTimer <= 0.f)
		{
			FollowTimer = 3.f;
			const FVector2D Tp(F->GetActorLocation());
			if (!bHasCourse || FVector2D::Distance(Tp, CourseTarget) > 40000.f) SetCourse(Tp);
		}
	}

	if (!bClick) return false;
	AAntilliaHUD* Hud = Cast<AAntilliaHUD>(PC->GetHUD());
	// 1. Hafen oder Schiff unter dem Zeiger (Marker des HUD)
	const AAntilliaHUD::FWorldMarker* Best = nullptr;
	float BestD = 30.f;
	if (Hud) for (const AAntilliaHUD::FWorldMarker& Mk : Hud->WorldMarkers)
	{
		const float D = FVector2D::Distance(Mk.Screen, M) - Mk.Radius;
		if (D < BestD) { BestD = D; Best = &Mk; }
	}
	auto Go = [this]() { if (Sails == ESailSetting::Furled) Sails = ESailSetting::Full; bAnchored = false; };
	if (Best && Best->Port.IsValid())
	{
		AAntilliaPort* P = Best->Port.Get();
		FollowPort = P; FollowShip = nullptr;
		SetCourse(FVector2D(P->Anchorage));
		Go();
		if (GEngine) GEngine->AddOnScreenDebugMessage(26, 4.f, FColor(240, 210, 120), FString::Printf(TEXT("Kurs auf %s"), *P->PortName.ToString()));
		return true;
	}
	if (Best && Best->Ship.IsValid() && Best->Ship.Get() != this)
	{
		AAntilliaShip* S = Best->Ship.Get();
		FollowShip = S; FollowPort = nullptr; FollowTimer = 0.f;
		SetCourse(FVector2D(S->GetActorLocation()));
		Go();
		if (GEngine) GEngine->AddOnScreenDebugMessage(26, 4.f, FColor(240, 210, 120), FString::Printf(TEXT("Verfolge %s"), *S->ShipName.ToString()));
		return true;
	}
	// 2. Wasser unter dem Zeiger
	FVector O, Dir;
	if (!PC->DeprojectScreenPositionToWorld(Mx, My, O, Dir) || Dir.Z > -0.001f) return false;
	const FVector Hit = O + Dir * (-O.Z / Dir.Z);
	AAntilliaWorldTerrain* Tr = WorldTerrain.Get();
	if (Tr && Tr->GetHeightAt(FVector2D(Hit)) > Tr->SeaLevel - 300.f)
	{
		if (GEngine) GEngine->AddOnScreenDebugMessage(26, 3.f, FColor(240, 150, 110), TEXT("Dort ist Land oder zu flaches Wasser."));
		return true;
	}
	FollowShip = nullptr; FollowPort = nullptr;
	SetCourse(FVector2D(Hit));
	Go();
	return true;
}

void AAntilliaShip::WorldTest(APlayerController* PC)
{
	// -AntilliaWorldTest=<Armlaenge in m>: Kamera fuer Testbilder der Weltkarte; nach 6 s Kurs auf Montego Bay
	static float TestArm = -1.f;
	static const bool bTest = FParse::Value(FCommandLine::Get(), TEXT("AntilliaWorldTest="), TestArm);
	if (!bTest || WorldTestStep > 3) return;
	if (WorldTestStep == 1 && GetWorld()->GetTimeSeconds() > 16.f) { ++WorldTestStep; FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("welt_%.0f"), TestArm), true, false); return; }
	if (WorldTestStep == 2 && GetWorld()->GetTimeSeconds() > 19.f) { ++WorldTestStep; PC->ConsoleCommand(TEXT("quit")); return; }
	CameraBoom->TargetArmLength = TestArm * 100.f;
	CameraBoom->bEnableCameraLag = false;
	if (WorldTestStep == 0 && GetWorld()->GetTimeSeconds() > 6.f)
	{
		for (TActorIterator<AAntilliaPort> It(GetWorld()); It; ++It)
		{
			if (It->PortId == FName(TEXT("montego"))) { FollowPort = *It; SetCourse(FVector2D(It->Anchorage)); Sails = ESailSetting::Full; bAnchored = false; }
		}
		UE_LOG(LogTemp, Display, TEXT("[Weltkarte] Kamera %.0f m hoch, Gelaende-Sichtweite %.0f km, Kurs %s, Wegpunkte %d"), GetCameraHeight() / 100.f,
			WorldTerrain.IsValid() ? WorldTerrain->ViewRadius / 100000.f : 0.f, bHasCourse ? TEXT("gesetzt") : TEXT("-"), CourseWaypoints.Num());
		++WorldTestStep;
	}
}

float AAntilliaShip::GetSightRange(const AAntilliaShip* Target) const
{
	// Sichtweite auf dem gestauchten Massstab: etwa 6 km bei Tag und klarer Sicht. Ein hoher Mast sieht weiter,
	// ein grosses Ziel ist frueher zu sehen; nachts etwa 40 %.
	float R = 600000.f;
	R *= FMath::Pow(FMath::Clamp(HullLengthM / 30.f, 0.4f, 2.5f), 0.2f);
	if (Target) R *= FMath::Pow(FMath::Clamp(Target->HullLengthM / 30.f, 0.4f, 2.5f), 0.3f);
	// Fernrohr (Verbesserung) sieht weiter, Tarnung (Pechschwarzer Rumpf, Ausweichen) wird spaeter gesehen
	R *= Mods.Sight;
	if (Target) R /= 1.f + FMath::Max(0.f, Target->Mods.Evasion) / 100.f;
	for (TActorIterator<AAntilliaTimeOfDay> It(GetWorld()); It; ++It)
	{
		// Daemmerung weich: 40 % in der Nacht, voll am Tag
		const float H = It->Hour;
		const float Day = FMath::Clamp(FMath::Min(H - 4.5f, 20.f - H), 0.f, 1.f);
		R *= FMath::Lerp(0.4f, 1.f, Day);
		break;
	}
	return R;
}

void AAntilliaShip::WorldScaleTick()
{
	// Fremde Schiffe sind auf der Weltkarte nur zu sehen, wenn ein eigenes Schiff sie sichtet (Modell und Schild);
	// das Schild blendet sanft ein und aus. Eigene Schiffe und Haefen sind immer sichtbar.
	if (!Generator) return;
	if (WorldMapCache < 0) WorldMapCache = IsWorldMap() ? 1 : 0;
	const float Dt = GetWorld()->GetDeltaSeconds();
	if (WorldMapCache != 1 || IsPlayerSide()) { SightAlpha = 1.f; if (bWorldHidden) { bWorldHidden = false; Generator->SetVisibility(true, true); } return; }
	SightCheck -= Dt;
	if (SightCheck <= 0.f)
	{
		SightCheck = 0.5f;
		bSighted = false;
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		const AAntilliaShip* Me = PC ? Cast<AAntilliaShip>(PC->GetPawn()) : nullptr;
		if (Me)
		{
			TArray<AAntilliaShip*> Fleet = Me->GetPlayerFleet();
			if (Fleet.Num() == 0) Fleet.Add(const_cast<AAntilliaShip*>(Me));
			for (const AAntilliaShip* F : Fleet)
			{
				const float Range = F->GetSightRange(this) * (bSighted ? 1.f : 1.f);
				// Kleine Schwelle, damit Schiffe am Rand nicht flackern
				if (FVector::Dist2D(F->GetActorLocation(), GetActorLocation()) < Range * (SightAlpha > 0.5f ? 1.05f : 1.f)) { bSighted = true; break; }
			}
		}
	}
	SightAlpha = FMath::FInterpConstantTo(SightAlpha, bSighted ? 1.f : 0.f, Dt, 0.7f);
	const bool bHide = SightAlpha <= 0.01f;
	if (bHide != bWorldHidden) { bWorldHidden = bHide; Generator->SetVisibility(!bHide, true); }
}

void AAntilliaShip::OnHudButton(FName Id, int32 Arg, APlayerController* PC)
{
	if (Id == TEXT("Speed"))
	{
		static const float Speeds[4] = { 0.f, 1.f, 4.f, 16.f };
		if (Arg < 0) SetTimeScale(FMath::Max(PausedScale, 1.f)); // Leertaste: weiter mit dem alten Tempo
		else
		{
			if (Arg == 0 && TimeScaleCache > 0.f) PausedScale = TimeScaleCache;
			SetTimeScale(Speeds[FMath::Clamp(Arg, 0, 3)]);
		}
	}
	else if (Id == TEXT("Chart")) bWantChart = true;
	else if (Id == TEXT("Inv")) { bLogOpen = true; LogSel = 0; }
	else if (Id == TEXT("Center")) CamPan = FVector2D::ZeroVector;
	else if (Id == TEXT("Save")) { SaveGameState(TEXT("Gespeichert")); if (GEngine) GEngine->AddOnScreenDebugMessage(27, 3.f, FColor(240, 210, 120), TEXT("Spiel gespeichert.")); }
	else if (Id == TEXT("Sound")) bSoundPanel = !bSoundPanel;
	else if (Id == TEXT("Enter")) bWantEnter = true;
	else if (Id == TEXT("Help")) { if (AAntilliaHUD* H = Cast<AAntilliaHUD>(PC->GetHUD())) H->bHelpHidden = true; }
}
