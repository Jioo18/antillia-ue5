// Verholen: Boote ausbringen und das Schiff schleppen (oder mit dem Warpanker verholen).
// So kamen Segelschiffe bei Flaute oder Gegenwind aus engen Haefen: 1,5-2 kn in jede Richtung, aber die Ruderer
// ermueden. Bei Feindnaehe holt man die Boote ein.
#include "AntilliaShip.h"
#include "AntilliaCareer.h"
#include "AntilliaPort.h"
#include "AntilliaEconomy.h"
#include "AntilliaWorldTerrain.h"
#include "AntilliaShipDamage.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "AntilliaShipGenerator.h"
#include "AntilliaMeshUtil.h"
#include "ProceduralMeshComponent.h"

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
	// Test: -AntilliaTowTest bringt nach 3 s die Boote aus (Segel geborgen), damit man sie im Bild hat
	static const bool bTowTest = FParse::Param(FCommandLine::Get(), TEXT("AntilliaTowTest"));
	static bool bTowTestDone = false;
	if (bTowTest && !bTowTestDone && IsPlayerControlled() && GetWorld()->GetTimeSeconds() > 3.f)
	{
		bTowTestDone = true;
		Sails = ESailSetting::Furled;
		bAnchored = false;
		SpeedKnots = 0.f;
		SetTowing(true, TEXT("Test"));
	}

	// Test: -AntilliaWarpTest kauft in Port Royal einen Begleiter und setzt ihn mit dem Bug auf die Untiefe vor der Stadt
	static const bool bWarpTest = FParse::Param(FCommandLine::Get(), TEXT("AntilliaWarpTest"));
	static int32 WarpStep = 0;
	static float WarpNextLog = 0.f;
	static TWeakObjectPtr<AAntilliaShip> WarpShip;
	if (bWarpTest && IsPlayerControlled())
	{
		const float Now = GetWorld()->GetTimeSeconds();
		if (WarpStep == 0 && Now > 6.f)
		{
			WarpStep = 1;
			AAntilliaPort* Pr = nullptr;
			for (TActorIterator<AAntilliaPort> It(GetWorld()); It; ++It) if (It->PortId == FName(TEXT("portroyal"))) Pr = *It;
			UAntilliaEconomy* Eco = GetGameInstance()->GetSubsystem<UAntilliaEconomy>();
			AAntilliaWorldTerrain* Ter = nullptr;
			for (TActorIterator<AAntilliaWorldTerrain> It(GetWorld()); It; ++It) Ter = *It;
			if (Pr && Eco && Ter)
			{
				SetActorLocation(FVector(Pr->Anchorage.X, Pr->Anchorage.Y, GetActorLocation().Z));
				bAnchored = true;
				Eco->Gold = 40000;
				TArray<FYardOffer> Offers = GetYardOffers(Pr);
				if (Offers.Num() > 0 && BuyShip(Offers[0], false, Pr))
				{
					for (AAntilliaShip* F : GetPlayerFleet()) if (F != this) WarpShip = F;
				}
				if (AAntilliaShip* E = WarpShip.Get())
				{
					// Vom Ankerplatz Richtung Stadt gehen, bis der Kiel aufsitzen wuerde; davor mit dem Bug zum Land legen
					const FVector2D From(Pr->Anchorage.X, Pr->Anchorage.Y);
					const FVector2D Dir = (FVector2D(Pr->GetActorLocation().X, Pr->GetActorLocation().Y) - From).GetSafeNormal();
					const float Keel = E->SeaLevel - E->HullDraftM * 100.f;
					FVector2D P = From;
					for (int32 i = 0; i < 2000; ++i)
					{
						const FVector2D Nx = P + Dir * 200.f;
						if (Ter->GetHeightAt(Nx + Dir * E->HullLengthM * 45.f) > Keel) break;
						P = Nx;
					}
					E->SetActorLocation(FVector(P.X, P.Y, E->GetActorLocation().Z));
					E->SetActorRotation(FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X)), 0.f));
					E->Sails = ESailSetting::Full;
					E->bAnchored = false;
					UE_LOG(LogTemp, Display, TEXT("[Schlepp] Test: %s mit dem Bug auf die Untiefe gesetzt (%.0f/%.0f)"), *E->ShipName.ToString(), P.X, P.Y);
				}
			}
		}
		if (AAntilliaShip* E = WarpShip.Get())
		{
			if (Now > WarpNextLog)
			{
				WarpNextLog = Now + 10.f;
				UE_LOG(LogTemp, Display, TEXT("[Schlepp] Test t=%.0f: %s %.1f kn Kurs %.0f Ruder %.2f%s%s%s, %.0f m vom Flaggschiff, Warp %s, Wassertiefe %.1f m, KI=%s"), Now, *E->ShipName.ToString(), E->SpeedKnots, (float)E->GetActorRotation().Yaw, E->Rudder, E->bHitBlocked ? TEXT(" KOLLISION") : TEXT(""),
					E->bGrounded ? TEXT(" AUF GRUND") : TEXT(""), E->bTowing ? TEXT(" SCHLEPPT") : TEXT(""), FVector::Dist2D(E->GetActorLocation(), GetActorLocation()) / 100.f, E->KedgeDir.IsNearlyZero() ? TEXT("-") : *FString::Printf(TEXT("%.0f"), E->KedgeDir.Rotation().Yaw), E->WorldTerrain.IsValid() ? (E->SeaLevel - E->WorldTerrain->GetHeightAt(FVector2D(E->GetActorLocation().X, E->GetActorLocation().Y))) / 100.f : -1.f, *E->AIState);
			}
		}
	}
	// Ermuedung: etwa 25 Spielminuten Rudern bis zur Erschoepfung, halb so schnell erholt
	if (bTowing) { TowFatigue = FMath::Min(1.f, TowFatigue + Dt / 1500.f); TowTime += Dt; }
	else TowFatigue = FMath::Max(0.f, TowFatigue - Dt / 3000.f);

	TowCheck -= Dt;
	const bool bCheck = TowCheck <= 0.f;
	if (bCheck) TowCheck = 1.f;

	// Warpanker: Richtung zum tiefsten Wasser im Umkreis von 150 m suchen
	if (bTowing) KedgeTime -= Dt;
	if (bTowing && (bGrounded || bHitBlocked) && KedgeTime <= 0.f && WorldTerrain.IsValid())
	{
		const FVector2D C(GetActorLocation().X, GetActorLocation().Y);
		float Best = TNumericLimits<float>::Max();
		FVector BestDir = FVector::ZeroVector;
		const float Keel = SeaLevel - HullDraftM * 100.f - 100.f;
		for (float R : { 15000.f, 30000.f, 60000.f, 120000.f })
		{
			for (int32 k = 0; k < 24; ++k)
			{
				const FVector D = FRotator(0.f, k * 15.f, 0.f).Vector();
				const float Bed = WorldTerrain->GetHeightAt(C + FVector2D(D.X, D.Y) * (HullLengthM * 50.f + R));
				if (Bed < Best) { Best = Bed; BestDir = D; }
			}
			if (Best < Keel) break;
		}
		KedgeDir = Best < Keel ? BestDir : FVector::ZeroVector;
		KedgeTime = 20.f; // ein Anker-Hol: 20 s in diese Richtung, dann neu pruefen
		UE_LOG(LogTemp, Verbose, TEXT("Warpanker %s: Richtung %.0f, Grund %.0f"), *ShipName.ToString(), KedgeDir.Rotation().Yaw, Best);
	}
	else if (!bTowing || (KedgeTime <= 0.f && !bGrounded && !bHitBlocked)) KedgeDir = FVector::ZeroVector;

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

// ---------------------------------------------------------------------------------------------
// Sichtbare Schleppboote: 1-3 Kutter vor dem Bug, je sechs Ruderer (doppelt besetzte Duchten) und ein Bootssteuerer,
// Riemen im Schlagrhythmus (etwa 27 Schlaege je Minute), Trosse mit Durchhang zum Bug, kleines Kielwasser.

namespace
{
	struct FTowBuf
	{
		TArray<FVector> V;
		TArray<int32> T;
		TArray<FVector2D> UV;
		TArray<FLinearColor> C;
		int32 Add(const FVector& P, const FLinearColor& Col) { V.Add(P); C.Add(Col); UV.Add(FVector2D(P.X * 0.01f, P.Z * 0.01f)); return V.Num() - 1; }
		void Quad(int32 A, int32 B, int32 Cc, int32 D) { T.Append({ A, B, Cc, A, Cc, D }); }
		void Box(const FTransform& X, const FVector& Ctr, const FVector& Half, const FLinearColor& Col)
		{
			static const int32 F[6][4] = { {0,1,3,2}, {4,6,7,5}, {0,4,5,1}, {2,3,7,6}, {0,2,6,4}, {1,5,7,3} };
			FVector Cn[8];
			for (int32 i = 0; i < 8; ++i)
				Cn[i] = X.TransformPosition(Ctr + FVector((i & 4) ? Half.X : -Half.X, (i & 2) ? Half.Y : -Half.Y, (i & 1) ? Half.Z : -Half.Z));
			for (int32 f = 0; f < 6; ++f) Quad(Add(Cn[F[f][0]], Col), Add(Cn[F[f][1]], Col), Add(Cn[F[f][2]], Col), Add(Cn[F[f][3]], Col));
		}
		void Tube(const FVector& A, const FVector& B, float R, const FLinearColor& Col, int32 Sides = 5)
		{
			const FVector Dir = (B - A).GetSafeNormal();
			if (Dir.IsNearlyZero()) return;
			const FVector Up = FMath::Abs(Dir.Z) < 0.95f ? FVector::UpVector : FVector::ForwardVector;
			const FVector U = FVector::CrossProduct(Dir, Up).GetSafeNormal();
			const FVector W = FVector::CrossProduct(Dir, U).GetSafeNormal();
			const int32 Base = V.Num();
			for (int32 Ring = 0; Ring < 2; ++Ring)
				for (int32 s = 0; s <= Sides; ++s)
				{
					const float Ang = 2.f * PI * s / Sides;
					Add((Ring ? B : A) + (U * FMath::Cos(Ang) + W * FMath::Sin(Ang)) * R, Col);
				}
			for (int32 s = 0; s < Sides; ++s) Quad(Base + s, Base + s + 1, Base + Sides + 2 + s, Base + Sides + 1 + s);
		}
	};

	const FLinearColor BoatPaint(0.62f, 0.58f, 0.48f, 0.6f);
	const FLinearColor BoatBottom(0.05f, 0.045f, 0.04f, 0.8f);
	const FLinearColor BoatInside(0.30f, 0.19f, 0.10f, 0.8f);
	const FLinearColor BoatRail(0.12f, 0.08f, 0.05f, 0.7f);
	const FLinearColor OarCol(0.55f, 0.42f, 0.26f, 0.7f);
	const FLinearColor RopeC(0.09f, 0.07f, 0.045f, 0.9f);
	const FLinearColor FoamC(0.85f, 0.88f, 0.9f, 1.f);
	const FLinearColor Shirts[4] = { FLinearColor(0.75f, 0.73f, 0.66f, 0.9f), FLinearColor(0.10f, 0.14f, 0.30f, 0.9f), FLinearColor(0.55f, 0.12f, 0.08f, 0.9f), FLinearColor(0.62f, 0.62f, 0.58f, 0.9f) };
	const FLinearColor Skins[3] = { FLinearColor(0.55f, 0.36f, 0.24f, 0.6f), FLinearColor(0.33f, 0.20f, 0.12f, 0.6f), FLinearColor(0.62f, 0.44f, 0.32f, 0.6f) };
	const FLinearColor Trousers(0.42f, 0.40f, 0.34f, 0.9f);
	const FLinearColor HatCol(0.02f, 0.02f, 0.02f, 0.5f);

	// Kutter, ca. 7,6 m: Bug bei +X, Wasserlinie bei Z = 0
	void BuildBoat(FTowBuf& B, const FTransform& X, float Phase, int32 Seed)
	{
		const float Lb = 760.f, Bb = 210.f;
		const int32 NS = 12, NR = 7;
		auto HalfBeam = [&](float U) { const float Bow = FMath::Max(0.f, (U - 0.55f) / 0.45f); return Bb * 0.5f * (1.f - Bow * Bow) * (U < 0.12f ? 0.78f + U * 1.8f : 1.f); };
		auto Gun = [&](float U) { return 45.f + 20.f * FMath::Square(FMath::Max(0.f, U - 0.6f) / 0.4f) + 8.f * FMath::Square(FMath::Max(0.f, 0.2f - U) / 0.2f); };
		// Aussenhaut und Innenseite
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const float Inset = Side == 0 ? 0.f : 5.f;
			const int32 Base = B.V.Num();
			for (int32 i = 0; i <= NS; ++i)
			{
				const float U = (float)i / NS;
				const float Hb = FMath::Max(HalfBeam(U) - Inset, 1.f), G = Gun(U), K = -38.f + Inset;
				for (int32 r = 0; r <= NR; ++r)
				{
					const float Th = PI * r / NR; // 0 = Backbord-Dollbord, PI = Steuerbord-Dollbord
					const float S = FMath::Sin(Th);
					const FVector P((U - 0.5f) * Lb, -Hb * FMath::Cos(Th), G - (G - K) * FMath::Pow(S, 0.55f));
					B.Add(X.TransformPosition(P), Side == 0 ? (P.Z < 5.f ? BoatBottom : BoatPaint) : BoatInside);
				}
			}
			for (int32 i = 0; i < NS; ++i)
				for (int32 r = 0; r < NR; ++r)
				{
					const int32 A = Base + i * (NR + 1) + r, Bq = A + NR + 1;
					if (Side == 0) B.Quad(A, Bq, Bq + 1, A + 1); else B.Quad(A, A + 1, Bq + 1, Bq);
				}
		}
		// Heckspiegel
		{
			const float Hb = HalfBeam(0.f), G = Gun(0.f);
			B.Box(X, FVector(-Lb * 0.5f, 0.f, (G - 30.f) * 0.5f), FVector(3.f, Hb, (G + 30.f) * 0.5f), BoatPaint);
		}
		// Dollbord-Leisten
		for (int32 i = 0; i < NS; ++i)
		{
			for (float Sg : { -1.f, 1.f })
			{
				const float U0 = (float)i / NS, U1 = (float)(i + 1) / NS;
				B.Tube(X.TransformPosition(FVector((U0 - 0.5f) * Lb, Sg * HalfBeam(U0), Gun(U0))), X.TransformPosition(FVector((U1 - 0.5f) * Lb, Sg * HalfBeam(U1), Gun(U1))), 4.f, BoatRail, 4);
			}
		}
		// Duchten, Ruderer (blicken nach achtern), Riemen
		const float Alpha = FMath::DegreesToRadians(5.f + 30.f * FMath::Cos(Phase)); // Riemenwinkel: + = Blatt Richtung Bug
		const float Drive = FMath::Clamp(FMath::Sin(Phase) * 3.f, -1.f, 1.f);       // >0: Blatt im Wasser
		const float BladeZ = 8.f - 30.f * Drive;
		const float Lean = (5.f + 30.f * FMath::Cos(Phase) - 5.f) * 0.8f;              // Vorlage zur Auslage, zuruecklehnen beim Durchzug
		for (int32 Th = 0; Th < 3; ++Th)
		{
			const float Xt = (-0.18f + Th * 0.2f) * Lb;
			const float U = Xt / Lb + 0.5f;
			const float Hb = HalfBeam(U);
			B.Box(X, FVector(Xt, 0.f, 18.f), FVector(14.f, Hb - 4.f, 2.5f), BoatInside);
			for (int32 Sd = 0; Sd < 2; ++Sd)
			{
				const float Sg = Sd == 0 ? -1.f : 1.f;
				const int32 Id = Seed * 7 + Th * 2 + Sd;
				const FVector Hip(Xt, -Sg * Hb * 0.35f, 24.f);
				const FTransform Body(FRotator(Lean, 0.f, 0.f), Hip);
				const FTransform BodyW = Body * X;
				B.Box(BodyW, FVector(0.f, 0.f, 27.f), FVector(10.f, 15.f, 25.f), Shirts[Id % 4]);
				B.Box(BodyW, FVector(0.f, 0.f, 62.f), FVector(9.f, 8.f, 10.f), Skins[Id % 3]);
				B.Box(BodyW, FVector(0.f, 0.f, 75.f), FVector(11.f, 10.f, 3.f), HatCol);
				// Beine zum Stemmbrett (Richtung Heck)
				B.Tube(X.TransformPosition(Hip + FVector(0.f, 6.f, 0.f)), X.TransformPosition(Hip + FVector(-55.f, 8.f, -14.f)), 7.f, Trousers, 4);
				B.Tube(X.TransformPosition(Hip + FVector(0.f, -6.f, 0.f)), X.TransformPosition(Hip + FVector(-55.f, -8.f, -14.f)), 7.f, Trousers, 4);
				// Riemen: Drehpunkt in der Dolle
				const FVector Pivot(Xt - 40.f, Sg * Hb, Gun(U) + 6.f);
				const FVector Tip = Pivot + FVector(FMath::Sin(Alpha) * 360.f, Sg * FMath::Cos(Alpha) * 360.f, 0.f) * 1.f + FVector(0.f, 0.f, BladeZ - Pivot.Z);
				const FVector Dir = (Tip - Pivot).GetSafeNormal();
				const FVector Handle = Pivot - Dir * 120.f;
				B.Tube(X.TransformPosition(Handle), X.TransformPosition(Tip), 3.5f, OarCol, 5);
				const FVector BladeC = Tip - Dir * 50.f;
				const FQuat BladeRot = X.GetRotation() * FRotationMatrix::MakeFromX(Dir).ToQuat();
				B.Box(FTransform(BladeRot, X.TransformPosition(BladeC)), FVector::ZeroVector, FVector(50.f, 1.5f, 9.f), OarCol);
				// Arme zum Griff
				const FVector Shoulder = Body.TransformPosition(FVector(0.f, 0.f, 46.f));
				B.Tube(X.TransformPosition(Shoulder + FVector(0.f, 12.f, 0.f)), X.TransformPosition(Handle), 4.5f, Shirts[Id % 4], 4);
				B.Tube(X.TransformPosition(Shoulder - FVector(0.f, 12.f, 0.f)), X.TransformPosition(Handle), 4.5f, Shirts[Id % 4], 4);
			}
		}
		// Bootssteuerer achtern, mit Pinne
		{
			const FTransform Cox(FRotator(0.f, 0.f, 0.f), FVector(-0.42f * Lb, 0.f, 22.f));
			const FTransform CoxW = Cox * X;
			B.Box(CoxW, FVector(0.f, 0.f, 28.f), FVector(11.f, 16.f, 27.f), Shirts[(Seed + 1) % 4]);
			B.Box(CoxW, FVector(0.f, 0.f, 65.f), FVector(9.f, 8.f, 10.f), Skins[Seed % 3]);
			B.Box(CoxW, FVector(0.f, 0.f, 79.f), FVector(13.f, 12.f, 4.f), HatCol);
		}
		// Kleines Kielwasser: zwei schmale Schaumstreifen im V
		for (float Sg : { -1.f, 1.f })
		{
			const FVector A(-Lb * 0.45f, Sg * 60.f, 1.f), Bw(-Lb * 0.45f - 420.f, Sg * 190.f, 1.f);
			const FVector Mid = (A + Bw) * 0.5f;
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Bw.Y - A.Y, Bw.X - A.X));
			B.Box(FTransform(FRotator(0.f, Yaw, 0.f), Mid) * X, FVector::ZeroVector, FVector((Bw - A).Size() * 0.5f, 9.f, 1.f), FoamC);
		}
		B.Box(FTransform(FVector(Lb * 0.48f, 0.f, 1.f)) * X, FVector::ZeroVector, FVector(30.f, 45.f, 1.f), FoamC);
	}
}

void AAntilliaShip::UpdateTowBoats(float Dt)
{
	const bool bShow = bTowing && !bOutOfActionCache;
	if (!bShow)
	{
		if (TowMesh && TowMesh->IsVisible()) { TowMesh->ClearAllMeshSections(); TowMesh->SetVisibility(false); }
		return;
	}
	if (!TowMesh)
	{
		TowMesh = NewObject<UProceduralMeshComponent>(this, TEXT("TowBoats"));
		TowMesh->SetupAttachment(RootComponent);
		TowMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		TowMesh->SetAbsolute(false, false, true);
		TowMesh->RegisterComponent();
	}
	TowMesh->SetVisibility(true);
	TowAnim += Dt;
	TowBuildTimer -= Dt;
	if (TowBuildTimer > 0.f) return;
	TowBuildTimer = 1.f / 30.f;

	const float Lcm = HullLengthM * 100.f;
	const int32 NumBoats = HullLengthM < 32.f ? 1 : (HullLengthM < 48.f ? 2 : 3);
	const FVector Hawse(Lcm * 0.5f + 150.f, 0.f, 260.f + HullLengthM * 4.f);
	const float Phase = TowAnim * 2.f * PI * 0.45f;
	FTowBuf B;
	for (int32 i = 0; i < NumBoats; ++i)
	{
		const float Ahead = Lcm * 0.5f + 3600.f + (i == 0 ? 0.f : -900.f);
		const float Side = NumBoats == 1 ? 0.f : (i == 0 ? (NumBoats == 2 ? -450.f : 0.f) : (i == 1 ? (NumBoats == 2 ? 450.f : -900.f) : 900.f));
		const float Bob = 6.f * FMath::Sin(TowAnim * 1.3f + i * 2.1f);
		const FTransform X(FRotator(1.5f * FMath::Sin(TowAnim * 0.9f + i), 2.f * FMath::Sin(TowAnim * 0.3f + i * 1.7f), 0.f), FVector(Ahead, Side, Bob));
		BuildBoat(B, X, Phase + i * 0.6f, i);
		// Trosse vom Heck des Bootes zur Klusbohrung am Bug, mit Durchhang
		const FVector Stern = X.TransformPosition(FVector(-380.f, 0.f, 50.f));
		const int32 Seg = 12;
		FVector Prev = Hawse;
		for (int32 s = 1; s <= Seg; ++s)
		{
			const float T = (float)s / Seg;
			FVector P = FMath::Lerp(Hawse, Stern, T);
			P.Z -= 4.f * T * (1.f - T) * 140.f;
			P.Z = FMath::Max(P.Z, 2.f);
			B.Tube(Prev, P, 4.f, RopeC, 5);
			Prev = P;
		}
	}
	TArray<FVector> N;
	TArray<FProcMeshTangent> Tan;
	AntilliaCalcTangents(B.V, B.T, B.UV, N, Tan);
	TowMesh->CreateMeshSection_LinearColor(0, B.V, B.T, N, B.UV, B.C, Tan, false);
	if (Generator && Generator->WoodMaterial) TowMesh->SetMaterial(0, Generator->WoodMaterial);
}
