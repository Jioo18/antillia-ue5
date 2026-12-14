#include "AntilliaCareer.h"
#include "AntilliaShip.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

bool UAntilliaCareer::AtWar(FName A, FName B)
{
	if (A == B) return false;
	if (A == TEXT("PIR") || B == TEXT("PIR")) return true;
	auto Pair = [&](const TCHAR* X, const TCHAR* Y) { return (A == X && B == Y) || (A == Y && B == X); };
	return Pair(TEXT("ENG"), TEXT("ESP")) || Pair(TEXT("ENG"), TEXT("FRA")) || Pair(TEXT("ENG"), TEXT("USA"));
}

FName UAntilliaCareer::GetPlayerFlag() const
{
	return Career == ECareer::Pirate ? FName(TEXT("PIR")) : PlayerNation;
}

FText UAntilliaCareer::GetCareerText() const
{
	switch (Career)
	{
	case ECareer::Privateer: return FText::FromString(FString::Printf(TEXT("Freibeuter mit Kaperbrief von %s"), *NationName(PlayerNation)));
	case ECareer::Pirate: return FText::FromString(TEXT("Pirat"));
	default: return FText::FromString(FString::Printf(TEXT("Freier Haendler unter der Flagge von %s"), *NationName(PlayerNation)));
	}
}

bool UAntilliaCareer::IsPortOpen(FName PortNation, bool bPirateHaven, bool bFreePort) const
{
	if (bPirateHaven || bFreePort) return true;
	if (Career == ECareer::Pirate) return false;
	if (Wanted.Contains(PortNation)) return false;
	if (Career == ECareer::Privateer && AtWar(PlayerNation, PortNation)) return false;
	return true;
}

void UAntilliaCareer::OnPlayerAttacked(FName VictimNation)
{
	if (VictimNation.IsNone() || VictimNation == TEXT("PIR")) return;
	// Freibeuter duerfen die Feinde ihres Briefes angreifen
	if (Career == ECareer::Privateer && AtWar(PlayerNation, VictimNation)) return;
	Wanted.Add(VictimNation);
}

bool UAntilliaCareer::AreHostile(const AAntilliaShip* A, const AAntilliaShip* B)
{
	if (!A || !B || A == B) return false;
	// Testgefechte: feste Teams
	if (A->Team > 0 || B->Team > 0)
	{
		return A->Team > 0 && B->Team > 0 && A->Team != B->Team;
	}
	if (A->bAnchored && !A->IsPlayerSide() && A->ShipRole.IsNone()) return false; // Schaustuecke
	if (B->bAnchored && !B->IsPlayerSide() && B->ShipRole.IsNone()) return false;

	// Eigene Flotte (Flaggschiff und Begleiter) zaehlt als Spieler
	const bool bAP = A->IsPlayerSide(), bBP = B->IsPlayerSide();
	if (bAP && bBP) return false;
	if (bAP || bBP)
	{
		const AAntilliaShip* Ai = bAP ? B : A;
		const UGameInstance* GI = A->GetGameInstance();
		const UAntilliaCareer* C = GI ? GI->GetSubsystem<UAntilliaCareer>() : nullptr;
		if (!C) return Ai->Nation == TEXT("PIR");
		if (Ai->Nation == TEXT("PIR")) return C->Career != ECareer::Pirate;
		if (C->Career == ECareer::Pirate) return true;
		if (C->Wanted.Contains(Ai->Nation)) return true;
		if (C->Career == ECareer::Privateer) return AtWar(C->PlayerNation, Ai->Nation);
		// Haendler unter einer Flagge im Krieg: feindliche Kriegsschiffe bringen ihn auf
		return Ai->ShipRole == TEXT("Patrol") && AtWar(C->PlayerNation, Ai->Nation);
	}
	return AtWar(A->Nation, B->Nation);
}

FString UAntilliaCareer::NationName(FName Code)
{
	static const TCHAR* Names[] = { TEXT("ENG"), TEXT("England"), TEXT("ESP"), TEXT("Spanien"), TEXT("FRA"), TEXT("Frankreich"), TEXT("NED"), TEXT("Niederlande"), TEXT("DAN"), TEXT("Daenemark"), TEXT("SWE"), TEXT("Schweden"), TEXT("USA"), TEXT("Vereinigte Staaten"), TEXT("PIR"), TEXT("Piraten"), TEXT("POR"), TEXT("Portugal") };
	const FString S = Code.ToString();
	for (int32 i = 0; i < UE_ARRAY_COUNT(Names); i += 2) if (S == Names[i]) return Names[i + 1];
	return S;
}
