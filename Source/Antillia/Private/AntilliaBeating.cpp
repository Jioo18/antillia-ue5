// Aufkreuzen: Liegt das Ziel im Wind (im Sektor, in den kein Segelschiff fahren kann), segelt die KI Schlaege am
// Wind, abwechselnd auf beiden Bugen, im Zickzack nach Luv.
//
// - Winkel zum Wind: der mit der besten Hoehe (VMG = Fahrt x cos Winkel) nach der Polare des Schiffs, nicht einfach
//   die Grenze. Rahsegler ca. 70-75 Grad, Schoner ca. 55-60 Grad.
// - Wenden an der Anliegelinie: sobald das Ziel auf dem anderen Bug ohne weitere Wende erreichbar ist. Auf langen Wegen
//   frueher (kurze Schlaege nahe der direkten Linie), weil der Wind dreht.
// - Wenden frueher, wenn der Schlag auf flaches Wasser zulaeuft.
// - Wende durch den Wind (Bug durch den Wind) oder Halse (Heck durch den Wind): Schoner und Kutter wenden, wenn sie Fahrt
//   haben; Rahsegler nur mit guter Fahrt und genug Wind, sonst halsen sie (sicherer, kostet Hoehe).
#include "AntilliaShip.h"
#include "AntilliaWorldTerrain.h"
#include "AntilliaWindSubsystem.h"
#include "AntilliaShipDamage.h"
#include "AntilliaTypes.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

float AAntilliaShip::GetBeatAngle() const
{
	// Beste Hoehe am Wind nach der Polare (nicht dichter als die Grenze plus 6 Grad, wie sonst die KI)
	const float Min = (bForeAftRig ? 50.f : 65.f) + 6.f;
	float Best = Min, BestV = -1.f;
	for (float A = Min; A <= 95.f; A += 1.f)
	{
		const float V = AntilliaRules::Polar(A, bForeAftRig) * FMath::Cos(FMath::DegreesToRadians(A));
		if (V > BestV) { BestV = V; Best = A; }
	}
	return Best;
}

float AAntilliaShip::BeatCourse(float DesiredYaw, float DistCm, float WindFrom, float Dt, bool& bBeating)
{
	bBeating = false;
	const float A = GetBeatAngle();
	const float Rel = FMath::FindDeltaAngleDegrees(WindFrom, DesiredYaw); // + Ziel rechts vom Wind
	// Ziel ausserhalb des Sektors (mit etwas Spiel, damit es an der Grenze nicht hin- und herschaltet)
	if (FMath::Abs(Rel) >= A + (BeatSide != 0 ? 4.f : 0.f))
	{
		BeatSide = 0;
		return DesiredYaw;
	}
	bBeating = true;
	BeatLegTime += Dt;
	if (BeatSide == 0)
	{
		// erster Schlag auf dem Bug, der naeher am Ziel und am eigenen Kurs liegt
		const float MyRel = FMath::FindDeltaAngleDegrees(WindFrom, (float)GetActorRotation().Yaw);
		BeatSide = (FMath::Abs(MyRel) > 20.f ? MyRel : Rel) >= 0.f ? 1 : -1;
		BeatLegTime = 0.f;
	}
	// Anliegelinie: auf diesem Bug wandert das Ziel zur Gegenseite. Ist es dort bei A angekommen, reicht ein Schlag.
	// Auf weite Wege (ueber 2 km) schon bei halbem Winkel wenden: das haelt die Schlaege nahe der direkten Linie.
	// Nah am Ziel (unter 1,5 km) kuerzere Schlaege: der Verfolger bleibt nahe der Windachse und verliert das Ziel nicht.
	const float Lay = DistCm > 200000.f ? FMath::Max(15.f, A * 0.5f) : (DistCm > 30000.f ? A * 0.6f : A - 3.f);
	bool bTack = BeatLegTime > 25.f && -Rel * BeatSide >= Lay;
	// Untiefe auf dem Schlag: frueher wenden (nicht oefter als alle 15 s)
	if (!bTack && BeatLegTime > 15.f && WorldTerrain.IsValid())
	{
		const FVector D3 = FRotator(0.f, WindFrom + BeatSide * A, 0.f).Vector();
		const FVector2D D(D3.X, D3.Y), Me(GetActorLocation().X, GetActorLocation().Y);
		if (!WorldTerrain->IsSeaLineClear(Me + D * HullLengthM * 60.f, Me + D * 40000.f, HullDraftM * 100.f + 200.f)) bTack = true;
	}
	if (bTack)
	{
		BeatSide = -BeatSide;
		BeatLegTime = 0.f;
		BeatTacks++;
		BeatTurnTime = 40.f; // so lange darf das Ruder durch den Wind drehen (Wende)
	}
	return WindFrom + BeatSide * A;
}

bool AAntilliaShip::MayTackThroughWind() const
{
	if (BeatTurnTime <= 0.f) return false;
	const UAntilliaWindSubsystem* Wind = GetWorld()->GetSubsystem<UAntilliaWindSubsystem>();
	const float WindKn = Wind ? Wind->GetWindKnots() : 12.f;
	// Gaffelschiffe wenden fast immer; Rahsegler brauchen Fahrt und Wind, sonst bleiben sie im Wind haengen
	// (im Test blieb ein Rahsegler mit 4,5 kn im Wind stecken, "verfehlte die Wende" und musste dann doch halsen)
	return bForeAftRig ? SpeedKnots > 2.5f : (SpeedKnots > 6.f && WindKn > 10.f);
}

void AAntilliaShip::BeatTest(float Dt)
{
	// -AntilliaBoardTest=windward (mit -AntilliaPirateNear): Spieler liegt beigedreht im offenen Wasser, der Pirat
	// 800 m genau in Lee. Er muss aufkreuzen, um laengsseits zu kommen.
	static FString Mode;
	static const bool bTest = FParse::Value(FCommandLine::Get(), TEXT("AntilliaBoardTest="), Mode) && (Mode == TEXT("windward") || Mode == TEXT("chase") || Mode == TEXT("flee"));
	if (!bTest || !IsPlayerControlled()) return;
	if (Mode != TEXT("windward")) { ChaseTest(Dt, Mode == TEXT("flee")); return; }
	BeatTestTimer += Dt;
	Sails = ESailSetting::Furled;
	if (BeatTestStep == 0 && BeatTestTimer > 8.f)
	{
		AAntilliaShip* Pirate = nullptr;
		for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It) if (It->ShipRole == TEXT("Pirate")) { Pirate = *It; break; }
		const UAntilliaWindSubsystem* Wind = GetWorld()->GetSubsystem<UAntilliaWindSubsystem>();
		if (!Pirate || !Wind || !WorldTerrain.IsValid()) return;
		const FVector Up = FRotator(0.f, Wind->GetWindFromDeg(), 0.f).Vector(); // Richtung, aus der der Wind kommt
		// freies, tiefes Wasser fuer beide suchen
		const FVector Here = GetActorLocation();
		FVector Spot = Here;
		bool bFound = false;
		for (int32 r = 0; r < 4 && !bFound; ++r)
			for (int32 k = 0; k < 24 && !bFound; ++k)
			{
				const FVector C = Here + FRotator(0.f, k * 15.f, 0.f).Vector() * (300000.f + r * 300000.f);
				bool bOk = true;
				for (float T = -0.3f; T <= 1.3f && bOk; T += 0.1f)
				{
					const FVector P = C - Up * 80000.f * T;
					for (int32 s = -1; s <= 1 && bOk; ++s)
					{
						const FVector Q = P + FVector(-Up.Y, Up.X, 0.f) * 50000.f * s;
						bOk = WorldTerrain->GetHeightAt(FVector2D(Q.X, Q.Y)) < WorldTerrain->SeaLevel - 2000.f;
					}
				}
				if (bOk) { Spot = C; bFound = true; }
			}
		SetActorLocation(FVector(Spot.X, Spot.Y, Here.Z), false);
		SpeedKnots = 0.f;
		Pirate->SetActorLocation(FVector(Spot.X, Spot.Y, Pirate->GetActorLocation().Z) - Up * 80000.f, false);
		Pirate->SetActorRotation(FRotator(0.f, Wind->GetWindFromDeg() + 90.f, 0.f)); // quer zum Wind
		Pirate->SpeedKnots = 4.f;
		BeatTestStep = 1;
		UE_LOG(LogTemp, Display, TEXT("[Kreuzen] Test: %s liegt in Luv (Wind aus %.0f Grad, %.0f kn, freies Wasser %s), Pirat %s 800 m in Lee, Hoehe am Wind %.0f Grad"),
			*ShipName.ToString(), Wind->GetWindFromDeg(), Wind->GetWindKnots(), bFound ? TEXT("ja") : TEXT("nein"), *Pirate->ShipName.ToString(), Pirate->GetBeatAngle());
	}
	if (BeatTestStep == 1)
	{
		BeatLogTimer += Dt;
		if (BeatLogTimer > 10.f)
		{
			BeatLogTimer = 0.f;
			const UAntilliaWindSubsystem* Wind = GetWorld()->GetSubsystem<UAntilliaWindSubsystem>();
			for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
			{
				if (It->ShipRole != TEXT("Pirate")) continue;
				const FVector To = GetActorLocation() - It->GetActorLocation();
				const FVector Up = FRotator(0.f, Wind ? Wind->GetWindFromDeg() : 0.f, 0.f).Vector();
				UE_LOG(LogTemp, Display, TEXT("[Kreuzen] t=%.0f %s: %.0f m entfernt, davon %.0f m nach Luv, Kurs %.0f (Wind aus %.0f), %.1f kn, %d Wenden, %s"),
					BeatTestTimer, *It->ShipName.ToString(), To.Size2D() / 100.f, FVector::DotProduct(To, Up) / 100.f, It->GetActorRotation().Yaw,
					Wind ? Wind->GetWindFromDeg() : 0.f, It->SpeedKnots, It->BeatTacks, *It->AIState);
				break;
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Abfangkurs: Statt dem Heck des Ziels nachzulaufen, den Punkt ansteuern, an dem beide zugleich ankommen.
// Fuer jede Zeit t (5 s-Schritte bis 30 min) liegt das Ziel bei P + V*t. Erreichbar ist der Punkt, wenn die eigene
// Fahrt auf dem Kurs dorthin (nach der Polare; im Wind die Hoehe beim Aufkreuzen) in t mindestens so weit traegt.
// Der frueheste erreichbare Punkt ist der Abfangpunkt.

float AAntilliaShip::PotentialKnots(float CourseYaw) const
{
	const UAntilliaWindSubsystem* Wind = GetWorld()->GetSubsystem<UAntilliaWindSubsystem>();
	const float WindFrom = Wind ? Wind->GetWindFromDeg() : 70.f;
	const float WindKn = Wind ? Wind->GetWindKnots() : 14.f;
	const float WindFactor = FMath::Clamp(WindKn / 14.f, 0.25f, 1.35f);
	const float DamageFactor = Damage ? Damage->GetSpeedFactor() : 1.f;
	const float Rel = FMath::Abs(FMath::FindDeltaAngleDegrees(CourseYaw, WindFrom));
	const float A = GetBeatAngle();
	if (Rel < A)
	{
		// im Wind: Fahrt am Wind mal Anteil in Richtung Ziel (Kreuzen kostet Umweg)
		return MaxSpeedKnots * WindFactor * DamageFactor * AntilliaRules::Polar(A, bForeAftRig) * FMath::Cos(FMath::DegreesToRadians(A - Rel));
	}
	return MaxSpeedKnots * WindFactor * DamageFactor * AntilliaRules::Polar(Rel, bForeAftRig);
}

bool AAntilliaShip::InterceptCourse(const AAntilliaShip* T, float& OutYaw, float& OutSec) const
{
	constexpr float Kn = 51.4444f;
	const FVector Me = GetActorLocation();
	const FVector P = T->GetActorLocation();
	const FVector V = T->GetActorForwardVector().GetSafeNormal2D() * T->SpeedKnots * Kn;
	OutYaw = (float)(P - Me).Rotation().Yaw;
	OutSec = -1.f;
	// Nicht einholbar: den Kurs nehmen, auf dem der Rueckstand am kleinsten bleibt (bester Versuch)
	float BestShort = TNumericLimits<float>::Max();
	for (float t = 5.f; t <= 1800.f; t += 5.f)
	{
		const FVector Q = P + V * t;
		const FVector To = Q - Me;
		const float D = (float)To.Size2D();
		const float Yaw = (float)To.Rotation().Yaw;
		const float Short = D - PotentialKnots(Yaw) * Kn * t;
		if (Short < BestShort) { BestShort = Short; OutYaw = Yaw; }
		if (PotentialKnots(Yaw) * Kn * t >= D)
		{
			OutYaw = Yaw;
			OutSec = t;
			return true;
		}
	}
	return false;
}

bool AAntilliaShip::UpdateChase(AAntilliaShip* T, float Dt, float& InOutYaw, FString& OutState)
{
	if (!T) { ChaseTarget = nullptr; return false; }
	const float Dist = (float)FVector::Dist2D(T->GetActorLocation(), GetActorLocation());
	if (ChaseTarget.Get() != T)
	{
		ChaseTarget = T;
		ChaseTime = 0.f;
		ChaseStartDist = Dist;
		ChaseLogTimer = 0.f;
	}
	ChaseTime += Dt;
	float Yaw = 0.f, Sec = 0.f;
	const bool bCatch = InterceptCourse(T, Yaw, Sec);
	if (bCatch)
	{
		InOutYaw = Yaw;
		OutState = FString::Printf(TEXT("faengt %s ab (Treffpunkt in %.0f min)"), *T->ShipName.ToString(), Sec / 60.f);
	}
	else
	{
		// Nicht einzuholen: dem Ziel so gut es geht folgen (sein Kurs, auf seine Seite versetzt)
		InOutYaw = Yaw;
		OutState = FString::Printf(TEXT("verfolgt %s (zu schnell, %.0f m)"), *T->ShipName.ToString(), Dist / 100.f);
	}
	// Abbrechen: nach 5 Minuten Jagd kein Abfangpunkt und der Abstand nicht kleiner geworden. Vor allem, wenn das
	// Ziel vor dem Wind davonlaeuft und schneller ist. Dann 10 Minuten in Ruhe lassen.
	if (!bCatch && ChaseTime > 300.f && Dist > ChaseStartDist * 0.9f)
	{
		ChaseIgnore.Add(T, 600.f);
		UE_LOG(LogTemp, Display, TEXT("[Jagd] %s bricht die Verfolgung von %s ab: nach %.0f min %.0f m statt %.0f m, nicht einzuholen"),
			*ShipName.ToString(), *T->ShipName.ToString(), ChaseTime / 60.f, Dist / 100.f, ChaseStartDist / 100.f);
		ChaseTarget = nullptr;
		OutState = FString::Printf(TEXT("bricht die Verfolgung von %s ab"), *T->ShipName.ToString());
		return false;
	}
	ChaseLogTimer -= Dt;
	if (ChaseLogTimer <= 0.f)
	{
		ChaseLogTimer = 60.f;
		UE_LOG(LogTemp, Display, TEXT("[Jagd] %s -> %s: %.0f m, Ziel %.1f kn Kurs %.0f, eigener Kurs %.0f (Wunsch %.0f), %.1f kn, %s"),
			*ShipName.ToString(), *T->ShipName.ToString(), Dist / 100.f, T->SpeedKnots, T->GetActorRotation().Yaw, GetActorRotation().Yaw, InOutYaw, SpeedKnots, *OutState);
	}
	return bCatch;
}

void AAntilliaShip::TickChaseIgnore(float Dt)
{
	for (auto It = ChaseIgnore.CreateIterator(); It; ++It)
	{
		It.Value() -= Dt;
		if (It.Value() <= 0.f || !It.Key().IsValid()) It.RemoveCurrent();
	}
}

bool AAntilliaShip::IsChaseIgnored(const AAntilliaShip* T) const
{
	return ChaseIgnore.Contains(TWeakObjectPtr<AAntilliaShip>(const_cast<AAntilliaShip*>(T)));
}

void AAntilliaShip::ChaseTest(float Dt, bool bFlee)
{
	// -AntilliaBoardTest=chase: Spieler segelt mit vollem Tuch halben Wind, der Pirat liegt 2,5 km querab voraus.
	//   Er soll den Abfangpunkt ansteuern (vorhalten), nicht hinterherfahren.
	// -AntilliaBoardTest=flee: Spieler laeuft vor dem Wind davon, kuenstlich 1,8-mal so schnell; der Pirat 2 km
	//   achteraus soll die Jagd nach einigen Minuten abbrechen.
	BeatTestTimer += Dt;
	const UAntilliaWindSubsystem* Wind = GetWorld()->GetSubsystem<UAntilliaWindSubsystem>();
	if (!Wind) return;
	const float WindFrom = Wind->GetWindFromDeg();
	if (BeatTestStep == 0 && BeatTestTimer > 8.f)
	{
		AAntilliaShip* Pirate = nullptr;
		for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It) if (It->ShipRole == TEXT("Pirate")) { Pirate = *It; break; }
		if (!Pirate || !WorldTerrain.IsValid()) return;
		// tiefes Wasser in 7 km Umkreis suchen
		const FVector Here = GetActorLocation();
		FVector Spot = Here;
		bool bFound = false;
		for (int32 r = 0; r < 8 && !bFound; ++r)
			for (int32 k = 0; k < 24 && !bFound; ++k)
			{
				const FVector C = Here + FRotator(0.f, k * 15.f, 0.f).Vector() * (r * 500000.f);
				bool bOk = true;
				for (int32 a = 0; a < 16 && bOk; ++a)
					for (float R = 0.f; R <= 700000.f && bOk; R += 100000.f)
					{
						const FVector Q = C + FRotator(0.f, a * 22.5f, 0.f).Vector() * R;
						bOk = WorldTerrain->GetHeightAt(FVector2D(Q.X, Q.Y)) < WorldTerrain->SeaLevel - 2000.f;
					}
				if (bOk) { Spot = C; bFound = true; }
			}
		const float MyYaw = bFlee ? WindFrom + 180.f : WindFrom + 100.f;
		SetActorLocation(FVector(Spot.X, Spot.Y, Here.Z), false);
		SetActorRotation(FRotator(0.f, MyYaw, 0.f));
		SpeedKnots = 6.f;
		// Abfangen: Spieler kuenstlich langsamer (die Pickle ist sonst halben Wind schneller als jeder Pirat)
		MaxSpeedKnots *= bFlee ? 1.8f : 0.6f;
		const FVector Fwd = FRotator(0.f, MyYaw, 0.f).Vector();
		const FVector Right(-Fwd.Y, Fwd.X, 0.f);
		const FVector PP = bFlee ? Spot - Fwd * 200000.f : Spot + Fwd * 120000.f + Right * 220000.f;
		Pirate->SetActorLocation(FVector(PP.X, PP.Y, Pirate->GetActorLocation().Z), false);
		Pirate->SetActorRotation(FRotator(0.f, bFlee ? MyYaw : MyYaw + 180.f, 0.f));
		Pirate->SpeedKnots = 4.f;
		BeatTestStep = 1;
		UE_LOG(LogTemp, Display, TEXT("[Jagd] Test %s: %s Kurs %.0f (Wind aus %.0f, %.0f kn), max %.1f kn, freies Wasser %s; Pirat %s %.0f m entfernt, max %.1f kn"),
			bFlee ? TEXT("Flucht") : TEXT("Abfangen"), *ShipName.ToString(), MyYaw, WindFrom, Wind->GetWindKnots(), MaxSpeedKnots, bFound ? TEXT("ja") : TEXT("nein"),
			*Pirate->ShipName.ToString(), FVector::Dist2D(PP, Spot) / 100.f, Pirate->MaxSpeedKnots);
	}
	if (BeatTestStep >= 1)
	{
		Sails = ESailSetting::Full;
		bAnchored = false;
		// Kurs halten (der Spieler steuert im Test nicht)
		const float Err = FMath::FindDeltaAngleDegrees((float)GetActorRotation().Yaw, bFlee ? WindFrom + 180.f : WindFrom + 100.f);
		RudderInput = FMath::Clamp(Err / 20.f, -1.f, 1.f);
	}
}
