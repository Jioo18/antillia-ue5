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

	const float Sc = Canvas->ClipY / 1080.f;
	UFont* Big = GEngine->GetLargeFont();
	UFont* Font = GEngine->GetMediumFont();
	const float W = 980.f * Sc, RowH = 40.f * Sc;
	const float H = (190.f + Market.Num() * 40.f + 110.f) * Sc;
	const float X0 = (Canvas->ClipX - W) * 0.5f, Y0 = (Canvas->ClipY - H) * 0.5f;

	// Pergament mit dunklem Rand
	DrawRect(Panel, X0 - 8.f * Sc, Y0 - 8.f * Sc, W + 16.f * Sc, H + 16.f * Sc);
	DrawRect(Parchment, X0, Y0, W, H);

	static const TCHAR* NationNames[] = { TEXT("ENG"), TEXT("England"), TEXT("ESP"), TEXT("Spanien"), TEXT("FRA"), TEXT("Frankreich"), TEXT("NED"), TEXT("Niederlande"), TEXT("DAN"), TEXT("Daenemark"), TEXT("SWE"), TEXT("Schweden"), TEXT("USA"), TEXT("Vereinigte Staaten"), TEXT("PIR"), TEXT("Piraten") };
	FString Nat = Port->Nation.ToString();
	for (int32 i = 0; i < UE_ARRAY_COUNT(NationNames); i += 2) if (Nat == NationNames[i]) { Nat = NationNames[i + 1]; break; }

	float Y = Y0 + 20.f * Sc;
	DrawText(FString::Printf(TEXT("Markt von %s"), *Port->PortName.ToString()), Ink, X0 + 30.f * Sc, Y, Big, 1.6f * Sc);
	DrawText(Nat, Ink, X0 + W - 260.f * Sc, Y + 8.f * Sc, Font, 1.2f * Sc);
	Y += 60.f * Sc;
	DrawText(FString::Printf(TEXT("Kasse: %d Taler      Laderaum: %d / %d"), Eco->Gold, Eco->GetCargoUsed(), Eco->CargoCapacity), Ink, X0 + 30.f * Sc, Y, Font, 1.2f * Sc);
	Y += 50.f * Sc;

	const float Cx[] = { 30.f, 320.f, 470.f, 620.f, 780.f };
	static const TCHAR* Head[] = { TEXT("Ware"), TEXT("im Hafen"), TEXT("Kaufen"), TEXT("Verkaufen"), TEXT("an Bord") };
	for (int32 c = 0; c < 5; ++c) DrawText(Head[c], Ink, X0 + Cx[c] * Sc, Y, Font, 1.1f * Sc);
	Y += 34.f * Sc;
	DrawRect(Ink, X0 + 20.f * Sc, Y, W - 40.f * Sc, 2.f * Sc);
	Y += 8.f * Sc;

	for (int32 i = 0; i < Market.Num(); ++i)
	{
		const FPortMarketEntry& E = Market[i];
		if (i == Ship->GetMarketSelection()) DrawRect(FLinearColor(0.55f, 0.40f, 0.18f, 0.35f), X0 + 16.f * Sc, Y - 4.f * Sc, W - 32.f * Sc, RowH);
		FString Name = E.Name.ToString();
		if (E.bProduced) Name += TEXT("  (Erzeugnis)");
		if (E.bDemanded) Name += TEXT("  (gefragt)");
		DrawText(Name, Ink, X0 + Cx[0] * Sc, Y, Font, 1.1f * Sc);
		DrawText(FString::FromInt(E.Stock), Ink, X0 + Cx[1] * Sc, Y, Font, 1.1f * Sc);
		DrawText(FString::FromInt(E.BuyPrice), E.bProduced ? FLinearColor(0.1f, 0.4f, 0.1f) : Ink, X0 + Cx[2] * Sc, Y, Font, 1.1f * Sc);
		DrawText(FString::FromInt(E.SellPrice), E.bDemanded ? FLinearColor(0.1f, 0.4f, 0.1f) : Ink, X0 + Cx[3] * Sc, Y, Font, 1.1f * Sc);
		DrawText(E.OnBoard > 0 ? FString::FromInt(E.OnBoard) : FString(TEXT("-")), Ink, X0 + Cx[4] * Sc, Y, Font, 1.1f * Sc);
		Y += RowH;
	}
	Y += 16.f * Sc;
	if (!Eco->LastTradeText.IsEmpty()) DrawText(Eco->LastTradeText, Ink, X0 + 30.f * Sc, Y, Font, 1.1f * Sc);
	Y += 38.f * Sc;
	DrawText(TEXT("W/S waehlen   B kaufen   N verkaufen   (Umschalt: 10 Stueck)   F ablegen"), Ink, X0 + 30.f * Sc, Y, Font, 1.0f * Sc);
}
