#include "AntilliaGunnery.h"
#include "AntilliaShip.h"
#include "AntilliaShipDamage.h"
#include "AntilliaShipGenerator.h"
#include "AntilliaBallistics.h"
#include "AntilliaBattleFX.h"
#include "AntilliaCareer.h"
#include "Engine/World.h"
#include "EngineUtils.h"

UAntilliaGunnery::UAntilliaGunnery()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UAntilliaGunnery::Setup(AAntilliaShip* InShip, float InPounds, int32 InGunsPerSide)
{
	Ship = InShip;
	Pounds = FMath::Max(InPounds, 1.f);
	PortGuns.SetNum(FMath::Max(InGunsPerSide, 0));
	StarboardGuns.SetNum(FMath::Max(InGunsPerSide, 0));
	for (FGun& G : PortGuns) { G.Reload = 0.f; G.Loaded = Ammo; }
	for (FGun& G : StarboardGuns) { G.Reload = 0.f; G.Loaded = Ammo; }
	Pending.Reset();
}

float UAntilliaGunnery::BaseReloadSeconds() const
{
	// Geuebte britische Mannschaften: gut eine Minute fuer einen 32-Pfuender, leichte Kanonen schneller
	float T = (22.f + Pounds * 0.8f) / FMath::Clamp(Drill, 0.3f, 1.5f);
	if (Ammo == EAmmoType::Double) T *= 1.3f;
	if (Ammo == EAmmoType::Grape) T *= 0.9f;
	if (Ship && Ship->Damage) T *= Ship->Damage->GetReloadFactor();
	if (Ship) T *= Ship->Mods.Reload;
	return T;
}

void UAntilliaGunnery::SetAmmo(EAmmoType NewAmmo)
{
	if (NewAmmo == Ammo) return;
	Ammo = NewAmmo;
	// Kanonen mit der falschen Ladung werden ausgewischt und neu geladen
	const float T = BaseReloadSeconds() * 0.6f;
	for (FGun& G : PortGuns) if (G.Loaded != Ammo) G.Reload = FMath::Max(G.Reload, T);
	for (FGun& G : StarboardGuns) if (G.Loaded != Ammo) G.Reload = FMath::Max(G.Reload, T);
}

float UAntilliaGunnery::GetLoadedFraction(int32 Side) const
{
	const TArray<FGun>& Guns = GunsFor(Side);
	const int32 Usable = Ship && Ship->Damage ? FMath::Min(Guns.Num(), Side > 0 ? Ship->Damage->GunsStarboard : Ship->Damage->GunsPort) : Guns.Num();
	if (Usable <= 0) return 0.f;
	int32 N = 0;
	for (int32 i = 0; i < Usable; ++i) if (Guns[i].Reload == 0.f) ++N;
	return (float)N / Usable;
}

float UAntilliaGunnery::GetReloadRemaining(int32 Side) const
{
	float M = 0.f;
	for (const FGun& G : GunsFor(Side)) M = FMath::Max(M, G.Reload);
	return M;
}

void UAntilliaGunnery::FireBroadside(int32 Side, FVector TargetWorld, bool bHasTarget)
{
	if (!Ship || !Ship->Damage || Ship->Damage->IsOutOfAction() || Ship->IsBoarding()) return;
	Side = Side >= 0 ? 1 : -1;
	TArray<FGun>& Guns = GunsFor(Side);
	const int32 Usable = FMath::Min(Guns.Num(), Side > 0 ? Ship->Damage->GunsStarboard : Ship->Damage->GunsPort);
	// Vom Bug nach achtern feuern, leicht gestaffelt (sonst wuerden die Spanten den Rueckstoss nicht aushalten)
	float Delay = 0.f;
	for (int32 i = 0; i < Usable; ++i)
	{
		if (Guns[i].Reload != 0.f) continue; // ladend oder schon zum Schuss eingeteilt
		Guns[i].Reload = -1.f; // reserviert
		FPendingShot Shot;
		Shot.Side = Side;
		Shot.Index = i;
		Shot.Delay = Delay;
		Shot.Target = TargetWorld;
		Shot.bHasTarget = bHasTarget;
		Pending.Add(Shot);
		Delay += FMath::FRandRange(0.06f, 0.16f);
	}
}

void UAntilliaGunnery::FireGun(const FPendingShot& Shot)
{
	UWorld* World = GetWorld();
	UAntilliaBallistics* Ballistics = World ? World->GetSubsystem<UAntilliaBallistics>() : nullptr;
	if (!Ship || !Ballistics) return;
	FGun& Gun = GunsFor(Shot.Side)[Shot.Index];

	const UAntilliaShipGenerator* Gen = Ship->Generator;
	const FTransform Xf = Gen->GetComponentTransform();
	const TArray<FVector> Muzzles = Gen->GetGunMuzzles(Shot.Side);
	FVector MuzzleLocal;
	if (Muzzles.Num() > 0)
	{
		// Mehr Kanonen als Pforten im Modell: auf die vorhandenen verteilen
		MuzzleLocal = Muzzles[Shot.Index % Muzzles.Num()];
	}
	else
	{
		const FVector Size = Ship->GetHullSizeCm();
		const int32 N = FMath::Max(GunsFor(Shot.Side).Num(), 1);
		MuzzleLocal = FVector(FMath::Lerp(Size.X * 0.32f, -Size.X * 0.32f, (Shot.Index + 0.5f) / N), Shot.Side * Size.Y * 0.55f, Ship->GetDeckHeightCm() - 60.f);
	}
	const FVector Muzzle = Xf.TransformPosition(MuzzleLocal);

	// Kaliber je Batteriedeck: unten die schwersten Kanonen, darueber leichtere
	// (Victory: 32 / 24 / 12 Pfund; ein 74er: 32 / 18 Pfund; Achterdeck und Back: leichte Kanonen)
	float GunPounds = Pounds;
	if (Muzzles.Num() > 0)
	{
		float MinZ = TNumericLimits<float>::Max(), MaxZ = -TNumericLimits<float>::Max();
		for (const FVector& M : Muzzles) { MinZ = FMath::Min(MinZ, (float)M.Z); MaxZ = FMath::Max(MaxZ, (float)M.Z); }
		const int32 Decks = FMath::RoundToInt((MaxZ - MinZ) / 210.f) + 1;
		const int32 DeckIdx = FMath::RoundToInt(((float)MuzzleLocal.Z - MinZ) / 210.f);
		if (Decks >= 3) GunPounds *= DeckIdx == 0 ? 1.f : (DeckIdx == 1 ? 0.75f : 0.375f);
		else if (Decks == 2) GunPounds *= DeckIdx == 0 ? 1.f : 0.56f;
		GunPounds = FMath::Max(GunPounds, 3.f);
	}

	// Richtung: quer zur Bordwand im Weltraum (ohne Kraengung), Rohre lassen sich ca. 15 Grad schwenken
	const FVector Fwd = Ship->GetActorForwardVector().GetSafeNormal2D();
	const FVector Out = FVector::CrossProduct(FVector::UpVector, Fwd) * (float)Shot.Side; // Up x Fwd = Steuerbord (+Y)
	FVector Horizontal = Out;
	float Elev = 0.6f; // Grad, ohne Ziel: Kernschuss auf ca. 300 m
	float SpeedMul = 1.f;
	if (Gun.Loaded == EAmmoType::Double) SpeedMul = 0.72f;
	if (Gun.Loaded == EAmmoType::Grape) SpeedMul = 0.75f;
	if (Gun.Loaded == EAmmoType::Chain) SpeedMul = 0.8f;
	const float V = MuzzleVelocity * SpeedMul * FMath::Sqrt(Ship->Mods.Range);

	if (Shot.bHasTarget)
	{
		FVector ToT = Shot.Target - Muzzle;
		FVector ToT2 = ToT.GetSafeNormal2D();
		const float Cone = FMath::Cos(FMath::DegreesToRadians(15.f));
		if (FVector::DotProduct(ToT2, Out) >= Cone) Horizontal = ToT2;
		else
		{
			// an den Rand des Schwenkbereichs
			const float Sgn = FVector::DotProduct(ToT2, Fwd) >= 0.f ? 1.f : -1.f;
			Horizontal = (Out * Cone + Fwd * Sgn * FMath::Sin(FMath::DegreesToRadians(15.f))).GetSafeNormal();
		}
		const float D = FVector(ToT.X, ToT.Y, 0.f).Size();
		// Ballistische Erhoehung plus Zuschlag fuer Luftwiderstand
		const float Sin2 = FMath::Clamp(981.f * D / (V * V), 0.f, 1.f);
		Elev = FMath::RadiansToDegrees(0.5f * FMath::Asin(Sin2)) * (1.f + D / 120000.f);
		Elev += FMath::RadiansToDegrees(FMath::Atan2(ToT.Z, FMath::Max(D, 1.f)));
	}
	// Kettenkugeln in die Takelage
	if (Gun.Loaded == EAmmoType::Chain) Elev += 1.8f;

	// Seegang: das Schiff rollt, die Geschuetzfuehrer treffen den Moment nicht immer
	const float Roll = Ship->MotionRoot ? Ship->MotionRoot->GetRelativeRotation().Roll : 0.f;
	Elev += Roll * Shot.Side * -0.35f;
	// Streuung: Ausbildung, Pulverqualitaet, Kugeln nicht ganz rund
	const float Skill = FMath::Clamp(Drill, 0.3f, 1.5f);
	const float CrewFrac = Ship->Damage ? (float)Ship->Damage->Crew / Ship->Damage->MaxCrew : 1.f;
	const float Spread = (0.45f + (1.3f - Skill) * 0.5f) * (1.f + (1.f - CrewFrac)) * Ship->Mods.Accuracy;
	const float Yaw = FMath::FRandRange(-Spread, Spread);
	Elev += FMath::FRandRange(-Spread, Spread) * 0.6f;
	Elev = FMath::Clamp(Elev, -6.f, 12.f);

	const FVector H2 = Horizontal.RotateAngleAxis(Yaw, FVector::UpVector).GetSafeNormal2D();
	const float ER = FMath::DegreesToRadians(Elev);
	const FVector Dir = (H2 * FMath::Cos(ER) + FVector::UpVector * FMath::Sin(ER)).GetSafeNormal();

	const FVector ShipVel = Fwd * Ship->SpeedKnots * 51.4444f;
	Ballistics->Fire(Muzzle, Dir * V + ShipVel, GunPounds, Gun.Loaded, Ship);
	if (Gun.Loaded == EAmmoType::Double)
	{
		const FVector Dir2 = Dir.RotateAngleAxis(FMath::FRandRange(-0.8f, 0.8f), FVector::UpVector);
		Ballistics->Fire(Muzzle, Dir2 * V * 0.97f + ShipVel, GunPounds, EAmmoType::Double, Ship);
	}
	if (UAntilliaBattleFX* FX = World->GetSubsystem<UAntilliaBattleFX>()) FX->AddMuzzle(Muzzle, Dir, GunPounds, ShipVel);
	OnGunFired.Broadcast(Muzzle, Dir, GunPounds, Ship);

	Gun.Loaded = Ammo;
	Gun.Reload = BaseReloadSeconds() * FMath::FRandRange(0.9f, 1.15f);
	// Jeder scharfe Schuss uebt die Geschuetzmannschaft (eine Breitseite von 10 Kanonen: +0.1 Drill)
	if (Ship && Ship->Damage) Ship->Damage->AddDrill(0.01f);
}

AAntilliaShip* UAntilliaGunnery::FindTarget(int32 Side, float MaxRangeCm) const
{
	if (!Ship) return nullptr;
	const FVector Fwd = Ship->GetActorForwardVector().GetSafeNormal2D();
	const FVector Out = FVector::CrossProduct(FVector::UpVector, Fwd) * (Side >= 0 ? 1.f : -1.f);
	const FVector Me = Ship->GetActorLocation();
	AAntilliaShip* Best = nullptr;
	float BestD = MaxRangeCm, BestScore = MaxRangeCm;
	struct FFriend { FVector Dir; float Dist; float HalfAngle; };
	TArray<FFriend> Friends;
	for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It)
	{
		AAntilliaShip* Other = *It;
		if (Other == Ship || !Other->Damage) continue;
		const FVector To = Other->GetActorLocation() - Me;
		const float D = To.Size2D();
		const FVector Dir = To.GetSafeNormal2D();
		const bool bHostile = UAntilliaCareer::AreHostile(Ship, Other);
		if (!bHostile)
		{
			// Alle Nicht-Feinde zaehlen als "nicht durchschiessen" (eigene, Neutrale, Haendler)
			if (!Other->Damage->bSinking) Friends.Add({ Dir, D, FMath::Atan2((float)Other->GetHullSizeCm().X * 0.6f, FMath::Max(D, 1.f)) }); // FVector ist double: explizit float
			continue;
		}
		if (Other->Damage->IsOutOfAction()) continue;
		// Neutrale (Team 0 vor Anker, Schaureihe) sind ueber AreHostile ausgenommen. Vorher feuerte die Victory im
		// Testgefecht ihre Backbordbatterie auf die Schaureihe 450 m suedlich.
		// querab: innerhalb des Schwenkbereichs plus halbe Schiffslaenge des Ziels
		const float Ang = FMath::Acos(FMath::Clamp(FVector::DotProduct(Dir, Out), -1.f, 1.f));
		const float Allow = FMath::DegreesToRadians(15.f) + FMath::Atan2(Other->GetHullSizeCm().X * 0.4f, FMath::Max(D, 1.f));
		// Angriffsbefehl: das befohlene Ziel geht vor, solange es querab in Reichweite liegt
		const float Score = Other == PreferTarget.Get() ? D * 0.35f : D;
		if (Ang > Allow || D > MaxRangeCm || Score > BestScore) continue;
		Best = Other;
		BestD = D;
		BestScore = Score;
	}
	// Nicht durch eigene Schiffe hindurch feuern
	if (Best)
	{
		const FVector TDir = (Best->GetActorLocation() - Me).GetSafeNormal2D();
		for (const FFriend& F : Friends)
		{
			const float A = FMath::Acos(FMath::Clamp(FVector::DotProduct(TDir, F.Dir), -1.f, 1.f));
			if (F.Dist < BestD && A < F.HalfAngle) return nullptr;
		}
	}
	return Best;
}

void UAntilliaGunnery::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Ship) return;
	const bool bOut = Ship->Damage && Ship->Damage->IsOutOfAction();

	// Gestaffelte Schuesse abarbeiten
	for (int32 i = Pending.Num() - 1; i >= 0; --i)
	{
		Pending[i].Delay -= DeltaTime;
		if (Pending[i].Delay > 0.f) continue;
		const FPendingShot Shot = Pending[i];
		Pending.RemoveAt(i);
		if (bOut) { GunsFor(Shot.Side)[Shot.Index].Reload = 0.f; continue; }
		FireGun(Shot);
	}

	// Nachladen
	if (!bOut)
	{
		for (FGun& G : PortGuns) if (G.Reload > 0.f) G.Reload = FMath::Max(0.f, G.Reload - DeltaTime);
		for (FGun& G : StarboardGuns) if (G.Reload > 0.f) G.Reload = FMath::Max(0.f, G.Reload - DeltaTime);
	}

	// KI: feuern, wenn ein Gegner querab liegt und die Batterie fast geladen ist
	AutoCheck -= DeltaTime;
	if (bAutoFire && !bOut && !Ship->IsBoarding() && AutoCheck <= 0.f && !Ship->IsWorldMap()) // auf der Weltkarte wird nicht geschossen // beim Entern sind die Geschuetzmannschaften an Deck
	{
		AutoCheck = 0.4f;
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			if (GetLoadedFraction(Side) < 0.85f) continue;
			if (AAntilliaShip* Target = FindTarget(Side, OpenFireRange))
			{
				// Kettenkugeln auf die Takelage zielen, sonst auf den Rumpf in Hoehe der Wasserlinie
				FVector Aim = Target->GetActorLocation();
				Aim.Z += Ammo == EAmmoType::Chain ? Target->GetDeckHeightCm() + 900.f : Target->GetDeckHeightCm() * 0.4f;
				FireBroadside(Side, Aim, true);
			}
		}
	}
}

FString UAntilliaGunnery::GetStatusText() const
{
	static const TCHAR* AmmoNames[] = { TEXT("Rundkugeln"), TEXT("Kettenkugeln"), TEXT("Kartaetschen"), TEXT("Doppelkugeln") };
	auto SideText = [this](int32 S) -> FString
	{
		const float Fr = GetLoadedFraction(S);
		return Fr >= 1.f ? FString(TEXT("geladen")) : FString::Printf(TEXT("%.0f%% (%.0f s)"), Fr * 100.f, GetReloadRemaining(S));
	};
	return FString::Printf(TEXT("%.0f-Pfuender, %s  |  Backbord %s  |  Steuerbord %s"), Pounds, AmmoNames[(int32)Ammo], *SideText(-1), *SideText(1));
}
