// Entern: Enterhaken werfen, die Schiffe laengsseits holen und vertaeuen, dann der Nahkampf an Deck.
//
// Wie es um 1800 ablief: Man ging bei wenig Fahrt gegeneinander laengsseits (Rah an Rah), warf Enterhaken und
// zurrte die Schiffe zusammen. Vorher hatten Kartaetschen und Musketenfeuer aus den Marsen das Oberdeck des Gegners
// gelichtet. Marinesoldaten schossen von Achterdeck und Marsen, Drehbassen auf der Reling fegten mit Schrot ueber
// das Deck. Dann stuermte das Enterkommando hinueber (Entermesser, Pistolen, Enterbeile, Piken). Die Verteidiger
// hatten Enternetze und Barrikaden und standen oft hoeher. Meist entschied die Moral: Eine Mannschaft, die ihren
// Kapitaen oder die Haelfte der Leute verloren hatte, ergab sich; Enterer, die nicht vorankamen, gingen zurueck.
//
// Hier als Gefecht ueber die Zeit gerechnet (Lanchester: Verluste je Sekunde ~ Kampfkraft der Gegenseite):
//   Kampfkraft = (Seeleute x Ausbildung + Marinesoldaten x 1,4) x Moral x Lage (Bordhoehe, Verteidigervorteil)
//   Ausbildung: Piraten 1,3 (erfahrene Enterer, alle bewaffnet), Marine 1,0, Kauffahrer 0,6
//   Marinesoldaten: Linienschiff ca. 18 %, Fregatte 14 %, kleine Kriegsschiffe 8 %, Piraten und Kauffahrer keine
//   Kartaetschen-Verluste der letzten Minuten (GrapeShock) erschuettern die Moral schon vor dem Entern.
#include "AntilliaShip.h"
#include "AntilliaShipDamage.h"
#include "AntilliaGunnery.h"
#include "AntilliaCareer.h"
#include "AntilliaBattleFX.h"
#include "AntilliaAudio.h"
#include "AntilliaShipGenerator.h"
#include "AntilliaMeshUtil.h"
#include "ProceduralMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	constexpr float KnToCm = 51.4444f;
	constexpr float BoardRangeCm = 4000.f;  // Enterhaken reichen etwa 40 m (Leine, Wurf aus der Takelage)
	constexpr float BoardMaxRelKn = 3.f;    // mehr Fahrt gegeneinander: die Leinen brechen oder die Haken rutschen

	bool IsPirate(const AAntilliaShip* S) { return S->ShipRole == TEXT("Pirate") || S->Nation == TEXT("PIR"); }
	bool IsTrader(const AAntilliaShip* S) { return S->ShipRole == TEXT("Trader"); }

	float MarineShare(const AAntilliaShip* S)
	{
		// Tatsaechlich an Bord (Schiffsbuch); die Klassenregel unten gilt nur, wenn nichts eingetragen ist
		if (S->Damage && S->Damage->Crew > 0 && S->Damage->Marines > 0) return FMath::Clamp((float)S->Damage->Marines / S->Damage->Crew, 0.f, 0.6f);
		if (IsPirate(S) || IsTrader(S)) return 0.f;
		if (S->GunCount >= 50) return 0.18f;  // Victory 1805: 146 Marines bei 821 Mann
		if (S->GunCount >= 28) return 0.14f;
		return 0.08f;
	}
	float Quality(const AAntilliaShip* S)
	{
		if (IsPirate(S)) return 1.3f;
		if (IsTrader(S)) return 0.6f;
		return 1.f;
	}
	int32 Swivels(const AAntilliaShip* S)
	{
		const FVector Size = S->GetHullSizeCm();
		float N = FMath::Clamp(Size.X / 100.f / 7.f, 2.f, 14.f);
		if (IsPirate(S)) N *= 1.5f;
		if (IsTrader(S)) N *= 0.5f;
		return FMath::Max(1, FMath::RoundToInt(N));
	}
	float MoraleFactor(float Morale) { return 0.35f + 0.65f * FMath::Clamp(Morale / 100.f, 0.f, 1.f); }

	/** Grobe Kampfkraft fuer die KI-Entscheidung (ohne Lage) */
	float RoughStrength(const AAntilliaShip* S, bool bAttack)
	{
		if (!S->Damage) return 1.f;
		const float Men = S->Damage->Crew * (bAttack ? (IsPirate(S) ? 0.9f : 0.75f) : 1.f);
		const float Mar = Men * MarineShare(S);
		const float Shock = FMath::Clamp(S->Damage->GrapeShock / FMath::Max(1, S->Damage->MaxCrew), 0.f, 0.5f);
		return ((Men - Mar) * Quality(S) + Mar * 1.4f) * MoraleFactor(S->Damage->Morale - Shock * 150.f) * S->Damage->GetDrillCombatFactor() * (bAttack ? 1.f : 1.25f);
	}

	struct FBoardBuf
	{
		TArray<FVector> V;
		TArray<int32> T;
		TArray<FVector2D> UV;
		TArray<FLinearColor> C;
		int32 Add(const FVector& P, const FLinearColor& Col) { V.Add(P); C.Add(Col); UV.Add(FVector2D(P.X * 0.01f, P.Z * 0.01f)); return V.Num() - 1; }
		void Quad(int32 A, int32 B, int32 Cc, int32 D) { T.Append({ A, B, Cc, A, Cc, D }); }
		void Tube(const FVector& A, const FVector& B, float R, const FLinearColor& Col, int32 Sides = 4)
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
		/** Brett von A nach B (Breite W, Dicke D) */
		void Plank(const FVector& A, const FVector& B, float W, float D, const FLinearColor& Col)
		{
			const FVector X = (B - A).GetSafeNormal();
			if (X.IsNearlyZero()) return;
			const FVector Y = FVector::CrossProduct(FVector::UpVector, X).GetSafeNormal() * W * 0.5f;
			const FVector Z = FVector::CrossProduct(X, Y).GetSafeNormal() * D * 0.5f;
			FVector Cn[8];
			for (int32 i = 0; i < 8; ++i) Cn[i] = ((i & 4) ? B : A) + ((i & 2) ? Y : -Y) + ((i & 1) ? Z : -Z);
			static const int32 F[6][4] = { {0,1,3,2}, {4,6,7,5}, {0,4,5,1}, {2,3,7,6}, {0,2,6,4}, {1,5,7,3} };
			for (int32 f = 0; f < 6; ++f) Quad(Add(Cn[F[f][0]], Col), Add(Cn[F[f][1]], Col), Add(Cn[F[f][2]], Col), Add(Cn[F[f][3]], Col));
		}
	};
}

float AAntilliaShip::BoardGapCm(const AAntilliaShip* O) const
{
	// Kiellinien als Strecken; Abstand der naechsten Punkte minus halbe Breiten = Luecke zwischen den Bordwaenden
	const FVector Ea = Collision->GetUnscaledBoxExtent(), Eb = O->Collision->GetUnscaledBoxExtent();
	const FVector A = GetActorLocation(), B = O->GetActorLocation();
	const FVector Fa = GetActorForwardVector().GetSafeNormal2D(), Fb = O->GetActorForwardVector().GetSafeNormal2D();
	FVector Pa, Pb;
	FMath::SegmentDistToSegmentSafe(FVector(A.X, A.Y, 0.f) - Fa * Ea.X * 0.85f, FVector(A.X, A.Y, 0.f) + Fa * Ea.X * 0.85f,
		FVector(B.X, B.Y, 0.f) - Fb * Eb.X * 0.85f, FVector(B.X, B.Y, 0.f) + Fb * Eb.X * 0.85f, Pa, Pb);
	return FMath::Max(0.f, (float)FVector::Dist(Pa, Pb) - Ea.Y - Eb.Y);
}

float AAntilliaShip::BoardRelKnots(const AAntilliaShip* O) const
{
	const FVector Va = GetActorForwardVector().GetSafeNormal2D() * SpeedKnots;
	const FVector Vb = O->GetActorForwardVector().GetSafeNormal2D() * O->SpeedKnots;
	return (float)(Va - Vb).Size();
}

const AAntilliaShip::FBoardingInfo* AAntilliaShip::GetBoardingInfo() const
{
	if (const AAntilliaShip* F = BoardFoe.Get()) return bBoardAttacker ? &Board : (F->bBoardAttacker ? &F->Board : nullptr);
	if (BoardResultTime > 0.f) return &Board;
	return nullptr;
}

void AAntilliaShip::StartBoarding(AAntilliaShip* Foe)
{
	if (!Foe || !Damage || !Foe->Damage || IsBoarding() || Foe->IsBoarding()) return;
	BoardFoe = Foe;
	bBoardAttacker = true;
	Foe->BoardFoe = this;
	Foe->bBoardAttacker = false;
	BoardResultTime = 0.f;
	Foe->BoardResultTime = 0.f;

	// Lage: auf welcher Seite des Angreifers liegt der Gegner, gleich- oder gegenlaeufig, wo laengs
	const FVector To = Foe->GetActorLocation() - GetActorLocation();
	BoardSide = FVector::DotProduct(To, GetActorRightVector()) >= 0.f ? 1.f : -1.f;
	bBoardFlip = FVector::DotProduct(GetActorForwardVector(), Foe->GetActorForwardVector()) < 0.f;
	const float MaxAlong = FMath::Max(Collision->GetUnscaledBoxExtent().X, Foe->Collision->GetUnscaledBoxExtent().X) * 0.35f;
	BoardAlong = FMath::Clamp((float)FVector::DotProduct(To, GetActorForwardVector()), -MaxAlong, MaxAlong);
	BoardSettled = 0.f;
	BoardAtkAcc = BoardDefAcc = 0.f;

	FBoardingInfo& B = Board;
	B = FBoardingInfo();
	B.AttackerName = ShipName.ToString();
	B.DefenderName = Foe->ShipName.ToString();
	B.bAttackerIsPlayer = IsPlayerControlled();
	B.bDefenderIsPlayer = Foe->IsPlayerControlled();
	// Enterkommando: Piraten schicken fast alle hinueber, ein Kriegsschiff behaelt Leute fuer Segel und Geschuetze
	B.AtkMen = B.AtkMen0 = Damage->Crew * (IsPirate(this) ? 0.9f : 0.75f);
	B.AtkMarines = B.AtkMen * MarineShare(this);
	B.DefMen = B.DefMen0 = (float)Foe->Damage->Crew;
	B.DefMarines = B.DefMen * MarineShare(Foe);
	B.AtkSwivels = Swivels(this);
	B.DefSwivels = Swivels(Foe);
	AtkQuality = Quality(this);
	DefQuality = Quality(Foe);
	// Bordhoehe: wer hoeher steht, schiesst und springt hinab (ein Linienschiff ist schwer zu entern)
	const float Dh = (Foe->GetDeckHeightCm() - GetDeckHeightCm()) / 100.f;
	DefHeight = 1.25f * FMath::Clamp(1.f + 0.07f * Dh, 0.8f, 1.6f); // Enternetze, Barrikaden, man verteidigt das eigene Deck
	AtkHeight = FMath::Clamp(1.f - 0.07f * Dh, 0.8f, 1.6f);
	// Kartaetschen der letzten Minuten: Erschuetterung
	for (AAntilliaShip* S : { this, Foe })
	{
		const float Shock = FMath::Clamp(S->Damage->GrapeShock / FMath::Max(1, S->Damage->MaxCrew), 0.f, 0.5f);
		if (Shock > 0.f) S->Damage->Morale = FMath::Max(5.f, S->Damage->Morale - Shock * 150.f);
	}
	B.Phase = 0;
	B.PhaseText = TEXT("Enterhaken geworfen: die Schiffe werden laengsseits geholt");
	if (bTowing) SetTowing(false, TEXT("Entergefecht"));
	if (Foe->bTowing) Foe->SetTowing(false, TEXT("Entergefecht"));
	UE_LOG(LogTemp, Display, TEXT("[Entern] %s entert %s: %.0f Enterer (%.0f Marinesoldaten, %d Drehbassen) gegen %.0f Verteidiger (%.0f Marinesoldaten, %d Drehbassen), Moral %.0f/%.0f, Kartaetschen-Verluste %.0f/%.0f, Abstand %.0f m, %.1f kn"),
		*B.AttackerName, *B.DefenderName, B.AtkMen, B.AtkMarines, B.AtkSwivels, B.DefMen, B.DefMarines, B.DefSwivels, Damage->Morale, Foe->Damage->Morale,
		Damage->GrapeShock, Foe->Damage->GrapeShock, BoardGapCm(Foe) / 100.f, BoardRelKnots(Foe));
	if (GEngine && (B.bAttackerIsPlayer || B.bDefenderIsPlayer))
		GEngine->AddOnScreenDebugMessage(23, 6.f, FColor(240, 210, 120), B.bAttackerIsPlayer
			? FString::Printf(TEXT("Enterhaken hinueber! Die %s wird laengsseits geholt."), *B.DefenderName)
			: FString::Printf(TEXT("Die %s wirft Enterhaken: Alle Mann auf Deck, Enterer abwehren!"), *B.AttackerName));
}

void AAntilliaShip::EndBoarding(int32 Outcome)
{
	// Outcome: 0 abgebrochen, 1 Gegner ergibt sich, 2 Enterer zurueckgeschlagen, 3 Leinen gekappt
	AAntilliaShip* Foe = BoardFoe.Get();
	FBoardingInfo& B = Board;
	B.Phase = 2;
	static const TCHAR* What[] = { TEXT("Entergefecht abgebrochen"), TEXT("ergibt sich"), TEXT("Enterer zurueckgeschlagen"), TEXT("Enterleinen gekappt") };
	if (Outcome == 1) B.Result = FString::Printf(TEXT("Die %s streicht die Flagge: genommen!"), *B.DefenderName);
	else if (Outcome == 2) B.Result = FString::Printf(TEXT("Die Enterer der %s werden zurueckgeschlagen."), *B.AttackerName);
	else if (Outcome == 3) B.Result = FString::Printf(TEXT("Die %s kappt die Enterleinen und kommt frei."), *B.DefenderName);
	else B.Result = What[0];
	B.PhaseText = B.Result;
	UE_LOG(LogTemp, Display, TEXT("[Entern] Ende nach %.0f s: %s (Verluste %s %d, %s %d; Moral %.0f/%.0f)"), B.Time, *B.Result,
		*B.AttackerName, B.AtkLoss, *B.DefenderName, B.DefLoss, B.AtkMorale, B.DefMorale);

	BoardResultTime = 10.f;
	BoardCooldown = 120.f;
	// Ein ueberstandenes Entergefecht schult beide Mannschaften
	if (Damage) Damage->AddDrill(3.f);
	if (Foe && Foe->Damage) Foe->Damage->AddDrill(2.f);
	if (Foe)
	{
		Foe->Board = B; // der Verteidiger zeigt das Ergebnis selbst noch an
		Foe->BoardResultTime = 10.f;
		Foe->BoardCooldown = 120.f;
		Foe->BoardFoe = nullptr;
		if (Outcome == 1 && Foe->Damage)
		{
			Foe->Damage->Morale = 0.f;
			Foe->Damage->bStruck = true;
			Foe->Damage->OnStruck.Broadcast(Foe);
			if (IsPlayerSide()) BoardPrizeTimer = 4.f; // Prisenbesatzung uebersetzen, dann nimmt der Spieler die Prise
			else if (Foe->bPlayerFleet && !Foe->IsPlayerControlled())
			{
				// Ein Begleiter faellt Piraten in die Haende: er verlaesst die Flotte und wird fortgesegelt
				Foe->bPlayerFleet = false;
				Foe->SetLifeSpan(12.f);
			}
		}
		if (Outcome == 2 && Damage) Damage->Morale = FMath::Max(5.f, Damage->Morale - 15.f);
		if (GEngine && (B.bAttackerIsPlayer || B.bDefenderIsPlayer || IsPlayerSide() || Foe->IsPlayerSide()))
			GEngine->AddOnScreenDebugMessage(23, 8.f, FColor(240, 210, 120), B.Result);
	}
	BoardResultFoe = Foe;
	BoardFoe = nullptr;
}

void AAntilliaShip::UpdateBoarding(float Dt)
{
	BoardCooldown = FMath::Max(0.f, BoardCooldown - Dt);
	if (BoardResultTime > 0.f) BoardResultTime = FMath::Max(0.f, BoardResultTime - Dt);
	BoardingTest(Dt);

	// Gewonnene Prise des Spielers uebernehmen (Beute, Prisenbesatzung)
	if (BoardPrizeTimer >= 0.f)
	{
		BoardPrizeTimer -= Dt;
		if (BoardPrizeTimer < 0.f)
		{
			AAntilliaShip* Prize = BoardResultFoe.Get();
			APlayerController* PC = GetWorld()->GetFirstPlayerController();
			AAntilliaShip* Flag = PC ? Cast<AAntilliaShip>(PC->GetPawn()) : nullptr;
			if (Prize && Flag) Flag->TakePrize(Prize);
		}
	}

	// Ziel fuer B und Hinweis (nur Spieler)
	BoardCandidate = nullptr;
	if (IsPlayerControlled() && !IsBoarding() && Damage && !Damage->IsOutOfAction())
	{
		BoardHint.Reset();
		AAntilliaShip* Best = nullptr;
		float BestGap = 30000.f;
		for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
		{
			AAntilliaShip* O = *It;
			if (O == this || !O->Damage || O->Damage->IsOutOfAction() || O->IsBoarding() || !UAntilliaCareer::AreHostile(this, O)) continue;
			const float G = BoardGapCm(O);
			if (G < BestGap) { BestGap = G; Best = O; }
		}
		if (Best)
		{
			const float Rel = BoardRelKnots(Best);
			if (BestGap > BoardRangeCm) BoardHint = FString::Printf(TEXT("Entern: %s ist %.0f m entfernt - naeher heran (unter 40 m)"), *Best->ShipName.ToString(), BestGap / 100.f);
			else if (Rel > BoardMaxRelKn) BoardHint = FString::Printf(TEXT("Entern: zu viel Fahrt gegen die %s (%.1f kn, hoechstens 3) - Segel kuerzen, Kurs angleichen"), *Best->ShipName.ToString(), Rel);
			else if (BoardCooldown > 0.f) BoardHint = FString::Printf(TEXT("Entern: die Leute sammeln sich noch (%.0f s)"), BoardCooldown);
			else
			{
				BoardCandidate = Best;
				BoardHint = FString::Printf(TEXT("B: Enterhaken werfen - %s, %.0f m, %.1f kn gegeneinander"), *Best->ShipName.ToString(), BestGap / 100.f, Rel);
			}
		}
	}

	// KI: entern, wenn laengsseits und es sich lohnt
	if (!IsPlayerControlled() && !bPlayerFleet && bAIControl && !IsBoarding() && BoardCooldown <= 0.f && Damage && !Damage->IsOutOfAction())
	{
		BoardAICheck -= Dt;
		if (BoardAICheck <= 0.f)
		{
			BoardAICheck = 1.f;
			for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
			{
				AAntilliaShip* O = *It;
				if (O == this || !O->Damage || O->Damage->IsOutOfAction() || O->IsBoarding() || !UAntilliaCareer::AreHostile(this, O)) continue;
				if (BoardGapCm(O) > BoardRangeCm || BoardRelKnots(O) > BoardMaxRelKn) continue;
				const float Ratio = RoughStrength(this, true) / FMath::Max(1.f, RoughStrength(O, false));
				float Need = IsPirate(this) ? 0.9f : 2.f;
				if (O->Damage->GetHullFraction() < 0.45f || O->Damage->Morale < 40.f) Need *= 0.7f;
				if (Ratio >= Need) { StartBoarding(O); break; }
			}
		}
	}

	AAntilliaShip* Foe = BoardFoe.Get();
	if (!Foe || !bBoardAttacker)
	{
		UpdateBoardMesh(Dt);
		return;
	}
	if (!Damage || !Foe->Damage || Damage->bSinking || Foe->Damage->bSinking || Damage->bExploded || Foe->Damage->bExploded || Damage->bStruck || Foe->Damage->bStruck)
	{
		EndBoarding(0);
		UpdateBoardMesh(Dt);
		return;
	}

	FBoardingInfo& B = Board;
	B.Time += Dt;
	B.bAttackerIsPlayer = IsPlayerControlled();
	B.bDefenderIsPlayer = Foe->IsPlayerControlled();
	// Enterer und Verteidiger koennen nicht mehr sein als die Mannschaft (Kanonen- und Kartaetschentreffer zaehlen weiter)
	B.AtkMen = FMath::Min(B.AtkMen, (float)Damage->Crew);
	B.DefMen = FMath::Min(B.DefMen, (float)Foe->Damage->Crew);
	B.AtkMarines = FMath::Min(B.AtkMarines, B.AtkMen);
	B.DefMarines = FMath::Min(B.DefMarines, B.DefMen);
	B.AtkMorale = Damage->Morale;
	B.DefMorale = Foe->Damage->Morale;
	B.AtkPower = ((B.AtkMen - B.AtkMarines) * AtkQuality + B.AtkMarines * 1.4f) * MoraleFactor(B.AtkMorale) * AtkHeight * Damage->GetDrillCombatFactor();
	B.DefPower = ((B.DefMen - B.DefMarines) * DefQuality + B.DefMarines * 1.4f) * MoraleFactor(B.DefMorale) * DefHeight * Foe->Damage->GetDrillCombatFactor();

	// Verluste je Sekunde
	float ToDef = 0.f, ToAtk = 0.f;
	if (B.Phase == 0)
	{
		// Feuergefecht ueber die Reling: Marinesoldaten zielen, Drehbassen mit Schrot, ein Teil der Seeleute mit Musketen
		ToDef = B.AtkMarines * 0.010f + (B.AtkMen - B.AtkMarines) * 0.0015f + B.AtkSwivels * 0.05f;
		ToAtk = B.DefMarines * 0.010f + (B.DefMen - B.DefMarines) * 0.0015f + B.DefSwivels * 0.05f;
		// Verteidiger versuchen die Leinen zu kappen, solange die Schiffe noch nicht fest liegen
		const float CutChance = Dt * 0.025f * FMath::Clamp(B.DefPower / FMath::Max(1.f, B.AtkPower), 0.2f, 2.f);
		if (BoardSettled < 0.5f && B.Time > 3.f && FMath::FRand() < CutChance) { EndBoarding(3); UpdateBoardMesh(Dt); return; }
		if (BoardSettled >= 1.f || B.Time > 25.f)
		{
			B.Phase = 1;
			B.PhaseText = TEXT("Enterer stuermen hinueber: Nahkampf an Deck");
			UE_LOG(LogTemp, Display, TEXT("[Entern] %.0f s: Nahkampf beginnt, %.0f Enterer gegen %.0f Verteidiger, Kampfkraft %.0f : %.0f"), B.Time, B.AtkMen, B.DefMen, B.AtkPower, B.DefPower);
		}
	}
	else
	{
		constexpr float K = 0.006f; // ein ausgeglichener Nahkampf dauert so einige Minuten
		ToDef = K * B.AtkPower + B.AtkSwivels * 0.015f;
		ToAtk = K * B.DefPower + B.DefSwivels * 0.015f;
		const float R = B.AtkPower / FMath::Max(1.f, B.DefPower);
		B.PhaseText = R > 1.6f ? TEXT("Nahkampf: die Enterer draengen die Verteidiger zurueck")
			: (R < 0.6f ? TEXT("Nahkampf: die Verteidiger werfen die Enterer zurueck") : TEXT("Nahkampf an Deck: Mann gegen Mann"));
		// Moral: wer unterlegen ist, verliert den Mut; wer vorankommt, schoepft welchen
		Damage->Morale = FMath::Clamp(Damage->Morale - Dt * 1.2f * FMath::Clamp(1.f / FMath::Max(R, 0.01f) - 1.f, 0.f, 3.f) + Dt * 0.5f * FMath::Clamp(R - 1.f, 0.f, 2.f), 0.f, 100.f);
		Foe->Damage->Morale = FMath::Clamp(Foe->Damage->Morale - Dt * 1.2f * FMath::Clamp(R - 1.f, 0.f, 3.f) + Dt * 0.5f * FMath::Clamp(1.f / FMath::Max(R, 0.01f) - 1.f, 0.f, 2.f), 0.f, 100.f);
	}
	BoardDefAcc += ToDef * Dt * FMath::FRandRange(0.6f, 1.4f);
	BoardAtkAcc += ToAtk * Dt * FMath::FRandRange(0.6f, 1.4f);
	auto Apply = [](float& Acc, float& Men, float& Marines, int32& Loss, UAntilliaShipDamage* D)
	{
		const int32 N = FMath::Min(FMath::FloorToInt(Acc), FMath::CeilToInt(Men));
		if (N <= 0) return;
		Acc -= N;
		const float MarFrac = Men > 0.f ? Marines / Men : 0.f;
		Men = FMath::Max(0.f, Men - N);
		Marines = FMath::Max(0.f, Marines - N * MarFrac);
		Loss += N;
		D->Casualty(N);
	};
	Apply(BoardDefAcc, B.DefMen, B.DefMarines, B.DefLoss, Foe->Damage);
	Apply(BoardAtkAcc, B.AtkMen, B.AtkMarines, B.AtkLoss, Damage);
	B.AtkMorale = Damage->Morale;
	B.DefMorale = Foe->Damage->Morale;

	// Ausgang
	if (B.Phase == 1)
	{
		const float R = B.AtkPower / FMath::Max(1.f, B.DefPower);
		if (B.DefMorale < 15.f || B.DefMen < B.DefMen0 * 0.12f || R > 5.f) { EndBoarding(1); UpdateBoardMesh(Dt); return; }
		if (B.AtkMorale < 25.f || B.AtkMen < B.AtkMen0 * 0.25f || (R < 0.33f && B.Time > 40.f)) { EndBoarding(2); UpdateBoardMesh(Dt); return; }
	}

	// Musketen und Drehbassen: kleine Blitze und Pulverdampf an beiden Relingen, im Nahkampf auch mitten an Deck
	if (UAntilliaBattleFX* FX = GetWorld()->GetSubsystem<UAntilliaBattleFX>())
	{
		auto Shots = [&](AAntilliaShip* From, AAntilliaShip* To, float Shooters, int32 Sw, bool bOnFoeDeck)
		{
			const float Rate = FMath::Min(14.f, Shooters * (B.Phase == 0 ? 0.08f : 0.04f) + Sw * 0.12f);
			int32 N = FMath::FloorToInt(Rate * Dt) + (FMath::FRand() < FMath::Frac(Rate * Dt) ? 1 : 0);
			const FVector Ext = From->Collision->GetUnscaledBoxExtent();
			const FVector Fw = From->GetActorForwardVector(), Rt = From->GetActorRightVector();
			const float SideToFoe = FVector::DotProduct(To->GetActorLocation() - From->GetActorLocation(), Rt) >= 0.f ? 1.f : -1.f;
			for (int32 i = 0; i < N; ++i)
			{
				const bool bSw = FMath::FRand() < Sw * 0.12f / FMath::Max(Rate, 0.01f);
				AAntilliaShip* Deck = bOnFoeDeck && FMath::FRand() < 0.5f ? To : From;
				const FVector DExt = Deck->Collision->GetUnscaledBoxExtent();
				const float SideD = Deck == From ? SideToFoe : -SideToFoe;
				const FVector Rd = Deck->GetActorRightVector(), Fd = Deck->GetActorForwardVector();
				const float Across = Deck == From ? 0.85f : FMath::FRandRange(-0.3f, 0.8f);
				const FVector P = Deck->GetActorLocation() + Fd * FMath::FRandRange(-0.6f, 0.6f) * DExt.X + Rd * SideD * DExt.Y * Across
					+ FVector(0.f, 0.f, Deck->GetDeckHeightCm() + FMath::FRandRange(110.f, 150.f));
				FVector Dir = (To->GetActorLocation() + FVector(0.f, 0.f, To->GetDeckHeightCm() + 100.f) - P).GetSafeNormal2D();
				if (Deck == To) Dir = (-Rd * SideD + Fd * FMath::FRandRange(-0.8f, 0.8f)).GetSafeNormal2D();
				Dir = (Dir + FMath::VRand() * 0.2f + FVector(0.f, 0.f, -0.05f)).GetSafeNormal();
				FX->AddMusket(P, Dir, bSw && Deck == From);
				if (Deck == To && FMath::FRand() < 0.35f)
					if (UAntilliaAudio* Au = GetWorld()->GetSubsystem<UAntilliaAudio>()) Au->PlayClash(P); // Klingen im Handgemenge
			}
			(void)Ext; (void)Fw;
		};
		Shots(this, Foe, B.AtkMarines + (B.AtkMen - B.AtkMarines) * 0.25f, B.AtkSwivels, B.Phase == 1);
		Shots(Foe, this, B.DefMarines + (B.DefMen - B.DefMarines) * 0.25f, B.DefSwivels, false);
	}

	// Protokoll
	static float LogT = 0.f;
	LogT += Dt;
	if (LogT > 10.f)
	{
		LogT = 0.f;
		UE_LOG(LogTemp, Display, TEXT("[Entern] %.0f s %s: Enterer %.0f/%.0f (Marines %.0f, Moral %.0f, Verluste %d) gegen %.0f/%.0f (Marines %.0f, Moral %.0f, Verluste %d), Kraft %.0f : %.0f, Abstand %.1f m"),
			B.Time, *B.PhaseText, B.AtkMen, B.AtkMen0, B.AtkMarines, B.AtkMorale, B.AtkLoss, B.DefMen, B.DefMen0, B.DefMarines, B.DefMorale, B.DefLoss, B.AtkPower, B.DefPower, BoardGapCm(Foe) / 100.f);
	}
	UpdateBoardMesh(Dt);
}

void AAntilliaShip::ApplyBoardLock(float Dt)
{
	// Verteidiger: wird an den Enterleinen herangeholt und liegt dann vertaeut laengsseits des Angreifers
	AAntilliaShip* A = BoardFoe.Get();
	if (!A || bBoardAttacker) return;
	const FVector Fa = A->GetActorForwardVector().GetSafeNormal2D(), Ra = A->GetActorRightVector().GetSafeNormal2D();
	const float TargetYaw0 = (float)Fa.Rotation().Yaw + (A->bBoardFlip ? 180.f : 0.f);
	const float Skew = FMath::Abs(FMath::Sin(FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees((float)GetActorRotation().Yaw, TargetYaw0))));
	// Fender und Raum zwischen den Bordwaenden (Rusten, Barkhoelzer); solange er noch schraeg liegt, mehr Abstand, sonst schwingt das Heck in den Angreifer
	const float Off = A->Collision->GetUnscaledBoxExtent().Y + Collision->GetUnscaledBoxExtent().Y + 180.f + Skew * Collision->GetUnscaledBoxExtent().X;
	FVector Target = A->GetActorLocation() + Ra * A->BoardSide * Off + Fa * A->BoardAlong;
	Target.Z = GetActorLocation().Z;
	const float TargetYaw = (float)Fa.Rotation().Yaw + (A->bBoardFlip ? 180.f : 0.f);
	const FVector Here = GetActorLocation();
	const FVector Delta = Target - Here;
	const float Dist = (float)Delta.Size2D();
	// Ziehen mit hoechstens ~1 m/s (Leute an den Leinen), dann fest
	const float Step = FMath::Min(Dist, 100.f * Dt + Dist * (1.f - FMath::Exp(-Dt * 0.15f)));
	SetActorLocation(Dist > 1.f ? Here + Delta.GetSafeNormal2D() * Step : Target, false);
	FRotator R = GetActorRotation();
	R.Yaw = FMath::FixedTurn((float)R.Yaw, TargetYaw, 6.f * Dt);
	SetActorRotation(R);
	SpeedKnots = A->SpeedKnots;
	A->BoardSettled = (Dist < 60.f && FMath::Abs(FMath::FindDeltaAngleDegrees((float)R.Yaw, TargetYaw)) < 2.f) ? 1.f : FMath::Clamp(1.f - Dist / 3000.f, 0.f, 0.99f);
}

void AAntilliaShip::UpdateBoardMesh(float Dt)
{
	// Enterleinen (vom Angreifer zum Verteidiger, leicht durchhaengend) und im Nahkampf zwei Enterbruecken
	AAntilliaShip* Foe = BoardFoe.Get();
	const bool bShow = Foe && bBoardAttacker;
	if (!bShow)
	{
		if (BoardMesh && BoardMesh->IsVisible()) { BoardMesh->ClearAllMeshSections(); BoardMesh->SetVisibility(false); }
		return;
	}
	BoardMeshTimer -= Dt;
	if (BoardMeshTimer > 0.f && BoardMesh && BoardMesh->IsVisible()) return;
	BoardMeshTimer = 0.05f;
	if (!BoardMesh)
	{
		BoardMesh = NewObject<UProceduralMeshComponent>(this, TEXT("BoardLines"));
		BoardMesh->SetupAttachment(RootComponent);
		BoardMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BoardMesh->SetCastShadow(false);
		BoardMesh->SetAbsolute(false, false, true);
		BoardMesh->RegisterComponent();
	}
	BoardMesh->SetVisibility(true);

	FBoardBuf Bu;
	const FLinearColor Rope(0.09f, 0.07f, 0.045f, 0.9f), Iron(0.03f, 0.03f, 0.03f, 0.7f), Wood(0.33f, 0.24f, 0.14f, 0.8f);
	const FTransform Inv = GetActorTransform();
	auto L = [&](const FVector& W) { return Inv.InverseTransformPosition(W); };
	const FVector ExA = Collision->GetUnscaledBoxExtent(), ExB = Foe->Collision->GetUnscaledBoxExtent();
	const FVector Fa = GetActorForwardVector(), Ra = GetActorRightVector(), Fb = Foe->GetActorForwardVector(), Rb = Foe->GetActorRightVector();
	const float SideA = FVector::DotProduct(Foe->GetActorLocation() - GetActorLocation(), Ra) >= 0.f ? 1.f : -1.f;
	const float SideB = FVector::DotProduct(GetActorLocation() - Foe->GetActorLocation(), Rb) >= 0.f ? 1.f : -1.f;
	const float ZA = GetDeckHeightCm() + 90.f, ZB = Foe->GetDeckHeightCm() + 90.f;
	const float Half = FMath::Min(ExA.X, ExB.X) * 0.6f;
	const int32 NL = FMath::Clamp(FMath::RoundToInt(Half * 2.f / 600.f), 4, 10);
	for (int32 i = 0; i < NL; ++i)
	{
		const float U = (NL == 1) ? 0.f : (i / (float)(NL - 1) * 2.f - 1.f);
		// gemeinsamer Laengspunkt (Mitte zwischen den Schiffen), damit die Leinen quer laufen
		const FVector Mid = (GetActorLocation() + Foe->GetActorLocation()) * 0.5f + Fa * (U * Half + FMath::Sin(i * 2.3f) * 120.f);
		const FVector PA = GetActorLocation() + Fa * FVector::DotProduct(Mid - GetActorLocation(), Fa) + Ra * SideA * ExA.Y * 0.95f + FVector(0.f, 0.f, ZA);
		const FVector PB = Foe->GetActorLocation() + Fb * FVector::DotProduct(Mid - Foe->GetActorLocation(), Fb) + Rb * SideB * ExB.Y * 0.95f + FVector(0.f, 0.f, ZB + FMath::Sin(i * 1.7f) * 30.f);
		const float Len = (float)FVector::Dist(PA, PB);
		const float Sag = FMath::Clamp(Len * 0.06f, 10.f, 140.f) * (Board.Phase == 0 ? 0.4f : 1.f);
		FVector Prev = PA;
		for (int32 s = 1; s <= 6; ++s)
		{
			const float T = s / 6.f;
			const FVector P = FMath::Lerp(PA, PB, T) - FVector(0.f, 0.f, Sag * 4.f * T * (1.f - T));
			Bu.Tube(L(Prev), L(P), 2.2f, Rope, 4);
			Prev = P;
		}
		// Enterhaken: Schaft und zwei Haken an der Reling des Verteidigers
		Bu.Tube(L(PB), L(PB + FVector(0.f, 0.f, -45.f)), 2.5f, Iron, 4);
		Bu.Tube(L(PB + FVector(0.f, 0.f, -45.f)), L(PB + Rb * SideB * -18.f + FVector(0.f, 0.f, -25.f)), 2.f, Iron, 4);
		Bu.Tube(L(PB + FVector(0.f, 0.f, -45.f)), L(PB + Rb * SideB * 18.f + FVector(0.f, 0.f, -25.f)), 2.f, Iron, 4);
	}
	if (Board.Phase >= 1)
	{
		for (int32 k = -1; k <= 1; k += 2)
		{
			const FVector Mid = (GetActorLocation() + Foe->GetActorLocation()) * 0.5f + Fa * k * Half * 0.35f;
			const FVector PA = GetActorLocation() + Fa * FVector::DotProduct(Mid - GetActorLocation(), Fa) + Ra * SideA * ExA.Y * 0.8f + FVector(0.f, 0.f, ZA - 50.f);
			const FVector PB = Foe->GetActorLocation() + Fb * FVector::DotProduct(Mid - Foe->GetActorLocation(), Fb) + Rb * SideB * ExB.Y * 0.8f + FVector(0.f, 0.f, ZB - 50.f);
			Bu.Plank(L(PA), L(PB), 55.f, 8.f, Wood);
		}
	}
	TArray<FVector> N;
	TArray<FProcMeshTangent> Tan;
	AntilliaCalcTangents(Bu.V, Bu.T, Bu.UV, N, Tan);
	BoardMesh->CreateMeshSection_LinearColor(0, Bu.V, Bu.T, N, Bu.UV, Bu.C, Tan, false);
	if (Generator && Generator->WoodMaterial) BoardMesh->SetMaterial(0, Generator->WoodMaterial);
}

bool AAntilliaShip::BoardingApproach(const TArray<AAntilliaShip*>& Enemies, float& OutYaw, ESailSetting& OutSails, FString& OutState)
{
	if (BoardCooldown > 0.f || !Damage || IsBoarding()) { BoardAim = nullptr; return false; }
	const FVector Me = GetActorLocation();
	// Ziel waehlen (ab 1,5 km): nah, schwach und lohnend; eines, das ein Verbuendeter schon anlaeuft, nur wenn nichts anderes geht
	AAntilliaShip* E = nullptr;
	float Ratio = 0.f, BestScore = TNumericLimits<float>::Max();
	const bool bPirate = IsPirate(this);
	const float MyStr = RoughStrength(this, true);
	for (AAntilliaShip* O : Enemies)
	{
		if (!O || O->IsBoarding() || !O->Damage) continue;
		const float D = (float)FVector::Dist2D(O->GetActorLocation(), Me);
		if (D > 150000.f) continue;
		const float R = MyStr / FMath::Max(1.f, RoughStrength(O, false));
		float Need = bPirate ? 0.9f : 2.f;
		if (O->Damage->GetHullFraction() < 0.45f || O->Damage->Morale < 40.f) Need *= 0.7f;
		if (R < Need) continue;
		int32 Claimed = 0;
		for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
			if (*It != this && It->Team == Team && It->BoardAim.Get() == O && It->Damage && !It->Damage->bStruck) ++Claimed;
		const float Score = D + 45000.f * Claimed - 12000.f * FMath::Clamp(R / Need - 1.f, 0.f, 2.f) - (bPirate ? FMath::Min(O->GetHoldCapacity(), 300) * 40.f : 0.f);
		if (Score < BestScore) { BestScore = Score; E = O; Ratio = R; }
	}
	BoardAim = E;
	if (!E) return false;

	// Zielpunkt laengsseits auf der uns zugewandten Seite, etwas voraus (dort ist er gleich)
	const FVector Fe = E->GetActorForwardVector().GetSafeNormal2D(), Re = E->GetActorRightVector().GetSafeNormal2D();
	const float Side = FVector::DotProduct(Me - E->GetActorLocation(), Re) >= 0.f ? 1.f : -1.f;
	const float Off = E->Collision->GetUnscaledBoxExtent().Y + Collision->GetUnscaledBoxExtent().Y + 1500.f;
	const FVector P = E->GetActorLocation() + Re * Side * Off + Fe * E->SpeedKnots * KnToCm * 6.f;
	const FVector ToP = P - Me;
	const float DistP = (float)ToP.Size2D();
	const float EYaw = (float)Fe.Rotation().Yaw;
	float BearP = (float)ToP.Rotation().Yaw;
	// noch weit (ueber 80 m): den Abfangpunkt ansteuern, nicht sein Heck
	if (DistP > 8000.f && E->SpeedKnots > 1.f) { float Iy = 0.f, Is = 0.f; if (InterceptCourse(E, Iy, Is)) BearP = Iy + FMath::FindDeltaAngleDegrees(Iy, BearP) * FMath::Clamp(1.f - (DistP - 8000.f) / 30000.f, 0.f, 0.7f); }
	// weit weg: auf den Punkt zu; nah: auf seinen Kurs eindrehen und langsam seitlich heran
	const float Blend = FMath::Clamp((DistP - 2000.f) / 12000.f, 0.f, 1.f);
	const float Close = FMath::Clamp(FMath::FindDeltaAngleDegrees(EYaw, (float)(E->GetActorLocation() - Me).Rotation().Yaw), -12.f, 12.f);
	OutYaw = Blend > 0.f ? EYaw + FMath::FindDeltaAngleDegrees(EYaw, BearP) * Blend + Close * (1.f - Blend) : EYaw + Close;
	const float Gap = BoardGapCm(E);
	const float Ahead = (float)FVector::DotProduct(Me - E->GetActorLocation(), Fe); // wir liegen vor ihm (+)
	if (Gap < 15000.f)
	{
		// Fahrt angleichen: wer vorausschiesst, kuerzt Segel; wer zurueckfaellt, setzt mehr
		// Erst kurz vor dem Ziel Segel bergen: liegt der Gegner still, kroch der Pirat sonst 150 m mit 1,5 kn heran
		if (Ahead > 1500.f && Gap < 6000.f) OutSails = ESailSetting::Furled;
		else if (Gap < 5000.f && SpeedKnots > E->SpeedKnots + 2.5f) OutSails = ESailSetting::Furled;
		else if (Ahead < -2500.f && Gap > 3000.f) OutSails = ESailSetting::Full;
		else OutSails = ESailSetting::Battle;
	}
	else OutSails = ESailSetting::Full;
	OutState = FString::Printf(TEXT("geht laengsseits der %s zum Entern (%.0f m, Kraft %.1f : 1)"), *E->ShipName.ToString(), Gap / 100.f, Ratio);
	return true;
}

void AAntilliaShip::BoardingTest(float Dt)
{
	// Test -AntilliaBoardTest=player|ai (mit -AntilliaPirateNear): nach 8 s liegt der Pirat 25 m laengsseits auf
	// gleichem Kurs. "player": der Spieler wirft nach 10 s die Enterhaken. "ai": der Pirat entscheidet selbst.
	static FString Mode;
	static const bool bTest = FParse::Value(FCommandLine::Get(), TEXT("AntilliaBoardTest="), Mode);
	BeatTest(Dt);
	if (!bTest || Mode == TEXT("windward") || Mode == TEXT("chase") || Mode == TEXT("flee") || !IsPlayerControlled() || BoardTestStep >= 3) return;
	BoardTestTimer += Dt;
	if (BoardTestStep == 0 && BoardTestTimer > 8.f)
	{
		for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
		{
			AAntilliaShip* O = *It;
			if (O->ShipRole != TEXT("Pirate")) continue;
			const float Off = Collision->GetUnscaledBoxExtent().Y + O->Collision->GetUnscaledBoxExtent().Y + 2500.f;
			O->SetActorLocation(GetActorLocation() + GetActorRightVector() * Off, false);
			O->SetActorRotation(FRotator(0.f, GetActorRotation().Yaw, 0.f));
			O->SpeedKnots = SpeedKnots;
			if (Mode != TEXT("ai")) O->BoardCooldown = 60.f; // der Spieler wirft zuerst
			if (Mode == TEXT("even") && Damage && O->Damage) { Damage->MaxCrew = Damage->Crew = FMath::RoundToInt(O->Damage->Crew * 2.6f); } // ausgeglichenes Gefecht
			UE_LOG(LogTemp, Display, TEXT("[Entern] Test (%s): Pirat %s (%s, %d Mann, %d Kanonen) laengsseits der %s (%d Mann, %d Kanonen), Abstand %.0f m"),
				*Mode, *O->ShipName.ToString(), *O->ShipClass.ToString(), O->Damage ? O->Damage->Crew : 0, O->GunCount, *ShipName.ToString(), Damage ? Damage->Crew : 0, GunCount, BoardGapCm(O) / 100.f);
			BoardTestStep = 1;
			break;
		}
	}
	else if (BoardTestStep == 1 && BoardTestTimer > 10.f)
	{
		BoardTestStep = 2;
		if (Mode != TEXT("ai"))
		{
			UE_LOG(LogTemp, Display, TEXT("[Entern] Test: Hinweis \"%s\""), *BoardHint);
			if (AAntilliaShip* C = BoardCandidate.Get()) StartBoarding(C);
		}
	}
	else if (BoardTestStep == 2 && BoardTestTimer > 400.f) BoardTestStep = 3;
}
