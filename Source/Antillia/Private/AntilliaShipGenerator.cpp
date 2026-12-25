#include "AntilliaShipGenerator.h"
#include "AntilliaMeshUtil.h"
#include "KismetProceduralMeshLibrary.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture2D.h"
#include "AntilliaWreckage.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/TextRenderComponent.h"

namespace
{
	enum ESection : int32 { SecHull = 0, SecDetail = 1, SecSpars = 2, SecRigging = 3, SecSails = 4, SecStern = 5, SecYards = 6, SecFlag = 7, SecPennant = 8, SecFittings = 9 };

	// Vertex-Alpha = Rauheit (im Material an Roughness angeschlossen)
	FLinearColor WithRough(const FLinearColor& C, float Rough) { return FLinearColor(C.R, C.G, C.B, Rough); }

	/** Sammelt Geometrie fuer einen Mesh-Abschnitt */
	struct FBuf
	{
		TArray<FVector> V;
		TArray<int32> T;
		TArray<FVector2D> UV;
		TArray<FLinearColor> C;

		int32 Add(const FVector& P, const FLinearColor& Col, const FVector2D& Uv = FVector2D::ZeroVector)
		{
			V.Add(P); C.Add(Col); UV.Add(Uv);
			return V.Num() - 1;
		}
		void Tri(int32 A, int32 B, int32 Cc) { T.Add(A); T.Add(B); T.Add(Cc); }
		void Quad(int32 A, int32 B, int32 Cc, int32 Dd) { Tri(A, B, Cc); Tri(A, Cc, Dd); }

		/** Rundholz oder Tau von A nach B */
		void Tube(const FVector& A, const FVector& Bp, float R0, float R1, const FLinearColor& Col, int32 Sides = 6)
		{
			const FVector Dir = (Bp - A).GetSafeNormal();
			if (Dir.IsNearlyZero()) return;
			const FVector Up = FMath::Abs(Dir.Z) < 0.95f ? FVector::UpVector : FVector::ForwardVector;
			const FVector U = FVector::CrossProduct(Dir, Up).GetSafeNormal();
			const FVector W = FVector::CrossProduct(Dir, U).GetSafeNormal();
			const int32 Base = V.Num();
			for (int32 Ring = 0; Ring < 2; ++Ring)
			{
				const FVector Ctr = Ring == 0 ? A : Bp;
				const float R = Ring == 0 ? R0 : R1;
				for (int32 s = 0; s <= Sides; ++s)
				{
					const float Ang = 2.f * PI * s / Sides;
					Add(Ctr + (U * FMath::Cos(Ang) + W * FMath::Sin(Ang)) * R, Col, FVector2D((float)s / Sides, (float)Ring));
				}
			}
			for (int32 s = 0; s < Sides; ++s)
			{
				Quad(Base + s, Base + s + 1, Base + Sides + 1 + s + 1, Base + Sides + 1 + s);
			}
		}

		/** Quader mit eigenen Eckpunkten je Seite (harte Kanten) */
		void Box(const FVector& Ctr, const FVector& Half, const FQuat& Rot, const FLinearColor& Col)
		{
			static const int32 F[6][4] = { {0,1,3,2}, {4,6,7,5}, {0,4,5,1}, {2,3,7,6}, {0,2,6,4}, {1,5,7,3} };
			FVector Cn[8];
			for (int32 i = 0; i < 8; ++i)
			{
				const FVector L((i & 4) ? Half.X : -Half.X, (i & 2) ? Half.Y : -Half.Y, (i & 1) ? Half.Z : -Half.Z);
				Cn[i] = Ctr + Rot.RotateVector(L);
			}
			for (int32 f = 0; f < 6; ++f)
			{
				const int32 a = Add(Cn[F[f][0]], Col, FVector2D(0, 0));
				const int32 b = Add(Cn[F[f][1]], Col, FVector2D(1, 0));
				const int32 c = Add(Cn[F[f][2]], Col, FVector2D(1, 1));
				const int32 d = Add(Cn[F[f][3]], Col, FVector2D(0, 1));
				Quad(a, b, c, d);
			}
		}

		void Commit(UProceduralMeshComponent* M, int32 Section, UMaterialInterface* Mat) const
		{
			TArray<FVector> N;
			TArray<FProcMeshTangent> Tan;
			AntilliaCalcTangents(V, T, UV, N, Tan);
			M->CreateMeshSection_LinearColor(Section, V, T, N, UV, C, Tan, false);
			if (Mat) M->SetMaterial(Section, Mat);
		}
	};

	float SmoothStep01(float A, float B, float X)
	{
		const float T = FMath::Clamp((X - A) / (B - A), 0.f, 1.f);
		return T * T * (3.f - 2.f * T);
	}

	const FLinearColor IronCol(0.03f, 0.03f, 0.032f, 0.45f);
	const FLinearColor RopeCol(0.07f, 0.055f, 0.04f, 0.9f);
	const FLinearColor SparCol(0.30f, 0.20f, 0.11f, 0.75f);
	const FLinearColor DarkCol(0.006f, 0.005f, 0.005f, 0.95f);
	const FLinearColor GlassCol(0.02f, 0.035f, 0.05f, 0.08f);
	const FLinearColor GoldCol(0.75f, 0.52f, 0.16f, 0.35f);
}

// ---------------------------------------------------------------------------------------------

UAntilliaShipGenerator::UAntilliaShipGenerator(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	bUseAsyncCooking = true;
	CastShadow = true;
}

float UAntilliaShipGenerator::KeelDepthAt(float U) const
{
	float Dl = D * (1.f + 0.08f * (-U)); // Hecklastigkeit: achtern tiefer
	if (U > 0.72f)
	{
		const float S = FMath::Clamp((U - 0.72f) / 0.28f, 0.f, 1.f);
		Dl *= FMath::Sqrt(FMath::Max(0.f, 1.f - S * S)); // gerundeter Vorfuss
	}
	return Dl;
}

float UAntilliaShipGenerator::RailHeightAt(float U) const
{
	const float Bulwark = 110.f;
	float H = DeckZ + Bulwark;
	H += SheerAt(U) * 1.25f;                                                      // Sprung (Reling etwas staerker als die Pforten)
	// Fregatten haben eine fast durchgehende Reling (Gangways zwischen Achterdeck und Back)
	// Schoner, Kutter und Briggs nach 1720 sind glattdecks: nur ein Hauch von Anstieg an den Enden
	const float CastleK = P.GunDecks == 1 ? 0.2f : (P.GunDecks == 0 && P.Castle < 0.5f ? 0.1f : 1.f);
	// Linienschiffe nach 1720: Achterdeck und Back als deutliche Stufe in sonst fast gerader Reling (keine Wellenlinie wie bei Galeonen)
	const bool bStep = P.GunDecks >= 2 && P.Castle < 0.5f;
	H += (80.f + P.Castle * 260.f) * CastleK * (bStep ? SmoothStep01(-0.50f, -0.58f, U) : SmoothStep01(-0.42f, -0.75f, U)); // Achterdeck / Poop
	H += (40.f + P.Castle * 140.f) * CastleK * (bStep ? 0.5f * SmoothStep01(0.62f, 0.68f, U) : SmoothStep01(0.55f, 0.8f, U)); // Back
	return H;
}

float UAntilliaShipGenerator::GunRowZ(int32 K) const
{
	// Fregatte: die Batterie steht auf dem Hauptdeck, die Pforten liegen gut einen Meter unter der Reling der Gangways
	// (vorher 3 m darunter: der Rumpf wirkte darueber wie eine schwarze Wand)
	if (P.GunDecks == 1) return DeckZ - 125.f;
	return 200.f + 210.f * K;
}

static FVector HullPoint(const UAntilliaShipGenerator* G, float U, float Z, float Side, float L, float RailMax,
	TFunctionRef<float(float, float)> HalfBeam, TFunctionRef<float(float)> Rail, TFunctionRef<float(float)> Keel);

float UAntilliaShipGenerator::SternSurfaceX(float Z, float Y) const
{
	auto HB = [this](float U, float Zz) { return HalfBeamAt(U, Zz); };
	auto RH = [this](float U) { return RailHeightAt(U); };
	auto KD = [this](float U) { return KeelDepthAt(U); };
	float RailMax = 0.f;
	for (int32 i = 0; i <= 20; ++i) RailMax = FMath::Max(RailMax, RailHeightAt(-1.f + i * 0.1f));
	const FVector E = HullPoint(this, -1.f, Z, 1.f, L, RailMax, HB, RH, KD);
	const float T = E.Y > 1.f ? FMath::Clamp(Y / E.Y, -1.f, 1.f) : 0.f;
	return E.X - SternBulge() * (1.f - T * T);
}

void UAntilliaShipGenerator::FlagStaff(FVector& OutFoot, FVector& OutTop) const
{
	const float Rz = RailHeightAt(-1.f);
	const float BackX = -L * 0.5f - 0.05f * L * FMath::Pow(FMath::Max(0.f, RailHeightAt(-1.f)) / FMath::Max(1.f, RailHeightAt(-1.f)), 0.8f); // Ueberhang des Spiegels an der Taffrail
	const float StaffH = FMath::Clamp(0.32f * B, 220.f, 620.f);
	OutFoot = FVector(BackX + 25.f, P.Guns >= 20 ? -55.f : 0.f, Rz - 20.f); // neben der Hecklaterne
	OutTop = OutFoot + FVector(-0.26f, 0.f, 0.966f) * StaffH; // 15 Grad nach achtern
}

float UAntilliaShipGenerator::StemX(float Z) const
{
	auto HB = [this](float U, float Zq) { return HalfBeamAt(U, Zq); };
	auto RH = [this](float U) { return RailHeightAt(U); };
	auto KD = [this](float U) { return KeelDepthAt(U); };
	float RailMax = 0.f;
	for (int32 i = 0; i <= 20; ++i) RailMax = FMath::Max(RailMax, RailHeightAt(-1.f + i * 0.1f));
	return HullPoint(this, 1.f, Z, 1.f, L, RailMax, HB, RH, KD).X;
}

float UAntilliaShipGenerator::BowspritStemZ() const
{
	const bool bSq = P.Rig == TEXT("square") || P.Rig == TEXT("galleon");
	const float RootX = L * 0.5f - 0.06f * L, RootZ = RailHeightAt(0.9f) - 70.f;
	const float Tn = FMath::Tan(FMath::DegreesToRadians(bSq ? 22.f : 12.f));
	// zwei Schritte genuegen: der Steven ist oben fast senkrecht
	float Z = RootZ + Tn * (StemX(RootZ) - RootX);
	Z = RootZ + Tn * (StemX(Z) - RootX);
	return Z;
}

FVector UAntilliaShipGenerator::KneePoint(float T) const
{
	// Galionsknie (Gallion): schwingt vom Vorfuss in einer Kurve nach vorn und oben bis unter den Bugspriet
	const float Zh = BowspritStemZ() - 0.04f * B - 20.f;
	const float Hk = FMath::Clamp(0.06f * L, 120.f, 420.f) * (P.GunDecks == 0 ? 0.6f : 1.f);
	const FVector P0(StemX(40.f) + 8.f, 0.f, 40.f);
	const FVector P2(StemX(Zh) + Hk, 0.f, Zh);
	// hohl geschwungen: unten dicht am Vorsteven, oben weit nach vorn unter die Figur
	const FVector P1(P0.X + Hk * 0.18f, 0.f, FMath::Lerp(P0.Z, Zh, 0.78f));
	return FMath::Lerp(FMath::Lerp(P0, P1, T), FMath::Lerp(P1, P2, T), T);
}

TArray<float> UAntilliaShipGenerator::SternTierZ() const
{
	TArray<float> Tiers;
	const float Sh = SheerAt(-1.f) * 0.8f;
	if (P.GunDecks == 0) { Tiers.Add(DeckZ + 20.f + Sh); return Tiers; } // kleine Heckfenster knapp unter dem Heckbord
	// Fregatte: grosse Kajuete auf dem Batteriedeck, eine Fensterreihe knapp ueber den Pforten
	// dazu eine kleinere Reihe im Schanzkleid des Achterdecks (wie bei Fregatten um 1780-1800 ueblich)
	if (P.GunDecks == 1) { Tiers.Add(GunRowZ(0) + 25.f + Sh); Tiers.Add(RailHeightAt(-1.f) - 75.f); return Tiers; }
	// Linienschiff: je eine Reihe auf den oberen Batteriedecks und unter der Poop
	for (int32 k = 1; k < P.GunDecks; ++k) Tiers.Add(GunRowZ(k) + 70.f + Sh);
	Tiers.Add(DeckZ + 105.f + Sh);
	return Tiers;
}

float UAntilliaShipGenerator::SheerAt(float U) const
{
	// Sprung nach Rissen der Zeit (z. B. Fregatten um 1780-1800): vorn gut 1 m, achtern etwa die Haelfte, mittschiffs am tiefsten
	const float Base = DeckZ + 110.f;
	return Base * (U > 0.f ? 0.27f : 0.15f) * U * U;
}

float UAntilliaShipGenerator::HalfBeamAt(float U, float Z) const
{
	// Rumpf aus Spantquerschnitten (nach Linienrissen von Fregatten und Linienschiffen um 1780-1805):
	//  - groesste Breite knapp ueber der Wasserlinie (Hoehe der unteren Barkhoelzer)
	//  - darueber Einzug der Bordwand (Tumblehome), bei Linienschiffen staerker
	//  - darunter runde Kimm mit etwas Aufkimmung mittschiffs, zu den Enden V-foermige, hohle Spanten
	//  - Bug oben voll und rund, unter Wasser scharf; achtern laeuft das Unterwasserschiff in den Achtersteven,
	//    oben bleibt der Spiegel breit (Gillung / Counter dazwischen)
	const float Rail = FMath::Max(RailHeightAt(U), 1.f);
	const float Zmb = (P.GunDecks >= 1 ? 0.22f : 0.18f) * DeckZ;      // Hoehe der groessten Breite
	const float Hup = FMath::Clamp((Z - Zmb) / FMath::Max(1.f, Rail - Zmb), 0.f, 1.f);
	const float Au = FMath::Abs(U);

	// Grundriss in Hoehe der groessten Breite
	float Plan;
	if (U >= 0.f) Plan = FMath::Pow(FMath::Max(0.f, 1.f - FMath::Pow(U, 2.6f)), 0.7f);
	else
	{
		// achtern: oben breiter Spiegel (0.55 B), zur Wasserlinie hin enger (Gillung zieht zum Steven)
		const float Hz = FMath::Clamp(Z / Rail, -1.f, 1.f);
		const float EndW = FMath::Lerp(0.16f, 0.56f, SmoothStep01(-0.05f, 0.55f, Hz));
		Plan = 1.f - FMath::Pow(Au, 3.0f) * (1.f - EndW);
	}
	Plan = FMath::Max(Plan, 0.f);

	float W;
	if (Z >= Zmb)
	{
		const float Tum = P.GunDecks >= 2 ? 0.19f : (P.GunDecks == 1 ? 0.13f : 0.08f);
		const float Tumble = 1.f - Tum * FMath::Pow(Hup, 1.7f);
		const float Flare = 0.10f * Hup * FMath::Max(U - 0.6f, 0.f) / 0.4f;   // ausfallender Bug
		W = Plan * (Tumble + Flare);
	}
	else
	{
		const float Dl = FMath::Max(KeelDepthAt(U), 1.f);
		const float K = FMath::Clamp((Zmb - Z) / (Zmb + Dl), 0.f, 1.f);          // 0 groesste Breite .. 1 Kiel
		const float Kw = FMath::Clamp(-Z / Dl, 0.f, 1.f);                        // 0 Wasserlinie .. 1 Kiel
		float Under = Plan;
		if (U < 0.f)
		{
			const float Run = FMath::Pow(Au, 6.f);                                  // Achterschiff laeuft zum Ruder hin zusammen
			Under *= 1.f - FMath::Min(1.f, Kw * 8.f) * Run * 0.95f;
			Under *= 1.f - Kw * FMath::Pow(Au, 1.6f) * 0.5f;
		}
		else
		{
			Under *= 1.f - Kw * FMath::Pow(U, 1.5f) * 0.65f;
		}
		// Spantform: mittschiffs runde Kimm (p hoch, q < 1), an den Enden V-foermig
		const float Ex = FMath::Pow(Au, 1.3f);
		const float Pp = FMath::Lerp(2.5f, 1.5f, Ex);
		const float Qq = FMath::Lerp(0.72f, 1.05f, Ex);
		W = Under * FMath::Pow(FMath::Max(0.f, 1.f - FMath::Pow(K, Pp)), Qq);
	}
	return FMath::Max(W * B * 0.5f, 8.f);
}

// Punkt auf der Aussenhaut. Side: +1 Steuerbord, -1 Backbord.
static FVector HullPoint(const UAntilliaShipGenerator* G, float U, float Z, float Side, float L, float RailMax,
	TFunctionRef<float(float, float)> HalfBeam, TFunctionRef<float(float)> Rail, TFunctionRef<float(float)> Keel)
{
	const float Zc = FMath::Clamp(Z, -Keel(U), Rail(U));
	float X = U * L * 0.5f;
	// Steven fallen nach vorn aus, Heckspiegel haengt ueber
	X += FMath::Max(0.f, U - 0.5f) / 0.5f * (Zc + Keel(1.f) + 50.f) / (RailMax + 300.f) * 0.05f * L;
	// Heck: unten die eingezogene Gillung (Counter), oben der Spiegel mit kraeftigem Ueberhang (gewoelbt statt gerade)
	X -= FMath::Max(0.f, -U - 0.8f) / 0.2f * FMath::Pow(FMath::Max(0.f, Zc) / RailMax, 0.8f) * 0.05f * L;
	return FVector(X, Side * HalfBeam(U, Zc), Zc);
}

void UAntilliaShipGenerator::BuildShip(const FShipBuildParams& InParams)
{
	P = InParams;
	SternNameRaw.Reset(); // Name am Heck nach dem Neubau neu setzen
	L = FMath::Max(P.Length, 8.f) * 100.f;
	B = FMath::Max(P.Beam, 3.f) * 100.f;
	D = FMath::Max(P.Draft, 1.f) * 100.f;
	P.GunDecks = FMath::Clamp(P.GunDecks, 0, 3);
	P.Masts = FMath::Clamp(P.Masts, 1, 4);
	DeckZ = P.GunDecks == 0 ? 90.f + 2.4f * P.Length : 180.f + 210.f * P.GunDecks;

	ClearAllMeshSections();
	MastList.Reset();
	MuzzlesPort.Reset();
	MuzzlesStarboard.Reset();

	BuildHull();
	BuildGuns();
	BuildStern();
	BuildSpars();
	BuildFittings(); // nach den Masten: Nagelbaenke stehen an den Mastfuessen
	BuildRigging();
	BuildSailGeometry(true);

	FlagMID = nullptr;
	PennantMID = nullptr;
	if (FlagMaterial)
	{
		if (P.FlagTexture)
		{
			FlagMID = UMaterialInstanceDynamic::Create(FlagMaterial, this);
			FlagMID->SetTextureParameterValue(TEXT("FlagTex"), P.FlagTexture);
		}
		if (P.PennantTexture)
		{
			PennantMID = UMaterialInstanceDynamic::Create(FlagMaterial, this);
			PennantMID->SetTextureParameterValue(TEXT("FlagTex"), P.PennantTexture);
		}
	}
	BuildFlags(true);
}

// Heckflagge am Flaggenstock und langer Wimpel am Grossmast; beide wehen nach Lee (Material bewegt das Tuch)
void UAntilliaShipGenerator::BuildFlags(bool bCreate)
{
	if (MastList.Num() == 0) return;
	const float DownWind = FMath::DegreesToRadians(CurWindRel + 180.f);
	const FVector Dir(FMath::Cos(DownWind), FMath::Sin(DownWind), 0.f);
	const float Droop = 0.12f * (1.f - FMath::Clamp(FMath::Abs(CurFill), 0.f, 1.f));
	const int32 NU = 24, NV = 10;

	auto MakeCloth = [&](FBuf& Bf, const FVector& Hoist, float Wf, float Hf, float TipScale)
	{
		const FLinearColor White(1.f, 1.f, 1.f, 0.8f);
		const int32 Base = Bf.V.Num();
		for (int32 v = 0; v <= NV; ++v)
			for (int32 u = 0; u <= NU; ++u)
			{
				const float Tu = (float)u / NU, Tv = (float)v / NV;
				const float Hh = Hf * FMath::Lerp(1.f, TipScale, Tu);
				const FVector Pt = Hoist + Dir * (Tu * Wf) + FVector(0.f, 0.f, -(Tv - 0.5f) * Hh - Hf * 0.5f - Droop * Tu * Wf);
				// ruhende Falten im Tuch (die Bewegung selbst kommt aus dem Material M_Flag)
				const FVector Side3 = FVector::CrossProduct(Dir, FVector::UpVector);
				Bf.Add(Pt + Side3 * (FMath::Sin(Tu * PI * 2.2f + Tv * 0.8f) * 0.12f * Hf * Tu), White, FVector2D(Tu, Tv));
			}
		for (int32 v = 0; v < NV; ++v)
			for (int32 u = 0; u < NU; ++u)
			{
				const int32 A = Base + v * (NU + 1) + u;
				Bf.Quad(A, A + 1, A + NU + 2, A + NU + 1);
			}
	};

	// Heckflagge am Flaggenstock (der Stock selbst gehoert zu den Beschlaegen, BuildFittings)
	FBuf Fl;
	{
		FVector Foot, Top;
		FlagStaff(Foot, Top);
		// Groesse nach Flaggenlisten der Zeit, aber kleiner als die riesigen Gefechtsflaggen: Breite ~0.42 der Schiffsbreite
		const float Wf = FMath::Clamp(0.30f * B, 150.f, 560.f); // etwa Breite des Heckspiegels
		MakeCloth(Fl, Top - (Top - Foot).GetSafeNormal() * 6.f, Wf, Wf * 0.5f, 1.f);
	}
	// Wimpel: am Topp des Grossmastes
	FBuf Pn;
	{
		const int32 MainIdx = MastList.Num() >= 2 ? 1 : 0;
		const FMastInfo& Mi = MastList[MainIdx];
		const FVector Top(Mi.X, 0.f, DeckZ - 40.f + Mi.Height + 30.f);
		const float Wp = FMath::Clamp(0.5f * L, 600.f, 3000.f);
		if (Mi.BrokenAt > 1.f) MakeCloth(Pn, Top + FVector(0, 0, 40.f), Wp, 60.f, 0.05f);
	}

	auto Push = [this, bCreate](FBuf& Bf, int32 Section, UMaterialInterface* Mat)
	{
		if (Bf.V.Num() == 0) { ClearMeshSection(Section); return; }
		TArray<FVector> N;
		TArray<FProcMeshTangent> Tan;
		AntilliaCalcTangents(Bf.V, Bf.T, Bf.UV, N, Tan);
		if (bCreate)
		{
			CreateMeshSection_LinearColor(Section, Bf.V, Bf.T, N, Bf.UV, Bf.C, Tan, false);
			if (Mat) SetMaterial(Section, Mat);
		}
		else
		{
			UpdateMeshSection_LinearColor(Section, Bf.V, N, Bf.UV, Bf.C, Tan);
		}
	};
	if (FlagMID) Push(Fl, SecFlag, FlagMID);
	if (PennantMID) Push(Pn, SecPennant, PennantMID);
}

// ---------------------------------------------------------------------------------------------
// Rumpf: Spantenloft mit Farbbaendern
// ---------------------------------------------------------------------------------------------

void UAntilliaShipGenerator::BuildHull()
{
	FBuf Hull;
	const FShipPaint& Pt = P.Paint;

	auto HB = [this](float U, float Z) { return HalfBeamAt(U, Z); };
	auto RH = [this](float U) { return RailHeightAt(U); };
	auto KD = [this](float U) { return KeelDepthAt(U); };
	float RailMax = 0.f;
	for (int32 i = 0; i <= 20; ++i) RailMax = FMath::Max(RailMax, RailHeightAt(-1.f + i * 0.1f));
	const float KeelMax = KeelDepthAt(-1.f);

	// Farbbaender in absoluter Hoehe
	struct FBand { float Z0, Z1; FLinearColor Col; };
	TArray<FBand> Bands;
	if (Pt.Bottom == 1) Bands.Add({ -10000.f, 30.f, FLinearColor(0.022f, 0.019f, 0.016f, 0.45f) }); // Teer
	else if (Pt.Bottom == 2) Bands.Add({ -10000.f, 30.f, FLinearColor(0.72f, 0.69f, 0.60f, 0.85f) });
	else if (Pt.Bottom == 0 || Pt.bCoppered) Bands.Add({ -10000.f, 30.f, FLinearColor(0.42f, 0.17f, 0.07f, 0.38f) });
	else              Bands.Add({ -10000.f, 30.f, FLinearColor(0.72f, 0.69f, 0.60f, 0.85f) });
	Bands.Add({ 30.f, 10000.f, WithRough(Pt.Hull, 0.6f) });
	if (P.GunDecks == 0)
	{
		Bands.Add({ DeckZ + 10.f, DeckZ + 95.f, WithRough(Pt.Strake, 0.6f) });
	}
	for (int32 k = 0; k < P.GunDecks; ++k)
	{
		const float Zp = GunRowZ(k);
		Bands.Add({ Zp - 55.f, Zp + 50.f, WithRough(Pt.Strake, 0.6f) });
	}
	// Kein Band mehr am Schanzkleid: Fregatten haben nur das Band der Batterie, darueber schwarz bis zur Reling
	// (vorher sah die Fregatte mit zwei Baendern wie ein Zweidecker aus)

	auto ColorAt = [&Bands](float Z) {
		FLinearColor Out = Bands[0].Col;
		for (const FBand& Bd : Bands) if (Z >= Bd.Z0 && Z < Bd.Z1) Out = Bd.Col;
		return Out;
	};

	// Hoehenstufen: gleichmaessig + doppelte Kanten an Farbgrenzen (harte Uebergaenge)
	struct FLevel { float Z; float ColorZ; };
	TArray<FLevel> Levels;
	const int32 NZ = 72;
	for (int32 j = 0; j <= NZ; ++j)
	{
		const float Z = FMath::Lerp(-KeelMax, RailMax, (float)j / NZ);
		Levels.Add({ Z, Z });
	}
	for (const FBand& Bd : Bands)
	{
		for (float E : { Bd.Z0, Bd.Z1 })
		{
			if (E > -KeelMax && E < RailMax)
			{
				Levels.Add({ E, E - 1.f });
				Levels.Add({ E + 0.01f, E + 1.f });
			}
		}
	}
	Levels.Sort([](const FLevel& A, const FLevel& Bb) { return A.Z < Bb.Z; });

	const int32 NS = 128;
	// Spantabstand: an Bug und Heck enger (dort aendert sich die Form schnell)
	auto StationU = [](int32 I, int32 N) { const float T = (float)I / N; return FMath::Lerp(-1.f + 2.f * T, -FMath::Cos(PI * T), 0.55f); };
	const int32 NL = Levels.Num();
	for (int32 SideIdx = 0; SideIdx < 2; ++SideIdx)
	{
		const float Side = SideIdx == 0 ? 1.f : -1.f;
		const int32 Base = Hull.V.Num();
		for (int32 i = 0; i <= NS; ++i)
		{
			const float U = StationU(i, NS);
			for (int32 j = 0; j < NL; ++j)
			{
				// Ueber der Wasserlinie folgen Baender und Plankengaenge dem Sprung (Farbe bleibt an ihrer Hoehenstufe: harte Kanten)
				const float Zs = Levels[j].Z + SheerAt(U) * SmoothStep01(30.f, 140.f, Levels[j].Z);
				const FVector Pnt = HullPoint(this, U, Zs, Side, L, RailMax, HB, RH, KD);
				Hull.Add(Pnt, ColorAt(Levels[j].ColorZ), FVector2D(Pnt.X / 200.f, (Pnt.Z - SheerAt(U) * SmoothStep01(30.f, 140.f, Levels[j].Z)) / 200.f));
			}
		}
		for (int32 i = 0; i < NS; ++i)
		{
			for (int32 j = 0; j < NL - 1; ++j)
			{
				const int32 A = Base + i * NL + j, Bq = Base + (i + 1) * NL + j;
				if (Side > 0) Hull.Quad(A, Bq, Bq + 1, A + 1);
				else          Hull.Quad(A, A + 1, Bq + 1, Bq);
			}
		}
	}

	// Deck, Schanzkleid innen und Reling. Fregatten: in der Kuhl (zwischen Achterdeck und Back) nur die Laufgaenge
	// an den Seiten, darunter das Batteriedeck mit der Hauptbatterie; Wegerung (Innenhaut) rot wie das Schanzkleid
	const FLinearColor DeckCol = WithRough(Pt.Deck, 0.85f);
	const FLinearColor TrimCol = WithRough(Pt.Trim, 0.7f);
	const int32 ND = 90;
	TArray<float> Us;
	for (int32 i = 0; i <= ND; ++i) Us.Add(-0.995f + 1.97f * i / ND);
	if (P.GunDecks == 1)
	{
		for (float Ub : { WaistU0, WaistU1 }) { Us.Add(Ub - 0.0005f); Us.Add(Ub + 0.0005f); }
		Us.Sort();
	}
	TArray<int32> DeckL, DeckR, GL, GR, InL, InR, TopOutL, TopOutR, TopInL, TopInR;
	TArray<int32> FlL, FlR, LnBL, LnBR, LnTL, LnTR, EgTL, EgTR, EgBL, EgBR;
	const float GwDrop = 28.f; // Dicke der Laufgaenge (Planken + Balken)
	for (int32 i = 0; i < Us.Num(); ++i)
	{
		const float U = Us[i];
		const float Rail = RailHeightAt(U);
		const float Dz = Rail - 110.f;
		const FVector Out = HullPoint(this, U, Dz, 1.f, L, RailMax, HB, RH, KD);
		const FVector OutTop = HullPoint(this, U, Rail, 1.f, L, RailMax, HB, RH, KD);
		const float Inset = 14.f;
		const float Yd = FMath::Max(Out.Y - Inset, 2.f);
		const float Yt = FMath::Max(OutTop.Y - Inset, 2.f);
		const float Yg = P.GunDecks == 1 ? FMath::Min(GangwayInnerY(U), Yd - 2.f) : Yd * 0.5f;
		DeckR.Add(Hull.Add(FVector(Out.X, Yd, Dz), DeckCol, FVector2D(Out.X / 150.f, Yd / 150.f)));
		DeckL.Add(Hull.Add(FVector(Out.X, -Yd, Dz), DeckCol, FVector2D(Out.X / 150.f, -Yd / 150.f)));
		GR.Add(Hull.Add(FVector(Out.X, Yg, Dz), DeckCol, FVector2D(Out.X / 150.f, Yg / 150.f)));
		GL.Add(Hull.Add(FVector(Out.X, -Yg, Dz), DeckCol, FVector2D(Out.X / 150.f, -Yg / 150.f)));
		InR.Add(Hull.Add(FVector(Out.X, Yd, Dz), TrimCol));
		InL.Add(Hull.Add(FVector(Out.X, -Yd, Dz), TrimCol));
		TopInR.Add(Hull.Add(FVector(OutTop.X, Yt, Rail), TrimCol));
		TopInL.Add(Hull.Add(FVector(OutTop.X, -Yt, Rail), TrimCol));
		TopOutR.Add(Hull.Add(OutTop + FVector(0, 0, 0.5f), TrimCol));
		TopOutL.Add(Hull.Add(FVector(OutTop.X, -OutTop.Y, OutTop.Z + 0.5f), TrimCol));
		if (P.GunDecks == 1)
		{
			const float Zf = WaistFloorZ(U);
			const FVector OutF = HullPoint(this, U, Zf, 1.f, L, RailMax, HB, RH, KD);
			const float Yf = FMath::Max(OutF.Y - Inset, 2.f);
			FlR.Add(Hull.Add(FVector(OutF.X, Yf, Zf), DeckCol, FVector2D(OutF.X / 150.f, Yf / 150.f)));
			FlL.Add(Hull.Add(FVector(OutF.X, -Yf, Zf), DeckCol, FVector2D(OutF.X / 150.f, -Yf / 150.f)));
			LnBR.Add(Hull.Add(FVector(OutF.X, Yf, Zf), TrimCol));
			LnBL.Add(Hull.Add(FVector(OutF.X, -Yf, Zf), TrimCol));
			LnTR.Add(Hull.Add(FVector(Out.X, Yd, Dz - GwDrop), TrimCol));
			LnTL.Add(Hull.Add(FVector(Out.X, -Yd, Dz - GwDrop), TrimCol));
			EgTR.Add(Hull.Add(FVector(Out.X, Yg, Dz), DeckCol));
			EgTL.Add(Hull.Add(FVector(Out.X, -Yg, Dz), DeckCol));
			EgBR.Add(Hull.Add(FVector(Out.X, Yg, Dz - GwDrop), DeckCol));
			EgBL.Add(Hull.Add(FVector(Out.X, -Yg, Dz - GwDrop), DeckCol));
		}
	}
	for (int32 i = 0; i + 1 < Us.Num(); ++i)
	{
		const bool bWaist = InWaist((Us[i] + Us[i + 1]) * 0.5f);
		Hull.Quad(DeckL[i], DeckL[i + 1], GL[i + 1], GL[i]);
		if (!bWaist) Hull.Quad(GL[i], GL[i + 1], GR[i + 1], GR[i]);
		Hull.Quad(GR[i], GR[i + 1], DeckR[i + 1], DeckR[i]);
		Hull.Quad(InR[i], InR[i + 1], TopInR[i + 1], TopInR[i]);
		Hull.Quad(InL[i], TopInL[i], TopInL[i + 1], InL[i + 1]);
		Hull.Quad(TopInR[i], TopInR[i + 1], TopOutR[i + 1], TopOutR[i]);
		Hull.Quad(TopInL[i], TopOutL[i], TopOutL[i + 1], TopInL[i + 1]);
		if (bWaist)
		{
			Hull.Quad(FlL[i], FlL[i + 1], FlR[i + 1], FlR[i]);                     // Batteriedeck
			Hull.Quad(LnBR[i], LnBR[i + 1], LnTR[i + 1], LnTR[i]);                 // Wegerung Stb
			Hull.Quad(LnBL[i], LnTL[i], LnTL[i + 1], LnBL[i + 1]);                 // Wegerung Bb
			Hull.Quad(EgBR[i], EgBR[i + 1], EgTR[i + 1], EgTR[i]);                 // Kante Laufgang Stb
			Hull.Quad(EgBL[i], EgTL[i], EgTL[i + 1], EgBL[i + 1]);                 // Kante Laufgang Bb
		}
	}
	// Schotten an den Enden der Kuhl (Achterdecks- und Backkante) vom Batteriedeck bis unter das obere Deck
	if (P.GunDecks == 1)
	{
		for (float Ub : { WaistU0, WaistU1 })
		{
			const float Dz = RailHeightAt(Ub) - 110.f, Zf = WaistFloorZ(Ub);
			const FVector O1 = HullPoint(this, Ub, Dz, 1.f, L, RailMax, HB, RH, KD);
			const FVector O0 = HullPoint(this, Ub, Zf, 1.f, L, RailMax, HB, RH, KD);
			const int32 A = Hull.Add(FVector(O0.X, -(O0.Y - 14.f), Zf), TrimCol), Bq = Hull.Add(FVector(O0.X, O0.Y - 14.f, Zf), TrimCol);
			const int32 Cq = Hull.Add(FVector(O1.X, O1.Y - 14.f, Dz), TrimCol), Dq = Hull.Add(FVector(O1.X, -(O1.Y - 14.f), Dz), TrimCol);
			if (Ub < 0.f) Hull.Quad(A, Bq, Cq, Dq); else Hull.Quad(A, Dq, Cq, Bq);
		}
	}

	Hull.Commit(this, SecHull, HullMaterial ? HullMaterial.Get() : WoodMaterial.Get());
}

// ---------------------------------------------------------------------------------------------
// Stueckpforten, Kanonen, Rusten (Planken fuer die Wanten), Ruder
// ---------------------------------------------------------------------------------------------

void UAntilliaShipGenerator::BuildGuns()
{
	FBuf Det;
	auto HB = [this](float U, float Z) { return HalfBeamAt(U, Z); };
	auto RH = [this](float U) { return RailHeightAt(U); };
	auto KD = [this](float U) { return KeelDepthAt(U); };
	float RailMax = 0.f;
	for (int32 i = 0; i <= 20; ++i) RailMax = FMath::Max(RailMax, RailHeightAt(-1.f + i * 0.1f));

	struct FRow { float Z; int32 PerSide; float W; float H; float Bore; float U0; float U1; };
	TArray<FRow> Rows;
	if (P.GunDecks == 0)
	{
		Rows.Add({ DeckZ + 50.f, FMath::Max(1, P.Guns / 2), 50.f, 42.f, 6.f, -0.55f, 0.55f });
	}
	else
	{
		const int32 Covered = FMath::RoundToInt(P.Guns * 0.85f);
		const int32 PerDeck = FMath::Max(1, Covered / P.GunDecks / 2);
		for (int32 k = 0; k < P.GunDecks; ++k)
		{
			const float Size = 1.f - 0.12f * k; // unten die schwersten Kaliber
			Rows.Add({ GunRowZ(k), PerDeck, 72.f * Size, 64.f * Size, 9.5f * Size, -0.62f, 0.66f });
		}
		const int32 Upper = FMath::Max(0, (P.Guns - Covered) / 2);
		if (Upper > 0) Rows.Add({ DeckZ + 55.f, Upper, 48.f, 40.f, 6.f, -0.62f, -0.2f });
	}

	const FLinearColor LidCol = WithRough(P.Paint.Lids, 0.6f);
	const FLinearColor RedCol(0.40f, 0.05f, 0.035f, 0.7f);
	for (const FRow& R : Rows)
	{
		for (int32 g = 0; g < R.PerSide; ++g)
		{
			const float T = R.PerSide == 1 ? 0.5f : (float)g / (R.PerSide - 1);
			const float U = FMath::Lerp(R.U0, R.U1, T);
			// Pforten folgen dem Sprung; Geschuetze auf dem Oberdeck (Achterdeck, Schoner) stehen auf dem oertlichen Deck
			const float Zr = R.Z >= DeckZ ? RailHeightAt(U) - 110.f + (R.Z - DeckZ) : R.Z + SheerAt(U);
			if (Zr > RailHeightAt(U) - 25.f) continue;
			for (float Side : { 1.f, -1.f })
			{
				const FVector Pnt = HullPoint(this, U, Zr, Side, L, RailMax, HB, RH, KD);
				const FVector Out(0.f, Side, 0.f);
				// Muendung fuer das Feuer (auch bei geschlossenen Pforten: im Gefecht sind sie offen)
				const FVector Muzzle = Pnt + Out * (55.f + R.Bore * 4.f) + FVector(0, 0, -3.f);
				(Side > 0 ? MuzzlesStarboard : MuzzlesPort).Add(Muzzle);
				// Speigatt mit Bleischuerze unter jeder zweiten Pforte (Hoehe des Decks)
				if (g % 2 == 0 && R.PerSide > 2)
				{
					const FVector Sc = HullPoint(this, U + 0.03f, Zr - R.H * 0.5f - 30.f, Side, L, RailMax, HB, RH, KD);
					Det.Box(Sc + Out * 1.5f, FVector(5.f, 1.5f, 3.5f), FQuat::Identity, DarkCol);
					Det.Box(Sc + Out * 1.f + FVector(0, 0, -8.f), FVector(8.f, 1.f, 9.f), FQuat::Identity, FLinearColor(0.20f, 0.20f, 0.21f, 0.5f));
				}
				// Geschuetze auf dem Oberdeck (Achterdeck/Back) stehen sichtbar: Lafette mit Wangen, Achsen und Blockraedern,
				// Rohr (auf See eingeholt hinter dem Deckel), Brooktau zur Bordwand und zwei Seitentaljen
				const bool bMainFrig = P.GunDecks == 1 && FMath::IsNearlyEqual(R.Z, GunRowZ(0));
				if (R.Z >= DeckZ || bMainFrig)
				{
					const FLinearColor CarCol(0.32f, 0.10f, 0.06f, 0.7f); // rot gestrichene Lafette
					const FLinearColor GunIronD(0.018f, 0.018f, 0.02f, 0.72f);
					const float Dk = R.Z >= DeckZ ? RailHeightAt(U) - 110.f : WaistFloorZ(U);
					// in der Kuhl sieht man die Pforte auch von innen: Oeffnung bzw. Deckel innen, roter Rahmen
					if (bMainFrig && InWaist(U))
					{
						const FVector Pi(Pnt.X, Pnt.Y - Side * 14.f, Zr);
						Det.Box(Pi - Out * 1.5f, FVector(R.W * 0.5f + 6.f, 1.f, R.H * 0.5f + 6.f), FQuat::Identity, RedCol * 0.8f);
						Det.Box(Pi - Out * 2.5f, FVector(R.W * 0.5f, 1.f, R.H * 0.5f), FQuat::Identity, bPortsOpen ? DarkCol : RedCol);
						// Knie (Spant) zwischen dieser und der naechsten Pforte
						if (g + 1 < R.PerSide)
						{
							const float Un = FMath::Lerp(R.U0, R.U1, (float)(g + 1) / (R.PerSide - 1));
							const float Um2 = (U + Un) * 0.5f;
							if (InWaist(Um2))
							{
								const float Zt = RailHeightAt(Um2) - 110.f - 28.f, Zb = WaistFloorZ(Um2);
								const FVector Pm = HullPoint(this, Um2, (Zt + Zb) * 0.5f, Side, L, RailMax, HB, RH, KD);
								Det.Box(FVector(Pm.X, Pm.Y - Side * 19.f, (Zt + Zb) * 0.5f), FVector(9.f, 5.f, (Zt - Zb) * 0.5f), FQuat::Identity, RedCol * 0.7f);
							}
						}
					}
					const float Lc = R.Bore * 13.f, Wc = R.Bore * 2.6f;
					const float Run = bPortsOpen ? 18.f : 55.f;
					const FVector Front(Pnt.X, Pnt.Y - Side * (16.f + Run), Dk);
					const FVector Fx(1.f, 0.f, 0.f);
					const float AxisZ = Zr - 3.f;
					for (float Xs : { -1.f, 1.f })
					{
						// Wange in zwei Stufen (vorn hoch, achtern niedriger)
						const FVector Wf = Front + Fx * (Xs * Wc) - Out * (Lc * 0.25f);
						Det.Box(Wf + FVector(0, 0, (AxisZ - Dk) * 0.5f), FVector(2.5f, Lc * 0.25f, (AxisZ - Dk) * 0.5f), FQuat::Identity, CarCol);
						const FVector Wb = Front + Fx * (Xs * Wc) - Out * (Lc * 0.72f);
						Det.Box(Wb + FVector(0, 0, (AxisZ - Dk) * 0.35f), FVector(2.5f, Lc * 0.22f, (AxisZ - Dk) * 0.35f), FQuat::Identity, CarCol);
						// Blockraeder vorn und achtern
						for (float Tw : { 0.12f, 0.85f })
						{
							const FVector Wh = Front + Fx * (Xs * (Wc + 4.f)) - Out * (Lc * Tw) + FVector(0, 0, R.Bore * 1.7f);
							Det.Tube(Wh - Fx * 2.5f, Wh + Fx * 2.5f, R.Bore * 1.7f, R.Bore * 1.7f, CarCol, 10);
						}
					}
					for (float Tw : { 0.12f, 0.85f })
						Det.Box(Front - Out * (Lc * Tw) + FVector(0, 0, R.Bore * 1.7f), FVector(Wc + 6.f, 4.f, 3.5f), FQuat::Identity, CarCol);
					// Rohr: bei offener Pforte schliesst das Aussenrohr an, sonst ganz innen
					const FVector Br = Front - Out * (Lc * 0.92f) + FVector(0, 0, AxisZ - Dk);
					const FVector Mz = bPortsOpen ? (Pnt - Out * 30.f + FVector(0, 0, -3.f)) : (Front + Out * 10.f + FVector(0, 0, AxisZ - Dk));
					const float Rb2 = R.Bore * 2.0f;
					Det.Tube(Br, Mz, Rb2 * 1.05f, bPortsOpen ? Rb2 : Rb2 * 0.7f, GunIronD, 10);
					Det.Tube(Br, Br - Out * 5.f, Rb2 * 1.05f, Rb2 * 0.6f, GunIronD, 10);
					Det.Tube(Br - Out * 5.f, Br - Out * 11.f, R.Bore * 0.7f, R.Bore * 0.9f, GunIronD, 8); // Traube
					if (!bPortsOpen) Det.Tube(Mz, Mz + Out * 0.5f, Rb2 * 0.7f, R.Bore * 0.75f, GunIronD, 10);
					// Brooktau von zwei Ringbolzen an der Bordwand um die Traube; Seitentaljen zur Wange
					const FVector Inner(Pnt.X, Pnt.Y - Side * 14.f, AxisZ - 10.f);
					for (float Xs : { -1.f, 1.f })
					{
						const FVector Rb3 = Inner + Fx * (Xs * (R.W * 0.5f + 18.f));
						Det.Tube(Rb3, Br - Out * 9.f + FVector(0, 0, -2.f), 1.6f, 1.6f, RopeCol, 4);
						const FVector Tk = Inner + Fx * (Xs * (R.W * 0.5f + 34.f)) + FVector(0, 0, -12.f);
						const FVector Tc2 = Front + Fx * (Xs * (Wc + 3.f)) - Out * (Lc * 0.2f) + FVector(0, 0, (AxisZ - Dk) * 0.6f);
						Det.Tube(Tk, Tc2, 1.2f, 1.2f, RopeCol, 4);
						Det.Tube(Tk + FVector(0, 0, 3.f), Tc2 + FVector(0, 0, 3.f), 1.2f, 1.2f, RopeCol, 4);
						Det.Box(FMath::Lerp(Tk, Tc2, 0.25f), FVector(3.f, 3.f, 4.f), FQuat::Identity, CarCol * 0.6f); // Block
					}
				}
				if (!bPortsOpen)
				{
					// Auf See: Deckel bundig zu (Rahmen sichtbar als Fuge), Kanonen eingeholt
					Det.Box(Pnt + Out * 1.5f, FVector(R.W * 0.5f + 4.f, 1.5f, R.H * 0.5f + 4.f), FQuat::Identity, DarkCol);
					Det.Box(Pnt + Out * 2.5f, FVector(R.W * 0.5f + 2.f, 2.f, R.H * 0.5f + 2.f), FQuat::Identity, LidCol);
					// Scharnierbaender oben
					for (float Hx : { -0.3f, 0.3f })
						Det.Box(Pnt + Out * 4.5f + FVector(Hx * R.W, 0.f, R.H * 0.5f - 6.f), FVector(2.f, 1.f, 7.f), FQuat::Identity, IronCol);
					// Deckel aus zwei Lagen Planken: waagerechte Fugen, Ringbolzen fuer das Pfortenreep, Rahmenleiste (Futterung) ringsum
					for (float Fz : { -0.17f, 0.17f })
						Det.Box(Pnt + Out * 4.6f + FVector(0.f, 0.f, Fz * R.H), FVector(R.W * 0.5f, 0.5f, 0.8f), FQuat::Identity, DarkCol);
					Det.Box(Pnt + Out * 5.f + FVector(0.f, 0.f, -R.H * 0.28f), FVector(2.2f, 1.5f, 2.2f), FQuat::Identity, IronCol);
					{
						const FLinearColor FrameCol = WithRough(P.Paint.Strake * 0.75f, 0.65f);
						const float Fw = 5.f, Hw = R.W * 0.5f + 4.f + Fw, Hh2 = R.H * 0.5f + 4.f + Fw;
						Det.Box(Pnt + Out * 3.f + FVector(0.f, 0.f, Hh2 - Fw * 0.5f), FVector(Hw, 3.f, Fw * 0.5f), FQuat::Identity, FrameCol);
						Det.Box(Pnt + Out * 3.f + FVector(0.f, 0.f, -Hh2 + Fw * 0.5f), FVector(Hw, 3.f, Fw * 0.5f), FQuat::Identity, FrameCol);
						for (float Sx : { -1.f, 1.f })
							Det.Box(Pnt + Out * 3.f + FVector(Sx * (Hw - Fw * 0.5f), 0.f, 0.f), FVector(Fw * 0.5f, 3.f, Hh2), FQuat::Identity, FrameCol);
					}
					continue;
				}
				// dunkle Oeffnung, roter Rahmen innen, Deckel aufgeklappt
				Det.Box(Pnt + Out * 2.f, FVector(R.W * 0.5f, 3.f, R.H * 0.5f), FQuat::Identity, DarkCol);
				Det.Box(Pnt + Out * 1.f, FVector(R.W * 0.5f + 5.f, 1.5f, R.H * 0.5f + 5.f), FQuat::Identity, RedCol);
				const FQuat LidRot(FVector::ForwardVector, FMath::DegreesToRadians(-Side * 65.f));
				const FVector Hinge = Pnt + FVector(0, 0, R.H * 0.5f + 4.f);
				Det.Box(Hinge + LidRot.RotateVector(FVector(0, 0, R.H * 0.5f)) + Out * 4.f, FVector(R.W * 0.5f + 3.f, 3.f, R.H * 0.5f + 3.f), LidRot, LidCol);
				// Kanonenrohr aus geschwaerztem Gusseisen: konisch, Verstaerkungsring, Muendungswulst, dunkle Seele
				const FVector Breech = Pnt - Out * 30.f;
				const FLinearColor GunIron(0.018f, 0.018f, 0.02f, 0.72f);
				const float Rb = R.Bore * 2.0f, Rm = R.Bore * 1.45f;
				const FVector Ring = FMath::Lerp(Breech, Muzzle, 0.45f);
				const FVector Neck = FMath::Lerp(Breech, Muzzle, 0.86f);
				Det.Tube(Breech, Ring, Rb, Rb * 0.9f, GunIron, 10);
				Det.Tube(Ring - Out * 2.f, Ring + Out * 4.f, Rb * 0.98f, Rb * 0.98f, GunIron, 10);
				Det.Tube(Ring, Neck, Rb * 0.86f, Rm, GunIron, 10);
				Det.Tube(Neck, Muzzle - Out * 4.f, Rm, Rm * 1.28f, GunIron, 10); // Muendungswulst
				Det.Tube(Muzzle - Out * 4.f, Muzzle, Rm * 1.28f, Rm * 1.2f, GunIron, 10);
				Det.Tube(Muzzle, Muzzle + Out * 0.6f, Rm * 1.2f, R.Bore * 0.75f, GunIron, 10); // Stirnflaeche
				Det.Tube(Muzzle + Out * 0.6f, Muzzle - Out * 8.f, R.Bore * 0.75f, 0.5f, DarkCol, 8); // Seele
			}
		}
	}

	Det.Commit(this, SecDetail, WoodMaterial);
}

// ---------------------------------------------------------------------------------------------
// Beschlaege der Aussenhaut: Barkhoelzer, Kiel und Steven, Fallreep, Kranbalken mit Ankern
// ---------------------------------------------------------------------------------------------

void UAntilliaShipGenerator::SetSternName(const FString& Name)
{
	if (Name == SternNameRaw && SternNameText) return;
	SternNameRaw = Name;
	// Am Heck steht nur der Name, ohne Vorsatz (HMS, USS ...), in Grossbuchstaben
	FString N = Name;
	for (const TCHAR* Pre : { TEXT("HMS "), TEXT("USS "), TEXT("HMS"), TEXT("USS") })
		if (N.StartsWith(Pre)) { N.RightChopInline(FCString::Strlen(Pre)); break; }
	N = N.TrimStartAndEnd().ToUpper();
	SternNameShown = N;
	if (!SternNameText)
	{
		SternNameText = NewObject<UTextRenderComponent>(GetOwner() ? (UObject*)GetOwner() : (UObject*)this, NAME_None, RF_Transient);
		SternNameText->SetMobility(EComponentMobility::Movable);
		SternNameText->SetCastShadow(false);
		SternNameText->SetHorizontalAlignment(EHTA_Center);
		SternNameText->SetVerticalAlignment(EVRTA_TextCenter);
		SternNameText->SetTextRenderColor(FColor(214, 168, 72));
		SternNameText->RegisterComponent();
		SternNameText->AttachToComponent(this, FAttachmentTransformRules::KeepRelativeTransform);
	}
	auto HB = [this](float U, float Z) { return HalfBeamAt(U, Z); };
	auto RH = [this](float U) { return RailHeightAt(U); };
	auto KD = [this](float U) { return KeelDepthAt(U); };
	float RailMax = 0.f;
	for (int32 i = 0; i <= 20; ++i) RailMax = FMath::Max(RailMax, RailHeightAt(-1.f + i * 0.1f));
	const TArray<float> Tiers = SternTierZ();
	const float Hn = P.GunDecks == 0 ? 45.f : 85.f;
	const float Z = (Tiers.Num() ? Tiers[0] : DeckZ) - Hn * 0.5f - (P.Guns >= 20 ? 48.f : 26.f);
	// Das Namensbrett sitzt (wie die Fenster) in der Flucht der untersten Fensterreihe, nicht auf dem schraegen Spiegel darunter
	const FVector Edge = HullPoint(this, -1.f, (Tiers.Num() && P.Guns >= 20) ? Tiers[0] : Z, 1.f, L, RailMax, HB, RH, KD);
	SternNameText->SetRelativeLocation(FVector(Edge.X - SternBulge() - 7.f, 0.f, Z));
	SternNameText->SetRelativeRotation(FRotator(0.f, 180.f, 0.f));
	SternNameText->SetWorldSize(FMath::Clamp(0.028f * B, 13.f, 30.f));
	SternNameText->SetText(FText::FromString(N));
}

void UAntilliaShipGenerator::SetPortsOpen(bool bOpen)
{
	if (bOpen == bPortsOpen) return;
	bPortsOpen = bOpen;
	MuzzlesPort.Reset();
	MuzzlesStarboard.Reset();
	BuildGuns();
}

void UAntilliaShipGenerator::BuildFittings()
{
	FBuf Ft;
	auto HB = [this](float U, float Z) { return HalfBeamAt(U, Z); };
	auto RH = [this](float U) { return RailHeightAt(U); };
	auto KD = [this](float U) { return KeelDepthAt(U); };
	float RailMax = 0.f;
	for (int32 i = 0; i <= 20; ++i) RailMax = FMath::Max(RailMax, RailHeightAt(-1.f + i * 0.1f));
	auto HP = [&](float U, float Z, float Side) { return HullPoint(this, U, Z, Side, L, RailMax, HB, RH, KD); };
	const FLinearColor HullCol = WithRough(P.Paint.Hull, 0.5f);
	const FLinearColor Timber(0.11f, 0.075f, 0.045f, 0.8f);
	const float Sz = FMath::Clamp(B / 1000.f, 0.5f, 1.6f); // Massstab der Beschlaege

	// --- Barkhoelzer: dicke Plankengaenge, die als Leisten aus der Bordwand treten und dem Sprung folgen ---
	// (Bauvorschrift: unter den Pforten der untersten Batterie die Hauptbarkhoelzer, bei Mehrdeckern weitere
	// zwischen den Batterien; kleine Schiffe ein Barkholz in Hoehe des Decks)
	struct FWale { float Z0, Z1, T; };
	TArray<FWale> Wales;
	if (P.GunDecks == 0) Wales.Add({ DeckZ - 40.f, DeckZ - 8.f, 9.f * Sz });
	for (int32 k = 0; k < P.GunDecks; ++k)
	{
		const float Zp = GunRowZ(k), Hh = 64.f * (1.f - 0.12f * k) * 0.5f;
		Wales.Add({ Zp - Hh - 75.f, Zp - Hh - 14.f, (k == 0 ? 16.f : 10.f) * Sz });
	}
	// Schandeck-Leiste unter der Reling (alle Schiffe)
	const int32 NW = 110;
	for (const FWale& W : Wales)
	{
		for (float Side : { 1.f, -1.f })
		{
			TArray<int32> I0, I1, O0, O1;
			for (int32 i = 0; i <= NW; ++i)
			{
				const float Tt = (float)i / NW;
				const float U = FMath::Lerp(-0.985f + 1.98f * Tt, -0.985f * FMath::Cos(PI * Tt) + 0.005f * Tt, 0.55f);
				const float Sh = SheerAt(U);
				const FVector A = HP(U, W.Z0 + Sh, Side), Bv = HP(U, W.Z1 + Sh, Side);
				// Leiste verjuengt sich zu Bug und Heck
				const float Tk = W.T * FMath::Lerp(1.f, 0.4f, FMath::Pow(FMath::Abs(U), 6.f));
				// Normale der Bordwand im Grundriss (am runden Bug zeigt sie nach vorn, nicht zur Seite)
				const FVector Tg = HP(FMath::Min(U + 0.004f, 1.f), W.Z0 + Sh, Side) - HP(U - 0.004f, W.Z0 + Sh, Side);
				const FVector N = (FVector(-Tg.Y, Tg.X, 0.f) * Side).GetSafeNormal();
				I0.Add(Ft.Add(A, HullCol, FVector2D(A.X / 200.f, 0.f)));
				I1.Add(Ft.Add(Bv, HullCol, FVector2D(A.X / 200.f, 0.2f)));
				O0.Add(Ft.Add(A + N * Tk, HullCol, FVector2D(A.X / 200.f, 0.05f)));
				O1.Add(Ft.Add(Bv + N * Tk, HullCol, FVector2D(A.X / 200.f, 0.15f)));
			}
			for (int32 i = 0; i < NW; ++i)
			{
				if (Side > 0)
				{
					Ft.Quad(O0[i], O0[i + 1], O1[i + 1], O1[i]); // aussen
					Ft.Quad(O1[i], O1[i + 1], I1[i + 1], I1[i]); // oben
					Ft.Quad(I0[i], I0[i + 1], O0[i + 1], O0[i]); // unten
				}
				else
				{
					Ft.Quad(O0[i], O1[i], O1[i + 1], O0[i + 1]);
					Ft.Quad(O1[i], I1[i], I1[i + 1], O1[i + 1]);
					Ft.Quad(I0[i], O0[i], O0[i + 1], I0[i + 1]);
				}
			}
		}
	}

	// --- Kiel, Vorsteven und Achtersteven: ein durchgehendes Profil (Kiel, runder Vorfuss, Vorsteven bis zur Back) ---
	{
		const float KW = FMath::Clamp(0.028f * B, 12.f, 36.f); // halbe Kielbreite
		TArray<FVector> Line; // Mittellinie auf der Aussenhaut
		TArray<float> Depth;  // wie weit das Holz aus dem Rumpf tritt
		for (int32 i = 0; i <= 30; ++i)
		{
			const float U = FMath::Lerp(-0.995f, 0.9f, (float)i / 30);
			Line.Add(FVector(HP(U, 0.f, 1.f).X, 0.f, -KeelDepthAt(U)));
			Depth.Add(30.f * Sz);
		}
		const float Zs0 = -KeelDepthAt(0.93f), Zs1 = RailHeightAt(1.f) - 25.f;
		for (int32 i = 1; i <= 24; ++i)
		{
			const float Z = FMath::Lerp(Zs0, Zs1, (float)i / 24);
			const float Uu = Z < 0.f ? FMath::Lerp(1.f, 0.9f, FMath::Pow(FMath::Clamp(-Z / FMath::Max(1.f, -Zs0), 0.f, 1.f), 2.f)) : 1.f;
			Line.Add(FVector(HP(Uu, Z, 1.f).X, 0.f, Z));
			Depth.Add(FMath::Lerp(30.f, 20.f, (float)i / 24) * Sz);
		}
		// unter Wasser wie das Unterwasserschiff (Kupfer, Teer oder weiss), darueber in Rumpffarbe
		const FLinearColor BottomCol = P.Paint.Bottom == 1 ? FLinearColor(0.022f, 0.019f, 0.016f, 0.45f) : ((P.Paint.Bottom == 0 || (P.Paint.Bottom < 0 && P.Paint.bCoppered)) ? FLinearColor(0.42f, 0.17f, 0.07f, 0.38f) : FLinearColor(0.72f, 0.69f, 0.60f, 0.85f));
		TArray<int32> IL, IR, OL, OR;
		for (int32 i = 0; i < Line.Num(); ++i)
		{
			const FLinearColor Kc = Line[i].Z < 30.f ? BottomCol : HullCol;
			const FVector Tg = (Line[FMath::Min(i + 1, Line.Num() - 1)] - Line[FMath::Max(i - 1, 0)]).GetSafeNormal();
			const FVector N(Tg.Z, 0.f, -Tg.X); // nach aussen (unter dem Kiel nach unten, am Steven nach vorn)
			const FVector In = Line[i] - N * 6.f, Out = Line[i] + N * Depth[i];
			IL.Add(Ft.Add(In + FVector(0, -KW, 0), Kc)); IR.Add(Ft.Add(In + FVector(0, KW, 0), Kc));
			OL.Add(Ft.Add(Out + FVector(0, -KW * 0.8f, 0), Kc)); OR.Add(Ft.Add(Out + FVector(0, KW * 0.8f, 0), Kc));
		}
		for (int32 i = 0; i + 1 < Line.Num(); ++i)
		{
			Ft.Quad(OL[i], OL[i + 1], OR[i + 1], OR[i]);   // Aussenkante
			Ft.Quad(IR[i], OR[i], OR[i + 1], IR[i + 1]);   // Steuerbordflanke
			Ft.Quad(IL[i], IL[i + 1], OL[i + 1], OL[i]);   // Backbordflanke
		}
		// Achtersteven mit Ruder davor liegt im Ruder; hier nur der Hacken unter dem Ruder
		const FVector Heel(HP(-1.f, 0.f, 1.f).X - 20.f, 0.f, -KeelDepthAt(-1.f) - 15.f * Sz);
		Ft.Box(Heel, FVector(30.f * Sz, KW * 0.9f, 15.f * Sz), FQuat::Identity, Timber);
	}

	// --- Fallreep: Trittleisten mittschiffs bis zur Pforte im Schanzkleid, mit Handtauen ---
	{
		const float Ue = 0.04f;
		const float Top = RailHeightAt(Ue) - 25.f;
		const int32 NStep = FMath::Clamp(FMath::RoundToInt((Top - 40.f) / 34.f), 3, 30);
		for (float Side : { 1.f, -1.f })
		{
			for (int32 s = 0; s < NStep; ++s)
			{
				const float Z = 40.f + (Top - 40.f) * s / NStep;
				const FVector Hp = HP(Ue, Z, Side);
				Ft.Box(Hp + FVector(0, Side * 6.f, 0), FVector(22.f * Sz, 6.f, 3.f), FQuat::Identity, Timber);
			}
			for (float Dx : { -32.f, 32.f })
			{
				const FVector A = HP(Ue, Top + 60.f, Side) + FVector(Dx * Sz, Side * 30.f, 0.f);
				const FVector Bm = HP(Ue, 60.f, Side) + FVector(Dx * Sz, Side * 22.f, 0.f);
				Ft.Tube(A, Bm, 1.6f, 1.6f, RopeCol, 4);
				Ft.Tube(A, A - FVector(0, Side * 26.f, 0), 2.5f, 2.5f, IronCol, 4); // Relingsstuetze
			}
		}
	}

	// --- Kranbalken und Anker (vor Anker liegend gekattet, am Kranbalken haengend) ---
	if (P.Length >= 14.f)
	{
		const float Uc = 0.86f;
		const float Zc = RailHeightAt(Uc) - 20.f;
		const float Shank = FMath::Clamp(0.36f * B, 170.f, 620.f);
		const FLinearColor AnchorIron(0.035f, 0.033f, 0.03f, 0.55f);
		for (float Side : { 1.f, -1.f })
		{
			const FVector Root = HP(Uc, Zc, Side);
			const FVector Dir = FVector(0.45f, Side * 0.86f, 0.18f).GetSafeNormal();
			const float Len = FMath::Clamp(0.07f * B + 60.f, 80.f, 200.f);
			const FVector Tip = Root + Dir * Len;
			Ft.Box((Root + Tip) * 0.5f, FVector(Len * 0.5f, 11.f * Sz, 11.f * Sz), Dir.Rotation().Quaternion(), Timber);
			Ft.Box(Tip + FVector(0, 0, 2.f), FVector(13.f * Sz, 13.f * Sz, 13.f * Sz), FQuat::Identity, GoldCol); // Katzenkopf (oft geschnitzt)
			// Anker gekattet: Ring unter dem Katzenkopf, Stock laengsschiffs an der Bordwand, Arme quer dazu.
			// Der Schaft haengt schraeg nach aussen, die innere Flunke liegt am Bug an (auf der Ankerplatte).
			const FVector Tg = HP(Uc + 0.01f, Zc, Side) - HP(Uc - 0.01f, Zc, Side);
			const FVector Out = (FVector(-Tg.Y, Tg.X, 0.f) * Side).GetSafeNormal();
			const FVector Fwd = FVector::CrossProduct(FVector::UpVector, Out).GetSafeNormal() * Side;
			const float ArmR = Shank * 0.36f;
			const FVector Ring = Tip - FVector(0, 0, 32.f);
			const FVector Crown = Ring - FVector(0, 0, Shank) + Out * (ArmR * 0.75f);
			const FVector ShDir = (Crown - Ring).GetSafeNormal();
			const FVector Hd = Ring + ShDir * (Shank * 0.1f);
			// Ring (achteckig angenaehert) quer zum Stock
			{
				FVector Prev = Ring + Out * 11.f * Sz;
				for (int32 k = 1; k <= 8; ++k)
				{
					const float A = (float)k / 8 * 2.f * PI;
					const FVector Pt = Ring + (Out * FMath::Cos(A) + FVector::UpVector * FMath::Sin(A)) * 11.f * Sz;
					Ft.Tube(Prev, Pt, 2.2f * Sz, 2.2f * Sz, AnchorIron, 5);
					Prev = Pt;
				}
			}
			Ft.Tube(Hd - ShDir * 14.f * Sz, Crown, 5.5f * Sz, 8.f * Sz, AnchorIron, 8);
			// Holzstock: zwei Haelften, zur Mitte dicker, zu den Enden schlanker, mit vier eisernen Baendern
			{
				const float Sl = Shank * 0.48f;
				const FLinearColor StockWood(0.24f, 0.17f, 0.11f, 0.85f);
				for (float E : { 1.f, -1.f })
					Ft.Tube(Hd, Hd + Fwd * (E * Sl), 10.f * Sz, 5.5f * Sz, StockWood, 6);
				for (float Tb : { -0.75f, -0.25f, 0.25f, 0.75f })
				{
					const FVector Bc = Hd + Fwd * (Tb * Sl);
					const float Rb = FMath::Lerp(10.f, 5.5f, FMath::Abs(Tb)) * Sz + 1.2f;
					Ft.Tube(Bc - Fwd * 2.5f, Bc + Fwd * 2.5f, Rb, Rb, AnchorIron, 6);
				}
			}
			// Arme im Bogen aus dem Kreuz, Flunken (Pfluegscharen) an den Enden
			const FVector Side2 = FVector::CrossProduct(ShDir, Fwd).GetSafeNormal() * ((FVector::DotProduct(FVector::CrossProduct(ShDir, Fwd), Out) > 0.f) ? 1.f : -1.f);
			for (float Arm : { 1.f, -1.f })
			{
				FVector Prev = Crown;
				for (int32 k = 1; k <= 5; ++k)
				{
					const float A = (float)k / 5 * 1.05f;
					const FVector Pt = Crown + Side2 * (Arm * FMath::Sin(A) * ArmR) - ShDir * ((1.f - FMath::Cos(A)) * ArmR);
					Ft.Tube(Prev, Pt, 7.f * Sz, 5.5f * Sz, AnchorIron, 6);
					Prev = Pt;
				}
				// Flunke: flache Platte, zum Schaft hin geneigt
				const FVector Fl0 = Prev + ShDir * (12.f * Sz) - Side2 * (Arm * 5.f);
				const FVector Fz = (-ShDir * 0.8f + Side2 * Arm * 0.6f).GetSafeNormal();
				const FQuat Fq = FRotationMatrix::MakeFromXZ(Fwd, Fz).ToQuat();
				Ft.Box(Fl0, FVector(15.f * Sz, 2.5f, 20.f * Sz), Fq, AnchorIron);
			}
			// Kattlaeufer: Tau vom Katzenkopf zum Ring
			Ft.Tube(Tip, Ring + FVector(0, 0, 11.f * Sz), 2.5f, 2.5f, RopeCol, 4);
		}
	}

	// ===== aus BuildGuns verschoben (aendert sich nicht mit den Pforten) =====
	// --- Ruder: Blatt vom Kiel bis unter die Gillung, unten breit, oben schmal; Fingerlinge und Ruderoesen aus Eisen ---
	const TArray<float> SternTiers = SternTierZ();
	{
		const float Ks = KeelDepthAt(-1.f);
		const float Zb = -Ks - 12.f * Sz;
		const float Zt = (SternTiers.Num() > 0 ? SternTiers[0] : DeckZ) - 75.f;
		const float Wb = FMath::Clamp(0.032f * L, 55.f, 190.f);
		const float Th = FMath::Clamp(0.022f * B, 9.f, 26.f);
		const FLinearColor BottomCol = P.Paint.Bottom == 1 ? FLinearColor(0.022f, 0.019f, 0.016f, 0.45f) : ((P.Paint.Bottom == 0 || (P.Paint.Bottom < 0 && P.Paint.bCoppered)) ? FLinearColor(0.42f, 0.17f, 0.07f, 0.38f) : FLinearColor(0.72f, 0.69f, 0.60f, 0.85f));
		const int32 NR = 16;
		// Achterkante des Achterstevens: das Ruder haengt senkrecht daran, der Kopf verschwindet unter der Gillung
		const float Xs = HP(-1.f, 0.f, 1.f).X - 4.f;
		TArray<int32> FL, FR, BL, BR;
		for (int32 k = 0; k <= NR; ++k)
		{
			const float Z = FMath::Lerp(Zb, Zt, (float)k / NR);
			const float T = (float)k / NR;
			const float W = T < 0.5f ? Wb : FMath::Lerp(Wb, Wb * 0.3f, FMath::SmoothStep(0.f, 1.f, (T - 0.5f) / 0.5f));
			const FLinearColor Rc = Z < 25.f ? BottomCol : HullCol;
			const float Tk = Th * (1.f - 0.3f * T);
			FL.Add(Ft.Add(FVector(Xs, -Tk, Z), Rc)); FR.Add(Ft.Add(FVector(Xs, Tk, Z), Rc));
			BL.Add(Ft.Add(FVector(Xs - W, -Tk * 0.55f, Z), Rc)); BR.Add(Ft.Add(FVector(Xs - W, Tk * 0.55f, Z), Rc));
		}
		for (int32 k = 0; k < NR; ++k)
		{
			Ft.Quad(FR[k], BR[k], BR[k + 1], FR[k + 1]); // Steuerbord
			Ft.Quad(FL[k], FL[k + 1], BL[k + 1], BL[k]); // Backbord
			Ft.Quad(BR[k], BL[k], BL[k + 1], BR[k + 1]); // Achterkante
		}
		Ft.Quad(FR[0], FL[0], BL[0], BR[0]); // Unterkante
		// Fingerlinge: Eisenbaender ueber das Blatt
		for (int32 k = 1; k <= 4; ++k)
		{
			const float Z = FMath::Lerp(Zb, Zt, k / 5.5f);
			const float T = k / 5.5f;
			const float W = T < 0.5f ? Wb : FMath::Lerp(Wb, Wb * 0.3f, (T - 0.5f) / 0.5f);
			Ft.Box(FVector(Xs - W * 0.4f, 0.f, Z), FVector(W * 0.4f + 3.f, Th + 1.5f, 4.f), FQuat::Identity, Z < 25.f ? BottomCol * 0.75f : IronCol);
		}
	}

	// --- Flaggenstock an der Taffrail, nach achtern geneigt, mit vergoldetem Flaggenknopf ---
	{
		FVector Foot, Top;
		FlagStaff(Foot, Top);
		const FVector Sd = (Top - Foot).GetSafeNormal();
		Ft.Tube(Foot, Top, 6.f, 3.5f, SparCol, 8);
		Ft.Tube(Top, Top + Sd * 10.f, 7.f, 7.f, GoldCol, 8);
	}

	// --- Hecklaternen: Fregatten eine, Linienschiffe drei; achteckig, verglast, mit Kuppel und Knauf ---
	if (P.Guns >= 20)
	{
		const float Rz = RailHeightAt(-1.f);
		const FVector Back = HP(-1.f, Rz, 1.f);
		const float Sc = P.Guns >= 60 ? 1.25f : 1.f;
		TArray<float> Ys; Ys.Add(0.f);
		if (P.Guns >= 60) { Ys.Add(-0.62f); Ys.Add(0.62f); }
		const FLinearColor LampGlass(0.55f, 0.45f, 0.25f, 0.08f);
		for (float Y : Ys)
		{
			const float Hc = (Y == 0.f ? 1.f : 0.85f) * Sc;
			const FVector Base(Back.X - 35.f, Back.Y * Y, Rz + (P.Guns >= 20 ? 60.f + 45.f * Sc : 70.f));
			// Halter: geschwungener Eisenarm von der Taffrail
			Ft.Tube(FVector(Back.X + 5.f, Base.Y, Rz + 20.f), Base + FVector(10.f, 0, -40.f * Hc), 4.f, 3.f, IronCol, 6);
			Ft.Tube(Base + FVector(10.f, 0, -40.f * Hc), Base - FVector(0, 0, 12.f * Hc), 3.f, 3.f, IronCol, 6);
			// Boden (Kegel), Glaskoerper, Rahmenstreben, Kuppel, Knauf
			Ft.Tube(Base - FVector(0, 0, 14.f * Hc), Base, 4.f, 20.f * Hc, GoldCol, 8);
			Ft.Tube(Base, Base + FVector(0, 0, 48.f * Hc), 20.f * Hc, 25.f * Hc, LampGlass, 8);
			for (int32 s = 0; s < 8; ++s)
			{
				const float A = 2.f * PI * s / 8;
				const FVector Dv(FMath::Cos(A), FMath::Sin(A), 0.f);
				Ft.Tube(Base + Dv * 20.5f * Hc, Base + FVector(0, 0, 48.f * Hc) + Dv * 25.5f * Hc, 1.6f, 1.6f, GoldCol, 4);
			}
			Ft.Tube(Base + FVector(0, 0, 48.f * Hc), Base + FVector(0, 0, 70.f * Hc), 27.f * Hc, 6.f * Hc, GoldCol, 8);
			Ft.Tube(Base + FVector(0, 0, 70.f * Hc), Base + FVector(0, 0, 86.f * Hc), 6.f * Hc, 1.f, GoldCol, 6);
		}
	}

	// --- Decksausruestung, Galerien, Galion ---
	{
		const FLinearColor Grating(0.07f, 0.05f, 0.03f, 0.85f);
		const FLinearColor Hammock(0.30f, 0.28f, 0.23f, 0.95f);
		const FLinearColor BoatCol(0.20f, 0.12f, 0.06f, 0.7f);
		auto UpperDeckAt = [this](float Uq) { return RailHeightAt(Uq) - 110.f; };
		// in der Kuhl der Fregatten steht alles auf dem Batteriedeck darunter
		auto DeckAt = [this](float Uq) { return InWaist(Uq) ? WaistFloorZ(Uq) : RailHeightAt(Uq) - 110.f; };

		// Scheibe (Deckel fuer Rohre): Mitte und Ring, CCW um die Normale
		auto Disc = [&](const FVector& Ctr, const FVector& Nrm, float Rd, const FLinearColor& Col, int32 Sides)
		{
			const FVector Upv = FMath::Abs(Nrm.Z) < 0.95f ? FVector::UpVector : FVector::ForwardVector;
			const FVector Ua = FVector::CrossProduct(Nrm, Upv).GetSafeNormal();
			const FVector Wa = FVector::CrossProduct(Nrm, Ua).GetSafeNormal();
			const int32 C0 = Ft.Add(Ctr, Col);
			const int32 R0 = Ft.V.Num();
			for (int32 s = 0; s <= Sides; ++s)
			{
				const float A = 2.f * PI * s / Sides;
				Ft.Add(Ctr + (Ua * FMath::Cos(A) + Wa * FMath::Sin(A)) * Rd, Col);
			}
			for (int32 s = 0; s < Sides; ++s) Ft.Tri(C0, R0 + s, R0 + s + 1);
		};
		const FLinearColor DeckWood(0.30f, 0.21f, 0.13f, 0.75f);
		const FLinearColor Coaming(0.22f, 0.15f, 0.09f, 0.7f);
		const FLinearColor Tarp(0.14f, 0.13f, 0.10f, 0.9f);

		// Graetings und Luken: Suell (Rahmen) aus dicken Bohlen, darin ein Lattenrost aus gekreuzten Leisten
		// ueber dunklem Raum, oder ein Lukendeckel aus Planken mit Ringbolzen
		auto MakeHatch = [&](float Ug, float Hx, float Hy, bool bGrating)
		{
			const float Dz = DeckAt(Ug);
			const FVector C(Ug * L * 0.5f, 0.f, Dz);
			const float Hc = 24.f, Tc = 8.f;
			Ft.Box(C + FVector(Hx - Tc * 0.5f, 0, Hc * 0.5f), FVector(Tc * 0.5f, Hy, Hc * 0.5f), FQuat::Identity, Coaming);
			Ft.Box(C + FVector(-Hx + Tc * 0.5f, 0, Hc * 0.5f), FVector(Tc * 0.5f, Hy, Hc * 0.5f), FQuat::Identity, Coaming);
			Ft.Box(C + FVector(0, Hy - Tc * 0.5f, Hc * 0.5f), FVector(Hx - Tc, Tc * 0.5f, Hc * 0.5f), FQuat::Identity, Coaming);
			Ft.Box(C + FVector(0, -Hy + Tc * 0.5f, Hc * 0.5f), FVector(Hx - Tc, Tc * 0.5f, Hc * 0.5f), FQuat::Identity, Coaming);
			const float Ix = Hx - Tc, Iy = Hy - Tc;
			if (bGrating)
			{
				// leicht gewoelbt (Mitte hoeher), dunkler Raum darunter
				Ft.Box(C + FVector(0, 0, 4.f), FVector(Ix, Iy, 2.f), FQuat::Identity, DarkCol);
				const float Pitch = 11.f;
				for (float X = -Ix + Pitch * 0.5f; X < Ix; X += Pitch)
					Ft.Box(C + FVector(X, 0, Hc - 4.f), FVector(1.8f, Iy, 2.2f), FQuat::Identity, DeckWood);
				for (float Y = -Iy + Pitch * 0.5f; Y < Iy; Y += Pitch)
					Ft.Box(C + FVector(0, Y, Hc - 1.f), FVector(Ix, 1.8f, 1.2f), FQuat::Identity, DeckWood);
			}
			else
			{
				// Lukendeckel: Planken mit Fugen, zwei Ringbolzen, darueber eine geteerte Persenning an den Raendern
				Ft.Box(C + FVector(0, 0, Hc - 2.f), FVector(Ix, Iy, 3.f), FQuat::Identity, DeckWood);
				for (float X = -Ix + 22.f; X < Ix; X += 22.f)
					Ft.Box(C + FVector(X, 0, Hc + 1.1f), FVector(0.6f, Iy, 0.2f), FQuat::Identity, Coaming);
				for (float Ys : { -0.5f, 0.5f })
					Ft.Tube(C + FVector(0, Ys * Iy, Hc + 1.f), C + FVector(0, Ys * Iy, Hc + 3.f), 4.f, 4.f, IronCol, 8);
				for (float Ys : { -1.f, 1.f })
					Ft.Box(C + FVector(0, Ys * (Hy + 1.f), Hc * 0.6f), FVector(Hx, 1.f, Hc * 0.45f), FQuat::Identity, Tarp);
			}
		};
		{
			const float Wg = FMath::Min(0.085f * B, 140.f);
			MakeHatch(0.42f, 0.022f * L, Wg, true);
			MakeHatch(0.26f, 0.026f * L, Wg, false);
			MakeHatch(0.10f, 0.028f * L, Wg * 1.1f, true);
			MakeHatch(-0.14f, 0.026f * L, Wg, true);
			MakeHatch(-0.44f, 0.02f * L, Wg * 0.85f, true);
		}

		// Gangspill: Fuss mit Pallring, Trommel mit Klampen (Whelps), Spillkopf mit Spakenloechern, Deckel
		{
			float Uc = -0.3f;
			for (const FMastInfo& Mq : MastList)
				if (FMath::Abs(Mq.X / (L * 0.5f) - Uc) < 0.08f) Uc = Mq.X / (L * 0.5f) - 0.12f; // nicht in den Mast stellen
			const FVector Cb(Uc * L * 0.5f, 0.f, DeckAt(Uc));
			const float Rs = FMath::Clamp(0.032f * B, 22.f, 60.f);
			Ft.Tube(Cb, Cb + FVector(0, 0, 8.f), Rs * 1.9f, Rs * 1.9f, Coaming, 20);           // Pallring
			Disc(Cb + FVector(0, 0, 8.f), FVector::UpVector, Rs * 1.9f, Coaming, 20);
			Ft.Tube(Cb + FVector(0, 0, 8.f), Cb + FVector(0, 0, 70.f), Rs * 1.05f, Rs * 0.85f, SparCol, 16); // Trommel
			for (int32 k = 0; k < 8; ++k)
			{
				const float A = 2.f * PI * k / 8;
				const FVector Rd(FMath::Cos(A), FMath::Sin(A), 0.f);
				const FQuat Q = FRotator(0.f, FMath::RadiansToDegrees(A), 0.f).Quaternion();
				Ft.Box(Cb + Rd * (Rs * 1.15f) + FVector(0, 0, 38.f), FVector(Rs * 0.25f, 3.f, 28.f), Q, SparCol); // Klampe
				// Pallen am Fuss
				Ft.Box(Cb + Rd * (Rs * 1.5f) + FVector(0, 0, 11.f), FVector(Rs * 0.2f, 2.5f, 3.f), Q, IronCol);
			}
			Ft.Tube(Cb + FVector(0, 0, 70.f), Cb + FVector(0, 0, 74.f), Rs * 0.85f, Rs * 1.5f, SparCol, 16);
			Ft.Tube(Cb + FVector(0, 0, 74.f), Cb + FVector(0, 0, 96.f), Rs * 1.5f, Rs * 1.5f, SparCol, 16); // Spillkopf
			Disc(Cb + FVector(0, 0, 96.f), FVector::UpVector, Rs * 1.5f, SparCol, 16);
			Ft.Tube(Cb + FVector(0, 0, 96.f), Cb + FVector(0, 0, 98.f), Rs * 0.5f, Rs * 0.5f, IronCol, 12);
			for (int32 k = 0; k < 12; ++k)
			{
				const float A = 2.f * PI * (k + 0.5f) / 12;
				const FVector Rd(FMath::Cos(A), FMath::Sin(A), 0.f);
				Ft.Box(Cb + Rd * (Rs * 1.5f + 0.5f) + FVector(0, 0, 85.f), FVector(1.f, 4.f, 4.f), FRotator(0.f, FMath::RadiansToDegrees(A), 0.f).Quaternion(), DarkCol);
			}
		}

		// Doppeltes Steuerrad auf zwei Boecken, Speichen mit gedrechselten Griffen, Trommel mit Steuerreep;
		// davor das Kompasshaus (Binnacle) mit Lampe
		// Kleine Fahrzeuge (Schoner, Kutter) steuern mit der Pinne: gebogene Ruderpinne vom Ruderkopf nach vorn, kleiner Kompasskasten
		const bool bTiller = P.GunDecks == 0 && P.Length < 28.f;
		if (bTiller)
		{
			const float Dz = DeckAt(-0.97f);
			const FVector Head(HP(-1.f, Dz, 1.f).X + 10.f, 0.f, Dz + 35.f);
			const float Lt = FMath::Clamp(0.09f * L, 180.f, 320.f);
			FVector Prev = Head;
			for (int32 k = 1; k <= 6; ++k)
			{
				const float T = (float)k / 6;
				const FVector Pt = Head + FVector(Lt * T, 0.f, 30.f * FMath::Sin(T * PI * 0.6f));
				Ft.Tube(Prev, Pt, FMath::Lerp(7.f, 3.5f, T), FMath::Lerp(7.f, 3.5f, T) * 0.95f, SparCol, 8);
				Prev = Pt;
			}
			Ft.Tube(Head - FVector(0, 0, 40.f), Head + FVector(0, 0, 6.f), 11.f, 11.f, SparCol, 10); // Ruderkopf
			const FVector Bn(Head.X + Lt + 70.f, 0.f, Dz);
			Ft.Box(Bn + FVector(0, 0, 40.f), FVector(14.f, 18.f, 40.f), FQuat::Identity, Coaming);
			Ft.Box(Bn + FVector(0, 0, 82.f), FVector(15.f, 19.f, 2.f), FQuat::Identity, SparCol);
		}
		else
		{
			const float Uw = P.GunDecks == 1 ? -0.47f : -0.68f; // Fregatten: auf dem Achterdeck vor dem Besan
			const float Dz = DeckAt(Uw);
			const float Rw = FMath::Clamp(0.06f * B + 25.f, 60.f, 110.f);
			const FVector Ax(Uw * L * 0.5f, 0.f, Dz + Rw + 28.f);
			for (float Ys : { -1.f, 1.f })
			{
				// Bock: zwei schraege Stuetzen und ein Querholz
				const FVector Top = Ax + FVector(0, Ys * 42.f, 0);
				Ft.Box(Top + FVector(0, 0, -(Rw + 28.f) * 0.5f), FVector(9.f, 5.f, (Rw + 28.f) * 0.5f + 4.f), FQuat::Identity, SparCol);
				Ft.Box(FVector(Top.X, Top.Y, Dz + 6.f), FVector(28.f, 6.f, 6.f), FQuat::Identity, SparCol);
			}
			Ft.Tube(Ax + FVector(0, -48.f, 0), Ax + FVector(0, 48.f, 0), 12.f, 12.f, SparCol, 12); // Trommel
			for (int32 w = -1; w <= 1; w += 2)
			{
				const FVector Hc = Ax + FVector(0, w * 58.f, 0);
				Ft.Tube(Hc - FVector(0, 5.f, 0), Hc + FVector(0, 5.f, 0), 9.f, 9.f, SparCol, 10); // Nabe
				const int32 Seg = 20;
				for (int32 k = 0; k < Seg; ++k)
				{
					const float A0 = 2.f * PI * k / Seg, A1 = 2.f * PI * (k + 1) / Seg;
					Ft.Tube(Hc + FVector(FMath::Cos(A0), 0, FMath::Sin(A0)) * Rw * 0.8f, Hc + FVector(FMath::Cos(A1), 0, FMath::Sin(A1)) * Rw * 0.8f, 3.5f, 3.5f, SparCol, 5);
				}
				for (int32 k = 0; k < 10; ++k)
				{
					const float A = 2.f * PI * k / 10;
					const FVector Dr(FMath::Cos(A), 0, FMath::Sin(A));
					Ft.Tube(Hc + Dr * 8.f, Hc + Dr * Rw * 0.8f, 2.6f, 2.2f, SparCol, 6);
					Ft.Tube(Hc + Dr * Rw * 0.8f, Hc + Dr * Rw * 0.9f, 2.2f, 3.2f, SparCol, 6); // Griff
					Ft.Tube(Hc + Dr * Rw * 0.9f, Hc + Dr * Rw * 1.02f, 3.2f, 1.8f, SparCol, 6);
				}
			}
			// Steuerreep von der Trommel abwaerts durchs Deck
			for (float Ys : { -20.f, 20.f })
				Ft.Tube(Ax + FVector(0, Ys, -11.f), FVector(Ax.X, Ys, Dz), 1.4f, 1.4f, RopeCol, 4);
			// Kompasshaus vor dem Rad: Kasten mit zwei Faechern, Glasdeckel, Lampe dazwischen
			const FVector Bn(Ax.X + Rw + 55.f, 0.f, Dz);
			Ft.Box(Bn + FVector(0, 0, 50.f), FVector(22.f, 40.f, 50.f), FQuat::Identity, Coaming);
			Ft.Box(Bn + FVector(0, 0, 102.f), FVector(23.f, 41.f, 3.f), FQuat::Identity, SparCol);
			for (float Ys : { -20.f, 20.f })
				Ft.Box(Bn + FVector(-23.f, Ys, 70.f), FVector(1.f, 14.f, 14.f), FQuat::Identity, GlassCol);
			Ft.Tube(Bn + FVector(0, 0, 105.f), Bn + FVector(0, 0, 125.f), 6.f, 4.f, IronCol, 8);
			Ft.Tube(Bn + FVector(0, 0, 125.f), Bn + FVector(0, 0, 132.f), 4.f, 1.f, IronCol, 8);
		}

		// Schiffsglocke im Glockenstuhl an der Back, Kombuesenschornstein mit Kappe davor
		if (P.Guns >= 10)
		{
			const float Ub = 0.50f;
			const float Dz = DeckAt(Ub);
			const FVector Bf(Ub * L * 0.5f, 0.f, Dz);
			for (float Ys : { -1.f, 1.f })
				Ft.Box(Bf + FVector(0, Ys * 35.f, 70.f), FVector(6.f, 6.f, 70.f), FQuat::Identity, SparCol);
			Ft.Box(Bf + FVector(0, 0, 143.f), FVector(14.f, 50.f, 4.f), FQuat::Identity, SparCol);
			Ft.Box(Bf + FVector(0, 0, 152.f), FVector(10.f, 44.f, 5.f), FQuat::Identity, GoldCol);
			const FLinearColor Bronze(0.55f, 0.38f, 0.16f, 0.3f);
			Ft.Tube(Bf + FVector(0, 0, 138.f), Bf + FVector(0, 0, 130.f), 3.f, 7.f, Bronze, 12);
			Ft.Tube(Bf + FVector(0, 0, 130.f), Bf + FVector(0, 0, 112.f), 7.f, 10.f, Bronze, 12);
			Ft.Tube(Bf + FVector(0, 0, 112.f), Bf + FVector(0, 0, 108.f), 10.f, 12.5f, Bronze, 12);
			Ft.Tube(Bf + FVector(0, 0, 112.f), Bf + FVector(0, 0, 100.f), 1.2f, 1.2f, RopeCol, 4); // Kloeppelreep
			// Kombuesenschornstein (Eisen), oben mit drehbarer Kappe, Oeffnung nach achtern
			const float Uk = 0.52f; // auf der Back
			const FVector Kc(Uk * L * 0.5f, 0.32f * HalfBeamAt(Uk, DeckAt(Uk)), DeckAt(Uk));
			Ft.Box(Kc + FVector(0, 0, 8.f), FVector(30.f, 30.f, 8.f), FQuat::Identity, IronCol);
			Ft.Tube(Kc + FVector(0, 0, 16.f), Kc + FVector(0, 0, 130.f), 16.f, 15.f, IronCol, 12);
			Ft.Tube(Kc + FVector(0, 0, 130.f), Kc + FVector(-14.f, 0, 152.f), 15.f, 15.f, IronCol, 12);
			Ft.Tube(Kc + FVector(-14.f, 0, 152.f), Kc + FVector(-34.f, 0, 156.f), 15.f, 17.f, IronCol, 12);
			Disc(Kc + FVector(-34.f, 0, 156.f), FVector(-0.98f, 0, 0.2f).GetSafeNormal(), 16.f, DarkCol, 12);
		}

		// Nagelbaenke: um jeden Mastfuss ein Rahmen auf Stuetzen mit Koffeenageln; Nagelleisten innen am Schanzkleid
		for (const FMastInfo& Mi : MastList)
		{
			const float Um = Mi.X / (L * 0.5f);
			const FVector Mc(Mi.X, 0.f, DeckAt(Um));
			const float Rm = Mi.Radius;
			const float Hx = Rm + 35.f, Hy = Rm + 55.f, Hz = 72.f;
			for (float Xs : { -1.f, 1.f })
				for (float Ys : { -1.f, 1.f })
					Ft.Tube(Mc + FVector(Xs * Hx, Ys * Hy, 0.f), Mc + FVector(Xs * Hx, Ys * Hy, Hz), 4.5f, 4.f, SparCol, 8);
			// Querbalken vor dem Mast, Laengsbalken seitlich (achtern offen)
			Ft.Box(Mc + FVector(Hx, 0, Hz), FVector(5.f, Hy + 6.f, 4.f), FQuat::Identity, SparCol);
			for (float Ys : { -1.f, 1.f })
			{
				Ft.Box(Mc + FVector(0, Ys * Hy, Hz), FVector(Hx + 6.f, 5.f, 4.f), FQuat::Identity, SparCol);
				for (int32 k = 0; k < 5; ++k)
				{
					const FVector Pn = Mc + FVector(-Hx + 12.f + k * (2.f * Hx - 24.f) / 4.f, Ys * Hy, Hz);
					Ft.Tube(Pn - FVector(0, 0, 10.f), Pn + FVector(0, 0, 4.f), 1.6f, 1.6f, SparCol, 5);
					Ft.Tube(Pn + FVector(0, 0, 4.f), Pn + FVector(0, 0, 14.f), 2.6f, 1.6f, SparCol, 6);
				}
			}
		}
		for (float Side : { 1.f, -1.f })
			for (const FMastInfo& Mi : MastList)
			{
				// Nagelleiste innen am Schanzkleid neben den Wanten
				const float Um = Mi.X / (L * 0.5f) - 0.03f;
				const float Dz = DeckAt(Um);
				const FVector In = HP(Um, Dz + 70.f, Side) - FVector(0, Side * 22.f, 0);
				Ft.Box(In, FVector(0.05f * L, 5.f, 4.f), FQuat::Identity, SparCol);
				for (int32 k = 0; k < 6; ++k)
				{
					const FVector Pn = In + FVector(-0.05f * L + 10.f + k * (0.1f * L - 20.f) / 5.f, -Side * 1.f, 0);
					Ft.Tube(Pn - FVector(0, 0, 9.f), Pn + FVector(0, 0, 13.f), 1.6f, 2.2f, SparCol, 5);
				}
			}

		// Beiboote auf den Bootsbalken quer ueber der Kuhl: geklinkerte Boote als geloftete Schale mit Duchten
		if (P.Guns >= 18)
		{
			const FLinearColor BoatOut(0.75f, 0.72f, 0.64f, 0.75f);  // weiss/natur gestrichen
			const FLinearColor BoatIn(0.36f, 0.25f, 0.15f, 0.75f);
			const FLinearColor BoatRim(0.08f, 0.06f, 0.05f, 0.7f);
			const float Ub = 0.27f; // zwischen Fock- und Grossmast
			const float Dz = DeckAt(Ub);
			const float BLn = FMath::Clamp(0.17f * L, 500.f, 1100.f);
			const float BBm = BLn * 0.27f * 0.5f, BDp = BLn * 0.1f;
			const float Zb = UpperDeckAt(Ub) + 60.f; // auf den Balken ueber der Kuhl, in Hoehe der Laufgaenge
			// Bootsbalken (zwei) quer, auf Stuetzen
			for (float Xs : { -0.3f, 0.3f })
			{
				const float X = Ub * L * 0.5f + Xs * BLn;
				const float Hb = HalfBeamAt((X) / (L * 0.5f), Dz);
				Ft.Box(FVector(X, 0.f, Zb - 8.f), FVector(9.f, Hb - 10.f, 8.f), FQuat::Identity, SparCol);
				for (float Ys : { -0.45f, 0.45f })
					Ft.Tube(FVector(X, Ys * Hb, Dz), FVector(X, Ys * Hb, Zb - 16.f), 6.f, 5.f, SparCol, 8);
			}
			const int32 NBt = P.Guns >= 60 ? 2 : 1;
			for (int32 bI = 0; bI < NBt; ++bI)
			{
				const FVector Bc(Ub * L * 0.5f, (bI - (NBt - 1) * 0.5f) * (2.4f * BBm), Zb);
				const int32 NSb = 14, NPb = 9;
				auto BoatPt = [&](float T, float Sq, float Shrink) -> FVector
				{
					// T 0 Heck .. 1 Bug, Sq -1 (Bb Dollbord) .. 0 (Kiel) .. +1 (Stb Dollbord)
					const float Xb = (T - 0.5f) * BLn;
					const float Half = BBm * FMath::Pow(FMath::Max(0.f, 1.f - FMath::Pow(FMath::Abs(2.f * T - 1.1f) / 1.1f, 2.2f)), 0.55f) + (T < 0.1f ? BBm * 0.25f * (0.1f - T) / 0.1f : 0.f);
					const float Sheer = BDp * 0.25f * FMath::Square(2.f * T - 1.f);
					const float A = Sq * PI * 0.5f;
					const float Yb = FMath::Sin(A) * Half * Shrink;
					const float Zz = -FMath::Cos(A) * BDp * Shrink * (0.35f + 0.65f * FMath::Sqrt(FMath::Max(0.f, Half / BBm))) + Sheer;
					return Bc + FVector(Xb, Yb, Zz);
				};
				for (int32 Shell = 0; Shell < 2; ++Shell)
				{
					const int32 Base = Ft.V.Num();
					for (int32 i = 0; i <= NSb; ++i)
						for (int32 j = 0; j <= NPb; ++j)
						{
							const float T = (float)i / NSb, Sq = -1.f + 2.f * j / NPb;
							// Klinkergaenge: jede zweite Reihe etwas heller
							const FLinearColor Cc = Shell == 0 ? (j % 2 ? BoatOut : BoatOut * 0.92f) : BoatIn;
							Ft.Add(BoatPt(T, Sq, Shell == 0 ? 1.f : 0.95f), Cc);
						}
					for (int32 i = 0; i < NSb; ++i)
						for (int32 j = 0; j < NPb; ++j)
						{
							const int32 A0 = Base + i * (NPb + 1) + j;
							if (Shell == 0) Ft.Quad(A0, A0 + NPb + 1, A0 + NPb + 2, A0 + 1);
							else Ft.Quad(A0, A0 + 1, A0 + NPb + 2, A0 + NPb + 1);
						}
				}
				// Dollbord und Duchten, Riemen laengs auf den Duchten
				for (float Sq : { -1.f, 1.f })
					for (int32 i = 0; i < NSb; ++i)
						Ft.Tube(BoatPt((float)i / NSb, Sq, 1.f) + FVector(0, 0, 2.f), BoatPt((float)(i + 1) / NSb, Sq, 1.f) + FVector(0, 0, 2.f), 3.5f, 3.5f, BoatRim, 5);
				for (float T : { 0.25f, 0.42f, 0.58f, 0.75f })
				{
					const FVector Pa = BoatPt(T, -0.97f, 0.95f), Pb = BoatPt(T, 0.97f, 0.95f);
					Ft.Box((Pa + Pb) * 0.5f - FVector(0, 0, 12.f), FVector(10.f, (Pb - Pa).Size() * 0.5f, 2.5f), FQuat::Identity, BoatIn * 1.2f);
				}
				for (float Yo : { -0.35f, -0.15f, 0.15f, 0.35f })
					Ft.Box(Bc + FVector(0, Yo * BBm, -10.f), FVector(BLn * 0.4f, 3.f, 2.f), FQuat::Identity, WithRough(FLinearColor(0.55f, 0.45f, 0.30f), 0.7f));
				// Laschings ueber das Boot zu den Bootsbalken
				for (float Xs : { -0.3f, 0.3f })
				{
					const FVector Pt0 = Bc + FVector(Xs * BLn, -BBm * 1.05f, -BDp * 0.4f), Pt1 = Bc + FVector(Xs * BLn, BBm * 1.05f, -BDp * 0.4f);
					Ft.Tube(Pt0, Bc + FVector(Xs * BLn, 0, 8.f), 1.5f, 1.5f, RopeCol, 4);
					Ft.Tube(Bc + FVector(Xs * BLn, 0, 8.f), Pt1, 1.5f, 1.5f, RopeCol, 4);
				}
			}
		}

		// Haengemattsnetze: Kasten auf eisernen Kraenen, mit geteerter Persenning abgedeckt
		if (P.Guns >= 20)
		{
			const int32 NH = 24;
			const FLinearColor TarpCol(0.20f, 0.19f, 0.16f, 0.9f);
			for (float Side : { 1.f, -1.f })
			{
				for (int32 k = 0; k < NH; ++k)
				{
					const float Ua = FMath::Lerp(-0.62f, 0.5f, (float)k / NH);
					const float Ub2 = FMath::Lerp(-0.62f, 0.5f, (float)(k + 1) / NH);
					const FVector Pa = HP(Ua, RailHeightAt(Ua), Side);
					const FVector Pb = HP(Ub2, RailHeightAt(Ub2), Side);
					const FVector Mid = (Pa + Pb) * 0.5f - FVector(0, Side * 18.f, -22.f);
					const FQuat Q = FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(Pb.Y - Pa.Y, Pb.X - Pa.X)), 0.f).Quaternion();
					Ft.Box(Mid, FVector((Pb - Pa).Size() * 0.5f + 2.f, 16.f, 22.f), Q, Hammock);
					// gewoelbte Persenning oben, Kraene (Eisenstuetzen) an jedem zweiten Feld
					Ft.Tube(Mid + Q.RotateVector(FVector(-(Pb - Pa).Size() * 0.5f - 2.f, 0, 22.f)), Mid + Q.RotateVector(FVector((Pb - Pa).Size() * 0.5f + 2.f, 0, 22.f)), 17.f, 17.f, TarpCol, 8);
					if (k % 2 == 0)
						for (float Ys : { -17.f, 17.f })
							Ft.Tube(Pa - FVector(0, Side * 18.f, 0) + FVector(0, Ys, 0), Pa - FVector(0, Side * 18.f, 0) + FVector(0, Ys, 48.f), 1.8f, 1.8f, IronCol, 5);
				}
			}
		}
		// Fregatten: Brustwehren an Achterdecks- und Backkante (Gelaender mit Docken), Treppen in die Kuhl,
		// Gelaender an der Innenkante der Laufgaenge
		if (P.GunDecks == 1)
		{
			const FLinearColor RailC(0.30f, 0.21f, 0.13f, 0.7f);
			for (float Ub : { WaistU0, WaistU1 })
			{
				const float Dz = UpperDeckAt(Ub);
				const float X = HP(Ub, Dz, 1.f).X + (Ub < 0.f ? -6.f : 6.f);
				const float Yw = HalfBeamAt(Ub, Dz) - 14.f;
				const float Dir = Ub < 0.f ? 1.f : -1.f; // Treppe fuehrt von der Kante in die Kuhl
				// Brustwehr: Handlauf, Docken, Fussleiste; Luecken fuer die Treppen
				const float Ys = 0.42f * Yw;
				Ft.Box(FVector(X, 0.f, Dz + 92.f), FVector(5.f, Yw, 4.f), FQuat::Identity, RailC);
				Ft.Box(FVector(X, 0.f, Dz + 5.f), FVector(5.f, Yw, 5.f), FQuat::Identity, RailC);
				for (float Y = -Yw + 8.f; Y < Yw; Y += 18.f)
				{
					if (FMath::Abs(FMath::Abs(Y) - Ys) < 40.f) continue;
					Ft.Tube(FVector(X, Y, Dz + 10.f), FVector(X, Y, Dz + 50.f), 3.2f, 4.5f, RailC, 6);
					Ft.Tube(FVector(X, Y, Dz + 50.f), FVector(X, Y, Dz + 88.f), 4.5f, 3.f, RailC, 6);
				}
				// Treppen beiderseits: Wangen und Stufen vom oberen Deck hinunter aufs Batteriedeck
				const float Zf = WaistFloorZ(Ub + Dir * 0.03f);
				const float Rise = Dz - Zf, Run = Rise * 0.75f;
				for (float Sy : { -1.f, 1.f })
				{
					const float Yc = Sy * Ys;
					for (float Wy : { -38.f, 38.f })
						Ft.Tube(FVector(X, Yc + Wy, Dz), FVector(X + Dir * Run, Yc + Wy, Zf), 4.f, 4.f, RailC, 6);
					const int32 NSt = FMath::Max(4, FMath::RoundToInt(Rise / 22.f));
					for (int32 s = 1; s < NSt; ++s)
					{
						const float T = (float)s / NSt;
						Ft.Box(FVector(X + Dir * Run * T, Yc, Dz - Rise * T), FVector(9.f, 36.f, 2.f), FQuat::Identity, RailC);
					}
					// Handlauf
					Ft.Tube(FVector(X, Yc + 42.f, Dz + 80.f), FVector(X + Dir * Run, Yc + 42.f, Zf + 80.f), 2.f, 2.f, RailC, 5);
				}
			}
			// Gelaender an der Innenkante der Laufgaenge (eiserne Stuetzen, Holzhandlauf)
			for (float Side : { 1.f, -1.f })
			{
				const int32 NG = 16;
				FVector Prev;
				for (int32 k = 0; k <= NG; ++k)
				{
					const float Uq = FMath::Lerp(WaistU0 + 0.01f, WaistU1 - 0.01f, (float)k / NG);
					const float Dz = UpperDeckAt(Uq);
					const FVector Base(HP(Uq, Dz, 1.f).X, Side * (GangwayInnerY(Uq) + 4.f), Dz);
					Ft.Tube(Base, Base + FVector(0, 0, 85.f), 1.8f, 1.8f, IronCol, 5);
					if (k > 0) Ft.Tube(Prev + FVector(0, 0, 85.f), Base + FVector(0, 0, 85.f), 3.f, 3.f, RailC, 5);
					Prev = Base;
				}
			}
		}
		// Schanzkleid innen: Auflanger (Spantkoepfe) als senkrechte Stuetzen zwischen Deck und Reling
		{
			const FLinearColor Frame = WithRough(P.Paint.Trim * 0.75f, 0.7f);
			// fester Abstand von etwa 65 cm (Spantabstand), nicht in Laengenanteilen: kleine Schiffe hatten sonst einen Lattenzaun
			const float FrameDu = FMath::Max(0.02f, 65.f / (0.5f * L));
			for (float Uq = -0.93f; Uq < 0.93f; Uq += FrameDu)
			{
				const float Dz = UpperDeckAt(Uq), Rl = RailHeightAt(Uq);
				for (float Side : { 1.f, -1.f })
				{
					const FVector A = HP(Uq, Dz, Side), Bt = HP(Uq, Rl, Side);
					const FVector In(0.f, -Side * 19.f, 0.f);
					Ft.Box((A + Bt) * 0.5f + In, FVector(6.f, 5.f, (Rl - Dz) * 0.5f - 6.f), FQuat::Identity, Frame);
				}
			}
		}
		// Seitengalerien am Heck (Fregatten, Linienschiffe): geschlossene Erker in Hoehe der Kajuetfenster,
		// unten ein spitz zulaufender Fuss (Drop), oben ein Dach; als eine glatte Flaeche aus der Bordwand gewoelbt
		if (P.GunDecks >= 1 && SternTiers.Num() > 0)
		{
			const float Ua = -0.995f, Ub = -0.80f;
			const float Hn = 85.f;
			// Koerper im Farbton der Barkholzbaender (bei den Briten Ocker), Baender zwischen den Fensterreihen im Rumpfton
			const FLinearColor GalCol = WithRough(P.Paint.Strake * 0.85f, 0.5f);
			const FLinearColor BandCol = WithRough(P.Paint.Hull, 0.4f);
			const FLinearColor FrameC = WithRough(P.Paint.Strake, 0.5f);
			const FLinearColor Gilt = WithRough(GoldCol, 0.4f);
			const float ZTop = SternTiers.Last() + Hn * 0.5f + 22.f;
			const float ZBot = SternTiers[0] - Hn * 0.5f - 18.f;
			const float Dep = FMath::Clamp(0.06f * B, 30.f, 85.f);
			// Hoehenprofil: (Z, Auswoelbung 0..1, Farbe); gleiche Z hintereinander ergeben harte Farbkanten
			struct FRowG { float Z; float K; FLinearColor C; };
			TArray<FRowG> Rows;
			// Fuss als geschnitzter Zapfen (konkav einlaufend), Dach als Kuppel
			const float DropH = FMath::Clamp(0.09f * B, 90.f, 150.f), RoofH = FMath::Clamp(0.06f * B, 50.f, 95.f);
			for (int32 s = 0; s <= 8; ++s) { const float t = 1.f - s / 8.f; Rows.Add({ ZBot - DropH * t, FMath::Sin(PI * 0.5f * FMath::Pow(1.f - t, 1.6f)), (s == 3 || s == 8) ? Gilt : BandCol }); }
			Rows.Add({ ZBot + 10.f, 1.f, Gilt });
			Rows.Add({ ZBot + 10.f, 1.f, GalCol });
			for (int32 t = 0; t < SternTiers.Num() - 1; ++t)
			{
				const float Zm = (SternTiers[t] + SternTiers[t + 1]) * 0.5f;
				Rows.Add({ Zm - 12.f, 1.f, GalCol }); Rows.Add({ Zm - 12.f, 1.f, BandCol }); Rows.Add({ Zm - 5.f, 1.07f, Gilt }); Rows.Add({ Zm + 5.f, 1.07f, Gilt }); Rows.Add({ Zm + 12.f, 1.f, BandCol }); Rows.Add({ Zm + 12.f, 1.f, GalCol });
			}
			Rows.Add({ ZTop - 10.f, 1.f, GalCol });
			Rows.Add({ ZTop - 10.f, 1.f, Gilt });
			Rows.Add({ ZTop + 4.f, 1.1f, Gilt });
			for (int32 s = 0; s <= 7; ++s) { const float t = s / 7.f; Rows.Add({ ZTop + 8.f + RoofH * FMath::Sin(t * PI * 0.5f), FMath::Cos(t * PI * 0.5f) * 1.04f, BandCol }); }
			const int32 NX = 10;
			// in der Draufsicht nach achtern am tiefsten, nach vorn weich auslaufend (kein Linsenkasten)
			auto Bell = [&](float U) { const float a = FMath::Clamp((U - Ua) / (Ub - Ua), 0.f, 1.f); return FMath::Sin(PI * FMath::Pow(a, 0.65f)); };
			// Koerper auch senkrecht leicht bauchig
			auto Belly = [&](float Z) { const float t = (Z - ZBot) / FMath::Max(1.f, ZTop - ZBot); return (t > 0.f && t < 1.f) ? 1.f + 0.12f * FMath::Sin(PI * t) : 1.f; };
			for (float Side : { 1.f, -1.f })
			{
				TArray<TArray<int32>> G;
				for (int32 i = 0; i <= NX; ++i)
				{
					const float U = FMath::Lerp(Ua, Ub, (float)i / NX);
					TArray<int32>& Col = G.AddDefaulted_GetRef();
					for (const FRowG& R : Rows)
					{
						// Fuss und Dach laufen auch in der Seitenansicht rund zusammen (kein Kasten)
						const float Um0 = (Ua + Ub) * 0.5f;
						const float Wr = FMath::Lerp(0.2f, 1.f, FMath::Sqrt(FMath::Clamp(R.K, 0.f, 1.f)));
						const float Ur = Um0 + (U - Um0) * Wr;
						const FVector Hp = HP(Ur, R.Z, Side) - FVector(0, Side * 2.f, 0);
						Col.Add(Ft.Add(Hp + FVector(0, Side * Dep * Bell(U) * R.K * Belly(R.Z), 0), R.C));
					}
				}
				for (int32 i = 0; i < NX; ++i)
					for (int32 j = 0; j + 1 < Rows.Num(); ++j)
					{
						if (Side > 0) Ft.Quad(G[i][j], G[i + 1][j], G[i + 1][j + 1], G[i][j + 1]);
						else Ft.Quad(G[i][j], G[i][j + 1], G[i + 1][j + 1], G[i + 1][j]);
					}
				// Fenster: je Kajuetreihe drei Fenster auf der Aussenseite, vergoldete Pilaster dazwischen
				for (float Tz : SternTiers)
				{
					for (int32 w = 0; w < 3; ++w)
					{
						const float Uw = FMath::Lerp(Ua, Ub, (w + 1.f) / 4.f);
						const FVector Hp = HP(Uw, Tz, Side) + FVector(0, Side * (Dep * Bell(Uw) * Belly(Tz) + 1.f), 0);
						const float Wl = (Ub - Ua) * L * 0.5f / 4.f;
						Ft.Box(Hp, FVector(Wl * 0.42f, 1.5f, Hn * 0.4f), FQuat::Identity, FrameC);
						Ft.Box(Hp + FVector(0, Side * 1.5f, 0), FVector(Wl * 0.34f, 1.5f, Hn * 0.33f), FQuat::Identity, GlassCol);
						Ft.Box(Hp + FVector(0, Side * 2.5f, 0), FVector(1.2f, 1.f, Hn * 0.33f), FQuat::Identity, FrameC);
						Ft.Box(Hp + FVector(0, Side * 2.5f, 0), FVector(Wl * 0.34f, 1.f, 1.2f), FQuat::Identity, FrameC);
						if (w < 2)
						{
							const float Up = FMath::Lerp(Ua, Ub, (w + 1.5f) / 4.f);
							const FVector Pp = HP(Up, Tz, Side) + FVector(0, Side * (Dep * Bell(Up) * Belly(Tz) + 2.f), 0);
							Ft.Tube(Pp - FVector(0, 0, Hn * 0.48f), Pp + FVector(0, 0, Hn * 0.48f), 3.5f, 2.8f, Gilt, 6);
						}
					}
				}
				// Knauf unter dem Fuss
				const float Um = (Ua + Ub) * 0.5f;
				const FVector Tip = HP(Um, ZBot - DropH, Side);
				Ft.Tube(Tip + FVector(0, Side * 4.f, 4.f), Tip + FVector(0, Side * 4.f, -26.f), 7.f, 1.f, Gilt, 8);
				// vergoldeter Knauf auf der Kuppel und eine geschnitzte Ranke (Volute) am Kuppelfuss
				const FVector Dome = HP(Um, ZTop + 8.f + RoofH, Side) + FVector(0, Side * Dep * 0.12f, 0);
				Ft.Tube(Dome - FVector(0, 0, 6.f), Dome + FVector(0, 0, 10.f), 6.f, 9.f, Gilt, 8);
				Ft.Tube(Dome + FVector(0, 0, 10.f), Dome + FVector(0, 0, 24.f), 9.f, 1.f, Gilt, 8);
				for (int32 v = 0; v < 2; ++v)
				{
					const float Uv = FMath::Lerp(Ua, Ub, v == 0 ? 0.18f : 0.82f);
					const FVector C0 = HP(Uv, ZTop + 6.f, Side) + FVector(0, Side * (Dep * Bell(Uv) * 1.08f + 2.f), 0);
					FVector Prev = C0;
					for (int32 k = 1; k <= 10; ++k)
					{
						const float A = k * 0.6f, Rv = 14.f * (1.f - k / 12.f);
						const FVector Pt = C0 + FVector((v == 0 ? 1.f : -1.f) * Rv * FMath::Sin(A), 0, Rv * (1.f - FMath::Cos(A)));
						Ft.Tube(Prev, Pt, 3.f, 3.f, Gilt, 5);
						Prev = Pt;
					}
				}
			}
		}
		// --- Galion: Knie mit Schegg, Galionsfigur, Galionsregeling, Galionsgraeting, Klueesen ---
		{
			const float KWh = FMath::Clamp(0.022f * B, 10.f, 30.f);
			const FLinearColor KneeCol = HullCol;
			const FLinearColor Trail = WithRough(P.Paint.Strake, 0.5f);
			const FLinearColor Gilt = WithRough(GoldCol, 0.4f);
			// Knie als Platte zwischen Vorsteven und Vorderkante
			const int32 NK = 16;
			TArray<int32> OL, OR, IL, IR;
			for (int32 k = 0; k <= NK; ++k)
			{
				const FVector O = KneePoint((float)k / NK);
				const FVector In(StemX(O.Z) - 4.f, 0.f, O.Z);
				const float Th = KWh * (1.f - 0.35f * k / NK);
				const FLinearColor Kc = O.Z < 25.f ? WithRough(FLinearColor(0.42f, 0.17f, 0.07f), 0.38f) : KneeCol;
				OL.Add(Ft.Add(O + FVector(0, -Th * 0.7f, 0), Kc)); OR.Add(Ft.Add(O + FVector(0, Th * 0.7f, 0), Kc));
				IL.Add(Ft.Add(In + FVector(0, -Th, 0), Kc)); IR.Add(Ft.Add(In + FVector(0, Th, 0), Kc));
			}
			for (int32 k = 0; k < NK; ++k)
			{
				Ft.Quad(IR[k], OR[k], OR[k + 1], IR[k + 1]);   // Steuerbord
				Ft.Quad(IL[k], IL[k + 1], OL[k + 1], OL[k]);   // Backbord
				Ft.Quad(OR[k], OL[k], OL[k + 1], OR[k + 1]);   // Vorderkante
			}
			Ft.Quad(IR[NK], OR[NK], OL[NK], IL[NK]);           // Oberkante
			// Schlingerleisten (Trailboards): goldenes Rankenband oben auf dem Knie, beidseitig
			for (int32 k = NK / 2; k < NK; ++k)
			{
				const FVector A = KneePoint((float)k / NK), Bk = KneePoint((float)(k + 1) / NK);
				const float Th = KWh * (1.f - 0.35f * k / NK);
				for (float Side : { 1.f, -1.f })
				{
					const FVector Ia(StemX(A.Z) + 10.f, 0.f, A.Z), Ib(StemX(Bk.Z) + 10.f, 0.f, Bk.Z);
					const FVector Ma = FMath::Lerp(Ia, A, 0.55f) + FVector(0, Side * (Th * 0.85f + 1.f), -8.f);
					const FVector Mb = FMath::Lerp(Ib, Bk, 0.55f) + FVector(0, Side * (Th * 0.85f + 1.f), -8.f);
					// flaches Brett mit Rankenwerk (vergoldet) statt Rundstab
					const FVector Dk = (Mb - Ma);
					const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(Dk.Z, Dk.X));
					Ft.Box((Ma + Mb) * 0.5f, FVector(Dk.Size() * 0.5f + 1.f, 1.5f, 9.f * Sz), FRotator(Pitch, 0.f, 0.f).Quaternion(), Gilt);
					if (k % 2 == 0) Ft.Box((Ma + Mb) * 0.5f + FVector(0, Side * 1.5f, 0), FVector(4.f, 1.5f, 4.f), FRotator(Pitch + 45.f, 0.f, 0.f).Quaternion(), Trail);
				}
			}

			// Galionsfigur: stehende Gestalt in wallendem Gewand, nach vorn geneigt, auf einer Volute.
			// (eigene Gestalt; Linienschiffe tragen ein Wappen mit Figuren, siehe unten)
			const FVector Foot = KneePoint(1.f) + FVector(-6.f, 0.f, 4.f);
			const float H = FMath::Clamp(0.22f * B + 60.f, 110.f, 380.f) * (P.GunDecks == 0 ? 0.65f : 1.f);
			const FVector Up = FVector(0.72f, 0.f, 0.69f).GetSafeNormal(); // Neigung nach vorn (gut 45 Grad, unter dem Bugspriet)
			const FLinearColor Skin = WithRough(FLinearColor(0.72f, 0.60f, 0.47f), 0.5f);
			const FLinearColor Robe = WithRough(P.Paint.Trim * 1.1f, 0.6f);
			const FLinearColor RobeW = WithRough(FLinearColor(0.70f, 0.68f, 0.62f), 0.6f);
			// Volute (Schnecke) unter den Fuessen
			for (int32 k = 0; k < 7; ++k)
			{
				const float A0 = k * 0.85f, A1 = (k + 1) * 0.85f;
				const float Vs = P.GunDecks == 0 ? 0.24f : 0.12f;
				const float R0 = H * Vs * (1.f - k * 0.11f), R1 = H * Vs * (1.f - (k + 1) * 0.11f);
				const FVector C = Foot + FVector(-H * 0.06f, 0, H * 0.02f);
				Ft.Tube(C + FVector(FMath::Cos(A0) * R0, 0, FMath::Sin(A0) * R0), C + FVector(FMath::Cos(A1) * R1, 0, FMath::Sin(A1) * R1), H * 0.035f, H * 0.03f, Gilt, 6);
			}
			// Kleine Schiffe (Schoner, Kutter, Briggs ohne Batteriedeck) tragen nur einen Krullkopf (Billethead), keine Figur
			if (P.GunDecks >= 1)
			{
			auto At = [&](float S, float Fwd = 0.f) { return Foot + Up * (H * S) + FVector(H * Fwd, 0, 0); };
			{
				// Koerper als gelofteter Rumpf aus elliptischen Querschnitten: Breite, Tiefe und Vorversatz je Hoehe,
				// zwischen den Stuetzstellen weich (Smoothstep) interpoliert. Gewand mit Faltenwurf, der Saum weht nach achtern.
				const FLinearColor Hair(0.16f, 0.09f, 0.045f, 0.7f);
				const FVector Fw = (FVector(1, 0, 0) - Up * FVector::DotProduct(FVector(1, 0, 0), Up)).GetSafeNormal();
				const FVector Lt(0, 1, 0);
				struct FKey { float S, W, D, Off; };
				// Hoehe S (0 Saum .. 1 Scheitel), halbe Breite W, halbe Tiefe D, Vorversatz Off (Brust vor, Ruecken gerade)
				const FKey Ks[] = {
					{ 0.00f, 0.165f, 0.150f, -0.05f }, { 0.12f, 0.150f, 0.120f, -0.02f }, { 0.28f, 0.125f, 0.095f, 0.00f },
					{ 0.42f, 0.112f, 0.080f, 0.00f }, { 0.50f, 0.098f, 0.070f, 0.005f }, { 0.60f, 0.110f, 0.085f, 0.02f },
					{ 0.66f, 0.118f, 0.090f, 0.03f }, { 0.72f, 0.122f, 0.068f, 0.01f }, { 0.755f, 0.050f, 0.045f, 0.01f },
					{ 0.79f, 0.040f, 0.040f, 0.015f }, { 0.82f, 0.052f, 0.060f, 0.02f }, { 0.87f, 0.060f, 0.068f, 0.02f },
					{ 0.92f, 0.056f, 0.062f, 0.012f }, { 0.96f, 0.040f, 0.044f, 0.0f }, { 0.985f, 0.008f, 0.010f, -0.01f } };
				const int32 NKey = UE_ARRAY_COUNT(Ks);
				auto Eval = [&](float S) -> FKey
				{
					for (int32 k = 0; k + 1 < NKey; ++k)
						if (S <= Ks[k + 1].S)
						{
							const float A = FMath::SmoothStep(0.f, 1.f, (S - Ks[k].S) / FMath::Max(1e-4f, Ks[k + 1].S - Ks[k].S));
							return { S, FMath::Lerp(Ks[k].W, Ks[k + 1].W, A), FMath::Lerp(Ks[k].D, Ks[k + 1].D, A), FMath::Lerp(Ks[k].Off, Ks[k + 1].Off, A) };
						}
					return Ks[NKey - 1];
				};
				// Farbzonen: weisses Gewand, goldene Schaerpe, farbiges Mieder, Haut, Haar
				struct FZone { float S0, S1; FLinearColor C; };
				const FZone Zs[] = { { 0.f, 0.47f, RobeW }, { 0.47f, 0.53f, Gilt }, { 0.53f, 0.745f, Robe }, { 0.745f, 0.905f, Skin }, { 0.905f, 0.985f, Hair } };
				const int32 NA = 20;
				for (const FZone& Z : Zs)
				{
					const int32 NS = FMath::Max(2, FMath::RoundToInt((Z.S1 - Z.S0) / 0.02f));
					const int32 Base = Ft.V.Num();
					for (int32 s = 0; s <= NS; ++s)
					{
						const float S = FMath::Lerp(Z.S0, Z.S1, (float)s / NS);
						const FKey K = Eval(S);
						// Rock: Falten, nach unten tiefer; Saum nach achtern geweht
						const float FoldA = S < 0.47f ? 0.075f * (1.f - S / 0.47f) : 0.f;
						const float Sweep = S < 0.3f ? (0.3f - S) / 0.3f : 0.f;
						const FVector C = At(S) + Fw * (H * K.Off) - Fw * (H * 0.10f * Sweep * Sweep);
						for (int32 a = 0; a <= NA; ++a)
						{
							const float Th = 2.f * PI * a / NA;
							const float Fold = 1.f + FoldA * FMath::Sin(Th * 7.f + S * 9.f);
							const FVector Pt = C + (Fw * (FMath::Cos(Th) * K.D) + Lt * (FMath::Sin(Th) * K.W)) * H * Fold;
							Ft.Add(Pt, Z.C);
						}
					}
					for (int32 s = 0; s < NS; ++s)
						for (int32 a = 0; a < NA; ++a)
						{
							const int32 A = Base + s * (NA + 1) + a;
							Ft.Quad(A, A + 1, A + NA + 2, A + NA + 1);
						}
				}
				// Haar: Knoten am Hinterkopf, Straehnen in den Nacken
				Ft.Tube(At(0.93f) - Fw * H * 0.05f, At(0.93f) - Fw * H * 0.10f, H * 0.035f, H * 0.03f, Hair, 10);
				for (float Sy : { -0.6f, 0.f, 0.6f })
					Ft.Tube(At(0.90f) - Fw * H * 0.05f + Lt * (Sy * H * 0.03f), At(0.76f) - Fw * H * 0.07f + Lt * (Sy * H * 0.05f), H * 0.018f, H * 0.008f, Hair, 6);
				// Gesicht: Nase, Kinn
				Ft.Tube(At(0.875f) + Fw * H * 0.075f, At(0.865f) + Fw * H * 0.09f, H * 0.012f, H * 0.005f, Skin, 6);
				Ft.Tube(At(0.835f) + Fw * H * 0.06f, At(0.83f) + Fw * H * 0.07f, H * 0.018f, H * 0.012f, Skin, 6);
			}
			for (float Side : { 1.f, -1.f })
			{
				// Arme: einer vor die Brust, einer haelt einen Kranz nach vorn
				const FVector Sh = At(0.75f) + FVector(0, Side * H * 0.11f, 0);
				const FVector El = Sh + FVector(H * 0.08f, Side * H * 0.03f, -H * 0.17f);
				const FVector Hd = Side > 0 ? El + FVector(H * 0.2f, -Side * H * 0.02f, H * 0.12f) : El + FVector(H * 0.07f, -Side * H * 0.09f, H * 0.06f);
				// Arm als weiche Kurve: Oberarm im Aermel (Puffaermel an der Schulter), Unterarm nackt, Hand
				{
					FVector Prev = Sh;
					const int32 NAm = 8;
					for (int32 k = 1; k <= NAm; ++k)
					{
						const float T = (float)k / NAm, T0 = (float)(k - 1) / NAm;
						const FVector Pt = Sh * (1.f - T) * (1.f - T) + El * 2.f * (1.f - T) * T + Hd * T * T;
						const bool bSleeve = T <= 0.5f;
						const float R0 = bSleeve ? H * FMath::Lerp(0.048f, 0.03f, T0 * 2.f) : H * FMath::Lerp(0.026f, 0.02f, (T0 - 0.5f) * 2.f);
						const float R1 = bSleeve ? H * FMath::Lerp(0.048f, 0.03f, T * 2.f) : H * FMath::Lerp(0.026f, 0.02f, (T - 0.5f) * 2.f);
						Ft.Tube(Prev, Pt, R0, R1, bSleeve ? Robe : Skin, 10);
						Prev = Pt;
					}
					const FVector Hn = (Hd - El).GetSafeNormal();
					Ft.Tube(Hd, Hd + Hn * H * 0.025f, H * 0.022f, H * 0.026f, Skin, 8);
					Ft.Tube(Hd + Hn * H * 0.025f, Hd + Hn * H * 0.055f, H * 0.026f, H * 0.008f, Skin, 8);
				}
				if (Side > 0)
				{
					for (int32 k = 0; k < 8; ++k)
					{
						const float A0 = 2.f * PI * k / 8, A1 = 2.f * PI * (k + 1) / 8;
						const FVector C = Hd + FVector(H * 0.05f, 0, H * 0.02f);
						Ft.Tube(C + FVector(0, FMath::Cos(A0), FMath::Sin(A0)) * H * 0.06f, C + FVector(0, FMath::Cos(A1), FMath::Sin(A1)) * H * 0.06f, H * 0.014f, H * 0.014f, Gilt, 4);
					}
				}
			}
			} // Ende Galionsfigur

			// Galionsregeling: je Seite zwei geschwungene Regeln vom Bug zur Figur, dazwischen Galionsstuetzen
			const float Ub0 = 0.9f;
			const FVector KTop = KneePoint(1.f);
			for (float Side : { 1.f, -1.f })
			{
				for (int32 r = 0; r < (P.GunDecks == 0 ? 1 : 2); ++r)
				{
					const float Zs = (r == 0 ? KTop.Z + 0.07f * B + 30.f : KTop.Z - 0.02f * B - 10.f);
					const FVector A = HP(Ub0 + r * 0.03f, Zs, Side) + FVector(0, Side * 3.f, 0);
					const FVector D2 = KTop + FVector(-H * 0.05f, Side * KWh * 0.8f, r == 0 ? H * 0.12f : -H * 0.02f);
					const FVector C1 = A + FVector((D2.X - A.X) * 0.35f, -Side * (FMath::Abs(A.Y) - KWh) * 0.25f, -0.06f * B - 30.f);
					const FVector C2 = D2 + FVector(-(D2.X - A.X) * 0.25f, Side * KWh * 1.5f, -0.04f * B - 20.f);
					FVector Prev = A;
					const int32 NRl = 24;
					TArray<FVector> RailPts;
					RailPts.Add(A);
					for (int32 k = 1; k <= NRl; ++k)
					{
						const float T = (float)k / NRl, Ti = 1.f - T;
						const FVector Pt = A * Ti * Ti * Ti + C1 * 3.f * Ti * Ti * T + C2 * 3.f * Ti * T * T + D2 * T * T * T;
						RailPts.Add(Pt);
						// Galionsstuetzen von der unteren Regel auf das Knie
						if (r == 1 && (k == 6 || k == 12 || k == 18) && Pt.X > StemX(Pt.Z) + 20.f)
						{
							const float Tk = FMath::Clamp((Pt.X - StemX(40.f)) / FMath::Max(1.f, KTop.X - StemX(40.f)), 0.f, 1.f);
							FVector Kp = KneePoint(FMath::Max(Tk, 0.55f)); Kp.Y = Side * KWh * 0.6f;
							Ft.Tube(Pt, FVector(Pt.X - 10.f, Kp.Y, FMath::Min(Kp.Z, Pt.Z - 20.f)), 4.f * Sz, 4.f * Sz, KneeCol, 5);
						}
						Prev = Pt;
					}
					// Regel als flaches, profiliertes Brett (hoch und schmal, oben gerundet), entlang der Kurve gelofted
					{
						const float Hr = (r == 0 ? 11.f : 9.f) * Sz, Tr = (r == 0 ? 3.5f : 3.f) * Sz;
						const FVector2D Prof[] = { { -1.f, -1.f }, { 1.f, -1.f }, { 1.f, 0.45f }, { 0.75f, 0.85f }, { 0.f, 1.f }, { -0.75f, 0.85f }, { -1.f, 0.45f } };
						const int32 NPf = UE_ARRAY_COUNT(Prof);
						const FLinearColor RC = r == 0 ? Trail : KneeCol;
						const int32 Base = Ft.V.Num();
						for (int32 k = 0; k < RailPts.Num(); ++k)
						{
							const FVector Tg = (RailPts[FMath::Min(k + 1, RailPts.Num() - 1)] - RailPts[FMath::Max(k - 1, 0)]).GetSafeNormal();
							const FVector Uq = (FVector::UpVector - Tg * FVector::DotProduct(FVector::UpVector, Tg)).GetSafeNormal();
							const FVector Sq = FVector::CrossProduct(Tg, Uq);
							for (int32 q = 0; q <= NPf; ++q)
							{
								const FVector2D& Pq = Prof[q % NPf];
								Ft.Add(RailPts[k] + Sq * (Pq.X * Tr) + Uq * (Pq.Y * Hr), RC);
							}
						}
						for (int32 k = 0; k + 1 < RailPts.Num(); ++k)
							for (int32 q = 0; q < NPf; ++q)
							{
								const int32 A0 = Base + k * (NPf + 1) + q;
								Ft.Quad(A0, A0 + NPf + 1, A0 + NPf + 2, A0 + 1);
							}
					}
				}
			}
			// Galionsgraeting: Lattenrost zwischen den Regeln ueber dem Knie (Abtritt der Mannschaft)
			if (P.GunDecks >= 1)
			{
				const float Zg = KTop.Z - 0.02f * B - 30.f;
				const float X0 = StemX(Zg) - 5.f, X1 = KTop.X - H * 0.12f;
				const int32 NGs = FMath::Clamp(FMath::RoundToInt((X1 - X0) / 18.f), 4, 30);
				const FLinearColor Grat(0.09f, 0.065f, 0.04f, 0.85f);
				for (int32 g = 0; g <= NGs; ++g)
				{
					const float X = FMath::Lerp(X0, X1, (float)g / NGs);
					const float Tg = (float)g / NGs;
					const float W = FMath::Lerp(FMath::Clamp(0.12f * B, 40.f, 160.f), KWh * 1.2f, Tg);
					Ft.Box(FVector(X, 0.f, Zg + Tg * 18.f), FVector(3.f, W, 2.5f), FQuat::Identity, Grat);
				}
				for (float Yq : { -0.6f, 0.f, 0.6f })
					Ft.Box(FVector((X0 + X1) * 0.5f, Yq * FMath::Clamp(0.12f * B, 40.f, 160.f) * 0.6f, Zg + 7.f), FVector((X1 - X0) * 0.5f, 2.f, 2.f), FRotator(FMath::RadiansToDegrees(FMath::Atan2(18.f, X1 - X0)), 0.f, 0.f).Quaternion(), Grat);
			}
			// Klueesen: Ankerkettenloecher im Bug mit eisernem Rand
			if (P.Length >= 14.f)
			{
				const float Zk = (P.GunDecks >= 1 ? GunRowZ(0) - 10.f : DeckZ + 20.f) + SheerAt(0.95f);
				for (float Side : { 1.f, -1.f })
					for (float Uh : { 0.955f, 0.925f })
					{
						const FVector Hp = HP(Uh, Zk, Side);
						const FVector Nn = FVector(0.35f, Side, 0.f).GetSafeNormal();
						const float Rh = FMath::Clamp(0.016f * B, 8.f, 22.f);
						Ft.Tube(Hp - Nn * 2.f, Hp + Nn * 4.f, Rh * 1.35f, Rh * 1.3f, IronCol, 10);
						Ft.Tube(Hp + Nn * 4.f, Hp + Nn * 4.5f, Rh, Rh, DarkCol, 10);
					}
			}
		}
	}

	Ft.Commit(this, SecFittings, WoodMaterial);
}

// ---------------------------------------------------------------------------------------------
// Heckspiegel mit Fensterreihen
// ---------------------------------------------------------------------------------------------

void UAntilliaShipGenerator::BuildStern()
{
	FBuf St;
	auto HB = [this](float U, float Z) { return HalfBeamAt(U, Z); };
	auto RH = [this](float U) { return RailHeightAt(U); };
	auto KD = [this](float U) { return KeelDepthAt(U); };
	float RailMax = 0.f;
	for (int32 i = 0; i <= 20; ++i) RailMax = FMath::Max(RailMax, RailHeightAt(-1.f + i * 0.1f));

	const float U = -1.f;
	const float Z0 = 20.f, Z1 = RailHeightAt(U);
	const FLinearColor HullCol = WithRough(P.Paint.Hull, 0.6f);
	const TArray<float> Tiers = SternTierZ();
	// Heckspiegel: Hoehenstufen mit harten Farbkanten. Fregatten und Linienschiffe: Fensterzone und Fries unter der
	// Taffrail im Bandfarbton (wie auf Rissen und Gemaelden der Zeit), dazwischen und darunter Rumpffarbe
	struct FTr { float Z; FLinearColor C; };
	TArray<FTr> Rws;
	const FLinearColor BandCol = WithRough(P.Paint.Strake, 0.6f);
	auto AddSpan = [&](float Za, float Zb2, const FLinearColor& C) { Rws.Add({ Za, C }); Rws.Add({ Zb2, C }); };
	{
		TArray<TPair<float, float>> Bands;
		if (P.Guns >= 20)
		{
			const float Hn = P.GunDecks == 0 ? 45.f : 85.f;
			for (float Tz : Tiers) Bands.Add({ Tz - Hn * 0.5f - 66.f, Tz + Hn * 0.5f + 14.f });
			Bands.Add({ Z1 - 55.f, Z1 - 22.f });
		}
		float Zc = Z0;
		for (const TPair<float, float>& Bd : Bands)
		{
			const float A = FMath::Clamp(Bd.Key, Zc, Z1), Bz = FMath::Clamp(Bd.Value, A, Z1);
			if (A > Zc) AddSpan(Zc, A, HullCol);
			if (Bz > A) AddSpan(A, Bz, BandCol);
			Zc = Bz;
		}
		if (Zc < Z1) AddSpan(Zc, Z1, HullCol);
	}
	// Spiegelflaeche querschiffs gewoelbt (Round-up, nach den Bauvorschriften etwa 1/24 der Breite):
	// jede Farbstufe ein eigenes Gitter (harte Farbkanten), NY Spalten quer, Unterteilung alle ~25 cm in der Hoehe
	const int32 NY = 16;
	auto SP = [&](float Z, float T) -> FVector
	{
		const FVector E = HullPoint(this, U, Z, 1.f, L, RailMax, HB, RH, KD);
		return FVector(E.X - SternBulge() * (1.f - T * T), T * E.Y, E.Z);
	};
	auto SX = [&](float Z, float Y) { return SternSurfaceX(Z, Y); };
	for (int32 j = 0; j + 1 < Rws.Num(); j += 2)
	{
		const float Za = Rws[j].Z, Zb2 = Rws[j + 1].Z;
		if (Zb2 <= Za) continue;
		const int32 Sub = FMath::Max(1, FMath::RoundToInt((Zb2 - Za) / 25.f));
		const int32 Base = St.V.Num();
		for (int32 s = 0; s <= Sub; ++s)
		{
			const float Z = FMath::Lerp(Za, Zb2, (float)s / Sub);
			for (int32 c = 0; c <= NY; ++c)
				St.Add(SP(Z, -1.f + 2.f * c / NY), Rws[j].C);
		}
		for (int32 s = 0; s < Sub; ++s)
			for (int32 c = 0; c < NY; ++c)
			{
				const int32 A = Base + s * (NY + 1) + c;
				St.Quad(A, A + NY + 1, A + NY + 2, A + 1);
			}
	}

	// Fensterreihen (Galerien): pro Deck oberhalb der untersten Batterie

	const FLinearColor FrameCol = WithRough(P.Paint.Strake, 0.5f);
	for (float Tz : Tiers)
	{
		if (Tz > Z1 - 30.f) continue;
		const FVector Edge = HullPoint(this, U, Tz, 1.f, L, RailMax, HB, RH, KD);
		const float Half = Edge.Y * 0.82f;
		const int32 Count = FMath::Clamp(FMath::RoundToInt(Half * 2.f / 95.f), 2, 9);
		const float Wn = Half * 2.f / Count;
		const float Hn = P.GunDecks == 0 ? 45.f : 85.f;
		// Balkon / Galeriebrett: folgt der Woelbung in Stuecken
		for (int32 w = 0; w < Count + 2; ++w)
		{
			const float Wb = (Half * 2.f + 30.f) / (Count + 2);
			const float Y = -Half - 15.f + Wb * (w + 0.5f);
			// kleine Fahrzeuge: nur eine schmale Fensterbank statt eines Galeriebretts
			const bool bSill = P.GunDecks == 0 || (P.Guns >= 60 && ClosedGalleries()); // geschlossene Galerie: Fenster buendig, nur Fensterbank
			const float Dp = bSill ? 6.f : 22.f, Th = bSill ? 4.f : 6.f;
			St.Box(FVector(SX(Tz - Hn * 0.5f, Y) - Dp, Y, Tz - Hn * 0.5f - (bSill ? 5.f : 12.f)), FVector(Dp, Wb * 0.5f + 1.f, Th), FQuat::Identity, FrameCol);
		}
		for (int32 w = 0; w < Count; ++w)
		{
			const float Y = -Half + Wn * (w + 0.5f);
			St.Box(FVector(SX(Tz, Y) - 4.f, Y, Tz), FVector(2.f, Wn * 0.5f - 2.f, Hn * 0.5f), FQuat::Identity, FrameCol);
			St.Box(FVector(SX(Tz, Y) - 6.f, Y, Tz), FVector(1.5f, Wn * 0.5f - 9.f, Hn * 0.5f - 7.f), FQuat::Identity, GlassCol);
		}
	}
	// Zierleiste oben (in Stuecken entlang der Woelbung)
	{
		const FVector Te = HullPoint(this, U, Z1, 1.f, L, RailMax, HB, RH, KD);
		for (int32 c = 0; c < NY; ++c)
		{
			const float Y = Te.Y * (-1.f + (2.f * c + 1.f) / NY);
			St.Box(FVector(SX(Z1 - 12.f, Y) - 6.f, Y, Z1 - 12.f), FVector(4.f, Te.Y / NY + 1.f, 12.f), FQuat::Identity, GoldCol);
		}
	}

	// --- Schnitzwerk am Heck (Fregatten und Linienschiffe) ---
	// Nach Riss und Modellen um 1760-1805: Pilaster zwischen den Fenstern, Balustraden an den Galerien,
	// Namensbrett, Eckfiguren und ein Wappen in der Heckkrone (Taffrail). Vergoldet bzw. ockergelb.
	if (P.Guns >= 20)
	{
		const FVector TopEdge = HullPoint(this, U, Z1, 1.f, L, RailMax, HB, RH, KD);
		const float Ornate = P.Guns >= 60 ? 1.f : 0.6f; // Linienschiffe reicher verziert
		const FLinearColor Carve = WithRough(GoldCol * (0.85f + 0.15f * Ornate), 0.4f);
		const FLinearColor Board = WithRough(P.Paint.Hull * 0.8f, 0.5f);
		int32 TierIdx = 0;
		for (float Tz : Tiers)
		{
			if (Tz > Z1 - 30.f) continue;
			const FVector Edge = HullPoint(this, U, Tz, 1.f, L, RailMax, HB, RH, KD);
			const float Half = Edge.Y * 0.82f;
			const int32 Count = FMath::Clamp(FMath::RoundToInt(Half * 2.f / 95.f), 2, 9);
			const float Wn = Half * 2.f / Count;
			const float Hn = P.GunDecks == 0 ? 45.f : 85.f;
			// Pilaster mit Kapitell zwischen den Fenstern
			for (int32 w = 0; w <= Count; ++w)
			{
				const float Y = -Half + Wn * w;
				const float Xp = SX(Tz, Y);
					const float Pz0 = Tz - Hn * 0.5f, Pz1 = Tz + Hn * 0.5f;
					// profilierter Pilaster: Sockel (Plinthe + Wulst), schlanker Schaft mit Kanneluren, Kapitell mit Deckplatte und Voluten
					St.Box(FVector(Xp - 7.f, Y, Pz0 + 3.f), FVector(6.f, 8.f, 3.f), FQuat::Identity, Carve);
					St.Tube(FVector(Xp - 8.f, Y, Pz0 + 6.f), FVector(Xp - 8.f, Y, Pz0 + 10.f), 6.5f, 5.5f, Carve, 10);
					St.Tube(FVector(Xp - 8.f, Y, Pz0 + 10.f), FVector(Xp - 8.f, Y, Pz1 - 10.f), 4.6f, 3.9f, Carve, 10);
					for (float Fy : { -2.6f, 0.f, 2.6f })
						St.Box(FVector(Xp - 12.9f, Y + Fy, Tz), FVector(0.6f, 0.5f, Hn * 0.5f - 13.f), FQuat::Identity, WithRough(Carve * 0.7f, 0.5f));
					St.Tube(FVector(Xp - 8.f, Y, Pz1 - 10.f), FVector(Xp - 8.f, Y, Pz1 - 3.f), 4.f, 6.5f, Carve, 10);
					St.Box(FVector(Xp - 9.f, Y, Pz1 + 1.f), FVector(7.f, 9.f, 3.f), FQuat::Identity, Carve);
					for (float Vs : { -1.f, 1.f })
						St.Tube(FVector(Xp - 13.f, Y + Vs * 6.f, Pz1 - 4.f), FVector(Xp - 15.f, Y + Vs * 6.f, Pz1 - 4.f), 2.8f, 2.8f, Carve, 8);

			}
			// Balustrade der offenen Galerie (Linienschiffe): kleine Docken auf dem Galeriebrett
			if (P.Guns >= 60 && !ClosedGalleries())
			{
				const int32 NB = FMath::RoundToInt(Half * 2.f / 18.f);
				for (int32 b = 0; b <= NB; ++b)
				{
					const float Y = -Half - 10.f + (Half * 2.f + 20.f) * b / NB;
					St.Tube(FVector(SX(Tz, Y) - 40.f, Y, Tz - Hn * 0.5f - 6.f), FVector(SX(Tz, Y) - 40.f, Y, Tz - Hn * 0.5f + 34.f), 3.2f, 2.2f, Carve, 5);
				}
				for (int32 b = 0; b < NB; ++b)
				{
					const float Ya = -Half - 10.f + (Half * 2.f + 20.f) * b / NB, Yb = -Half - 10.f + (Half * 2.f + 20.f) * (b + 1) / NB;
					St.Tube(FVector(SX(Tz, Ya) - 40.f, Ya, Tz - Hn * 0.5f + 36.f), FVector(SX(Tz, Yb) - 40.f, Yb, Tz - Hn * 0.5f + 36.f), 3.5f, 3.5f, Carve, 6);
				}
			}
			// Gesims mit Rankenwerk unter jeder Fensterreihe
			const int32 NS = FMath::RoundToInt(Half * 2.f / 24.f);
			for (int32 k = 0; k < NS; ++k)
			{
				const float Y = -Half + (Half * 2.f) * (k + 0.5f) / NS;
				const FQuat Q(FVector(1, 0, 0), (k % 2 ? 0.5f : -0.5f));
				St.Box(FVector(SX(Tz - Hn * 0.5f - 22.f, Y) - 3.f, Y, Tz - Hn * 0.5f - 22.f), FVector(3.f, 9.f, 3.5f), Q, Carve);
			}
			// Namensbrett unter der untersten Reihe
			if (TierIdx == 0)
			{
				St.Box(FVector(SX(Tz, 0.f) - 4.5f, 0.f, Tz - Hn * 0.5f - 48.f), FVector(1.5f, Half * 0.55f, 13.f), FQuat::Identity, Board); // dunkles Brett vor dem goldenen Rahmen
				St.Box(FVector(SX(Tz, 0.f) - 2.5f, 0.f, Tz - Hn * 0.5f - 48.f), FVector(2.f, Half * 0.58f, 15.f), FQuat::Identity, Carve);
			}
			++TierIdx;
		}

		// Eckfiguren (Karyatiden) an den Heckecken: von der untersten Galerie bis zur Krone
		const float FigZ0 = Tiers.Num() > 0 ? Tiers[0] - 60.f : DeckZ;
		for (int32 SideSign = -1; SideSign <= 1; SideSign += 2)
		{
			const FVector Lo = HullPoint(this, U, FigZ0, 1.f, L, RailMax, HB, RH, KD);
			const FVector Hi = TopEdge;
			const FVector FigA(Lo.X - 8.f, SideSign * Lo.Y * 0.93f, FigZ0);
			const FVector FigB(Hi.X - 8.f, SideSign * Hi.Y * 0.93f, Z1 - 15.f);
			St.Tube(FigA, FMath::Lerp(FigA, FigB, 0.45f), 7.f * Ornate + 5.f, 11.f * Ornate + 4.f, Carve, 8);  // Sockel/Gewand
			St.Tube(FMath::Lerp(FigA, FigB, 0.45f), FMath::Lerp(FigA, FigB, 0.85f), 11.f * Ornate + 4.f, 8.f, Carve, 8); // Koerper
			St.Tube(FMath::Lerp(FigA, FigB, 0.85f), FigB, 7.f, 8.f * Ornate + 4.f, Carve, 8);                        // Kopf mit Kapitell
		}

		// Rankenfries unter der Taffrail: laufende Welle mit Blattwerk, als Relief aus der Spiegelflaeche
		{
			const float Fz = Z1 - 38.f;
			const float Hw = TopEdge.Y * 0.86f;
			const float Per = 46.f + 10.f * Ornate;
			const int32 NF = FMath::Max(8, FMath::RoundToInt(Hw * 2.f / 6.f));
			FVector Prev;
			for (int32 k = 0; k <= NF; ++k)
			{
				const float Y = -Hw + Hw * 2.f * k / NF;
				const FVector Pt(SX(Fz, Y) - 3.f, Y, Fz + FMath::Sin(Y / Per * 2.f * PI) * 8.f);
				if (k > 0) St.Tube(Prev, Pt, 2.4f, 2.4f, Carve, 5);
				Prev = Pt;
			}
			// Blaetter und Spiralen in jedem Wellental/-berg
			for (float Y = -Hw + Per * 0.25f; Y < Hw; Y += Per * 0.5f)
			{
				const float Sg = FMath::Sin(Y / Per * 2.f * PI) > 0.f ? 1.f : -1.f;
				const FVector C0(SX(Fz, Y) - 3.f, Y, Fz + Sg * 8.f);
				for (int32 k = 0; k < 5; ++k)
				{
					const float A0 = k * 1.1f, Rr = 7.f - k * 1.1f;
					const FVector Pa = C0 + FVector(-0.5f * k, FMath::Cos(A0) * Rr + Per * 0.12f, -Sg * (FMath::Sin(A0) * Rr + 6.f));
					const FVector Pb = C0 + FVector(-0.5f * k, FMath::Cos(A0 + 1.1f) * (Rr - 1.1f) + Per * 0.12f, -Sg * (FMath::Sin(A0 + 1.1f) * (Rr - 1.1f) + 6.f));
					St.Tube(Pa, Pb, 1.8f, 1.5f, Carve, 5);
				}
				St.Box(C0 + FVector(-1.f, -Per * 0.1f, Sg * 3.f), FVector(1.5f, 6.f, 2.2f), FQuat(FVector(1, 0, 0), Sg * 0.6f), Carve);
			}
		}

		// Heckkrone: Bogen ueber der Taffrail mit Wappenschild in der Mitte
		const float CrownH = (35.f + 45.f * Ornate);
		const int32 NC = 14;
		TArray<FVector> Arc;
		for (int32 k = 0; k <= NC; ++k)
		{
			const float T = (float)k / NC;
			const float Y = FMath::Lerp(-TopEdge.Y * 0.9f, TopEdge.Y * 0.9f, T);
			const float Zc = Z1 + FMath::Sin(T * PI) * CrownH;
			Arc.Add(FVector(SX(Z1, Y) - 4.f, Y, Zc));
		}
		for (int32 k = 0; k < NC; ++k) St.Tube(Arc[k], Arc[k + 1], 5.f, 5.f, Carve, 6);
		// Fuellung der Krone in Rumpffarbe
		for (int32 k = 1; k < NC; ++k)
		{
			const float Hk = Arc[k].Z - Z1;
			St.Box(FVector(SX(Z1, Arc[k].Y) - 2.f, Arc[k].Y, Z1 + Hk * 0.5f), FVector(2.f, TopEdge.Y * 0.9f / NC + 1.f, Hk * 0.5f), FQuat::Identity, Board);
		}
		// Wappen: ovaler Schild mit Rand, darueber eine Krone, links und rechts Rankenvoluten
		const FVector Crest(SX(Z1, 0.f) - 8.f, 0.f, Z1 + CrownH * 0.55f);
		const float CR = 16.f + 14.f * Ornate;
		St.Tube(Crest + FVector(0, 0, 0), Crest + FVector(-4.f, 0, 0), CR, CR, Carve, 14);
		St.Tube(Crest + FVector(-4.f, 0, 0), Crest + FVector(-7.f, 0, 0), CR * 0.78f, CR * 0.78f, WithRough(P.Paint.Trim, 0.5f), 14);
		St.Box(Crest + FVector(-3.f, 0, CR + 9.f), FVector(4.f, CR * 0.55f, 7.f), FQuat::Identity, Carve);
		for (int32 c = -1; c <= 1; ++c) St.Box(Crest + FVector(-3.f, c * CR * 0.4f, CR + 20.f), FVector(3.f, 3.f, 5.f), FQuat::Identity, Carve);
		for (int32 SideSign = -1; SideSign <= 1; SideSign += 2)
		{
			for (int32 k = 0; k < 6; ++k)
			{
				const float A0 = k * 0.9f;
				const float Rv = CR * (1.1f - k * 0.12f);
				const FVector Cv = Crest + FVector(-3.f, SideSign * (CR * 1.9f), -CR * 0.2f);
				const FVector P0 = Cv + FVector(0, SideSign * FMath::Cos(A0) * Rv, FMath::Sin(A0) * Rv);
				const FVector P1 = Cv + FVector(0, SideSign * FMath::Cos(A0 + 0.9f) * Rv * 0.88f, FMath::Sin(A0 + 0.9f) * Rv * 0.88f);
				St.Tube(P0, P1, 3.5f, 3.f, Carve, 5);
			}
		}
	}

	// als eigener Abschnitt gemeinsam mit den Details anhaengen (Abschnitt 5)
	St.Commit(this, SecStern, WoodMaterial);
}

// ---------------------------------------------------------------------------------------------
// Masten, Marsen, Rahen, Bugspriet
// ---------------------------------------------------------------------------------------------

void UAntilliaShipGenerator::BuildSpars()
{
	FBuf Sp;
	// Bruchstellen der Masten behalten (BreakMast baut neu auf)
	TArray<float> Broken;
	for (const FMastInfo& Old : MastList) Broken.Add(Old.BrokenAt);
	MastList.Reset();

	const bool bSquareRig = P.Rig == TEXT("square") || P.Rig == TEXT("galleon");
	const bool bBrigantine = P.Rig == TEXT("brigantine");
	TArray<float> Pos;
	switch (P.Masts)
	{
	case 1: Pos = { 0.08f }; break;
	case 2: Pos = bSquareRig ? TArray<float>{ 0.20f, -0.12f } : TArray<float>{ 0.16f, -0.14f }; break;
	case 3: Pos = { 0.29f, -0.01f, -0.29f }; break;
	default: Pos = { 0.32f, 0.03f, -0.22f, -0.37f }; break;
	}
	const float HMain = 3.4f * B * (bSquareRig ? 1.f : 0.95f);
	const int32 MainIdx = P.Masts >= 3 ? 1 : (P.Masts == 2 ? 1 : 0);

	for (int32 m = 0; m < P.Masts; ++m)
	{
		FMastInfo Mi;
		Mi.X = Pos[m] * L;
		float Scale = 1.f;
		if (m != MainIdx) Scale = m < MainIdx ? 0.9f : (m == MainIdx + 1 ? 0.7f : 0.56f);
		if (!bSquareRig && !bBrigantine) Scale = m < MainIdx ? 0.94f : 1.f; // Schoner: Masten fast gleich
		Mi.Height = HMain * Scale;

		const bool bLast = (m == P.Masts - 1);
		Mi.bSquare = bSquareRig ? !(bLast && P.Masts >= 3 && P.Rig == TEXT("galleon")) : (bBrigantine && m == 0);
		Mi.bSpanker = !Mi.bSquare || (bSquareRig && bLast);
		if (Mi.bSquare)
		{
			Mi.YardZ = { 0.36f, 0.64f, 0.87f };
			Mi.YardHalf = { 0.98f, 0.72f, 0.46f };
			if (bSquareRig && bLast && P.Masts >= 3) { Mi.YardZ = { 0.36f, 0.64f, 0.87f }; } // Besan: Kreuzrah ueber dem Besan
		}
		MastList.Add(Mi);
	}
	for (int32 i = 0; i < MastList.Num() && i < Broken.Num(); ++i) MastList[i].BrokenAt = Broken[i];

	const float Rail = DeckZ;
	for (int32 m = 0; m < MastList.Num(); ++m)
	{
		const FMastInfo& Mi = MastList[m];
		const float Base = Rail - 40.f;
		const float H = Mi.Height;
		const float R = 0.032f * B * (Mi.Height / HMain + 0.25f) / 1.25f;
		const float Rake = (m == MastList.Num() - 1 && MastList.Num() > 1) ? -0.025f : -0.012f; // Masten leicht nach achtern geneigt
		auto MastPt = [&](float Frac) { return FVector(Mi.X + Rake * Frac * H, 0.f, Base + Frac * H); };
		const float Brk = Mi.BrokenAt;
		// Mastabschnitt nur bis zur Bruchstelle
		auto Seg = [&](float A0, float A1, float R0, float R1, int32 Sides)
		{
			if (A0 >= Brk) return;
			const float E = FMath::Min(A1, Brk);
			Sp.Tube(MastPt(A0), MastPt(E), R0, FMath::Lerp(R0, R1, (E - A0) / (A1 - A0)), SparCol, Sides);
		};

		if (Mi.bSquare || P.Masts >= 3 || P.Rig == TEXT("square"))
		{
			Seg(0.f, 0.43f, R, R * 0.85f, 10);
			Seg(0.37f, 0.73f, R * 0.62f, R * 0.5f, 8);
			Seg(0.69f, 1.f, R * 0.36f, R * 0.22f, 6);
			// Mars: D-foermige Plattform (vorn rund, achtern gerade) mit Rand, darunter Langsalinge und Quersalinge,
			// Puettingswanten vom Marsrand schraeg zum Mast; Eselshaupt am Topp jedes Untermasts und der Marsstenge
			if (Brk > 0.41f)
			{
				const FVector Tc = MastPt(0.40f);
				const float Hx = 0.11f * B * H / HMain + 20.f, Hy = 0.15f * B * H / HMain + 25.f;
				const FLinearColor TopCol = WithRough(FLinearColor(0.20f, 0.14f, 0.09f), 0.7f);
				// Umriss: achtern gerade Kante, vorn Halbellipse
				TArray<FVector> Ol;
				const int32 NO = 14;
				Ol.Add(Tc + FVector(-Hx, -Hy, 0.f));
				for (int32 k = 0; k <= NO; ++k)
				{
					const float A = -PI * 0.5f + PI * k / NO;
					Ol.Add(Tc + FVector(-Hx * 0.2f + FMath::Cos(A) * Hx * 1.2f, FMath::Sin(A) * Hy, 0.f));
				}
				Ol.Add(Tc + FVector(-Hx, Hy, 0.f));
				const float Th = 5.f;
				const int32 B0 = Sp.V.Num();
				Sp.Add(Tc + FVector(0, 0, Th), TopCol); Sp.Add(Tc - FVector(0, 0, Th), TopCol);
				for (const FVector& O : Ol) { Sp.Add(O + FVector(0, 0, Th), TopCol); Sp.Add(O - FVector(0, 0, Th), TopCol); }
				const int32 NOl = Ol.Num();
				for (int32 k = 0; k < NOl; ++k)
				{
					const int32 k2 = (k + 1) % NOl;
					const int32 Ta = B0 + 2 + k * 2, Tb = B0 + 2 + k2 * 2;
					Sp.Tri(B0, Ta, Tb);          // Deckflaeche
					Sp.Tri(B0 + 1, Tb + 1, Ta + 1); // Unterseite
					Sp.Quad(Ta, Ta + 1, Tb + 1, Tb);     // Kante
				}
				// Marsrand (Leiste) rundum, Marsgelaender achtern
				for (int32 k = 0; k < NOl; ++k) Sp.Tube(Ol[k] + FVector(0, 0, Th + 2.f), Ol[(k + 1) % NOl] + FVector(0, 0, Th + 2.f), 3.f, 3.f, TopCol, 5);
				for (float Yr : { -0.9f, -0.3f, 0.3f, 0.9f })
					Sp.Tube(Tc + FVector(-Hx, Yr * Hy, Th), Tc + FVector(-Hx, Yr * Hy, Th + 70.f), 2.2f, 2.f, IronCol, 5);
				Sp.Tube(Tc + FVector(-Hx, -0.95f * Hy, Th + 70.f), Tc + FVector(-Hx, 0.95f * Hy, Th + 70.f), 2.5f, 2.5f, IronCol, 5);
				// Langsalinge und Quersalinge unter der Plattform
				for (float Ys : { -1.f, 1.f })
					Sp.Box(Tc + FVector(0.f, Ys * R * 1.1f, -Th - 7.f), FVector(Hx * 1.05f, 4.f, 7.f), FQuat::Identity, TopCol);
				for (float Xs : { -0.6f, 0.15f, 0.8f })
					Sp.Box(Tc + FVector(Xs * Hx, 0.f, -Th - 16.f), FVector(4.f, Hy * 0.92f, 4.f), FQuat::Identity, TopCol);
				// Puettingswanten: vom Marsrand an jeder Seite schraeg einwaerts zum Mast (Puettingsstab)
				const FVector Stave = MastPt(0.34f);
				for (float Ys : { -1.f, 1.f })
					for (int32 k = 0; k < 4; ++k)
					{
						const float Xo = -Hx * 0.7f + k * Hx * 0.45f;
						Sp.Tube(Tc + FVector(Xo, Ys * Hy * 0.97f, -Th), Stave + FVector(Xo * 0.3f, Ys * R * 1.3f, 0.f), 1.6f, 1.6f, RopeCol, 4);
					}
				Sp.Tube(Stave + FVector(-Hx * 0.3f, -R * 1.3f, 0.f), Stave + FVector(-Hx * 0.3f, R * 1.3f, 0.f), 2.f, 2.f, RopeCol, 4);
			}
			// Eselshaupt: Block am Topp des Untermasts, der die Marsstenge fuehrt
			if (Brk > 0.44f)
				Sp.Box(MastPt(0.43f) + FVector(R * 0.35f, 0.f, R * 0.25f), FVector(R * 1.35f, R * 0.95f, R * 0.32f), FQuat::Identity, WithRough(FLinearColor(0.12f, 0.085f, 0.05f), 0.6f));
			// Saling der Marsstenge: Lang- und Quersalinge, Eselshaupt am Stengetopp
			if (Brk > 0.72f)
			{
				const FVector Cc = MastPt(0.71f);
				const float Sy = 0.08f * B * H / HMain + 15.f;
				for (float Ys : { -1.f, 1.f })
					Sp.Box(Cc + FVector(0.f, Ys * R * 0.6f, 0.f), FVector(0.05f * B, 3.f, 4.f), FQuat::Identity, SparCol);
				for (float Xs : { -0.5f, 0.5f })
					Sp.Box(Cc + FVector(Xs * 0.05f * B, 0.f, 5.f), FVector(3.f, Sy, 3.f), FQuat::Identity, SparCol);
				if (Brk > 0.74f)
					Sp.Box(MastPt(0.73f) + FVector(R * 0.25f, 0.f, R * 0.2f), FVector(R * 0.9f, R * 0.6f, R * 0.22f), FQuat::Identity, WithRough(FLinearColor(0.12f, 0.085f, 0.05f), 0.6f));
			}
			// Flaggenknopf (Truck) auf dem Bramstengetopp
			if (Brk >= 1.f)
				Sp.Tube(MastPt(1.f), MastPt(1.f) + FVector(0, 0, R * 0.35f), R * 0.38f, R * 0.38f, SparCol, 8);
		}
		else
		{
			// Schonermast: Untermast + Stenge
			Seg(0.f, 0.72f, R, R * 0.8f, 10);
			Seg(0.66f, 1.f, R * 0.5f, R * 0.25f, 6);
			if (Brk > 0.71f) Sp.Box(MastPt(0.70f), FVector(R * 2.f, R * 3.f, 5.f), FQuat::Identity, SparCol);
		}

		// Rahen, Gaffel und Baum entstehen in BuildSailGeometry, weil sie mit den Segeln gebrasst werden
		MastList[m].Radius = R;
	}

	// Bugspriet mit Kluever-Baum
	const float Bow = L * 0.5f;
	BowspritRoot = FVector(Bow - 0.06f * L, 0.f, RailHeightAt(0.9f) - 70.f);
	BowspritLen = (bSquareRig ? 0.36f : 0.45f) * L;
	const FVector Dir = FRotator(bSquareRig ? 22.f : 12.f, 0.f, 0.f).Vector();
	BowspritTip = BowspritRoot + Dir * BowspritLen;
	{
		// Bugspriet (unterer, dicker Teil), Eselshaupt am Ende, Kluever-Baum darueber nach vorn hinaus
		const float Rb = 0.03f * B, Rj = 0.016f * B;
		const FVector Cap = BowspritRoot + Dir * BowspritLen * 0.62f;
		const FVector UpN = FVector::CrossProduct(Dir, FVector::RightVector).GetSafeNormal(); // senkrecht zum Spriet, nach oben
		Sp.Tube(BowspritRoot, Cap + Dir * 10.f, Rb, 0.022f * B, SparCol, 10);
		const FVector JbOff = UpN * (0.022f * B + Rj + 2.f);
		Sp.Tube(BowspritRoot + Dir * BowspritLen * 0.42f + JbOff, BowspritTip + JbOff * 0.3f, Rj, 0.009f * B, SparCol, 8);
		BowspritTip += JbOff * 0.3f;
		// Eselshaupt: Block mit zwei Loechern ueber dem Ende des Bugspriets
		Sp.Box(Cap + Dir * 12.f + UpN * Rj * 0.9f, FVector(10.f, 0.03f * B + 4.f, 0.022f * B + Rj + 6.f), FRotator(FMath::RadiansToDegrees(FMath::Asin(Dir.Z)), 0.f, 0.f).Quaternion(), FLinearColor(0.08f, 0.055f, 0.035f, 0.8f));
		// Stampfstock (Martingal) senkrecht unter dem Eselshaupt
		if (bSquareRig || P.Length >= 20.f)
		{
			const FVector Mt0 = Cap + Dir * 8.f - UpN * Rb, Mt1 = Mt0 - UpN * (0.08f * BowspritLen + 40.f);
			Sp.Tube(Mt0, Mt1, 0.009f * B, 0.007f * B, SparCol, 6);
			// Stampfstag: vom Kluever-Baum ueber die Martingalspitze zum Bug
			Sp.Tube(BowspritTip, Mt1, 2.f, 2.f, RopeCol, 4);
			Sp.Tube(Mt1, KneePoint(1.f) + FVector(-20.f, 0, 10.f), 2.f, 2.f, RopeCol, 4);
		}
		// Wasserstage: Ketten/Taue vom Bugspriet hinunter zum Knie (Grossschiffe zwei, kleine eines)
		const int32 NBob = P.Length >= 30.f ? 2 : 1;
		for (int32 k = 0; k < NBob; ++k)
		{
			const FVector OnSprit = BowspritRoot + Dir * BowspritLen * (0.48f - 0.1f * k) - UpN * Rb;
			const FVector OnKnee = KneePoint(0.42f + 0.15f * k);
			Sp.Tube(OnSprit, OnKnee, 3.f, 3.f, RopeCol, 5);
		}
		// Wuhlingen: Tauumwicklungen, die den Bugspriet auf das Knie zurren
		{
			const FVector G = BowspritRoot + Dir * (StemX(BowspritStemZ()) - BowspritRoot.X + 25.f) / FMath::Max(0.2f, Dir.X);
			const FVector KTop = KneePoint(0.96f);
			for (int32 k = -2; k <= 2; ++k)
			{
				const FVector Off = Dir * (k * 5.f);
				for (float Side : { 1.f, -1.f })
					Sp.Tube(G + Off + FVector(0, Side * Rb, 0), FVector(KTop.X - 30.f + k * 5.f, Side * 6.f, KTop.Z - 25.f), 2.2f, 2.2f, RopeCol, 4);
				Sp.Tube(G + Off + FVector(0, -Rb, 0), G + Off + UpN * Rb * 1.05f, 2.2f, 2.2f, RopeCol, 4);
				Sp.Tube(G + Off + UpN * Rb * 1.05f, G + Off + FVector(0, Rb, 0), 2.2f, 2.2f, RopeCol, 4);
			}
		}
	}

	Sp.Commit(this, SecSpars, WoodMaterial);
}

// ---------------------------------------------------------------------------------------------
// Stehendes Gut: Wanten mit Webeleinen, Stage, Pardunen
// ---------------------------------------------------------------------------------------------

void UAntilliaShipGenerator::BuildRigging()
{
	FBuf Rg;
	FBuf Ld; // Wanten, Webeleinen, Jungfern: eigenes Mesh ohne Schattenwurf (siehe unten)
	auto HB = [this](float U, float Z) { return HalfBeamAt(U, Z); };
	auto RH = [this](float U) { return RailHeightAt(U); };
	auto KD = [this](float U) { return KeelDepthAt(U); };
	float RailMax = 0.f;
	for (int32 i = 0; i <= 20; ++i) RailMax = FMath::Max(RailMax, RailHeightAt(-1.f + i * 0.1f));

	const float Rr = FMath::Clamp(0.0035f * B, 1.5f, 6.f);
	const FLinearColor ChanCol = WithRough(FLinearColor(FMath::Max(P.Paint.Hull.R, 0.05f), FMath::Max(P.Paint.Hull.G, 0.04f), FMath::Max(P.Paint.Hull.B, 0.03f)), 0.6f);

	for (int32 m = 0; m < MastList.Num(); ++m)
	{
		const FMastInfo& Mi = MastList[m];
		const float H = Mi.Height;
		const float Base = DeckZ - 40.f;
		auto MastPt = [&](float Frac) { return FVector(Mi.X, 0.f, Base + Frac * H); };
		const float TopFrac = (Mi.bSquare || P.Masts >= 3) ? 0.40f : 0.66f;
		const int32 NShrouds = FMath::Clamp(FMath::RoundToInt(B / 200.f), 3, 8);
		const float Brk = Mi.BrokenAt;

		for (float Side : { 1.f, -1.f })
		{
			const float U = Mi.X / (L * 0.5f);
			const float Rail = RailHeightAt(U);
			const FVector Hull = HullPoint(this, U, Rail - 30.f, Side, L, RailMax, HB, RH, KD);
			const float ChanY = Hull.Y + Side * 45.f;
			// Rusten: kraeftiges Brett aussenbords, auf dem die Jungfern sitzen
			Rg.Box(FVector(Mi.X - 0.02f * L, ChanY - Side * 18.f, Rail - 38.f), FVector(0.045f * L + 40.f, 30.f, 12.f), FQuat::Identity, ChanCol);

			// Jungfern (Deadeyes) paarweise mit Taljereep, darunter das Puettingeisen am Rumpf
			const float DeR = FMath::Clamp(0.012f * B, 8.f, 18.f);
			const FLinearColor DeadeyeCol(0.045f, 0.03f, 0.018f, 0.8f);
			const FLinearColor ChainCol(0.025f, 0.025f, 0.027f, 0.6f);
			TArray<FVector> Lower, Upper;
			for (int32 s = 0; s < NShrouds && TopFrac < Brk; ++s)
			{
				const float Xo = Mi.X + 30.f - s * (0.09f * L / NShrouds);
				const FVector A(Xo, ChanY, Rail - 26.f);
				const FVector Bt = MastPt(TopFrac) + FVector(-s * 6.f, Side * 18.f, -15.f);
				const FVector Dir = (Bt - A).GetSafeNormal();
				const FVector LowDe = A + Dir * DeR;
				const FVector UpDe = LowDe + Dir * DeR * 4.2f;
				for (const FVector& De : { LowDe, UpDe })
				{
					// geschlossene, gewoelbte Scheibe (zwei flache Kegel mit Rand)
					Ld.Tube(De - Dir * 6.f, De - Dir * 3.f, 0.5f, DeR, DeadeyeCol, 10);
					Ld.Tube(De - Dir * 3.f, De + Dir * 3.f, DeR, DeR, DeadeyeCol, 10);
					Ld.Tube(De + Dir * 3.f, De + Dir * 6.f, DeR, 0.5f, DeadeyeCol, 10);
				}
				// Taljereep durch die drei Loecher
				const FVector Up = FVector::CrossProduct(Dir, FVector(1.f, 0.f, 0.f)).GetSafeNormal();
				const FVector Fw = FVector::CrossProduct(Dir, Up).GetSafeNormal();
				for (int32 h = 0; h < 3; ++h)
				{
					const float Ang = 2.f * PI * h / 3.f;
					const FVector O = (Up * FMath::Cos(Ang) + Fw * FMath::Sin(Ang)) * DeR * 0.5f;
					Ld.Tube(LowDe + O, UpDe + O, Rr * 0.45f, Rr * 0.45f, RopeCol, 3);
				}
				// Wante beginnt an der oberen Jungfer
				Ld.Tube(UpDe, Bt, Rr, Rr, RopeCol, 4);
				// Puettingeisen: vom unteren Jungfernauge schraeg nach unten am Rumpf entlang, mit Bolzenkopf
				const float Drop = FMath::Clamp(0.22f * B, 90.f, 260.f);
				const FVector HullLow = HullPoint(this, Xo / (L * 0.5f), Rail - 38.f - Drop, Side, L, RailMax, HB, RH, KD) + FVector(-Dir.X * Drop * 0.35f, Side * 3.f, 0.f);
				Rg.Tube(LowDe - Dir * DeR, HullLow, 2.6f, 2.6f, ChainCol, 4);
				Rg.Box(HullLow, FVector(5.f, 3.f, 5.f), FQuat::Identity, ChainCol);
				Lower.Add(UpDe); Upper.Add(Bt);
			}
			// Webeleinen (Sprossen)
			const int32 NRat = FMath::Clamp(FMath::RoundToInt((TopFrac * H) / 55.f), 4, 40);
			for (int32 r = 1; r < NRat && Lower.Num() == NShrouds; ++r)
			{
				const float T = (float)r / NRat;
				for (int32 s = 0; s < NShrouds - 1; ++s)
				{
					Ld.Tube(FMath::Lerp(Lower[s], Upper[s], T), FMath::Lerp(Lower[s + 1], Upper[s + 1], T), Rr * 0.5f, Rr * 0.5f, RopeCol, 3);
				}
			}
			// Stengewanten
			if ((Mi.bSquare || P.Masts >= 3) && Brk > 0.70f)
			{
				const float TopHalfW = 0.15f * B * H / (3.4f * B) + 25.f;
				for (int32 s = 0; s < 3; ++s)
				{
					Ld.Tube(MastPt(TopFrac) + FVector(-s * 25.f, Side * TopHalfW, 0.f), MastPt(0.70f) + FVector(0.f, Side * 10.f, 0.f), Rr * 0.7f, Rr * 0.7f, RopeCol, 4);
				}
			}
			// Pardunen nach achtern
			if (Brk > 0.70f) Rg.Tube(FVector(Mi.X - 0.07f * L, ChanY, Rail - 30.f), MastPt(0.70f), Rr * 0.8f, Rr * 0.8f, RopeCol, 4);
			if (Brk > 0.95f) Rg.Tube(FVector(Mi.X - 0.09f * L, ChanY, Rail - 30.f), MastPt(0.95f), Rr * 0.7f, Rr * 0.7f, RopeCol, 4);
		}

		// Stage nach vorn
		const FVector Top = MastPt(TopFrac), TopMast = MastPt(0.70f), Head = MastPt(0.96f);
		if (m == 0)
		{
			if (Brk > TopFrac) Rg.Tube(Top, BowspritRoot + (BowspritTip - BowspritRoot) * 0.35f, Rr * 1.6f, Rr * 1.6f, RopeCol, 5);
			if (Brk > 0.70f) Rg.Tube(TopMast, BowspritRoot + (BowspritTip - BowspritRoot) * 0.7f, Rr, Rr, RopeCol, 4);
			if (Brk > 0.96f) Rg.Tube(Head, BowspritTip, Rr * 0.8f, Rr * 0.8f, RopeCol, 4);
		}
		else
		{
			const FMastInfo& Fwd = MastList[m - 1];
			const float FBase = DeckZ - 40.f;
			if (Brk > TopFrac) Rg.Tube(Top, FVector(Fwd.X, 0.f, FBase + 0.12f * Fwd.Height), Rr * 1.4f, Rr * 1.4f, RopeCol, 5);
			if (Brk > 0.70f && Fwd.BrokenAt > 0.40f) Rg.Tube(TopMast, FVector(Fwd.X, 0.f, FBase + 0.40f * Fwd.Height), Rr, Rr, RopeCol, 4);
			if (Brk > 0.96f && Fwd.BrokenAt > 0.70f) Rg.Tube(Head, FVector(Fwd.X, 0.f, FBase + 0.70f * Fwd.Height), Rr * 0.8f, Rr * 0.8f, RopeCol, 4);
		}
	}

	// (Tauwerk kommt unten ins schattenlose Mesh; der Abschnitt bleibt leer, damit die Nummern der anderen gleich bleiben)

	// Tauwerk ohne Schattenwurf: das dichte Netz aus Wanten und Webeleinen machte die Schatten auf den Segeln streifig.
	// Nachtrag nach weiteren Tests mit -AntilliaShadowTest (4 = ohne Masten, 7 = ohne Rahen): die breiten, geschwungenen
	// dunklen Baender auf den Rahsegeln sind die Schatten der Masten auf dem gewoelbten Tuch (tiefe Sonne von achtern),
	// durch das Tuch (Two Sided Foliage) auch von vorn sichtbar. Das ist richtig und bleibt. Offen: ihr gestrichelter Rand.
	if (!LadderMesh)
	{
		LadderMesh = NewObject<UProceduralMeshComponent>(GetOwner() ? (UObject*)GetOwner() : (UObject*)this, TEXT("Wanten"));
		LadderMesh->SetupAttachment(this);
		LadderMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		LadderMesh->SetCastShadow(false);
		if (GetWorld()) LadderMesh->RegisterComponent();
	}
	Ld.Commit(LadderMesh, 0, WoodMaterial);
	Rg.Commit(LadderMesh, 1, WoodMaterial);
}

// ---------------------------------------------------------------------------------------------
// Segel: gleiche Eckpunktzahl fuer gesetzt und aufgegeit, damit nur aktualisiert werden muss
// ---------------------------------------------------------------------------------------------

void UAntilliaShipGenerator::BuildSailGeometry(bool bCreate)
{
	FBuf Sl;
	FBuf Yd; // Rahen, Gaffeln, Baeume (drehen mit)
	const int32 NU = 10, NV = 8;
	const float HMain = 3.4f * B;
	const FLinearColor SailBase = WithRough(P.Paint.Sail, 0.92f);
	const float Fill = FMath::Clamp(CurFill, -0.4f, 1.f);
	// Killen: steht das Tuch fast ohne Wind (Fill nahe 0), schlagen Liek und Achterliek in laufenden Wellen
	const float LuffK = CurSet > 0.05f ? 1.f - FMath::Clamp(FMath::Abs(CurFill) / 0.22f, 0.f, 1.f) : 0.f;
	const float TNow = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	auto Flutter = [&](float Tu01, float Tv, float Size) -> float
	{
		if (LuffK <= 0.f) return 0.f;
		const float Edge = 0.35f + 0.65f * FMath::Abs(Tu01 * 2.f - 1.f);
		return LuffK * 0.035f * Size * Edge * FMath::Sin(Tv * PI * 0.95f) * (FMath::Sin(TNow * 9.f - Tu01 * 7.f + Tv * 3.f) + 0.45f * FMath::Sin(TNow * 15.f + Tu01 * 11.f));
	};

	// Welche Segel bei welcher Segelstellung stehen
	// SetAmount 0: nichts, ~0.65: Marssegel, Bramsegel, Kluever, Besan; 1: alles
	auto Reveal = [this](int32 Tier, bool bForeAft) -> float {
		if (CurSet <= 0.05f) return 0.f;
		if (bForeAft) return 1.f;
		if (Tier == 0) return CurSet >= 0.9f ? 1.f : 0.f;   // Untersegel nur bei vollen Segeln
		return 1.f;
	};

	// UV: U kachelt je Tuchbahn (ca. 61 cm breit, Textur T_SailCloth), V laeuft von V0 (oben) bis V1 (unten):
	// Rahsegel 0..1 (Reffbaender oben), Gaffelsegel 1..0 (Reffbaender am Baum), Vorsegel 0.35..1 (ohne Reffbaender)
	auto Emit = [&](const TArray<FVector>& SetGrid, const TArray<FVector>& FurlGrid, float R, float WidthCm, float V0, float V1)
	{
		const int32 Base = Sl.V.Num();
		const float Panels = FMath::Max(1.f, FMath::RoundToFloat(WidthCm / 61.f));
		for (int32 i = 0; i < SetGrid.Num(); ++i)
		{
			const int32 Col = i % (NU + 1);
			Sl.Add(FMath::Lerp(FurlGrid[i], SetGrid[i], R), SailBase,
				FVector2D((float)Col / NU * Panels, FMath::Lerp(V0, V1, (float)(i / (NU + 1)) / NV)));
		}
		for (int32 v = 0; v < NV; ++v)
			for (int32 u = 0; u < NU; ++u)
			{
				const int32 A = Base + v * (NU + 1) + u;
				Sl.Quad(A, A + 1, A + NU + 2, A + NU + 1);
			}
	};

	for (int32 m = 0; m < MastList.Num(); ++m)
	{
		const FMastInfo& Mi = MastList[m];
		const float H = Mi.Height;
		const float Base = DeckZ - 40.f;
		const float Sc = H / HMain;

		// Rahsegel
		for (int32 y = 0; y < Mi.YardZ.Num(); ++y)
		{
			if (Mi.YardZ[y] >= Mi.BrokenAt) continue; // Rah ist mit dem Mast ueber Bord
			const float TopZ = Base + Mi.YardZ[y] * H;
			const float TopHalf = Mi.YardHalf[y] * B * Sc * 0.96f;
			const float BotZ = y == 0 ? Base + 0.09f * H : Base + Mi.YardZ[y - 1] * H + 25.f;
			const float BotHalf = y == 0 ? TopHalf * 1.05f : Mi.YardHalf[y - 1] * B * Sc * 0.95f;
			const float Height = TopZ - BotZ;
			TArray<FVector> SetG, FurlG;
			for (int32 v = 0; v <= NV; ++v)
			{
				const float Tv = (float)v / NV; // 0 oben .. 1 unten
				for (int32 u = 0; u <= NU; ++u)
				{
					const float Tu = (float)u / NU * 2.f - 1.f;
					const float Half = FMath::Lerp(TopHalf, BotHalf, Tv);
					// Bauch: ca. 14 % der Breite tief, oben an der Rah fest, Schothoerner unten fest
					const float Belly = Fill * 0.14f * (TopHalf + BotHalf) * (1.f - Tu * Tu) * FMath::Sin(Tv * PI * 0.75f);
					const float Roach = Tv * Tv * Tv * 0.07f * Height * (1.f - Tu * Tu); // Unterliek nach oben geschnitten
					FVector Lp(Belly, Tu * Half * (1.f - 0.04f * FMath::Sin(Tv * PI)), -Tv * Height + Roach);
					// beschlagen: Tuch als Wulst oben auf der Rah aufgetucht, in der Mitte (Bucht) dicker, zu den Nocken duenner
					const float RfMax = FMath::Clamp(0.03f * Height, 12.f, 40.f);
					const float Rf = RfMax * (0.4f + 0.6f * (1.f - Tu * Tu)) * (1.f + 0.06f * FMath::Sin(Tu * 23.f));
					const float ThF = -PI * 0.5f + Tv * 2.f * PI * 0.92f;
					const float YardDx = Mi.Radius * 1.3f - 0.032f * B * 1.3f;
					const float RyR = FMath::Max(Mi.Radius * 0.45f, 3.f) * (1.f - 0.45f * FMath::Abs(Tu));
					FVector Lf(YardDx + 4.f + FMath::Cos(ThF) * Rf * 0.9f, Tu * TopHalf * 0.9f, RyR + Rf * 0.85f + FMath::Sin(ThF) * Rf);
					const FRotator Rot(0.f, CurBrace, 0.f);
					const FVector Pivot(Mi.X + 0.032f * B * 1.3f, 0.f, TopZ);
					SetG.Add(Pivot + Rot.RotateVector(Lp));
					FurlG.Add(Pivot + Rot.RotateVector(Lf));
				}
			}
			Emit(SetG, FurlG, Reveal(y, false), TopHalf + BotHalf, 0.f, 1.f);

			// Rah, mitgebrasst
			{
				const FRotator YRot(0.f, CurBrace, 0.f);
				const FVector YPivot(Mi.X, 0.f, TopZ);
				const float Off = Mi.Radius * 1.3f;
				const float YHalf = Mi.YardHalf[y] * B * Sc;
				const float Rr0 = FMath::Max(Mi.Radius * 0.45f, 3.f), Rr1 = FMath::Max(Mi.Radius * 0.25f, 2.f);
				Yd.Tube(YPivot + YRot.RotateVector(FVector(Off, -YHalf, 0.f)), YPivot + YRot.RotateVector(FVector(Off, 0.f, 0.f)), Rr1, Rr0, SparCol, 6);
				Yd.Tube(YPivot + YRot.RotateVector(FVector(Off, 0.f, 0.f)), YPivot + YRot.RotateVector(FVector(Off, YHalf, 0.f)), Rr0, Rr1, SparCol, 6);
			}
			// Fusspferde: unter der Rah durchhaengende Taue von der Nock bis zur Mitte, mit Steigbuegeln
			{
				const FRotator YRot(0.f, CurBrace, 0.f);
				const FVector YPivot(Mi.X, 0.f, TopZ);
				const float Off = Mi.Radius * 1.3f + 8.f;
				const float YHalf = Mi.YardHalf[y] * B * Sc;
				const float Sag = FMath::Clamp(0.09f * YHalf, 35.f, 95.f);
				for (float S : { -1.f, 1.f })
				{
					FVector Prev = YPivot + YRot.RotateVector(FVector(Off, S * YHalf * 0.96f, -6.f));
					const int32 NF = 8;
					for (int32 k = 1; k <= NF; ++k)
					{
						const float T = (float)k / NF;
						const float Yy = S * YHalf * 0.96f * (1.f - T) + S * 15.f * T;
						const FVector Pt = YPivot + YRot.RotateVector(FVector(Off + 10.f * FMath::Sin(T * PI), Yy, -6.f - Sag * FMath::Sin(T * PI)));
						Yd.Tube(Prev, Pt, 1.4f, 1.4f, RopeCol, 4);
						if (k % 2 == 0 && k < NF)
						{
							const FVector Ya = YPivot + YRot.RotateVector(FVector(Mi.Radius * 1.3f, Yy, 0.f));
							Yd.Tube(Ya, Pt, 1.f, 1.f, RopeCol, 3);
						}
						Prev = Pt;
					}
				}
			}
		}

		// Gaffelsegel (Besan / Schonersegel)
		if (Mi.bSpanker && Mi.BrokenAt > (Mi.bSquare ? 0.40f : 0.62f))
		{
			const float Boom = (Mi.bSquare ? 0.30f : 0.42f) * H;
			const float Z0 = Base + 0.12f * H + 15.f;
			const float Z1 = Base + (Mi.bSquare ? 0.40f : 0.62f) * H;
			const FVector Tack(Mi.X - 20.f, 0.f, Z0), Throat(Mi.X - 20.f, 0.f, Z1);
			const FVector Clew(Mi.X - Boom, 0.f, Z0 + 10.f), Peak(Mi.X - Boom * 0.75f, 0.f, Z1 + Boom * 0.38f);
			const float SwingDeg = FMath::Clamp(-CurBrace * 1.6f, -60.f, 60.f); // Baum nach Lee
			const FRotator Rot(0.f, SwingDeg, 0.f);
			const FVector Pivot(Mi.X, 0.f, 0.f);
			TArray<FVector> SetG, FurlG;
			for (int32 v = 0; v <= NV; ++v)
			{
				const float Tv = (float)v / NV; // 0 Gaffel .. 1 Baum
				for (int32 u = 0; u <= NU; ++u)
				{
					const float Tu = (float)u / NU; // 0 Mast .. 1 Achterliek
					const FVector Upper = FMath::Lerp(Throat, Peak, Tu);
					const FVector Lower = FMath::Lerp(Tack, Clew, Tu);
					FVector Pt = FMath::Lerp(Upper, Lower, Tv);
					const float Belly = -FMath::Sign(SwingDeg + 0.01f) * Fill * 0.08f * Boom * FMath::Sin(Tu * PI) * FMath::Sin(Tv * PI);
					Pt.Y += Belly + Flutter(Tu, Tv, Boom);
					SetG.Add(Pivot + Rot.RotateVector(Pt - Pivot));
					FVector Fp = FMath::Lerp(Tack, Clew, Tu) + FVector(0.f, 8.f * FMath::Sin(Tu * 13.f), 18.f + Tv * 10.f);
					FurlG.Add(Pivot + Rot.RotateVector(Fp - Pivot));
				}
			}
			Emit(SetG, FurlG, Reveal(0, true), Boom, 1.f, 0.f);

			// Baum und Gaffel schwenken mit
			const float Rb = FMath::Max(Mi.Radius * 0.4f, 3.f);
			Yd.Tube(Pivot + Rot.RotateVector(Tack - Pivot), Pivot + Rot.RotateVector(Clew - Pivot), Rb, Rb * 0.75f, SparCol, 6);
			Yd.Tube(Pivot + Rot.RotateVector(Throat - Pivot), Pivot + Rot.RotateVector(Peak - Pivot), Rb * 0.9f, Rb * 0.6f, SparCol, 6);
		}
	}

	// Vorsegel (Kluever) am Fockmast
	if (MastList.Num() > 0)
	{
		const FMastInfo& Fm = MastList[0];
		const float Base = DeckZ - 40.f;
		const int32 NJ = MastList.Num() >= 3 ? 2 : 1;
		for (int32 j = 0; j < NJ; ++j)
		{
			if (Fm.BrokenAt <= (j == 0 ? 0.70f : 0.42f)) continue;
			const FVector Head(Fm.X, 0.f, Base + (j == 0 ? 0.70f : 0.42f) * Fm.Height);
			const FVector Tack = BowspritRoot + (BowspritTip - BowspritRoot) * (j == 0 ? 0.95f : 0.62f);
			const FVector Clew = FMath::Lerp(Tack, FVector(Fm.X + 0.1f * L, 0.f, DeckZ + 120.f), 0.55f);
			const float Side = FMath::Sign(CurBrace + 0.01f); // Bauch nach Lee
			TArray<FVector> SetG, FurlG;
			for (int32 v = 0; v <= NV; ++v)
			{
				const float Tv = (float)v / NV;
				for (int32 u = 0; u <= NU; ++u)
				{
					const float Tu = (float)u / NU;
					// Dreieck: Kopf oben, Unterliek zwischen Hals und Schothorn
					const FVector Foot = FMath::Lerp(Tack, Clew, Tu);
					FVector Pt = FMath::Lerp(Head, Foot, Tv);
					Pt.Y += Side * Fill * 0.05f * (Head - Tack).Size() * FMath::Sin(Tu * PI) * FMath::Sin(Tv * PI);
					Pt.Y += Flutter(Tu, Tv, (Clew - Tack).Size());
					SetG.Add(Pt);
					FurlG.Add(FMath::Lerp(Tack, Head, 0.04f * Tv) + FVector(0.f, 0.f, 8.f * Tu));
				}
			}
			Emit(SetG, FurlG, Reveal(1, true), (Clew - Tack).Size(), 0.35f, 1.f);
		}
	}

	TArray<FVector> N;
	TArray<FProcMeshTangent> Tan;
	AntilliaCalcTangents(Sl.V, Sl.T, Sl.UV, N, Tan);
	if (bCreate || Sl.V.Num() != SailVertexCount || Yd.V.Num() != YardVertexCount)
	{
		CreateMeshSection_LinearColor(SecSails, Sl.V, Sl.T, N, Sl.UV, Sl.C, Tan, false);
		if (SailMaterial) SetMaterial(SecSails, SailMaterial);
		SailVertexCount = Sl.V.Num();
		YardVertexCount = Yd.V.Num();
		Yd.Commit(this, SecYards, WoodMaterial);
	}
	else
	{
		UpdateMeshSection_LinearColor(SecSails, Sl.V, N, Sl.UV, Sl.C, Tan);
		TArray<FVector> YN;
		TArray<FProcMeshTangent> YTan;
		AntilliaCalcTangents(Yd.V, Yd.T, Yd.UV, YN, YTan);
		UpdateMeshSection_LinearColor(SecYards, Yd.V, YN, Yd.UV, Yd.C, YTan);
	}
}

void UAntilliaShipGenerator::UpdateSails(float BraceDeg, float Fill, float SetAmount, float WindRelDeg)
{
	if (FMath::Abs(FMath::FindDeltaAngleDegrees(CurWindRel, WindRelDeg)) > 1.f)
	{
		CurWindRel = WindRelDeg;
		BuildFlags(false);
	}
	if (MastList.Num() == 0) return;
	const float Dt = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.016f;
	const float NewBrace = FMath::FInterpTo(CurBrace, BraceDeg, Dt, 0.8f);
	const float NewFill = FMath::FInterpTo(CurFill, Fill, Dt, 1.5f);
	const float NewSet = FMath::FInterpConstantTo(CurSet, SetAmount, Dt, 0.35f);
	CurBrace = NewBrace; CurFill = NewFill; CurSet = NewSet;
	// Segel nur neu bauen, wenn sie sich gegenueber dem zuletzt gebauten Stand sichtbar geaendert haben,
	// und hoechstens ~12 Mal pro Sekunde. Vorher lief BuildSailGeometry bei jeder Boe auf allen Schiffen
	// in jedem Bild (Fill haengt vom Wind ab, FInterpTo naehert sich nur asymptotisch): im Testgefecht
	// kostete das bis ~190 ms pro Bild auf dem Spiel-Thread.
	SinceSailBuild += Dt;
	const bool bSetting = FMath::Abs(CurSet - BuiltSet) > 0.004f; // Segel setzen/bergen sieht man deutlich
	const bool bLuffing = LODLevel < 2 && CurSet > 0.05f && FMath::Abs(CurFill) < 0.22f; // killende Segel bewegen sich staendig (aus der Ferne nicht sichtbar)
	const bool bChanged = bSetting || bLuffing || FMath::Abs(CurBrace - BuiltBrace) > 0.6f || FMath::Abs(CurFill - BuiltFill) > 0.025f;
	if (bChanged && SinceSailBuild >= (bSetting ? 0.05f : 0.08f) * (LODLevel >= 2 ? 4.f : 1.f))
	{
		BuiltBrace = CurBrace; BuiltFill = CurFill; BuiltSet = CurSet;
		SinceSailBuild = 0.f;
		BuildSailGeometry(false);
	}
}

TArray<FVector> UAntilliaShipGenerator::GetGunMuzzles(int32 Side) const
{
	return Side > 0 ? MuzzlesStarboard : MuzzlesPort;
}

FVector UAntilliaShipGenerator::GetMastBase(int32 Index) const
{
	return MastList.IsValidIndex(Index) ? FVector(MastList[Index].X, 0.f, DeckZ - 40.f) : FVector::ZeroVector;
}

float UAntilliaShipGenerator::GetMastRadius(int32 Index) const
{
	return MastList.IsValidIndex(Index) ? MastList[Index].Radius : 0.f;
}

void UAntilliaShipGenerator::BreakMast(int32 Index, float Frac, FVector FallDirLocal)
{
	if (!MastList.IsValidIndex(Index)) return;
	FMastInfo& Mi = MastList[Index];
	Frac = FMath::Clamp(Frac, 0.05f, 0.98f);
	if (Frac >= Mi.BrokenAt) return; // schon tiefer gebrochen

	const float OldBreak = FMath::Min(Mi.BrokenAt, 1.f);
	const float H = Mi.Height;
	const float Base = DeckZ - 40.f;
	const FVector BreakPt(Mi.X, 0.f, Base + Frac * H);

	// --- Wrackteil: Mast oberhalb des Bruchs mit Rahen und aufgegeiten Segeln (lokal zur Bruchstelle) ---
	FBuf Wr;
	const float R = Mi.Radius;
	Wr.Tube(FVector::ZeroVector, FVector(0, 0, (OldBreak - Frac) * H), R * FMath::Lerp(1.f, 0.25f, Frac), R * 0.22f, SparCol, 8);
	// Splitterkante
	for (int32 k = 0; k < 6; ++k)
	{
		const float A = 2.f * PI * k / 6.f;
		Wr.Tube(FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * R * 0.6f, FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * R * 0.3f + FVector(0, 0, -R * 1.5f), R * 0.25f, 1.f, SparCol, 3);
	}
	const FLinearColor Furl = WithRough(P.Paint.Sail * 0.85f, 0.92f);
	for (int32 y = 0; y < Mi.YardZ.Num(); ++y)
	{
		if (Mi.YardZ[y] <= Frac || Mi.YardZ[y] >= OldBreak) continue;
		const float Z = (Mi.YardZ[y] - Frac) * H;
		const float Half = Mi.YardHalf[y] * B * Mi.Height / (3.4f * B);
		const FQuat Q = FRotator(0.f, CurBrace, 0.f).Quaternion();
		Wr.Tube(FVector(0, 0, Z) + Q.RotateVector(FVector(R, -Half, 0)), FVector(0, 0, Z) + Q.RotateVector(FVector(R, Half, 0)), R * 0.35f, R * 0.35f, SparCol, 6);
		Wr.Box(FVector(0, 0, Z - 35.f) + Q.RotateVector(FVector(R + 15.f, 0, 0)), FVector(25.f, Half * 0.9f, 30.f), Q, Furl);
	}

	Mi.BrokenAt = Frac;

	// Schiff neu aufbauen (ohne den abgebrochenen Teil)
	BuildSpars();
	BuildRigging();
	BuildSailGeometry(true);
	BuildFlags(true);

	// Wrackteil in die Welt setzen
	if (UWorld* World = GetWorld())
	{
		const FTransform BreakWorld = FTransform(BreakPt) * GetComponentTransform();
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AAntilliaWreckage* W = World->SpawnActor<AAntilliaWreckage>(AAntilliaWreckage::StaticClass(), BreakWorld, Params))
		{
			const FVector FallWorld = GetComponentTransform().TransformVectorNoScale(FallDirLocal.GetSafeNormal());
			W->Init(Wr.V, Wr.T, Wr.UV, Wr.C, WoodMaterial, (OldBreak - Frac) * H, R, FallWorld);
		}
	}
}

void UAntilliaShipGenerator::SetFlagTexture(UTexture2D* Tex)
{
	P.FlagTexture = Tex;
	if (FlagMID && Tex) FlagMID->SetTextureParameterValue(TEXT("FlagTex"), Tex);
}

void UAntilliaShipGenerator::SetPennantTexture(UTexture2D* Tex)
{
	P.PennantTexture = Tex;
	if (PennantMID && Tex) PennantMID->SetTextureParameterValue(TEXT("FlagTex"), Tex);
}

void UAntilliaShipGenerator::SetMastStump(int32 Index, float Frac)
{
	// Ohne fallendes Wrackteil: gespeicherter Stumpf beim Laden oder ein Notmast (kuerzer, mit den unteren Rahen)
	if (!MastList.IsValidIndex(Index)) return;
	MastList[Index].BrokenAt = Frac >= 1.f ? 2.f : FMath::Clamp(Frac, 0.05f, 0.98f);
	BuildSpars();
	BuildRigging();
	BuildSailGeometry(true);
	BuildFlags(true);
}

// ---------------------------------------------------------------------------------------------
// Bugwelle und Kielwasser: eigenes Mesh am Schiffsursprung (rollt und stampft nicht mit), Schaum ueber das Material
// ---------------------------------------------------------------------------------------------

void UAntilliaShipGenerator::UpdateWake(float Knots)
{
	if (!FoamMaterial || MastList.Num() == 0) return;
	AActor* Own = GetOwner();
	if (!WakeMesh && Own && Own->GetRootComponent())
	{
		WakeMesh = NewObject<UProceduralMeshComponent>(Own, TEXT("Bugwelle"));
		WakeMesh->SetupAttachment(Own->GetRootComponent());
		WakeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		WakeMesh->SetCastShadow(false);
		if (GetWorld()) WakeMesh->RegisterComponent();
	}
	if (!WakeMesh) return;
	// nur Laengs- und Querversatz uebernehmen, Hoehe auf der Wasserlinie
	if (Own && Own->GetRootComponent())
	{
		const FTransform Rel = GetComponentTransform().GetRelativeTransform(Own->GetRootComponent()->GetComponentTransform());
		WakeMesh->SetRelativeLocationAndRotation(Rel.GetLocation() + FVector(0.f, 0.f, 10.f), FRotator(0.f, Rel.Rotator().Yaw, 0.f)); // hebt und senkt sich mit der Welle am Schiff
	}
	const float Kn = FMath::Max(0.f, Knots);
	// Nah an der Kamera (Stufe 0) bewegt sich die Welle: Kaemme und Gischt alle 0,05 s neu, sonst nur bei Fahrtaenderung
	SinceWake += GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.016f;
	const bool bAnim = LODLevel == 0 && Kn > 2.f;
	if (bAnim ? SinceWake < 0.05f : FMath::Abs(Kn - BuiltWakeKn) < 0.25f) return;
	SinceWake = 0.f;
	BuiltWakeKn = Kn;
	const float TNow = bAnim && GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	if (Kn < 0.6f) { WakeMesh->ClearAllMeshSections(); return; }

	auto HB = [this](float U, float Z) { return HalfBeamAt(U, Z); };
	auto RH = [this](float U) { return RailHeightAt(U); };
	auto KD = [this](float U) { return KeelDepthAt(U); };
	float RailMax = 0.f;
	for (int32 i = 0; i <= 20; ++i) RailMax = FMath::Max(RailMax, RailHeightAt(-1.f + i * 0.1f));
	auto HP = [&](float U, float Z, float Side) { return HullPoint(this, U, Z, Side, L, RailMax, HB, RH, KD); };

	FBuf W;
	const float S = FMath::Clamp(FMath::Sqrt(Kn / 10.f), 0.f, 1.15f);
	auto Col = [](float A) { return FLinearColor(1.f, 1.f, 1.f, FMath::Clamp(A, 0.f, 1.f)); };
	auto Grid = [&](int32 NA, int32 NB, TFunctionRef<FVector(float, float)> Pos, TFunctionRef<float(float, float)> Alpha, bool bFlip)
	{
		const int32 Base = W.V.Num();
		for (int32 a = 0; a <= NA; ++a)
			for (int32 b = 0; b <= NB; ++b)
			{
				const float Ta = (float)a / NA, Tb = (float)b / NB;
				const FVector P0 = Pos(Ta, Tb);
				W.Add(P0, Col(Alpha(Ta, Tb)), FVector2D(P0.X / 400.f, P0.Y / 400.f));
			}
		for (int32 a = 0; a < NA; ++a)
			for (int32 b = 0; b < NB; ++b)
			{
				const int32 A0 = Base + a * (NB + 1) + b;
				if (bFlip) W.Quad(A0, A0 + 1, A0 + NB + 2, A0 + NB + 1);
				else W.Quad(A0, A0 + NB + 1, A0 + NB + 2, A0 + 1);
			}
	};
	const float Hb = S * (0.035f * L + 70.f);       // Hoehe der Bugwelle an der Bordwand
	const float Tan = FMath::Tan(FMath::DegreesToRadians(19.5f)); // Kelvin-Winkel der Wellenarme
	const float XBow = HP(1.f, 0.f, 1.f).X, XStern = HP(-1.f, 0.f, 1.f).X;
	for (float Side : { 1.f, -1.f })
	{
		// a) Bugwelle: an der Bordwand aufgeworfenes Wasser, vorn am hoechsten, nach achtern flacher, oben brechend
		Grid(24, 10, [&](float Ta, float Tb)
		{
			const float U = FMath::Lerp(1.f, 0.45f, Ta);
			// unregelmaessige Kaemme: zwei gegeneinander laufende Wellen entlang der Bordwand
			const float Irr = 1.f + 0.22f * FMath::Sin(Ta * 31.f + TNow * 2.3f) * FMath::Sin(Ta * 11.f - TNow * 1.1f + 0.7f * Side);
			const float Hh = Irr * Hb * FMath::Sin(FMath::Min(1.f, Ta * 3.f + 0.15f) * PI * 0.5f) * FMath::Pow(1.f - Ta, 0.8f);
			const FVector Hp = HP(U, 0.f, Side);
			const FVector Tg = HP(FMath::Min(U + 0.01f, 1.f), 0.f, Side) - HP(U - 0.01f, 0.f, Side);
			const FVector N = (FVector(-Tg.Y, Tg.X, 0.f) * Side).GetSafeNormal();
			// Profil: an der Wand hoch, Kamm kippt nach aussen
			// Profil quer zur Bordwand: an der Wand aufgestaut, Kamm bei 35 %, dann auslaufend bis zur Wasserflaeche
			const float Out = 6.f + Tb * (Hh * 3.5f + 90.f * S) * (1.f - 0.5f * Ta);
			// steiler Kamm: an der Wand aufgestaut, spitz bei 35 %, Rueckseite schnell fallend; der Kamm kippt etwas nach aussen ueber (bricht)
			const float Prof = Tb < 0.35f ? FMath::Lerp(0.65f, 1.f, FMath::Pow(FMath::Sin(Tb / 0.35f * PI * 0.5f), 3.f)) : FMath::Pow(FMath::Cos((Tb - 0.35f) / 0.65f * PI * 0.5f), 3.f);
			const float Zw = -4.f + Prof * Hh;
			// an der Bordwand in Hoehe Zw (der Bug weitet sich nach oben aus), davon nach aussen
			const FVector Hz = HP(U, FMath::Max(Zw, 0.f), Side);
			const float Curl = FMath::Exp(-FMath::Square((Tb - 0.38f) / 0.06f)) * Hh * 0.35f;
			return FVector(Hz.X, Hz.Y, 0.f) + N * (Out + Curl) + FVector(0, 0, Zw);
		}, [&](float Ta, float Tb) { const float Crest = FMath::Exp(-FMath::Square((Tb - 0.36f) / 0.1f)); return S * 1.7f * (1.f - Ta * 0.7f) * (Tb < 0.45f ? 0.55f + 0.45f * FMath::Max(Crest, 1.f - Tb / 0.15f) : 0.6f * FMath::Square(1.f - (Tb - 0.45f) / 0.55f)); }, Side < 0.f);
		// a2) Gischt am Vorsteven: aufgeworfener, nach aussen fliegender Spruehschleier, nur bei guter Fahrt
		if (Kn > 4.f)
		{
			const float Sp = FMath::Clamp((Kn - 4.f) / 6.f, 0.f, 1.f);
			Grid(10, 6, [&](float Ta, float Tb)
			{
				const float U = FMath::Lerp(0.99f, 0.82f, Ta);
				const FVector Hp = HP(U, Hb * 0.6f, Side);
				const FVector Tg = HP(FMath::Min(U + 0.01f, 1.f), 0.f, Side) - HP(U - 0.01f, 0.f, Side);
				const FVector N = (FVector(-Tg.Y, Tg.X, 0.f) * Side).GetSafeNormal();
				const float Fly = Tb * (Hb * 1.6f + 60.f) * Sp * (1.f - 0.5f * Ta);
				return Hp + N * (10.f + Fly * 1.2f) + FVector(-Fly * 0.3f, 0.f, Fly * 0.8f - Tb * Tb * Fly * 0.9f);
			}, [&](float Ta, float Tb) { return Sp * 0.9f * (1.f - Ta) * (1.f - Tb) * FMath::Min(1.f, Tb * 6.f + 0.3f); }, Side < 0.f);
		}
		// a3) Spritzer: kleine Tropfenwolken fliegen vom Vorsteven nach aussen und oben und fallen zurueck (ballistisch, zeitversetzt)
		if (Kn > 3.f && bAnim)
		{
			const float Sp = FMath::Clamp((Kn - 3.f) / 7.f, 0.f, 1.f);
			const int32 NP = FMath::RoundToInt(20.f + 50.f * Sp);
			FRandomStream Rs(Side > 0.f ? 7 : 11);
			for (int32 i = 0; i < NP; ++i)
			{
				const float U0 = Rs.FRandRange(0.78f, 0.99f), Ph0 = Rs.FRand(), Vo = Rs.FRandRange(0.6f, 1.4f), Vu = Rs.FRandRange(0.6f, 1.3f), Sz0 = Rs.FRandRange(6.f, 16.f);
				const float Ph = FMath::Frac(TNow * 1.4f * Vu + Ph0);
				const FVector Hp = HP(U0, Hb * 0.5f, Side);
				const FVector Tg = HP(FMath::Min(U0 + 0.01f, 1.f), 0.f, Side) - HP(U0 - 0.01f, 0.f, Side);
				const FVector N = (FVector(-Tg.Y, Tg.X, 0.f) * Side).GetSafeNormal();
				const float Reach = (Hb * 2.2f + 80.f) * Sp;
				const FVector Pc = Hp + N * (15.f + Reach * Vo * Ph) + FVector(-Reach * 0.4f * Ph, 0.f, Reach * Vu * (1.4f * Ph - 1.4f * Ph * Ph));
				const float Sz = Sz0 * (1.f + 1.5f * Ph) * (0.5f + 0.5f * S);
				const FLinearColor Ca = Col(Sp * 1.3f * (1.f - Ph) * FMath::Min(1.f, Ph * 8.f));
				// zwei gekreuzte Flaechen, damit die Tropfen aus jeder Richtung zu sehen sind
				for (int32 q = 0; q < 2; ++q)
				{
					const FVector Ax = q == 0 ? FVector(Sz, 0, 0) : FVector(0, Sz, 0), Az(0, 0, Sz);
					const int32 B0 = W.Add(Pc - Ax - Az, Ca, FVector2D(0, 0)), B1 = W.Add(Pc + Ax - Az, Ca, FVector2D(1, 0));
					const int32 B2 = W.Add(Pc + Ax + Az, Ca, FVector2D(1, 1)), B3 = W.Add(Pc - Ax + Az, Ca, FVector2D(0, 1));
					W.Quad(B0, B1, B2, B3);
				}
			}
		}
		// a4) Kamm der divergierenden Kelvin-Welle: schmales helles Band unter 19,5 Grad mit gefiederten Querkaemmen
		Grid(48, 2, [&](float Ta, float Tb)
		{
			const float X = FMath::Lerp(XBow - 0.02f * L, XStern - 1.6f * L, Ta);
			const float Ya = (XBow - X) * Tan + 0.5f * B * FMath::Min(1.f, Ta * 6.f);
			const float Wd = (0.015f * L + 25.f) * (1.f + Ta);
			return FVector(X, Side * (Ya + (Tb - 0.5f) * Wd), 6.f);
		}, [&](float Ta, float Tb) { return S * 1.3f * FMath::Pow(1.f - Ta, 1.1f) * FMath::Sin(Tb * PI) * (0.5f + 0.5f * FMath::Sin(Ta * 70.f - TNow * 1.5f)) * FMath::Min(1.f, Ta * 12.f); }, Side > 0.f);
		// b) Schaum auf dem Wasser entlang der Bordwand und die auseinanderlaufenden Wellenarme bis weit achteraus
		Grid(28, 4, [&](float Ta, float Tb)
		{
			const float X = FMath::Lerp(XBow, XStern - 1.4f * L, Ta);
			const float U = FMath::Clamp(X / (L * 0.5f), -1.f, 1.f);
			const float Yh = X > XStern ? HP(U, 0.f, 1.f).Y + 4.f : 0.f;
			const float Ya = (XBow - X) * Tan * 0.9f;
			const float Wd = S * (0.05f * B + 40.f) * (1.f + 1.5f * Ta);
			const float Yin = FMath::Max(Yh, Ya - Wd * 1.6f), Yout = FMath::Max(Yh + Wd * 0.6f, Ya + Wd);
			return FVector(X, Side * FMath::Lerp(Yin, Yout, Tb), 4.f + 3.f * (1.f - Ta));
		}, [&](float Ta, float Tb) { return S * 1.5f * FMath::Pow(1.f - Ta, 1.3f) * FMath::Sin(Tb * PI) * (Ta < 0.05f ? Ta / 0.05f : 1.f); }, Side > 0.f);
	}
	// c) Kielwasser hinter dem Heck: verwirbelter Streifen, der sich verbreitert und verblasst
	Grid(24, 6, [&](float Ta, float Tb)
	{
		const float X = FMath::Lerp(XStern + 0.08f * L, XStern - 1.8f * L, Ta);
		const float Wd = FMath::Lerp(0.35f * B, 1.3f * B, FMath::Sqrt(Ta));
		return FVector(X, FMath::Lerp(-Wd, Wd, Tb), 5.f);
	}, [&](float Ta, float Tb) { return S * 1.5f * FMath::Pow(1.f - Ta, 1.2f) * FMath::Pow(FMath::Sin(Tb * PI), 1.5f) * (Ta < 0.04f ? Ta / 0.04f : 1.f); }, true);

	W.Commit(WakeMesh, 0, FoamMaterial);
}

// ---------------------------------------------------------------------------------------------
// Detailstufen: Kleinteile ab Entfernungen ausblenden, in denen sie kleiner als ein Bildpunkt waeren
// (Abstaende auf ein 90-Grad-Sichtfeld bei 1080 Zeilen bezogen, mit 10 % Hysterese gegen Flackern)
// ---------------------------------------------------------------------------------------------

void UAntilliaShipGenerator::UpdateLOD()
{
	UWorld* World = GetWorld();
	if (!World || MastList.Num() == 0) return;
	APlayerController* PC = World->GetFirstPlayerController();
	if (!PC || !PC->PlayerCameraManager) return;
	const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
	const float FovScale = FMath::Tan(FMath::DegreesToRadians(PC->PlayerCameraManager->GetFOVAngle() * 0.5f));
	const float Dist = FVector::Dist(Cam, GetComponentLocation()) * FovScale;
	// Grenzen in cm: Decksausruestung und Webleinen (Naegel, Grating, Spaken ~3-5 cm) ab 90 m, ab 250 m werden die Segel seltener neu gebaut, ab 600 m faellt das Tauwerk weg.
	// Pforten und Geschuetze (SecDetail) bleiben: das Pfortenband praegt das Schiff auch aus der Ferne.
	static const float Limits[3] = { 9000.f, 25000.f, 60000.f };
	int32 Want = 0;
	for (int32 i = 0; i < 3; ++i)
	{
		const float Lim = Limits[i] * (i < LODLevel ? 0.9f : 1.f);
		if (Dist > Lim) Want = i + 1;
	}
	if (Want != LODLevel) UE_LOG(LogTemp, Log, TEXT("[LOD] %s: Stufe %d -> %d (%.0f m)"), *GetNameSafe(GetOwner()), LODLevel, Want, Dist / 100.f);
	LODLevel = Want;
	// Sichtbarkeit nur anfassen, wenn sie abweicht (Neubauten einzelner Teile setzen sie zurueck)
	auto Show = [this](int32 Sec, bool bVis)
	{
		if (Sec < GetNumSections() && IsMeshSectionVisible(Sec) != bVis) SetMeshSectionVisible(Sec, bVis);
	};
	Show(SecFittings, LODLevel < 1);
	if (LadderMesh)
	{
		if (LadderMesh->GetNumSections() > 0 && LadderMesh->IsMeshSectionVisible(0) != (LODLevel < 1)) LadderMesh->SetMeshSectionVisible(0, LODLevel < 1);
		if (LadderMesh->IsVisible() != (LODLevel < 3)) LadderMesh->SetVisibility(LODLevel < 3);
	}
	if (WakeMesh) WakeMesh->SetCastShadow(false);
}
