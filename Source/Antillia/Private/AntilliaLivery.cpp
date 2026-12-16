// Lackierung in der Werft (Taste U) und Flaggen-Designer (Taste J).
//
// Anstrich um 1700-1815, wie er an den Rumpf kam:
// - Britisch: schwarze Bordwand mit gelbem Ocker auf Hoehe der Pforten ("Nelson-Schachbrett" ab etwa 1800, davor
//   oft Holz mit Ocker); innen rot. Kupferbeschlag ab etwa 1780 fast ueberall.
// - Franzoesisch: schwarz mit rotem oder ockerfarbenem Band, reich vergoldetes Heck.
// - Spanisch: rot und schwarz, Schnitzwerk gelb und gold (die Santisima Trinidad trug Rot mit schwarzen Baendern).
// - Niederlaendisch: geoeltes Holz, gruene oder rote Verzierung, Unterwasser weiss (Bleiweiss mit Talg).
// - Vor dem Kupfer: Unterwasser mit Teer und Pech (schwarz) oder "white stuff" (Bleiweiss, Talg, Schwefel).
// Preise: je geaendertem Feld, nach Schiffsgroesse. Kupferbeschlag ist teuer (Tausende Bleche), Blattgold auch.
#include "AntilliaShip.h"
#include "AntilliaShipGenerator.h"
#include "AntilliaPort.h"
#include "AntilliaEconomy.h"
#include "AntilliaCareer.h"
#include "AntilliaTimeOfDay.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ImageUtils.h"
#include "AntilliaSave.h"

namespace
{
	struct FPaintOpt { const TCHAR* Name; FLinearColor C; int32 Price; };
	const FLinearColor PBlack(0.018f, 0.016f, 0.014f), POchre(0.40f, 0.25f, 0.055f), PWood(0.16f, 0.09f, 0.045f), PWhite(0.52f, 0.50f, 0.44f);
	// Feld 0: Bordwand ueber der Wasserlinie
	const FPaintOpt GHull[] = {
		{ TEXT("Schwarz"), PBlack, 300 },
		{ TEXT("Holz, geoelt"), PWood, 200 },
		{ TEXT("Ochsenblutrot"), FLinearColor(0.16f, 0.02f, 0.014f), 320 },
		{ TEXT("Preussischblau"), FLinearColor(0.018f, 0.035f, 0.09f), 420 },
		{ TEXT("Dunkelgruen"), FLinearColor(0.02f, 0.06f, 0.03f), 320 },
	};
	// Feld 1: Band auf Hoehe der Pforten
	const FPaintOpt GStrake[] = {
		{ TEXT("Gelber Ocker"), POchre, 150 },
		{ TEXT("Schwarz"), PBlack, 120 },
		{ TEXT("Rot"), FLinearColor(0.30f, 0.05f, 0.035f), 160 },
		{ TEXT("Weiss"), PWhite, 150 },
		{ TEXT("Blau"), FLinearColor(0.05f, 0.16f, 0.36f), 220 },
		{ TEXT("Strohgelb"), FLinearColor(0.55f, 0.42f, 0.12f), 160 },
	};
	// Feld 2: Heck und Schnitzwerk
	const FPaintOpt GTrim[] = {
		{ TEXT("Rot"), FLinearColor(0.45f, 0.06f, 0.04f), 150 },
		{ TEXT("Blattgold"), FLinearColor(0.70f, 0.48f, 0.12f), 900 },
		{ TEXT("Ocker"), POchre, 150 },
		{ TEXT("Blau"), FLinearColor(0.05f, 0.12f, 0.35f), 220 },
		{ TEXT("Gruen"), FLinearColor(0.08f, 0.22f, 0.10f), 200 },
		{ TEXT("Schwarz"), PBlack, 120 },
	};
	// Feld 3: Unterwasserschiff
	const FPaintOpt GBottom[] = {
		{ TEXT("Kupferbeschlag"), FLinearColor(0.42f, 0.17f, 0.07f), 2500 },
		{ TEXT("Teer und Pech"), FLinearColor(0.022f, 0.019f, 0.016f), 120 },
		{ TEXT("Weisse Bleifarbe"), FLinearColor(0.72f, 0.69f, 0.60f), 220 },
	};
	const FPaintOpt* Slot(int32 S, int32& N)
	{
		switch (S)
		{
		case 0: N = UE_ARRAY_COUNT(GHull); return GHull;
		case 1: N = UE_ARRAY_COUNT(GStrake); return GStrake;
		case 2: N = UE_ARRAY_COUNT(GTrim); return GTrim;
		default: N = UE_ARRAY_COUNT(GBottom); return GBottom;
		}
	}
	// Vorlagen nach Nation: Bordwand, Band, Heck, Unterwasser (-1: Kupfer ab 1780, sonst die zweite Angabe)
	struct FPreset { const TCHAR* Name; int32 V[4]; int32 PreCopper; };
	const FPreset GPresets[] = {
		{ TEXT("Britisch: Ocker und Schwarz"), { 0, 0, 0, -1 }, 2 },
		{ TEXT("Franzoesisch: Rot und Schwarz"), { 0, 2, 1, -1 }, 1 },
		{ TEXT("Spanisch: Rot, Schwarz, Gelb"), { 2, 1, 1, -1 }, 2 },
		{ TEXT("Niederlaendisch: Holz und Gruen"), { 1, 0, 4, 2 }, 2 },
		{ TEXT("Amerikanisch: Schwarz und Weiss"), { 0, 3, 0, -1 }, 1 },
		{ TEXT("Piraten: alles dunkel"), { 0, 1, 5, 1 }, 1 },
	};

	int32 CurrentYear(UWorld* W)
	{
		for (TActorIterator<AAntilliaTimeOfDay> It(W); It; ++It) return It->Year;
		return 1780;
	}
}

int32 AAntilliaShip::NumPaintOptions(int32 S) { int32 N = 0; Slot(S, N); return N; }
FString AAntilliaShip::PaintOptionName(int32 S, int32 Idx) { int32 N = 0; const FPaintOpt* O = Slot(S, N); return O[FMath::Clamp(Idx, 0, N - 1)].Name; }
FLinearColor AAntilliaShip::PaintOptionColor(int32 S, int32 Idx) { int32 N = 0; const FPaintOpt* O = Slot(S, N); return O[FMath::Clamp(Idx, 0, N - 1)].C; }
FString AAntilliaShip::PaintSlotName(int32 S)
{
	static const TCHAR* Names[] = { TEXT("Bordwand"), TEXT("Pfortenband"), TEXT("Heck, Schnitzwerk"), TEXT("Unterwasser") };
	return S >= 0 && S < 4 ? Names[S] : TEXT("Vorlage");
}

int32 AAntilliaShip::GetPaintIndex(int32 S) const
{
	return PaintChoice.IsValidIndex(S) && PaintChoice[S] >= 0 ? PaintChoice[S] : -1;
}

void AAntilliaShip::ApplyPaintChoice(FShipPaint& Pt) const
{
	if (PaintChoice.Num() != 4) return;
	if (PaintChoice[0] >= 0) Pt.Hull = Pt.Lids = PaintOptionColor(0, PaintChoice[0]);
	if (PaintChoice[1] >= 0) Pt.Strake = PaintOptionColor(1, PaintChoice[1]);
	if (PaintChoice[2] >= 0) Pt.Trim = PaintOptionColor(2, PaintChoice[2]);
	if (PaintChoice[3] >= 0) { Pt.Bottom = PaintChoice[3]; Pt.bCoppered = PaintChoice[3] == 0; }
}

int32 AAntilliaShip::GetPaintCost() const
{
	// Preis je geaendertem Feld, nach Schiffsgroesse (eine 30-m-Fregatte = 1)
	const float Size = FMath::Clamp(FMath::Square(HullLengthM / 30.f), 0.3f, 4.f);
	int32 Sum = 0;
	for (int32 S = 0; S < 4; ++S)
	{
		const int32 Now = PaintChoice.IsValidIndex(S) ? PaintChoice[S] : -1;
		const int32 Was = PaintOrig.IsValidIndex(S) ? PaintOrig[S] : -1;
		if (Now < 0 || Now == Was) continue;
		int32 N = 0;
		Sum += FMath::RoundToInt(Slot(S, N)[Now].Price * Size);
	}
	return Sum;
}

FString AAntilliaShip::GetPaintPresetName() const
{
	return GPresets[FMath::Clamp(PaintPreset, 0, (int32)UE_ARRAY_COUNT(GPresets) - 1)].Name;
}

void AAntilliaShip::SetPaintPreset(int32 Preset)
{
	PaintPreset = (Preset + UE_ARRAY_COUNT(GPresets)) % UE_ARRAY_COUNT(GPresets);
	const FPreset& Pr = GPresets[PaintPreset];
	PaintChoice.SetNum(4);
	for (int32 S = 0; S < 4; ++S) PaintChoice[S] = Pr.V[S];
	if (PaintChoice[3] < 0) PaintChoice[3] = CurrentYear(GetWorld()) >= 1780 ? 0 : Pr.PreCopper;
}

void AAntilliaShip::RebuildLook()
{
	// Neu bauen (der Generator faerbt den Rumpf beim Bauen), Flagge und Wimpel danach wiederherstellen
	const FName Flying = Nation;
	// Schaeden und Mannschaft bleiben, wie sie sind (der Neubau setzt sonst alles auf neu)
	FAntilliaSavedShip Keep;
	AntilliaSaveShip(this, Keep);
	ApplyClassStats();
	AntilliaApplyShipDamage(this, Keep);
	SetFlagNation(Flying);
	ApplyCustomFlags();
}

void AAntilliaShip::ApplyCustomFlags()
{
	UAntilliaCareer* Car = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaCareer>() : nullptr;
	if (!Car) return;
	TArray<AAntilliaShip*> Ships = GetPlayerFleet();
	if (!Ships.Contains(this)) Ships.Add(this);
	for (AAntilliaShip* S : Ships)
	{
		if (!S->Generator) continue;
		if (S->Nation == TEXT("PIR") && Car->UseFlagAsPirate()) S->Generator->SetFlagTexture(Car->GetCustomFlagTexture());
		if (Car->UseFlagAsHouse()) S->Generator->SetPennantTexture(Car->GetCustomPennantTexture());
		else if (UTexture2D* Std = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Textures/Flags/T_Pennant.T_Pennant"))) S->Generator->SetPennantTexture(Std);
	}
}

bool AAntilliaShip::HandlePaintInput(APlayerController* PC, AAntilliaPort* Port)
{
	UAntilliaEconomy* Eco = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr;
	if (!Eco) return false;
	auto Close = [&](bool bKeep)
	{
		if (!bKeep) { PaintChoice = PaintOrig; RebuildLook(); }
		bPaintOpen = false;
	};
	if (PC->WasInputKeyJustPressed(EKeys::Escape) || PC->WasInputKeyJustPressed(EKeys::U)) { Close(false); Eco->LastTradeText = TEXT("Anstrich unveraendert."); return true; }
	constexpr int32 Rows = 5; // 4 Felder und die Vorlage
	if (PC->WasInputKeyJustPressed(EKeys::Up) || PC->WasInputKeyJustPressed(EKeys::W)) PaintSel = (PaintSel + Rows - 1) % Rows;
	if (PC->WasInputKeyJustPressed(EKeys::Down) || PC->WasInputKeyJustPressed(EKeys::S)) PaintSel = (PaintSel + 1) % Rows;
	const int32 Step = (PC->WasInputKeyJustPressed(EKeys::Right) || PC->WasInputKeyJustPressed(EKeys::D)) ? 1 : ((PC->WasInputKeyJustPressed(EKeys::Left) || PC->WasInputKeyJustPressed(EKeys::A)) ? -1 : 0);
	if (Step != 0)
	{
		if (PaintSel == 4) SetPaintPreset(PaintPreset + Step);
		else
		{
			if (PaintChoice.Num() != 4) PaintChoice = { -1, -1, -1, -1 };
			const int32 N = NumPaintOptions(PaintSel);
			PaintChoice[PaintSel] = ((PaintChoice[PaintSel] < 0 ? 0 : PaintChoice[PaintSel] + Step) + N) % N;
		}
		RebuildLook(); // Vorschau am Schiff
	}
	if (PC->WasInputKeyJustPressed(EKeys::Enter))
	{
		const int32 Cost = GetPaintCost();
		if (Cost > Eco->Gold) { Eco->LastTradeText = FString::Printf(TEXT("Zu wenig Geld: der Anstrich kostet %d Taler."), Cost); return true; }
		Eco->Gold -= Cost;
		Eco->LastTradeText = Cost > 0 ? FString::Printf(TEXT("Die Werft hat die %s neu gestrichen: %d Taler."), *ShipName.ToString(), Cost) : TEXT("Anstrich unveraendert.");
		UE_LOG(LogTemp, Display, TEXT("[Werft] Anstrich %s: %s / %s / %s / %s, %d Taler, Kasse %d"), *ShipName.ToString(),
			*PaintOptionName(0, GetPaintIndex(0)), *PaintOptionName(1, PaintChoice.IsValidIndex(1) ? PaintChoice[1] : 0), *PaintOptionName(2, PaintChoice.IsValidIndex(2) ? PaintChoice[2] : 0),
			*PaintOptionName(3, PaintChoice.IsValidIndex(3) ? PaintChoice[3] : 0), Cost, Eco->Gold);
		PaintOrig = PaintChoice;
		Close(true);
		SaveGameState(TEXT("Neuer Anstrich"));
	}
	return true;
}

bool AAntilliaShip::HandleFlagInput(APlayerController* PC, AAntilliaPort* Port)
{
	UAntilliaEconomy* Eco = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr;
	UAntilliaCareer* Car = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaCareer>() : nullptr;
	if (!Eco || !Car) return false;
	constexpr int32 Price = 80; // Tuch und Arbeit des Segelmachers
	if (Car->FlagDesign.Num() != UAntilliaCareer::FlagFields) Car->FlagDesign = { 0, 0, 2, 1, 1, 3 };
	if (PC->WasInputKeyJustPressed(EKeys::Escape) || PC->WasInputKeyJustPressed(EKeys::J))
	{
		Car->FlagDesign = FlagOrig;
		Car->InvalidateFlag();
		ApplyCustomFlags();
		bFlagOpen = false;
		return true;
	}
	const int32 Rows = UAntilliaCareer::FlagFields;
	if (PC->WasInputKeyJustPressed(EKeys::Up) || PC->WasInputKeyJustPressed(EKeys::W)) FlagSel = (FlagSel + Rows - 1) % Rows;
	if (PC->WasInputKeyJustPressed(EKeys::Down) || PC->WasInputKeyJustPressed(EKeys::S)) FlagSel = (FlagSel + 1) % Rows;
	const int32 Step = (PC->WasInputKeyJustPressed(EKeys::Right) || PC->WasInputKeyJustPressed(EKeys::D)) ? 1 : ((PC->WasInputKeyJustPressed(EKeys::Left) || PC->WasInputKeyJustPressed(EKeys::A)) ? -1 : 0);
	if (Step != 0)
	{
		const int32 N = UAntilliaCareer::FlagNumValues(FlagSel);
		Car->FlagDesign[FlagSel] = (uint8)((Car->FlagDesign[FlagSel] + Step + N) % N);
		Car->InvalidateFlag();
		ApplyCustomFlags();
	}
	if (PC->WasInputKeyJustPressed(EKeys::Enter))
	{
		if (Car->FlagDesign != FlagOrig)
		{
			if (Eco->Gold < Price) { Eco->LastTradeText = FString::Printf(TEXT("Der Segelmacher will %d Taler."), Price); return true; }
			Eco->Gold -= Price;
			Eco->LastTradeText = FString::Printf(TEXT("Der Segelmacher naeht die neue Flagge: %d Taler."), Price);
		}
		FlagOrig = Car->FlagDesign;
		bFlagOpen = false;
		ApplyCustomFlags();
		SaveGameState(TEXT("Neue Flagge"));
	}
	return true;
}

void AAntilliaShip::LiveryTest(APlayerController* PC)
{
	// -AntilliaLiveryTest=paint|flag: im Hafen Port Royal ohne Tastatur die Werft bzw. den Segelmacher bedienen
	static FString Mode;
	static const bool bTest = FParse::Value(FCommandLine::Get(), TEXT("AntilliaLiveryTest="), Mode);
	if (!bTest || !IsPlayerControlled()) return;
	UAntilliaEconomy* Eco = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr;
	UAntilliaCareer* Car = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaCareer>() : nullptr;
	if (!Eco || !Car) return;
	const float T = GetWorld()->GetTimeSeconds();
	if (LiveryTestStep == 0 && T > 8.f)
	{
		AAntilliaPort* Pr = nullptr;
		for (TActorIterator<AAntilliaPort> It(GetWorld()); It; ++It) if (It->PortId == TEXT("portroyal")) Pr = *It;
		if (!Pr) return;
		SetActorLocation(Pr->Anchorage); NearPort = Pr; SpeedKnots = 0.f;
		bPortOpen = true; bAnchored = true;
		Eco->Gold += 20000;
		++LiveryTestStep;
		UE_LOG(LogTemp, Display, TEXT("[Werft] Test %s in %s, Werft %s, Kasse %d"), *Mode, *Pr->PortName.ToString(), GetYardOffers(Pr).Num() > 0 ? TEXT("ja") : TEXT("nein"), Eco->Gold);
		if (Mode == TEXT("flag"))
		{
			// Alle Symbole als Bilder ablegen (Saved/FlagTest), damit man sie pruefen kann
			for (int32 Sym = 1; Sym < UAntilliaCareer::FlagNumValues(3); ++Sym)
			{
				const TArray<uint8> D = { (uint8)(Sym % 2 == 0 ? 4 : 0), (uint8)(Sym % 7), 2, (uint8)Sym, 1, 0 };
				TArray<FColor> Px;
				UAntilliaCareer::RenderFlag(D, false, 512, 256, Px);
				FImageUtils::SaveImageByExtension(*(FPaths::ProjectSavedDir() / FString::Printf(TEXT("FlagTest/Flagge_%d.png"), Sym)), FImageView(Px.GetData(), 512, 256));
			}
			FlagOrig = Car->FlagDesign;
			Car->FlagDesign = { 0, 6, 3, 1, 1, 2 }; // schwarz, roter Rand, weisser Totenkopf, Piratenflagge und Wimpel
			Car->InvalidateFlag();
			bFlagOpen = true; FlagSel = 3;
			ApplyCustomFlags();
		}
		else
		{
			PaintOrig = PaintChoice;
			bPaintOpen = true; PaintSel = 4;
			SetPaintPreset(1);
			RebuildLook();
			UE_LOG(LogTemp, Display, TEXT("[Werft] Vorlage %s: %d Taler"), *GetPaintPresetName(), GetPaintCost());
		}
	}
	else if (LiveryTestStep == 1 && T > 16.f)
	{
		++LiveryTestStep;
		if (Mode == TEXT("flag"))
		{
			FlagOrig = Car->FlagDesign;
			bPortOpen = false;
			bFlagOpen = false;
			Car->Career = ECareer::Pirate;
			SetFlagNation(TEXT("PIR"));
			ApplyCustomFlags();
			UE_LOG(LogTemp, Display, TEXT("[Werft] Flagge: %s, %s, %s, %s, %s; als Piratenflagge %s, als Wimpel %s"),
				*UAntilliaCareer::FlagValueName(0, Car->FlagDesign[0]), *UAntilliaCareer::FlagValueName(1, Car->FlagDesign[1]), *UAntilliaCareer::FlagValueName(2, Car->FlagDesign[2]),
				*UAntilliaCareer::FlagValueName(3, Car->FlagDesign[3]), *UAntilliaCareer::FlagValueName(4, Car->FlagDesign[4]),
				Car->UseFlagAsPirate() ? TEXT("ja") : TEXT("nein"), Car->UseFlagAsHouse() ? TEXT("ja") : TEXT("nein"));
		}
		else
		{
			const int32 Cost = GetPaintCost();
			Eco->Gold -= Cost;
			PaintOrig = PaintChoice;
			bPaintOpen = false;
			UE_LOG(LogTemp, Display, TEXT("[Werft] bezahlt %d Taler, Kasse %d"), Cost, Eco->Gold);
		}
	}
	else if (LiveryTestStep == 2 && T > 24.f && Mode != TEXT("flag"))
	{
		++LiveryTestStep;
		// eigene Wahl: blau, weiss, Blattgold, Teer
		bPaintOpen = true; PaintSel = 0;
		PaintChoice = { 3, 3, 1, 1 };
		const int32 Cost = GetPaintCost();
		RebuildLook();
		UE_LOG(LogTemp, Display, TEXT("[Werft] eigene Farben: %s / %s / %s / %s, %d Taler"), *PaintOptionName(0, 3), *PaintOptionName(1, 3), *PaintOptionName(2, 1), *PaintOptionName(3, 1), Cost);
	}
}
