// Foto-Atelier fuer die Detailarbeit an den Schiffen: -AntilliaStudio=<Entwurf> [-AntilliaStudioTag=vorher]
// Das Spielerschiff wird zum gewuenschten Entwurf umgebaut, liegt vor Anker (Segel geborgen), eine feste Kamera nimmt
// Seite, Bug, Heck, Deck und Takelage auf; danach mit gesetzten Segeln in Fahrt. Gleiche Blickpunkte fuer Vorher/Nachher.
#include "AntilliaShip.h"
#include "AntilliaShipGenerator.h"
#include "AntilliaTimeOfDay.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HighResScreenshot.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

void AAntilliaShip::StudioTest(APlayerController* PC)
{
	static FString Design;
	static const bool bTest = FParse::Value(FCommandLine::Get(), TEXT("AntilliaStudio="), Design);
	static int32 Step = 0;
	static TWeakObjectPtr<ACameraActor> Cam;
	if (!bTest || !PC || Step > 40) return;
	FString Tag = TEXT("vorher");
	FParse::Value(FCommandLine::Get(), TEXT("AntilliaStudioTag="), Tag);
	const float T = GetWorld()->GetTimeSeconds();

	// Blickpunkte im Schiffssystem (X voraus, Y Steuerbord, Z hoch), Werte in Schiffslaengen
	struct FView { const TCHAR* Name; FVector Eye; FVector Look; float Fov; };
	const float Lc = HullLengthM * 100.f;
	const FView Views[] = {
		{ TEXT("seite"), FVector(0.02f, 1.25f, 0.18f), FVector(0.02f, 0.f, 0.20f), 50.f },
		{ TEXT("bug"),   FVector(1.00f, 0.55f, 0.14f), FVector(0.32f, 0.f, 0.10f), 45.f },
		{ TEXT("galion"), FVector(0.66f, 0.58f, 0.08f), FVector(0.50f, 0.f, 0.12f), 40.f },
		{ TEXT("heck"),  FVector(-1.00f, 0.55f, 0.18f), FVector(-0.35f, 0.f, 0.12f), 45.f },
		{ TEXT("deck"),  FVector(-0.46f, -0.03f, 0.25f), FVector(0.30f, 0.f, 0.08f), 65.f },
		{ TEXT("takel"), FVector(0.10f, 0.30f, 0.05f), FVector(0.f, 0.f, 0.55f), 70.f },
		{ TEXT("wasser"), FVector(0.25f, 0.42f, 0.02f), FVector(0.25f, 0.f, 0.02f), 50.f },
	};
	auto Place = [&](const FView& V)
	{
		if (!Cam.IsValid())
		{
			FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Cam = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, SP);
			if (Cam.IsValid()) Cam->GetCameraComponent()->bConstrainAspectRatio = false;
		}
		if (!Cam.IsValid()) return;
		const FTransform X(FRotator(0.f, GetActorRotation().Yaw, 0.f), GetActorLocation());
		const FVector E = X.TransformPosition(V.Eye * Lc), Lk = X.TransformPosition(V.Look * Lc);
		Cam->SetActorLocationAndRotation(E, (Lk - E).Rotation());
		Cam->GetCameraComponent()->SetFieldOfView(V.Fov);
		PC->SetViewTarget(Cam.Get());
	};

	if (Step == 0 && T > 4.f)
	{
		// ein historischer Entwurf (z. B. surprise) oder eine Klasse ohne Entwurf (z. B. cutter, fluyt)
		ShipDesign = FName(*Design);
		if (DesignTable && !DesignTable->FindRow<FShipDesignRow>(ShipDesign, TEXT("Studio"), false) && ShipTable && ShipTable->FindRow<FShipClassRow>(ShipDesign, TEXT("Studio"), false))
		{
			ShipClass = ShipDesign;
			ShipDesign = NAME_None;
			Nation = TEXT("ENG");
			Launched = 1780;
		}
		bAlwaysGenerate = true;
		ApplyClassStats();
		bAnchored = true;
		Sails = ESailSetting::Furled;
		SpeedKnots = 0.f;
		for (TActorIterator<AAntilliaTimeOfDay> It(GetWorld()); It; ++It) { It->Hour = 10.5f; It->TimeScale = 0.f; }
		if (PC->MyHUD) PC->MyHUD->bShowHUD = false;
		UE_LOG(LogTemp, Display, TEXT("[Atelier] %s (%s): %.1f x %.1f x %.1f m, %d Kanonen"), *ShipName.ToString(), *ShipClass.ToString(), HullLengthM, HullBeamM, HullDraftM, GunCount);
		++Step;
	}
	else if (Step >= 1 && Step <= 12)
	{
		// je Blickpunkt: Kamera setzen, 1,5 s spaeter aufnehmen
		const int32 Vi = (Step - 1) / 2;
		if (Vi >= (int32)UE_ARRAY_COUNT(Views)) { Step = 13; return; }
		Place(Views[Vi]);
		const float At = 10.f + Vi * 2.f;
		if ((Step - 1) % 2 == 0 && T > At) ++Step;
		else if ((Step - 1) % 2 == 1 && T > At + 1.5f)
		{
			FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("studio_%s_%s_%s"), *Design, *Tag, Views[Vi].Name), false, false);
			++Step;
		}
	}
	else if (Step == 13)
	{
		// Segel setzen und Fahrt aufnehmen
		bAnchored = false;
		Sails = ESailSetting::Full;
		bStudioPortsOpen = true; // in Fahrt mit offenen Pforten (wie im Gefecht)
		++Step;
	}
	else if (Step == 14)
	{
		Place({ TEXT("fahrt"), FVector(0.55f, 1.6f, 0.30f), FVector(0.f, 0.f, 0.30f), 55.f });
		if (T > 34.f) { FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("studio_%s_%s_fahrt"), *Design, *Tag), false, false); ++Step; }
	}
	else if (Step == 15)
	{
		Place({ TEXT("fahrt"), FVector(0.55f, 1.6f, 0.30f), FVector(0.f, 0.f, 0.30f), 55.f });
		if (T > 36.f) { ++Step; if (FParse::Param(FCommandLine::Get(), TEXT("AntilliaStudioQuick"))) PC->ConsoleCommand(TEXT("quit")); } // schnell: nur Standbilder und Fahrt
	}
	else if (Step == 16)
	{
		// Bugwelle und Kielwasser bei voller Fahrt: tief von vorn seitlich
		Place({ TEXT("wasser"), FVector(0.95f, 0.85f, 0.10f), FVector(0.25f, 0.f, 0.02f), 50.f });
		if (T > 70.f) { FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("studio_%s_%s_wasser"), *Design, *Tag), false, false); ++Step; }
	}
	else if (Step == 17)
	{
		Place({ TEXT("wasser"), FVector(0.95f, 0.85f, 0.10f), FVector(0.25f, 0.f, 0.02f), 50.f });
		if (T > 72.f) ++Step;
	}
	else if (Step == 18)
	{
		// aus der Ferne: prueft die Detailstufen (Decksausruestung, Webleinen und Tauwerk werden ausgeblendet)
		Place({ TEXT("fern"), FVector(4.f, 14.f, 2.f), FVector(0.f, 0.f, 0.3f), 30.f });
		if (T > 76.f) { FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("studio_%s_%s_fern"), *Design, *Tag), false, false); ++Step; }
	}
	else if (Step == 19)
	{
		Place({ TEXT("fern"), FVector(4.f, 14.f, 2.f), FVector(0.f, 0.f, 0.3f), 30.f });
		if (T > 78.f) { ++Step; bStudioLuff = true; }
	}
	else if (Step == 20)
	{
		// killende Segel (Wind genau von vorn): Flattern an Lieken und Bauch pruefen
		Place({ TEXT("killen"), FVector(0.55f, 1.6f, 0.30f), FVector(0.f, 0.f, 0.45f), 55.f });
		if (T > 84.f) { FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("studio_%s_%s_killen"), *Design, *Tag), false, false); ++Step; }
	}
	else if (Step == 21)
	{
		Place({ TEXT("killen"), FVector(0.55f, 1.6f, 0.30f), FVector(0.f, 0.f, 0.45f), 55.f });
		if (T > 84.4f) { FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("studio_%s_%s_killen2"), *Design, *Tag), false, false); ++Step; }
	}
	else if (Step == 22)
	{
		Place({ TEXT("killen"), FVector(0.55f, 1.6f, 0.30f), FVector(0.f, 0.f, 0.45f), 55.f });
		if (T > 86.f) { ++Step; PC->ConsoleCommand(TEXT("quit")); }
	}
}
