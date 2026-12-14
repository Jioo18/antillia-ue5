#include "AntilliaHUD.h"
#include "AntilliaShip.h"
#include "AntilliaPort.h"
#include "AntilliaEconomy.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/GameInstance.h"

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
	AAntilliaPort* Port = Ship->GetNearPort();
	if (!Port) return;

	if (Ship->IsPortScreenOpen())
	{
		DrawMarket(Ship, Port);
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
	const float HeadH = 170.f * Sc, FootH = 120.f * Sc;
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
	DrawText(TEXT("W/S waehlen    B kaufen    N verkaufen    Umschalt: 10 Stueck    F ablegen"), InkSoft, X0 + 36.f * Sc, Y, Font, 1.15f * Sc);
}
