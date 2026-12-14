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

private:
	void DrawMarket(class AAntilliaShip* Ship, class AAntilliaPort* Port);
};
