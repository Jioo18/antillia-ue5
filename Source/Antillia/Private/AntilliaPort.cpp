#include "AntilliaPort.h"
#include "AntilliaTypes.h"
#include "AntilliaWorldTerrain.h"
#include "ProceduralMeshComponent.h"
#include "KismetProceduralMeshLibrary.h"
#include "Components/TextRenderComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/DataTable.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "EngineUtils.h"

namespace
{
	struct FPortMesh
	{
		TArray<FVector> V; TArray<int32> T; TArray<FVector2D> UV; TArray<FLinearColor> C;
		int32 Add(const FVector& P, const FLinearColor& Col) { V.Add(P); C.Add(Col); UV.Add(FVector2D(P.X, P.Y) / 300.f); return V.Num() - 1; }
		void Quad(int32 A, int32 B, int32 Cc, int32 D) { T.Append({ A, B, Cc, A, Cc, D }); }
		/** Quader: Mittelpunkt unten, Halbmasse, Drehung um Z */
		void Box(const FVector& Base, const FVector& Half, float YawDeg, const FLinearColor& Col)
		{
			const FQuat Q(FVector::UpVector, FMath::DegreesToRadians(YawDeg));
			FVector Cn[8];
			for (int32 i = 0; i < 8; ++i)
			{
				const FVector L((i & 1) ? Half.X : -Half.X, (i & 2) ? Half.Y : -Half.Y, (i & 4) ? 2.f * Half.Z : 0.f);
				Cn[i] = Base + Q.RotateVector(L);
			}
			static const int32 F[6][4] = { {0,1,3,2}, {4,6,7,5}, {0,4,5,1}, {2,3,7,6}, {0,2,6,4}, {1,5,7,3} };
			for (int32 f = 0; f < 6; ++f)
			{
				const int32 a = Add(Cn[F[f][0]], Col), b = Add(Cn[F[f][1]], Col), c = Add(Cn[F[f][2]], Col), d = Add(Cn[F[f][3]], Col);
				Quad(a, b, c, d);
			}
		}
		/** Satteldach ueber einem Quader */
		void Roof(const FVector& Base, const FVector& Half, float Rise, float YawDeg, const FLinearColor& Col)
		{
			const FQuat Q(FVector::UpVector, FMath::DegreesToRadians(YawDeg));
			auto P = [&](float X, float Y, float Z) { return Base + Q.RotateVector(FVector(X, Y, Z)); };
			const float O = 40.f; // Ueberstand
			const FVector A = P(-Half.X - O, -Half.Y - O, 0), B = P(Half.X + O, -Half.Y - O, 0), Cc = P(Half.X + O, Half.Y + O, 0), D = P(-Half.X - O, Half.Y + O, 0);
			const FVector R0 = P(-Half.X - O, 0, Rise), R1 = P(Half.X + O, 0, Rise);
			int32 i0 = Add(A, Col), i1 = Add(B, Col), i2 = Add(R1, Col), i3 = Add(R0, Col); Quad(i0, i3, i2, i1);
			i0 = Add(D, Col); i1 = Add(Cc, Col); i2 = Add(R1, Col); i3 = Add(R0, Col); Quad(i0, i1, i2, i3);
			const int32 g0 = Add(A, Col), g1 = Add(D, Col), g2 = Add(R0, Col); T.Append({ g0, g2, g1 });
			const int32 h0 = Add(B, Col), h1 = Add(Cc, Col), h2 = Add(R1, Col); T.Append({ h0, h1, h2 });
		}
		void Commit(UProceduralMeshComponent* M, UMaterialInterface* Mat)
		{
			TArray<FVector> N; TArray<FProcMeshTangent> Tan;
			UKismetProceduralMeshLibrary::CalculateTangentsForMesh(V, T, UV, N, Tan);
			M->CreateMeshSection_LinearColor(0, V, T, N, UV, C, Tan, true);
			if (Mat) M->SetMaterial(0, Mat);
		}
	};

	struct FStyle { FLinearColor Wall, Wall2, Roof, Trim; };
	FStyle StyleFor(FName Nat)
	{
		// Rauheit im Alpha
		if (Nat == TEXT("ESP")) return { {0.78f,0.75f,0.66f,0.9f}, {0.70f,0.58f,0.42f,0.9f}, {0.42f,0.14f,0.07f,0.8f}, {0.6f,0.5f,0.35f,0.8f} };
		if (Nat == TEXT("FRA")) return { {0.74f,0.70f,0.58f,0.9f}, {0.62f,0.55f,0.45f,0.9f}, {0.20f,0.22f,0.25f,0.7f}, {0.5f,0.45f,0.4f,0.8f} };
		if (Nat == TEXT("NED")) return { {0.36f,0.15f,0.09f,0.9f}, {0.55f,0.50f,0.42f,0.9f}, {0.30f,0.10f,0.06f,0.8f}, {0.8f,0.78f,0.7f,0.8f} };
		if (Nat == TEXT("DAN")) return { {0.72f,0.55f,0.22f,0.9f}, {0.75f,0.70f,0.60f,0.9f}, {0.40f,0.12f,0.07f,0.8f}, {0.8f,0.78f,0.7f,0.8f} };
		if (Nat == TEXT("PIR")) return { {0.30f,0.24f,0.16f,0.95f}, {0.25f,0.20f,0.13f,0.95f}, {0.35f,0.30f,0.16f,0.95f}, {0.2f,0.16f,0.1f,0.9f} };
		// England und Standard: Holz und Ziegel, Schieferdaecher
		return { {0.60f,0.55f,0.46f,0.9f}, {0.40f,0.20f,0.12f,0.9f}, {0.16f,0.16f,0.17f,0.7f}, {0.75f,0.73f,0.66f,0.8f} };
	}
}

AAntilliaPort::AAntilliaPort()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Stadt"));
	Mesh->SetupAttachment(RootComponent);
	FlagMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Flagge"));
	FlagMesh->SetupAttachment(RootComponent);
	FlagMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Label = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Name"));
	Label->SetupAttachment(RootComponent);
	Label->SetHorizontalAlignment(EHTA_Center);
	Label->SetWorldSize(9000.f);
	Label->SetTextRenderColor(FColor(240, 225, 180));
	Label->SetRelativeLocation(FVector(0, 0, 30000.f));
}

AAntilliaWorldTerrain* AAntilliaPort::FindTerrain() const
{
	for (TActorIterator<AAntilliaWorldTerrain> It(GetWorld()); It; ++It) return *It;
	return nullptr;
}

void AAntilliaPort::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Rebuild();
}

void AAntilliaPort::Rebuild()
{
	const FPortRow* Row = PortTable && !PortId.IsNone() ? PortTable->FindRow<FPortRow>(PortId, TEXT("AntilliaPort")) : nullptr;
	AAntilliaWorldTerrain* Terrain = FindTerrain();
	if (!Row || !Terrain || !Terrain->EnsureLoaded()) return;
	PortName = Row->DisplayName;
	Nation = Row->Nation;
	Label->SetText(PortName);

	// Lage: echte Koordinaten; Ankerplatz im Wasser mit >= 8 m Tiefe, Stadt am naechsten Ufer landeinwaerts
	const FVector2D Geo = AntilliaRules::GeoToWorld(Row->Lon, Row->Lat);
	const FVector2D Water = Terrain->FindWaterNear(Geo, 800.f, 400000.f);
	// Seeseite = Richtung, in der das Wasser im Mittel am tiefsten wird. (Geo - Water) zeigte falsch herum, wenn die
	// echte Koordinate selbst im Hafenbecken liegt: Port Royal bekam so Stadt und Ankerplatz vertauscht, der Schoner stand an Land.
	FVector2D Seaward(-1, 0);
	{
		float BestDepth = -TNumericLimits<float>::Max();
		for (int32 k = 0; k < 24; ++k)
		{
			const float A = FMath::DegreesToRadians(k * 15.f);
			const FVector2D D(FMath::Cos(A), FMath::Sin(A));
			float Depth = 0.f;
			for (float R = 1000.f; R <= 60000.f; R += 1000.f) Depth += FMath::Clamp(Terrain->SeaLevel - Terrain->GetHeightAt(Water + D * R), -3000.f, 3000.f);
			if (Depth > BestDepth) { BestDepth = Depth; Seaward = D; }
		}
	}
	const FVector2D Inland = -Seaward;
	FVector2D Shore = Water;
	for (int32 i = 0; i < 400; ++i)
	{
		if (Terrain->GetHeightAt(Shore) > Terrain->SeaLevel + 150.f) break;
		Shore += Inland * 500.f;
	}
	const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Inland.Y, Inland.X));
	SetActorLocation(FVector(Shore.X, Shore.Y, Terrain->SeaLevel));
	SetActorRotation(FRotator(0.f, Yaw, 0.f));
	// Ankerplatz 300 m vor der 8-m-Linie; falls dort doch Flaches liegt, das naechste tiefe Wasser
	FVector2D Anch = Water + Seaward * 30000.f;
	if (Terrain->GetHeightAt(Anch) > Terrain->SeaLevel - 800.f) Anch = Terrain->FindWaterNear(Anch, 800.f, 100000.f);
	Anchorage = FVector(Anch.X, Anch.Y, Terrain->SeaLevel);

	const FStyle St = StyleFor(Nation);
	const FLinearColor WoodCol(0.22f, 0.15f, 0.09f, 0.9f), StoneCol(0.48f, 0.45f, 0.38f, 0.95f), IronCol(0.03f, 0.03f, 0.03f, 0.5f);
	FPortMesh Pm;
	const FTransform Xf = GetActorTransform();
	auto LandZ = [&](const FVector& Local) -> float
	{
		const FVector Wp = Xf.TransformPosition(Local);
		return Terrain->GetHeightAt(FVector2D(Wp.X, Wp.Y)) - Terrain->SeaLevel;
	};
	auto GroundZ = [&](const FVector& Local) -> float
	{
		const FVector Wp = Xf.TransformPosition(Local);
		return FMath::Max(Terrain->GetHeightAt(FVector2D(Wp.X, Wp.Y)), Terrain->SeaLevel + 30.f) - Terrain->SeaLevel;
	};
	FRandomStream Rng(GetTypeHash(PortId));
	const float Size = FMath::Clamp(0.6f + Row->Shipyard / 10.f, 0.6f, 1.8f); // groessere Werft = groessere Stadt

	// Pier und Kai
	Pm.Box(FVector(-9000.f, 0.f, 40.f), FVector(9000.f, 450.f, 40.f), 0.f, WoodCol);
	for (int32 k = 0; k < 12; ++k) Pm.Box(FVector(-1500.f * k, 380.f, -300.f), FVector(40.f, 40.f, 190.f), 0.f, WoodCol);
	Pm.Box(FVector(600.f, 0.f, 0.f), FVector(600.f, 9000.f * Size, 120.f), 0.f, StoneCol);

	// Fort an der Hafeneinfahrt: Quadrat mit Bastionen, Kanonen zur See
	{
		const float R = 3500.f * FMath::Sqrt(Size);
		// Fort ganz auf festem Grund: landeinwaerts schieben, bis die ganze Grundflaeche ueber Wasser liegt
		FVector Fc(2500.f, 9000.f * Size + 4000.f, 0.f);
		for (int32 i = 0; i < 30; ++i)
		{
			float MinZ = LandZ(Fc);
			for (int32 c = 0; c < 4; ++c) MinZ = FMath::Min(MinZ, LandZ(Fc + FQuat(FVector::UpVector, FMath::DegreesToRadians(45.f + 90.f * c)).RotateVector(FVector(R * 1.5f, 0, 0))));
			if (MinZ > 80.f) break;
			Fc.X += 1000.f;
		}
		const float Fz = GroundZ(Fc);
		// Hof mit Boden, damit im Inneren kein Wasser zu sehen ist
		Pm.Box(Fc + FVector(0, 0, Fz - 300.f), FVector(R, R, 330.f), 0.f, StoneCol);
		for (int32 s = 0; s < 4; ++s)
		{
			const float A = s * 90.f;
			const FVector Dir = FQuat(FVector::UpVector, FMath::DegreesToRadians(A)).RotateVector(FVector(R, 0, 0));
			Pm.Box(Fc + Dir + FVector(0, 0, Fz), FVector(150.f, R, 350.f), A, StoneCol);
			const FVector Corner = Fc + FQuat(FVector::UpVector, FMath::DegreesToRadians(A + 45.f)).RotateVector(FVector(R * 1.45f, 0, 0));
			Pm.Box(Corner + FVector(0, 0, Fz), FVector(700.f, 700.f, 380.f), A + 45.f, StoneCol);
			// Kanonen auf der Seeseite
			if (s == 2)
			{
				for (int32 g = -3; g <= 3; ++g)
				{
					const FVector Gp = Fc + FVector(-R - 200.f, g * R / 4.f, Fz + 700.f);
					Pm.Box(Gp, FVector(160.f, 18.f, 18.f), 0.f, IronCol);
				}
			}
		}
		Pm.Box(Fc + FVector(0, 0, Fz), FVector(900.f, 1300.f, 500.f), 0.f, St.Wall2); // Kommandantur
		Pm.Roof(Fc + FVector(0, 0, Fz + 1000.f), FVector(900.f, 1300.f, 0.f), 500.f, 0.f, St.Roof);
		// Flaggenmast
		Pm.Box(Fc + FVector(0, -2200.f, Fz), FVector(25.f, 25.f, 1600.f), 0.f, WoodCol);
		const FVector Top = Fc + FVector(0, -2200.f, Fz + 3100.f);
		// Flagge (Textur der Nation, weht ueber M_Flag)
		TArray<FVector> Fv = { Top, Top + FVector(0, -1600.f, 0), Top + FVector(0, -1600.f, -1000.f), Top + FVector(0, 0, -1000.f) };
		TArray<int32> Ft = { 0, 1, 2, 0, 2, 3, 0, 2, 1, 0, 3, 2 };
		TArray<FVector2D> Fuv = { {0, 0}, {1, 0}, {1, 1}, {0, 1} };
		TArray<FVector> Fn = { FVector(1, 0, 0), FVector(1, 0, 0), FVector(1, 0, 0), FVector(1, 0, 0) };
		FlagMesh->CreateMeshSection_LinearColor(0, Fv, Ft, Fn, Fuv, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
		if (UMaterialInterface* FlagMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Flag.M_Flag")))
		{
			UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(FlagMat, this);
			const FString Fname = Nation.ToString();
			if (UTexture2D* Tex = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Textures/Flags/T_Flag_%s.T_Flag_%s"), *Fname, *Fname))) Mid->SetTextureParameterValue(TEXT("FlagTex"), Tex);
			FlagMesh->SetMaterial(0, Mid);
		}
	}

	// Lagerhaeuser am Kai
	for (int32 k = -2; k <= 2; ++k)
	{
		const FVector P(1900.f, k * 3200.f * Size, 0.f);
		const FVector Hh(700.f, 1300.f, 350.f);
		if (LandZ(P) < 60.f) continue; // Kai liegt hier im Wasser
		const float Z = GroundZ(P);
		Pm.Box(P + FVector(0, 0, Z), Hh, 0.f, St.Wall2);
		Pm.Roof(P + FVector(0, 0, Z + Hh.Z * 2.f), Hh, 450.f, 0.f, St.Roof);
	}

	// Kirche
	{
		const FVector P(7000.f * Size, -1500.f, 0.f);
		const float Z = GroundZ(P);
		Pm.Box(P + FVector(0, 0, Z), FVector(1600.f, 650.f, 550.f), 0.f, St.Wall);
		Pm.Roof(P + FVector(0, 0, Z + 1100.f), FVector(1600.f, 650.f, 0.f), 650.f, 0.f, St.Roof);
		Pm.Box(P + FVector(-1900.f, 0, Z), FVector(380.f, 380.f, 1300.f), 0.f, St.Wall);
		Pm.Roof(P + FVector(-1900.f, 0, Z + 2600.f), FVector(380.f, 380.f, 0.f), 700.f, 0.f, St.Roof);
	}

	// Wohnhaeuser in Strassenzuegen, die dem Hang folgen
	const int32 Houses = FMath::RoundToInt(30 * Size * Size);
	for (int32 h = 0; h < Houses; ++h)
	{
		const float Row2 = Rng.FRandRange(3500.f, 14000.f * Size);
		const float Col2 = Rng.FRandRange(-9000.f, 9000.f) * Size;
		const FVector P(FMath::GridSnap(Row2, 1400.f), FMath::GridSnap(Col2, 1100.f) + Rng.FRandRange(-150.f, 150.f), 0.f);
		const float Z = GroundZ(P);
		if (Z > 3000.f) continue; // zu steil oder auf dem Berg
		if (LandZ(P) < 60.f) continue; // nicht ins Wasser bauen
		const FVector Hh(Rng.FRandRange(380.f, 600.f), Rng.FRandRange(420.f, 750.f), Rng.FRandRange(260.f, 420.f));
		const FLinearColor Wc = Rng.FRand() < 0.6f ? St.Wall : St.Wall2;
		Pm.Box(P + FVector(0, 0, Z - 100.f), Hh + FVector(0, 0, 50.f), 0.f, Wc);
		Pm.Roof(P + FVector(0, 0, Z + Hh.Z * 2.f), Hh, Rng.FRandRange(250.f, 420.f), 0.f, St.Roof);
	}

	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_ShipWood.M_ShipWood"));
	Mesh->ClearAllMeshSections();
	Pm.Commit(Mesh, Mat);
}

void AAntilliaPort::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Schild zur Kamera drehen
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (PC->PlayerCameraManager)
		{
			const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
			const FVector To = Cam - Label->GetComponentLocation();
			Label->SetWorldRotation(FRotator(0.f, To.Rotation().Yaw, 0.f));
			// Nah dran ausblenden, aus der Ferne gross genug
			// und nicht quer ueber die Insel: auf See nur Haefen bis 30 km, aus grosser Hoehe alle
			const float D = To.Size();
			Label->SetVisibility(D > 40000.f && (D < 3000000.f || Cam.Z > 2000000.f));
		}
	}
}

void AAntilliaPort::BeginPlay()
{
	Super::BeginPlay();
	// Die Netze werden nicht mit der Karte gespeichert: im Spiel neu bauen
	if (Mesh->GetNumSections() == 0) Rebuild();
}
