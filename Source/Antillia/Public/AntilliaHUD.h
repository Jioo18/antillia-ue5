// Bildschirmanzeige ohne UI-Assets: Hafenhinweis und Handelsbildschirm (Canvas).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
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
	TArray<FWorldMarker> WorldMarkers;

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
	/** Pergament mit Titel, gibt die Innenraender zurueck */
	void DrawParchment(float X0, float Y0, float W, float H, const FString& Title, float& L, float& R, float& Y);
};
