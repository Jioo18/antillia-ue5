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

private:
	void DrawMarket(class AAntilliaShip* Ship, class AAntilliaPort* Port);
	void DrawYard(class AAntilliaShip* Ship, class AAntilliaPort* Port);
	void DrawChart(class AAntilliaShip* Ship);
	void DrawBoarding(class AAntilliaShip* Ship);
	void DrawSoundPanel(class AAntilliaShip* Ship);
};
