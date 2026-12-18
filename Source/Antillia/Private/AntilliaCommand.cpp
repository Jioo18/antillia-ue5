// Flottenkommando im Gefecht wie in der ersten Spielversion (battle.js):
// - Schiffe waehlen: Linksklick, Rahmen ziehen, Ziffern 1-6, Karten unten; Umschalt fuegt hinzu
// - Schlachtlinie: Begleiter folgen dem Flaggschiff (Kiel- oder Dwarslinie, Abstand, Wenden in Folge/gleichzeitig), einzeln geloest und wieder eingereiht
// - Rechtsklick: auf einen Gegner = Angriff, auf ein eigenes Schiff = Kiellinie dahinter, aufs Meer = Wegpunkt
// - Befehlsleiste: Munition, Segel, Alle waehlen, Kiellinie, Frei angreifen (KI), Feuer halten, Entern
// - Detailtafel fuer das gewaehlte oder angeklickte Schiff (auch Gegner, mit Seltenheit), Wind und Zeit oben, Rueckzug
// - freie Kamera: WASD/Pfeile verschieben, Q/E drehen, rechte oder mittlere Maustaste ziehen, Rad zoomt, F folgt
// Darunter bleiben Linienlogik, Geschuetzwesen und Schadensmodell wie bisher.

#include "AntilliaShip.h"
#include "AntilliaHUD.h"
#include "AntilliaBattle.h"
#include "AntilliaShipDamage.h"
#include "AntilliaGunnery.h"
#include "AntilliaCareer.h"
#include "AntilliaEconomy.h"
#include "AntilliaUpgrades.h"
#include "AntilliaWindSubsystem.h"
#include "AntilliaTimeOfDay.h"
#include "AntilliaWorldTerrain.h"
#include "AntilliaTypes.h"
#include "AntilliaSave.h"
#include "CanvasItem.h"
#include "RenderUtils.h"
#include "Engine/Canvas.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"

namespace
{
	const FLinearColor BcPanel(0.047f, 0.086f, 0.10f, 0.86f);
	const FLinearColor BcLine(0.10f, 0.055f, 0.02f, 0.45f);
	const FLinearColor BcInk(0.012f, 0.007f, 0.003f, 1.f);
	const FLinearColor BcDim(0.07f, 0.042f, 0.018f, 1.f);
	const FLinearColor BcGold(0.30f, 0.15f, 0.01f, 1.f);
	const FLinearColor BcAcc(0.247f, 0.816f, 0.722f, 1.f);
	const FLinearColor BcFoe(0.95f, 0.42f, 0.36f, 1.f);
	const FLinearColor BcHull(0.86f, 0.40f, 0.33f, 1.f), BcSail(0.88f, 0.85f, 0.74f, 1.f), BcCrew(0.42f, 0.70f, 0.92f, 1.f),
		BcMorale(0.93f, 0.76f, 0.36f, 1.f), BcWater(0.32f, 0.52f, 0.95f, 1.f), BcReload(0.40f, 0.86f, 0.70f, 1.f);

	bool BcAlive(const AAntilliaShip* S) { return S && S->Damage && !S->Damage->bSinking && !S->Damage->bExploded; }
	bool BcActive(const AAntilliaShip* S) { return BcAlive(S) && !S->Damage->bStruck; }

	FString BcClassName(const AAntilliaShip* S)
	{
		const FShipClassRow* C = S->ShipTable ? S->ShipTable->FindRow<FShipClassRow>(S->ShipClass, TEXT("Kommando"), false) : nullptr;
		return C ? C->DisplayName.ToString() : S->ShipClass.ToString();
	}

	UTexture2D* BcFlag(FName Nation)
	{
		const FString N = Nation.ToString();
		return LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Textures/Flags/T_Flag_%s.T_Flag_%s"), *N, *N));
	}

	FString BcGoodName(FName Id)
	{
		static TWeakObjectPtr<UDataTable> Tab;
		if (!Tab.IsValid()) Tab = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DT_Goods.DT_Goods"));
		const FGoodRow* R = Tab.IsValid() ? Tab->FindRow<FGoodRow>(Id, TEXT("Beute"), false) : nullptr;
		return R ? R->DisplayName.ToString() : Id.ToString();
	}

	void BcToast(const FString& S, const FColor& C = FColor(240, 210, 120))
	{
		if (GEngine) GEngine->AddOnScreenDebugMessage(26, 4.f, C, S);
		UE_LOG(LogTemp, Display, TEXT("[Kommando] %s"), *S);
	}
}

// ---------------------------------------------------------------------------------------------
// Auswahl und Befehle
// ---------------------------------------------------------------------------------------------
bool AAntilliaShip::IsCmdSelected(const AAntilliaShip* S) const
{
	for (const TWeakObjectPtr<AAntilliaShip>& W : CmdSel) if (W.Get() == S) return true;
	return false;
}

TArray<AAntilliaShip*> AAntilliaShip::GetCmdSelection() const
{
	TArray<AAntilliaShip*> Out;
	for (const TWeakObjectPtr<AAntilliaShip>& W : CmdSel) if (AAntilliaShip* S = W.Get()) if (BcActive(S) && S->IsPlayerSide()) Out.Add(S);
	return Out;
}

FString AAntilliaShip::GetOrderText() const
{
	const AAntilliaShip* T = CmdTarget.Get();
	if (CmdOrder == 1) return TEXT("Kurs auf Wegpunkt");
	if (CmdOrder == 2 && T) return FString::Printf(TEXT("Angriff auf %s"), *T->ShipName.ToString());
	if (CmdOrder == 3 && T) return CmdForm == 1 ? FString::Printf(TEXT("Dwarslinie neben %s"), *T->ShipName.ToString()) : FString::Printf(TEXT("Kiellinie hinter %s"), *T->ShipName.ToString());
	return bCmdFree ? TEXT("Frei angreifen (KI)") : TEXT("Kurs halten");
}

bool AAntilliaShip::CommandSteer(float MyYaw, float WindFrom, float NoGo, float& DesiredYaw, ESailSetting& WantSails, FString& State)
{
	const FVector Me = GetActorLocation();
	AAntilliaShip* T = CmdTarget.Get();
	if ((CmdOrder == 2 && !BcActive(T)) || (CmdOrder == 3 && !BcActive(T))) { CmdOrder = 0; CmdTarget = nullptr; T = nullptr; }
	if (CmdFireTarget.IsValid() && !BcActive(CmdFireTarget.Get())) CmdFireTarget = nullptr;
	if (Gunnery) Gunnery->PreferTarget = CmdOrder == 2 ? T : CmdFireTarget.Get();
	WantSails = CmdSails;

	if (CmdOrder == 1)
	{
		const FVector To = CmdPoint - Me;
		const float D = (float)To.Size2D();
		if (D < FMath::Max(4000.f, HullLengthM * 120.f)) { CmdOrder = 0; DesiredYaw = MyYaw; State = TEXT("Wegpunkt erreicht, haelt Kurs"); return true; }
		DesiredYaw = (float)To.Rotation().Yaw;
		State = FString::Printf(TEXT("Kurs auf Wegpunkt, %.0f m"), D / 100.f);
		return true;
	}
	if (CmdOrder == 2 && T)
	{
		// Wie in der ersten Version: heran, dann die geladene Breitseite querab bringen (nicht in den Wind)
		const EAmmoType A = Gunnery ? Gunnery->Ammo : EAmmoType::Round;
		const float Rng = A == EAmmoType::Grape ? 15000.f : (A == EAmmoType::Chain ? 26000.f : 36000.f);
		const FVector To = T->GetActorLocation() - Me;
		const float Dist = (float)To.Size2D();
		const float Br = (float)To.Rotation().Yaw;
		if (Dist > Rng * 1.8f)
		{
			DesiredYaw = Br + (FMath::FindDeltaAngleDegrees(Br, MyYaw) >= 0.f ? 20.f : -20.f);
		}
		else
		{
			float BestC = TNumericLimits<float>::Max();
			for (int32 Sg = -1; Sg <= 1; Sg += 2)
			{
				// Sg +1: Ziel an Steuerbord (Kurs = Peilung - 90), -1: an Backbord
				float H = Br - Sg * 90.f;
				if (Dist < Rng * 0.6f) H -= Sg * 20.f; else if (Dist > Rng * 1.05f) H += Sg * 17.f;
				float C = FMath::Abs(FMath::FindDeltaAngleDegrees(MyYaw, H)) / 57.f;
				if (FMath::Abs(FMath::FindDeltaAngleDegrees(H, WindFrom)) < NoGo + 5.f) C += 2.f;
				if (Gunnery && Gunnery->GetLoadedFraction(Sg) < 0.3f) C += 0.6f;
				if (C < BestC) { BestC = C; DesiredYaw = H; }
			}
		}
		State = FString::Printf(TEXT("Angriff auf %s, %.0f m"), *T->ShipName.ToString(), Dist / 100.f);
		return true;
	}
	if (CmdOrder == 3 && T)
	{
		// Station in der Linie: Kiellinie hinter dem Vordermann (in Folge: auf seinem Kielwasser), Dwarslinie neben dem Flaggschiff
		FVector Fwd = T->GetActorForwardVector().GetSafeNormal2D();
		FVector Station;
		float StationYaw = (float)T->GetActorRotation().Yaw;
		if (CmdForm == 1)
		{
			const int32 K = FMath::Max(1, CmdFollowK);
			const float Side = (K % 2 == 1) ? 1.f : -1.f;
			Station = T->GetActorLocation() + FVector(-Fwd.Y, Fwd.X, 0.f) * Side * CmdGap * ((K + 1) / 2);
		}
		else
		{
			const float Want = CmdGap * FMath::Max(1, CmdFollowK);
			Station = T->GetActorLocation() - Fwd * Want;
			if (!bCmdTogether && T->CmdWake.Num() > 1)
			{
				// Dem Kielwasser des Vordermanns folgen: so wendet die Linie nacheinander am selben Punkt
				FVector Prev = T->GetActorLocation();
				float Acc = 0.f;
				for (int32 i = T->CmdWake.Num() - 1; i >= 0; --i)
				{
					const FVector P = T->CmdWake[i];
					const float Seg = (float)FVector::Dist2D(Prev, P);
					if (Acc + Seg >= Want && Seg > 1.f)
					{
						Station = Prev + (P - Prev) * ((Want - Acc) / Seg);
						Fwd = (Prev - P).GetSafeNormal2D();
						StationYaw = (float)Fwd.Rotation().Yaw;
						break;
					}
					Acc += Seg;
					Prev = P;
				}
			}
		}
		Station.Z = Me.Z;
		const FVector To = Station - Me;
		const float D = (float)To.Size2D();
		DesiredYaw = D > 2500.f ? (float)To.Rotation().Yaw : StationYaw;
		// Weit zurueck in Kiellinie: nicht quer abkuerzen (dort liegen oft die Untiefen, um die der Vordermann
		// herumgefahren ist), sondern seinem Kielwasser nachfahren, 250 m voraus auf der Spur
		if (CmdForm != 1 && D > CmdGap * 0.8f && T->CmdWake.Num() > 2)
		{
			int32 Near = INDEX_NONE;
			float NearD = 60000.f;
			for (int32 i = 0; i < T->CmdWake.Num(); ++i)
			{
				const float Di = (float)FVector::Dist2D(T->CmdWake[i], Me);
				if (Di < NearD) { NearD = Di; Near = i; }
			}
			if (Near != INDEX_NONE)
			{
				FVector Aim = T->CmdWake[Near];
				float Acc = 0.f;
				for (int32 i = Near + 1; i < T->CmdWake.Num() && Acc < 25000.f; ++i) { Acc += (float)FVector::Dist2D(T->CmdWake[i - 1], T->CmdWake[i]); Aim = T->CmdWake[i]; }
				const FVector ToAim = Aim - Me;
				// nur wenn die Spur nicht hinter uns liegt
				if (FVector::DotProduct((Station - Me).GetSafeNormal2D(), ToAim.GetSafeNormal2D()) > -0.2f && ToAim.Size2D() > 3000.f)
					DesiredYaw = (float)ToAim.Rotation().Yaw;
			}
		}
		// Liegt der Platz im Wind, nicht hineindrehen (das Schiff bliebe stehen): hoch am Wind auf dem Bug des Vordermanns
		{
			const float Off = FMath::FindDeltaAngleDegrees(WindFrom, DesiredYaw);
			if (FMath::Abs(Off) < NoGo + 12.f)
			{
				// auf dem eigenen Bug bleiben (jede Wende kostet Fahrt); gewendet wird erst, wenn der Platz auf der anderen Seite aus dem Wind kommt
				const float SideMe = FMath::FindDeltaAngleDegrees(WindFrom, MyYaw);
				const float Sg = FMath::Abs(SideMe) > 1.f ? FMath::Sign(SideMe) : (Off >= 0.f ? 1.f : -1.f);
				DesiredYaw = WindFrom + Sg * (NoGo + 15.f); // voll und bei: etwas abfallen haelt die Fahrt
			}
		}
		// Weit vom Platz: mit vollen Segeln aufschliessen (liegt der Platz achteraus, mit Gefechtssegeln wenden);
		// erst nahe am Platz die Fahrt an den Vordermann angleichen
		const float Ahead = (float)FVector::DotProduct(To, Fwd);
		const float Facing = (float)FVector::DotProduct(To.GetSafeNormal2D(), GetActorForwardVector().GetSafeNormal2D());
		if (D > CmdGap * 0.6f) WantSails = Facing > -0.3f ? ESailSetting::Full : ESailSetting::Battle;
		else if (Ahead > 1500.f) WantSails = ESailSetting::Full;
		else if (Ahead < -5000.f) WantSails = ESailSetting::Furled;
		else if (Ahead < -1500.f) WantSails = ESailSetting::Battle;
		else WantSails = T->Sails == ESailSetting::Furled ? ESailSetting::Battle : T->Sails;
		State = FString::Printf(TEXT("%s %s, %.0f m zum Platz"), CmdForm == 1 ? TEXT("Dwarslinie neben") : TEXT("Kiellinie hinter"), *T->ShipName.ToString(), D / 100.f);
		return true;
	}
	DesiredYaw = MyYaw;
	State = TEXT("haelt Kurs");
	return true;
}

void AAntilliaShip::ReformLine()
{
	// Die Linie: Flaggschiff vorn, dahinter alle nicht geloesten Begleiter in Flottenreihenfolge
	static const float Gaps[3] = { 10000.f, 15000.f, 25000.f };
	TArray<AAntilliaShip*> Line;
	// Fuehrt das Flaggschiff nicht mehr (gestrichen, entert), uebernimmt das naechste Schiff der Linie
	if (BcActive(this)) Line.Add(this);
	for (AAntilliaShip* S : GetPlayerFleet()) if (S != this && S->bInLine && BcActive(S)) Line.Add(S);
	if (Line.Num() == 0) return;
	if (Line[0] != this) { Line[0]->CmdOrder = 0; Line[0]->CmdTarget = nullptr; }
	for (int32 i = 1; i < Line.Num(); ++i)
	{
		AAntilliaShip* S = Line[i];
		S->CmdOrder = 3;
		S->CmdForm = LineForm;
		S->CmdGap = Gaps[FMath::Clamp<int32>(LineGap, 0, 2)];
		S->bCmdTogether = bLineTogether;
		S->CmdTarget = LineForm == 1 ? Line[0] : Line[i - 1];
		S->CmdFollowK = LineForm == 1 ? i : 1;
		S->bCmdFree = false;
	}
}

AAntilliaShip* AAntilliaShip::PickBattleShip(APlayerController* PC, const FVector2D& Screen) const
{
	AAntilliaShip* Best = nullptr;
	float BestD = TNumericLimits<float>::Max();
	for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
	{
		AAntilliaShip* S = *It;
		if (!BcAlive(S)) continue;
		FVector2D P, Bow, Stern;
		const FVector L = S->GetActorLocation() + FVector(0, 0, 600.f);
		const FVector F = S->GetActorForwardVector() * S->GetHullSizeCm().X * 0.5f;
		if (!PC->ProjectWorldLocationToScreen(L, P) || !PC->ProjectWorldLocationToScreen(L + F, Bow) || !PC->ProjectWorldLocationToScreen(L - F, Stern)) continue;
		const float R = FMath::Max(28.f, FVector2D::Distance(Bow, Stern) * 0.6f);
		const float D = FVector2D::Distance(P, Screen);
		if (D < R && D < BestD) { BestD = D; Best = S; }
	}
	return Best;
}

AAntilliaShip* AAntilliaShip::FindBoardTarget(const AAntilliaShip* S) const
{
	if (!BcActive(S) || S->IsBoarding()) return nullptr;
	AAntilliaShip* Best = nullptr;
	for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
	{
		AAntilliaShip* O = *It;
		if (!BcAlive(O) || O->IsPlayerSide() || O->IsBoarding()) continue;
		const float D = (float)FVector::Dist2D(O->GetActorLocation(), S->GetActorLocation());
		if (D < (S->GetHullSizeCm().X + O->GetHullSizeCm().X) * 0.5f + 1800.f && (O->Damage->bStruck || O->SpeedKnots < 3.f || S->SpeedKnots < 3.f)) Best = O;
	}
	return Best;
}

AAntilliaShip* AAntilliaShip::FindPrizeNear() const
{
	for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
	{
		AAntilliaShip* O = *It;
		if (!BcAlive(O) || O->IsPlayerSide() || !O->Damage->bStruck) continue;
		for (const AAntilliaShip* F : GetPlayerFleet()) if (FVector::Dist2D(F->GetActorLocation(), O->GetActorLocation()) < 60000.f) return O;
	}
	return nullptr;
}

void AAntilliaShip::OnBattleButton(FName Id, int32 Arg, APlayerController* PC)
{
	const TArray<AAntilliaShip*> Sel = GetCmdSelection();
	if (Id == TEXT("BSpeed"))
	{
		static const float Sp[4] = { 0.f, 1.f, 2.f, 4.f };
		const float V = Arg < 0 ? (BattleSpeed > 0.f ? 0.f : FMath::Max(BattlePausedSpeed, 1.f)) : Sp[FMath::Clamp(Arg, 0, 3)];
		if (V == 0.f && BattleSpeed > 0.f) BattlePausedSpeed = BattleSpeed;
		BattleSpeed = V;
		UGameplayStatics::SetGlobalTimeDilation(GetWorld(), FMath::Max(V, 0.0001f));
	}
	else if (Id == TEXT("BAmmo"))
	{
		static const EAmmoType Am[3] = { EAmmoType::Round, EAmmoType::Chain, EAmmoType::Grape };
		for (AAntilliaShip* S : Sel) if (S->Gunnery) S->Gunnery->SetAmmo(Am[FMath::Clamp(Arg, 0, 2)]);
	}
	else if (Id == TEXT("BSail"))
	{
		static const ESailSetting Ss[3] = { ESailSetting::Full, ESailSetting::Battle, ESailSetting::Furled };
		for (AAntilliaShip* S : Sel) { S->CmdSails = Ss[FMath::Clamp(Arg, 0, 2)]; S->Sails = S->CmdSails; }
	}
	else if (Id == TEXT("BAll"))
	{
		CmdSel.Reset(); CmdInspect = nullptr;
		for (AAntilliaShip* S : GetPlayerFleet()) if (BcActive(S)) CmdSel.Add(S);
	}
	else if (Id == TEXT("BForm")) { LineForm = (uint8)FMath::Clamp(Arg, 0, 1); ReformLine(); BcToast(LineForm == 0 ? TEXT("Kiellinie") : TEXT("Dwarslinie")); }
	else if (Id == TEXT("BGap")) { LineGap = (uint8)FMath::Clamp(Arg, 0, 2); ReformLine(); }
	else if (Id == TEXT("BTack")) { bLineTogether = Arg == 1; ReformLine(); BcToast(bLineTogether ? TEXT("Die Linie wendet gleichzeitig") : TEXT("Die Linie wendet in Folge")); }
	else if (Id == TEXT("BTargetAll"))
	{
		AAntilliaShip* T = CmdInspect.Get();
		if (!BcActive(T) || T->IsPlayerSide()) { BcToast(TEXT("Erst einen Gegner anklicken."), FColor(240, 150, 110)); return; }
		for (AAntilliaShip* S : GetPlayerFleet()) S->CmdFireTarget = T;
		BcToast(FString::Printf(TEXT("Alle Schiffe: Feuer auf die %s"), *T->ShipName.ToString()));
	}
	else if (Id == TEXT("BFireAll"))
	{
		bool bAnyHold = false;
		for (AAntilliaShip* S : GetPlayerFleet()) bAnyHold |= S->bHoldFire;
		for (AAntilliaShip* S : GetPlayerFleet()) S->bHoldFire = !bAnyHold;
	}
	else if (Id == TEXT("BRejoin"))
	{
		for (AAntilliaShip* S : Sel) if (S != this) { S->bInLine = true; S->bCmdFree = false; }
		ReformLine();
		BcToast(TEXT("Zurueck in die Linie"));
	}
	else if (Id == TEXT("BFree") && Sel.Num() > 0)
	{
		const bool bOn = !Sel[0]->bCmdFree;
		for (AAntilliaShip* S : Sel) { S->bCmdFree = bOn; if (bOn) { S->CmdOrder = 0; S->CmdTarget = nullptr; if (S != this) S->bInLine = false; } }
	}
	else if (Id == TEXT("BHold") && Sel.Num() > 0)
	{
		const bool bOn = !Sel[0]->bHoldFire;
		for (AAntilliaShip* S : Sel) S->bHoldFire = bOn;
	}
	else if (Id == TEXT("BBoard"))
	{
		for (AAntilliaShip* S : Sel) if (AAntilliaShip* T = FindBoardTarget(S)) { S->StartBoarding(T); BcToast(FString::Printf(TEXT("%s entert die %s!"), *S->ShipName.ToString(), *T->ShipName.ToString())); }
	}
	else if (Id == TEXT("BCard"))
	{
		const TArray<AAntilliaShip*> Fleet = GetPlayerFleet();
		if (!Fleet.IsValidIndex(Arg) || !BcActive(Fleet[Arg])) return;
		const bool bShift = PC && (PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift));
		// Zweiter Klick auf das allein gewaehlte Schiff: Kamera folgt ihm
		if (!bShift && Sel.Num() == 1 && Sel[0] == Fleet[Arg]) CmdCamFollow = Fleet[Arg];
		if (!bShift) CmdSel.Reset();
		if (!IsCmdSelected(Fleet[Arg])) CmdSel.Add(Fleet[Arg]);
		CmdInspect = nullptr;
	}
	else if (Id == TEXT("BFollow")) { if (Sel.Num() > 0) CmdCamFollow = Sel[0]; }
	else if (Id == TEXT("BPrize")) { if (AAntilliaShip* P = FindPrizeNear()) TakePrize(P); }
	else if (Id == TEXT("BRetreat") || Id == TEXT("BEnd"))
	{
		int32 Fight = 0, Struck = 0; float Nearest = TNumericLimits<float>::Max();
		const TArray<AAntilliaShip*> Fleet = GetPlayerFleet();
		for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
		{
			if (It->IsPlayerSide() || !BcAlive(*It)) continue;
			if (It->Damage->bStruck) { ++Struck; continue; }
			float D = TNumericLimits<float>::Max();
			for (const AAntilliaShip* F : Fleet) D = FMath::Min(D, (float)FVector::Dist2D(F->GetActorLocation(), It->GetActorLocation()));
			if (D > 500000.f) continue;
			++Fight; Nearest = FMath::Min(Nearest, D);
		}
		UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1.f);
		if (Fight == 0) EndBattle((uint8)(Struck > 0 ? EBattleEnd::Victory : EBattleEnd::EnemyFled));
		else if (Nearest > 300000.f) EndBattle((uint8)EBattleEnd::Escaped);
		else BcToast(FString::Printf(TEXT("Rueckzug erst, wenn kein Gegner naeher als 3 km ist (naechster %.1f km)."), Nearest / 100000.f), FColor(240, 150, 110));
	}
	else if (Id == TEXT("Help")) { if (AAntilliaHUD* H = PC ? Cast<AAntilliaHUD>(PC->GetHUD()) : nullptr) H->bHelpHidden = true; }
}

// ---------------------------------------------------------------------------------------------
// Eingabe und freie Kamera im Gefecht
// ---------------------------------------------------------------------------------------------
void AAntilliaShip::HandleBattleCommand(APlayerController* PC, float Dt)
{
	const float Rdt = FMath::Min((float)FApp::GetDeltaTime(), 0.1f); // Kamera in Echtzeit (auch bei Pause und Zeitraffer)
	SetMouseMode(PC, true);
	if (!bCmdInit)
	{
		bCmdInit = true;
		CmdCamFocus = GetActorLocation();
		CmdCamYaw = (float)GetActorRotation().Yaw;
		CmdCamFollow = this;
		CmdSel.Reset(); CmdSel.Add(this);
		// Wie in der ersten Version: das Flaggschiff haelt Kurs, die Begleiter folgen ihm in Kiellinie
		for (AAntilliaShip* S : GetPlayerFleet())
		{
			S->bCmdFree = false; S->bHoldFire = false; S->CmdSails = ESailSetting::Battle; S->bInLine = true; S->CmdFireTarget = nullptr;
			if (S == this) S->CmdOrder = 0;
		}
		LineForm = 0; LineGap = 1; bLineTogether = false;
		ReformLine();
		BattleSpeed = 1.f;
	}
	// Faellt ein Schiff der Linie aus, schliesst die Linie auf
	{
		bool bGap = false;
		for (AAntilliaShip* S : GetPlayerFleet()) if (S != this && S->bInLine && BcActive(S) && (S->CmdOrder != 3 || !BcActive(S->CmdTarget.Get()))) bGap = true;
		if (bGap) ReformLine();
	}
	// Feuer frei oder gehalten: alle eigenen Schiffe feuern selbst, sobald ein Gegner querab liegt
	for (AAntilliaShip* S : GetPlayerFleet()) if (S->Gunnery) S->Gunnery->bAutoFire = !S->bHoldFire;

	float Mx = 0.f, My = 0.f;
	PC->GetMousePosition(Mx, My);
	const FVector2D M(Mx, My);
	AAntilliaHUD* H = Cast<AAntilliaHUD>(PC->GetHUD());
	const bool bShift = PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift);

	// --- Kamera ---
	if (PC->WasInputKeyJustPressed(EKeys::MouseScrollUp)) CmdCamArm *= 0.85f;
	if (PC->WasInputKeyJustPressed(EKeys::MouseScrollDown)) CmdCamArm *= 1.18f;
	CmdCamArm = FMath::Clamp(CmdCamArm, 2500.f, 300000.f);
	const FVector Fwd = FRotator(0.f, CmdCamYaw, 0.f).Vector(), Right(-Fwd.Y, Fwd.X, 0.f);
	const float Pan = CmdCamArm * 0.9f * Rdt;
	FVector Move = FVector::ZeroVector;
	if (PC->IsInputKeyDown(EKeys::W) || PC->IsInputKeyDown(EKeys::Up)) Move += Fwd;
	if (PC->IsInputKeyDown(EKeys::S) || PC->IsInputKeyDown(EKeys::Down)) Move -= Fwd;
	if (PC->IsInputKeyDown(EKeys::D) || PC->IsInputKeyDown(EKeys::Right)) Move += Right;
	if (PC->IsInputKeyDown(EKeys::A) || PC->IsInputKeyDown(EKeys::Left)) Move -= Right;
	if (!Move.IsNearlyZero()) { CmdCamFocus += Move * Pan; CmdCamFollow = nullptr; }
	if (PC->IsInputKeyDown(EKeys::Q)) CmdCamYaw -= 70.f * Rdt;
	if (PC->IsInputKeyDown(EKeys::E)) CmdCamYaw += 70.f * Rdt;
	if (PC->WasInputKeyJustPressed(EKeys::F)) OnBattleButton(TEXT("BFollow"), 0, PC);
	if (PC->WasInputKeyJustPressed(EKeys::SpaceBar)) OnBattleButton(TEXT("BSpeed"), -1, PC);
	if (PC->WasInputKeyJustPressed(EKeys::T)) OnBattleButton(TEXT("BPrize"), 0, PC);
	if (PC->WasInputKeyJustPressed(EKeys::Escape)) { CmdSel.Reset(); CmdInspect = nullptr; }
	{
		static const FKey Nums[6] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six };
		for (int32 i = 0; i < 6; ++i) if (PC->WasInputKeyJustPressed(Nums[i])) OnBattleButton(TEXT("BCard"), i, PC);
	}

	// Rechte/mittlere Maustaste ziehen: Kamera drehen und neigen
	if (PC->WasInputKeyJustPressed(EKeys::RightMouseButton)) { bCmdRightDown = true; bCmdRightDrag = false; CmdRDownPos = M; }
	if (bCmdRightDown && FVector2D::Distance(M, CmdRDownPos) > 6.f) bCmdRightDrag = true;
	if ((bCmdRightDown && bCmdRightDrag) || PC->IsInputKeyDown(EKeys::MiddleMouseButton))
	{
		const FVector2D D = M - CmdLastMouse;
		CmdCamYaw += D.X * 0.3f;
		CmdCamPitch = FMath::Clamp(CmdCamPitch - D.Y * 0.2f, -35.f, 30.f);
	}
	CmdLastMouse = M;
	if (AAntilliaShip* F = CmdCamFollow.Get())
	{
		if (!BcAlive(F)) CmdCamFollow = nullptr;
		else CmdCamFocus = FMath::Lerp(CmdCamFocus, F->GetActorLocation(), 1.f - FMath::Pow(0.05f, Rdt));
	}
	if (CameraBoom)
	{
		if (!CameraBoom->IsUsingAbsoluteLocation()) CameraBoom->SetUsingAbsoluteLocation(true);
		if (!CameraBoom->IsUsingAbsoluteRotation()) CameraBoom->SetUsingAbsoluteRotation(true);
		CameraBoom->bEnableCameraLag = false;
		const float Tz = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(FMath::Loge(CmdCamArm / 4000.f) / FMath::Loge(60.f), 0.f, 1.f));
		const float Pitch = FMath::Clamp(-(14.f + 52.f * Tz) + CmdCamPitch, -86.f, -4.f);
		CameraBoom->TargetArmLength = CmdCamArm;
		CameraBoom->SetWorldLocation(FVector(CmdCamFocus.X, CmdCamFocus.Y, GetActorLocation().Z + 600.f));
		CameraBoom->SetWorldRotation(FRotator(Pitch, CmdCamYaw, 0.f));
	}
	if (!WorldTerrain.IsValid()) for (TActorIterator<AAntilliaWorldTerrain> It(GetWorld()); It; ++It) { WorldTerrain = *It; break; }
	if (AAntilliaWorldTerrain* Tr = WorldTerrain.Get()) Tr->ViewRadius = FMath::Clamp(CmdCamArm * 3.f, 2500000.f, 8000000.f);

	// --- Linke Maustaste: Schaltflaechen, Auswahl, Rahmen ---
	if (PC->WasInputKeyJustPressed(EKeys::LeftMouseButton)) { bCmdLeftDown = true; bCmdBox = false; CmdDownPos = M; }
	if (bCmdLeftDown && !bCmdBox && FVector2D::Distance(M, CmdDownPos) > 8.f && !(H && H->HitButton(CmdDownPos))) bCmdBox = true;
	if (PC->WasInputKeyJustReleased(EKeys::LeftMouseButton) && bCmdLeftDown)
	{
		bCmdLeftDown = false;
		if (bCmdBox)
		{
			bCmdBox = false;
			if (!bShift) CmdSel.Reset();
			const FBox2D Box(FVector2D(FMath::Min(M.X, CmdDownPos.X), FMath::Min(M.Y, CmdDownPos.Y)), FVector2D(FMath::Max(M.X, CmdDownPos.X), FMath::Max(M.Y, CmdDownPos.Y)));
			for (AAntilliaShip* S : GetPlayerFleet())
			{
				FVector2D P;
				if (BcActive(S) && PC->ProjectWorldLocationToScreen(S->GetActorLocation() + FVector(0, 0, 400.f), P) && Box.IsInsideOrOn(P) && !IsCmdSelected(S)) CmdSel.Add(S);
			}
		}
		else if (const AAntilliaHUD::FHudButton* B = H ? H->HitButton(M) : nullptr) OnBattleButton(B->Id, B->Arg, PC);
		else
		{
			AAntilliaShip* S = PickBattleShip(PC, M);
			if (S && S->IsPlayerSide() && BcActive(S)) { if (!bShift) CmdSel.Reset(); if (!IsCmdSelected(S)) CmdSel.Add(S); CmdInspect = nullptr; }
			else if (S && !S->IsPlayerSide()) CmdInspect = S;
			else if (!bShift && !S) { CmdSel.Reset(); CmdInspect = nullptr; }
		}
	}

	// --- Rechtsklick (kurz): Befehl ---
	if (PC->WasInputKeyJustReleased(EKeys::RightMouseButton))
	{
		const bool bClick = bCmdRightDown && !bCmdRightDrag;
		bCmdRightDown = false; bCmdRightDrag = false;
		const TArray<AAntilliaShip*> Sel = GetCmdSelection();
		if (bClick && Sel.Num() > 0)
		{
			AAntilliaShip* S = PickBattleShip(PC, M);
			if (S && !S->IsPlayerSide() && BcActive(S))
			{
				// Das Flaggschiff fuehrt den Angriff, die Linie folgt und nimmt dasselbe Ziel; einzeln gewaehlte Begleiter loesen sich
				for (AAntilliaShip* O : Sel) { O->CmdOrder = 2; O->CmdTarget = S; O->bCmdFree = false; if (O != this) O->bInLine = false; }
				if (IsCmdSelected(this)) for (AAntilliaShip* O : GetPlayerFleet()) if (O->bInLine) O->CmdFireTarget = S;
				CmdInspect = S;
				BcToast(FString::Printf(TEXT("Angriff auf die %s"), *S->ShipName.ToString()));
			}
			else if (S && S->IsPlayerSide() && BcActive(S) && !IsCmdSelected(S))
			{
				if (S == this || S->bInLine)
				{
					for (AAntilliaShip* O : Sel) if (O != this) { O->bInLine = true; O->bCmdFree = false; }
					ReformLine();
					BcToast(TEXT("Zurueck in die Linie"));
				}
				else
				{
					AAntilliaShip* Prev = S;
					for (AAntilliaShip* O : Sel) { O->CmdOrder = 3; O->CmdTarget = Prev; O->CmdFollowK = 1; O->CmdForm = 0; O->CmdGap = 15000.f; O->bCmdFree = false; if (O != this) O->bInLine = false; Prev = O; }
					BcToast(FString::Printf(TEXT("Kiellinie hinter der %s"), *S->ShipName.ToString()));
				}
			}
			else
			{
				FVector O, Dir;
				if (PC->DeprojectScreenPositionToWorld(Mx, My, O, Dir) && Dir.Z < -0.001f)
				{
					const float Z0 = GetActorLocation().Z;
					const FVector Hit = O + Dir * ((Z0 - O.Z) / Dir.Z);
					AAntilliaWorldTerrain* Tr = WorldTerrain.Get();
					if (Tr && Tr->GetHeightAt(FVector2D(Hit)) > Tr->SeaLevel - 300.f) BcToast(TEXT("Dort ist Land oder zu flaches Wasser."), FColor(240, 150, 110));
					else
					{
						FVector C = FVector::ZeroVector;
						for (AAntilliaShip* S2 : Sel) C += S2->GetActorLocation();
						C /= Sel.Num();
						const FVector Dv = (Hit - C).GetSafeNormal2D();
						const FVector Perp(-Dv.Y, Dv.X, 0.f);
						for (int32 i = 0; i < Sel.Num(); ++i)
						{
							const float K = (i - (Sel.Num() - 1) * 0.5f) * 9000.f;
							Sel[i]->CmdOrder = 1; Sel[i]->CmdPoint = Hit + Perp * K; Sel[i]->bCmdFree = false;
							if (Sel[i] != this) Sel[i]->bInLine = false;
						}
					}
				}
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Test: -AntilliaFleetCmdTest (auf der Weltkarte zwei Begleiter und zwei Piraten setzen, Gefecht laden,
// Angriffsbefehl, Bilder, Lage ins Log)
// ---------------------------------------------------------------------------------------------
void AAntilliaShip::BattleCmdTest(APlayerController* PC)
{
	static const bool bTest = FParse::Param(FCommandLine::Get(), TEXT("AntilliaFleetCmdTest"));
	if (!bTest || !IsPlayerControlled()) return;
	const double T = FPlatformTime::Seconds();
	static double T0 = 0.0;
	static int32 TStep = 0; // ueber Schiffswechsel hinweg (wird das Flaggschiff genommen, fuehrt das naechste)
	if (!IsBattleMode())
	{
		UAntilliaBattle* B = GetGameInstance()->GetSubsystem<UAntilliaBattle>();
		if (TStep == 0 && GetWorld()->GetTimeSeconds() > 5.f && B && B->Report.IsEmpty() && !B->bReturning)
		{
			TStep = 1;
			const FVector Me = GetActorLocation(), F = GetActorForwardVector(), R = GetActorRightVector();
			const FName Esc[2] = { TEXT("brig"), TEXT("schooner") };
			const TCHAR* EscN[2] = { TEXT("Mercure"), TEXT("Alouette") };
			bPlayerFleet = true; FleetIndex = 0;
			for (int32 i = 0; i < 2; ++i)
			{
				FAntilliaSavedShip O; O.ShipClass = Esc[i]; O.Name = EscN[i]; O.Location = Me - F * 15000.f * (i + 1); O.Yaw = (float)GetActorRotation().Yaw; O.Officers = -1;
				if (AAntilliaShip* N = SpawnSavedShip(O, false)) { N->FleetIndex = i + 1; N->Rarity = (uint8)(i + 1); N->ApplyUpgrades(true); }
			}
			const FName Pir[2] = { TEXT("brig"), TEXT("sloop") };
			const TCHAR* PirN[2] = { TEXT("Queen Anne's Revenge"), TEXT("Ranger") };
			AAntilliaShip* First = nullptr;
			for (int32 i = 0; i < 2; ++i)
			{
				FAntilliaSavedShip O; O.ShipClass = Pir[i]; O.Name = PirN[i]; O.Location = Me + R * 110000.f + F * 15000.f * i; O.Yaw = (float)GetActorRotation().Yaw + 180.f; O.Officers = -1; O.Rarity = (uint8)(i == 0 ? 2 : 0);
				if (AAntilliaShip* N = SpawnSavedShip(O, false, TEXT("PIR"), TEXT("Pirate"))) { N->RollLoot(0.5f); if (N->Items.Num() == 0) if (UAntilliaUpgrades* Up = GetGameInstance()->GetSubsystem<UAntilliaUpgrades>()) N->Items.Add(Up->RandomItem((uint8)(i + 1))); N->Rarity = O.Rarity; N->ApplyUpgrades(true); if (!First) First = N; }
			}
			EncounterShip = First;
			UE_LOG(LogTemp, Display, TEXT("[Kommando-Test] Flotte %d Schiffe, Pirat %s -> Gefecht"), GetPlayerFleet().Num(), First ? *First->ShipName.ToString() : TEXT("-"));
			StartBattle();
		}
		else if (TStep == 23 && GetWorld()->GetTimeSeconds() > 6.f && B && !B->bReturning)
		{
			// Zurueck auf der Weltkarte: sind die Prisen in der Flotte?
			++TStep;
			for (AAntilliaShip* S : GetPlayerFleet())
				UE_LOG(LogTemp, Display, TEXT("[Kommando-Test] Weltkarte: %s (%s, Seltenheit %d), Besatzung %d, Rumpf %.0f %%, Laderaum %d / %d t"), *S->ShipName.ToString(), *S->ShipClass.ToString(), S->Rarity, S->Damage ? S->Damage->Crew : 0, S->Damage ? S->Damage->GetHullFraction() * 100.f : 0.f, S->GetHoldUsed(), S->GetHoldCapacity());
			FScreenshotRequest::RequestScreenshot(TEXT("kmd_welt"), true, false);
		}
		else if (TStep == 24 && GetWorld()->GetTimeSeconds() > 9.f) { ++TStep; PC->ConsoleCommand(TEXT("quit")); }
		return;
	}
	if (!bBattleSetupDone || GetWorld()->GetRealTimeSeconds() < 5.f) return;
	if (TStep < 10) { TStep = 10; T0 = T; }
	const double E = T - T0;
	auto Log = [this](const TCHAR* Tag)
	{
		for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
		{
			if (!It->Damage) continue;
			UE_LOG(LogTemp, Display, TEXT("[Kommando-Test] %s: %s %s (%s, Seltenheit %d) %s, %.1f kn, Rumpf %.0f %%, Besatzung %d, %s"), Tag, It->IsPlayerSide() ? TEXT("eigen") : TEXT("Gegner"),
				*It->ShipName.ToString(), *It->ShipClass.ToString(), It->Rarity, It->IsPlayerSide() ? *It->GetOrderText() : TEXT(""), It->SpeedKnots, It->Damage->GetHullFraction() * 100.f, It->Damage->Crew, *It->AIState);
		}
	};
	{
		// Zeitreihe der Begleiter (Fahrt, Lage zum Wind, Segel)
		static double NextTrace = 0.0;
		if (E > 20.0 && E < 62.0 && T > NextTrace)
		{
			NextTrace = T + 2.0;
			const UAntilliaWindSubsystem* W = GetWorld()->GetSubsystem<UAntilliaWindSubsystem>();
			for (AAntilliaShip* S : GetPlayerFleet()) if (S != this)
				UE_LOG(LogTemp, Display, TEXT("[Linie] %.0f s %s: %.1f kn, zum Wind %.0f Grad, Segel %d, %s"), E, *S->ShipName.ToString(), S->SpeedKnots,
					W ? FMath::FindDeltaAngleDegrees(W->GetWindFromDeg(), (float)S->GetActorRotation().Yaw) : 0.f, (int32)S->Sails, *S->AIState);
		}
	}
	if (TStep == 10 && E > 1.0) { ++TStep; CmdCamArm = 26000.f; FScreenshotRequest::RequestScreenshot(TEXT("kmd_start"), true, false); Log(TEXT("Start")); }
	else if (TStep == 11 && E > 3.0)
	{
		++TStep;
		// Alle waehlen, Angriff auf den naechsten Gegner, Zeitraffer 4x
		OnBattleButton(TEXT("BAll"), 0, PC);
		AAntilliaShip* Foe = nullptr; float Bd = TNumericLimits<float>::Max();
		for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It) if (!It->IsPlayerSide() && BcActive(*It)) { const float D = (float)FVector::Dist2D(It->GetActorLocation(), GetActorLocation()); if (D < Bd) { Bd = D; Foe = *It; } }
		for (AAntilliaShip* O : GetCmdSelection()) { O->CmdOrder = 2; O->CmdTarget = Foe; O->bCmdFree = false; }
		CmdInspect = Foe;
		OnBattleButton(TEXT("BSpeed"), 3, PC);
		BcToast(FString::Printf(TEXT("Test: Angriff auf die %s"), Foe ? *Foe->ShipName.ToString() : TEXT("-")));
	}
	else if (TStep == 12 && E > 14.0) { ++TStep; CmdCamArm = 90000.f; CmdCamFollow = this; FScreenshotRequest::RequestScreenshot(TEXT("kmd_linie"), true, false); Log(TEXT("Linie")); }
	else if (TStep == 13 && E > 16.0)
	{
		++TStep;
		const TArray<AAntilliaShip*> Fl = GetPlayerFleet();
		if (Fl.Num() > 2) { Fl[2]->bInLine = false; Fl[2]->CmdOrder = 1; Fl[2]->CmdPoint = Fl[2]->GetActorLocation() + Fl[2]->GetActorRightVector() * 40000.f; ReformLine(); }
		OnBattleButton(TEXT("BForm"), 1, PC);
		OnBattleButton(TEXT("BGap"), 2, PC);
	}
	else if (TStep == 14 && E > 26.0) { ++TStep; FScreenshotRequest::RequestScreenshot(TEXT("kmd_dwars"), true, false); Log(TEXT("Dwarslinie, Alouette geloest")); }
	else if (TStep == 15 && E > 28.0)
	{
		++TStep;
		const TArray<AAntilliaShip*> Fl = GetPlayerFleet();
		CmdSel.Reset(); if (Fl.Num() > 2) CmdSel.Add(Fl[2]);
		OnBattleButton(TEXT("BRejoin"), 0, PC);
		OnBattleButton(TEXT("BForm"), 0, PC);
		OnBattleButton(TEXT("BGap"), 1, PC);
		CmdSel.Reset(); CmdSel.Add(this);
	}
	else if (TStep == 16 && E > 40.0) { ++TStep; CmdCamArm = 30000.f; CmdCamFollow = this; FScreenshotRequest::RequestScreenshot(TEXT("kmd_gefecht"), true, false); Log(TEXT("40 s")); }
	else if (TStep == 17 && E > 60.0) { ++TStep; OnBattleButton(TEXT("BSpeed"), 0, PC); CmdCamArm = 18000.f; FScreenshotRequest::RequestScreenshot(TEXT("kmd_nah"), true, false); Log(TEXT("60 s")); }
	else if (TStep == 18 && E > 62.0)
	{
		++TStep;
		for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It) if (!It->IsPlayerSide() && BcActive(*It)) { It->Damage->Morale = 0.f; It->Damage->bStruck = true; }
		OnBattleButton(TEXT("BEnd"), 0, PC);
	}
	else if (TStep == 19 && E > 64.0) { ++TStep; FScreenshotRequest::RequestScreenshot(TEXT("kmd_beute"), true, false); }
	else if (TStep == 20 && E > 66.0) { ++TStep; OnLootButton(TEXT("LootTakeAll"), 0); OnLootButton(TEXT("LootDone"), 0); }
	else if (TStep == 21 && E > 67.0) { ++TStep; FScreenshotRequest::RequestScreenshot(TEXT("kmd_bericht"), true, false); Log(TEXT("Ende")); }
	else if (TStep == 22 && E > 70.0) { ++TStep; ReturnToWorld(); }
}

// ---------------------------------------------------------------------------------------------
// Anzeige im Gefecht
// ---------------------------------------------------------------------------------------------
void AAntilliaHUD::DrawBattleHud(AAntilliaShip* Ship)
{
	const float Sc = Canvas->ClipY / 1080.f;
	UFont* Font = GEngine->GetMediumFont();
	UFont* Small = GEngine->GetSmallFont();
	APlayerController* PC = PlayerOwner;
	if (!PC) return;
	const TArray<AAntilliaShip*> Fleet = Ship->GetPlayerFleet();
	float Mx = 0.f, My = 0.f; PC->GetMousePosition(Mx, My);

	// --- Ringe, Befehlslinien und Schilder ueber den Schiffen ---
	auto WorldCircle = [&](const AAntilliaShip* S, float R, const FLinearColor& C, float Th)
	{
		const FVector Cn = S->GetActorLocation();
		FVector2D Prev; bool bPrev = false;
		for (int32 k = 0; k <= 32; ++k)
		{
			const float A = 2.f * PI * k / 32.f;
			FVector2D P;
			const bool bOk = PC->ProjectWorldLocationToScreen(Cn + FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, 150.f), P);
			if (bOk && bPrev) DrawLine(Prev.X, Prev.Y, P.X, P.Y, C, Th);
			Prev = P; bPrev = bOk;
		}
	};
	for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
	{
		AAntilliaShip* S = *It;
		if (!BcAlive(S)) continue;
		const float Len = S->GetHullSizeCm().X;
		const bool bSel = Ship->IsCmdSelected(S), bIns = Ship->CmdInspect.Get() == S;
		if (bSel) WorldCircle(S, Len * 0.75f, BcAcc, 2.f);
		if (bIns) WorldCircle(S, Len * 0.75f, BcFoe, 2.f);
		// Linienfuehrung: dezente Verbindung zum Vordermann
		if (S->IsPlayerSide() && S->bInLine && S->CmdOrder == 3 && S != Ship)
			if (const AAntilliaShip* T = S->CmdTarget.Get())
			{
				FVector2D A, B;
				if (PC->ProjectWorldLocationToScreen(S->GetActorLocation() + FVector(0, 0, 150.f), A) && PC->ProjectWorldLocationToScreen(T->GetActorLocation() + FVector(0, 0, 150.f), B))
					DrawLine(A.X, A.Y, B.X, B.Y, FLinearColor(BcAcc.R, BcAcc.G, BcAcc.B, 0.35f), 1.f);
			}
		// Befehlslinie der gewaehlten Schiffe
		if (bSel && S->CmdOrder != 0 && !(S->bInLine && S->CmdOrder == 3))
		{
			const AAntilliaShip* T = S->CmdTarget.Get();
			const FVector To = S->CmdOrder == 1 ? S->CmdPoint : (T ? T->GetActorLocation() : S->GetActorLocation());
			FVector2D A, B;
			if (PC->ProjectWorldLocationToScreen(S->GetActorLocation() + FVector(0, 0, 150.f), A) && PC->ProjectWorldLocationToScreen(To + FVector(0, 0, 150.f), B))
			{
				const FLinearColor C = S->CmdOrder == 2 ? BcFoe : FLinearColor(0.91f, 0.77f, 0.416f, 1.f);
				const float L = FVector2D::Distance(A, B);
				for (float d = 0.f; d < L; d += 14.f) { const FVector2D P0 = A + (B - A) * (d / L), P1 = A + (B - A) * (FMath::Min(d + 8.f, L) / L); DrawLine(P0.X, P0.Y, P1.X, P1.Y, C, 1.5f); }
				if (S->CmdOrder == 1) DrawRect(FLinearColor(0.91f, 0.77f, 0.416f, 1.f), B.X - 4.f, B.Y - 4.f, 8.f, 8.f);
			}
		}
		// Schild: Name und drei Balken (Rumpf, Segel, Besatzung)
		FVector2D P;
		if (!PC->ProjectWorldLocationToScreen(S->GetActorLocation() + FVector(0, 0, Len * 0.95f + 400.f), P)) continue;
		const bool bOwn = S->IsPlayerSide();
		FString N = S->ShipName.ToString();
		if (S->Damage->bStruck) N += TEXT("  (gestrichen)");
		else if (S->IsBoarding()) N += TEXT("  (Enterkampf)");
		else if (S->Damage->Fire > 0.f) N += TEXT("  (brennt!)");
		else if (bOwn && S == Ship) N += TEXT("  (Flaggschiff)");
		else if (bOwn && !S->bInLine) N += TEXT("  (geloest)");
		float Tw, Th; GetTextSize(N, Tw, Th, Small, 1.0f * Sc);
		const float Bw = FMath::Max(Tw, 70.f * Sc) + 12.f * Sc;
		const float X = P.X - Bw * 0.5f, Y = P.Y - (Th + 22.f * Sc);
		DrawRect(FLinearColor(0.70f, 0.57f, 0.33f, bSel || bIns ? 0.95f : 0.82f), X, Y, Bw, Th + 20.f * Sc);
		DrawRect(bOwn ? BcAcc : BcFoe, X, Y, 2.f * Sc, Th + 20.f * Sc);
		DrawText(N, bOwn ? BcInk : AntTheme::InkRed, X + 6.f * Sc, Y + 2.f * Sc, Small, 1.0f * Sc);
		const float Bx = X + 6.f * Sc, By = Y + Th + 5.f * Sc, Bl = Bw - 12.f * Sc;
		Bar(Bx, By, Bl, 3.f * Sc, S->Damage->GetHullFraction(), BcHull);
		Bar(Bx, By + 5.f * Sc, Bl, 3.f * Sc, S->Damage->Sails, BcSail);
		Bar(Bx, By + 10.f * Sc, Bl, 3.f * Sc, S->Damage->MaxCrew > 0 ? (float)S->Damage->Crew / S->Damage->MaxCrew : 0.f, BcCrew);
	}
	// Auswahlrahmen
	if (Ship->bCmdBox)
	{
		const float X0 = FMath::Min(Mx, (float)Ship->CmdDownPos.X), Y0 = FMath::Min(My, (float)Ship->CmdDownPos.Y);
		const float W = FMath::Abs(Mx - (float)Ship->CmdDownPos.X), Hh = FMath::Abs(My - (float)Ship->CmdDownPos.Y);
		DrawRect(FLinearColor(BcAcc.R, BcAcc.G, BcAcc.B, 0.08f), X0, Y0, W, Hh);
		DrawLine(X0, Y0, X0 + W, Y0, BcAcc, 1.f); DrawLine(X0, Y0 + Hh, X0 + W, Y0 + Hh, BcAcc, 1.f);
		DrawLine(X0, Y0, X0, Y0 + Hh, BcAcc, 1.f); DrawLine(X0 + W, Y0, X0 + W, Y0 + Hh, BcAcc, 1.f);
	}

	// --- Leiste oben: Lage, Wind, Uhrzeit, Tempo, Rueckzug ---
	{
		const UAntilliaBattle* B = GetGameInstance()->GetSubsystem<UAntilliaBattle>();
		int32 Fight = 0, Struck = 0, Fled = 0; float Nearest = TNumericLimits<float>::Max();
		for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
		{
			if (It->IsPlayerSide() || !BcAlive(*It)) continue;
			if (It->Damage->bStruck) { ++Struck; continue; }
			float D = TNumericLimits<float>::Max();
			for (const AAntilliaShip* F : Fleet) D = FMath::Min(D, (float)FVector::Dist2D(F->GetActorLocation(), It->GetActorLocation()));
			if (D > 500000.f) { ++Fled; continue; }
			++Fight; Nearest = FMath::Min(Nearest, D);
		}
		AAntilliaTimeOfDay* Tod = nullptr;
		for (TActorIterator<AAntilliaTimeOfDay> It(GetWorld()); It; ++It) { Tod = *It; break; }
		const UAntilliaWindSubsystem* Wind = GetWorld()->GetSubsystem<UAntilliaWindSubsystem>();
		const FString Title = FString::Printf(TEXT("Gefecht gegen %s"), B ? *B->EnemyText : TEXT("-"));
		const FString Lage = FString::Printf(TEXT("kampffaehig %d  -  gestrichen %d  -  entkommen %d%s"), Fight, Struck, Fled, Fight > 0 ? *FString::Printf(TEXT("  -  naechster %.1f km"), Nearest / 100000.f) : TEXT(""));
		const float Hh = 58.f * Sc, W = FMath::Min(1280.f * Sc, Canvas->ClipX - 40.f * Sc);
		float X = (Canvas->ClipX - W) * 0.5f;
		const float Y = 10.f * Sc;
		DrawPanel(X, Y, W, Hh, 4.f);
		DrawRect(BcLine, X, Y + Hh - 1.f, W, 1.f);
		if (UTexture2D* Fl = BcFlag(Ship->Nation)) DrawTexture(Fl, X + 14.f * Sc, Y + (Hh - 22.f * Sc) * 0.5f, 34.f * Sc, 22.f * Sc, 0, 0, 1, 1);
		DrawText(Title, BcInk, X + 58.f * Sc, Y + 7.f * Sc, Font, 1.05f * Sc);
		DrawText(Lage, BcDim, X + 58.f * Sc, Y + 32.f * Sc, Small, 1.05f * Sc);
		// Wind relativ zur Kamera
		float Xr = X + W * 0.47f;
		{
			const FVector2D C(Xr + 20.f * Sc, Y + Hh * 0.5f);
			const float R = 19.f * Sc;
			for (int32 k = 0; k < 24; ++k)
			{
				const float a0 = 2.f * PI * k / 24.f, a1 = 2.f * PI * (k + 1) / 24.f;
				DrawLine(C.X + FMath::Cos(a0) * R, C.Y + FMath::Sin(a0) * R, C.X + FMath::Cos(a1) * R, C.Y + FMath::Sin(a1) * R, FLinearColor(1, 1, 1, 0.35f), 1.f);
			}
			const float From = Wind ? Wind->GetWindFromDeg() : 0.f;
			const float A = FMath::DegreesToRadians(From + 180.f - Ship->CmdCamYaw);
			const FVector2D D(FMath::Sin(A), -FMath::Cos(A)), Nn(-D.Y, D.X);
			const FVector2D Tip = C + D * R * 0.8f, Back = C - D * R * 0.7f, Mid = C - D * R * 0.35f;
			FCanvasTriangleItem T1(Tip, Back + Nn * R * 0.45f, Mid, GWhiteTexture); T1.SetColor(BcGold); Canvas->DrawItem(T1);
			FCanvasTriangleItem T2(Tip, Mid, Back - Nn * R * 0.45f, GWhiteTexture); T2.SetColor(BcGold); Canvas->DrawItem(T2);
			const float Kn = Wind ? Wind->GetWindKnots() : 0.f;
			DrawText(TEXT("Wind"), BcDim, Xr + 48.f * Sc, Y + 6.f * Sc, Small, 1.05f * Sc);
			DrawText(FString::Printf(TEXT("%.0f kn"), Kn), BcInk, Xr + 48.f * Sc, Y + 26.f * Sc, Font, 1.0f * Sc);
			Xr += 120.f * Sc;
			const int32 Hr = Tod ? FMath::FloorToInt(Tod->Hour) : 12;
			DrawText(TEXT("Uhrzeit"), BcDim, Xr, Y + 6.f * Sc, Small, 1.05f * Sc);
			DrawText(Tod ? FString::Printf(TEXT("%02d:%02d"), Hr, FMath::FloorToInt((Tod->Hour - Hr) * 60.f)) : TEXT("-"), BcInk, Xr, Y + 26.f * Sc, Font, 1.0f * Sc);
			Xr += 90.f * Sc;
		}
		static const TCHAR* SpL[4] = { TEXT("Pause"), TEXT("1x"), TEXT("2x"), TEXT("4x") };
		static const float SpV[4] = { 0.f, 1.f, 2.f, 4.f };
		for (int32 i = 0; i < 4; ++i) Button(Xr + i * 66.f * Sc, Y + 11.f * Sc, 62.f * Sc, 36.f * Sc, SpL[i], TEXT("BSpeed"), i, FMath::IsNearlyEqual(Ship->BattleSpeed, SpV[i]));
		Xr += 4 * 66.f * Sc + 12.f * Sc;
		const float Rw = X + W - 14.f * Sc - Xr;
		if (Fight == 0) Button(Xr, Y + 11.f * Sc, Rw, 36.f * Sc, TEXT("Gefecht beenden"), TEXT("BEnd"), 0, true);
		else Button(Xr, Y + 11.f * Sc, Rw, 36.f * Sc, Nearest > 300000.f ? TEXT("Rueckzug") : TEXT("Rueckzug (Gegner < 3 km)"), TEXT("BRetreat"), 0, false, Nearest > 300000.f);
		if (Ship->FindPrizeNear()) Button((Canvas->ClipX - 300.f * Sc) * 0.5f, Y + Hh + 10.f * Sc, 300.f * Sc, 40.f * Sc, TEXT("Prise nehmen (T)"), TEXT("BPrize"), 0, true);
	}

	// --- Schiffskarten unten ---
	const float CardW = 236.f * Sc, CardH = 112.f * Sc, CardY = Canvas->ClipY - CardH - 14.f * Sc;
	for (int32 i = 0; i < Fleet.Num() && i < 6; ++i)
	{
		const AAntilliaShip* S = Fleet[i];
		const float X = 14.f * Sc + i * (CardW + 8.f * Sc);
		const bool bSel = Ship->IsCmdSelected(S);
		DrawPanel(X, CardY, CardW, CardH, 3.f);
		Button(X, CardY, CardW, CardH, TEXT(""), TEXT("BCard"), i, bSel);
		DrawRect(UAntilliaUpgrades::RarityColor(S->Rarity), X, CardY, 3.f * Sc, CardH);
		DrawText(FString::Printf(TEXT("%d  %s"), i + 1, *S->ShipName.ToString()), BcInk, X + 10.f * Sc, CardY + 5.f * Sc, Font, 0.95f * Sc);
		DrawText(BcClassName(S), BcDim, X + 10.f * Sc, CardY + 27.f * Sc, Small, 0.95f * Sc);
		if (!S->Damage) continue;
		const float Bx = X + 70.f * Sc, Bl = CardW - 80.f * Sc;
		float Yb = CardY + 46.f * Sc;
		auto Row = [&](const TCHAR* L, float F, const FLinearColor& C)
		{
			DrawText(L, BcDim, X + 10.f * Sc, Yb - 4.f * Sc, Small, 0.85f * Sc);
			Bar(Bx, Yb, Bl, 6.f * Sc, F, C);
			Yb += 12.f * Sc;
		};
		Row(TEXT("Rumpf"), S->Damage->GetHullFraction(), BcHull);
		Row(TEXT("Segel"), S->Damage->Sails, BcSail);
		Row(TEXT("Crew"), S->Damage->MaxCrew > 0 ? (float)S->Damage->Crew / S->Damage->MaxCrew : 0.f, BcCrew);
		Row(TEXT("Moral"), S->Damage->Morale / 100.f, BcMorale);
		if (S->Gunnery)
		{
			DrawText(TEXT("Bb / Stb"), BcDim, X + 10.f * Sc, Yb - 4.f * Sc, Small, 0.85f * Sc);
			Bar(Bx, Yb, Bl * 0.48f, 6.f * Sc, S->Gunnery->GetLoadedFraction(-1), BcReload);
			Bar(Bx + Bl * 0.52f, Yb, Bl * 0.48f, 6.f * Sc, S->Gunnery->GetLoadedFraction(1), BcReload);
		}
	}

	// --- Befehlsleiste ueber den Karten ---
	{
		const TArray<AAntilliaShip*> Sel = Ship->GetCmdSelection();
		const AAntilliaShip* S0 = Sel.Num() > 0 ? Sel[0] : nullptr;
		const bool bAny = S0 != nullptr;
		struct FB { FString L; FName Id; int32 Arg; bool bOn; bool bEn; };
		const EAmmoType Am = S0 && S0->Gunnery ? S0->Gunnery->Ammo : EAmmoType::Round;
		const bool bEscortSel = Sel.ContainsByPredicate([&](const AAntilliaShip* S) { return S != Ship && !S->bInLine; });
		bool bAnyHold = false;
		for (const AAntilliaShip* S : Ship->GetPlayerFleet()) bAnyHold |= S->bHoldFire;
		const AAntilliaShip* Ins = Ship->CmdInspect.Get();
		const bool bFoeIns = Ins && !Ins->IsPlayerSide() && BcActive(Ins);
		// Untere Reihe: das gewaehlte Schiff; obere Reihe: die ganze Linie
		TArray<TArray<FB>> Groups = {
			{ {TEXT("Rundkugel"), TEXT("BAmmo"), 0, bAny && Am == EAmmoType::Round, bAny}, {TEXT("Kettenkugel"), TEXT("BAmmo"), 1, bAny && Am == EAmmoType::Chain, bAny}, {TEXT("Kartaetsche"), TEXT("BAmmo"), 2, bAny && Am == EAmmoType::Grape, bAny} },
			{ {TEXT("Voll"), TEXT("BSail"), 0, bAny && S0->CmdSails == ESailSetting::Full, bAny}, {TEXT("Gefecht"), TEXT("BSail"), 1, bAny && S0->CmdSails == ESailSetting::Battle, bAny}, {TEXT("Beidrehen"), TEXT("BSail"), 2, bAny && S0->CmdSails == ESailSetting::Furled, bAny} },
			{ {TEXT("Frei angreifen"), TEXT("BFree"), 0, bAny && S0->bCmdFree, bAny}, {TEXT("Feuer halten"), TEXT("BHold"), 0, bAny && S0->bHoldFire, bAny},
			  {TEXT("Entern"), TEXT("BBoard"), 0, false, bAny && Ship->FindBoardTarget(S0) != nullptr}, {TEXT("Zurueck in die Linie"), TEXT("BRejoin"), 0, false, bEscortSel} } };
		TArray<TArray<FB>> LineGroups = {
			{ {TEXT("Kiellinie"), TEXT("BForm"), 0, Ship->LineForm == 0, true}, {TEXT("Dwarslinie"), TEXT("BForm"), 1, Ship->LineForm == 1, true} },
			{ {TEXT("eng"), TEXT("BGap"), 0, Ship->LineGap == 0, true}, {TEXT("normal"), TEXT("BGap"), 1, Ship->LineGap == 1, true}, {TEXT("weit"), TEXT("BGap"), 2, Ship->LineGap == 2, true} },
			{ {TEXT("in Folge"), TEXT("BTack"), 0, !Ship->bLineTogether, true}, {TEXT("gleichzeitig"), TEXT("BTack"), 1, Ship->bLineTogether, true} },
			{ {TEXT("Ziel fuer alle"), TEXT("BTargetAll"), 0, false, bFoeIns}, {bAnyHold ? TEXT("Feuer frei") : TEXT("Feuer halten"), TEXT("BFireAll"), 0, bAnyHold, true}, {TEXT("Alle waehlen"), TEXT("BAll"), 0, false, true} } };
		static const TCHAR* GroupL[3] = { TEXT("Munition"), TEXT("Segel"), TEXT("Schiff") };
		static const TCHAR* LineL[4] = { TEXT("Linie"), TEXT("Abstand"), TEXT("Wenden"), TEXT("Alle") };
		const float Bh = 34.f * Sc, Pad = 7.f * Sc;
		auto DrawBar = [&](const TArray<TArray<FB>>& Gs, const TCHAR* const* Labels, float Y)
		{
			float W = Pad;
			TArray<TArray<float>> Ws;
			for (int32 g = 0; g < Gs.Num(); ++g)
			{
				float Lw, Lh; GetTextSize(Labels[g], Lw, Lh, Small, 1.0f * Sc);
				W += Lw + 8.f * Sc;
				TArray<float>& Row = Ws.AddDefaulted_GetRef();
				for (const FB& Bb : Gs[g]) { float Tw, Th; GetTextSize(Bb.L, Tw, Th, Font, 0.95f * Sc); Row.Add(Tw + 22.f * Sc); W += Tw + 22.f * Sc + 3.f * Sc; }
				W += 14.f * Sc;
			}
			float X = (Canvas->ClipX - W) * 0.5f;
			DrawPanel(X, Y, W, Bh + 2.f * Pad, 4.f);
			X += Pad;
			for (int32 g = 0; g < Gs.Num(); ++g)
			{
				float Lw, Lh; GetTextSize(Labels[g], Lw, Lh, Small, 1.0f * Sc);
				DrawText(Labels[g], BcDim, X, Y + Pad + (Bh - Lh) * 0.5f, Small, 1.0f * Sc);
				X += Lw + 8.f * Sc;
				for (int32 i = 0; i < Gs[g].Num(); ++i)
				{
					const FB& Bb = Gs[g][i];
					Button(X, Y + Pad, Ws[g][i], Bh, Bb.L, Bb.Id, Bb.Arg, Bb.bOn, Bb.bEn, 0.95f);
					X += Ws[g][i] + 3.f * Sc;
				}
				X += 14.f * Sc;
			}
		};
		const float Y1 = CardY - Bh - 2.f * Pad - 10.f * Sc;
		DrawBar(Groups, GroupL, Y1);
		DrawBar(LineGroups, LineL, Y1 - Bh - 2.f * Pad - 4.f * Sc);
	}

	// --- Detailtafel rechts: gewaehltes Schiff oder angeklickter Gegner ---
	{
		AAntilliaShip* D = Ship->CmdInspect.Get();
		if (D && !BcAlive(D)) D = nullptr;
		if (!D) { const TArray<AAntilliaShip*> Sel = Ship->GetCmdSelection(); D = Sel.Num() > 0 ? Sel[0] : nullptr; }
		if (D && D->Damage)
		{
			const bool bFoe = !D->IsPlayerSide();
			const UAntilliaShipDamage* Dm = D->Damage;
			const float W = 380.f * Sc, X = Canvas->ClipX - W - 14.f * Sc;
			float Y = 84.f * Sc;
			const float H0 = (bFoe ? 400.f : 470.f) * Sc;
			DrawPanel(X, Y, W, H0, 4.f);
			DrawRect(bFoe ? BcFoe : BcAcc, X, Y, W, 2.f * Sc);
			if (UTexture2D* Fl = BcFlag(D->Nation)) DrawTexture(Fl, X + 12.f * Sc, Y + 14.f * Sc, 42.f * Sc, 28.f * Sc, 0, 0, 1, 1);
			DrawText(D->ShipName.ToString(), BcInk, X + 64.f * Sc, Y + 8.f * Sc, Font, 1.15f * Sc);
			DrawText(D->FrameWood.IsNone() ? BcClassName(D) : FString::Printf(TEXT("%s  -  %s / %s"), *BcClassName(D), *D->FrameWood.ToString(), *D->PlankWood.ToString()), BcDim, X + 64.f * Sc, Y + 34.f * Sc, Small, 0.95f * Sc);
			Y += 58.f * Sc;
			// Seltenheit (bei Gegnern nur hier zu sehen)
			{
				const FLinearColor Rc = UAntilliaUpgrades::RarityColor(D->Rarity);
				const FString Rn = UAntilliaUpgrades::RarityName(D->Rarity);
				float Tw, Th; GetTextSize(Rn, Tw, Th, Small, 1.0f * Sc);
				DrawRect(FLinearColor(Rc.R, Rc.G, Rc.B, 0.25f), X + 12.f * Sc, Y, Tw + 20.f * Sc, Th + 8.f * Sc);
				DrawRect(Rc, X + 12.f * Sc, Y, 3.f * Sc, Th + 8.f * Sc);
				DrawText(Rn, UAntilliaUpgrades::RarityInk(D->Rarity), X + 22.f * Sc, Y + 4.f * Sc, Small, 1.0f * Sc);
				if (D->Items.Num() > 0) DrawText(FString::Printf(TEXT("%d Verbesserung%s"), D->Items.Num(), D->Items.Num() > 1 ? TEXT("en") : TEXT("")), BcDim, X + Tw + 44.f * Sc, Y + 4.f * Sc, Small, 1.0f * Sc);
				Y += Th + 18.f * Sc;
			}
			int32 Masts = 0;
			for (float Mh : Dm->MastHealth) if (Mh > 0.f) ++Masts;
			auto Row = [&](const FString& L, float F, const FLinearColor& C, const FString& V)
			{
				DrawText(L, BcDim, X + 12.f * Sc, Y, Small, 1.0f * Sc);
				Bar(X + 120.f * Sc, Y + 5.f * Sc, 170.f * Sc, 7.f * Sc, F, C);
				DrawText(V, BcInk, X + 300.f * Sc, Y, Small, 1.0f * Sc);
				Y += 24.f * Sc;
			};
			Row(TEXT("Rumpf"), Dm->GetHullFraction(), BcHull, FString::Printf(TEXT("%.0f %%"), Dm->GetHullFraction() * 100.f));
			Row(TEXT("Segel"), Dm->Sails, BcSail, FString::Printf(TEXT("%.0f %%"), Dm->Sails * 100.f));
			Row(TEXT("Masten"), Dm->MastHealth.Num() ? (float)Masts / Dm->MastHealth.Num() : 1.f, BcSail, FString::Printf(TEXT("%d/%d"), Masts, Dm->MastHealth.Num()));
			Row(TEXT("Besatzung"), Dm->MaxCrew > 0 ? (float)Dm->Crew / Dm->MaxCrew : 0.f, BcCrew, FString::Printf(TEXT("%d/%d"), Dm->Crew, Dm->MaxCrew));
			Row(TEXT("Moral"), Dm->Morale / 100.f, BcMorale, FString::Printf(TEXT("%.0f %%"), Dm->Morale));
			Row(TEXT("Wasser"), Dm->GetWaterFraction(), BcWater, FString::Printf(TEXT("%.0f %%"), Dm->GetWaterFraction() * 100.f));
			Row(TEXT("Ruder"), Dm->Rudder, BcHull, FString::Printf(TEXT("%.0f %%"), Dm->Rudder * 100.f));
			if (D->Gunnery)
			{
				for (int32 Sd = -1; Sd <= 1; Sd += 2)
				{
					const float Rm = D->Gunnery->GetReloadRemaining(Sd);
					Row(Sd < 0 ? TEXT("Laden Bb") : TEXT("Laden Stb"), D->Gunnery->GetLoadedFraction(Sd), BcReload, Rm > 0.05f ? FString::Printf(TEXT("%.1f s"), Rm) : FString(TEXT("bereit")));
				}
			}
			Y += 4.f * Sc;
			DrawText(FString::Printf(TEXT("%.1f kn  -  %s  -  %d Kanonen, %.0f-Pfuender"), D->SpeedKnots, *D->GetPointOfSailName().ToString(), D->GunCount, D->Gunnery ? D->Gunnery->Pounds : 0.f), BcInk, X + 12.f * Sc, Y, Small, 1.0f * Sc);
			Y += 22.f * Sc;
			if (!bFoe)
			{
				static const TCHAR* AmN[4] = { TEXT("Rundkugel"), TEXT("Kettenkugel"), TEXT("Kartaetsche"), TEXT("Doppelkugel") };
				static const TCHAR* SaN[3] = { TEXT("Beigedreht"), TEXT("Gefechtssegel"), TEXT("Volle Segel") };
				DrawText(FString::Printf(TEXT("%s  -  %s%s"), D->Gunnery ? AmN[(int32)D->Gunnery->Ammo] : TEXT("-"), SaN[(int32)D->CmdSails], D->bHoldFire ? TEXT("  -  Feuer gehalten") : TEXT("")), BcDim, X + 12.f * Sc, Y, Small, 1.0f * Sc);
				Y += 20.f * Sc;
				DrawText(D->GetOrderText(), BcGold, X + 12.f * Sc, Y, Small, 1.0f * Sc);
				Y += 22.f * Sc;
			}
			// Zustand
			FString Chips;
			if (Dm->bStruck) Chips += TEXT("Flagge gestrichen   ");
			if (D->IsBoarding()) Chips += TEXT("Enterkampf   ");
			if (Dm->Fire > 0.f) Chips += TEXT("Feuer an Bord   ");
			if (Dm->GetOpenLeaks() > 0) Chips += FString::Printf(TEXT("%d Lecks   "), Dm->GetOpenLeaks());
			if (Dm->Morale < 30.f) Chips += TEXT("Moral bricht");
			if (!Chips.IsEmpty()) DrawText(Chips, BcFoe, X + 12.f * Sc, Y, Small, 1.0f * Sc);
		}
	}

	// --- Hilfe ---
	if (!bHelpHidden)
	{
		const FString L1 = TEXT("Die Linie folgt dem Flaggschiff  -  Rechtsklick Meer: Kurs, Gegner: Angriff (Linie feuert mit)  -  Begleiter einzeln befehlen: geloest, Rechtsklick aufs Flaggschiff: zurueck in die Linie");
		const FString L2 = TEXT("Linksklick / 1-6: waehlen  -  Ziehen: Rahmen  -  Rechte Maustaste ziehen / WASD / Q,E / Rad: Kamera  -  F: folgen  -  Leertaste: Pause");
		float W1, H1, W2, H2; GetTextSize(L1, W1, H1, Small, 0.95f * Sc); GetTextSize(L2, W2, H2, Small, 0.95f * Sc);
		const float W = FMath::Max(W1, W2) + 20.f * Sc, Hh = H1 + H2 + 16.f * Sc;
		const float X = Canvas->ClipX - W - 14.f * Sc, Y = Canvas->ClipY - Hh - 14.f * Sc - (Fleet.Num() * (236.f + 8.f) * Sc + 14.f * Sc > Canvas->ClipX - W - 20.f * Sc ? 130.f * Sc : 0.f);
		Button(X, Y, W, Hh, TEXT(""), TEXT("Help"), 0);
		DrawText(L1, BcDim, X + 10.f * Sc, Y + 6.f * Sc, Small, 0.95f * Sc);
		DrawText(L2, BcDim, X + 10.f * Sc, Y + 8.f * Sc + H1, Small, 0.95f * Sc);
	}
}

// ---------------------------------------------------------------------------------------------
// Beute nach dem Sieg: Gold und Waren, Ausruestungsteile in Seltenheitsfarbe, Prisen behalten/verkaufen/versenken
// ---------------------------------------------------------------------------------------------
void AAntilliaShip::OpenLoot()
{
	UAntilliaUpgrades* Up = GetGameInstance()->GetSubsystem<UAntilliaUpgrades>();
	LootItems.Reset(); LootPick.Reset(); LootPrizes.Reset(); LootPrizeMode.Reset(); LootCargo.Reset(); LootGold = 0; LootLoaded.Reset(); LootTarget = 0;
	int32 FleetN = GetPlayerFleet().Num();
	static const FName Goods[] = { TEXT("sugar"), TEXT("rum"), TEXT("tobacco"), TEXT("coffee"), TEXT("cocoa"), TEXT("cotton"), TEXT("cloth"), TEXT("silver") };
	for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
	{
		AAntilliaShip* S = *It;
		if (S->IsPlayerSide() || !S->Damage) continue;
		const bool bSunk = S->Damage->bSinking || S->Damage->bExploded;
		if (!bSunk && !S->Damage->bStruck) continue;
		// Ausruestung: von Prisen alles, aus Wracks treibt ein Teil an
		for (const FShipItem& I : S->Items) if (!bSunk || FMath::FRand() < 0.3f) LootItems.Add(I);
		if (!bSunk) S->Items.Reset();
		if (Up && FMath::FRand() < 0.5f) { const FShipItem R = Up->RandomItem(UAntilliaUpgrades::RollRarity(0.2f)); if (!R.Key.IsNone()) LootItems.Add(R); }
		if (bSunk) { LootGold += FMath::RoundToInt(S->GunCount * FMath::FRandRange(5.f, 15.f)); continue; }
		LootGold += FMath::RoundToInt(S->GunCount * FMath::FRandRange(25.f, 60.f) + (S->ShipRole == TEXT("Trader") ? FMath::FRandRange(400.f, 1500.f) : 0.f));
		const FName G = Goods[FMath::RandRange(0, UE_ARRAY_COUNT(Goods) - 1)];
		LootCargo.FindOrAdd(G) += FMath::RandRange(5, G == TEXT("silver") ? 8 : 40);
		LootPrizes.Add(S);
		LootPrizeMode.Add(FleetN < 6 ? 0 : 1);
		if (FleetN < 6) ++FleetN;
	}
	LootPick.Init(1, LootItems.Num());
	bLootOpen = LootGold > 0 || LootItems.Num() > 0 || LootPrizes.Num() > 0;
	UE_LOG(LogTemp, Display, TEXT("[Beute] %d Taler, %d Warenposten, %d Ausruestungsteile, %d Prisen"), LootGold, LootCargo.Num(), LootItems.Num(), LootPrizes.Num());
}

void AAntilliaShip::OnLootButton(FName Id, int32 Arg)
{
	const TArray<AAntilliaShip*> Fleet = GetPlayerFleet();
	auto LoadGood = [&](FName G, AAntilliaShip* S)
	{
		int32* N = LootCargo.Find(G);
		if (!N || !S) return 0;
		const int32 T = S->LoadHold(G, *N);
		if (T > 0) { *N -= T; LootLoaded.FindOrAdd(G) += T; if (*N <= 0) LootCargo.Remove(G); }
		return T;
	};
	if (Id == TEXT("LootShip")) { LootTarget = Arg; return; }
	if (Id == TEXT("LootGood"))
	{
		TArray<FName> Ks; LootCargo.GetKeys(Ks); Ks.Sort(FNameLexicalLess());
		if (Ks.IsValidIndex(Arg) && Fleet.IsValidIndex(LootTarget) && LoadGood(Ks[Arg], Fleet[LootTarget]) == 0)
			BcToast(FString::Printf(TEXT("Laderaum der %s ist voll."), *Fleet[LootTarget]->ShipName.ToString()), FColor(240, 150, 110));
		return;
	}
	if (Id == TEXT("LootTakeAll"))
	{
		// Alles nehmen: Flaggschiff zuerst, dann die Begleiter; Ausruestung ganz
		TArray<FName> Ks; LootCargo.GetKeys(Ks);
		for (const FName& G : Ks) for (AAntilliaShip* S : Fleet) LoadGood(G, S);
		for (uint8& P : LootPick) P = 1;
		int32 Left = 0;
		for (const TPair<FName, int32>& G : LootCargo) Left += G.Value;
		if (Left > 0) BcToast(FString::Printf(TEXT("Laderaum voll: %d t bleiben zurueck."), Left), FColor(240, 150, 110));
		return;
	}
	if (Id == TEXT("LootItem") && LootPick.IsValidIndex(Arg)) LootPick[Arg] = LootPick[Arg] ? 0 : 1;
	else if (Id == TEXT("LootAll")) { const bool bAll = !LootPick.Contains(0); for (uint8& P : LootPick) P = bAll ? 0 : 1; }
	else if (Id == TEXT("LootPrize") && LootPrizeMode.IsValidIndex(Arg / 3))
	{
		const int32 Mode = Arg % 3;
		if (Mode == 0)
		{
			int32 Kept = GetPlayerFleet().Num();
			for (int32 i = 0; i < LootPrizeMode.Num(); ++i) if (i != Arg / 3 && LootPrizeMode[i] == 0) ++Kept;
			if (Kept >= 6) { BcToast(TEXT("Hoechstens 6 Schiffe in der Flotte."), FColor(240, 150, 110)); return; }
		}
		LootPrizeMode[Arg / 3] = (uint8)Mode;
	}
	else if (Id == TEXT("LootDone")) ApplyLoot();
}

void AAntilliaShip::ApplyLoot()
{
	UAntilliaEconomy* Eco = GetGameInstance()->GetSubsystem<UAntilliaEconomy>();
	UAntilliaCareer* Car = GetGameInstance()->GetSubsystem<UAntilliaCareer>();
	UAntilliaUpgrades* Up = GetGameInstance()->GetSubsystem<UAntilliaUpgrades>();
	UAntilliaBattle* B = GetGameInstance()->GetSubsystem<UAntilliaBattle>();
	if (!Eco) return;
	TArray<FString> Lines;
	int32 Gold = LootGold;
	// Geladene Waren liegen schon in den Schiffen; was nicht geladen wurde, bleibt zurueck
	for (const TPair<FName, int32>& G : LootLoaded) Lines.Add(FString::Printf(TEXT("%d %s"), G.Value, *BcGoodName(G.Key)));
	int32 Left = 0;
	for (const TPair<FName, int32>& G : LootCargo) Left += G.Value;
	if (Left > 0) Lines.Add(FString::Printf(TEXT("%d t zurueckgelassen (Laderaum voll)"), Left));
	int32 NItems = 0;
	for (int32 i = 0; i < LootItems.Num(); ++i) if (LootPick.IsValidIndex(i) && LootPick[i] && Up) { Up->Inventory.Add(LootItems[i]); ++NItems; }
	int32 Kept = 0, Sold = 0, Sunk = 0;
	for (int32 i = 0; i < LootPrizes.Num(); ++i)
	{
		AAntilliaShip* P = LootPrizes[i].Get();
		if (!P) continue;
		if (LootPrizeMode[i] == 0)
		{
			// Mit einer kleinen Prisenbesatzung in die eigene Flotte
			FAntilliaSavedShip O;
			AntilliaSaveShip(P, O);
			O.Location = P->GetActorLocation();
			O.Yaw = (float)P->GetActorRotation().Yaw;
			const int32 MaxC = P->Damage ? P->Damage->MaxCrew : 20;
			if (AAntilliaShip* N = SpawnSavedShip(O, false))
			{
				AntilliaApplyShipDamage(N, O);
				if (N->Damage) { N->Damage->bStruck = false; N->Damage->Crew = FMath::Max(8, FMath::RoundToInt(MaxC * 0.25f)); N->Damage->Morale = 60.f; }
				N->FleetIndex = GetPlayerFleet().Num();
				N->Items.Reset();
				N->ApplyUpgrades(false);
				++Kept;
				if (Car) Car->Prizes++;
			}
		}
		else if (LootPrizeMode[i] == 1) { Gold += FMath::RoundToInt(P->GetShipValue() * 0.6f); ++Sold; }
		else ++Sunk;
		P->Destroy();
	}
	Eco->Gold += Gold;
	FString Txt = FString::Printf(TEXT("Beute: %d Taler"), Gold);
	if (Lines.Num()) Txt += TEXT(", ") + FString::Join(Lines, TEXT(", "));
	if (NItems) Txt += FString::Printf(TEXT(", %d Ausruestungsteil%s ins Lager"), NItems, NItems > 1 ? TEXT("e") : TEXT(""));
	if (Kept + Sold + Sunk) Txt += FString::Printf(TEXT("\nPrisen: %d in die Flotte, %d verkauft, %d versenkt"), Kept, Sold, Sunk);
	if (B)
	{
		const FString Old = FString::Printf(TEXT("versenkt %d, als Prise genommen %d, gestrichen und zurueckgelassen %d"), RepSunk, RepPrize, RepStruck);
		const FString New = FString::Printf(TEXT("versenkt %d, als Prise genommen %d, gestrichen und zurueckgelassen %d"), RepSunk + Sunk, RepPrize + Kept + Sold, FMath::Max(0, RepStruck - Kept - Sold - Sunk));
		B->Report.ReplaceInline(*Old, *New);
		B->Report += TEXT("\n") + Txt;
	}
	bLootOpen = false;
	UE_LOG(LogTemp, Display, TEXT("[Beute] %s"), *Txt.Replace(TEXT("\n"), TEXT(" | ")));
}

void AAntilliaHUD::DrawLoot(AAntilliaShip* Ship)
{
	// Links die Beute, rechts die eigenen Schiffe mit freiem Laderaum; Prisen darunter
	const float Sc = Canvas->ClipY / 1080.f;
	UFont* Font = GEngine->GetMediumFont();
	UFont* Large = GEngine->GetLargeFont();
	UFont* Small = GEngine->GetSmallFont();
	UAntilliaUpgrades* Up = GetGameInstance()->GetSubsystem<UAntilliaUpgrades>();
	const TArray<AAntilliaShip*> Fleet = Ship->GetPlayerFleet();
	Ship->LootTarget = FMath::Clamp(Ship->LootTarget, 0, FMath::Max(0, Fleet.Num() - 1));
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.45f), 0, 0, Canvas->ClipX, Canvas->ClipY);
	const float W = FMath::Min(1400.f * Sc, Canvas->ClipX - 80.f * Sc);
	const float X = (Canvas->ClipX - W) * 0.5f;
	const float Top = 50.f * Sc, Hgt = Canvas->ClipY - 100.f * Sc;
	DrawPanel(X, Top, W, Hgt, 9.f);
	float Y = Top + 16.f * Sc;
	DrawText(TEXT("Sieg! Die Beute"), BcInk, X + 24.f * Sc, Y, Large, 1.8f * Sc);
	DrawText(FString::Printf(TEXT("%d Taler gehen in die Kasse"), Ship->LootGold), BcGold, X + 340.f * Sc, Y + 18.f * Sc, Font, 1.15f * Sc);
	Y += 64.f * Sc;
	const float LW = W * 0.62f, Lx = X + 24.f * Sc, Rx = X + LW + 20.f * Sc, RW = W - LW - 44.f * Sc;
	const float Y0 = Y;

	// --- Links: Waren ---
	DrawText(TEXT("Waren (anklicken: ins gewaehlte Schiff laden)"), BcDim, Lx, Y, Small, 1.05f * Sc);
	Y += 26.f * Sc;
	TArray<FName> Ks; Ship->LootCargo.GetKeys(Ks); Ks.Sort(FNameLexicalLess());
	if (Ks.Num() == 0) { DrawText(Ship->LootLoaded.Num() ? TEXT("alles verladen") : TEXT("keine Waren"), BcDim, Lx, Y, Font, 1.0f * Sc); Y += 34.f * Sc; }
	for (int32 i = 0; i < Ks.Num(); ++i)
	{
		Button(Lx, Y, LW - 48.f * Sc, 38.f * Sc, TEXT(""), TEXT("LootGood"), i, false);
		DrawText(FString::Printf(TEXT("%d t  %s"), Ship->LootCargo[Ks[i]], *BcGoodName(Ks[i])), BcInk, Lx + 12.f * Sc, Y + 8.f * Sc, Font, 1.05f * Sc);
		if (Fleet.IsValidIndex(Ship->LootTarget))
		{
			const FString To = FString::Printf(TEXT("-> %s"), *Fleet[Ship->LootTarget]->ShipName.ToString());
			float Tw, Th; GetTextSize(To, Tw, Th, Small, 1.0f * Sc);
			DrawText(To, BcDim, Lx + LW - 60.f * Sc - Tw, Y + 11.f * Sc, Small, 1.0f * Sc);
		}
		Y += 44.f * Sc;
	}
	Y += 8.f * Sc;

	// --- Links: Ausruestungsteile ---
	if (Ship->LootItems.Num() > 0 && Up)
	{
		DrawText(TEXT("Ausruestung (anklicken: mitnehmen oder liegen lassen; braucht kaum Platz)"), BcDim, Lx, Y, Small, 1.05f * Sc);
		Y += 26.f * Sc;
		const float Cw = (LW - 48.f * Sc - 2 * 10.f * Sc) / 3.f, Ch = 118.f * Sc;
		for (int32 i = 0; i < Ship->LootItems.Num() && i < 6; ++i)
		{
			const float Cx = Lx + (i % 3) * (Cw + 10.f * Sc), Cy = Y + (i / 3) * (Ch + 10.f * Sc);
			const bool bOn = Ship->LootPick.IsValidIndex(i) && Ship->LootPick[i];
			DrawItemCard(Cx, Cy, Cw, Ch, Ship->LootItems[i], TEXT("LootItem"), i, bOn ? TEXT("wird mitgenommen") : TEXT("bleibt liegen"));
			if (!bOn) DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.35f), Cx, Cy, Cw, Ch);
		}
		Y += ((FMath::Min(Ship->LootItems.Num(), 6) + 2) / 3) * (Ch + 10.f * Sc);
	}

	// --- Rechts: eigene Schiffe ---
	float Ry = Y0;
	DrawText(TEXT("Deine Schiffe (Ziel waehlen)"), BcDim, Rx, Ry, Small, 1.05f * Sc);
	Ry += 26.f * Sc;
	for (int32 i = 0; i < Fleet.Num(); ++i)
	{
		const AAntilliaShip* S = Fleet[i];
		Button(Rx, Ry, RW, 64.f * Sc, TEXT(""), TEXT("LootShip"), i, i == Ship->LootTarget);
		DrawRect(UAntilliaUpgrades::RarityColor(S->Rarity), Rx, Ry, 3.f * Sc, 64.f * Sc);
		DrawText(S->ShipName.ToString() + (i == 0 ? TEXT("  (Flaggschiff)") : TEXT("")), BcInk, Rx + 12.f * Sc, Ry + 6.f * Sc, Font, 1.0f * Sc);
		const int32 Cap = S->GetHoldCapacity(), Used = S->GetHoldUsed();
		DrawText(FString::Printf(TEXT("%s  -  frei %d von %d t"), *BcClassName(S), Cap - Used, Cap), Cap - Used <= 0 ? BcFoe * 0.5f : BcDim, Rx + 12.f * Sc, Ry + 32.f * Sc, Small, 1.0f * Sc);
		DrawRect(BcLine, Rx + 12.f * Sc, Ry + 54.f * Sc, RW - 24.f * Sc, 3.f * Sc);
		DrawRect(BcGold, Rx + 12.f * Sc, Ry + 54.f * Sc, (RW - 24.f * Sc) * FMath::Clamp(Cap > 0 ? (float)Used / Cap : 0.f, 0.f, 1.f), 3.f * Sc);
		Ry += 70.f * Sc;
	}
	Button(Rx, Ry + 6.f * Sc, RW, 44.f * Sc, TEXT("Alles nehmen"), TEXT("LootTakeAll"), 0, false, true, 1.1f);
	Ry += 60.f * Sc;
	Y = FMath::Max(Y, Ry) + 10.f * Sc;

	// --- Unten: Prisen ---
	if (Ship->LootPrizes.Num() > 0)
	{
		DrawRect(BcLine, Lx, Y, W - 48.f * Sc, 1.f);
		Y += 10.f * Sc;
		DrawText(TEXT("Prisen"), BcDim, Lx, Y, Small, 1.05f * Sc);
		Y += 26.f * Sc;
		for (int32 i = 0; i < Ship->LootPrizes.Num(); ++i)
		{
			const AAntilliaShip* P = Ship->LootPrizes[i].Get();
			if (!P) continue;
			DrawRect(UAntilliaUpgrades::RarityColor(P->Rarity), Lx, Y, 3.f * Sc, 40.f * Sc);
			DrawText(FString::Printf(TEXT("%s  -  %s"), *P->ShipName.ToString(), *BcClassName(P)), BcInk, Lx + 12.f * Sc, Y + 2.f * Sc, Font, 1.0f * Sc);
			DrawText(FString::Printf(TEXT("%s  -  Rumpf %.0f %%  -  %d Kanonen  -  %d t Laderaum"), *UAntilliaUpgrades::RarityName(P->Rarity), P->Damage ? P->Damage->GetHullFraction() * 100.f : 0.f, P->GunCount, P->GetHoldCapacity()),
				UAntilliaUpgrades::RarityInk(P->Rarity), Lx + 12.f * Sc, Y + 22.f * Sc, Small, 0.95f * Sc);
			const uint8 M = Ship->LootPrizeMode.IsValidIndex(i) ? Ship->LootPrizeMode[i] : 1;
			const float Bx = X + W - 24.f * Sc - 3 * 170.f * Sc;
			Button(Bx, Y + 2.f * Sc, 164.f * Sc, 36.f * Sc, TEXT("In die Flotte"), TEXT("LootPrize"), i * 3 + 0, M == 0);
			Button(Bx + 170.f * Sc, Y + 2.f * Sc, 164.f * Sc, 36.f * Sc, FString::Printf(TEXT("Verkaufen (%d)"), FMath::RoundToInt(P->GetShipValue() * 0.6f)), TEXT("LootPrize"), i * 3 + 1, M == 1);
			Button(Bx + 340.f * Sc, Y + 2.f * Sc, 164.f * Sc, 36.f * Sc, TEXT("Versenken"), TEXT("LootPrize"), i * 3 + 2, M == 2);
			Y += 48.f * Sc;
		}
		DrawText(TEXT("Hoechstens 6 Schiffe in der Flotte. Uebernommene Prisen segeln mit einer kleinen Prisenbesatzung."), BcDim, Lx, Y, Small, 0.95f * Sc);
	}
	int32 Left = 0;
	for (const TPair<FName, int32>& G : Ship->LootCargo) Left += G.Value;
	if (Left > 0 && Ship->LootLoaded.Num() > 0) DrawText(FString::Printf(TEXT("%d t passen nicht mehr in den Laderaum und bleiben zurueck."), Left), BcFoe * 0.5f, Lx, Top + Hgt - 50.f * Sc, Font, 1.0f * Sc);
	Button(X + W - 284.f * Sc, Top + Hgt - 70.f * Sc, 260.f * Sc, 50.f * Sc, TEXT("Weiter"), TEXT("LootDone"), 0, true, true, 1.2f);
}
