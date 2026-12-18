// Begegnung auf der Weltkarte und geladenes Gefecht.
// - Kommt ein feindliches Schiff (oder eines, das der Spieler verfolgt) nahe, haelt die Zeit fast an und ein Pergament fragt:
//   A angreifen, F ausweichen versuchen (Chance nach Fahrt beider Seiten, Nacht hilft), Esc vorbeisegeln (nur ohne Feindschaft).
// - Angreifen: Flotte speichern, dieselbe Karte als Gefecht neu laden (Kueste, Wind, Zeit wie eben), Gegner mit ihrem
//   Zustand an ihrer Stelle einsetzen. Im Gefecht gilt alles, was das Gefechtssystem kann.
// - Ende: kein Gegner mehr kampffaehig (Sieg; Prisen mit T nehmen), Gegner entkommen (alle ueber 5 km), eigene Flucht
//   (L, wenn kein Gegner unter 3 km) oder alle eigenen Schiffe verloren. Bericht, dann zurueck zur Weltkarte.

#include "AntilliaShip.h"
#include "AntilliaHUD.h"
#include "AntilliaBattle.h"
#include "AntilliaShipDamage.h"
#include "AntilliaCareer.h"
#include "AntilliaEconomy.h"
#include "AntilliaPort.h"
#include "AntilliaTimeOfDay.h"
#include "AntilliaTypes.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"
#include "AntilliaWorldTerrain.h"

namespace
{
	constexpr float EncounterHostileCm = 150000.f; // 1,5 km
	constexpr float EncounterFollowCm = 90000.f;   // wer verfolgt wird: 900 m
	constexpr float GroupCm = 250000.f;            // Begleiter im Verband
	constexpr float FleeCm = 500000.f;             // ueber 5 km: aus dem Gefecht entkommen
	constexpr float LeaveCm = 300000.f;            // Gefecht verlassen, wenn kein Gegner unter 3 km

	bool Active(const AAntilliaShip* S) { return S && S->Damage && !S->Damage->IsOutOfAction(); }

	bool IsSpared(UAntilliaBattle* B, const AAntilliaShip* S)
	{
		if (!B || !S) return false;
		const double* Until = B->Spared.Find(S->GetName());
		return Until && FPlatformTime::Seconds() < *Until;
	}
}

TArray<AAntilliaShip*> AAntilliaShip::GetEncounterGroup() const
{
	TArray<AAntilliaShip*> G;
	AAntilliaShip* E = EncounterShip.Get();
	if (!E) return G;
	G.Add(E);
	for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
	{
		AAntilliaShip* S = *It;
		if (S == E || S->IsPlayerSide() || !Active(S)) continue;
		if (S->Nation != E->Nation || S->ShipRole != E->ShipRole) continue;
		if (FVector::Dist2D(S->GetActorLocation(), E->GetActorLocation()) < GroupCm) G.Add(S);
	}
	return G;
}

bool AAntilliaShip::IsEncounterHostile() const
{
	const AAntilliaShip* E = EncounterShip.Get();
	return E && UAntilliaCareer::AreHostile(this, E);
}

float AAntilliaShip::GetEscapeChance() const
{
	// Langsamstes eigenes Schiff gegen schnellstes fremdes (Hoechstfahrt nach Klasse und Schaeden)
	float Mine = 99.f, Theirs = 0.f;
	TArray<AAntilliaShip*> Fleet = GetPlayerFleet();
	if (Fleet.Num() == 0) Fleet.Add(const_cast<AAntilliaShip*>(this));
	for (const AAntilliaShip* S : Fleet) Mine = FMath::Min(Mine, S->MaxSpeedKnots * S->Mods.Speed * (S->Damage ? S->Damage->GetSpeedFactor() : 1.f));
	for (const AAntilliaShip* S : GetEncounterGroup()) Theirs = FMath::Max(Theirs, S->MaxSpeedKnots * S->Mods.Speed * (S->Damage ? S->Damage->GetSpeedFactor() : 1.f));
	float P = 0.5f + (Mine / FMath::Max(Theirs, 1.f) - 1.f) * 1.6f;
	// Nachts verliert man sich leichter aus den Augen
	for (TActorIterator<AAntilliaTimeOfDay> It(GetWorld()); It; ++It) { if (It->Hour < 5.f || It->Hour > 19.5f) P += 0.2f; break; }
	P += Mods.Evasion * 0.005f; // Ausweichen/Tarnung aus der Ausruestung
	return FMath::Clamp(P, 0.05f, 0.95f);
}

void AAntilliaShip::CheckEncounter(float Dt)
{
	if (!IsWorldMap() || !IsPlayerControlled() || bPortOpen || EncounterShip.IsValid() || !Damage || Damage->IsOutOfAction()) return;
	EncounterCheck -= Dt;
	if (EncounterCheck > 0.f) return;
	EncounterCheck = 0.4f;
	UAntilliaBattle* B = GetGameInstance()->GetSubsystem<UAntilliaBattle>();
	AAntilliaShip* Best = nullptr;
	float BestD = TNumericLimits<float>::Max();
	for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
	{
		AAntilliaShip* S = *It;
		if (S == this || S->IsPlayerSide() || !Active(S) || IsSpared(B, S) || S->GetSightAlpha() < 0.5f) continue; // nur gesichtete Schiffe
		const bool bFollow = FollowShip.Get() == S;
		const bool bHostile = UAntilliaCareer::AreHostile(this, S);
		if (!bFollow && !bHostile) continue;
		const float D = (float)FVector::Dist2D(S->GetActorLocation(), GetActorLocation());
		if (D < (bFollow ? FMath::Max(EncounterFollowCm, bHostile ? EncounterHostileCm : 0.f) : EncounterHostileCm) && D < BestD) { BestD = D; Best = S; }
	}
	if (!Best) return;
	EncounterShip = Best;
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 0.02f);
	UE_LOG(LogTemp, Display, TEXT("[Begegnung] %s (%s, %s) auf %.0f m, %s, Ausweichen %.0f %%"), *Best->ShipName.ToString(), *Best->ShipRole.ToString(), *Best->Nation.ToString(),
		BestD / 100.f, IsEncounterHostile() ? TEXT("feindlich") : TEXT("neutral"), GetEscapeChance() * 100.f);
}

bool AAntilliaShip::HandleEncounterInput(APlayerController* PC)
{
	AAntilliaShip* E = EncounterShip.Get();
	if (!E) return false;
	UAntilliaBattle* B = GetGameInstance()->GetSubsystem<UAntilliaBattle>();
	UAntilliaEconomy* Eco = GetGameInstance()->GetSubsystem<UAntilliaEconomy>();
	auto Close = [&](double SpareSec)
	{
		for (AAntilliaShip* S : GetEncounterGroup()) B->Spared.Add(S->GetName(), FPlatformTime::Seconds() + SpareSec);
		EncounterShip = nullptr;
		if (FollowShip.Get() == E) { FollowShip = nullptr; bHasCourse = false; }
		UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1.f);
	};
	const bool bHostile = IsEncounterHostile();
	if (PC->WasInputKeyJustPressed(EKeys::A)) { StartBattle(); return true; }
	if (bHostile && PC->WasInputKeyJustPressed(EKeys::F))
	{
		const float P = GetEscapeChance();
		if (FMath::FRand() < P)
		{
			// Ausgewichen: die anderen geben die Jagd fuer eine Weile auf
			for (AAntilliaShip* S : GetEncounterGroup()) S->ChaseIgnore.Add(this, 900.f);
			if (Eco) Eco->LastTradeText = FString::Printf(TEXT("Ausgewichen: die %s verliert dich aus den Augen."), *E->ShipName.ToString());
			if (GEngine) GEngine->AddOnScreenDebugMessage(26, 6.f, FColor(240, 210, 120), FString::Printf(TEXT("Ausgewichen: die %s verliert dich aus den Augen."), *E->ShipName.ToString()));
			UE_LOG(LogTemp, Display, TEXT("[Begegnung] ausgewichen (Chance %.0f %%)"), P * 100.f);
			Close(240.0);
		}
		else
		{
			if (GEngine) GEngine->AddOnScreenDebugMessage(26, 6.f, FColor(240, 150, 110), TEXT("Ausweichen misslungen: sie holen auf - klar Schiff zum Gefecht!"));
			UE_LOG(LogTemp, Display, TEXT("[Begegnung] Ausweichen misslungen (Chance %.0f %%) -> Gefecht"), P * 100.f);
			StartBattle();
		}
		return true;
	}
	if (!bHostile && (PC->WasInputKeyJustPressed(EKeys::Escape) || PC->WasInputKeyJustPressed(EKeys::V)))
	{
		Close(180.0);
		return true;
	}
	return true;
}

void AAntilliaShip::StartBattle()
{
	UAntilliaBattle* B = GetGameInstance()->GetSubsystem<UAntilliaBattle>();
	UAntilliaCareer* Car = GetGameInstance()->GetSubsystem<UAntilliaCareer>();
	UAntilliaEconomy* Eco = GetGameInstance()->GetSubsystem<UAntilliaEconomy>();
	AAntilliaShip* E = EncounterShip.Get();
	if (!B || !E || !Car || !Eco) return;
	// Wer Neutrale angreift, wird von deren Nation gejagt
	if (!UAntilliaCareer::AreHostile(this, E)) Car->OnPlayerAttacked(E->Nation);
	B->Enemies.Reset(); B->EnemyNations.Reset(); B->EnemyRoles.Reset();
	FString Txt;
	for (AAntilliaShip* S : GetEncounterGroup())
	{
		FAntilliaSavedShip& O = B->Enemies.AddDefaulted_GetRef();
		AntilliaSaveShip(S, O);
		B->EnemyNations.Add(S->Nation);
		B->EnemyRoles.Add(S->ShipRole);
		Txt += (Txt.IsEmpty() ? TEXT("") : TEXT(", ")) + S->ShipName.ToString();
	}
	B->EnemyText = Txt;
	B->Center = (FVector2D(GetActorLocation()) + FVector2D(E->GetActorLocation())) * 0.5f;
	B->EnemyBearing = (float)(E->GetActorLocation() - GetActorLocation()).Rotation().Yaw;
	B->Gold0 = Eco->Gold;
	B->Prizes0 = Car->Prizes;
	B->Crew0 = GetFleetMen();
	B->Ships0 = FMath::Max(1, GetPlayerFleet().Num());
	B->End = EBattleEnd::None;
	B->Report.Reset();
	B->WorldMap = GetWorld()->GetOutermost()->GetName();
	B->WorldMap.RemoveFromStart(GetWorld()->StreamingLevelsPrefix);
	bBattleSetupDone = true; // erst in der neu geladenen Karte aufstellen
	EncounterShip = nullptr;
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1.f);
	SaveGameState(TEXT("Vor dem Gefecht"));
	B->bActive = true;
	B->bReturning = false;
	UE_LOG(LogTemp, Display, TEXT("[Gefecht] laden: %s gegen %s, Karte %s"), *ShipName.ToString(), *Txt, *B->WorldMap);
	UGameplayStatics::OpenLevel(this, FName(*B->WorldMap));
}

void AAntilliaShip::SetupBattle()
{
	UAntilliaBattle* B = GetGameInstance()->GetSubsystem<UAntilliaBattle>();
	// Kein anderer Seeverkehr im Gefecht
	for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It) if (!It->IsPlayerSide() && *It != this) It->Destroy();
	// Nur in tiefem Wasser aufstellen (mindestens 15 m): vorher lag ein Begleiter vom ersten Augenblick an auf Grund
	AAntilliaWorldTerrain* TrD = WorldTerrain.Get();
	if (!TrD) for (TActorIterator<AAntilliaWorldTerrain> It(GetWorld()); It; ++It) { TrD = *It; WorldTerrain = *It; break; }
	auto IsDeep = [TrD](const FVector2D& P) { return !TrD || TrD->GetHeightAt(P) < TrD->SeaLevel - 1500.f; };
	auto FindDeep = [&IsDeep](const FVector2D& P, const FVector2D& Around, float MinR) -> FVector2D
	{
		if (IsDeep(P) && FVector2D::Distance(P, Around) >= MinR) return P;
		const FVector2D Rel0 = (P - Around).IsNearlyZero() ? FVector2D(1.f, 0.f) : (P - Around).GetSafeNormal();
		const float R0 = FMath::Max(MinR, (float)FVector2D::Distance(P, Around));
		for (int32 Ring = 0; Ring < 6; ++Ring)
			for (int32 k = 0; k < 24; ++k)
			{
				const FVector2D Q = Around + Rel0.GetRotated(15.f * ((k + 1) / 2) * ((k & 1) ? -1.f : 1.f)) * (R0 + Ring * 20000.f);
				if (IsDeep(Q)) return Q;
			}
		return P;
	};
	{
		// Flaggschiff selbst, dann die Begleiter hinter ihm
		const FVector2D P0 = FindDeep(FVector2D(GetActorLocation()), FVector2D(GetActorLocation()), 0.f);
		SetActorLocation(FVector(P0.X, P0.Y, GetActorLocation().Z));
		for (AAntilliaShip* F : GetPlayerFleet())
		{
			if (F == this) continue;
			const FVector2D Pf = FindDeep(FVector2D(F->GetActorLocation()), P0, 8000.f);
			F->SetActorLocation(FVector(Pf.X, Pf.Y, F->GetActorLocation().Z));
		}
	}
	const FVector2D Me(GetActorLocation());
	for (int32 i = 0; i < B->Enemies.Num(); ++i)
	{
		FAntilliaSavedShip O = B->Enemies[i];
		// Mindestens 1,2 km Abstand zum Anfang, damit sich beide Seiten aufstellen koennen
		FVector2D P(O.Location);
		const FVector2D Off = P - Me;
		if (Off.Size() < 120000.f) P = Me + (Off.IsNearlyZero() ? FVector2D(FRotator(0.f, B->EnemyBearing, 0.f).Vector()) : Off.GetSafeNormal()) * (130000.f + i * 20000.f);
		// Nicht auf Land oder Untiefen: im Kreis um den Spieler weiterdrehen, bis Wasser
		P = FindDeep(P, Me, 120000.f);
		O.Location = FVector(P.X, P.Y, O.Location.Z);
		if (AAntilliaShip* N = SpawnSavedShip(O, false, B->EnemyNations.IsValidIndex(i) ? B->EnemyNations[i] : FName(TEXT("PIR")), B->EnemyRoles.IsValidIndex(i) ? B->EnemyRoles[i] : FName(TEXT("Pirate"))))
		{
			AntilliaApplyShipDamage(N, O);
			N->Sails = ESailSetting::Battle;
		}
	}
	// Eigene Flotte gefechtsklar
	for (AAntilliaShip* F : GetPlayerFleet()) { F->bAnchored = false; F->bTowing = false; if (F->Sails == ESailSetting::Full) F->Sails = ESailSetting::Battle; }
	bHasCourse = false;
	FollowShip = nullptr; FollowPort = nullptr;
	BattleTime = 0.f;
	UE_LOG(LogTemp, Display, TEXT("[Gefecht] aufgestellt: %d eigene, %d Gegner (%s)"), GetPlayerFleet().Num(), B->Enemies.Num(), *B->EnemyText);
	if (GEngine) GEngine->AddOnScreenDebugMessage(26, 8.f, FColor(240, 210, 120), FString::Printf(TEXT("Gefecht: %s. Klar Schiff zum Gefecht!"), *B->EnemyText));
}

FString AAntilliaShip::GetBattleStatus() const
{
	int32 Fight = 0, Struck = 0, Fled = 0;
	float Nearest = TNumericLimits<float>::Max();
	const TArray<AAntilliaShip*> Fleet = GetPlayerFleet();
	for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
	{
		const AAntilliaShip* S = *It;
		if (S->IsPlayerSide() || !S->Damage || S->Damage->bSinking) continue;
		if (S->Damage->bStruck) { ++Struck; continue; }
		float D = TNumericLimits<float>::Max();
		for (const AAntilliaShip* F : Fleet) D = FMath::Min(D, (float)FVector::Dist2D(F->GetActorLocation(), S->GetActorLocation()));
		if (D > FleeCm) { ++Fled; continue; }
		++Fight;
		Nearest = FMath::Min(Nearest, D);
	}
	FString Out = FString::Printf(TEXT("Gefecht   |   Gegner kampffaehig %d, gestrichen %d, entkommen %d"), Fight, Struck, Fled);
	if (Fight > 0) Out += FString::Printf(TEXT("   |   naechster %.1f km"), Nearest / 100000.f);
	if (Fight == 0) Out += Struck > 0 ? TEXT("   |   T: Prise nehmen   Eingabe: Gefecht beenden") : TEXT("   |   Eingabe: Gefecht beenden");
	else if (Nearest > LeaveCm) Out += TEXT("   |   L: Gefecht verlassen");
	return Out;
}

bool AAntilliaShip::BattleTick(APlayerController* PC, float Dt)
{
	UAntilliaBattle* B = GetGameInstance()->GetSubsystem<UAntilliaBattle>();
	if (!B || !B->bActive) return false;
	if (bBattleResult)
	{
		if (PC->WasInputKeyJustPressed(EKeys::Enter) || PC->WasInputKeyJustPressed(EKeys::SpaceBar)) { if (bLootOpen) OnLootButton(TEXT("LootDone"), 0); else ReturnToWorld(); }
		SetMouseMode(PC, true);
		float Mx = 0.f, My = 0.f;
		if (PC->WasInputKeyJustReleased(EKeys::LeftMouseButton) && PC->GetMousePosition(Mx, My))
			if (AAntilliaHUD* H = Cast<AAntilliaHUD>(PC->GetHUD())) if (const AAntilliaHUD::FHudButton* Bt = H->HitButton(FVector2D(Mx, My))) { if (Bt->Id == TEXT("BReturn")) ReturnToWorld(); else if (Bt->Id.ToString().StartsWith(TEXT("Loot"))) OnLootButton(Bt->Id, Bt->Arg); }
		return true;
	}
	if (!bBattleSetupDone)
	{
		// Erst nach dem Laden der Flotte (der Spielstand wird kurz nach dem Start geladen)
		if (GetWorld()->GetTimeSeconds() < 2.5f) return false;
		bBattleSetupDone = true;
		SetupBattle();
		return false;
	}
	BattleTime += Dt;
	// Lage: kampffaehige Gegner in Reichweite
	int32 Fight = 0, Struck = 0;
	float Nearest = TNumericLimits<float>::Max();
	const TArray<AAntilliaShip*> Fleet = GetPlayerFleet();
	for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
	{
		const AAntilliaShip* S = *It;
		if (S->IsPlayerSide() || !S->Damage || S->Damage->bSinking) continue;
		if (S->Damage->bStruck) { ++Struck; continue; }
		float D = TNumericLimits<float>::Max();
		for (const AAntilliaShip* F : Fleet) D = FMath::Min(D, (float)FVector::Dist2D(F->GetActorLocation(), S->GetActorLocation()));
		if (D > FleeCm) continue;
		++Fight;
		Nearest = FMath::Min(Nearest, D);
	}
	const bool bEnter = PC->WasInputKeyJustPressed(EKeys::Enter);
	if (Fight == 0 && BattleTime > 3.f && bEnter) { EndBattle((uint8)(Struck > 0 || BattleTime > 0.f ? EBattleEnd::Victory : EBattleEnd::EnemyFled)); return true; }
	if (Fight > 0 && Nearest > LeaveCm && PC->WasInputKeyJustPressed(EKeys::L)) { EndBattle((uint8)EBattleEnd::Escaped); return true; }
	return false;
}

void AAntilliaShip::EndBattle(uint8 How)
{
	UAntilliaBattle* B = GetGameInstance()->GetSubsystem<UAntilliaBattle>();
	UAntilliaCareer* Car = GetGameInstance()->GetSubsystem<UAntilliaCareer>();
	UAntilliaEconomy* Eco = GetGameInstance()->GetSubsystem<UAntilliaEconomy>();
	if (!B || bBattleResult) return;
	B->End = (EBattleEnd)How;
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1.f);
	int32 Sunk = 0, Struck = 0, Away = 0;
	for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
	{
		const AAntilliaShip* S = *It;
		if (S->IsPlayerSide() || !S->Damage) continue;
		if (S->Damage->bSinking || S->Damage->bExploded) ++Sunk; else if (S->Damage->bStruck) ++Struck; else ++Away;
	}
	const int32 PrizesTaken = Car ? Car->Prizes - B->Prizes0 : 0;
	Sunk += 0; // gesunkene, die schon fort sind, zaehlen ueber die Anfangszahl
	const int32 Gone = FMath::Max(0, B->Enemies.Num() - (Sunk + Struck + Away) - PrizesTaken);
	Sunk += Gone;
	const int32 Ships = How == (uint8)EBattleEnd::Defeat ? 0 : GetPlayerFleet().Num();
	const int32 PrizeCrew = Car ? Car->PrizeCrewAway : 0;
	const int32 MenLost = FMath::Max(0, B->Crew0 - (How == (uint8)EBattleEnd::Defeat ? 0 : GetFleetMen() + PrizeCrew));
	static const TCHAR* Titles[] = { TEXT("Gefecht"), TEXT("Sieg"), TEXT("Entkommen"), TEXT("Der Gegner ist entkommen"), TEXT("Niederlage") };
	B->Report = FString::Printf(TEXT("%s\nGegner: %s\nversenkt %d, als Prise genommen %d, gestrichen und zurueckgelassen %d, entkommen %d\nEigene Verluste: %d Mann (gefallen, verwundet oder gefangen), %d von %d Schiffen verloren%s\nBeute: %d Taler"),
		Titles[FMath::Clamp<int32>(How, 0, 4)], *B->EnemyText, Sunk, PrizesTaken, Struck, Away, MenLost, B->Ships0 - Ships, B->Ships0, PrizeCrew > 0 ? *FString::Printf(TEXT(", %d Mann als Prisenbesatzung"), PrizeCrew) : TEXT(""), Eco ? FMath::Max(0, Eco->Gold - B->Gold0) : 0);
	RepSunk = Sunk; RepPrize = PrizesTaken; RepStruck = Struck;
	bBattleResult = true;
	if (How != (uint8)EBattleEnd::Defeat) OpenLoot();
	if (bLootOpen) B->Report.ReplaceInline(*FString::Printf(TEXT("\nBeute: %d Taler"), Eco ? FMath::Max(0, Eco->Gold - B->Gold0) : 0), TEXT(""));
	UE_LOG(LogTemp, Display, TEXT("[Gefecht] Ende nach %.0f s: %s"), BattleTime, *B->Report.Replace(TEXT("\n"), TEXT(" | ")));
}

void AAntilliaShip::ReturnToWorld()
{
	UAntilliaBattle* B = GetGameInstance()->GetSubsystem<UAntilliaBattle>();
	if (!B) return;
	const bool bLost = B->End == EBattleEnd::Defeat;
	// Flotte mit Schaeden, Verlusten und Prisen in den Spielstand; bei einer Niederlage beginnt man neu
	if (!bLost) SaveGameState(TEXT("Nach dem Gefecht"));
	B->bActive = false;
	B->bReturning = true;
	bBattleResult = false;
	UE_LOG(LogTemp, Display, TEXT("[Gefecht] zurueck zur Weltkarte (%s)"), bLost ? TEXT("Neubeginn") : TEXT("Spielstand nach dem Gefecht"));
	UGameplayStatics::OpenLevel(this, FName(*B->WorldMap));
}

void AAntilliaShip::EncounterTest(APlayerController* PC)
{
	// -AntilliaEncounterTest: Pirat nahe heranholen; Begegnung; Angriff; im Gefecht nach 25 s alle Gegner streichen lassen,
	// Prise nehmen, Gefecht beenden, zurueck zur Weltkarte
	static const bool bTest = FParse::Param(FCommandLine::Get(), TEXT("AntilliaEncounterTest"));
	if (!bTest || !IsPlayerControlled()) return;
	UAntilliaBattle* B = GetGameInstance()->GetSubsystem<UAntilliaBattle>();
	const float T = GetWorld()->GetTimeSeconds();
	if (!IsBattleMode() && !B->bReturning)
	{
		if (!B->Report.IsEmpty() && EncounterTestStep == 0 && T > 6.f) { ++EncounterTestStep; FScreenshotRequest::RequestScreenshot(TEXT("enc_zurueck"), true, false); }
		if (!B->Report.IsEmpty() && EncounterTestStep == 1 && T > 10.f) { ++EncounterTestStep; UE_LOG(LogTemp, Display, TEXT("[Test] zurueck auf der Weltkarte: %s, Kasse und Flotte wie nach dem Gefecht"), *DescribeGameState()); PC->ConsoleCommand(TEXT("quit")); }
		if (EncounterTestStep == 0 && T > 5.f && B->Report.IsEmpty())
		{
			// Einen Piraten 1 km querab spawnen (wie aus dem Seeverkehr)
			UAntilliaCareer* Car = GetGameInstance()->GetSubsystem<UAntilliaCareer>();
			FAntilliaSavedShip O;
			O.ShipClass = TEXT("schooner");
			O.Name = TEXT("Schwarze Moewe");
			O.Officers = -1;
			O.Location = GetActorLocation() + GetActorRightVector() * 100000.f;
			O.Yaw = (float)GetActorRotation().Yaw + 180.f;
			if (AAntilliaShip* P = SpawnSavedShip(O, false, TEXT("PIR"), TEXT("Pirate"))) UE_LOG(LogTemp, Display, TEXT("[Test] Pirat %s gesetzt"), *P->ShipName.ToString());
			(void)Car;
			++EncounterTestStep;
		}
		else if (EncounterTestStep == 1 && EncounterShip.IsValid())
		{
			TestShotTime = FPlatformTime::Seconds();
			FScreenshotRequest::RequestScreenshot(TEXT("enc_begegnung"), true, false);
			UE_LOG(LogTemp, Display, TEXT("[Test] Begegnung offen: %s, feindlich %d, Chance %.0f %%"), *EncounterShip->ShipName.ToString(), IsEncounterHostile() ? 1 : 0, GetEscapeChance() * 100.f);
			++EncounterTestStep;
		}
		else if (EncounterTestStep == 2 && FPlatformTime::Seconds() > TestShotTime + 3.0)
		{
			++EncounterTestStep;
			StartBattle();
		}
		return;
	}
	if (IsBattleMode())
	{
		if (EncounterTestStep < 10 && bBattleSetupDone) EncounterTestStep = 10;
		static bool bShotB = false; if (EncounterTestStep == 10 && T > 18.f && !bShotB) { bShotB = true; FScreenshotRequest::RequestScreenshot(TEXT("enc_gefecht"), true, false); }
		if (EncounterTestStep == 10 && T > 25.f)
		{
			for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
			{
				if (It->IsPlayerSide() || !It->Damage) continue;
				It->Damage->Morale = 0.f; It->Damage->bStruck = true; It->Damage->Casualty(It->Damage->Crew / 3);
				It->SetActorLocation(GetActorLocation() + GetActorRightVector() * 30000.f);
			}
			UE_LOG(LogTemp, Display, TEXT("[Test] Gegner gestrichen: %s"), *GetBattleStatus());
			++EncounterTestStep;
		}
		else if (EncounterTestStep == 11 && T > 27.f)
		{
			for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It) if (!It->IsPlayerSide() && It->Damage && It->Damage->bStruck && !It->Damage->bSinking) { TakePrize(*It); break; }
			++EncounterTestStep;
		}
		else if (EncounterTestStep == 12 && T > 30.f)
		{
			EndBattle((uint8)EBattleEnd::Victory);
			++EncounterTestStep;
		}
		else if (EncounterTestStep == 13 && T > 31.f && TestShotTime == 0.0) { TestShotTime = 1.0; FScreenshotRequest::RequestScreenshot(TEXT("enc_bericht"), true, false); }
		else if (EncounterTestStep == 13 && T > 34.f)
		{
			++EncounterTestStep;
			ReturnToWorld();
		}
	}
}
