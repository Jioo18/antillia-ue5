// Titelbildschirm wie in der ersten Spielversion: links Name des Kapitaens, Name des ersten Schiffs, Laufbahn
// (Freier Haendler / Freibeuter mit Kaperbrief-Nation / Pirat) mit Beschreibung, Heimathafen; "In See stechen" und
// "Gespeichertes Spiel fortsetzen". Im Hintergrund kreist die Kamera langsam ueber der Karibik im Abendlicht.

#include "AntilliaShip.h"
#include "AntilliaHUD.h"
#include "AntilliaPort.h"
#include "AntilliaEconomy.h"
#include "AntilliaCareer.h"
#include "AntilliaSave.h"
#include "AntilliaTimeOfDay.h"
#include "AntilliaTypes.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/DataTable.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"

namespace
{
	const FPortRow* TitlePortRow(const AAntilliaPort* P) { return (P && P->PortTable) ? P->PortTable->FindRow<FPortRow>(P->PortId, TEXT("Titel")) : nullptr; }
	const TCHAR* TitleCareerNames[3] = { TEXT("Freier Haendler"), TEXT("Freibeuter"), TEXT("Pirat") };
	const TCHAR* TitleCareerDesc[3] = {
		TEXT("Unabhaengig, neutral zu allen Nationen. Startet mit dem groessten Geldbeutel."),
		TEXT("Segelt mit Kaperbrief einer Nation und kapert legal deren Feinde."),
		TEXT("Alles ist Beute - aber jede Marine jagt dich. Nur Piratenhaefen nehmen dich auf.") };
	const FName TitlePatrons[4] = { TEXT("ENG"), TEXT("ESP"), TEXT("FRA"), TEXT("NED") };
}

bool AAntilliaShip::HasSaveGame() const
{
	return UGameplayStatics::DoesSaveGameExist(UAntilliaSaveGame::SlotName, 0);
}

TArray<AAntilliaPort*> AAntilliaShip::GetTitleHomes() const
{
	TArray<AAntilliaPort*> Out;
	for (TActorIterator<AAntilliaPort> It(GetWorld()); It; ++It)
	{
		const FPortRow* R = TitlePortRow(*It);
		const bool bHaven = R && R->PirateHaven;
		if (TitleCareer == 2 ? bHaven : (TitleCareer == 1 ? (It->Nation == TitlePatron && !bHaven) : !bHaven)) Out.Add(*It);
	}
	Out.Sort([](const AAntilliaPort& A, const AAntilliaPort& B)
	{
		const FPortRow* Ra = TitlePortRow(&A); const FPortRow* Rb = TitlePortRow(&B);
		const int32 Ya = Ra ? Ra->Shipyard : 0, Yb = Rb ? Rb->Shipyard : 0;
		return Ya != Yb ? Ya > Yb : A.PortName.ToString() < B.PortName.ToString();
	});
	return Out;
}

void AAntilliaShip::TitleTick(APlayerController* PC, float Dt)
{
	SetMouseMode(PC, true);
	// Kamera kreist langsam hoch ueber den Inseln, Abendlicht
	TitleYaw += Dt * 2.f;
	if (CameraBoom)
	{
		if (!CameraBoom->IsUsingAbsoluteRotation()) CameraBoom->SetUsingAbsoluteRotation(true);
		CameraBoom->bEnableCameraLag = false;
		CameraBoom->TargetArmLength = 1000000.f;
		CameraBoom->SetWorldRotation(FRotator(-32.f, TitleYaw, 0.f));
	}
	for (TActorIterator<AAntilliaTimeOfDay> It(GetWorld()); It; ++It) { It->Hour = 17.65f; It->TimeScale = 0.f; break; }

	// Tippen in die Namensfelder
	FString* Field = TitleField == 1 ? &TitleCaptain : (TitleField == 2 ? &TitleShip : nullptr);
	if (Field)
	{
		static const FKey Letters[] = { EKeys::A, EKeys::B, EKeys::C, EKeys::D, EKeys::E, EKeys::F, EKeys::G, EKeys::H, EKeys::I, EKeys::J, EKeys::K, EKeys::L, EKeys::M,
			EKeys::N, EKeys::O, EKeys::P, EKeys::Q, EKeys::R, EKeys::S, EKeys::T, EKeys::U, EKeys::V, EKeys::W, EKeys::X, EKeys::Y, EKeys::Z };
		const bool bShift = PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift);
		for (const FKey& K : Letters)
		{
			if (!PC->WasInputKeyJustPressed(K) || Field->Len() >= 26) continue;
			FString C = K.GetFName().ToString();
			const bool bUpper = bShift || Field->IsEmpty() || Field->EndsWith(TEXT(" "));
			*Field += bUpper ? C.ToUpper() : C.ToLower();
		}
		if (PC->WasInputKeyJustPressed(EKeys::SpaceBar) && Field->Len() < 26) *Field += TEXT(" ");
		if (PC->WasInputKeyJustPressed(EKeys::BackSpace) && Field->Len() > 0) Field->LeftChopInline(1);
		if (PC->WasInputKeyJustPressed(EKeys::Enter) || PC->WasInputKeyJustPressed(EKeys::Tab)) TitleField = TitleField == 1 ? 2 : 0;
	}

	if (PC->WasInputKeyJustReleased(EKeys::LeftMouseButton))
	{
		float Mx = 0.f, My = 0.f;
		AAntilliaHUD* H = Cast<AAntilliaHUD>(PC->GetHUD());
		if (H && PC->GetMousePosition(Mx, My))
		{
			if (const AAntilliaHUD::FHudButton* B = H->HitButton(FVector2D(Mx, My))) OnTitleButton(B->Id, B->Arg, PC);
			else TitleField = 0;
		}
	}

	// Testablauf: -AntilliaTitleTest (Bild, Freibeuter Frankreich, Bild, Start, Bild im Hafen)
	static const bool bTest = FParse::Param(FCommandLine::Get(), TEXT("AntilliaTitleTest"));
	if (bTest)
	{
		const float T = GetWorld()->GetTimeSeconds();
		if (TitleTestStep == 0 && T > 8.f) { FScreenshotRequest::RequestScreenshot(TEXT("titel_haendler"), true, false); ++TitleTestStep; }
		else if (TitleTestStep == 1 && T > 9.f) { OnTitleButton(TEXT("Career"), 1, PC); OnTitleButton(TEXT("Patron"), 2, PC); TitleCaptain = TEXT("Jean Lafitte"); TitleShip = TEXT("La Belle"); ++TitleTestStep; }
		else if (TitleTestStep == 2 && T > 11.f) { FScreenshotRequest::RequestScreenshot(TEXT("titel_freibeuter"), true, false); ++TitleTestStep; }
		else if (TitleTestStep == 3 && T > 12.f) { ++TitleTestStep; OnTitleButton(TEXT("Start"), 0, PC); }
	}
}

void AAntilliaShip::OnTitleButton(FName Id, int32 Arg, APlayerController* PC)
{
	if (Id == TEXT("Field")) { TitleField = Arg; return; }
	TitleField = 0;
	if (Id == TEXT("Career")) { TitleCareer = Arg; const TArray<AAntilliaPort*> H = GetTitleHomes(); if (H.Num() > 0 && !H.ContainsByPredicate([&](AAntilliaPort* P) { return P->PortId == TitleHome; })) TitleHome = H[0]->PortId; return; }
	if (Id == TEXT("Patron")) { TitlePatron = TitlePatrons[FMath::Clamp(Arg, 0, 3)]; OnTitleButton(TEXT("Career"), TitleCareer, PC); return; }
	if (Id == TEXT("Home")) { const TArray<AAntilliaPort*> H = GetTitleHomes(); if (H.IsValidIndex(Arg)) TitleHome = H[Arg]->PortId; return; }
	if (Id == TEXT("Load"))
	{
		bTitleOpen = false; bWorldCamInit = false;
		LoadGameState();
		return;
	}
	if (Id != TEXT("Start")) return;

	UAntilliaEconomy* Eco = GetGameInstance()->GetSubsystem<UAntilliaEconomy>();
	UAntilliaCareer* Car = GetGameInstance()->GetSubsystem<UAntilliaCareer>();
	AAntilliaPort* Home = nullptr;
	for (TActorIterator<AAntilliaPort> It(GetWorld()); It; ++It) if (It->PortId == TitleHome) Home = *It;
	if (!Eco || !Car || !Home) return;
	Car->CaptainName = TitleCaptain.TrimStartAndEnd().IsEmpty() ? FString(TEXT("Kapitaen")) : TitleCaptain.TrimStartAndEnd();
	Car->Wanted.Reset();
	Car->HomePort = Home->PortId;
	if (!TitleShip.TrimStartAndEnd().IsEmpty()) ShipName = FText::FromString(TitleShip.TrimStartAndEnd());
	if (TitleCareer == 0) { Car->Career = ECareer::Trader; Car->PlayerNation = Home->Nation; Eco->Gold = 2500; SetFlagNation(Home->Nation); }
	else if (TitleCareer == 1) { Car->Career = ECareer::Privateer; Car->PlayerNation = TitlePatron; Eco->Gold = 2000; SetFlagNation(TitlePatron); }
	else { Car->Career = ECareer::Pirate; Eco->Gold = 1500; SetFlagNation(TEXT("PIR")); Eco->Cargo.Add(TEXT("rum"), 20); }

	bTitleOpen = false;
	for (TActorIterator<AAntilliaTimeOfDay> It(GetWorld()); It; ++It) { It->Hour = 8.f; It->TimeScale = 1.f; break; }

	// Startschiff je Laufbahn wie in der ersten Version: Haendler Schoner, Freibeuter Brigantine, Pirat Schaluppe (Zedernholz)
	const FName StartClass = TitleCareer == 0 ? FName(TEXT("schooner")) : (TitleCareer == 1 ? FName(TEXT("brigantine")) : FName(TEXT("sloop")));
	AAntilliaShip* N = this;
	if (ShipClass != StartClass || !ShipDesign.IsNone())
	{
		FAntilliaSavedShip O;
		O.ShipClass = StartClass;
		O.Name = ShipName.ToString();
		O.FrameWood = O.PlankWood = TEXT("cedar");
		O.Location = Home->Anchorage;
		O.Yaw = (float)GetActorRotation().Yaw;
		if (AAntilliaShip* New = SpawnSavedShip(O, true))
		{
			N = New;
			const float Scale0 = TimeScaleCache;
			bShowDebugHud = false;
			PC->Possess(N);
			N->bShowDebugHud = true;
			N->TimeScaleCache = Scale0;
			N->FleetIndex = 0;
			N->bPlayerFleet = false;
			N->TitleTestStep = TitleTestStep;
			Destroy();
		}
	}
	N->bWorldCamInit = false;
	if (N->CameraBoom) { N->CameraBoom->bEnableCameraLag = true; N->CameraBoom->TargetArmLength = 14000.f; }
	N->SetTimeScale(1.f);
	N->SetActorLocation(FVector(Home->Anchorage.X, Home->Anchorage.Y, N->GetActorLocation().Z));
	N->ClearCourse();
	N->NearPort = Home; N->bPortOpen = true; N->bAnchored = true; N->PortTab = 0;
	N->SetFlagNation(Car->GetPlayerFlag());
	N->UpdateFleetCargo();
	Eco->LastTradeText = FString::Printf(TEXT("Willkommen in %s, %s! Kaufe im Markt billige Erzeugnisse und verkaufe sie, wo sie gefragt sind. Auf See: Rechtsklick setzt Kurs."),
		*Home->PortName.ToString(), *Car->CaptainName);
	N->SaveGameState(TEXT("Neues Spiel"));
	UE_LOG(LogTemp, Display, TEXT("[Titel] Neues Spiel: %s, %s, Heimathafen %s, Schiff %s (%s), %d Taler"), *Car->CaptainName, *Car->GetCareerText().ToString(), *Home->PortName.ToString(), *N->ShipName.ToString(), *N->ShipClass.ToString(), Eco->Gold);
	static const bool bTest = FParse::Param(FCommandLine::Get(), TEXT("AntilliaTitleTest"));
	if (bTest)
	{
		TitleTestStep = 10;
		FTimerHandle H1, H2;
		N->GetWorldTimerManager().SetTimer(H1, []() { FScreenshotRequest::RequestScreenshot(TEXT("titel_hafen"), true, false); }, 2.f, false);
		TWeakObjectPtr<APlayerController> WPC = PC;
		N->GetWorldTimerManager().SetTimer(H2, [WPC]() { if (WPC.IsValid()) WPC->ConsoleCommand(TEXT("quit")); }, 4.f, false);
	}
}

// ---------------------------------------------------------------------------------------------
void AAntilliaHUD::DrawTitle(AAntilliaShip* Ship)
{
	const float Sc = Canvas->ClipY / 1080.f;
	UFont* Font = GEngine->GetMediumFont();
	UFont* Large = GEngine->GetLargeFont();
	UFont* Small = GEngine->GetSmallFont();
	const FLinearColor TInk(0.945f, 0.917f, 0.847f, 1.f), TDim(0.725f, 0.698f, 0.627f, 1.f), TGold(0.91f, 0.79f, 0.48f, 1.f);
	// Verlauf von links: dunkel hinter dem Formular, rechts frei auf die Karibik
	const int32 Steps = 120;
	for (int32 i = 0; i < Steps; ++i)
	{
		const float A = FMath::Lerp(0.82f, 0.0f, (float)i / (Steps - 1));
		const float Xa = FMath::RoundToFloat(Canvas->ClipX * 0.7f * i / Steps), Xb = FMath::RoundToFloat(Canvas->ClipX * 0.7f * (i + 1) / Steps);
		DrawRect(FLinearColor(0.016f, 0.047f, 0.063f, A), Xa, 0, Xb - Xa, Canvas->ClipY);
	}
	const float X = 80.f * Sc, W = 560.f * Sc;
	float Y = 50.f * Sc;
	DrawText(TEXT("Antillia"), TInk, X, Y, Large, 4.2f * Sc); Y += 120.f * Sc;
	DrawText(TEXT("W A R   I N   T H E   C A R I B B E A N"), TGold, X + 4.f * Sc, Y, Font, 1.2f * Sc); Y += 36.f * Sc;
	DrawText(TEXT("Segel, Handel und Kanonen in der Karibik, anno 1715"), TInk, X + 4.f * Sc, Y, Font, 1.15f * Sc); Y += 50.f * Sc;

	if (Ship->HasSaveGame()) { Button(X, Y, W, 48.f * Sc, TEXT("Gespeichertes Spiel fortsetzen"), TEXT("Load"), 0, true, true, 1.15f); Y += 62.f * Sc; }

	auto Field = [&](const TCHAR* Label, const FString& Val, int32 Idx)
	{
		DrawText(Label, TDim, X, Y, Small, 1.1f * Sc); Y += 22.f * Sc;
		const bool bFocus = Ship->TitleField == Idx;
		Button(X, Y, W, 42.f * Sc, TEXT(""), TEXT("Field"), Idx, bFocus);
		const bool bBlink = bFocus && FMath::Fmod(GetWorld()->GetRealTimeSeconds(), 1.f) < 0.5f;
		DrawText(Val + (bBlink ? TEXT("|") : TEXT("")), TInk, X + 12.f * Sc, Y + 9.f * Sc, Font, 1.1f * Sc);
		Y += 52.f * Sc;
	};
	Field(TEXT("Name des Kapitaens"), Ship->TitleCaptain, 1);
	Field(TEXT("Name deines ersten Schiffs"), Ship->TitleShip, 2);

	DrawText(TEXT("Laufbahn"), TDim, X, Y, Small, 1.1f * Sc); Y += 22.f * Sc;
	for (int32 i = 0; i < 3; ++i)
	{
		Button(X, Y, W, 58.f * Sc, TEXT(""), TEXT("Career"), i, Ship->TitleCareer == i);
		DrawText(TitleCareerNames[i], TInk, X + 12.f * Sc, Y + 6.f * Sc, Font, 1.1f * Sc);
		DrawText(TitleCareerDesc[i], TDim, X + 12.f * Sc, Y + 32.f * Sc, Small, 1.0f * Sc);
		Y += 64.f * Sc;
	}
	if (Ship->TitleCareer == 1)
	{
		DrawText(TEXT("Kaperbrief von"), TDim, X, Y, Small, 1.1f * Sc); Y += 22.f * Sc;
		const float Bw = (W - 18.f * Sc) / 4.f;
		for (int32 i = 0; i < 4; ++i)
		{
			Button(X + i * (Bw + 6.f * Sc), Y, Bw, 44.f * Sc, TEXT(""), TEXT("Patron"), i, Ship->TitlePatron == TitlePatrons[i]);
			const FString N = TitlePatrons[i].ToString();
			if (UTexture2D* F = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Textures/Flags/T_Flag_%s.T_Flag_%s"), *N, *N))) DrawTexture(F, X + i * (Bw + 6.f * Sc) + 8.f * Sc, Y + 10.f * Sc, 36.f * Sc, 24.f * Sc, 0, 0, 1, 1);
			DrawText(UAntilliaCareer::NationName(TitlePatrons[i]), TInk, X + i * (Bw + 6.f * Sc) + 50.f * Sc, Y + 12.f * Sc, Small, 1.0f * Sc);
		}
		Y += 54.f * Sc;
	}
	DrawText(TEXT("Heimathafen"), TDim, X, Y, Small, 1.1f * Sc); Y += 22.f * Sc;
	{
		const TArray<AAntilliaPort*> H = Ship->GetTitleHomes();
		const float Bw = (W - 12.f * Sc) / 3.f;
		const int32 N = FMath::Min(H.Num(), 9);
		for (int32 i = 0; i < N; ++i)
		{
			const FString L = FString::Printf(TEXT("%s"), *H[i]->PortName.ToString());
			Button(X + (i % 3) * (Bw + 6.f * Sc), Y + (i / 3) * 40.f * Sc, Bw, 34.f * Sc, L, TEXT("Home"), i, H[i]->PortId == Ship->TitleHome, true, 0.95f);
		}
		Y += ((N + 2) / 3) * 40.f * Sc + 10.f * Sc;
	}
	// In See stechen (gross, Akzentfarbe)
	{
		const FLinearColor Acc(0.247f, 0.816f, 0.722f, 1.f);
		DrawRect(Acc, X, Y, W, 56.f * Sc);
		const FString L = TEXT("In See stechen");
		float Tw, Th; GetTextSize(L, Tw, Th, Font, 1.4f * Sc);
		DrawText(L, FLinearColor(0.024f, 0.125f, 0.11f, 1.f), X + (W - Tw) * 0.5f, Y + (56.f * Sc - Th) * 0.5f, Font, 1.4f * Sc);
		FHudButton& B = Buttons.AddDefaulted_GetRef(); B.Rect = FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + 56.f * Sc)); B.Id = TEXT("Start");
	}
}
