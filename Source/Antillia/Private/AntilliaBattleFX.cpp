#include "AntilliaBattleFX.h"
#include "AntilliaAudio.h"
#include "AntilliaWindSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

namespace
{
	constexpr int32 NumFlashLights = 10;
	// Das Kugel-Mesh der Engine hat 100 cm Durchmesser, der Wuerfel 100 cm Kantenlaenge
	constexpr float MeshSize = 100.f;
}

UAntilliaBattleFX::FPart& UAntilliaBattleFX::Add(EKind Kind)
{
	if (Kind == EKind::Smoke && Parts.Num() >= MaxPuffs)
	{
		// aeltesten Rauch ersetzen
		int32 Oldest = 0;
		float Best = -1.f;
		for (int32 i = 0; i < Parts.Num(); ++i)
		{
			if (Parts[i].Kind == EKind::Smoke && Parts[i].Age / Parts[i].Life > Best) { Best = Parts[i].Age / Parts[i].Life; Oldest = i; }
		}
		Parts.RemoveAtSwap(Oldest);
	}
	FPart& P = Parts.AddDefaulted_GetRef();
	P.Kind = Kind;
	if (Kind == EKind::Smoke) bNewSmoke = true;
	return P;
}

bool UAntilliaBattleFX::EnsureRender()
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld()) return false;
	if (RenderActor) return true;

	FActorSpawnParameters Sp;
	Sp.ObjectFlags |= RF_Transient;
	RenderActor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Sp);
	if (!RenderActor) return false;
	USceneComponent* Root = NewObject<USceneComponent>(RenderActor, TEXT("Root"));
	RenderActor->SetRootComponent(Root);
	Root->RegisterComponent();

	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	auto Make = [this, Root](const TCHAR* Name, UStaticMesh* Mesh, const TCHAR* MatPath, int32 CustomFloats, bool bShadow)
	{
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(RenderActor, Name);
		C->SetStaticMesh(Mesh);
		if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, MatPath)) C->SetMaterial(0, M);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false); // sonst Navigations-Updates bei jeder Instanzaenderung
		C->SetCastShadow(bShadow);
		C->NumCustomDataFloats = CustomFloats;
		C->SetupAttachment(Root);
		C->RegisterComponent();
		return C;
	};
	SmokeMesh = Make(TEXT("Pulverdampf"), Sphere, TEXT("/Game/Materials/M_Smoke.M_Smoke"), 3, true);
	FlashMesh = Make(TEXT("Muendungsfeuer"), Sphere, TEXT("/Game/Materials/M_MuzzleFlash.M_MuzzleFlash"), 1, false);
	SprayMesh = Make(TEXT("Gischt"), Sphere, TEXT("/Game/Materials/M_Spray.M_Spray"), 1, true);
	SplinterMesh = Make(TEXT("Splitter"), Cube, TEXT("/Game/Materials/M_Splinter.M_Splinter"), 0, true);

	for (int32 i = 0; i < NumFlashLights; ++i)
	{
		UPointLightComponent* L = NewObject<UPointLightComponent>(RenderActor);
		L->SetupAttachment(Root);
		L->SetMobility(EComponentMobility::Movable);
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetIntensity(0.f);
		L->SetLightColor(FLinearColor(1.f, 0.55f, 0.2f));
		L->SetCastShadows(false);
		L->SetAttenuationRadius(5000.f);
		L->SetVisibility(false);
		L->RegisterComponent();
		FFlashLight F;
		F.Light = L;
		Lights.Add(F);
	}
	return true;
}

void UAntilliaBattleFX::Flash(const FVector& Location, float Intensity, float Radius, float Life)
{
	if (Lights.Num() == 0) return;
	FFlashLight& F = Lights[NextLight];
	NextLight = (NextLight + 1) % Lights.Num();
	F.Age = 0.f;
	F.Life = Life;
	F.Peak = Intensity;
	F.Light->SetWorldLocation(Location);
	F.Light->SetAttenuationRadius(Radius);
	F.Light->SetIntensity(Intensity);
	F.Light->SetVisibility(true);
}

void UAntilliaBattleFX::AddMuzzle(const FVector& Muzzle, const FVector& Dir, float Pounds, const FVector& ShipVelocity)
{
	if (UAntilliaAudio* Au = GetWorld()->GetSubsystem<UAntilliaAudio>()) Au->PlayCannon(Muzzle, Pounds);
	if (!EnsureRender()) return;
	// Ladung ~ 1/3 des Kugelgewichts Schwarzpulver: grosse Kaliber machen riesige Wolken
	const float Size = FMath::Pow(FMath::Max(Pounds, 3.f) / 24.f, 0.4f);

	// Flamme: langgezogen in Schussrichtung, ~0.1 s
	{
		FPart& F = Add(EKind::Flash);
		F.Pos = Muzzle + Dir * 180.f * Size;
		F.Rot = FRotationMatrix::MakeFromX(Dir).ToQuat();
		F.Scale0 = FVector(420.f, 140.f, 140.f) * Size;
		F.Scale1 = F.Scale0 * 1.4f;
		F.Life = FMath::FRandRange(0.08f, 0.14f);
		F.Glow = 1.f;
		F.Drag = 0.f;
	}
	Flash(Muzzle + Dir * 150.f, 60000.f * Size, 4500.f * Size, 0.16f);

	// Dampf: mehrere Ballen, die aus dem Rohr schiessen, schnell abbremsen, aufquellen und mit dem Wind treiben
	const int32 N = 4;
	for (int32 i = 0; i < N; ++i)
	{
		FPart& S = Add(EKind::Smoke);
		const float T = (i + FMath::FRand()) / N;
		S.Pos = Muzzle + Dir * (100.f + T * 500.f) * Size + FMath::VRand() * 60.f;
		S.Vel = ShipVelocity * 0.3f + Dir * FMath::Lerp(2600.f, 700.f, T) * Size + FMath::VRand() * 150.f;
		const float R0 = FMath::FRandRange(180.f, 320.f) * Size;
		S.Scale0 = FVector(R0);
		S.Scale1 = FVector(FMath::FRandRange(2200.f, 3400.f) * Size); // groesser: Breitseiten-Rauch stand bis in die Marsen (vorher flache Baenke ueber dem Wasser)
		S.Life = FMath::FRandRange(55.f, 85.f);
		S.Opacity = FMath::FRandRange(0.55f, 0.75f);
		S.Glow = i == 0 ? 0.6f : 0.25f;
		S.Dark = FMath::FRandRange(0.f, 0.04f); // Schwarzpulverdampf ist fast weiss
		S.Drag = 2.2f;
		S.Rise = FMath::FRandRange(25.f, 60.f);
		S.WindFollow = FMath::FRandRange(0.6f, 0.9f);
		S.Rot = FQuat(FVector::UpVector, FMath::FRandRange(0.f, 2.f * PI));
	}
}

void UAntilliaBattleFX::AddMusket(const FVector& Muzzle, const FVector& Dir, bool bSwivel)
{
	if (UAntilliaAudio* Au = GetWorld()->GetSubsystem<UAntilliaAudio>()) Au->PlayMusket(Muzzle, bSwivel);
	if (!EnsureRender()) return;
	// Muskete: etwa 10 g Pulver, Drehbasse (1 Pfuender) gut das Zehnfache. Kurzer Blitz, ein bis zwei Woelkchen,
	// die schnell aufquellen und mit dem Wind ueber das Deck ziehen. Viele davon ergeben die Rauchschleier ueber einem Entergefecht.
	const float Size = bSwivel ? 2.2f : 1.f;
	{
		FPart& F = Add(EKind::Flash);
		F.Pos = Muzzle + Dir * 40.f * Size;
		F.Rot = FRotationMatrix::MakeFromX(Dir).ToQuat();
		F.Scale0 = FVector(70.f, 22.f, 22.f) * Size;
		F.Scale1 = F.Scale0 * 1.3f;
		F.Life = FMath::FRandRange(0.05f, 0.09f);
		F.Glow = 1.f;
		F.Drag = 0.f;
	}
	if (bSwivel) Flash(Muzzle + Dir * 60.f, 9000.f, 1500.f, 0.1f);
	const int32 N = bSwivel ? 2 : 1;
	for (int32 i = 0; i < N; ++i)
	{
		FPart& S = Add(EKind::Smoke);
		S.Pos = Muzzle + Dir * (30.f + 60.f * i) * Size + FMath::VRand() * 10.f;
		S.Vel = Dir * FMath::FRandRange(500.f, 900.f) * Size + FMath::VRand() * 40.f;
		S.Scale0 = FVector(FMath::FRandRange(25.f, 40.f) * Size);
		S.Scale1 = FVector(FMath::FRandRange(220.f, 340.f) * FMath::Sqrt(Size));
		S.Life = FMath::FRandRange(9.f, 15.f);
		S.Opacity = FMath::FRandRange(0.45f, 0.65f);
		S.Glow = 0.15f;
		S.Dark = FMath::FRandRange(0.f, 0.05f);
		S.Drag = 3.f;
		S.Rise = FMath::FRandRange(15.f, 35.f);
		S.WindFollow = FMath::FRandRange(0.7f, 1.f);
		S.Rot = FQuat(FVector::UpVector, FMath::FRandRange(0.f, 2.f * PI));
	}
}

void UAntilliaBattleFX::AddImpact(const FVector& Location, const FVector& Velocity, float Pounds, bool bWater)
{
	if (UAntilliaAudio* Au = GetWorld()->GetSubsystem<UAntilliaAudio>()) Au->PlayImpact(Location, bWater, Pounds);
	if (!EnsureRender()) return;
	const float Size = FMath::Pow(FMath::Max(Pounds, 3.f) / 24.f, 0.35f);
	if (bWater)
	{
		// Wassersaeule: schiesst hoch, faellt in sich zusammen
		const float H = FMath::FRandRange(550.f, 900.f) * Size;
		FPart& C = Add(EKind::Spray);
		C.Pos = FVector(Location.X, Location.Y, SeaLevel);
		C.Scale0 = FVector(90.f, 90.f, 60.f) * Size;
		C.Scale1 = FVector(260.f * Size, 260.f * Size, H);
		C.Life = FMath::FRandRange(2.2f, 3.0f);
		C.Opacity = 1.f;
		C.Drag = 0.f;
		for (int32 i = 0; i < 3; ++i)
		{
			FPart& M = Add(EKind::Spray);
			M.Pos = FVector(Location.X, Location.Y, SeaLevel + 80.f);
			M.Vel = FVector(FMath::FRandRange(-250.f, 250.f), FMath::FRandRange(-250.f, 250.f), FMath::FRandRange(500.f, 900.f) * Size);
			M.Scale0 = FVector(120.f * Size);
			M.Scale1 = FVector(380.f * Size);
			M.Life = FMath::FRandRange(1.6f, 2.6f);
			M.Opacity = 0.7f;
			M.bGravity = true;
			M.Drag = 0.6f;
		}
		return;
	}

	// Treffer am Schiff: Holzsplitter fliegen in Schussrichtung weiter und zurueck, dazu Staub
	const FVector Dir = Velocity.GetSafeNormal();
	const int32 N = 6 + FMath::RoundToInt(Pounds / 3.f);
	for (int32 i = 0; i < N; ++i)
	{
		FPart& Sp = Add(EKind::Splinter);
		Sp.Pos = Location + FMath::VRand() * 40.f;
		const FVector Out = (FMath::FRand() < 0.4f ? -Dir : Dir) + FMath::VRand() * 0.9f + FVector(0, 0, 0.5f);
		Sp.Vel = Out.GetSafeNormal() * FMath::FRandRange(700.f, 2200.f);
		const float Len = FMath::FRandRange(25.f, 140.f);
		Sp.Scale0 = Sp.Scale1 = FVector(Len, FMath::FRandRange(3.f, 9.f), FMath::FRandRange(2.f, 5.f));
		Sp.Rot = FQuat(FMath::VRand(), FMath::FRandRange(0.f, 2.f * PI));
		Sp.Spin = FMath::VRand() * FMath::FRandRange(300.f, 1200.f);
		Sp.Life = 8.f;
		Sp.bGravity = true;
		Sp.Drag = 0.3f;
	}
	for (int32 i = 0; i < 2; ++i)
	{
		FPart& D = Add(EKind::Smoke);
		D.Pos = Location - Dir * 80.f;
		D.Vel = -Dir * 300.f + FMath::VRand() * 120.f;
		D.Scale0 = FVector(120.f * Size);
		D.Scale1 = FVector(420.f * Size);
		D.Life = FMath::FRandRange(4.f, 7.f);
		D.Opacity = 0.6f;
		D.Dark = 0.45f; // Holz- und Farbstaub
		D.Drag = 2.f;
		D.Rise = 20.f;
	}
}

void UAntilliaBattleFX::AddFireSmoke(const FVector& Location, float Intensity, float DeltaTime)
{
	if (!EnsureRender() || Intensity <= 0.f) return;
	// Etwa 3 Ballen pro Sekunde bei vollem Brand
	if (FMath::FRand() > DeltaTime * 3.f * FMath::Clamp(Intensity, 0.2f, 1.5f)) return;
	FPart& S = Add(EKind::Smoke);
	S.Pos = Location + FMath::VRand() * 300.f;
	S.Vel = FVector(0, 0, FMath::FRandRange(250.f, 450.f));
	S.Scale0 = FVector(250.f);
	S.Scale1 = FVector(FMath::FRandRange(1200.f, 2000.f) * FMath::Clamp(Intensity, 0.5f, 1.5f));
	S.Life = FMath::FRandRange(25.f, 40.f);
	S.Opacity = 0.9f;
	S.Dark = FMath::FRandRange(0.75f, 0.95f);
	S.Glow = 0.5f * Intensity;
	S.Drag = 0.3f;
	S.Rise = 120.f;
	S.WindFollow = 0.9f;
	if (FMath::FRand() < 0.2f) Flash(Location + FVector(0, 0, 200.f), 15000.f * Intensity, 3000.f, 0.5f);
}

void UAntilliaBattleFX::AddExplosion(const FVector& Location, float Size)
{
	if (!EnsureRender()) return;
	Flash(Location + FVector(0, 0, 500.f), 2.0e6f * Size, 60000.f, 1.6f);
	for (int32 i = 0; i < 40; ++i)
	{
		FPart& S = Add(EKind::Smoke);
		S.Pos = Location + FMath::VRand() * 400.f * Size;
		S.Vel = (FMath::VRand() + FVector(0, 0, 1.3f)).GetSafeNormal() * FMath::FRandRange(800.f, 3500.f) * Size;
		S.Scale0 = FVector(500.f * Size);
		S.Scale1 = FVector(FMath::FRandRange(2500.f, 4000.f) * Size);
		S.Life = FMath::FRandRange(60.f, 100.f);
		S.Opacity = 1.f;
		S.Dark = FMath::FRandRange(0.5f, 0.9f);
		S.Glow = FMath::FRandRange(1.f, 3.f);
		S.Drag = 0.9f;
		S.Rise = 150.f;
	}
	for (int32 i = 0; i < 120; ++i)
	{
		FPart& Sp = Add(EKind::Splinter);
		Sp.Pos = Location + FMath::VRand() * 500.f;
		Sp.Vel = (FMath::VRand() + FVector(0, 0, 1.f)).GetSafeNormal() * FMath::FRandRange(1500.f, 6000.f);
		const float Len = FMath::FRandRange(50.f, 500.f);
		Sp.Scale0 = Sp.Scale1 = FVector(Len, Len * 0.12f, Len * 0.06f);
		Sp.Rot = FQuat(FMath::VRand(), FMath::FRandRange(0.f, 2.f * PI));
		Sp.Spin = FMath::VRand() * FMath::FRandRange(100.f, 600.f);
		Sp.Life = 14.f;
		Sp.bGravity = true;
		Sp.Drag = 0.15f;
	}
}

void UAntilliaBattleFX::Tick(float DeltaTime)
{
	if (!RenderActor) return;
	const float Dt = FMath::Min(DeltaTime, 0.1f);
	const double TickStart = FPlatformTime::Seconds();
	ON_SCOPE_EXIT
	{
		// Messung fuer Tests: mittlere Zeit pro Bild alle 10 s ins Protokoll
		FxMs += (FPlatformTime::Seconds() - TickStart) * 1000.0; ++FxFrames; FxLogTimer += DeltaTime;
		if (FxLogTimer >= 10.f)
		{
			UE_LOG(LogTemp, Display, TEXT("[Gefecht] Effekte: %.2f ms/Bild, %d Teile"), FxMs / FMath::Max(FxFrames, 1), Parts.Num());
			FxMs = 0.0; FxFrames = 0; FxLogTimer = 0.f;
		}
	};

	FVector Wind = FVector::ZeroVector;
	if (const UAntilliaWindSubsystem* W = GetWorld()->GetSubsystem<UAntilliaWindSubsystem>())
	{
		Wind = W->GetWindToDirection() * W->GetWindKnots() * 51.4444f;
	}

	TArray<FTransform> SmokeX, FlashX, SprayX, SplinterX;
	TArray<float> SmokeData, FlashData, SprayData;

	for (int32 i = Parts.Num() - 1; i >= 0; --i)
	{
		FPart& P = Parts[i];
		P.Age += Dt;
		if (P.Age >= P.Life) { Parts.RemoveAtSwap(i); continue; }
		const float T = P.Age / P.Life;

		if (P.bGravity) P.Vel.Z -= 981.f * Dt;
		if (P.Kind == EKind::Smoke)
		{
			// Auf Windgeschwindigkeit einschwingen, leicht aufsteigen
			const FVector Target = Wind * P.WindFollow + FVector(0, 0, P.Rise);
			P.Vel = FMath::Lerp(P.Vel, Target, FMath::Clamp(P.Drag * Dt, 0.f, 1.f));
		}
		else if (P.Drag > 0.f)
		{
			P.Vel *= FMath::Max(0.f, 1.f - P.Drag * Dt);
		}
		P.Pos += P.Vel * Dt;
		if (!P.Spin.IsNearlyZero())
		{
			const float Ang = P.Spin.Size();
			P.Rot = FQuat(P.Spin / Ang, FMath::DegreesToRadians(Ang * Dt)) * P.Rot;
		}

		switch (P.Kind)
		{
		case EKind::Smoke:
		{
			// Schnell aufquellen, dann langsam weiter; Rauch bleibt nicht unter Wasser
			const float Grow = 1.f - FMath::Pow(1.f - T, 3.f);
			P.Scale = FMath::Lerp(P.Scale0, P.Scale1, Grow);
			P.Pos.Z = FMath::Max(P.Pos.Z, SeaLevel + P.Scale.Z * 0.2f);
			const float Fade = FMath::Clamp(P.Age / 0.25f, 0.f, 1.f) * (1.f - FMath::SmoothStep(0.45f, 1.f, T));
			SmokeX.Add(FTransform(P.Rot, P.Pos, P.Scale / MeshSize));
			SmokeData.Add(P.Opacity * Fade);
			SmokeData.Add(P.Glow * FMath::Exp(-P.Age * 6.f));
			SmokeData.Add(P.Dark);
			break;
		}
		case EKind::Flash:
			P.Scale = FMath::Lerp(P.Scale0, P.Scale1, T);
			FlashX.Add(FTransform(P.Rot, P.Pos, P.Scale / MeshSize));
			FlashData.Add(1.f - T);
			break;
		case EKind::Spray:
		{
			// Saeule: schnell hoch (0-15 %), dann sackt sie zusammen und wird breiter
			FVector Sc;
			if (P.bGravity) Sc = FMath::Lerp(P.Scale0, P.Scale1, T);
			else
			{
				const float Up = FMath::Clamp(T / 0.15f, 0.f, 1.f);
				const float Down = FMath::Clamp((T - 0.15f) / 0.85f, 0.f, 1.f);
				Sc = FVector(FMath::Lerp(P.Scale0.X, P.Scale1.X, 0.5f * Up + 0.5f * Down),
					FMath::Lerp(P.Scale0.Y, P.Scale1.Y, 0.5f * Up + 0.5f * Down),
					FMath::Lerp(P.Scale0.Z, P.Scale1.Z, Up) * (1.f - 0.85f * Down * Down));
			}
			// Mittelpunkt auf halber Hoehe
			const FVector Pos = P.bGravity ? P.Pos : FVector(P.Pos.X, P.Pos.Y, SeaLevel + Sc.Z * 0.45f);
			SprayX.Add(FTransform(FQuat::Identity, Pos, Sc / MeshSize));
			SprayData.Add(P.Opacity * (1.f - FMath::SmoothStep(0.5f, 1.f, T)));
			break;
		}
		case EKind::Splinter:
			if (P.Pos.Z < SeaLevel - 30.f) { P.Age = P.Life; } // versinkt / treibt weg
			SplinterX.Add(FTransform(P.Rot, P.Pos, P.Scale / MeshSize));
			break;
		}
	}

	// Instanzen in place aktualisieren. Vorher wurde jedes Mal ClearInstances + AddInstances gemacht:
	// bei ~3000 Rauchballen kostete das im Testgefecht rund 190 ms pro Bild (5 FPS).
	// Jetzt nur Anzahl angleichen (am Ende anfuegen/entfernen) und Transformationen gesammelt setzen.
	auto Push = [](UInstancedStaticMeshComponent* C, const TArray<FTransform>& X, const TArray<float>& Data, int32 NumFloats)
	{
		if (!C) return;
		const int32 Have = C->GetInstanceCount();
		if (X.Num() == 0)
		{
			if (Have > 0) C->ClearInstances();
			return;
		}
		if (Have > X.Num())
		{
			TArray<int32> Remove;
			for (int32 i = X.Num(); i < Have; ++i) Remove.Add(i);
			C->RemoveInstances(Remove);
		}
		const int32 Common = FMath::Min(Have, X.Num());
		if (Common > 0)
		{
			C->BatchUpdateInstancesTransforms(0, TArray<FTransform>(X.GetData(), Common), true, false, true);
		}
		if (X.Num() > Have)
		{
			C->AddInstances(TArray<FTransform>(X.GetData() + Have, X.Num() - Have), false, true);
		}
		if (NumFloats > 0)
		{
			for (int32 i = 0; i < X.Num(); ++i)
			{
				C->SetCustomData(i, TArrayView<const float>(Data.GetData() + i * NumFloats, NumFloats), false);
			}
		}
		C->MarkRenderStateDirty();
	};
	// Rauch bewegt sich langsam: 20 Mal pro Sekunde neu aufbauen reicht (spart viel Zeit bei Tausenden Ballen),
	// ausser es sind gerade neue Ballen dazugekommen
	SmokeRebuild -= DeltaTime;
	if (SmokeRebuild <= 0.f || bNewSmoke)
	{
		SmokeRebuild = 0.05f;
		bNewSmoke = false;
		Push(SmokeMesh, SmokeX, SmokeData, 3);
	}
	Push(FlashMesh, FlashX, FlashData, 1);
	Push(SprayMesh, SprayX, SprayData, 1);
	Push(SplinterMesh, SplinterX, TArray<float>(), 0);

	for (FFlashLight& F : Lights)
	{
		if (!F.Light || F.Age >= F.Life) continue;
		F.Age += Dt;
		const float K = FMath::Max(0.f, 1.f - F.Age / F.Life);
		F.Light->SetIntensity(F.Peak * K * K);
		if (F.Age >= F.Life) F.Light->SetVisibility(false);
	}
}
