#include "AntilliaHUD.h"
#include "AntilliaAudio.h"
#include "AntilliaShip.h"
#include "AntilliaPort.h"
#include "AntilliaEconomy.h"
#include "AntilliaCareer.h"
#include "AntilliaShipDamage.h"
#include "AntilliaBattle.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Canvas.h"
#include "CanvasItem.h"
#include "RenderUtils.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "AntilliaWorldTerrain.h"
#include "AntilliaWindSubsystem.h"
#include "AntilliaTimeOfDay.h"
#include "EngineUtils.h"
#include "AntilliaTypes.h"
#include "Engine/DataTable.h"

namespace
{
	const FLinearColor Parchment(0.86f, 0.78f, 0.58f, 1.f);
	const FLinearColor Ink(0.16f, 0.10f, 0.05f, 1.f);
	const FLinearColor Panel(0.05f, 0.04f, 0.03f, 0.82f);
}

void AAntilliaHUD::DrawHUD()
{
	Super::DrawHUD();
	AAntilliaShip* Ship = Cast<AAntilliaShip>(GetOwningPawn());
	if (!Ship || !Canvas) return;
	ChartRect = FBox2D(ForceInit);
	Buttons.Reset();
	if (Ship->bTitleOpen) { DrawTitle(Ship); return; }
	if (Ship->IsChartOpen())
	{
		DrawChart(Ship);
		return;
	}
	if (Ship->IsSoundPanelOpen()) DrawSoundPanel(Ship);
	// Weltkarte: Hafen- und Schiffsmarker; Begegnung; geladenes Gefecht mit Lage und Bericht
	WorldMarkers.Reset();
	if (Ship->IsBattleResultOpen()) { DrawBattleStatus(Ship); return; }
	if (Ship->IsWorldMap() && !Ship->IsPortScreenOpen()) DrawWorldMarkers(Ship);
	const bool bWorldHud = Ship->IsWorldMap() && !Ship->IsPortScreenOpen() && !Ship->IsLogOpen();
	if (bWorldHud && !Ship->IsEncounterOpen()) DrawWorldHud(Ship);
	if (Ship->IsEncounterOpen()) { DrawEncounter(Ship); return; }
	if (Ship->IsBattleMode()) { DrawBattleHud(Ship); if (Ship->GetBoardingInfo()) DrawBoarding(Ship); return; }
	// Laufbahn und Kasse oben rechts
	{
		const float Sc0 = Canvas->ClipY / 1080.f;
		UAntilliaCareer* Career = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaCareer>() : nullptr;
		UAntilliaEconomy* Eco0 = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr;
		if (Career && Eco0 && !bWorldHud && !Ship->IsPortScreenOpen())
		{
			FString Line = FString::Printf(TEXT("%s   |   %d Taler   |   Laderaum %d/%d"), *Career->GetCareerText().ToString(), Eco0->Gold, Eco0->GetCargoUsed(), Eco0->CargoCapacity);
			if (Career->Wanted.Num() > 0)
			{
				FString W;
				for (const FName& N : Career->Wanted) W += (W.IsEmpty() ? TEXT("") : TEXT(", ")) + UAntilliaCareer::NationName(N);
				Line += FString::Printf(TEXT("   |   gesucht von: %s"), *W);
			}
			if (Ship->IsTowing()) Line += FString::Printf(TEXT("   |   Boote schleppen (%.1f kn, Mannschaft %.0f %% muede)"), Ship->GetTowKnots(), Ship->GetTowFatigue() * 100.f);
			float Tw0 = 0.f, Th0 = 0.f;
			UFont* F0 = GEngine->GetMediumFont();
			GetTextSize(Line, Tw0, Th0, F0, 1.1f * Sc0);
			DrawRect(Panel, Canvas->ClipX - Tw0 - 40.f * Sc0, 14.f * Sc0, Tw0 + 28.f * Sc0, Th0 + 12.f * Sc0);
			DrawText(Line, Parchment, Canvas->ClipX - Tw0 - 26.f * Sc0, 20.f * Sc0, F0, 1.1f * Sc0);
		}
		if (AAntilliaShip* Prize = Ship->GetPrizeInReach())
		{
			const FString Hint = FString::Printf(TEXT("%s hat die Flagge gestrichen  -  T: entern und als Prise nehmen"), *Prize->ShipName.ToString());
			float Tw1 = 0.f, Th1 = 0.f;
			UFont* F1 = GEngine->GetMediumFont();
			GetTextSize(Hint, Tw1, Th1, F1, 1.3f * Sc0);
			const float X1 = (Canvas->ClipX - Tw1) * 0.5f, Y1 = Canvas->ClipY * 0.74f;
			DrawRect(Panel, X1 - 20.f * Sc0, Y1 - 10.f * Sc0, Tw1 + 40.f * Sc0, Th1 + 20.f * Sc0);
			DrawText(Hint, Parchment, X1, Y1, F1, 1.3f * Sc0);
		}
		if (Ship->GetBoardingInfo()) DrawBoarding(Ship);
		else if (!Ship->GetBoardHint().IsEmpty())
		{
			const FString& Hint = Ship->GetBoardHint();
			float Tw2 = 0.f, Th2 = 0.f;
			UFont* F2 = GEngine->GetMediumFont();
			GetTextSize(Hint, Tw2, Th2, F2, 1.2f * Sc0);
			const float X2 = (Canvas->ClipX - Tw2) * 0.5f, Y2 = Canvas->ClipY * 0.68f;
			DrawRect(Panel, X2 - 20.f * Sc0, Y2 - 10.f * Sc0, Tw2 + 40.f * Sc0, Th2 + 20.f * Sc0);
			DrawText(Hint, Ship->CanBoardNow() ? FLinearColor(1.f, 0.85f, 0.45f, 1.f) : Parchment, X2, Y2, F2, 1.2f * Sc0);
		}
	}

	// Schiffsbuch auf See (im Hafen unten mit Anheuern)
	if (Ship->IsLogOpen() && !Ship->IsPortScreenOpen()) { DrawShipLog(Ship); return; }
	AAntilliaPort* Port = Ship->GetNearPort();
	if (!Port || (Ship->GetBoardingInfo() && !Ship->IsPortScreenOpen())) return;
	if (bWorldHud) return; // Weltkarte: Knopf "anlaufen" im HUD

	if (Ship->IsPortScreenOpen())
	{
		if (Ship->IsLogOpen()) DrawShipLog(Ship);
		else if (Ship->IsHomeOpen()) DrawHome(Ship, Port);
		else if (Ship->IsRepairOpen()) DrawRepair(Ship, Port);
		else if (Ship->IsTavernOpen()) DrawTavern(Ship, Port);
		else if (Ship->IsPaintOpen()) DrawPaint(Ship);
		else if (Ship->IsFlagDesignerOpen()) DrawFlagDesigner(Ship);
		else if (Ship->IsYardOpen()) DrawYard(Ship, Port); else DrawPortScreen(Ship, Port);
		return;
	}
	const FString Hint = Ship->SpeedKnots < 2.f
		? FString::Printf(TEXT("%s  -  F: einlaufen und handeln"), *Port->PortName.ToString())
		: FString::Printf(TEXT("%s voraus  -  Fahrt aufheben (Segel bergen), dann F"), *Port->PortName.ToString());
	const float Sc = Canvas->ClipY / 1080.f;
	UFont* Font = GEngine->GetMediumFont();
	float Tw = 0.f, Th = 0.f;
	GetTextSize(Hint, Tw, Th, Font, 1.3f * Sc);
	const float X = (Canvas->ClipX - Tw) * 0.5f, Y = Canvas->ClipY * 0.82f;
	DrawRect(Panel, X - 20.f * Sc, Y - 10.f * Sc, Tw + 40.f * Sc, Th + 20.f * Sc);
	DrawText(Hint, Parchment, X, Y, Font, 1.3f * Sc);
}

void AAntilliaHUD::DrawMarket(AAntilliaShip* Ship, AAntilliaPort* Port)
{
	UAntilliaEconomy* Eco = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr;
	if (!Eco) return;
	const TArray<FPortMarketEntry> Market = Eco->GetMarket(Port->PortId);

	// Canvas-Farben sind linear: fuer dunkle Tinte und warmes Pergament muessen die Werte deutlich kleiner sein als in sRGB
	const FLinearColor Paper(0.60f, 0.47f, 0.25f, 0.97f);
	const FLinearColor PaperEdge(0.36f, 0.25f, 0.11f, 1.f);
	const FLinearColor InkD(0.012f, 0.007f, 0.003f, 1.f);
	const FLinearColor InkSoft(0.06f, 0.035f, 0.015f, 1.f);
	const FLinearColor Good(0.01f, 0.13f, 0.02f, 1.f);
	const FLinearColor Sel(0.25f, 0.13f, 0.04f, 0.45f);

	const float Sc = Canvas->ClipY / 1080.f;
	UFont* Font = GEngine->GetLargeFont();
	const float TS = 1.3f * Sc;          // Tabellenschrift
	const float RowH = 50.f * Sc;
	const float W = 1100.f * Sc;
	const float HeadH = 170.f * Sc, FootH = 160.f * Sc;
	const float H = HeadH + Market.Num() * RowH + FootH;
	const float X0 = (Canvas->ClipX - W) * 0.5f, Y0 = FMath::Max(10.f, (Canvas->ClipY - H) * 0.5f);

	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.35f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY); // Welt abdunkeln
	DrawRect(PaperEdge, X0 - 10.f * Sc, Y0 - 10.f * Sc, W + 20.f * Sc, H + 20.f * Sc);
	DrawRect(Paper, X0, Y0, W, H);

	static const TCHAR* NationNames[] = { TEXT("ENG"), TEXT("England"), TEXT("ESP"), TEXT("Spanien"), TEXT("FRA"), TEXT("Frankreich"), TEXT("NED"), TEXT("Niederlande"), TEXT("DAN"), TEXT("Daenemark"), TEXT("SWE"), TEXT("Schweden"), TEXT("USA"), TEXT("Vereinigte Staaten"), TEXT("PIR"), TEXT("Piraten") };
	FString Nat = Port->Nation.ToString();
	for (int32 i = 0; i < UE_ARRAY_COUNT(NationNames); i += 2) if (Nat == NationNames[i]) { Nat = NationNames[i + 1]; break; }

	auto Right = [&](const FString& S, const FLinearColor& C, float Xr, float Y, float Scale)
	{
		float Tw = 0.f, Th = 0.f;
		GetTextSize(S, Tw, Th, Font, Scale);
		DrawText(S, C, Xr - Tw, Y, Font, Scale);
	};

	float Y = Y0 + 22.f * Sc;
	DrawText(FString::Printf(TEXT("Markt von %s"), *Port->PortName.ToString()), InkD, X0 + 36.f * Sc, Y, Font, 2.3f * Sc);
	Right(Nat, InkSoft, X0 + W - 36.f * Sc, Y + 14.f * Sc, 1.2f * Sc);
	Y += 74.f * Sc;
	DrawText(FString::Printf(TEXT("Kasse: %d Taler        Laderaum: %d / %d t"), Eco->Gold, Eco->GetCargoUsed(), Eco->CargoCapacity), InkD, X0 + 36.f * Sc, Y, Font, 1.35f * Sc);
	Y += 48.f * Sc;

	// Spalten: Ware links, Zahlen rechtsbuendig
	const float CName = 36.f, CR[] = { 640.f, 790.f, 940.f, 1064.f };
	static const TCHAR* Head[] = { TEXT("im Hafen"), TEXT("Kaufen"), TEXT("Verkaufen"), TEXT("an Bord") };
	DrawText(TEXT("Ware"), InkSoft, X0 + CName * Sc, Y, Font, 1.1f * Sc);
	for (int32 c = 0; c < 4; ++c) Right(Head[c], InkSoft, X0 + CR[c] * Sc, Y, 1.1f * Sc);
	Y += 30.f * Sc;
	DrawRect(InkD, X0 + 24.f * Sc, Y, W - 48.f * Sc, 2.f * Sc);
	Y += 8.f * Sc;

	for (int32 i = 0; i < Market.Num(); ++i)
	{
		const FPortMarketEntry& E = Market[i];
		if (i == Ship->GetMarketSelection())
		{
			DrawRect(Sel, X0 + 20.f * Sc, Y - 2.f * Sc, W - 40.f * Sc, RowH - 4.f * Sc);
			DrawText(TEXT(">"), InkD, X0 + 14.f * Sc, Y + 4.f * Sc, Font, TS);
		}
		const float Ty = Y + 6.f * Sc;
		DrawText(E.Name.ToString(), InkD, X0 + CName * Sc, Ty, Font, TS);
		if (E.bProduced || E.bDemanded)
		{
			float Tw = 0.f, Th = 0.f;
			GetTextSize(E.Name.ToString(), Tw, Th, Font, TS);
			DrawText(E.bProduced ? TEXT("Erzeugnis") : TEXT("gefragt"), E.bProduced ? Good : FLinearColor(0.18f, 0.02f, 0.01f), X0 + CName * Sc + Tw + 14.f * Sc, Ty + 3.f * Sc, Font, 1.0f * Sc);
		}
		Right(FString::FromInt(E.Stock), InkD, X0 + CR[0] * Sc, Ty, TS);
		Right(FString::FromInt(E.BuyPrice), E.bProduced ? Good : InkD, X0 + CR[1] * Sc, Ty, TS);
		Right(FString::FromInt(E.SellPrice), E.bDemanded ? Good : InkD, X0 + CR[2] * Sc, Ty, TS);
		Right(E.OnBoard > 0 ? FString::FromInt(E.OnBoard) : FString(TEXT("-")), InkD, X0 + CR[3] * Sc, Ty, TS);
		Y += RowH;
	}
	DrawRect(InkD, X0 + 24.f * Sc, Y + 4.f * Sc, W - 48.f * Sc, 1.f * Sc);
	Y += 18.f * Sc;
	if (!Eco->LastTradeText.IsEmpty()) DrawText(Eco->LastTradeText, InkD, X0 + 36.f * Sc, Y, Font, 1.3f * Sc);
	Y += 50.f * Sc;
	DrawText(TEXT("W/S waehlen    B kaufen    N verkaufen    Umschalt: 10 Stueck    Y Werft    F ablegen"), InkSoft, X0 + 36.f * Sc, Y, Font, 1.15f * Sc);
	if (UAntilliaCareer* Career = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaCareer>() : nullptr)
	{
		FString Opt;
		if (Port->Nation == TEXT("PIR")) Opt = Career->Career != ECareer::Pirate ? TEXT("P: die schwarze Flagge hissen") : TEXT("");
		else if (Career->Career == ECareer::Trader) Opt = TEXT("K: Kaperbrief dieser Nation kaufen (1000 Taler)");
		else if (Career->Career == ECareer::Privateer) Opt = Port->Nation == Career->PlayerNation ? TEXT("L: Kaperbrief zurueckgeben") : TEXT("K: Kaperbrief dieser Nation statt des alten (1000 Taler)    L: Kaperbrief zurueckgeben");
		else Opt = TEXT("L: Begnadigung kaufen (2000 Taler)");
		if (!Opt.IsEmpty()) DrawText(Opt, InkSoft, X0 + 36.f * Sc, Y + 34.f * Sc, Font, 1.15f * Sc);
		DrawText(TEXT("T Taverne    I Schiffsbuch    R Reparatur    V Heimathafen    U Anstrich    J Flagge"), InkSoft, X0 + 36.f * Sc, Y + 68.f * Sc, Font, 1.15f * Sc);
	}
}

void AAntilliaHUD::DrawChart(AAntilliaShip* Ship)
{
	AAntilliaWorldTerrain* Terrain = nullptr;
	for (TActorIterator<AAntilliaWorldTerrain> It(GetWorld()); It; ++It) { Terrain = *It; break; }
	UTexture2D* Tex = Terrain ? Terrain->GetChartTexture() : nullptr;
	const float Sc = Canvas->ClipY / 1080.f;
	UFont* Font = GEngine->GetMediumFont();
	UFont* Small = GEngine->GetSmallFont();
	DrawRect(FLinearColor(0.02f, 0.015f, 0.01f, 0.92f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	if (!Tex)
	{
		DrawText(TEXT("Keine Seekarte auf dieser Karte (nur in der Karibik)  -  M schliessen"), Parchment, 60.f * Sc, 60.f * Sc, Font, 1.4f * Sc);
		return;
	}
	// Karte einpassen
	const float Margin = 60.f * Sc;
	float Wc = Canvas->ClipX - 2.f * Margin, Hc = Wc / Terrain->GetChartAspect();
	if (Hc > Canvas->ClipY - 2.f * Margin - 60.f * Sc) { Hc = Canvas->ClipY - 2.f * Margin - 60.f * Sc; Wc = Hc * Terrain->GetChartAspect(); }
	const float X0 = (Canvas->ClipX - Wc) * 0.5f, Y0 = Margin + 50.f * Sc;
	ChartRect = FBox2D(FVector2D(X0, Y0), FVector2D(X0 + Wc, Y0 + Hc));
	DrawRect(FLinearColor(0.35f, 0.24f, 0.12f), X0 - 6.f * Sc, Y0 - 6.f * Sc, Wc + 12.f * Sc, Hc + 12.f * Sc);
	DrawTextureSimple(Tex, X0, Y0, Wc / Tex->GetSizeX());

	auto ToScreen = [&](const FVector2D& Wp) { const FVector2D U = Terrain->WorldToChart(Wp); return FVector2D(X0 + U.X * Wc, Y0 + U.Y * Hc); };

	// Gradzahlen am Rand (Netz alle 5 Grad liegt schon in der Kartentextur)
	{
		const float Ls = 1.0f * Sc;
		for (int32 Lon = -95; Lon <= -60; Lon += 5)
		{
			const FVector2D P = ToScreen(AntilliaRules::GeoToWorld((float)Lon, 20.f));
			if (P.X < X0 + 20.f * Sc || P.X > X0 + Wc - 20.f * Sc) continue;
			const FString S = FString::Printf(TEXT("%d\u00B0 W"), -Lon);
			float Tw = 0.f, Th = 0.f; GetTextSize(S, Tw, Th, Small, Ls);
			DrawText(S, Parchment, P.X - Tw * 0.5f, Y0 - Th - 8.f * Sc, Small, Ls);
		}
		for (int32 Lat = 10; Lat <= 30; Lat += 5)
		{
			const FVector2D P = ToScreen(AntilliaRules::GeoToWorld(-80.f, (float)Lat));
			if (P.Y < Y0 + 10.f * Sc || P.Y > Y0 + Hc - 10.f * Sc) continue;
			const FString S = FString::Printf(TEXT("%d\u00B0 N"), Lat);
			float Tw = 0.f, Th = 0.f; GetTextSize(S, Tw, Th, Small, Ls);
			DrawText(S, Parchment, X0 - Tw - 10.f * Sc, P.Y - Th * 0.5f, Small, Ls);
		}
	}

	// Haefen mit Nationalfarbe; Namen nur dort, wo sie nichts ueberdecken (dichte Kleine Antillen)
	TArray<FBox2D> Taken;
	struct FPortMark { FVector2D P; FString Name; };
	TArray<FPortMark> Marks;
	for (TActorIterator<AAntilliaPort> It(GetWorld()); It; ++It)
	{
		const FVector2D P = ToScreen(FVector2D(It->GetActorLocation().X, It->GetActorLocation().Y));
		Marks.Add({ P, It->PortName.ToString() });
		Taken.Add(FBox2D(P - FVector2D(6.f * Sc), P + FVector2D(6.f * Sc)));
	}
	const float LabelScale = 1.2f * Sc;
	for (const FPortMark& M : Marks)
	{
		float Tw = 0.f, Th = 0.f;
		GetTextSize(M.Name, Tw, Th, Small, LabelScale);
		const FVector2D Offs[] = { FVector2D(9.f * Sc, -Th * 0.5f), FVector2D(-9.f * Sc - Tw, -Th * 0.5f), FVector2D(-Tw * 0.5f, -Th - 7.f * Sc), FVector2D(-Tw * 0.5f, 7.f * Sc) };
		for (const FVector2D& O : Offs)
		{
			const FBox2D Box(M.P + O, M.P + O + FVector2D(Tw, Th));
			bool bFree = Box.Min.X > X0 && Box.Max.X < X0 + Wc && Box.Min.Y > Y0 && Box.Max.Y < Y0 + Hc;
			for (const FBox2D& T : Taken)
			{
				const bool bSelf = T.IsInside(M.P);
				if (!bSelf && T.Intersect(Box)) { bFree = false; break; }
			}
			if (!bFree) continue;
			Taken.Add(Box);
			DrawText(M.Name, FLinearColor(0.025f, 0.015f, 0.006f), Box.Min.X, Box.Min.Y, Small, LabelScale); // Canvas linear: dunkle Tinte
			break;
		}
	}
	for (TActorIterator<AAntilliaPort> It(GetWorld()); It; ++It)
	{
		const FVector2D P = ToScreen(FVector2D(It->GetActorLocation().X, It->GetActorLocation().Y));
		const FName N = It->Nation;
		FLinearColor C(0.15f, 0.12f, 0.1f);
		if (N == TEXT("ENG")) C = FLinearColor(0.6f, 0.05f, 0.04f);
		else if (N == TEXT("ESP")) C = FLinearColor(0.75f, 0.55f, 0.02f);
		else if (N == TEXT("FRA")) C = FLinearColor(0.08f, 0.15f, 0.55f);
		else if (N == TEXT("NED")) C = FLinearColor(0.85f, 0.35f, 0.02f);
		else if (N == TEXT("DAN")) C = FLinearColor(0.7f, 0.1f, 0.2f);
		else if (N == TEXT("SWE")) C = FLinearColor(0.1f, 0.35f, 0.7f);
		else if (N == TEXT("PIR")) C = FLinearColor(0.02f, 0.02f, 0.02f);
		const float R = 5.f * Sc;
		DrawRect(Ink, P.X - R - 1.f, P.Y - R - 1.f, 2.f * R + 2.f, 2.f * R + 2.f);
		DrawRect(C, P.X - R, P.Y - R, 2.f * R, 2.f * R);
	}

	// Kurs
	const FVector2D Me = ToScreen(FVector2D(Ship->GetActorLocation().X, Ship->GetActorLocation().Y));
	if (Ship->HasCourse())
	{
		const FVector2D T = ToScreen(Ship->GetCourseTarget());
		// gestrichelte Linie ueber die Wegpunkte des Seewegs
		FVector2D From = Me;
		TArray<FVector2D> Pts;
		for (const FVector2D& W : Ship->GetCourseWaypoints()) Pts.Add(ToScreen(W));
		if (Pts.Num() == 0) Pts.Add(T);
		for (const FVector2D& To2 : Pts)
		{
			const FVector2D D = To2 - From;
			const int32 Seg = FMath::Max(1, FMath::RoundToInt(D.Size() / (12.f * Sc)));
			for (int32 i = 0; i < Seg; i += 2)
			{
				const FVector2D A = From + D * ((float)i / Seg), B = From + D * (FMath::Min(i + 1, Seg) / (float)Seg);
				DrawLine(A.X, A.Y, B.X, B.Y, FLinearColor(0.55f, 0.05f, 0.03f), 2.f * Sc);
			}
			From = To2;
		}
		DrawLine(T.X - 8.f * Sc, T.Y - 8.f * Sc, T.X + 8.f * Sc, T.Y + 8.f * Sc, FLinearColor(0.55f, 0.05f, 0.03f), 3.f * Sc);
		DrawLine(T.X - 8.f * Sc, T.Y + 8.f * Sc, T.X + 8.f * Sc, T.Y - 8.f * Sc, FLinearColor(0.55f, 0.05f, 0.03f), 3.f * Sc);
	}
	// Eigenes Schiff als Pfeil
	{
		const FVector F3 = Ship->GetActorForwardVector();
		const FVector2D F(F3.X, F3.Y);
		const FVector2D Rt(-F.Y, F.X);
		const float S = 14.f * Sc;
		const FVector2D Tip = Me + F * S, L = Me - F * S * 0.6f - Rt * S * 0.6f, R = Me - F * S * 0.6f + Rt * S * 0.6f;
		const FLinearColor Sh(0.02f, 0.02f, 0.02f);
		DrawLine(Tip.X, Tip.Y, L.X, L.Y, Sh, 3.f * Sc);
		DrawLine(L.X, L.Y, R.X, R.Y, Sh, 3.f * Sc);
		DrawLine(R.X, R.Y, Tip.X, Tip.Y, Sh, 3.f * Sc);
	}
	// Windrose: Pfeil wohin der Wind blaest
	FString WindTxt;
	if (const UAntilliaWindSubsystem* Wind = GetWorld()->GetSubsystem<UAntilliaWindSubsystem>())
	{
		const FVector Wd = Wind->GetWindToDirection();
		const FVector2D C(X0 + Wc - 70.f * Sc, Y0 + 70.f * Sc);
		const FVector2D E = C + FVector2D(Wd.X, Wd.Y).GetSafeNormal() * 45.f * Sc;
		const FVector2D S0 = C - FVector2D(Wd.X, Wd.Y).GetSafeNormal() * 45.f * Sc;
		DrawLine(S0.X, S0.Y, E.X, E.Y, Ink, 3.f * Sc);
		const FVector2D Bk = (S0 - E).GetSafeNormal() * 14.f * Sc;
		const FVector2D Pp(-Bk.Y, Bk.X);
		DrawLine(E.X, E.Y, E.X + Bk.X + Pp.X * 0.6f, E.Y + Bk.Y + Pp.Y * 0.6f, Ink, 3.f * Sc);
		DrawLine(E.X, E.Y, E.X + Bk.X - Pp.X * 0.6f, E.Y + Bk.Y - Pp.Y * 0.6f, Ink, 3.f * Sc);
		WindTxt = FString::Printf(TEXT("Wind %s, %.0f kn"), *Wind->GetWindDescription().ToString(), Wind->GetWindKnots());
		DrawText(TEXT("Wind"), Ink, C.X - 18.f * Sc, C.Y + 52.f * Sc, Small, 1.1f * Sc);
	}
	FString Date;
	for (TActorIterator<AAntilliaTimeOfDay> It(GetWorld()); It; ++It) { Date = It->GetDateText().ToString(); break; }
	DrawText(FString::Printf(TEXT("Seekarte der Karibik   %s"), *Date), Parchment, X0, Margin - 4.f * Sc, GEngine->GetLargeFont(), 1.5f * Sc);
	DrawText(FString::Printf(TEXT("Linksklick: Kurs setzen   Rechtsklick: Kurs aufheben   M: Karte schliessen   %s"), *WindTxt), Parchment, X0, Y0 + Hc + 14.f * Sc, Font, 1.1f * Sc);
}

void AAntilliaHUD::DrawYard(AAntilliaShip* Ship, AAntilliaPort* Port)
{
	UAntilliaEconomy* Eco = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr;
	if (!Eco) return;
	const TArray<FYardOffer> Offers = Ship->GetYardOffers(Port);
	TArray<AAntilliaShip*> Fleet = Ship->GetPlayerFleet();
	TArray<AAntilliaShip*> Escorts = Fleet;
	Escorts.Remove(Ship);

	// Gleiches Pergament wie der Markt
	const FLinearColor Paper(0.60f, 0.47f, 0.25f, 0.97f);
	const FLinearColor PaperEdge(0.36f, 0.25f, 0.11f, 1.f);
	const FLinearColor InkD(0.012f, 0.007f, 0.003f, 1.f);
	const FLinearColor InkSoft(0.06f, 0.035f, 0.015f, 1.f);
	const FLinearColor Dear(0.18f, 0.02f, 0.01f, 1.f);
	const FLinearColor Sel(0.25f, 0.13f, 0.04f, 0.45f);

	const float Sc = Canvas->ClipY / 1080.f;
	UFont* Font = GEngine->GetLargeFont();
	const float TS = 1.3f * Sc;
	const float RowH = 46.f * Sc;
	const float W = 1200.f * Sc;
	const float HeadH = 170.f * Sc, FootH = 170.f * Sc;
	const float SubH = Escorts.Num() > 0 ? 70.f * Sc : 0.f;
	const float H = HeadH + (Offers.Num() + Escorts.Num()) * RowH + SubH + FootH;
	const float X0 = (Canvas->ClipX - W) * 0.5f, Y0 = FMath::Max(10.f, (Canvas->ClipY - H) * 0.5f);

	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.35f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	DrawRect(PaperEdge, X0 - 10.f * Sc, Y0 - 10.f * Sc, W + 20.f * Sc, H + 20.f * Sc);
	DrawRect(Paper, X0, Y0, W, H);

	auto Right = [&](const FString& S, const FLinearColor& C, float Xr, float Y, float Scale)
	{
		float Tw = 0.f, Th = 0.f;
		GetTextSize(S, Tw, Th, Font, Scale);
		DrawText(S, C, Xr - Tw, Y, Font, Scale);
	};

	float Y = Y0 + 22.f * Sc;
	DrawText(FString::Printf(TEXT("Werft von %s"), *Port->PortName.ToString()), InkD, X0 + 36.f * Sc, Y, Font, 2.3f * Sc);
	Right(UAntilliaCareer::NationName(Port->Nation), InkSoft, X0 + W - 36.f * Sc, Y + 14.f * Sc, 1.2f * Sc);
	Y += 74.f * Sc;
	DrawText(FString::Printf(TEXT("Kasse: %d Taler        Flotte: %d Schiffe, Laderaum %d t        Begleiter %d / %d"),
		Eco->Gold, Fleet.Num(), Eco->CargoCapacity, Escorts.Num(), AAntilliaShip::MaxEscorts), InkD, X0 + 36.f * Sc, Y, Font, 1.3f * Sc);
	Y += 48.f * Sc;

	const float CName = 36.f, CR[] = { 760.f, 880.f, 1010.f, 1164.f };
	static const TCHAR* Head[] = { TEXT("Kanonen"), TEXT("Laderaum"), TEXT("Holz"), TEXT("Preis") };
	DrawText(TEXT("Schiff"), InkSoft, X0 + CName * Sc, Y, Font, 1.1f * Sc);
	for (int32 c = 0; c < 4; ++c) Right(Head[c], InkSoft, X0 + CR[c] * Sc, Y, 1.1f * Sc);
	Y += 30.f * Sc;
	DrawRect(InkD, X0 + 24.f * Sc, Y, W - 48.f * Sc, 2.f * Sc);
	Y += 8.f * Sc;

	auto Row = [&](int32 Index, const FString& Name, const FString& Cls, int32 Guns, int32 Cargo, const FString& Wood, const FString& Price, bool bAfford)
	{
		if (Index == Ship->GetYardSelection())
		{
			DrawRect(Sel, X0 + 20.f * Sc, Y - 2.f * Sc, W - 40.f * Sc, RowH - 4.f * Sc);
			DrawText(TEXT(">"), InkD, X0 + 14.f * Sc, Y + 4.f * Sc, Font, TS);
		}
		const float Ty = Y + 6.f * Sc;
		DrawText(Name, InkD, X0 + CName * Sc, Ty, Font, TS);
		float Tw = 0.f, Th = 0.f;
		GetTextSize(Name, Tw, Th, Font, TS);
		DrawText(Cls, InkSoft, X0 + CName * Sc + Tw + 14.f * Sc, Ty + 3.f * Sc, Font, 1.0f * Sc);
		Right(FString::FromInt(Guns), InkD, X0 + CR[0] * Sc, Ty, TS);
		Right(FString::Printf(TEXT("%d t"), Cargo), InkD, X0 + CR[1] * Sc, Ty, TS);
		Right(Wood, InkD, X0 + CR[2] * Sc, Ty, TS);
		Right(Price, bAfford ? InkD : Dear, X0 + CR[3] * Sc, Ty, TS);
		Y += RowH;
	};

	auto WoodName = [&](FName Wood)
	{
		const FWoodRow* Wr = Ship->WoodTable ? Ship->WoodTable->FindRow<FWoodRow>(Wood, TEXT("Werft")) : nullptr;
		return Wr ? Wr->DisplayName.ToString() : Wood.ToString();
	};

	for (int32 i = 0; i < Offers.Num(); ++i)
	{
		const FYardOffer& O = Offers[i];
		Row(i, O.Name, O.ClassName, O.Guns, O.Cargo, WoodName(O.Wood), FString::Printf(TEXT("%d"), O.Price), O.Price <= Eco->Gold);
	}
	if (Escorts.Num() > 0)
	{
		Y += 18.f * Sc;
		DrawText(TEXT("Eigene Begleiter (Verkauf zu 60 % des Wertes)"), InkSoft, X0 + CName * Sc, Y, Font, 1.1f * Sc);
		Y += 30.f * Sc;
		DrawRect(InkD, X0 + 24.f * Sc, Y, W - 48.f * Sc, 1.f * Sc);
		Y += 22.f * Sc;
		for (int32 j = 0; j < Escorts.Num(); ++j)
		{
			const AAntilliaShip* E = Escorts[j];
			const FShipClassRow* C = E->ShipTable ? E->ShipTable->FindRow<FShipClassRow>(E->ShipClass, TEXT("Werft")) : nullptr;
			Row(Offers.Num() + j, E->ShipName.ToString(), C ? C->DisplayName.ToString() : E->ShipClass.ToString(), E->GunCount, E->CargoTons,
				WoodName(E->PlankWood), FString::Printf(TEXT("+%d"), FMath::RoundToInt(E->GetShipValue() * 0.6f)), true);
		}
	}
	DrawRect(InkD, X0 + 24.f * Sc, Y + 4.f * Sc, W - 48.f * Sc, 1.f * Sc);
	Y += 18.f * Sc;
	if (!Eco->LastTradeText.IsEmpty()) DrawText(Eco->LastTradeText, InkD, X0 + 36.f * Sc, Y, Font, 1.3f * Sc);
	Y += 50.f * Sc;
	DrawText(TEXT("W/S waehlen    Enter kaufen als Begleiter    Umschalt+Enter kaufen als Flaggschiff    Enter bei Begleiter: verkaufen    Y zurueck"), InkSoft, X0 + 36.f * Sc, Y, Font, 1.1f * Sc);
	DrawText(TEXT("Begleiter folgen in Kiellinie und feuern auf deine Feinde. Tab wechselt das Schiff."), InkSoft, X0 + 36.f * Sc, Y + 32.f * Sc, Font, 1.1f * Sc);
}

void AAntilliaHUD::DrawBoarding(AAntilliaShip* Ship)
{
	// Entergefecht: Pergament unten in der Mitte mit dem Kraefteverhaeltnis
	const AAntilliaShip::FBoardingInfo* BI = Ship->GetBoardingInfo();
	if (!BI) return;
	const AAntilliaShip::FBoardingInfo& B = *BI;
	const FLinearColor Paper(0.60f, 0.47f, 0.25f, 0.95f);
	const FLinearColor PaperEdge(0.36f, 0.25f, 0.11f, 1.f);
	const FLinearColor InkD(0.012f, 0.007f, 0.003f, 1.f);
	const FLinearColor InkSoft(0.06f, 0.035f, 0.015f, 1.f);
	const FLinearColor AtkCol(0.32f, 0.04f, 0.02f, 1.f);
	const FLinearColor DefCol(0.02f, 0.05f, 0.20f, 1.f);
	const FLinearColor Win(0.01f, 0.13f, 0.02f, 1.f), Lose(0.30f, 0.02f, 0.01f, 1.f);

	const float Sc = Canvas->ClipY / 1080.f;
	UFont* Font = GEngine->GetLargeFont();
	const float W = 860.f * Sc, H = 290.f * Sc;
	const float X0 = (Canvas->ClipX - W) * 0.5f, Y0 = Canvas->ClipY - H - 36.f * Sc;
	DrawRect(PaperEdge, X0 - 8.f * Sc, Y0 - 8.f * Sc, W + 16.f * Sc, H + 16.f * Sc);
	DrawRect(Paper, X0, Y0, W, H);
	auto Right = [&](const FString& S, const FLinearColor& C, float Xr, float Y, float Scale)
	{
		float Tw = 0.f, Th = 0.f;
		GetTextSize(S, Tw, Th, Font, Scale);
		DrawText(S, C, Xr - Tw, Y, Font, Scale);
	};
	const float L = X0 + 30.f * Sc, R = X0 + W - 30.f * Sc;
	float Y = Y0 + 14.f * Sc;
	DrawText(TEXT("Entergefecht"), InkD, L, Y, Font, 1.9f * Sc);
	const int32 Secs = FMath::FloorToInt(B.Time);
	Right(FString::Printf(TEXT("%d:%02d"), Secs / 60, Secs % 60), InkSoft, R, Y + 8.f * Sc, 1.3f * Sc);
	Y += 46.f * Sc;
	const FString AtkN = B.AttackerName + (B.bAttackerIsPlayer ? TEXT(" (Ihr)") : TEXT(""));
	const FString DefN = B.DefenderName + (B.bDefenderIsPlayer ? TEXT(" (Ihr)") : TEXT(""));
	DrawText(FString::Printf(TEXT("Enterer: %s"), *AtkN), AtkCol, L, Y, Font, 1.15f * Sc);
	Right(FString::Printf(TEXT("Verteidiger: %s"), *DefN), DefCol, R, Y, 1.15f * Sc);
	Y += 32.f * Sc;

	// Kraefteverhaeltnis
	const float Sum = FMath::Max(1.f, B.AtkPower + B.DefPower);
	const float Bw = R - L, Bh = 24.f * Sc;
	const float Fa = B.Phase == 2 && B.Result.Contains(TEXT("genommen")) ? 1.f : (B.Phase == 2 && !B.Result.Contains(TEXT("genommen")) && B.Result.Contains(TEXT("zurueck")) ? 0.f : B.AtkPower / Sum);
	DrawRect(InkD, L - 2.f * Sc, Y - 2.f * Sc, Bw + 4.f * Sc, Bh + 4.f * Sc);
	DrawRect(AtkCol, L, Y, Bw * Fa, Bh);
	DrawRect(DefCol, L + Bw * Fa, Y, Bw * (1.f - Fa), Bh);
	DrawRect(Paper, L + Bw * 0.5f - 1.f * Sc, Y - 5.f * Sc, 2.f * Sc, 7.f * Sc);
	DrawRect(Paper, L + Bw * 0.5f - 1.f * Sc, Y + Bh - 2.f * Sc, 2.f * Sc, 7.f * Sc);
	{
		const FString Ratio = B.DefPower > 0.f ? FString::Printf(TEXT("%.1f : 1"), B.AtkPower / FMath::Max(1.f, B.DefPower)) : TEXT("-");
		float Tw = 0.f, Th = 0.f;
		GetTextSize(Ratio, Tw, Th, Font, 1.f * Sc);
		DrawText(Ratio, FLinearColor(0.9f, 0.85f, 0.7f, 1.f), L + Bw * Fa + (Fa > 0.5f ? -Tw - 10.f * Sc : 10.f * Sc), Y + (Bh - Th) * 0.5f, Font, 1.f * Sc);
	}
	Y += Bh + 14.f * Sc;

	// Zahlen beider Seiten
	const float Ts = 1.05f * Sc, Row = 26.f * Sc;
	auto Col = [&](float X, bool bRight, float Men, float Men0, float Mar, float Mor, int32 Loss, int32 Sw)
	{
		const FString Lines[] = {
			FString::Printf(TEXT("Leute im Kampf: %.0f von %.0f"), Men, Men0),
			FString::Printf(TEXT("davon Marinesoldaten: %.0f"), Mar),
			FString::Printf(TEXT("Moral: %.0f %%   Drehbassen: %d"), Mor, Sw),
			FString::Printf(TEXT("Tote und Verwundete: %d"), Loss) };
		for (int32 i = 0; i < 4; ++i)
		{
			if (bRight) Right(Lines[i], InkSoft, X, Y + i * Row, Ts);
			else DrawText(Lines[i], InkSoft, X, Y + i * Row, Font, Ts);
		}
	};
	Col(L, false, B.AtkMen, B.AtkMen0, B.AtkMarines, B.AtkMorale, B.AtkLoss, B.AtkSwivels);
	Col(R, true, B.DefMen, B.DefMen0, B.DefMarines, B.DefMorale, B.DefLoss, B.DefSwivels);
	Y += 4 * Row + 8.f * Sc;
	const bool bPlayerWon = (B.bAttackerIsPlayer && B.Result.Contains(TEXT("genommen"))) || (B.bDefenderIsPlayer && !B.Result.Contains(TEXT("genommen")));
	const FLinearColor PhaseCol = B.Phase < 2 ? InkD : (bPlayerWon ? Win : Lose);
	float Tw = 0.f, Th = 0.f;
	GetTextSize(B.PhaseText, Tw, Th, Font, 1.15f * Sc);
	DrawText(B.PhaseText, PhaseCol, X0 + (W - Tw) * 0.5f, Y, Font, 1.15f * Sc);
}

void AAntilliaHUD::DrawSoundPanel(AAntilliaShip* Ship)
{
	// Ton-Regler: kleines Pergament rechts, vier Balken (Gesamt, Kanonen, Effekte, Umgebung)
	UAntilliaAudio* Au = GetWorld()->GetSubsystem<UAntilliaAudio>();
	if (!Au) return;
	const FLinearColor Paper(0.60f, 0.47f, 0.25f, 0.95f);
	const FLinearColor PaperEdge(0.36f, 0.25f, 0.11f, 1.f);
	const FLinearColor InkD(0.012f, 0.007f, 0.003f, 1.f);
	const FLinearColor InkSoft(0.06f, 0.035f, 0.015f, 1.f);
	const FLinearColor Fill(0.20f, 0.10f, 0.03f, 1.f), Over(0.36f, 0.05f, 0.02f, 1.f);
	const float Sc = Canvas->ClipY / 1080.f;
	UFont* Font = GEngine->GetLargeFont();
	const float W = 440.f * Sc, H = 300.f * Sc;
	const float X0 = Canvas->ClipX - W - 40.f * Sc, Y0 = (Canvas->ClipY - H) * 0.5f;
	DrawRect(PaperEdge, X0 - 6.f * Sc, Y0 - 6.f * Sc, W + 12.f * Sc, H + 12.f * Sc);
	DrawRect(Paper, X0, Y0, W, H);
	const float L = X0 + 24.f * Sc, R = X0 + W - 24.f * Sc;
	float Y = Y0 + 14.f * Sc;
	DrawText(TEXT("Ton"), InkD, L, Y, Font, 1.6f * Sc);
	Y += 46.f * Sc;
	const float LabelW = 130.f * Sc, Bh = 18.f * Sc, Bw = R - L - LabelW - 60.f * Sc;
	for (int32 G = 0; G < UAntilliaAudio::GNum; ++G)
	{
		const bool bSel = G == Ship->GetSoundSel();
		const float V = Au->GetUserVol(G);
		if (bSel) DrawRect(FLinearColor(0.75f, 0.62f, 0.38f, 1.f), L - 8.f * Sc, Y - 6.f * Sc, R - L + 16.f * Sc, 36.f * Sc);
		DrawText(UAntilliaAudio::GroupName(G), bSel ? InkD : InkSoft, L, Y, Font, 1.1f * Sc);
		const float Bx = L + LabelW, By = Y + 4.f * Sc;
		DrawRect(InkD, Bx - 2.f * Sc, By - 2.f * Sc, Bw + 4.f * Sc, Bh + 4.f * Sc);
		DrawRect(Paper, Bx, By, Bw, Bh);
		// Balken bis 150 %, Marke bei 100 %
		DrawRect(Fill, Bx, By, Bw * FMath::Min(V, 1.f) / 1.5f, Bh);
		if (V > 1.f) DrawRect(Over, Bx + Bw / 1.5f, By, Bw * (V - 1.f) / 1.5f, Bh);
		DrawRect(InkD, Bx + Bw / 1.5f - 1.f * Sc, By - 5.f * Sc, 2.f * Sc, Bh + 10.f * Sc);
		DrawText(FString::Printf(TEXT("%.0f %%"), V * 100.f), InkD, Bx + Bw + 10.f * Sc, Y, Font, 1.0f * Sc);
		Y += 46.f * Sc;
	}
	DrawText(TEXT("Hoch/runter: waehlen   Links/rechts, +/-: stellen"), InkSoft, L, Y + 4.f * Sc, GEngine->GetMediumFont(), 0.95f * Sc);
	DrawText(TEXT("O oder Eingabe: schliessen"), InkSoft, L, Y + 26.f * Sc, GEngine->GetMediumFont(), 0.95f * Sc);
}

void AAntilliaHUD::DrawPanel(float X, float Y, float W, float H, float Frame)
{
	const float Sc = Canvas->ClipY / 1080.f;
	const float F = FMath::Max(2.f, Frame * Sc);
	// Holzrahmen mit Maserung: feine helle und dunkle Faeden laengs der Leisten
	DrawRect(AntTheme::Wood, X - F, Y - F, W + 2.f * F, H + 2.f * F);
	const int32 Threads = FMath::Clamp(FMath::RoundToInt(F / 1.5f), 2, 8);
	for (int32 i = 0; i < Threads; ++i)
	{
		const float T = (i + 0.5f) / Threads * F;
		const FLinearColor C = (i % 2) ? FLinearColor(AntTheme::WoodLight.R, AntTheme::WoodLight.G, AntTheme::WoodLight.B, 0.55f) : FLinearColor(AntTheme::WoodDark.R, AntTheme::WoodDark.G, AntTheme::WoodDark.B, 0.6f);
		const float Ph = 0.37f * i;
		// Fasern laufen nicht durch: kurze Stuecke mit Luecken
		for (float S = 0.f; S < W + 2.f * F; S += 90.f * Sc)
		{
			const float Len = (40.f + 40.f * FMath::Frac(FMath::Sin(S * 0.013f + Ph) * 43758.5f)) * Sc;
			DrawRect(C, X - F + S, Y - F + T, FMath::Min(Len, W + 2.f * F - S), 1.f);
			DrawRect(C, X - F + S, Y + H + T, FMath::Min(Len, W + 2.f * F - S), 1.f);
		}
		for (float S = 0.f; S < H; S += 90.f * Sc)
		{
			const float Len = (40.f + 40.f * FMath::Frac(FMath::Sin(S * 0.017f + Ph) * 24634.6f)) * Sc;
			DrawRect(C, X - F + T, Y + S, 1.f, FMath::Min(Len, H - S));
			DrawRect(C, X + W + T, Y + S, 1.f, FMath::Min(Len, H - S));
		}
	}
	// Pergament mit etwas dunkleren Raendern
	DrawRect(AntTheme::Parch, X, Y, W, H);
	const float E = FMath::Min(18.f * Sc, FMath::Min(W, H) * 0.25f);
	for (int32 k = 0; k < 6; ++k)
	{
		const float D = E * k / 6.f, A = 0.05f * (6 - k) / 6.f;
		const FLinearColor V(0.18f, 0.09f, 0.02f, A);
		DrawRect(V, X + D, Y + D, W - 2.f * D, E / 6.f);
		DrawRect(V, X + D, Y + H - D - E / 6.f, W - 2.f * D, E / 6.f);
		DrawRect(V, X + D, Y + D, E / 6.f, H - 2.f * D);
		DrawRect(V, X + W - D - E / 6.f, Y + D, E / 6.f, H - 2.f * D);
	}
	// Messing: feine Innenkante und Eckbeschlaege
	DrawRect(AntTheme::Brass * FLinearColor(1, 1, 1, 0.8f), X, Y, W, 1.f); DrawRect(AntTheme::Brass * FLinearColor(1, 1, 1, 0.8f), X, Y + H - 1.f, W, 1.f);
	DrawRect(AntTheme::Brass * FLinearColor(1, 1, 1, 0.8f), X, Y, 1.f, H); DrawRect(AntTheme::Brass * FLinearColor(1, 1, 1, 0.8f), X + W - 1.f, Y, 1.f, H);
	if (F >= 4.f)
	{
		const float C = F * 2.2f;
		const FVector2D Cs[4] = { FVector2D(X - F, Y - F), FVector2D(X + W + F - C, Y - F), FVector2D(X - F, Y + H + F - C), FVector2D(X + W + F - C, Y + H + F - C) };
		for (const FVector2D& P : Cs)
		{
			DrawRect(AntTheme::Brass, P.X, P.Y, C, C);
			DrawRect(AntTheme::BrassLight, P.X + 1.f, P.Y + 1.f, C - 2.f, 1.f);
			DrawRect(AntTheme::WoodDark, P.X + C * 0.5f - 1.f, P.Y + C * 0.5f - 1.f, 2.f, 2.f);
		}
	}
}

void AAntilliaHUD::DrawParchment(float X0, float Y0, float W, float H, const FString& Title, float& L, float& R, float& Y)
{
	const float Sc = Canvas->ClipY / 1080.f;
	DrawPanel(X0, Y0, W, H, 8.f);
	L = X0 + 24.f * Sc; R = X0 + W - 24.f * Sc; Y = Y0 + 14.f * Sc;
	DrawText(Title, FLinearColor(0.012f, 0.007f, 0.003f, 1.f), L, Y, GEngine->GetLargeFont(), 1.6f * Sc);
	Y += 50.f * Sc;
}

void AAntilliaHUD::DrawPaint(AAntilliaShip* Ship)
{
	// Werft: Anstrich. Links ein Pergament, rechts bleibt das Schiff sichtbar (Vorschau am Rumpf).
	const float Sc = Canvas->ClipY / 1080.f;
	UFont* Font = GEngine->GetLargeFont();
	const FLinearColor InkD(0.012f, 0.007f, 0.003f, 1.f), InkSoft(0.06f, 0.035f, 0.015f, 1.f), Sel(0.75f, 0.62f, 0.38f, 1.f);
	float L, R, Y;
	DrawParchment(40.f * Sc, 120.f * Sc, 560.f * Sc, 520.f * Sc, FString::Printf(TEXT("Anstrich: %s"), *Ship->ShipName.ToString()), L, R, Y);
	for (int32 Row = 0; Row < 5; ++Row)
	{
		const bool bSel = Row == Ship->GetPaintSel();
		if (bSel) DrawRect(Sel, L - 8.f * Sc, Y - 6.f * Sc, R - L + 16.f * Sc, 40.f * Sc);
		DrawText(AAntilliaShip::PaintSlotName(Row), bSel ? InkD : InkSoft, L, Y, Font, 1.05f * Sc);
		const float Xv = L + 210.f * Sc;
		if (Row < 4)
		{
			const int32 Idx = Ship->GetPaintIndex(Row);
			if (Idx >= 0)
			{
				// Farbfeld (lineare Farbe wie am Rumpf)
				DrawRect(InkD, Xv - 2.f * Sc, Y - 1.f * Sc, 34.f * Sc, 28.f * Sc);
				DrawRect(AAntilliaShip::PaintOptionColor(Row, Idx), Xv, Y + 1.f * Sc, 30.f * Sc, 24.f * Sc);
				DrawText(FString::Printf(TEXT("< %s >"), *AAntilliaShip::PaintOptionName(Row, Idx)), InkD, Xv + 44.f * Sc, Y, Font, 1.0f * Sc);
			}
			else DrawText(TEXT("< wie die Nation >"), InkSoft, Xv + 44.f * Sc, Y, Font, 1.0f * Sc);
		}
		else DrawText(FString::Printf(TEXT("< %s >"), *Ship->GetPaintPresetName()), InkD, Xv, Y, Font, 1.0f * Sc);
		Y += 50.f * Sc;
	}
	UAntilliaEconomy* Eco = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr;
	Y += 6.f * Sc;
	DrawText(FString::Printf(TEXT("Kosten: %d Taler     Kasse: %d Taler"), Ship->GetPaintCost(), Eco ? Eco->Gold : 0), InkD, L, Y, Font, 1.05f * Sc);
	Y += 40.f * Sc;
	UFont* Small = GEngine->GetMediumFont();
	DrawText(TEXT("Hoch/runter: Feld   Links/rechts: Farbe (Vorschau am Schiff)"), InkSoft, L, Y, Small, 0.95f * Sc);
	DrawText(TEXT("Eingabe: streichen lassen   U oder Esc: abbrechen"), InkSoft, L, Y + 24.f * Sc, Small, 0.95f * Sc);
	if (Eco && !Eco->LastTradeText.IsEmpty()) DrawText(Eco->LastTradeText, FLinearColor(0.30f, 0.02f, 0.01f, 1.f), L, Y + 54.f * Sc, Small, 0.95f * Sc);
}

void AAntilliaHUD::DrawFlagDesigner(AAntilliaShip* Ship)
{
	const float Sc = Canvas->ClipY / 1080.f;
	UFont* Font = GEngine->GetLargeFont();
	const FLinearColor InkD(0.012f, 0.007f, 0.003f, 1.f), InkSoft(0.06f, 0.035f, 0.015f, 1.f), Sel(0.75f, 0.62f, 0.38f, 1.f);
	UAntilliaCareer* Car = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaCareer>() : nullptr;
	if (!Car || Car->FlagDesign.Num() != UAntilliaCareer::FlagFields) return;
	float L, R, Y;
	DrawParchment(40.f * Sc, 110.f * Sc, 600.f * Sc, 700.f * Sc, TEXT("Segelmacher: eigene Flagge"), L, R, Y);
	// Vorschau: Flagge gross, darunter der Wimpel
	if (UTexture2D* T = Car->GetCustomFlagTexture())
	{
		const float Fw = 320.f * Sc, Fh = 160.f * Sc, Fx = L + (R - L - Fw) * 0.5f;
		DrawRect(InkD, Fx - 3.f * Sc, Y - 3.f * Sc, Fw + 6.f * Sc, Fh + 6.f * Sc);
		DrawTexture(T, Fx, Y, Fw, Fh, 0.f, 0.f, 1.f, 1.f);
		Y += Fh + 14.f * Sc;
		if (Car->UseFlagAsHouse())
		{
			if (UTexture2D* Pn = Car->GetCustomPennantTexture()) { DrawTexture(Pn, Fx, Y, Fw, 18.f * Sc, 0.f, 0.f, 1.f, 1.f); }
		}
		Y += 32.f * Sc;
	}
	for (int32 Row = 0; Row < UAntilliaCareer::FlagFields; ++Row)
	{
		const bool bSel = Row == Ship->GetFlagSel();
		if (bSel) DrawRect(Sel, L - 8.f * Sc, Y - 6.f * Sc, R - L + 16.f * Sc, 40.f * Sc);
		DrawText(UAntilliaCareer::FlagFieldName(Row), bSel ? InkD : InkSoft, L, Y, Font, 1.05f * Sc);
		DrawText(FString::Printf(TEXT("< %s >"), *UAntilliaCareer::FlagValueName(Row, Car->FlagDesign[Row])), InkD, L + 210.f * Sc, Y, Font, 1.0f * Sc);
		Y += 46.f * Sc;
	}
	UFont* Small = GEngine->GetMediumFont();
	DrawText(TEXT("Hoch/runter: Feld   Links/rechts: aendern"), InkSoft, L, Y + 4.f * Sc, Small, 0.95f * Sc);
	DrawText(TEXT("Eingabe: naehen lassen (80 Taler)   J oder Esc: abbrechen"), InkSoft, L, Y + 28.f * Sc, Small, 0.95f * Sc);
	UAntilliaEconomy* Eco = GetGameInstance()->GetSubsystem<UAntilliaEconomy>();
	if (Eco && !Eco->LastTradeText.IsEmpty()) DrawText(Eco->LastTradeText, FLinearColor(0.30f, 0.02f, 0.01f, 1.f), L, Y + 58.f * Sc, Small, 0.95f * Sc);
}

namespace
{
	/** Deutscher Name einer Ware (fuer Schiffsbuch und Lagerhaus) */
	FString GoodName(FName G)
	{
		static const TMap<FName, FString> Names = {
			{ TEXT("sugar"), TEXT("Zucker") }, { TEXT("rum"), TEXT("Rum") }, { TEXT("tobacco"), TEXT("Tabak") }, { TEXT("coffee"), TEXT("Kaffee") },
			{ TEXT("cocoa"), TEXT("Kakao") }, { TEXT("cotton"), TEXT("Baumwolle") }, { TEXT("cloth"), TEXT("Tuch") }, { TEXT("iron"), TEXT("Eisenwaren") },
			{ TEXT("wine"), TEXT("Wein") }, { TEXT("silver"), TEXT("Silber") }, { TEXT("provisions"), TEXT("Proviant") }, { TEXT("water"), TEXT("Trinkwasser") } };
		const FString* N = Names.Find(G);
		return N ? *N : G.ToString();
	}
}

void AAntilliaHUD::DrawShipLog(AAntilliaShip* Ship)
{
	// Schiffsbuch: Flotte im Ueberblick (Mannschaft), darunter das gewaehlte Schiff im Einzelnen
	UAntilliaEconomy* Eco = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr;
	UAntilliaCareer* Car = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaCareer>() : nullptr;
	if (!Eco || !Car) return;
	TArray<AAntilliaShip*> Fleet = Ship->GetPlayerFleet();
	if (Fleet.Num() == 0) Fleet.Add(Ship);
	const float Sc = Canvas->ClipY / 1080.f;
	UFont* Font = GEngine->GetLargeFont();
	UFont* Small = GEngine->GetMediumFont();
	const FLinearColor InkD(0.012f, 0.007f, 0.003f, 1.f), InkSoft(0.06f, 0.035f, 0.015f, 1.f), Sel(0.25f, 0.13f, 0.04f, 0.35f);
	const FLinearColor Bad(0.30f, 0.02f, 0.01f, 1.f), Good(0.01f, 0.13f, 0.02f, 1.f);
	const float W = 1500.f * Sc, H = 900.f * Sc;
	const float X0 = (Canvas->ClipX - W) * 0.5f, Y0 = FMath::Max(10.f, (Canvas->ClipY - H) * 0.5f);
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.35f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	float L, R, Y;
	DrawParchment(X0, Y0, W, H, TEXT("Schiffsbuch"), L, R, Y);

	// --- Flotte: Kasse, Heuer, Vorraete ---
	const int32 Men = Ship->GetFleetMen();
	const int32 Food = Eco->Cargo.FindRef(TEXT("provisions")), Water = Eco->Cargo.FindRef(TEXT("water"));
	const float FoodDays = Men > 0 ? Food / (Men * AAntilliaShip::FoodPerManDay) : 0.f;
	const float WaterDays = Men > 0 ? Water / (Men * AAntilliaShip::WaterPerManDay) : 0.f;
	const float Wages = Ship->GetFleetWagesPerDay();
	float Xc = L;
	auto Item = [&](const FString& S, const FLinearColor& C) { float Tw, Th; GetTextSize(S, Tw, Th, Font, 1.1f * Sc); DrawText(S, C, Xc, Y, Font, 1.1f * Sc); Xc += Tw + 40.f * Sc; };
	Item(FString::Printf(TEXT("Kasse %d Taler"), Eco->Gold), InkD);
	Item(FString::Printf(TEXT("Heuer %.0f Taler/Tag%s"), Wages, Car->UnpaidDays > 0 ? *FString::Printf(TEXT(" (seit %d Tagen nicht bezahlt)"), Car->UnpaidDays) : TEXT("")), Car->UnpaidDays > 0 ? Bad : InkD);
	Item(FString::Printf(TEXT("Proviant %d t (%d Tage)"), Food, FMath::FloorToInt(FoodDays)), FoodDays < 7.f ? Bad : InkD);
	Item(FString::Printf(TEXT("Wasser %d t (%d Tage)"), Water, FMath::FloorToInt(WaterDays)), WaterDays < 7.f ? Bad : InkD);
	if (Car->PrizeCrewAway > 0) Item(FString::Printf(TEXT("Prisenbesatzung unterwegs: %d"), Car->PrizeCrewAway), InkSoft);
	Y += 46.f * Sc;

	// --- Tabelle der Schiffe ---
	static const TCHAR* Head[] = { TEXT("Schiff"), TEXT("Mann / Soll"), TEXT("Matrosen"), TEXT("Marine"), TEXT("Offiziere"), TEXT("verwundet"), TEXT("Drill"), TEXT("Stimmung"), TEXT("Moral") };
	static const float Col[] = { 0.f, 420.f, 600.f, 740.f, 860.f, 990.f, 1130.f, 1240.f, 1360.f };
	for (int32 c = 0; c < 9; ++c) DrawText(Head[c], InkSoft, L + Col[c] * Sc, Y, Small, 1.0f * Sc);
	Y += 30.f * Sc;
	DrawRect(InkD, L, Y, R - L, 1.f * Sc);
	Y += 8.f * Sc;
	for (int32 i = 0; i < Fleet.Num(); ++i)
	{
		const AAntilliaShip* S = Fleet[i];
		const UAntilliaShipDamage* D = S->Damage;
		if (!D) continue;
		if (i == Ship->GetLogSel()) DrawRect(Sel, L - 8.f * Sc, Y - 4.f * Sc, R - L + 16.f * Sc, 40.f * Sc);
		const int32 Sail = FMath::Max(0, D->Crew - D->Marines - D->Officers);
		const int32 Tot = D->Crew + D->Wounded;
		const FString Cells[] = {
			S->ShipName.ToString() + (i == 0 ? TEXT("  (Flaggschiff)") : TEXT("")),
			FString::Printf(TEXT("%d / %d"), Tot, D->MaxCrew), FString::FromInt(Sail),
			FString::Printf(TEXT("%d/%d"), D->Marines, S->GetMarineTarget()), FString::Printf(TEXT("%d/%d"), D->Officers, S->GetOfficerTarget()),
			FString::FromInt(D->Wounded), FString::Printf(TEXT("%.0f"), D->Drill), FString::Printf(TEXT("%.0f"), D->MoraleCap), FString::Printf(TEXT("%.0f"), D->Morale) };
		for (int32 c = 0; c < 9; ++c)
		{
			FLinearColor C = InkD;
			if (c == 1 && Tot < D->MaxCrew * 0.75f) C = Bad;
			if (c == 7 && D->MoraleCap < 45.f) C = Bad;
			DrawText(Cells[c], C, L + Col[c] * Sc, Y, Font, 1.1f * Sc);
		}
		Y += 42.f * Sc;
	}
	Y += 10.f * Sc;
	DrawRect(InkD, L, Y, R - L, 1.f * Sc);
	Y += 16.f * Sc;

	// --- Gewaehltes Schiff im Einzelnen ---
	const AAntilliaShip* S = Fleet[FMath::Clamp(Ship->GetLogSel(), 0, Fleet.Num() - 1)];
	if (const UAntilliaShipDamage* D = S->Damage)
	{
		FString Cls = S->ShipClass.ToString();
		if (S->ShipTable) if (const FShipClassRow* Row = S->ShipTable->FindRow<FShipClassRow>(S->ShipClass, TEXT("HUD"), false)) Cls = Row->DisplayName.ToString();
		DrawText(FString::Printf(TEXT("%s  -  %s"), *S->ShipName.ToString(), *Cls), InkD, L, Y, Font, 1.3f * Sc);
		Y += 46.f * Sc;
		const float X2 = L + 720.f * Sc;
		float Yl = Y, Yr = Y;
		auto LineL = [&](const FString& T, const FLinearColor& C = FLinearColor(0.012f, 0.007f, 0.003f, 1.f)) { DrawText(T, C, L, Yl, Font, 1.05f * Sc); Yl += 36.f * Sc; };
		auto LineR = [&](const FString& T, const FLinearColor& C = FLinearColor(0.012f, 0.007f, 0.003f, 1.f)) { DrawText(T, C, X2, Yr, Font, 1.05f * Sc); Yr += 36.f * Sc; };
		// Kanonen und Schaeden
		LineL(FString::Printf(TEXT("Kanonen: %d x %.0f-Pfuender, einsatzbereit Backbord %d, Steuerbord %d"), S->GunCount, S->GunCaliber, D->GunsPort, D->GunsStarboard));
		int32 MastsOk = 0;
		for (float M : D->MastHealth) if (M > 0.f) ++MastsOk;
		LineL(FString::Printf(TEXT("Rumpf %.0f %%   Segel %.0f %%   Ruder %.0f %%   Masten %d von %d"), D->GetHullFraction() * 100.f, D->Sails * 100.f, D->Rudder * 100.f, MastsOk, D->MastHealth.Num()),
			D->GetHullFraction() < 0.6f ? Bad : InkD);
		LineL(FString::Printf(TEXT("Wasser im Raum %.1f t   offene Lecks %d%s"), D->Water, D->GetOpenLeaks(), D->Fire > 0.f ? TEXT("   FEUER") : TEXT("")), D->GetOpenLeaks() > 0 ? Bad : InkD);
		// Wirkung des Drills (wie im Gefecht gerechnet)
		const float Reload = 1.25f - 0.45f * D->Drill / 100.f;
		LineL(FString::Printf(TEXT("Drill %.0f: Nachladen %+.0f %%, Wenden %+.0f %%, Entern %+.0f %%"), D->Drill,
			(1.f / Reload - 1.f) * 100.f, (D->GetHandlingFactor() - 1.f) * 100.f, (D->GetDrillCombatFactor() - 1.f) * 100.f), D->Drill < 35.f ? Bad : (D->Drill > 65.f ? Good : InkD));
		LineL(FString::Printf(TEXT("Heuer an Bord: Matrose 0,25, Marinesoldat 0,35, Offizier 1,5 Taler am Tag")), InkSoft);
		// Ladung der Flotte
		LineR(FString::Printf(TEXT("Laderaum: %d / %d t   (Flotte %d / %d t)"), S->GetHoldUsed(), S->GetHoldCapacity(), Eco->GetCargoUsed(), Eco->CargoCapacity));
		TArray<FName> Keys; S->Hold.GetKeys(Keys);
		Keys.Sort(FNameLexicalLess());
		FString Row;
		int32 InRow = 0;
		for (const FName& K : Keys)
		{
			Row += FString::Printf(TEXT("%s %d    "), *GoodName(K), S->Hold[K]);
			if (++InRow == 3) { LineR(Row.TrimEnd(), InkSoft); Row.Reset(); InRow = 0; }
		}
		if (!Row.IsEmpty()) LineR(Row.TrimEnd(), InkSoft);
		if (Keys.Num() == 0) LineR(TEXT("leer"), InkSoft);
		Y = FMath::Max(Yl, Yr) + 10.f * Sc;
	}

	// --- Hafen: Anheuern und Vorraete ---
	AAntilliaPort* Port = Ship->GetNearPort();
	const bool bInPort = Port && Ship->IsPortScreenOpen();
	const float Yf = Y0 + H - 120.f * Sc;
	if (!Car->CrewNews.IsEmpty()) DrawText(Car->CrewNews, Car->CrewNews.Contains(TEXT("nicht")) || Car->CrewNews.Contains(TEXT("!")) ? Bad : InkD, L, Yf - 40.f * Sc, Font, 1.05f * Sc);
	if (bInPort)
	{
		DrawText(FString::Printf(TEXT("Im Hafen zu haben: %d Seeleute (Handgeld %d Taler), %d Marinesoldaten (%d Taler), Offiziere je %d Taler"),
			Ship->GetHireSailors(Port), AAntilliaShip::SailorBounty(Port), Ship->GetHireMarines(Port), AAntilliaShip::MarineBounty, AAntilliaShip::OfficerBounty), InkD, L, Yf, Font, 1.05f * Sc);
		DrawText(TEXT("W/S Schiff    U Ladung ins Flaggschiff    J vom Flaggschiff hierher    B Proviant und Wasser 30 Tage    I schliessen"), InkSoft, L, Yf + 44.f * Sc, Small, 1.05f * Sc);
	}
	else DrawText(TEXT("W/S Schiff    U Ladung ins Flaggschiff    J vom Flaggschiff hierher (bei ruhiger See)    I schliessen"), InkSoft, L, Yf + 44.f * Sc, Small, 1.05f * Sc);
}

void AAntilliaHUD::DrawHome(AAntilliaShip* Ship, AAntilliaPort* Port)
{
	UAntilliaEconomy* Eco = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr;
	UAntilliaCareer* Car = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaCareer>() : nullptr;
	if (!Eco || !Car || !Port) return;
	const float Sc = Canvas->ClipY / 1080.f;
	UFont* Font = GEngine->GetLargeFont();
	UFont* Small = GEngine->GetMediumFont();
	const FLinearColor InkD(0.012f, 0.007f, 0.003f, 1.f), InkSoft(0.06f, 0.035f, 0.015f, 1.f), Sel(0.25f, 0.13f, 0.04f, 0.35f), Bad(0.30f, 0.02f, 0.01f, 1.f);
	const TArray<AAntilliaShip::FHomeRow> Rows = Ship->GetHomeRows();
	const float W = 1000.f * Sc, H = FMath::Min(Canvas->ClipY - 20.f, (260.f + Rows.Num() * 44.f + 120.f) * Sc);
	const float X0 = (Canvas->ClipX - W) * 0.5f, Y0 = FMath::Max(10.f, (Canvas->ClipY - H) * 0.5f);
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.35f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	float L, R, Y;
	const bool bHome = Car->HomePort == Port->PortId;
	DrawParchment(X0, Y0, W, H, bHome ? FString::Printf(TEXT("Heimathafen %s: Kontor, Lagerhaus, Liegeplatz"), *Port->PortName.ToString()) : FString::Printf(TEXT("Kontor in %s"), *Port->PortName.ToString()), L, R, Y);
	if (!bHome)
	{
		FString Cur = TEXT("Noch kein Heimathafen.");
		for (TActorIterator<AAntilliaPort> It(GetWorld()); It; ++It) if (It->PortId == Car->HomePort) Cur = FString::Printf(TEXT("Bisher: %s (Lager und Liegeplatz ziehen mit um)."), *It->PortName.ToString());
		DrawText(Cur, InkSoft, L, Y, Font, 1.05f * Sc); Y += 44.f * Sc;
		DrawText(TEXT("Ein Heimathafen hat ein Lagerhaus fuer Waren und einen Liegeplatz fuer bis zu drei Schiffe."), InkD, L, Y, Font, 1.05f * Sc); Y += 36.f * Sc;
		DrawText(TEXT("Geht das letzte Schiff verloren, beginnt man hier neu."), InkD, L, Y, Font, 1.05f * Sc); Y += 56.f * Sc;
		DrawRect(Sel, L - 8.f * Sc, Y - 4.f * Sc, R - L + 16.f * Sc, 40.f * Sc);
		DrawText(FString::Printf(TEXT("Eingabe: %s als Heimathafen einrichten (%d Taler, Kasse %d)"), *Port->PortName.ToString(), AAntilliaShip::HomePortPrice(Port), Eco->Gold), InkD, L, Y, Font, 1.1f * Sc);
		Y += 60.f * Sc;
	}
	else
	{
		static const float Col[] = { 0.f, 500.f, 700.f };
		int32 Kind = -1;
		const TArray<AAntilliaShip*> Fleet = Ship->GetPlayerFleet();
		for (int32 i = 0; i < Rows.Num(); ++i)
		{
			const AAntilliaShip::FHomeRow& Rw = Rows[i];
			if (Rw.Kind != Kind)
			{
				Kind = Rw.Kind;
				Y += 6.f * Sc;
				if (Kind == 1) { DrawText(TEXT("Ware"), InkSoft, L, Y, Small, 1.f * Sc); DrawText(TEXT("an Bord"), InkSoft, L + Col[1] * Sc, Y, Small, 1.f * Sc); DrawText(TEXT("im Lagerhaus"), InkSoft, L + Col[2] * Sc, Y, Small, 1.f * Sc); }
				if (Kind == 2) DrawText(TEXT("Begleitschiffe (Eingabe: am Liegeplatz ablegen)"), InkSoft, L, Y, Small, 1.f * Sc);
				if (Kind == 3) DrawText(FString::Printf(TEXT("Am Liegeplatz (%d von %d, Eingabe: zur Flotte holen)"), Car->Docked.Num(), AAntilliaShip::MaxDocked), InkSoft, L, Y, Small, 1.f * Sc);
				Y += 30.f * Sc;
			}
			if (i == Ship->GetHomeSel()) DrawRect(Sel, L - 8.f * Sc, Y - 4.f * Sc, R - L + 16.f * Sc, 40.f * Sc);
			if (Kind == 1)
			{
				DrawText(GoodName(Rw.Good), InkD, L, Y, Font, 1.1f * Sc);
				DrawText(FString::FromInt(Eco->Cargo.FindRef(Rw.Good)), InkD, L + Col[1] * Sc, Y, Font, 1.1f * Sc);
				DrawText(FString::FromInt(Car->Warehouse.FindRef(Rw.Good)), InkD, L + Col[2] * Sc, Y, Font, 1.1f * Sc);
			}
			else if (Kind == 2 && Fleet.IsValidIndex(Rw.Index))
			{
				const AAntilliaShip* S = Fleet[Rw.Index];
				DrawText(FString::Printf(TEXT("%s  (%d Kanonen, %d Mann)"), *S->ShipName.ToString(), S->GunCount, S->Damage ? S->Damage->Crew : 0), InkD, L, Y, Font, 1.1f * Sc);
			}
			else if (Kind == 3 && Car->Docked.IsValidIndex(Rw.Index))
			{
				const FAntilliaSavedShip& O = Car->Docked[Rw.Index];
				float Hull = 0.f, Max = 0.f;
				for (float V : O.HullSections) Hull += V;
				DrawText(FString::Printf(TEXT("%s  (%s, %d Mann an Bord)"), *O.Name, *O.ShipClass.ToString(), O.Crew), InkD, L, Y, Font, 1.1f * Sc);
				(void)Max;
			}
			Y += 44.f * Sc;
		}
		if (Car->Docked.Num() == 0 && Fleet.Num() <= 1) { DrawText(TEXT("Keine Begleitschiffe und nichts am Liegeplatz."), InkSoft, L, Y + 6.f * Sc, Font, 1.0f * Sc); Y += 44.f * Sc; }
	}
	const float Yf = Y0 + H - 90.f * Sc;
	if (!Eco->LastTradeText.IsEmpty()) DrawText(Eco->LastTradeText, Eco->LastTradeText.Contains(TEXT("kosten")) || Eco->LastTradeText.Contains(TEXT("voll")) ? Bad : InkD, L, Yf, Font, 1.05f * Sc);
	DrawText(bHome ? TEXT("W/S waehlen    Rechts: 10 einlagern, Eingabe: alles    Links: 10 auslagern    V schliessen") : TEXT("Eingabe: einrichten    V schliessen"), InkSoft, L, Yf + 44.f * Sc, Small, 1.05f * Sc);
}

// ---------------------------------------------------------------------------------------------
// Weltkarte: Hafennamen und Schiffsmarker mit Flagge, Begegnung, Gefechtslage und Bericht
// ---------------------------------------------------------------------------------------------
namespace
{
	UTexture2D* WorldFlag(FName Nation)
	{
		static TMap<FName, TWeakObjectPtr<UTexture2D>> Cache;
		if (TWeakObjectPtr<UTexture2D>* C = Cache.Find(Nation)) if (C->IsValid()) return C->Get();
		const FString N = Nation.ToString();
		UTexture2D* T = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Textures/Flags/T_Flag_%s.T_Flag_%s"), *N, *N));
		Cache.Add(Nation, T);
		return T;
	}
}

void AAntilliaHUD::DrawWorldMarkers(AAntilliaShip* Ship)
{
	APlayerController* PC = GetOwningPlayerController();
	if (!PC || Ship->IsChartOpen()) return;
	const float Sc = Canvas->ClipY / 1080.f;
	UFont* Font = GEngine->GetLargeFont();
	const float H = FMath::Max(Ship->GetCameraHeight(), 1.f);
	// Ab etwa 400 m Hoehe Marker; mit der Hoehe etwas groesser, damit sie aus 60 km lesbar bleiben
	const float Show = FMath::Clamp((H - 30000.f) / 30000.f, 0.f, 1.f);
	const float Size = FMath::Lerp(0.85f, 1.15f, FMath::Clamp(FMath::Loge(H / 50000.f) / FMath::Loge(100.f), 0.f, 1.f));
	auto Project = [&](const FVector& W, FVector2D& Out) { return PC->ProjectWorldLocationToScreen(W, Out, true) && Out.X > -50 && Out.Y > -50 && Out.X < Canvas->ClipX + 50 && Out.Y < Canvas->ClipY + 50; };

	for (TActorIterator<AAntilliaPort> It(GetWorld()); It; ++It)
	{
		FVector2D P;
		if (!Project(It->GetActorLocation() + FVector(0, 0, 3000.f), P)) continue;
		FWorldMarker& Mk = WorldMarkers.AddDefaulted_GetRef();
		Mk.Screen = P; Mk.Radius = 14.f * Sc; Mk.Port = *It;
		if (Show <= 0.f && FVector::Dist2D(It->GetActorLocation(), Ship->GetActorLocation()) > 400000.f) continue;
		const float A = FMath::Max(Show, 0.6f);
		const bool bFollow = Ship->GetFollowPort() == *It;
		// Rautensymbol mit Flagge, darunter der Name
		const float S = 9.f * Sc * Size;
		DrawRect(FLinearColor(0.02f, 0.015f, 0.01f, 0.8f * A), P.X - S - 2.f, P.Y - S - 2.f, 2.f * S + 4.f, 2.f * S + 4.f);
		DrawRect(bFollow ? FLinearColor(1.f, 0.8f, 0.3f, A) : FLinearColor(0.92f, 0.86f, 0.7f, A), P.X - S, P.Y - S, 2.f * S, 2.f * S);
		if (UTexture2D* F = WorldFlag(It->Nation)) DrawTexture(F, P.X + S + 4.f * Sc, P.Y - S, 24.f * Sc * Size, 16.f * Sc * Size, 0, 0, 1, 1, FLinearColor(1, 1, 1, A));
		const FString Name = It->PortName.ToString();
		float Tw, Th; GetTextSize(Name, Tw, Th, Font, 1.2f * Sc * Size);
		DrawText(Name, FLinearColor(0, 0, 0, 0.85f * A), P.X - Tw * 0.5f + 1.5f, P.Y + S + 3.f * Sc + 1.5f, Font, 1.2f * Sc * Size);
		DrawText(Name, bFollow ? FLinearColor(1.f, 0.85f, 0.4f, A) : FLinearColor(1.f, 0.96f, 0.85f, A), P.X - Tw * 0.5f, P.Y + S + 3.f * Sc, Font, 1.2f * Sc * Size);
	}

	for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
	{
		AAntilliaShip* S = *It;
		if (!S->Damage || S->Damage->bSinking) continue;
		FVector2D P;
		// Das Modell selbst zeigt das Schiff in echter Groesse; ueber jeder Flotte ein Schild mit Flagge, Name und Schiffszahl
		const bool bEscort = S->IsPlayerSide() && S != Ship;
		if (S->GetSightAlpha() <= 0.01f) continue; // nicht in Sicht: kein Modell, kein Schild
		const float ShowS = Show * S->GetSightAlpha();
		FVector2D Pm;
		if (!Project(S->GetActorLocation(), Pm)) continue;
		const float Top = S->GetHullSizeCm().X * 1.05f;
		if (!Project(S->GetActorLocation() + FVector(0, 0, Top), P)) continue;
		if (S != Ship) { FWorldMarker& Mk = WorldMarkers.AddDefaulted_GetRef(); Mk.Screen = (Pm + P) * 0.5f; Mk.Radius = FMath::Max(14.f * Sc, (float)FVector2D::Distance(Pm, P) * 0.6f); Mk.Ship = S; }
		if (ShowS <= 0.f || bEscort) continue;
		const bool bMine = S->IsPlayerSide();
		const bool bHostile = !bMine && UAntilliaCareer::AreHostile(Ship, S);
		const FLinearColor C = bMine ? FLinearColor(0.35f, 0.8f, 1.f, ShowS) : (bHostile ? FLinearColor(1.f, 0.3f, 0.2f, ShowS) : FLinearColor(0.95f, 0.9f, 0.75f, ShowS));
		const bool bFollow = Ship->GetFollowShip() == S;
		const int32 NumShips = S == Ship ? FMath::Max(1, Ship->GetPlayerFleet().Num()) : 1;
		FString Label = H > 120000.f ? S->ShipName.ToString() : FString::Printf(TEXT("%s (%s)"), *S->ShipName.ToString(), *S->ShipClass.ToString());
		if (NumShips > 1) Label += FString::Printf(TEXT("  (%d Schiffe)"), NumShips);
		float Tw, Th; GetTextSize(Label, Tw, Th, Font, 1.0f * Sc * Size);
		const float Fw = 24.f * Sc * Size, Fh = 16.f * Sc * Size;
		const float Bw = Tw + Fw + 18.f * Sc, Bx = P.X - Bw * 0.5f, By = P.Y - Th - 10.f * Sc;
		DrawRect(FLinearColor(0.02f, 0.03f, 0.05f, 0.6f * ShowS), Bx, By, Bw, Th + 6.f * Sc);
		DrawRect(C, Bx, By + Th + 4.f * Sc, Bw, 2.f * Sc);
		if (UTexture2D* F = WorldFlag(S->Nation)) DrawTexture(F, Bx + 5.f * Sc, By + (Th + 6.f * Sc - Fh) * 0.5f, Fw, Fh, 0, 0, 1, 1, FLinearColor(1, 1, 1, ShowS));
		DrawText(Label, bFollow ? FLinearColor(1.f, 0.85f, 0.4f, ShowS) : C, Bx + Fw + 12.f * Sc, By + 3.f * Sc, Font, 1.0f * Sc * Size);
	}

	// Sichtkreis um die eigene Flotte (dezent, nur aus der Hoehe)
	if (Show > 0.f)
	{
		const float Rs = Ship->GetSightRange(nullptr);
		const FVector C0 = Ship->GetActorLocation();
		FVector2D Prev; bool bPrev = false;
		for (int32 k = 0; k <= 64; ++k)
		{
			const float A = 2.f * PI * k / 64.f;
			FVector2D Q;
			const bool bOk = PC->ProjectWorldLocationToScreen(FVector(C0.X + FMath::Cos(A) * Rs, C0.Y + FMath::Sin(A) * Rs, 0.f), Q, true);
			if (bOk && bPrev && (k & 1)) DrawLine(Prev.X, Prev.Y, Q.X, Q.Y, FLinearColor(0.8f, 0.92f, 1.f, 0.45f * Show), 1.5f * Sc);
			Prev = Q; bPrev = bOk;
		}
	}

	// Kurs: Linie vom Schiff ueber die Wegpunkte (aus der Hoehe gut sichtbar)
	if (Ship->HasCourse() && Show > 0.f)
	{
		FVector2D Prev;
		if (Project(Ship->GetActorLocation(), Prev))
		{
			TArray<FVector2D> Pts = Ship->GetCourseWaypoints();
			Pts.Add(Ship->GetCourseTarget());
			for (const FVector2D& W : Pts)
			{
				FVector2D P;
				if (!PC->ProjectWorldLocationToScreen(FVector(W, 0.f), P, true)) break;
				DrawLine(Prev.X, Prev.Y, P.X, P.Y, FLinearColor(1.f, 0.85f, 0.4f, 0.7f * Show), 2.f * Sc);
				Prev = P;
			}
		}
	}

}

void AAntilliaHUD::DrawEncounter(AAntilliaShip* Ship)
{
	AAntilliaShip* E = Ship->GetEncounterShip();
	if (!E) return;
	const float Sc = Canvas->ClipY / 1080.f;
	UFont* Font = GEngine->GetLargeFont();
	const FLinearColor InkD(0.012f, 0.007f, 0.003f, 1.f), InkSoft(0.06f, 0.035f, 0.015f, 1.f), Red(0.35f, 0.03f, 0.02f, 1.f);
	const bool bHostile = Ship->IsEncounterHostile();
	const TArray<AAntilliaShip*> G = Ship->GetEncounterGroup();
	const float W = 820.f * Sc, Hh = (330.f + 38.f * G.Num()) * Sc;
	float L, R, Y;
	DrawParchment((Canvas->ClipX - W) * 0.5f, Canvas->ClipY * 0.22f, W, Hh, bHostile ? TEXT("Segel in Sicht - Feind!") : TEXT("Segel in Sicht"), L, R, Y);
	static const TMap<FName, FString> Roles = { {TEXT("Trader"), TEXT("Haendler")}, {TEXT("Pirate"), TEXT("Pirat")}, {TEXT("Patrol"), TEXT("Patrouille")}, {TEXT("Warship"), TEXT("Kriegsschiff")} };
	for (const AAntilliaShip* S : G)
	{
		const FString* Ro = Roles.Find(S->ShipRole);
		if (UTexture2D* F = WorldFlag(S->Nation)) DrawTexture(F, L, Y + 2.f * Sc, 30.f * Sc, 20.f * Sc, 0, 0, 1, 1);
		DrawText(FString::Printf(TEXT("%s  -  %s, %d Kanonen, %s"), *S->ShipName.ToString(), *S->ShipClass.ToString(), S->Damage ? S->Damage->GunsPort + S->Damage->GunsStarboard : 0, Ro ? **Ro : *S->ShipRole.ToString()),
			InkD, L + 40.f * Sc, Y, Font, 1.25f * Sc);
		Y += 38.f * Sc;
	}
	const float D = (float)FVector::Dist2D(E->GetActorLocation(), Ship->GetActorLocation());
	DrawText(FString::Printf(TEXT("Entfernung %.1f km"), D / 100000.f), InkSoft, L, Y + 6.f * Sc, Font, 1.2f * Sc);
	Y += 50.f * Sc;
	DrawText(TEXT("A   Angreifen (Gefecht laden)"), bHostile ? Red : InkD, L, Y, Font, 1.35f * Sc); Y += 44.f * Sc;
	if (bHostile)
	{
		DrawText(FString::Printf(TEXT("F   Ausweichen versuchen (Chance %.0f %%)"), Ship->GetEscapeChance() * 100.f), InkD, L, Y, Font, 1.35f * Sc); Y += 44.f * Sc;
		DrawText(TEXT("Misslingt das Ausweichen, kommt es zum Gefecht."), InkSoft, L, Y, Font, 1.1f * Sc);
	}
	else
	{
		DrawText(TEXT("Esc   Vorbeisegeln"), InkD, L, Y, Font, 1.35f * Sc); Y += 44.f * Sc;
		DrawText(FString::Printf(TEXT("Wer Neutrale angreift, wird von %s gejagt."), *E->Nation.ToString()), InkSoft, L, Y, Font, 1.1f * Sc);
	}
}

void AAntilliaHUD::DrawBattleStatus(AAntilliaShip* Ship)
{
	if (Ship->bLootOpen) { DrawLoot(Ship); return; }
	const float Sc = Canvas->ClipY / 1080.f;
	UFont* Font = GEngine->GetLargeFont();
	if (Ship->IsBattleResultOpen())
	{
		const UAntilliaBattle* B = GetGameInstance()->GetSubsystem<UAntilliaBattle>();
		if (!B) return;
		TArray<FString> Lines;
		B->Report.ParseIntoArray(Lines, TEXT("\n"));
		const float W = 980.f * Sc, Hh = (150.f + 42.f * Lines.Num()) * Sc;
		float L, R, Y;
		DrawParchment((Canvas->ClipX - W) * 0.5f, Canvas->ClipY * 0.25f, W, Hh, Lines.Num() ? Lines[0] : TEXT("Gefecht"), L, R, Y);
		for (int32 i = 1; i < Lines.Num(); ++i) { DrawText(Lines[i], FLinearColor(0.012f, 0.007f, 0.003f, 1.f), L, Y, Font, 1.2f * Sc); Y += 42.f * Sc; }
		DrawText(TEXT("Eingabe: zurueck zur Weltkarte"), FLinearColor(0.06f, 0.035f, 0.015f, 1.f), L, Y + 14.f * Sc, Font, 1.2f * Sc);
		Button((Canvas->ClipX - 340.f * Sc) * 0.5f, Canvas->ClipY * 0.25f + Hh + 16.f * Sc, 340.f * Sc, 48.f * Sc, TEXT("Zurueck zur Weltkarte"), TEXT("BReturn"), 0, true, true, 1.15f);
		return;
	}
	const FString S = Ship->GetBattleStatus();
	float Tw, Th; GetTextSize(S, Tw, Th, Font, 1.15f * Sc);
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.5f), (Canvas->ClipX - Tw) * 0.5f - 12.f * Sc, 70.f * Sc, Tw + 24.f * Sc, Th + 10.f * Sc);
	DrawText(S, FLinearColor(1.f, 0.92f, 0.75f, 1.f), (Canvas->ClipX - Tw) * 0.5f, 75.f * Sc, Font, 1.15f * Sc);
}

void AAntilliaHUD::DrawRepair(AAntilliaShip* Ship, AAntilliaPort* Port)
{
	// Werft: Einzelposten je Schiff mit Preis und Liegezeit
	UAntilliaEconomy* Eco = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr;
	if (!Eco || !Port) return;
	const float Sc = Canvas->ClipY / 1080.f;
	UFont* Font = GEngine->GetLargeFont();
	const FLinearColor InkD(0.012f, 0.007f, 0.003f, 1.f), InkSoft(0.06f, 0.035f, 0.015f, 1.f), Sel(0.25f, 0.13f, 0.04f, 0.35f), Bad(0.30f, 0.02f, 0.01f, 1.f);
	const TArray<AAntilliaShip*> Fleet = Ship->GetPlayerFleet();
	const float W = 1400.f * Sc, H = FMath::Min(Canvas->ClipY - 20.f, (230.f + (Fleet.Num() + 1) * 112.f) * Sc);
	const float X0 = (Canvas->ClipX - W) * 0.5f, Y0 = FMath::Max(10.f, (Canvas->ClipY - H) * 0.5f);
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.35f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	float L, R, Y;
	DrawParchment(X0, Y0, W, H, FString::Printf(TEXT("Reparatur in %s   (Kasse %d Taler)"), *Port->PortName.ToString(), Eco->Gold), L, R, Y);
	int32 Sum = 0; float Days = 0.f;
	for (int32 i = 0; i <= Fleet.Num(); ++i)
	{
		const bool bSel = i == Ship->GetRepairSel();
		if (i == Fleet.Num())
		{
			if (bSel) DrawRect(Sel, L - 8.f * Sc, Y - 4.f * Sc, R - L + 16.f * Sc, 40.f * Sc);
			DrawText(FString::Printf(TEXT("Ganze Flotte instand setzen: %d Taler, etwa %.1f Tage"), Sum, Days), Sum > Eco->Gold ? Bad : InkD, L, Y, Font, 1.35f * Sc);
			Y += 66.f * Sc;
			break;
		}
		const AAntilliaShip* S = Fleet[i];
		const AAntilliaShip::FRepairQuote Q = Ship->GetRepairQuote(S, Port);
		Sum += Q.Total; Days += Q.Days;
		if (bSel) DrawRect(Sel, L - 8.f * Sc, Y - 4.f * Sc, R - L + 16.f * Sc, 104.f * Sc);
		const UAntilliaShipDamage* D = S->Damage;
		DrawText(FString::Printf(TEXT("%s (%s)   Rumpf %.0f %%   Segel %.0f %%   Ruder %.0f %%   Kanonen %d/%d%s"), *S->ShipName.ToString(), *S->ShipClass.ToString(),
			D ? D->GetHullFraction() * 100.f : 0.f, D ? D->Sails * 100.f : 0.f, D ? D->Rudder * 100.f : 0.f, D ? D->GunsPort + D->GunsStarboard : 0, D ? D->GunsPerSide * 2 : 0,
			Q.MastsBroken > 0 ? *FString::Printf(TEXT("   Masten: %d gebrochen/Notmast"), Q.MastsBroken) : TEXT("")), InkD, L, Y, Font, 1.3f * Sc);
		Y += 46.f * Sc;
		FString Items = Q.Total <= 0 ? FString(TEXT("in gutem Zustand")) : FString::Printf(TEXT("Rumpf %d   Masten %d   Segel %d   Ruder %d   Kanonen %d (%d)   =  %d Taler, %.1f Tage"),
			Q.Hull, Q.Masts, Q.Sails, Q.Rudder, Q.Guns, Q.GunsMissing, Q.Total, Q.Days);
		if (!Q.bMasts && Q.MastsBroken > 0) Items += TEXT("   (keine Werft: keine neuen Masten)");
		DrawText(Items, Q.Total > Eco->Gold ? Bad : InkSoft, L + 20.f * Sc, Y, Font, 1.2f * Sc);
		Y += 66.f * Sc;
	}
	if (!Eco->LastTradeText.IsEmpty()) { DrawText(Eco->LastTradeText, InkD, L, Y, Font, 1.2f * Sc); Y += 40.f * Sc; }
	DrawText(TEXT("W/S waehlen    Eingabe: reparieren lassen    R/Esc zurueck"), InkSoft, L, Y, Font, 1.2f * Sc);
}

void AAntilliaHUD::DrawTavern(AAntilliaShip* Ship, AAntilliaPort* Port)
{
	// Taverne: Angebot an Leuten, Zielschiff, Geruechte am Tresen
	UAntilliaEconomy* Eco = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr;
	UAntilliaCareer* Car = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaCareer>() : nullptr;
	if (!Eco || !Car || !Port) return;
	const float Sc = Canvas->ClipY / 1080.f;
	UFont* Font = GEngine->GetLargeFont();
	const FLinearColor InkD(0.012f, 0.007f, 0.003f, 1.f), InkSoft(0.06f, 0.035f, 0.015f, 1.f), Sel(0.25f, 0.13f, 0.04f, 0.35f), Bad(0.30f, 0.02f, 0.01f, 1.f);
	TArray<AAntilliaShip*> Fleet = Ship->GetPlayerFleet();
	if (Fleet.Num() == 0) Fleet.Add(Ship);
	const AAntilliaShip* Target = Fleet[FMath::Clamp(Ship->GetTavernShip(), 0, Fleet.Num() - 1)];
	const TArray<AAntilliaShip::FTavernOffer> Offers = Ship->GetTavernOffers(Port);
	const TArray<FString> Rumors = Ship->GetRumors(Port);
	const float W = 1400.f * Sc, H = FMath::Min(Canvas->ClipY - 20.f, (420.f + Offers.Num() * 52.f + Rumors.Num() * 40.f) * Sc);
	const float X0 = (Canvas->ClipX - W) * 0.5f, Y0 = FMath::Max(10.f, (Canvas->ClipY - H) * 0.5f);
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.35f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	float L, R, Y;
	DrawParchment(X0, Y0, W, H, FString::Printf(TEXT("Taverne in %s   (Kasse %d Taler)"), *Port->PortName.ToString(), Eco->Gold), L, R, Y);
	const UAntilliaShipDamage* D = Target->Damage;
	DrawText(FString::Printf(TEXT("A/D Schiff:  %s  -  %d/%d Mann, davon %d Marinesoldaten, %d Offiziere, %d verwundet, Drill %.0f"), *Target->ShipName.ToString(),
		D ? D->Crew + D->Wounded : 0, D ? D->MaxCrew : 0, D ? D->Marines : 0, D ? D->Officers : 0, D ? D->Wounded : 0, D ? D->Drill : 0.f), InkD, L, Y, Font, 1.2f * Sc);
	Y += 56.f * Sc;
	static const float Col[] = { 0.f, 560.f, 780.f, 980.f };
	DrawText(TEXT("Wer ist zu haben"), InkSoft, L + Col[0] * Sc, Y, Font, 1.1f * Sc);
	DrawText(TEXT("Anzahl"), InkSoft, L + Col[1] * Sc, Y, Font, 1.1f * Sc);
	DrawText(TEXT("Handgeld"), InkSoft, L + Col[2] * Sc, Y, Font, 1.1f * Sc);
	DrawText(TEXT("Erfahrung"), InkSoft, L + Col[3] * Sc, Y, Font, 1.1f * Sc);
	Y += 42.f * Sc;
	for (int32 i = 0; i < Offers.Num(); ++i)
	{
		const AAntilliaShip::FTavernOffer& O = Offers[i];
		if (i == Ship->GetTavernSel()) DrawRect(Sel, L - 8.f * Sc, Y - 4.f * Sc, R - L + 16.f * Sc, 46.f * Sc);
		const FLinearColor C = O.Available > 0 ? InkD : InkSoft;
		DrawText(O.Name, C, L + Col[0] * Sc, Y, Font, 1.25f * Sc);
		DrawText(O.Available > 0 ? FString::FromInt(O.Available) : FString(TEXT("keine")), C, L + Col[1] * Sc, Y, Font, 1.25f * Sc);
		DrawText(FString::Printf(TEXT("%d Taler"), O.Bounty), O.Bounty > Eco->Gold ? Bad : C, L + Col[2] * Sc, Y, Font, 1.25f * Sc);
		DrawText(FString::Printf(TEXT("Drill %.0f"), O.Drill), C, L + Col[3] * Sc, Y, Font, 1.25f * Sc);
		Y += 52.f * Sc;
	}
	Y += 10.f * Sc;
	if (!Car->CrewNews.IsEmpty()) { DrawText(Car->CrewNews, InkD, L, Y, Font, 1.1f * Sc); }
	Y += 50.f * Sc;
	DrawText(TEXT("Am Tresen hoert man:"), InkSoft, L, Y, Font, 1.15f * Sc);
	Y += 40.f * Sc;
	for (const FString& Rm : Rumors) { DrawText(FString(TEXT("-  ")) + Rm, InkD, L + 10.f * Sc, Y, Font, 1.1f * Sc); Y += 40.f * Sc; }
	Y += 14.f * Sc;
	DrawText(TEXT("W/S waehlen    A/D Schiff    Eingabe: bis zur Sollstaerke    Leertaste: einen Mann    B Proviant 30 Tage    T/Esc zurueck"), InkSoft, L, Y, Font, 1.05f * Sc);
}

// ---------------------------------------------------------------------------------------------
// Weltkarte-HUD wie in der ersten Spielversion: Leiste oben (Kapitaen, Datum, Uhrzeit, Taler, Ladung,
// Besatzung, Wind, Zeit), Flottenliste unten links, Knoepfe unten rechts, "Hafen anlaufen" unten mittig, Hilfe.
// ---------------------------------------------------------------------------------------------
namespace
{
	const FLinearColor HudPanel(0.047f, 0.086f, 0.10f, 0.86f);
	const FLinearColor HudLine(0.10f, 0.055f, 0.02f, 0.45f);
	const FLinearColor HudInk(0.012f, 0.007f, 0.003f, 1.f);
	const FLinearColor HudDim(0.07f, 0.042f, 0.018f, 1.f);
	const FLinearColor HudAcc(0.0f, 0.16f, 0.13f, 1.f);
	const FLinearColor HudGold(0.30f, 0.15f, 0.01f, 1.f);
}

void AAntilliaHUD::Bar(float X, float Y, float W, float H, float Frac, const FLinearColor& C)
{
	DrawRect(FLinearColor(0.10f, 0.05f, 0.02f, 0.30f), X, Y, W, H);
	DrawRect(C, X, Y, W * FMath::Clamp(Frac, 0.f, 1.f), H);
}

void AAntilliaHUD::Button(float X, float Y, float W, float H, const FString& Label, FName Id, int32 Arg, bool bOn, bool bEnabled, float TextScale)
{
	const float Sc = Canvas->ClipY / 1080.f;
	float Mx = -1.f, My = -1.f;
	if (PlayerOwner) PlayerOwner->GetMousePosition(Mx, My);
	const bool bHover = bEnabled && Mx >= X && Mx <= X + W && My >= Y && My <= Y + H;
	// Pergamentknopf mit Messingkante; gedrueckt: dunkles Holz mit heller Schrift
	// Ohne eigene Beschriftung (Karten, Zeilen mit Text darueber): gewaehlt = dunkleres Pergament, damit die Tinte lesbar bleibt
	const bool bWood = bOn && !Label.IsEmpty();
	const FLinearColor Bg = bWood ? AntTheme::Wood : bOn ? FLinearColor(0.45f, 0.31f, 0.13f, 1.f) : (bHover ? AntTheme::ParchHover : (bEnabled ? AntTheme::ParchLight : AntTheme::ParchLight * FLinearColor(1, 1, 1, 0.55f)));
	DrawRect(Bg, X, Y, W, H);
	if (bWood) DrawRect(AntTheme::WoodLight * FLinearColor(1, 1, 1, 0.5f), X + 2.f, Y + 2.f, W - 4.f, 1.f);
	else DrawRect(FLinearColor(1.f, 0.95f, 0.8f, 0.25f), X + 1.f, Y + 1.f, W - 2.f, 1.f);
	const FLinearColor Edge = bOn || bHover ? AntTheme::Brass : AntTheme::WoodLight;
	DrawRect(Edge, X, Y, W, 1.f); DrawRect(Edge, X, Y + H - 1.f, W, 1.f); DrawRect(Edge, X, Y, 1.f, H); DrawRect(Edge, X + W - 1.f, Y, 1.f, H);
	UFont* Font = GEngine->GetMediumFont();
	float Tw, Th; GetTextSize(Label, Tw, Th, Font, TextScale * Sc);
	DrawText(Label, bWood ? AntTheme::OnWood : (bEnabled ? AntTheme::Ink : AntTheme::InkSoft * FLinearColor(1, 1, 1, 0.45f)), X + (W - Tw) * 0.5f, Y + (H - Th) * 0.5f, Font, TextScale * Sc);
	if (bEnabled) { FHudButton& B = Buttons.AddDefaulted_GetRef(); B.Rect = FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H)); B.Id = Id; B.Arg = Arg; }
}

void AAntilliaHUD::DrawWorldHud(AAntilliaShip* Ship)
{
	const float Sc = Canvas->ClipY / 1080.f;
	UFont* Font = GEngine->GetMediumFont();
	UFont* Small = GEngine->GetSmallFont();
	UAntilliaCareer* Career = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaCareer>() : nullptr;
	UAntilliaEconomy* Eco = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaEconomy>() : nullptr;
	AAntilliaTimeOfDay* Tod = nullptr;
	for (TActorIterator<AAntilliaTimeOfDay> It(GetWorld()); It; ++It) { Tod = *It; break; }
	UAntilliaWindSubsystem* Wind = GetWorld()->GetSubsystem<UAntilliaWindSubsystem>();
	const TArray<AAntilliaShip*> Fleet = Ship->GetPlayerFleet().Num() > 0 ? Ship->GetPlayerFleet() : TArray<AAntilliaShip*>{ Ship };

	// --- Leiste oben ---
	{
		FString Date = TEXT("-"), Clock = TEXT("-");
		if (Tod)
		{
			static const TCHAR* Months[12] = { TEXT("Januar"), TEXT("Februar"), TEXT("Maerz"), TEXT("April"), TEXT("Mai"), TEXT("Juni"), TEXT("Juli"), TEXT("August"), TEXT("September"), TEXT("Oktober"), TEXT("November"), TEXT("Dezember") };
			Date = FString::Printf(TEXT("%d. %s %d"), Tod->Day, Months[FMath::Clamp(Tod->Month, 1, 12) - 1], Tod->Year);
			const int32 H = FMath::FloorToInt(Tod->Hour);
			Clock = FString::Printf(TEXT("%02d:%02d"), H, FMath::FloorToInt((Tod->Hour - H) * 6.f) * 10);
		}
		int32 Crew = 0;
		for (const AAntilliaShip* S : Fleet) if (S->Damage) Crew += S->Damage->Crew;
		struct FV { FString L, V; };
		TArray<FV> Vals = { {TEXT("Datum"), Date}, {TEXT("Uhrzeit"), Clock}, {TEXT("Taler"), Eco ? FString::FromInt(Eco->Gold) : TEXT("-")},
			{TEXT("Ladung"), Eco ? FString::Printf(TEXT("%d/%d"), Eco->GetCargoUsed(), Eco->CargoCapacity) : TEXT("-")}, {TEXT("Besatzung"), FString::FromInt(Crew)} };
		const float Kn = Wind ? Wind->GetWindKnots() : 0.f;
		const FString WindTxt = Kn < 4.f ? TEXT("Flaute") : Kn < 10.f ? TEXT("leichte Brise") : Kn < 18.f ? TEXT("frische Brise") : Kn < 26.f ? TEXT("steife Brise") : TEXT("Sturm");
		const FString Capt = Career ? (Career->CaptainName.IsEmpty() ? Career->GetCareerText().ToString() : Career->CaptainName + TEXT("  -  ") + Career->GetCareerText().ToString()) : TEXT("");
		// Breiten bestimmen
		const float Pad = 14.f * Sc, Gap = 22.f * Sc, Hh = 58.f * Sc;
		float Cw, Ch; GetTextSize(Capt, Cw, Ch, Font, 1.0f * Sc);
		float W = Pad + 40.f * Sc + Cw + Gap;
		TArray<float> Ws;
		for (const FV& V : Vals) { float a, b, c, d; GetTextSize(V.L, a, b, Small, 1.1f * Sc); GetTextSize(V.V, c, d, Font, 1.2f * Sc); Ws.Add(FMath::Max(a, c)); W += FMath::Max(a, c) + Gap; }
		float Ww, Wh; GetTextSize(WindTxt, Ww, Wh, Font, 1.0f * Sc);
		W += 44.f * Sc + 10.f * Sc + Ww + Gap;
		const float BtnW = 62.f * Sc;
		W += BtnW * 4 + 9.f * Sc + Pad;
		float X = (Canvas->ClipX - W) * 0.5f;
		const float Y = 10.f * Sc;
		DrawPanel(X, Y, W, Hh, 4.f);
		DrawRect(HudLine, X, Y + Hh - 1.f, W, 1.f);
		X += Pad;
		if (UTexture2D* F = WorldFlag(Ship->Nation)) DrawTexture(F, X, Y + (Hh - 22.f * Sc) * 0.5f, 34.f * Sc, 22.f * Sc, 0, 0, 1, 1);
		X += 40.f * Sc;
		DrawText(Capt, HudInk, X, Y + (Hh - Ch) * 0.5f, Font, 1.0f * Sc);
		X += Cw + Gap;
		for (int32 i = 0; i < Vals.Num(); ++i)
		{
			DrawText(Vals[i].L, HudDim, X, Y + 6.f * Sc, Small, 1.1f * Sc);
			DrawText(Vals[i].V, HudInk, X, Y + 24.f * Sc, Font, 1.2f * Sc);
			X += Ws[i] + Gap;
		}
		// Windpfeil: zeigt, wohin der Wind weht (Norden oben)
		{
			const FVector2D C(X + 20.f * Sc, Y + Hh * 0.5f);
			const float R = 19.f * Sc;
			for (int32 k = 0; k < 24; ++k)
			{
				const float a0 = 2.f * PI * k / 24.f, a1 = 2.f * PI * (k + 1) / 24.f;
				DrawLine(C.X + FMath::Cos(a0) * R, C.Y + FMath::Sin(a0) * R, C.X + FMath::Cos(a1) * R, C.Y + FMath::Sin(a1) * R, HudLine * FLinearColor(1, 1, 1, 2.5f), 1.f);
			}
			const float From = Wind ? Wind->GetWindFromDeg() : 0.f;
			const float A = FMath::DegreesToRadians(From + 180.f); // wohin er weht
			const FVector2D D(FMath::Sin(A), -FMath::Cos(A)), Nn(-D.Y, D.X);
			const FVector2D Tip = C + D * R * 0.8f, Back = C - D * R * 0.7f, Mid = C - D * R * 0.35f;
			const FVector2D L1 = Back + Nn * R * 0.45f, R1 = Back - Nn * R * 0.45f;
			FCanvasTriangleItem T1(FVector2D(Tip), FVector2D(L1), FVector2D(Mid), GWhiteTexture); T1.SetColor(HudGold); Canvas->DrawItem(T1);
			FCanvasTriangleItem T2(FVector2D(Tip), FVector2D(Mid), FVector2D(R1), GWhiteTexture); T2.SetColor(HudGold); Canvas->DrawItem(T2);
			X += 44.f * Sc;
			DrawText(TEXT("Wind"), HudDim, X, Y + 6.f * Sc, Small, 1.1f * Sc);
			DrawText(WindTxt, HudInk, X, Y + 26.f * Sc, Font, 1.0f * Sc);
			X += 10.f * Sc + Ww + Gap;
		}
		const float Ts = Ship->GetTimeScale();
		static const float Speeds[4] = { 0.f, 1.f, 4.f, 16.f };
		static const TCHAR* Names[4] = { TEXT("Pause"), TEXT("1x"), TEXT("4x"), TEXT("16x") };
		for (int32 i = 0; i < 4; ++i)
		{
			Button(X, Y + 11.f * Sc, BtnW, 36.f * Sc, Names[i], TEXT("Speed"), i, FMath::IsNearlyEqual(Ts, Speeds[i]), true, 0.95f);
			X += BtnW + 3.f * Sc;
		}
	}

	// --- Flottenliste unten links ---
	{
		const float Cw = 250.f * Sc, Chh = 88.f * Sc;
		float Y = Canvas->ClipY - 10.f * Sc - Fleet.Num() * (Chh + 6.f * Sc);
		for (const AAntilliaShip* S : Fleet)
		{
			const float X = 10.f * Sc;
			DrawPanel(X, Y, Cw, Chh, 3.f);
			if (S->Rarity > 0) DrawRect(UAntilliaUpgrades::RarityColor(S->Rarity), X, Y, 4.f * Sc, Chh);
			DrawText(S->ShipName.ToString(), HudInk, X + 10.f * Sc, Y + 4.f * Sc, Font, 1.0f * Sc);
			FString Cls = S->ShipClass.ToString();
			if (S->ShipTable) if (const FShipClassRow* Cr = S->ShipTable->FindRow<FShipClassRow>(S->ShipClass, TEXT("HUD"), false)) Cls = Cr->DisplayName.ToString();
			if (S->Rarity > 0) Cls += TEXT("  ") + UAntilliaUpgrades::RarityName(S->Rarity);
			DrawText(Cls, HudDim, X + 10.f * Sc, Y + 24.f * Sc, Small, 1.05f * Sc);
			const float Hull = S->Damage ? S->Damage->GetHullFraction() : 1.f;
			const int32 C0 = S->Damage ? S->Damage->Crew : 0, C1 = S->Damage ? S->Damage->MaxCrew : 1;
			DrawText(TEXT("Rumpf"), HudDim, X + 10.f * Sc, Y + 48.f * Sc, Small, 1.0f * Sc);
			Bar(X + 62.f * Sc, Y + 54.f * Sc, 100.f * Sc, 5.f * Sc, Hull, FLinearColor(0.416f, 0.827f, 0.478f, 1.f));
			DrawText(FString::Printf(TEXT("%.0f %%"), Hull * 100.f), HudInk, X + 172.f * Sc, Y + 48.f * Sc, Small, 1.0f * Sc);
			DrawText(TEXT("Crew"), HudDim, X + 10.f * Sc, Y + 66.f * Sc, Small, 1.0f * Sc);
			Bar(X + 62.f * Sc, Y + 72.f * Sc, 100.f * Sc, 5.f * Sc, (float)C0 / FMath::Max(C1, 1), FLinearColor(0.416f, 0.659f, 0.91f, 1.f));
			DrawText(FString::Printf(TEXT("%d/%d"), C0, C1), HudInk, X + 172.f * Sc, Y + 66.f * Sc, Small, 1.0f * Sc);
			Y += Chh + 6.f * Sc;
		}
	}

	// --- Knoepfe unten rechts ---
	{
		const float Bw = 190.f * Sc, Bh = 40.f * Sc;
		const TCHAR* L[5] = { TEXT("Seekarte (M)"), TEXT("Inventar (I)"), TEXT("Zur Flotte (F)"), TEXT("Speichern"), TEXT("Ton") };
		static const FName Ids[5] = { TEXT("Chart"), TEXT("Inv"), TEXT("Center"), TEXT("Save"), TEXT("Sound") };
		float Y = Canvas->ClipY - 10.f * Sc - 5 * (Bh + 6.f * Sc);
		for (int32 i = 0; i < 5; ++i) { Button(Canvas->ClipX - 10.f * Sc - Bw, Y, Bw, Bh, L[i], Ids[i]); Y += Bh + 6.f * Sc; }
	}

	// --- Hafen anlaufen ---
	if (AAntilliaPort* P = Ship->GetNearPort())
	{
		const FString L = FString::Printf(TEXT("%s anlaufen (E)"), *P->PortName.ToString());
		float Tw, Th; GetTextSize(L, Tw, Th, Font, 1.3f * Sc);
		const float W = Tw + 60.f * Sc, H = 52.f * Sc;
		const float X = (Canvas->ClipX - W) * 0.5f, Y = Canvas->ClipY - 24.f * Sc - H;
		DrawRect(AntTheme::Brass, X - 2.f * Sc, Y - 2.f * Sc, W + 4.f * Sc, H + 4.f * Sc);
		DrawRect(AntTheme::Wood, X, Y, W, H);
		DrawText(L, AntTheme::OnWood, X + 30.f * Sc, Y + (H - Th) * 0.5f, Font, 1.3f * Sc);
		FHudButton& B = Buttons.AddDefaulted_GetRef(); B.Rect = FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H)); B.Id = TEXT("Enter");
	}

	// --- Hilfe (Klick blendet aus) ---
	if (!bHelpHidden)
	{
		const TCHAR* Lines[] = { TEXT("M: Seekarte  -  I: Inventar"), TEXT("Rechtsklick aufs Meer: Kurs setzen"), TEXT("Rechtsklick auf Hafen/Schiff: ansteuern"),
			TEXT("Linke Maustaste ziehen: Karte schieben"), TEXT("Rechte Maustaste ziehen: neigen"), TEXT("Mausrad: Zoom  -  F: zur Flotte"), TEXT("Leertaste: Pause  -  E: Hafen anlaufen") };
		const float W = 300.f * Sc, Lh = 21.f * Sc, H = 14.f * Sc + Lh * UE_ARRAY_COUNT(Lines);
		const float X = Canvas->ClipX - 10.f * Sc - W, Y = 120.f * Sc;
		DrawPanel(X, Y, W, H, 4.f);
		for (int32 i = 0; i < UE_ARRAY_COUNT(Lines); ++i) DrawText(Lines[i], HudDim, X + 10.f * Sc, Y + 7.f * Sc + i * Lh, Small, 1.05f * Sc);
		FHudButton& B = Buttons.AddDefaulted_GetRef(); B.Rect = FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H)); B.Id = TEXT("Help");
	}
}
