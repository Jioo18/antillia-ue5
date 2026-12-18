// Hafenbildschirm wie in der ersten Spielversion: Kopfzeile (Flagge, Hafen, Nation, Ansehen, Taler, Laderaum, Datum,
// Ablegen) und Reiter Markt, Werft (Neubau, Reparatur), Flotte & Design (Werte, Anstrich, Flagge, Ausruestung),
// Taverne (Anheuern, Geruechte) und Gouverneur / Hafenamt / Bruderschaft (Laufbahn, Kaperbrief, Begnadigung).
// Bedienung mit der Maus (Linksklick); die alten Tasten des Hafens wechseln die Reiter.

#include "AntilliaHUD.h"
#include "AntilliaShip.h"
#include "AntilliaPort.h"
#include "AntilliaEconomy.h"
#include "AntilliaCareer.h"
#include "AntilliaShipDamage.h"
#include "AntilliaTimeOfDay.h"
#include "AntilliaUpgrades.h"
#include "AntilliaTypes.h"
#include "AntilliaYardPreview.h"
#include "AntilliaTheme.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/DataTable.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

namespace
{
	const FLinearColor PInk(0.012f, 0.007f, 0.003f, 1.f);
	const FLinearColor PDim(0.07f, 0.042f, 0.018f, 1.f);
	const FLinearColor PGold(0.30f, 0.15f, 0.01f, 1.f);
	const FLinearColor PLine(0.10f, 0.055f, 0.02f, 0.45f);
	const FLinearColor PGood(0.01f, 0.14f, 0.02f, 1.f);
	const FLinearColor PBad(0.32f, 0.03f, 0.01f, 1.f);

	UTexture2D* PortFlag(FName Nation)
	{
		const FString N = Nation.ToString();
		return LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Textures/Flags/T_Flag_%s.T_Flag_%s"), *N, *N));
	}

	const FPortRow* PsPortRow(const AAntilliaPort* Port)
	{
		return (Port && Port->PortTable) ? Port->PortTable->FindRow<FPortRow>(Port->PortId, TEXT("Hafen")) : nullptr;
	}

	const TCHAR* OfficeName(const FPortRow* R)
	{
		return R && R->PirateHaven ? TEXT("Bruderschaft") : (R && R->FreePort ? TEXT("Hafenamt") : TEXT("Gouverneur"));
	}
}

void AAntilliaHUD::DrawItemCard(float X, float Y, float W, float H, const FShipItem& It, FName Id, int32 Arg, const FString& Action)
{
	const float Sc = Canvas->ClipY / 1080.f;
	UAntilliaUpgrades* Up = GetGameInstance()->GetSubsystem<UAntilliaUpgrades>();
	if (!Up) return;
	const FLinearColor RC = UAntilliaUpgrades::RarityColor(It.Rarity);
	float Mx = -1.f, My = -1.f;
	if (PlayerOwner) PlayerOwner->GetMousePosition(Mx, My);
	const bool bHover = Mx >= X && Mx <= X + W && My >= Y && My <= Y + H;
	DrawRect(bHover ? AntTheme::ParchHover : AntTheme::ParchLight, X, Y, W, H);
	const float B = 2.f * Sc;
	DrawRect(RC, X, Y, W, B); DrawRect(RC, X, Y + H - B, W, B); DrawRect(RC, X, Y, B, H); DrawRect(RC, X + W - B, Y, B, H);
	UFont* Font = GEngine->GetMediumFont();
	UFont* Small = GEngine->GetSmallFont();
	DrawText(Up->ItemName(It), PInk, X + 8.f * Sc, Y + 4.f * Sc, Font, 0.95f * Sc);
	DrawText(UAntilliaUpgrades::RarityName(It.Rarity), UAntilliaUpgrades::RarityInk(It.Rarity), X + 8.f * Sc, Y + 24.f * Sc, Small, 1.f * Sc);
	TArray<FString> Good, Bad;
	Up->ItemEffects(It, Good, Bad);
	float Ly = Y + 42.f * Sc;
	for (const FString& G : Good) { if (Ly > Y + H - 26.f * Sc) break; DrawText(G, PGood, X + 8.f * Sc, Ly, Small, 0.95f * Sc); Ly += 14.f * Sc; }
	for (const FString& Bd : Bad) { if (Ly > Y + H - 26.f * Sc) break; DrawText(Bd, PBad, X + 8.f * Sc, Ly, Small, 0.95f * Sc); Ly += 14.f * Sc; }
	if (!Action.IsEmpty())
	{
		float Tw, Th; GetTextSize(Action, Tw, Th, Small, 1.f * Sc);
		DrawText(Action, bHover ? PGold : PDim, X + W - Tw - 8.f * Sc, Y + H - Th - 5.f * Sc, Small, 1.f * Sc);
		FHudButton& Bt = Buttons.AddDefaulted_GetRef(); Bt.Rect = FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H)); Bt.Id = Id; Bt.Arg = Arg;
	}
	// Beschreibung beim Ueberfahren
	if (bHover)
	{
		if (const FUpgradeDef* D = Up->Find(It.Key)) if (!D->Note.IsEmpty())
		{
			float Tw, Th; GetTextSize(D->Note, Tw, Th, Small, 1.f * Sc);
			const float Tx = FMath::Min(Mx + 16.f * Sc, Canvas->ClipX - Tw - 24.f * Sc), Ty = My + 20.f * Sc;
			DrawRect(FLinearColor(0.98f, 0.95f, 0.87f, 0.97f), Tx, Ty, Tw + 16.f * Sc, Th + 10.f * Sc);
			DrawText(D->Note, FLinearColor(0.16f, 0.1f, 0.05f, 1.f), Tx + 8.f * Sc, Ty + 5.f * Sc, Small, 1.f * Sc);
		}
	}
}

void AAntilliaHUD::DrawPortScreen(AAntilliaShip* Ship, AAntilliaPort* Port)
{
	const float Sc = Canvas->ClipY / 1080.f;
	UFont* Font = GEngine->GetMediumFont();
	UFont* Large = GEngine->GetLargeFont();
	UFont* Small = GEngine->GetSmallFont();
	UAntilliaEconomy* Eco = GetGameInstance()->GetSubsystem<UAntilliaEconomy>();
	UAntilliaCareer* Car = GetGameInstance()->GetSubsystem<UAntilliaCareer>();
	UAntilliaUpgrades* Up = GetGameInstance()->GetSubsystem<UAntilliaUpgrades>();
	if (!Eco || !Car) return;
	const FPortRow* Row = PsPortRow(Port);
	const int32 Yard = Row ? Row->Shipyard : 0;
	AAntilliaTimeOfDay* Tod = nullptr;
	for (TActorIterator<AAntilliaTimeOfDay> It(GetWorld()); It; ++It) { Tod = *It; break; }

	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.45f), 0, 0, Canvas->ClipX, Canvas->ClipY);
	const float PW = FMath::Min(1600.f * Sc, Canvas->ClipX - 80.f * Sc);
	const float X0 = (Canvas->ClipX - PW) * 0.5f;
	DrawPanel(X0 - 26.f * Sc, 12.f * Sc, PW + 52.f * Sc, Canvas->ClipY - 24.f * Sc, 10.f);

	// --- Kopfzeile ---
	float Y = 26.f * Sc;
	if (UTexture2D* F = PortFlag(Port->Nation)) DrawTexture(F, X0, Y + 6.f * Sc, 72.f * Sc, 47.f * Sc, 0, 0, 1, 1);
	DrawText(Port->PortName.ToString(), PInk, X0 + 90.f * Sc, Y - 10.f * Sc, Large, 2.4f * Sc);
	const bool bOpen = Car->IsPortOpen(Port->Nation, Row && Row->PirateHaven, Row && Row->FreePort);
	FString Sub = UAntilliaCareer::NationName(Port->Nation);
	if (Row && Row->PirateHaven) Sub += TEXT("  -  Piratenhafen");
	Sub += FString::Printf(TEXT("  -  Ansehen: %s"), Row && Row->FreePort ? TEXT("Freihafen") : (Car->Wanted.Contains(Port->Nation) ? TEXT("feindselig") : (bOpen ? TEXT("neutral") : TEXT("verschlossen"))));
	if (Car->HomePort == Port->PortId) Sub += TEXT("  -  Heimathafen");
	DrawText(Sub, PDim, X0 + 92.f * Sc, Y + 50.f * Sc, Font, 1.0f * Sc);
	{
		const FString Stat = FString::Printf(TEXT("%d Taler     Laderaum %d/%d     %s"), Eco->Gold, Eco->GetCargoUsed(), Eco->CargoCapacity, Tod ? *Tod->GetDateText().ToString() : TEXT(""));
		float Tw, Th; GetTextSize(Stat, Tw, Th, Font, 1.1f * Sc);
		DrawText(Stat, PGold, X0 + PW - Tw - 190.f * Sc, Y + 20.f * Sc, Font, 1.1f * Sc);
		Button(X0 + PW - 170.f * Sc, Y + 10.f * Sc, 170.f * Sc, 48.f * Sc, TEXT("Ablegen"), TEXT("Leave"), 0, true, true, 1.2f);
	}

	// --- Reiter ---
	Y = 112.f * Sc;
	const TCHAR* Tabs[5] = { TEXT("Markt"), TEXT("Werft"), TEXT("Flotte & Design"), TEXT("Taverne"), OfficeName(Row) };
	float Tx = X0;
	for (int32 i = 0; i < 5; ++i)
	{
		float Tw, Th; GetTextSize(Tabs[i], Tw, Th, Font, 1.25f * Sc);
		Button(Tx, Y, Tw + 40.f * Sc, 46.f * Sc, Tabs[i], TEXT("Tab"), i, Ship->PortTab == i, true, 1.25f);
		Tx += Tw + 46.f * Sc;
	}
	DrawRect(PLine, X0, Y + 56.f * Sc, PW, 1.f);
	Y += 74.f * Sc;
	const float Bottom = Canvas->ClipY - 70.f * Sc;

	// Meldung unten
	if (!Eco->LastTradeText.IsEmpty()) DrawText(Eco->LastTradeText, PGold, X0, Canvas->ClipY - 50.f * Sc, Font, 1.0f * Sc);

	TArray<AAntilliaShip*> Fleet = Ship->GetPlayerFleet();
	if (Fleet.Num() == 0) Fleet.Add(Ship);
	Ship->PortFleetSel = FMath::Clamp(Ship->PortFleetSel, 0, Fleet.Num() - 1);

	switch (Ship->PortTab)
	{
	case 0: // ---------------- Markt ----------------
	{
		const TArray<FPortMarketEntry> M = Eco->GetMarket(Port->PortId);
		Eco->TradeShip = FMath::Clamp(Eco->TradeShip, 0, Fleet.Num() - 1);
		const AAntilliaShip* TS = Fleet[Eco->TradeShip];
		{
			// Rechts: Schiff fuer Kauf und Verkauf waehlen, mit seinem Laderaum
			const float Sx = X0 + PW - 310.f * Sc, Sw = 310.f * Sc;
			float Sy = Y;
			DrawText(TEXT("Laden in / verkaufen aus"), PDim, Sx, Sy, Font, 1.0f * Sc); Sy += 34.f * Sc;
			for (int32 i = 0; i < Fleet.Num(); ++i)
			{
				const AAntilliaShip* S = Fleet[i];
				Button(Sx, Sy, Sw, 62.f * Sc, TEXT(""), TEXT("TradeShip"), i, i == Eco->TradeShip);
				DrawText(S->ShipName.ToString() + (i == 0 ? TEXT("  (Flaggschiff)") : TEXT("")), PInk, Sx + 10.f * Sc, Sy + 5.f * Sc, Font, 1.0f * Sc);
				FString Lst;
				for (const TPair<FName, int32>& P : S->Hold) { if (Lst.Len() > 34) { Lst += TEXT(" ..."); break; } Lst += FString::Printf(TEXT("%s%d %s"), Lst.IsEmpty() ? TEXT("") : TEXT(", "), P.Value, *P.Key.ToString()); }
				DrawText(FString::Printf(TEXT("%d / %d t   %s"), S->GetHoldUsed(), S->GetHoldCapacity(), Lst.IsEmpty() ? TEXT("leer") : *Lst), PDim, Sx + 10.f * Sc, Sy + 34.f * Sc, Small, 1.0f * Sc);
				const float Fr = S->GetHoldCapacity() > 0 ? (float)S->GetHoldUsed() / S->GetHoldCapacity() : 0.f;
				DrawRect(PLine, Sx + 10.f * Sc, Sy + 54.f * Sc, Sw - 20.f * Sc, 3.f * Sc);
				DrawRect(Fr > 0.95f ? PBad : PGold, Sx + 10.f * Sc, Sy + 54.f * Sc, (Sw - 20.f * Sc) * FMath::Clamp(Fr, 0.f, 1.f), 3.f * Sc);
				Sy += 68.f * Sc;
			}
			if (Fleet.Num() > 1) Button(Sx, Sy + 4.f * Sc, Sw, 38.f * Sc, TEXT("Alles in dieses Schiff umladen"), TEXT("Gather"), 0, false, true, 0.95f);
		}
		const float Cx[6] = { X0, X0 + 360.f * Sc, X0 + 480.f * Sc, X0 + 620.f * Sc, X0 + 740.f * Sc, X0 + 860.f * Sc };
		const TCHAR* Hd[6] = { TEXT("Ware"), TEXT("Kaufen"), TEXT("Verkaufen"), TEXT("Hafen"), TEXT("im Schiff"), TEXT("") };
		for (int32 c = 0; c < 6; ++c) DrawText(Hd[c], PDim, Cx[c], Y, Font, 1.0f * Sc);
		Y += 34.f * Sc;
		const float Rh = FMath::Min(40.f * Sc, (Bottom - Y - 50.f * Sc) / FMath::Max(M.Num(), 1));
		for (int32 i = 0; i < M.Num(); ++i)
		{
			const FPortMarketEntry& E = M[i];
			DrawRect(PLine * FLinearColor(1, 1, 1, 0.3f), X0, Y + Rh - 1.f, PW, 1.f);
			FString N = E.Name.ToString();
			DrawText(N, PInk, Cx[0], Y + 6.f * Sc, Font, 1.05f * Sc);
			if (E.bProduced || E.bDemanded)
			{
				float Nw, Nh; GetTextSize(N, Nw, Nh, Font, 1.05f * Sc);
				DrawText(E.bProduced ? TEXT("Erzeugnis") : TEXT("gefragt"), E.bProduced ? PGood : PGold, Cx[0] + Nw + 10.f * Sc, Y + 9.f * Sc, Small, 1.0f * Sc);
			}
			DrawText(FString::FromInt(E.BuyPrice), PInk, Cx[1], Y + 6.f * Sc, Font, 1.05f * Sc);
			DrawText(FString::FromInt(E.SellPrice), PInk, Cx[2], Y + 6.f * Sc, Font, 1.05f * Sc);
			DrawText(FString::FromInt(E.Stock), PDim, Cx[3], Y + 6.f * Sc, Font, 1.05f * Sc);
			const int32 OnShip = TS->Hold.FindRef(E.Good);
			DrawText(FString::FromInt(OnShip), PInk, Cx[4], Y + 6.f * Sc, Font, 1.05f * Sc);
			const TCHAR* BL[6] = { TEXT("+1"), TEXT("+10"), TEXT("Max"), TEXT("-1"), TEXT("-10"), TEXT("Alles") };
			float Bx = Cx[5];
			for (int32 b = 0; b < 6; ++b)
			{
				const float Bw = (b == 2 || b == 5 ? 70.f : 54.f) * Sc;
				Button(Bx, Y + 3.f * Sc, Bw, Rh - 8.f * Sc, BL[b], TEXT("Trade"), i * 10 + b, false, b < 3 ? E.Stock > 0 && TS->GetHoldFree() > 0 : OnShip > 0, 0.95f);
				Bx += Bw + (b == 2 ? 18.f : 4.f) * Sc;
			}
			Y += Rh;
		}
		DrawText(FString::Printf(TEXT("%s: %d / %d t, Flotte %d / %d t. Erzeugnisse sind hier billig, gefragte Waren bringen viel."), *TS->ShipName.ToString(), TS->GetHoldUsed(), TS->GetHoldCapacity(), Eco->GetCargoUsed(), Eco->CargoCapacity), PDim, X0, Y + 12.f * Sc, Font, 0.95f * Sc);
		break;
	}
	case 1: // ---------------- Werft ----------------
	{
		// Links die Entwuerfe, Mitte die drehende Vorschau mit Holzwahl und Werten, rechts Helling und Reparatur
		const TArray<FYardOffer> Offers = Ship->GetYardOffers(Port);
		const float LW = PW * 0.24f, MW = PW * 0.48f, RW = PW * 0.24f;
		const float Mx0 = X0 + LW + PW * 0.02f, Rx = Mx0 + MW + PW * 0.02f;
		float Ly = Y;
		DrawText(TEXT("Entwuerfe"), PGold, X0, Ly, Font, 1.15f * Sc); Ly += 34.f * Sc;
		if (Offers.Num() == 0) DrawText(TEXT("Dieser Hafen hat keine Werft."), PDim, X0, Ly, Font, 1.f * Sc);
		Ship->PortYardSel = FMath::Clamp(Ship->PortYardSel, 0, FMath::Max(Offers.Num() - 1, 0));
		for (int32 i = 0; i < Offers.Num() && Ly < Bottom - 90.f * Sc; ++i)
		{
			const FYardOffer& O = Offers[i];
			Button(X0, Ly, LW, 56.f * Sc, TEXT(""), TEXT("YardSel"), i, Ship->PortYardSel == i);
			DrawText(FString::Printf(TEXT("%s"), *O.Name), PInk, X0 + 10.f * Sc, Ly + 5.f * Sc, Font, 1.0f * Sc);
			DrawText(FString::Printf(TEXT("%s  -  %d Kanonen  -  %d t"), *O.ClassName, O.Guns, O.Cargo), PDim, X0 + 10.f * Sc, Ly + 30.f * Sc, Small, 1.0f * Sc);
			Ly += 62.f * Sc;
		}
		DrawText(Yard >= 6 ? TEXT("Grosse Werft: schneller gebaut, bessere Stapellaeufe.") : (Yard >= 3 ? TEXT("Mittlere Werft.") : TEXT("Kleine Werft: nur leichte Schiffe.")), PDim, X0, Ly + 4.f * Sc, Small, 1.0f * Sc);

		const TArray<FName> Woods = Row ? Row->Woods : TArray<FName>();
		if (Offers.IsValidIndex(Ship->PortYardSel) && Woods.Num() > 0)
		{
			const FYardOffer& O = Offers[Ship->PortYardSel];
			Ship->PortFrameSel = FMath::Clamp(Ship->PortFrameSel, 0, Woods.Num() - 1);
			Ship->PortPlankSel = FMath::Clamp(Ship->PortPlankSel, 0, Woods.Num() - 1);
			const FName Frame = Woods[Ship->PortFrameSel], Plank = Woods[Ship->PortPlankSel];
			float My = Y;
			DrawText(O.Name, PInk, Mx0, My - 8.f * Sc, Large, 1.5f * Sc);
			// 3D-Vorschau
			My += 40.f * Sc;
			const float VH = MW * 0.42f;
			{
				FShipBuildParams Bp;
				if (Ship->YardBuildParams(O, Plank, Bp))
				{
					if (!YardPreview.IsValid())
					{
						FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
						YardPreview = GetWorld()->SpawnActor<AAntilliaYardPreview>(AAntilliaYardPreview::StaticClass(), FTransform::Identity, SP);
					}
					if (AAntilliaYardPreview* Pv = YardPreview.Get())
					{
						const FVector Where = Port->Anchorage + FVector(0.f, 0.f, 60000.f);
						if (UTextureRenderTarget2D* RT = Pv->Show(O.Design.ToString() + Plank.ToString() + Ship->Nation.ToString(), Bp, Where))
						{
							DrawRect(AntTheme::Wood, Mx0 - 4.f * Sc, My - 4.f * Sc, MW + 8.f * Sc, VH + 8.f * Sc);
							DrawTexture(RT, Mx0, My, MW, VH, 0.f, 0.f, 1.f, 1.f);
						}
					}
				}
			}
			My += VH + 12.f * Sc;
			// Holzwahl: Spanten (Struktur, Rumpf) und Planken (Panzerung) getrennt
			auto WoodRow = [&](const TCHAR* Label, FName Id, int32 Sel)
			{
				DrawText(Label, PInk, Mx0, My + 8.f * Sc, Font, 1.0f * Sc);
				const float Bx0 = Mx0 + 110.f * Sc;
				const float Bw = FMath::Min(140.f * Sc, (MW - 110.f * Sc) / Woods.Num() - 6.f * Sc);
				for (int32 w = 0; w < Woods.Num(); ++w)
				{
					const FWoodRow* WR = Ship->WoodTable ? Ship->WoodTable->FindRow<FWoodRow>(Woods[w], TEXT("Werft")) : nullptr;
					Button(Bx0 + w * (Bw + 6.f * Sc), My, Bw, 38.f * Sc, WR ? WR->DisplayName.ToString() : Woods[w].ToString(), Id, w, Sel == w, true, 0.9f);
				}
				My += 44.f * Sc;
			};
			WoodRow(TEXT("Spanten"), TEXT("YardFrame"), Ship->PortFrameSel);
			WoodRow(TEXT("Planken"), TEXT("YardPlank"), Ship->PortPlankSel);
			{
				const FWoodRow* FR = Ship->WoodTable ? Ship->WoodTable->FindRow<FWoodRow>(Frame, TEXT("Werft")) : nullptr;
				const FWoodRow* PR = Ship->WoodTable ? Ship->WoodTable->FindRow<FWoodRow>(Plank, TEXT("Werft")) : nullptr;
				if (FR) { DrawText(FString::Printf(TEXT("Spanten: %s"), *FR->Note.ToString()), PDim, Mx0, My, Small, 0.95f * Sc); My += 20.f * Sc; }
				if (PR && PR != FR) { DrawText(FString::Printf(TEXT("Planken: %s"), *PR->Note.ToString()), PDim, Mx0, My, Small, 0.95f * Sc); My += 20.f * Sc; }
			}
			My += 8.f * Sc;
			// Werte im Vergleich zur Standardausfuehrung der Werft
			float H, A, S, T, H0, A0, S0, T0;
			Ship->YardStats(O, Frame, Plank, H, A, S, T);
			Ship->YardStats(O, O.Wood, O.Wood, H0, A0, S0, T0);
			const int32 Price = Ship->YardPrice(O, Frame, Plank);
			const int32 Days = Ship->YardDays(O, Frame, Plank, Port);
			auto Stat = [&](float Cx, float Cy, const TCHAR* L, float V, float V0, bool bKn)
			{
				DrawText(L, PDim, Cx, Cy, Font, 0.95f * Sc);
				DrawText(bKn ? FString::Printf(TEXT("%.1f kn"), V) : FString::Printf(TEXT("%.0f"), V), PInk, Cx + 120.f * Sc, Cy, Font, 0.95f * Sc);
				const float Rel = V0 > 0.f ? V / V0 - 1.f : 0.f;
				if (FMath::Abs(Rel) >= 0.005f) DrawText(FString::Printf(TEXT("%+.0f %%"), Rel * 100.f), Rel > 0.f ? PGood : PBad, Cx + 200.f * Sc, Cy, Font, 0.95f * Sc);
			};
			const float C2 = Mx0 + MW * 0.5f;
			Stat(Mx0, My, TEXT("Rumpf"), H, H0, false);
			Stat(C2, My, TEXT("Fahrt"), S, S0, true);
			My += 28.f * Sc;
			Stat(Mx0, My, TEXT("Panzerung"), A, A0, false);
			Stat(C2, My, TEXT("Wenden"), T, T0, false);
			My += 28.f * Sc;
			DrawText(FString::Printf(TEXT("Kanonen %d  -  Laderaum %d t  -  Preis %d Taler  -  Bauzeit %d Tage"), O.Guns, O.Cargo, Price, Days), PInk, Mx0, My, Font, 1.0f * Sc);
			My += 28.f * Sc;
			DrawText(TEXT("Seltenheit zeigt sich beim Stapellauf (Selten ~25 %, Episch ~6 %, Legendaer ~1 %)."), PDim, Mx0, My, Small, 0.95f * Sc);
			My += 26.f * Sc;
			const bool bFree = !Eco->YardOrders.ContainsByPredicate([&](const FAntilliaYardOrder& E) { return E.Port == Port->PortId; });
			const float BW = MW * 0.5f - 6.f * Sc;
			Button(Mx0, My, BW, 46.f * Sc, FString::Printf(TEXT("Bauen: Begleiter (%d)"), Price), TEXT("OrderEsc"), 0, false, bFree && Eco->Gold >= Price);
			Button(Mx0 + BW + 12.f * Sc, My, BW, 46.f * Sc, TEXT("Bauen: neues Flaggschiff"), TEXT("OrderFlag"), 0, false, bFree && Eco->Gold >= Price);
		}

		// Rechts: Helling (Bauauftraege) und Reparatur
		float Ry = Y;
		DrawText(TEXT("Helling"), PGold, Rx, Ry, Font, 1.15f * Sc); Ry += 34.f * Sc;
		const int32 Today = Ship->GetCampaignDay();
		if (Eco->YardOrders.Num() == 0) { DrawText(TEXT("Kein Schiff im Bau."), PDim, Rx, Ry, Font, 0.95f * Sc); Ry += 30.f * Sc; }
		for (int32 i = 0; i < Eco->YardOrders.Num(); ++i)
		{
			const FAntilliaYardOrder& Ord = Eco->YardOrders[i];
			const bool bHere = Ord.Port == Port->PortId;
			const int32 Left = Ord.ReadyDay - Today;
			const int32 Total = FMath::Max(1, Ord.ReadyDay - Ord.OrderDay);
			FString Where = Ord.Port.ToString();
			for (TActorIterator<AAntilliaPort> It(GetWorld()); It; ++It) if (It->PortId == Ord.Port) { Where = It->PortName.ToString(); break; }
			DrawText(FString::Printf(TEXT("%s%s"), *Ord.Name, Ord.bFlagship ? TEXT(" (Flaggschiff)") : TEXT("")), PInk, Rx, Ry, Font, 1.0f * Sc);
			DrawText(FString::Printf(TEXT("%s  -  %s"), *Where, Left > 0 ? *FString::Printf(TEXT("noch %d Tage"), Left) : TEXT("fertig")), PDim, Rx, Ry + 24.f * Sc, Small, 0.95f * Sc);
			Bar(Rx, Ry + 44.f * Sc, RW, 6.f * Sc, FMath::Clamp(1.f - (float)Left / Total, 0.f, 1.f), FLinearColor(0.75f, 0.55f, 0.2f, 1.f));
			Ry += 54.f * Sc;
			if (bHere)
			{
				if (Left > 0) Button(Rx, Ry, RW, 40.f * Sc, FString::Printf(TEXT("Im Hafen warten (%d Tage)"), Left), TEXT("WaitOrder"), i);
				else Button(Rx, Ry, RW, 40.f * Sc, TEXT("Stapellauf"), TEXT("Launch"), i, true);
				Ry += 48.f * Sc;
			}
		}
		Ry += 14.f * Sc;
		DrawText(TEXT("Reparatur"), PGold, Rx, Ry, Font, 1.15f * Sc); Ry += 34.f * Sc;
		int32 Total = 0; float RDays = 0.f;
		for (AAntilliaShip* S : Fleet)
		{
			const AAntilliaShip::FRepairQuote Q = Ship->GetRepairQuote(S, Port);
			Total += Q.Total; RDays = FMath::Max(RDays, Q.Days);
			DrawText(S->ShipName.ToString(), PInk, Rx, Ry, Font, 0.95f * Sc);
			Bar(Rx, Ry + 26.f * Sc, RW * 0.35f, 5.f * Sc, S->Damage ? S->Damage->GetHullFraction() : 1.f, FLinearColor(0.416f, 0.827f, 0.478f, 1.f));
			Bar(Rx + RW * 0.38f, Ry + 26.f * Sc, RW * 0.22f, 5.f * Sc, S->Damage ? S->Damage->Sails : 1.f, FLinearColor(0.94f, 0.9f, 0.82f, 1.f));
			DrawText(Q.Total > 0 ? FString::Printf(TEXT("%d T., %.1f Tage"), Q.Total, Q.Days) : TEXT("heil"), PDim, Rx + RW * 0.63f, Ry + 18.f * Sc, Small, 0.95f * Sc);
			Ry += 42.f * Sc;
		}
		Button(Rx, Ry + 6.f * Sc, RW, 44.f * Sc, Total > 0 ? FString::Printf(TEXT("Reparieren (%d Taler, %.1f Tage)"), Total, RDays) : TEXT("Alles heil"), TEXT("Repair"), 0, false, Total > 0 && Eco->Gold >= Total);
		break;
	}
	case 2: // ---------------- Flotte & Design ----------------
	{
		const float ColW = PW / 3.f - 20.f * Sc;
		float Ly = Y;
		for (int32 i = 0; i < Fleet.Num(); ++i)
		{
			AAntilliaShip* S = Fleet[i];
			Button(X0, Ly, ColW, 62.f * Sc, TEXT(""), TEXT("FleetSel"), i, Ship->PortFleetSel == i);
			if (S->Rarity > 0) DrawRect(UAntilliaUpgrades::RarityColor(S->Rarity), X0, Ly, 4.f * Sc, 62.f * Sc);
			DrawText(FString::Printf(TEXT("%s%s"), S == Ship ? TEXT("Flaggschiff: ") : TEXT(""), *S->ShipName.ToString()), PInk, X0 + 12.f * Sc, Ly + 5.f * Sc, Font, 1.0f * Sc);
			DrawText(FString::Printf(TEXT("%s  -  %s"), *S->ShipClass.ToString(), *UAntilliaUpgrades::RarityName(S->Rarity)), UAntilliaUpgrades::RarityInk(S->Rarity) * 0.5f + PDim * 0.5f, X0 + 12.f * Sc, Ly + 30.f * Sc, Small, 1.0f * Sc);
			Bar(X0 + ColW - 110.f * Sc, Ly + 36.f * Sc, 96.f * Sc, 5.f * Sc, S->Damage ? S->Damage->GetHullFraction() : 1.f, FLinearColor(0.416f, 0.827f, 0.478f, 1.f));
			Ly += 68.f * Sc;
		}
		AAntilliaShip* Sel = Fleet[Ship->PortFleetSel];
		Ly += 8.f * Sc;
		if (Sel != Ship) Button(X0, Ly, ColW, 42.f * Sc, FString::Printf(TEXT("Verkaufen (%d Taler)"), FMath::RoundToInt(Sel->GetShipValue() * 0.6f)), TEXT("SellShip"), Ship->PortFleetSel);
		Ly += 50.f * Sc;
		Button(X0, Ly, ColW / 3.f - 4.f * Sc, 42.f * Sc, TEXT("Anstrich"), TEXT("Paint"));
		Button(X0 + ColW / 3.f, Ly, ColW / 3.f - 4.f * Sc, 42.f * Sc, TEXT("Flagge"), TEXT("Flag"));
		Button(X0 + ColW * 2.f / 3.f, Ly, ColW / 3.f, 42.f * Sc, TEXT("Liegeplatz"), TEXT("Home"));

		// Mitte: Werte des gewaehlten Schiffs
		const float Mx0 = X0 + PW / 3.f;
		float My0 = Y;
		DrawText(Sel->ShipName.ToString(), PInk, Mx0, My0, Large, 1.5f * Sc); My0 += 50.f * Sc;
		DrawRect(UAntilliaUpgrades::RarityColor(Sel->Rarity), Mx0, My0, 130.f * Sc, 26.f * Sc);
		DrawText(UAntilliaUpgrades::RarityName(Sel->Rarity), FLinearColor(0.02f, 0.02f, 0.02f, 1.f), Mx0 + 8.f * Sc, My0 + 4.f * Sc, Small, 1.05f * Sc);
		My0 += 40.f * Sc;
		const FShipMods& Md = Sel->Mods;
		auto Pct = [](float F) { return FMath::IsNearlyEqual(F, 1.f, 0.005f) ? FString() : FString::Printf(TEXT("  (%+.0f %%)"), (F - 1.f) * 100.f); };
		const FString Lines[] = {
			FString::Printf(TEXT("Klasse: %s"), *Sel->ShipClass.ToString()),
			FString::Printf(TEXT("Rumpf: %.0f%s"), Sel->Damage ? Sel->Damage->MaxHull : Sel->MaxHull, *Pct(Md.Hull)),
			FString::Printf(TEXT("Panzerung: %.0f%s"), Sel->Damage ? Sel->Damage->Armor : Sel->ArmorValue, *Pct(Md.Armor)),
			FString::Printf(TEXT("Hoechstfahrt: %.1f kn%s"), Sel->MaxSpeedKnots * Md.Speed, *Pct(Md.Speed)),
			FString::Printf(TEXT("Wendigkeit: %.1f Grad/s%s"), Sel->TurnRateDeg * Md.Turn, *Pct(Md.Turn)),
			FString::Printf(TEXT("Kanonen: %d x %.0f-Pfuender"), Sel->GunCount, Sel->GunCaliber),
			FString::Printf(TEXT("Nachladen%s"), Md.Reload < 0.995f || Md.Reload > 1.005f ? *FString::Printf(TEXT(": %+.0f %% Zeit"), (Md.Reload - 1.f) * 100.f) : TEXT(": normal")),
			FString::Printf(TEXT("Besatzung: %d / %d"), Sel->Damage ? Sel->Damage->Crew : 0, Sel->Damage ? Sel->Damage->MaxCrew : Sel->CrewSize),
			FString::Printf(TEXT("Laderaum: %d t"), Sel->CargoTons),
			FString::Printf(TEXT("Ausruestungsplaetze: %d"), Sel->GetSlots()) };
		for (const FString& L : Lines) { DrawText(L, L.Contains(TEXT("(-")) ? PBad : (L.Contains(TEXT("(+")) ? PGood : PInk), Mx0, My0, Font, 1.0f * Sc); My0 += 28.f * Sc; }

		// Rechts: Ausruestung
		const float Rx = X0 + PW * 2.f / 3.f;
		float Ry = Y;
		DrawText(FString::Printf(TEXT("Ausruestung (%d/%d)"), Sel->Items.Num(), Sel->GetSlots()), PGold, Rx, Ry, Font, 1.15f * Sc); Ry += 32.f * Sc;
		const float Cw = (ColW - 8.f * Sc) * 0.5f, Ch = 128.f * Sc;
		int32 k = 0;
		for (int32 i = 0; i < Sel->GetSlots(); ++i, ++k)
		{
			const float Cx = Rx + (k % 2) * (Cw + 8.f * Sc), Cy = Ry + (k / 2) * (Ch + 8.f * Sc);
			if (Sel->Items.IsValidIndex(i)) DrawItemCard(Cx, Cy, Cw, Ch, Sel->Items[i], TEXT("Unfit"), i, TEXT("ausbauen"));
			else { DrawRect(AntTheme::Sel * FLinearColor(1, 1, 1, 0.4f), Cx, Cy, Cw, Ch); DrawText(TEXT("freier Platz"), PDim, Cx + 10.f * Sc, Cy + Ch * 0.4f, Small, 1.0f * Sc); }
		}
		Ry += ((k + 1) / 2) * (Ch + 8.f * Sc) + 10.f * Sc;
		if (Up)
		{
			DrawText(TEXT("Lager der Flotte"), PGold, Rx, Ry, Font, 1.0f * Sc); Ry += 28.f * Sc;
			k = 0;
			for (int32 i = 0; i < Up->Inventory.Num() && Ry + (k / 2) * (Ch + 8.f * Sc) < Bottom - Ch - 100.f * Sc; ++i, ++k)
				DrawItemCard(Rx + (k % 2) * (Cw + 8.f * Sc), Ry + (k / 2) * (Ch + 8.f * Sc), Cw, Ch, Up->Inventory[i], TEXT("Fit"), i, TEXT("einbauen"));
			if (Up->Inventory.Num() == 0) { DrawText(TEXT("leer"), PDim, Rx, Ry, Small, 1.0f * Sc); k = 0; Ry += 20.f * Sc; }
			Ry += ((k + 1) / 2) * (Ch + 8.f * Sc) + 6.f * Sc;
			const TArray<FShipItem> Shop = Up->GetShopOffers(Port->PortId, Yard, Ship->GetWeek());
			DrawText(TEXT("Ausruester im Hafen (diese Woche)"), PGold, Rx, Ry, Font, 1.0f * Sc); Ry += 28.f * Sc;
			k = 0;
			for (int32 i = 0; i < Shop.Num() && Ry + (k / 2) * (Ch + 8.f * Sc) < Bottom - Ch; ++i, ++k)
				DrawItemCard(Rx + (k % 2) * (Cw + 8.f * Sc), Ry + (k / 2) * (Ch + 8.f * Sc), Cw, Ch, Shop[i], TEXT("BuyItem"), i, FString::Printf(TEXT("%d Taler"), Up->ItemPrice(Shop[i])));
		}
		break;
	}
	case 3: // ---------------- Taverne ----------------
	{
		const float ColW = PW * 0.5f - 20.f * Sc;
		float Ly = Y;
		DrawText(TEXT("Anheuern"), PGold, X0, Ly, Font, 1.15f * Sc); Ly += 34.f * Sc;
		Ship->PortTavShip = FMath::Clamp(Ship->PortTavShip, 0, Fleet.Num() - 1);
		for (int32 i = 0; i < Fleet.Num(); ++i)
		{
			AAntilliaShip* S = Fleet[i];
			const int32 C0 = S->Damage ? S->Damage->Crew : 0, C1 = S->Damage ? S->Damage->MaxCrew : 1;
			Button(X0, Ly, ColW, 40.f * Sc, TEXT(""), TEXT("TavShip"), i, Ship->PortTavShip == i);
			DrawText(S->ShipName.ToString(), PInk, X0 + 10.f * Sc, Ly + 8.f * Sc, Font, 1.0f * Sc);
			Bar(X0 + ColW - 230.f * Sc, Ly + 18.f * Sc, 130.f * Sc, 5.f * Sc, (float)C0 / FMath::Max(C1, 1), FLinearColor(0.416f, 0.659f, 0.91f, 1.f));
			DrawText(FString::Printf(TEXT("%d/%d"), C0, C1), PInk, X0 + ColW - 90.f * Sc, Ly + 8.f * Sc, Font, 1.0f * Sc);
			Ly += 46.f * Sc;
		}
		Ly += 14.f * Sc;
		const TArray<AAntilliaShip::FTavernOffer> Offers = Ship->GetTavernOffers(Port);
		for (const AAntilliaShip::FTavernOffer& O : Offers)
		{
			DrawText(O.Name, PInk, X0, Ly + 4.f * Sc, Font, 1.0f * Sc);
			DrawText(FString::Printf(TEXT("%d zu haben  -  Handgeld %d Taler  -  Drill %.0f"), O.Available, O.Bounty, O.Drill), PDim, X0, Ly + 30.f * Sc, Small, 1.0f * Sc);
			Button(X0 + ColW - 260.f * Sc, Ly + 4.f * Sc, 120.f * Sc, 40.f * Sc, TEXT("einen Mann"), TEXT("Hire1"), O.Kind, false, O.Available > 0 && Eco->Gold >= O.Bounty);
			Button(X0 + ColW - 132.f * Sc, Ly + 4.f * Sc, 132.f * Sc, 40.f * Sc, TEXT("auffuellen"), TEXT("Hire"), O.Kind, false, O.Available > 0 && Eco->Gold >= O.Bounty);
			Ly += 60.f * Sc;
		}
		DrawText(TEXT("Heuer an Bord wird taeglich bezahlt. Verluste ersetzt man nur hier."), PDim, X0, Ly + 6.f * Sc, Small, 1.0f * Sc);
		const float Rx = X0 + PW * 0.5f;
		float Ry = Y;
		DrawText(TEXT("Geruechte am Tresen"), PGold, Rx, Ry, Font, 1.15f * Sc); Ry += 36.f * Sc;
		const TArray<FString> Rum = Ship->GetRumors(Port);
		if (Rum.Num() == 0) DrawText(TEXT("Heute weiss niemand etwas."), PDim, Rx, Ry, Font, 1.0f * Sc);
		for (const FString& R : Rum)
		{
			DrawRect(AntTheme::Sel * FLinearColor(1, 1, 1, 0.4f), Rx, Ry, ColW, 44.f * Sc);
			DrawText(FString::Printf(TEXT("\"%s\""), *R), PInk, Rx + 10.f * Sc, Ry + 11.f * Sc, Small, 1.05f * Sc);
			Ry += 52.f * Sc;
		}
		Ry += 20.f * Sc;
		DrawText(TEXT("Lage in der Karibik"), PGold, Rx, Ry, Font, 1.15f * Sc); Ry += 34.f * Sc;
		static const FName Nat[] = { TEXT("ENG"), TEXT("ESP"), TEXT("FRA"), TEXT("NED"), TEXT("DEN"), TEXT("USA") };
		FString Wars;
		for (int32 a = 0; a < UE_ARRAY_COUNT(Nat); ++a) for (int32 b = a + 1; b < UE_ARRAY_COUNT(Nat); ++b)
			if (UAntilliaCareer::AtWar(Nat[a], Nat[b])) Wars += (Wars.IsEmpty() ? TEXT("") : TEXT(",  ")) + UAntilliaCareer::NationName(Nat[a]) + TEXT(" gegen ") + UAntilliaCareer::NationName(Nat[b]);
		DrawText(TEXT("Im Krieg: ") + (Wars.IsEmpty() ? FString(TEXT("niemand")) : Wars), PInk, Rx, Ry, Small, 1.05f * Sc);
		break;
	}
	default: // ---------------- Gouverneur / Hafenamt / Bruderschaft ----------------
	{
		const float ColW = PW * 0.5f - 20.f * Sc;
		float Ly = Y;
		DrawText(Car->GetCareerText().ToString(), PGold, X0, Ly, Font, 1.15f * Sc); Ly += 40.f * Sc;
		static const FName Nat[] = { TEXT("ENG"), TEXT("ESP"), TEXT("FRA"), TEXT("NED"), TEXT("USA"), TEXT("PIR") };
		for (const FName& N : Nat)
		{
			if (UTexture2D* F = PortFlag(N)) DrawTexture(F, X0, Ly + 2.f * Sc, 36.f * Sc, 24.f * Sc, 0, 0, 1, 1);
			DrawText(UAntilliaCareer::NationName(N), PInk, X0 + 48.f * Sc, Ly + 2.f * Sc, Font, 1.0f * Sc);
			const bool bHostile = Car->Wanted.Contains(N) || (N == TEXT("PIR") ? Car->Career != ECareer::Pirate : Car->Career == ECareer::Pirate)
				|| (Car->Career == ECareer::Privateer && UAntilliaCareer::AtWar(Car->PlayerNation, N));
			const bool bFriend = Car->Career == ECareer::Privateer && Car->PlayerNation == N;
			const float Pos = bHostile ? (Car->Wanted.Contains(N) ? 0.12f : 0.3f) : (bFriend ? 0.8f : 0.5f);
			const float Bx = X0 + 220.f * Sc;
			DrawRect(FLinearColor(0.88f, 0.33f, 0.25f, 0.8f), Bx, Ly + 12.f * Sc, 60.f * Sc, 6.f * Sc);
			DrawRect(FLinearColor(0.4f, 0.4f, 0.4f, 0.8f), Bx + 60.f * Sc, Ly + 12.f * Sc, 60.f * Sc, 6.f * Sc);
			DrawRect(FLinearColor(0.247f, 0.816f, 0.722f, 0.8f), Bx + 120.f * Sc, Ly + 12.f * Sc, 60.f * Sc, 6.f * Sc);
			DrawRect(AntTheme::Ink, Bx + Pos * 180.f * Sc - 2.f * Sc, Ly + 7.f * Sc, 4.f * Sc, 16.f * Sc);
			DrawText(Car->Wanted.Contains(N) ? TEXT("jagt dich") : (bHostile ? TEXT("feindlich") : (bFriend ? TEXT("Kaperbrief") : TEXT("neutral"))), PDim, Bx + 200.f * Sc, Ly + 4.f * Sc, Font, 0.95f * Sc);
			Ly += 38.f * Sc;
		}
		Ly += 10.f * Sc;
		DrawText(FString::Printf(TEXT("Prisen genommen: %d"), Car->Prizes), PDim, X0, Ly, Font, 1.0f * Sc);
		const float Rx = X0 + PW * 0.5f;
		float Ry = Y;
		const bool bHaven = Row && Row->PirateHaven, bFree = Row && Row->FreePort;
		auto Act = [&](const FString& L, FName Id, const FString& Hint, bool bEn)
		{
			Button(Rx, Ry, ColW, 46.f * Sc, L, Id, 0, false, bEn);
			Ry += 52.f * Sc;
			if (!Hint.IsEmpty()) { DrawText(Hint, PDim, Rx, Ry, Small, 1.0f * Sc); Ry += 30.f * Sc; }
		};
		if (bFree) { DrawText(TEXT("Der Hafenmeister fragt nicht, woher die Ladung stammt. Hier handeln alle Flaggen."), PInk, Rx, Ry, Font, 1.0f * Sc); Ry += 40.f * Sc; }
		else if (!bHaven)
		{
			if (Car->Career != ECareer::Pirate) Act(FString::Printf(TEXT("Kaperbrief von %s annehmen (1000 Taler)"), *UAntilliaCareer::NationName(Port->Nation)), TEXT("Marque"), TEXT("Feinde dieser Nation sind dann rechtmaessige Prisen; deren Marine jagt dich."), Eco->Gold >= 1000);
			if (Car->Career != ECareer::Trader) Act(TEXT("Begnadigung / wieder freier Haendler (2000 Taler)"), TEXT("Pardon"), TEXT("Du wirst freier Haendler, die Nationen vergessen deine Taten."), Eco->Gold >= 2000);
		}
		else
		{
			if (Car->Career != ECareer::Pirate) Act(TEXT("Der Bruderschaft der Kueste beitreten"), TEXT("Pirate"), TEXT("Alles ist Beute, aber alle Nationen jagen dich. Nur Piratenhaefen nehmen dich auf."), true);
			else { DrawText(TEXT("Die Bruderschaft haelt dir die Treue, Kaeptn."), PInk, Rx, Ry, Font, 1.0f * Sc); Ry += 40.f * Sc; }
		}
		Act(Car->HomePort == Port->PortId ? TEXT("Heimathafen: Lager und Liegeplatz") : FString::Printf(TEXT("%s zum Heimathafen machen"), *Port->PortName.ToString()), TEXT("Home"), TEXT(""), true);
		Act(TEXT("Spiel speichern"), TEXT("Save"), TEXT(""), true);
		break;
	}
	}
}

// ---------------------------------------------------------------------------------------------
// Klicks im Hafenbildschirm
// ---------------------------------------------------------------------------------------------
void AAntilliaShip::OnPortButton(FName Id, int32 Arg, AAntilliaPort* Port)
{
	UAntilliaEconomy* Eco = GetGameInstance()->GetSubsystem<UAntilliaEconomy>();
	UAntilliaCareer* Car = GetGameInstance()->GetSubsystem<UAntilliaCareer>();
	UAntilliaUpgrades* Up = GetGameInstance()->GetSubsystem<UAntilliaUpgrades>();
	if (!Eco || !Port) return;
	TArray<AAntilliaShip*> Fleet = GetPlayerFleet();
	if (Fleet.Num() == 0) Fleet.Add(this);
	const FPortRow* Row = PsPortRow(Port);

	if (Id == TEXT("Tab")) { PortTab = Arg; Eco->LastTradeText.Reset(); return; }
	if (Id == TEXT("Leave")) { bPortOpen = false; bAnchored = false; Eco->LastTradeText.Reset(); return; }
	if (Id == TEXT("Trade"))
	{
		const TArray<FPortMarketEntry> M = Eco->GetMarket(Port->PortId);
		const int32 G = Arg / 10, B = Arg % 10;
		if (!M.IsValidIndex(G)) return;
		static const int32 N[6] = { 1, 10, 9999, 1, 10, 9999 };
		// Kauf und Verkauf ueber das gewaehlte Schiff: nur so viel, wie dort Platz ist oder liegt
		SyncHolds();
		AAntilliaShip* T = GetTradeShip();
		if (B < 3)
		{
			const int32 Room = T->GetHoldFree();
			if (Room <= 0) { Eco->LastTradeText = FString::Printf(TEXT("Der Laderaum der %s ist voll."), *T->ShipName.ToString()); return; }
			Eco->Buy(Port->PortId, M[G].Good, FMath::Min(N[B], Room));
		}
		else
		{
			const int32 Have = T->Hold.FindRef(M[G].Good);
			if (Have <= 0) { Eco->LastTradeText = FString::Printf(TEXT("Die %s hat davon nichts an Bord."), *T->ShipName.ToString()); return; }
			Eco->Sell(Port->PortId, M[G].Good, FMath::Min(N[B], Have));
		}
		SyncHolds();
		return;
	}
	if (Id == TEXT("TradeShip")) { Eco->TradeShip = Arg; return; }
	if (Id == TEXT("Gather"))
	{
		// Alles hierher: Ladung der anderen Schiffe in das gewaehlte umladen, soweit Platz ist
		SyncHolds();
		AAntilliaShip* T = GetTradeShip();
		int32 Moved = 0;
		for (AAntilliaShip* S : GetPlayerFleet()) if (S != T) { TArray<FName> Ks; S->Hold.GetKeys(Ks); for (const FName& K : Ks) Moved += S->MoveHold(T, K, S->Hold.FindRef(K)); }
		Eco->LastTradeText = FString::Printf(TEXT("%d t in die %s umgeladen."), Moved, *T->ShipName.ToString());
		return;
	}
	if (Id == TEXT("YardSel")) { PortYardSel = Arg; return; }
	if (Id == TEXT("YardFrame")) { PortFrameSel = Arg; return; }
	if (Id == TEXT("YardPlank")) { PortPlankSel = Arg; return; }
	if (Id == TEXT("OrderEsc") || Id == TEXT("OrderFlag"))
	{
		const TArray<FYardOffer> O = GetYardOffers(Port);
		const FPortRow* PRow = Port->PortTable ? Port->PortTable->FindRow<FPortRow>(Port->PortId, TEXT("Werft")) : nullptr;
		if (O.IsValidIndex(PortYardSel) && PRow && PRow->Woods.IsValidIndex(PortFrameSel) && PRow->Woods.IsValidIndex(PortPlankSel))
			OrderShip(O[PortYardSel], PRow->Woods[PortFrameSel], PRow->Woods[PortPlankSel], Id == TEXT("OrderFlag"), Port);
		return;
	}
	if (Id == TEXT("WaitOrder")) { WaitForOrder(Arg); return; }
	if (Id == TEXT("Launch")) { LaunchOrder(Arg, Port); return; }
	if (Id == TEXT("BuyEsc") || Id == TEXT("BuyFlag"))
	{
		const TArray<FYardOffer> O = GetYardOffers(Port);
		if (O.IsValidIndex(PortYardSel)) BuyShip(O[PortYardSel], Id == TEXT("BuyFlag"), Port);
		return;
	}
	if (Id == TEXT("Repair"))
	{
		for (AAntilliaShip* S : Fleet) if (GetRepairQuote(S, Port).Total > 0) DoRepair(S, Port);
		return;
	}
	if (Id == TEXT("FleetSel")) { PortFleetSel = Arg; return; }
	if (Id == TEXT("SellShip")) { if (Fleet.IsValidIndex(Arg) && Fleet[Arg] != this) { SellEscort(Fleet[Arg]); PortFleetSel = 0; } return; }
	if (Id == TEXT("Paint"))
	{
		if (GetYardOffers(Port).Num() > 0) { PaintOrig = PaintChoice; bPaintOpen = true; PaintSel = 0; Eco->LastTradeText.Reset(); }
		else Eco->LastTradeText = FString::Printf(TEXT("%s hat keine Werft zum Streichen."), *Port->PortName.ToString());
		return;
	}
	if (Id == TEXT("Flag"))
	{
		if (Car->FlagDesign.Num() != UAntilliaCareer::FlagFields) Car->FlagDesign = { 0, 0, 2, 1, 1, 3 };
		FlagOrig = Car->FlagDesign; bFlagOpen = true; FlagSel = 0; Eco->LastTradeText.Reset();
		ApplyCustomFlags();
		return;
	}
	if (Id == TEXT("Home")) { bHomeOpen = true; HomeSel = 0; Eco->LastTradeText.Reset(); return; }
	if (Id == TEXT("Save")) { SaveGameState(TEXT("Gespeichert")); Eco->LastTradeText = TEXT("Spiel gespeichert."); return; }
	if (Up && (Id == TEXT("Unfit") || Id == TEXT("Fit") || Id == TEXT("BuyItem")))
	{
		AAntilliaShip* Sel = Fleet.IsValidIndex(PortFleetSel) ? Fleet[PortFleetSel] : this;
		if (Id == TEXT("Unfit") && Sel->Items.IsValidIndex(Arg))
		{
			const FShipItem It = Sel->Items[Arg];
			Sel->Items.RemoveAt(Arg);
			Up->Inventory.Add(It);
			Sel->ApplyUpgrades(false);
			Eco->LastTradeText = FString::Printf(TEXT("%s ausgebaut und ins Lager gelegt."), *Up->ItemName(It));
		}
		else if (Id == TEXT("Fit") && Up->Inventory.IsValidIndex(Arg))
		{
			const FShipItem It = Up->Inventory[Arg];
			if (Sel->Items.Num() >= Sel->GetSlots()) Eco->LastTradeText = FString::Printf(TEXT("Die %s hat keinen freien Platz mehr."), *Sel->ShipName.ToString());
			else if (Sel->Items.ContainsByPredicate([&](const FShipItem& O) { return O.Key == It.Key; })) Eco->LastTradeText = TEXT("Dieses Teil ist schon eingebaut (jedes Teil nur einmal je Schiff).");
			else
			{
				Up->Inventory.RemoveAt(Arg);
				Sel->Items.Add(It);
				Sel->ApplyUpgrades(false);
				Eco->LastTradeText = FString::Printf(TEXT("%s (%s) auf der %s eingebaut."), *Up->ItemName(It), *UAntilliaUpgrades::RarityName(It.Rarity), *Sel->ShipName.ToString());
			}
		}
		else if (Id == TEXT("BuyItem"))
		{
			const TArray<FShipItem> Shop = Up->GetShopOffers(Port->PortId, Row ? Row->Shipyard : 0, GetWeek());
			if (!Shop.IsValidIndex(Arg)) return;
			const int32 Price = Up->ItemPrice(Shop[Arg]);
			if (Eco->Gold < Price) { Eco->LastTradeText = FString::Printf(TEXT("Das kostet %d Taler, in der Kasse sind %d."), Price, Eco->Gold); return; }
			Eco->Gold -= Price;
			Up->Inventory.Add(Shop[Arg]);
			Up->RemoveShopOffer(Port->PortId, GetWeek(), Shop[Arg]);
			Eco->LastTradeText = FString::Printf(TEXT("%s (%s) fuer %d Taler gekauft und ins Lager gelegt."), *Up->ItemName(Shop[Arg]), *UAntilliaUpgrades::RarityName(Shop[Arg].Rarity), Price);
		}
		return;
	}
	if (Id == TEXT("TavShip")) { PortTavShip = Arg; return; }
	if (Id == TEXT("Hire") || Id == TEXT("Hire1"))
	{
		if (Fleet.IsValidIndex(PortTavShip)) HireFromTavern(Fleet[PortTavShip], Port, Arg, Id == TEXT("Hire1") ? 1 : 9999);
		if (Car && !Car->CrewNews.IsEmpty()) Eco->LastTradeText = Car->CrewNews;
		return;
	}
	if (Id == TEXT("Marque") || Id == TEXT("Pirate") || Id == TEXT("Pardon")) { CareerAction(Id, Port); return; }
}
