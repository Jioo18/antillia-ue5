#include "AntilliaShipDamage.h"
#include "AntilliaShipGenerator.h"
#include "GameFramework/Actor.h"

// Grundlagen (gerundet, nach zeitgenoessischen Angaben):
// - Eichenbordwand eines Dreideckers ca. 60 cm, einer Fregatte ca. 30-40 cm, eines Kutters ca. 15 cm.
// - Eine 32-Pfuender-Kugel durchschlaegt auf Pistolenschussweite gut 1 m Eiche, auf 1000 m noch ca. 50 cm.
// - Ein Loch von Kugelgroesse 1 m unter Wasser laesst einige Tonnen pro Minute ein.
// - Eine Kettenpumpe schafft etwa eine Tonne pro Minute; ein 74er hatte vier davon.
// - Die meisten Verluste an Bord entstanden durch Holzsplitter, nicht durch die Kugel selbst.

UAntilliaShipDamage::UAntilliaShipDamage()
{
	PrimaryComponentTick.bCanEverTick = true;
	HullSections.Init(1.f, 6);
}

void UAntilliaShipDamage::Setup(float InMaxHull, float InArmor, int32 InCrew, int32 InGunsPerSide, float LengthM, float BeamM, float DraftM, float DeckHeightCm, UAntilliaShipGenerator* InGenerator)
{
	MaxHull = FMath::Max(InMaxHull, 100.f);
	Armor = InArmor;
	MaxCrew = FMath::Max(InCrew, 1);
	BaseMaxHull = MaxHull; BaseArmor = Armor; BaseMaxCrew = MaxCrew;
	Crew = MaxCrew;
	Wounded = 0;
	Marines = FMath::Min(Marines, Crew);
	Officers = FMath::Min(Officers, Crew);
	GunsPerSide = FMath::Max(InGunsPerSide, 0);
	GunsPort = GunsStarboard = GunsPerSide;
	LengthCm = LengthM * 100.f;
	BeamCm = BeamM * 100.f;
	DraftCm = DraftM * 100.f;
	DeckCm = DeckHeightCm;
	Generator = InGenerator;

	// Verdraengung ~ L * B * T * Voelligkeit 0.5 (Tonnen). Reserveauftrieb: was bis zum Wegsacken an Wasser aufgenommen werden kann.
	const float Displacement = LengthM * BeamM * DraftM * 0.5f;
	ReserveTons = FMath::Max(Displacement * 0.28f, 15.f);
	PumpTonsPerMin = FMath::Clamp(Displacement / 600.f, 0.5f, 6.f); // Kettenpumpen: ~1 t in 45 s je Pumpe, ein Dreidecker hatte vier

	HullSections.Init(MaxHull / 6.f, 6);
	const int32 NumMasts = (Generator && Generator->GetMastCount() > 0) ? Generator->GetMastCount() : 3;
	MastHealth.Init(1.f, NumMasts);
	Sails = 1.f; Rudder = 1.f; Morale = 100.f;
	Water = 0.f; LeakRate = 0.f; Fire = 0.f;
	WaterStarboard = WaterPort = WaterBow = WaterStern = 0.f;
	Holes.Reset();
	bSinking = bStruck = bExploded = false;
	SinkProgress = 0.f;
	Casualties = 0;
}

float UAntilliaShipDamage::GetHullFraction() const
{
	float Sum = 0.f;
	for (float H : HullSections) Sum += FMath::Max(H, 0.f);
	return FMath::Clamp(Sum / MaxHull, 0.f, 1.f);
}

int32 UAntilliaShipDamage::GetOpenLeaks() const
{
	int32 N = 0;
	for (const FHole& H : Holes) if (H.Plug < 1.f) ++N;
	return N;
}

void UAntilliaShipDamage::Casualty(int32 Count)
{
	Count = FMath::Clamp(Count, 0, Crew);
	if (Count <= 0) return;
	// Marinesoldaten und Offiziere fallen anteilig; etwa 6 von 10 Getroffenen sind verwundet und kommen spaeter zurueck
	auto Share = [&](int32& Part) { const float E = (float)Count * Part / FMath::Max(Crew, 1); int32 N = FMath::FloorToInt(E); if (FMath::FRand() < E - N) ++N; Part = FMath::Max(0, Part - N); };
	Share(Marines);
	Share(Officers);
	int32 Hurt = FMath::FloorToInt(Count * 0.6f); if (FMath::FRand() < Count * 0.6f - Hurt) ++Hurt;
	Wounded += Hurt;
	Crew -= Count;
	Casualties += Count;
	// Verluste druecken die Moral, relativ zur Besatzung
	Morale -= 100.f * Count / MaxCrew * 0.9f / FMath::Max(MoraleMul, 0.2f);
}

void UAntilliaShipDamage::HitMast(int32 Index, float Height01, float Dmg, const FVector& LocalDir)
{
	if (!MastHealth.IsValidIndex(Index) || MastHealth[Index] <= 0.f) return;
	MastHealth[Index] -= Dmg / FMath::Max(MastMul, 0.2f);
	if (MastHealth[Index] > 0.f) return;

	MastHealth[Index] = 0.f;
	// Masten brechen meist dort, wo sie getroffen werden, aber selten ganz unten (Partners am Deck halten)
	const float Frac = FMath::Clamp(Height01, 0.12f, 0.85f);
	FVector Fall = FVector(LocalDir.X * 0.4f, LocalDir.Y, 0.f);
	Fall.Y += FMath::FRandRange(-0.3f, 0.3f);
	if (!Fall.Normalize()) Fall = FVector(0, 1, 0);
	if (Generator) Generator->BreakMast(Index, Frac, Fall);

	// Fallendes Rigg erschlaegt Leute, das Wrack ueber Bord zieht das Schiff auf die Seite, bis es gekappt ist
	Casualty(FMath::RoundToInt(FMath::FRandRange(0.01f, 0.04f) * MaxCrew));
	Morale -= 8.f;
	Sails = FMath::Max(0.f, Sails - 0.15f);
	WreckDragTime = 90.f;
	CapsizeSide = Fall.Y >= 0.f ? 1.f : -1.f;
}

void UAntilliaShipDamage::ApplyHit(FVector LocalPoint, FVector LocalDir, float Pounds, float Speed, EAmmoType Ammo)
{
	if (bExploded || SinkProgress > 0.6f) return;
	LocalDir = LocalDir.GetSafeNormal();
	const float Cal = FMath::Max(Pounds, 1.f);
	const float SpeedRel = FMath::Clamp(Speed / 45000.f, 0.05f, 1.3f);
	const float CrewDensity = (float)Crew / MaxCrew;

	// --- Takelage ---
	if (LocalPoint.Z > DeckCm + 150.f)
	{
		const float RigDmg = Ammo == EAmmoType::Chain ? 0.010f * Cal / 12.f : (Ammo == EAmmoType::Grape ? 0.002f : 0.0035f * FMath::Sqrt(Cal / 12.f));
		Sails = FMath::Max(0.f, Sails - RigDmg / FMath::Max(SailMul, 0.2f));

		// Mast getroffen?
		if (Generator)
		{
			for (int32 i = 0; i < Generator->GetMastCount(); ++i)
			{
				const float Standing = Generator->GetMastStanding(i);
				const float MastH = Generator->GetMastHeight(i);
				const FVector Base = Generator->GetMastBase(i);
				const float H01 = (LocalPoint.Z - Base.Z) / FMath::Max(MastH, 1.f);
				if (H01 < 0.f || H01 > Standing) continue;
				const float R = Generator->GetMastRadius(i) * FMath::Lerp(1.f, 0.3f, H01);
				// Spieren und Wanten in Mastnaehe zaehlen mit, Kettenkugeln fassen breiter
				const float Reach = R + (Ammo == EAmmoType::Chain ? 90.f : 25.f);
				if (FVector2D(LocalPoint.X - Base.X, LocalPoint.Y).Size() < Reach)
				{
					// Ein unterer Mast eines Linienschiffs vertraegt mehrere schwere Treffer
					const float Dmg = (Ammo == EAmmoType::Chain ? 0.11f : 0.07f) * Cal / FMath::Max(R * 0.9f, 8.f) * SpeedRel * 2.f;
					HitMast(i, H01, Dmg, LocalDir);
				}
			}
		}
		// Herabfallende Bloecke und Spieren
		if (FMath::FRand() < 0.15f) Casualty(1);
		Morale -= 0.15f;
		return;
	}

	// --- Rumpf ---
	const float HalfL = LengthCm * 0.5f;
	const bool bStern = LocalPoint.X < -HalfL * 0.86f;
	const bool bBow = LocalPoint.X > HalfL * 0.86f;
	// Laengsschuss durch das Heck ("Enfilade"): duenne Heckwand, Kugel faehrt durch das ganze Batteriedeck
	const bool bRakeStern = bStern && LocalDir.X > 0.6f;
	const bool bRakeBow = bBow && LocalDir.X < -0.6f;

	float Thickness = Armor * 0.32f; // cm Eiche
	if (bRakeStern) Thickness *= 0.18f;
	else if (bRakeBow) Thickness *= 0.7f;
	else
	{
		// schraeger Einschlag in die Bordwand: laengerer Weg durchs Holz
		const float Incidence = FMath::Max(FMath::Abs(LocalDir.Y), 0.25f);
		Thickness /= Incidence;
	}
	// Oberhalb des Batteriedecks sind die Schanzkleider duenn
	if (LocalPoint.Z > DeckCm) Thickness *= 0.35f;

	float Pen = 30.f * FMath::Pow(Cal, 1.f / 3.f) * FMath::Pow(SpeedRel, 1.5f);
	if (Ammo == EAmmoType::Grape) Pen *= 0.25f;
	if (Ammo == EAmmoType::Chain) Pen *= 0.45f;

	const int32 SideIdx = LocalPoint.Y >= 0.f ? 3 : 0;
	const int32 Part = LocalPoint.X > LengthCm / 6.f ? 0 : (LocalPoint.X < -LengthCm / 6.f ? 2 : 1);
	const int32 Section = SideIdx + Part;

	if (Pen < Thickness)
	{
		// Abpraller: Delle, ein paar Splitter innen
		HullSections[Section] -= Cal * 0.1f;
		Morale -= 0.05f;
		return;
	}

	const float Excess = FMath::Clamp((Pen - Thickness) / FMath::Max(Thickness, 1.f), 0.f, 2.f);
	const float Rake = (bRakeStern || bRakeBow) ? 3.f : 1.f;
	// Ein Linienschiff hielt stundenlanges Feuer aus: einzelne Treffer schwaechen die Struktur nur wenig
	HullSections[Section] -= Cal * 0.5f * (1.f + 0.3f * Excess) * (bRakeStern ? 1.6f : 1.f);

	// Splitter: je duenner die Kugel durchkommt, desto mehr und groessere Splitter (langsame Kugeln sind schlimmer)
	const bool bOnDeck = LocalPoint.Z > DeckCm - 60.f;
	// Mittelwert: ein 32-Pfuender-Treffer kostet etwa einen Mann (Trafalgar: Victory 159 Tote und Verwundete bei Hunderten Treffern)
	float Expected = Cal / 40.f * Rake * (1.6f - 0.4f * Excess) * CrewDensity;
	if (Ammo == EAmmoType::Grape) Expected = (bOnDeck ? 2.5f : 0.5f) * FMath::Sqrt(Cal / 12.f) * Rake * CrewDensity;
	if (LocalPoint.Z < -40.f) Expected *= 0.15f; // im Raum stehen kaum Leute
	{
		const int32 Before = Crew;
		Casualty(FMath::RoundToInt(Expected * FMath::FRandRange(0.f, 2.f)));
		if (Ammo == EAmmoType::Grape) GrapeShock += Before - Crew; // Kartaetschen auf das Oberdeck: lichten die Enterer und Verteidiger
	}

	// Kanone demontiert
	if (LocalPoint.Z > -20.f && LocalPoint.Z < DeckCm + 40.f && FMath::FRand() < Cal / 220.f * Rake)
	{
		if (SideIdx == 3) GunsStarboard = FMath::Max(0, GunsStarboard - 1);
		else GunsPort = FMath::Max(0, GunsPort - 1);
		if (bRakeStern || bRakeBow)
		{
			// Laengsschuss trifft beide Seiten
			if (SideIdx == 3) GunsPort = FMath::Max(0, GunsPort - (FMath::FRand() < 0.5f ? 1 : 0));
			else GunsStarboard = FMath::Max(0, GunsStarboard - (FMath::FRand() < 0.5f ? 1 : 0));
		}
	}

	// Ruder
	if (bStern && LocalPoint.Z < DeckCm * 0.5f && FMath::FRand() < 0.35f)
	{
		Rudder = FMath::Max(0.f, Rudder - 0.25f * Cal / 18.f);
	}

	// Leck: alles, was nahe oder unter der Wasserlinie einschlaegt (auch spaeter, wenn das Schiff tiefer liegt)
	if (LocalPoint.Z < 70.f && Ammo != EAmmoType::Grape)
	{
		FHole Hole;
		Hole.Local = LocalPoint;
		const float DiaM = 0.048f * FMath::Pow(Cal, 1.f / 3.f) * 1.3f; // Kugel 24 Pf. ~ 15 cm, Loch etwas groesser
		Hole.AreaM2 = PI * 0.25f * DiaM * DiaM * (Ammo == EAmmoType::Double ? 1.6f : 1.f);
		Holes.Add(Hole);
	}

	// Brand: Pfropfen und Funken setzen selten etwas in Brand
	if (FMath::FRand() < 0.006f * Rake) Fire = FMath::Max(Fire, 0.12f);

	Morale -= 0.25f * Rake;
}

float UAntilliaShipDamage::GetSpeedFactor() const
{
	float MastSum = 0.f;
	const int32 NumMasts = MastHealth.Num();
	for (int32 i = 0; i < NumMasts; ++i)
	{
		MastSum += Generator ? Generator->GetMastStanding(i) : (MastHealth[i] > 0.f ? 1.f : 0.f);
	}
	const float MastFactor = NumMasts > 0 ? MastSum / NumMasts : 1.f;
	const float SailFactor = 0.35f + 0.65f * Sails;
	const float WaterDrag = 1.f - 0.55f * FMath::Clamp(GetWaterFraction(), 0.f, 1.f);
	const float HullDrag = 0.85f + 0.15f * GetHullFraction();
	if (bSinking) return 0.f;
	return FMath::Clamp(MastFactor * MastFactor * SailFactor * WaterDrag * HullDrag, 0.f, 1.f);
}

float UAntilliaShipDamage::GetReloadFactor() const
{
	// Eine Geschuetzmannschaft braucht Leute; wenn zu wenige da sind, wird langsamer geladen
	const float CrewFrac = (float)Crew / MaxCrew;
	const float CrewFactor = 1.f / FMath::Clamp(CrewFrac * 1.4f, 0.25f, 1.f);
	const float MoraleFactor = 1.f + (1.f - FMath::Clamp(Morale / 100.f, 0.f, 1.f)) * 0.4f;
	// Drill: eine eingespielte Geschuetzmannschaft laedt ein Drittel schneller als eine frisch angeheuerte
	const float DrillFactor = 1.25f - 0.45f * FMath::Clamp(Drill, 0.f, 100.f) / 100.f;
	return CrewFactor * MoraleFactor * DrillFactor;
}

float UAntilliaShipDamage::GetHandlingFactor() const
{
	// Wenden, Halsen und Brassen: Ausbildung und genug Haende (die Haelfte der Sollstaerke reicht noch fuer volle Manoever)
	const float Hands = FMath::Clamp((float)Crew / FMath::Max(MaxCrew, 1) * 2.f, 0.45f, 1.f);
	return (0.8f + 0.35f * FMath::Clamp(Drill, 0.f, 100.f) / 100.f) * Hands;
}

float UAntilliaShipDamage::GetSinkOffset() const
{
	const float FloodSink = -GetWaterFraction() * (DeckCm * 0.55f);
	if (!bSinking) return FloodSink;
	// Ganz untergehen: bis die Masttoppen verschwunden sind
	const float Total = DeckCm + DraftCm + 6000.f;
	return FMath::Lerp(FloodSink, -Total, FMath::Pow(SinkProgress, 1.6f));
}

float UAntilliaShipDamage::GetListDeg() const
{
	const float Fr = ReserveTons > 0.f ? (WaterStarboard - WaterPort) / ReserveTons : 0.f;
	float L = Fr * 40.f + (WreckDragTime > 0.f ? CapsizeSide * 4.f : 0.f);
	if (bSinking) L = FMath::Lerp(L, CapsizeSide * (FMath::Abs(L) > 20.f ? 95.f : 30.f), FMath::Clamp(SinkProgress * 1.3f, 0.f, 1.f));
	return L;
}

float UAntilliaShipDamage::GetTrimDeg() const
{
	const float Fr = ReserveTons > 0.f ? (WaterBow - WaterStern) / ReserveTons : 0.f;
	float T = Fr * 10.f;
	if (bSinking) T = FMath::Lerp(T, FMath::Sign(T == 0.f ? 1.f : T) * 25.f, FMath::Clamp(SinkProgress * 1.5f, 0.f, 1.f));
	return T;
}

void UAntilliaShipDamage::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const float Dt = DeltaTime;
	const float CrewFrac = (float)Crew / MaxCrew;
	GrapeShock *= FMath::Pow(0.5f, Dt / 120.f);

	if (bSinking || bExploded)
	{
		// Langsam, dann immer schneller: Luft entweicht, Decks laufen voll
		SinkProgress = FMath::Min(1.f, SinkProgress + Dt / (bExploded ? 25.f : 70.f) * (0.4f + SinkProgress));
		if (SinkProgress >= 1.f && GetOwner() && GetOwner()->GetLifeSpan() <= 0.f) GetOwner()->SetLifeSpan(2.f);
		return;
	}

	// --- Wassereinbruch ---
	const float SinkCm = -GetSinkOffset();
	const float SinL = FMath::Sin(FMath::DegreesToRadians(GetListDeg()));
	const float SinT = FMath::Sin(FMath::DegreesToRadians(GetTrimDeg()));
	float Inflow = 0.f;
	for (FHole& H : Holes)
	{
		if (H.Plug >= 1.f) continue;
		// Tiefe unter der aktuellen Wasserlinie (Schlagseite nach Steuerbord drueckt +Y tiefer, Trimm den Bug)
		const float DepthCm = SinkCm + H.Local.Y * SinL + H.Local.X * SinT - H.Local.Z;
		if (DepthCm <= 0.f) continue;
		// Ausfluss nach Torricelli: Q = A * sqrt(2 g h), m^3/s -> t/min (Seewasser ~1 t/m^3)
		const float Q = H.AreaM2 * (1.f - H.Plug) * FMath::Sqrt(2.f * 9.81f * DepthCm / 100.f) * 60.f * LeakMul;
		Inflow += Q;
		const float In = Q * Dt / 60.f;
		(H.Local.Y >= 0.f ? WaterStarboard : WaterPort) += In;
		(H.Local.X >= 0.f ? WaterBow : WaterStern) += In;
	}
	// Sickerwasser durch notduerftig gedichtete Schaeden (zwischen den Gefechten)
	if (Seep > 0.f)
	{
		const float In = Seep * Dt / 60.f;
		WaterStarboard += In * 0.5f; WaterPort += In * 0.5f; WaterBow += In * 0.5f; WaterStern += In * 0.5f;
		Inflow += Seep;
	}
	LeakRate = Inflow;

	// Zimmerleute stopfen die tiefsten offenen Loecher (Pfropfen, Bleiplatten, Persenning), mehrere Trupps gleichzeitig
	// ueber den Zimmermannsgang. Vorher arbeiteten alle an einem Loch (75 s je Loch): nach einem Schusswechsel mit
	// 26 Lecks stieg der Zufluss durch die zunehmende Schlagseite immer weiter, und die Victory kenterte in 2 1/2 Minuten.
	{
		const int32 Gangs = FMath::Max(1, FMath::RoundToInt(FMath::Clamp(MaxCrew / 150.f, 1.f, 6.f) * CrewFrac));
		for (int32 G = 0; G < Gangs; ++G)
		{
			FHole* Worst = nullptr;
			float WorstDepth = -40.f;
			for (FHole& H : Holes)
			{
				if (H.Plug >= 1.f || H.bBeingPlugged) continue;
				const float D = SinkCm + H.Local.Y * SinL + H.Local.X * SinT - H.Local.Z;
				if (D > WorstDepth) { WorstDepth = D; Worst = &H; }
			}
			if (!Worst) break;
			Worst->bBeingPlugged = true;
			Worst->Plug = FMath::Min(1.f, Worst->Plug + Dt / 40.f * RepairMul);
		}
		for (FHole& H : Holes) H.bBeingPlugged = false;
	}

	// Pumpen: abhaengig von der Mannschaft
	const float Pumped = PumpTonsPerMin * PumpMul * FMath::Clamp(CrewFrac * 1.5f, 0.f, 1.f) * Dt / 60.f;
	const float WaterNow = WaterStarboard + WaterPort;
	if (WaterNow > 0.f)
	{
		const float Out = FMath::Min(Pumped, WaterNow);
		WaterStarboard -= Out * WaterStarboard / WaterNow;
		WaterPort -= Out * WaterPort / WaterNow;
		const float BS = WaterBow + WaterStern;
		if (BS > 0.f) { WaterBow -= Out * WaterBow / BS; WaterStern -= Out * WaterStern / BS; }
	}
	// Freie Oberflaeche: das Wasser laeuft langsam zur tiefen Seite
	{
		const float Flow = (WaterStarboard - WaterPort) * 0.002f * Dt;
		WaterStarboard += Flow; WaterPort -= Flow;
	}
	WaterStarboard = FMath::Max(WaterStarboard, 0.f);
	WaterPort = FMath::Max(WaterPort, 0.f);
	WaterBow = FMath::Max(WaterBow, 0.f);
	WaterStern = FMath::Max(WaterStern, 0.f);
	Water = WaterStarboard + WaterPort;

	// Wrack ueber Bord wird gekappt
	if (WreckDragTime > 0.f) WreckDragTime -= Dt * FMath::Clamp(CrewFrac * 1.5f, 0.2f, 1.f);

	// --- Feuer ---
	if (Fire > 0.f)
	{
		Fire += Dt * 0.012f * Fire * (1.f + Fire) * FireMul;         // breitet sich aus
		Fire -= Dt * 0.02f * FMath::Clamp(CrewFrac * 1.3f, 0.f, 1.f); // Loeschmannschaft
		Sails = FMath::Max(0.f, Sails - Dt * 0.002f * Fire);
		for (float& H : HullSections) H -= Dt * Fire * MaxHull * 0.0004f;
		if (FMath::FRand() < Dt * 0.2f * Fire) Casualty(1);
		Morale -= Dt * Fire * 0.3f;
		// Erreicht das Feuer die Pulverkammer, fliegt das Schiff in die Luft (z. B. L'Orient 1798, Achille 1805)
		if (Fire > 1.f && FMath::FRand() < Dt * 0.015f)
		{
			bExploded = true;
			Casualty(FMath::RoundToInt(Crew * 0.85f));
			OnExploded.Broadcast(GetOwner());
			return;
		}
		Fire = FMath::Min(Fire, 1.5f);
		if (Fire < 0.f) Fire = 0.f;
	}

	// Moral erholt sich langsam, solange es nicht zu schlimm steht
	// ... aber nur bis zur Stimmung an Bord (unbezahlte Heuer, Hunger, Durst)
	if (Morale < MoraleCap) Morale = FMath::Min(Morale + Dt * 0.05f, MoraleCap);
	Morale = FMath::Clamp(Morale, 0.f, 100.f);

	// --- Sinken oder Kentern ---
	const float HullFrac = GetHullFraction();
	if (Water >= ReserveTons || FMath::Abs(GetListDeg()) > 38.f || HullFrac <= 0.02f)
	{
		bSinking = true;
		if (FMath::Abs(GetListDeg()) > 1.f) CapsizeSide = FMath::Sign(GetListDeg());
		OnSunk.Broadcast(GetOwner());
		return;
	}

	// --- Flagge streichen ---
	if (!bStruck)
	{
		const bool bHopeless = HullFrac < 0.35f || CrewFrac < 0.3f || GetWaterFraction() > 0.7f || (GunsPort + GunsStarboard) < GunsPerSide * 0.3f;
		if (Morale < 12.f && bHopeless)
		{
			bStruck = true;
			OnStruck.Broadcast(GetOwner());
		}
	}
}

FString UAntilliaShipDamage::GetStatusText() const
{
	FString Masts;
	for (int32 i = 0; i < MastHealth.Num(); ++i)
	{
		const float St = Generator ? Generator->GetMastStanding(i) : 1.f;
		Masts += St >= 1.f ? FString::Printf(TEXT("%.0f%% "), MastHealth[i] * 100.f) : TEXT("gebrochen ");
	}
	FString State;
	if (bExploded) State = TEXT("  |  IN DIE LUFT GEFLOGEN");
	else if (bSinking) State = TEXT("  |  SINKT");
	else if (bStruck) State = TEXT("  |  FLAGGE GESTRICHEN");
	return FString::Printf(TEXT("Rumpf %.0f%%  |  Wasser %.0f/%.0f t (+%.1f t/min, %d Lecks)  |  Schlagseite %.1f\u00B0  |  Segel %.0f%%  |  Masten %s|  Ruder %.0f%%  |  Crew %d/%d  |  Moral %.0f  |  Kanonen Bb %d / Stb %d%s%s"),
		GetHullFraction() * 100.f, Water, ReserveTons, LeakRate, GetOpenLeaks(), GetListDeg(), Sails * 100.f, *Masts, Rudder * 100.f,
		Crew, MaxCrew, Morale, GunsPort, GunsStarboard, Fire > 0.f ? *FString::Printf(TEXT("  |  FEUER %.0f%%"), Fire * 100.f) : TEXT(""), *State);
}
