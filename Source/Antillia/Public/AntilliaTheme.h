// Einheitliches Aussehen aller Oberflaechen: Pergament im Holzrahmen mit Messingbeschlaegen, dunkle Tinte.
// (Wie der Gefechtsbericht.) Seltenheitsfarben bleiben als Rahmen und Reiter.
#pragma once

#include "CoreMinimal.h"

namespace AntTheme
{
	// Pergament und Holz (lineare Farben)
	inline const FLinearColor Parch(0.60f, 0.47f, 0.25f, 0.96f);
	inline const FLinearColor ParchLight(0.70f, 0.57f, 0.33f, 1.f);
	inline const FLinearColor ParchHover(0.80f, 0.66f, 0.40f, 1.f);
	inline const FLinearColor Wood(0.20f, 0.11f, 0.045f, 1.f);
	inline const FLinearColor WoodDark(0.11f, 0.055f, 0.02f, 1.f);
	inline const FLinearColor WoodLight(0.33f, 0.19f, 0.08f, 1.f);
	inline const FLinearColor Brass(0.62f, 0.43f, 0.12f, 1.f);
	inline const FLinearColor BrassLight(0.86f, 0.66f, 0.26f, 1.f);
	// Tinte
	inline const FLinearColor Ink(0.012f, 0.007f, 0.003f, 1.f);
	inline const FLinearColor InkSoft(0.07f, 0.042f, 0.018f, 1.f);
	inline const FLinearColor InkRed(0.32f, 0.03f, 0.01f, 1.f);
	inline const FLinearColor InkGreen(0.01f, 0.14f, 0.02f, 1.f);
	inline const FLinearColor InkBlue(0.01f, 0.05f, 0.20f, 1.f);
	inline const FLinearColor InkGold(0.30f, 0.15f, 0.01f, 1.f);
	inline const FLinearColor Line(0.10f, 0.055f, 0.02f, 0.45f);
	inline const FLinearColor Sel(0.25f, 0.13f, 0.04f, 0.30f);
	// Helle Schrift auf Holz (gedrueckte Knoepfe, Holzleisten)
	inline const FLinearColor OnWood(0.92f, 0.82f, 0.60f, 1.f);
}
