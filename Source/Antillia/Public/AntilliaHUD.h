// Bildschirmanzeige ohne UI-Assets: Hafenhinweis und Handelsbildschirm (Canvas).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "AntilliaTheme.h"
#include "AntilliaHUD.generated.h"

UCLASS()
class ANTILLIA_API AAntilliaHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

	/** Bildschirmrechteck der Seekarte (fuer Mausklicks) */
	FBox2D ChartRect = FBox2D(ForceInit);
	/** Weltkarte: Hafen- und Schiffsmarker auf dem Bildschirm (fuer Rechtsklicks) */
	struct FWorldMarker { FVector2D Screen = FVector2D::ZeroVector; float Radius = 10.f; TWeakObjectPtr<class AAntilliaPort> Port; TWeakObjectPtr<class AAntilliaShip> Ship; };
	/** 3D-Vorschau der Werft (Hafenbildschirm, Reiter Werft) */
	TWeakObjectPtr<class AAntilliaYardPreview> YardPreview;
	TArray<FWorldMarker> WorldMarkers;
	/** Schaltflaechen dieses Bilds (Linksklick, Bedienung wie in der ersten Spielversion) */
	struct FHudButton { FBox2D Rect = FBox2D(ForceInit); FName Id; int32 Arg = 0; };
	TArray<FHudButton> Buttons;
	const FHudButton* HitButton(const FVector2D& P) const { for (int32 i = Buttons.Num() - 1; i >= 0; --i) if (Buttons[i].Rect.IsInsideOrOn(P)) return &Buttons[i]; return nullptr; }
	bool bHelpHidden = false;

private:
	void DrawMarket(class AAntilliaShip* Ship, class AAntilliaPort* Port);
	void DrawYard(class AAntilliaShip* Ship, class AAntilliaPort* Port);
	void DrawChart(class AAntilliaShip* Ship);
	void DrawBoarding(class AAntilliaShip* Ship);
	void DrawSoundPanel(class AAntilliaShip* Ship);
	void DrawPaint(class AAntilliaShip* Ship);
	void DrawFlagDesigner(class AAntilliaShip* Ship);
	void DrawShipLog(class AAntilliaShip* Ship);
	void DrawHome(class AAntilliaShip* Ship, class AAntilliaPort* Port);
	void DrawWorldMarkers(class AAntilliaShip* Ship);
	void DrawRepair(class AAntilliaShip* Ship, class AAntilliaPort* Port);
	void DrawTavern(class AAntilliaShip* Ship, class AAntilliaPort* Port);
	void DrawEncounter(class AAntilliaShip* Ship);
	void DrawBattleStatus(class AAntilliaShip* Ship);
	void DrawWorldHud(class AAntilliaShip* Ship);
	void DrawPortScreen(class AAntilliaShip* Ship, class AAntilliaPort* Port);
	void DrawTitle(class AAntilliaShip* Ship);
	void DrawBattleHud(class AAntilliaShip* Ship);
	void DrawLoot(class AAntilliaShip* Ship);
	void DrawItemCard(float X, float Y, float W, float H, const struct FShipItem& It, FName Id, int32 Arg, const FString& Action);
	/** Schaltflaeche zeichnen und fuer Klicks merken */
	void Button(float X, float Y, float W, float H, const FString& Label, FName Id, int32 Arg = 0, bool bOn = false, bool bEnabled = true, float TextScale = 1.f);
	void Bar(float X, float Y, float W, float H, float Frac, const FLinearColor& C);
	/** Pergament mit Titel, gibt die Innenraender zurueck */
	void DrawParchment(float X0, float Y0, float W, float H, const FString& Title, float& L, float& R, float& Y);
	/** Pergament im Holzrahmen mit Messingecken (Grundflaeche aller Tafeln und Leisten); Frame = Rahmenstaerke in Pixeln bei 1080p */
	void DrawPanel(float X, float Y, float W, float H, float Frame = 6.f);
};
