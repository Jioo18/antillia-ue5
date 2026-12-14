// Verholen: Boote ausbringen und das Schiff schleppen (oder mit dem Warpanker verholen).
// So kamen Segelschiffe bei Flaute oder Gegenwind aus engen Haefen: 1,5-2 kn in jede Richtung, aber die Ruderer
// ermueden. Bei Feindnaehe holt man die Boote ein.
#include "AntilliaShip.h"
#include "AntilliaCareer.h"
#include "AntilliaShipDamage.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"

float AAntilliaShip::GetTowKnots() const
{
	// Grosse Schiffe sind schwerer zu ziehen; muede Ruderer ziehen schwaecher
	const float Base = FMath::Clamp(2.4f - HullLengthM * 0.015f, 1.4f, 2.0f);
	return Base * (1.f - 0.5f * TowFatigue);
}

void AAntilliaShip::SetTowing(bool bOn, const TCHAR* Why)
{
	if (bTowing == bOn) return;
	bTowing = bOn;
	if (!bOn) bAutoTow = false;
	TowSlowTime = 0.f;
	TowTime = 0.f;
	TowBlockedTime = 0.f;
	UE_LOG(LogTemp, Display, TEXT("[Schlepp] %s: %s (%s, Muedigkeit %.0f %%)"), *ShipName.ToString(), bOn ? TEXT("Boote ausgebracht") : TEXT("Boote eingeholt"), Why, TowFatigue * 100.f);
	if (IsPlayerControlled() && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(22, 6.f, FColor(240, 210, 120), bOn
			? FString::Printf(TEXT("Boote ausgebracht: die Mannschaft schleppt das Schiff (%s). H: Boote einholen"), Why)
			: FString::Printf(TEXT("Boote eingeholt: %s"), Why));
	}
}

bool AAntilliaShip::EnemyNear(float RangeCm) const
{
	for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
	{
		if (*It == this || !It->Damage || It->Damage->IsOutOfAction()) continue;
		if (FVector::Dist2D(It->GetActorLocation(), GetActorLocation()) < RangeCm && UAntilliaCareer::AreHostile(this, *It)) return true;
	}
	return false;
}

void AAntilliaShip::UpdateTowing(float Dt, float WindTargetKn)
{
	// Ermuedung: etwa 25 Spielminuten Rudern bis zur Erschoepfung, halb so schnell erholt
	if (bTowing) { TowFatigue = FMath::Min(1.f, TowFatigue + Dt / 1500.f); TowTime += Dt; }
	else TowFatigue = FMath::Max(0.f, TowFatigue - Dt / 3000.f);

	TowCheck -= Dt;
	const bool bCheck = TowCheck <= 0.f;
	if (bCheck) TowCheck = 1.f;

	if (bTowing)
	{
		if (bAnchored) { SetTowing(false, TEXT("vor Anker")); return; }
		if (TowFatigue >= 1.f) { SetTowing(false, TEXT("die Ruderer sind erschoepft")); return; }
		// Von Hand: einholen, sobald der Wind wieder traegt. Automatisch: bis der Kurs zum Ziel segelbar ist (Rudergaenger/KI)
		if (!bAutoTow && WindTargetKn > 3.5f) { SetTowing(false, TEXT("der Wind traegt das Schiff wieder")); return; }
		if (bCheck && EnemyNear(200000.f)) { SetTowing(false, TEXT("Feind in Sicht, alle Mann an die Geschuetze")); return; }
		return;
	}

	// Automatisch: KI-Verkehr, Begleiter und der Rudergaenger (Kurs gesetzt), wenn das Schiff festliegt
	const bool bWantsWay = !bAnchored && Sails != ESailSetting::Furled && (bHasCourse || (!IsPlayerControlled() && (bPlayerFleet || !ShipRole.IsNone())));
	if (bWantsWay && SpeedKnots < 1.5f && WindTargetKn < 2.f && TowFatigue < 0.5f) TowSlowTime += Dt;
	else TowSlowTime = 0.f;

	// Mit Kurs: kommt das Schiff in 90 s dem Ziel nicht 150 m naeher, kreuzt es fest (z. B. in einer engen Bucht
	// gegen den Wind, beide Schlaege laufen auf Untiefen). Vor Port Royal fuhr die Pallas so mit 7 kn im Kreis.
	if (bHasCourse && !bAnchored)
	{
		TowProgressTimer += Dt;
		if (TowProgressTimer >= 90.f)
		{
			const bool bNewAim = TowLastAimDist >= 0.f && CourseAimDist > TowLastAimDist + 100000.f; // Wegpunkt gewechselt
			bTowStuck = TowLastAimDist >= 0.f && !bNewAim && TowLastAimDist - CourseAimDist < 15000.f;
			TowLastAimDist = CourseAimDist;
			TowProgressTimer = 0.f;
		}
	}
	else
	{
		TowProgressTimer = 0.f;
		TowLastAimDist = -1.f;
		bTowStuck = false;
	}

	// Festgefahren: Wind vorhanden, aber das Schiff kommt nicht vom Fleck (Bug im Flachen, an der Kueste). Damals
	// brachte man einen Warpanker ins Tiefe aus und holte das Schiff daran frei. Im Test lag die Bounty so 10 Minuten fest.
	if (bWantsWay && SpeedKnots < 1.f && WindTargetKn >= 2.f && TowFatigue < 0.5f) TowBlockedTime += Dt;
	else TowBlockedTime = 0.f;

	if ((TowSlowTime > 20.f || TowBlockedTime > 40.f || (bTowStuck && TowFatigue < 0.5f)) && bCheck && !EnemyNear(200000.f))
	{
		SetTowing(true, bTowStuck ? TEXT("das Schiff kreuzte fest") : (TowBlockedTime > 40.f ? TEXT("das Schiff sass fest, Warpanker ausgebracht") : TEXT("das Schiff lag im Wind fest")));
		bAutoTow = true;
		bTowStuck = false;
	}
}
