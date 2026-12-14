#include "AntilliaBallistics.h"
#include "AntilliaShip.h"
#include "AntilliaShipDamage.h"
#include "AntilliaShipGenerator.h"
#include "AntilliaBattleFX.h"
#include "AntilliaAudio.h"
#include "GameFramework/PlayerController.h"
#include "AntilliaCareer.h"
#include "Engine/GameInstance.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace
{
	constexpr float Gravity = -981.f;
}

void UAntilliaBallistics::Deinitialize()
{
	Balls.Reset();
	Super::Deinitialize();
}

void UAntilliaBallistics::Fire(const FVector& Origin, const FVector& Velocity, float Pounds, EAmmoType Ammo, AActor* Shooter)
{
	FBall Ball;
	Ball.Pos = Origin;
	Ball.Vel = Velocity;
	Ball.Pounds = Pounds;
	Ball.Ammo = Ammo;
	Ball.Shooter = Shooter;
	Balls.Add(Ball);
}

bool UAntilliaBallistics::SegmentBox(const FVector& A, const FVector& B, const FVector& Min, const FVector& Max, float& OutT)
{
	float T0 = 0.f, T1 = 1.f;
	const FVector D = B - A;
	for (int32 Ax = 0; Ax < 3; ++Ax)
	{
		if (FMath::Abs(D[Ax]) < KINDA_SMALL_NUMBER)
		{
			if (A[Ax] < Min[Ax] || A[Ax] > Max[Ax]) return false;
			continue;
		}
		float Ta = (Min[Ax] - A[Ax]) / D[Ax];
		float Tb = (Max[Ax] - A[Ax]) / D[Ax];
		if (Ta > Tb) Swap(Ta, Tb);
		T0 = FMath::Max(T0, Ta);
		T1 = FMath::Min(T1, Tb);
		if (T0 > T1) return false;
	}
	OutT = T0;
	return true;
}

void UAntilliaBallistics::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || Balls.Num() == 0) { if (BallMesh) BallMesh->ClearInstances(); return; }

	// Schiffe sammeln (wenige, daher reicht ein Durchlauf je Frame)
	TArray<AAntilliaShip*> Ships;
	for (TActorIterator<AAntilliaShip> It(World); It; ++It)
	{
		if (IsValid(*It) && It->Damage) Ships.Add(*It);
	}

	UAntilliaBattleFX* FX = World->GetSubsystem<UAntilliaBattleFX>();
	UAntilliaAudio* Audio = World->GetSubsystem<UAntilliaAudio>();
	FVector Listener = FVector::ZeroVector;
	const bool bListener = Audio && Audio->GetListener(Listener);
	const APlayerController* LPC = World->GetFirstPlayerController();
	const AActor* ListenerShip = LPC ? LPC->GetPawn() : nullptr;

	// In kleinen Schritten rechnen, damit schnelle Kugeln keine Rumpfe ueberspringen
	const float Dt = FMath::Min(DeltaTime, 0.05f);
	for (int32 i = Balls.Num() - 1; i >= 0; --i)
	{
		FBall& Ball = Balls[i];
		Ball.Age += Dt;
		bool bDone = Ball.Age > 14.f;

		// Luftwiderstand ~ v^2; Kartaetschen und Ketten bremsen staerker. Schwere Kugeln tragen weiter.
		const float Speed = Ball.Vel.Size();
		float Drag = 2.2e-6f / FMath::Pow(FMath::Max(Ball.Pounds, 1.f) / 12.f, 1.f / 3.f);
		if (Ball.Ammo == EAmmoType::Grape) Drag *= 4.f;
		if (Ball.Ammo == EAmmoType::Chain) Drag *= 2.5f;
		const FVector Acc = FVector(0, 0, Gravity) - Ball.Vel * Speed * Drag;
		const FVector OldPos = Ball.Pos;
		Ball.Vel += Acc * Dt;
		Ball.Pos += Ball.Vel * Dt;

		// Kugelpfeifen: fremde Kugel kommt in den naechsten 0,7 s naeher als 35 m am Zuhoerer vorbei
		if (bListener && !Ball.bWhistled && Ball.Age > 0.25f && Ball.Shooter.Get() != ListenerShip)
		{
			const float V2 = (float)Ball.Vel.SizeSquared();
			const float Tc = V2 > 1.f ? (float)FVector::DotProduct(Listener - Ball.Pos, Ball.Vel) / V2 : -1.f;
			if (Tc > 0.f && Tc < 0.7f)
			{
				const FVector Closest = Ball.Pos + Ball.Vel * Tc;
				if (FVector::DistSquared(Closest, Listener) < 3500.f * 3500.f) { Ball.bWhistled = true; Audio->PlayWhistle(Closest); }
			}
		}

		// Schiffe
		float BestT = 2.f;
		AAntilliaShip* HitShip = nullptr;
		bool bRig = false;
		FVector HitLocal = FVector::ZeroVector, DirLocal = FVector::ForwardVector;
		for (AAntilliaShip* Ship : Ships)
		{
			if (Ship == Ball.Shooter.Get()) continue;
			const UAntilliaShipGenerator* Gen = Ship->Generator;
			const FTransform Xf = Gen->GetComponentTransform();
			const FVector A = Xf.InverseTransformPosition(OldPos);
			const FVector B = Xf.InverseTransformPosition(Ball.Pos);
			const FVector Size = Ship->GetHullSizeCm();
			const float Deck = Ship->GetDeckHeightCm();
			float T = 0.f;
			// Rumpf (bis Schanzkleid)
			if (SegmentBox(A, B, FVector(-Size.X * 0.49f, -Size.Y * 0.5f, -Size.Z), FVector(Size.X * 0.49f, Size.Y * 0.5f, Deck + 150.f), T) && T < BestT)
			{
				// Rumpf ist zu den Enden hin schmaler: Treffer neben dem Bug/Heck verwerfen
				const FVector P = FMath::Lerp(A, B, T);
				const float U = FMath::Abs(P.X) / (Size.X * 0.5f);
				const float HalfW = Size.Y * 0.5f * (U > 0.6f ? FMath::Lerp(1.f, 0.35f, (U - 0.6f) / 0.4f) : 1.f);
				if (FMath::Abs(P.Y) <= HalfW + 5.f || U <= 0.6f)
				{
					BestT = T; HitShip = Ship; bRig = false; HitLocal = P; DirLocal = Xf.InverseTransformVector(Ball.Vel);
				}
			}
			// Takelage: Segel und Wanten bremsen kaum, aber Spieren und Masten werden getroffen
			if (Ball.LastRigHit.Get() != Ship && Ship->GetRigTopCm() > Deck + 200.f &&
				SegmentBox(A, B, FVector(-Size.X * 0.45f, -Size.Y * 0.9f, Deck + 150.f), FVector(Size.X * 0.45f, Size.Y * 0.9f, Ship->GetRigTopCm()), T) && T < BestT)
			{
				// Punkt naeher an der Mittschiffslinie als Treffpunkt nehmen (Segelflaeche liegt dort)
				FVector P = FMath::Lerp(A, B, T);
				const FVector Dl = (B - A).GetSafeNormal();
				if (FMath::Abs(Dl.Y) > 0.2f)
				{
					const float Tc = -P.Y / Dl.Y;
					if (Tc > 0.f && Tc < Size.Y) P += Dl * Tc;
				}
				BestT = T; HitShip = Ship; bRig = true; HitLocal = P; DirLocal = Xf.InverseTransformVector(Ball.Vel);
			}
		}

		if (HitShip)
		{
			const FVector WorldHit = HitShip->Generator->GetComponentTransform().TransformPosition(HitLocal);
			HitShip->Damage->ApplyHit(HitLocal, DirLocal, Ball.Pounds, Ball.Vel.Size(), Ball.Ammo);
			// Spieler beschiesst ein Schiff: dessen Nation merkt sich das (ausser bei erlaubten Zielen)
			if (const AAntilliaShip* Shooter = Cast<AAntilliaShip>(Ball.Shooter.Get()))
			{
				if (Shooter->IsPlayerSide() && !UAntilliaCareer::AreHostile(Shooter, HitShip))
				{
					if (UAntilliaCareer* Career = World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UAntilliaCareer>() : nullptr) Career->OnPlayerAttacked(HitShip->Nation);
				}
			}
			OnImpact.Broadcast(WorldHit, Ball.Vel, Ball.Pounds, false);
			if (FX) FX->AddImpact(WorldHit, Ball.Vel, bRig ? Ball.Pounds * 0.3f : Ball.Pounds, false);
			if (bRig)
			{
				// Durchschlagt Segel und Tauwerk und fliegt weiter
				Ball.LastRigHit = HitShip;
				Ball.Vel *= 0.92f;
			}
			else
			{
				bDone = true;
			}
		}
		else if (Ball.Pos.Z < SeaLevel)
		{
			// Flache, schnelle Kugeln springen auf dem Wasser (gezielt eingesetzt: "Ricochet-Feuer")
			const float Horizontal = FVector(Ball.Vel.X, Ball.Vel.Y, 0.f).Size();
			const bool bSkip = Ball.Bounces < 3 && Ball.Ammo == EAmmoType::Round && Horizontal > 12000.f && FMath::Abs(Ball.Vel.Z) < Horizontal * 0.12f;
			OnImpact.Broadcast(FVector(Ball.Pos.X, Ball.Pos.Y, SeaLevel), Ball.Vel, Ball.Pounds, true);
			if (FX) FX->AddImpact(FVector(Ball.Pos.X, Ball.Pos.Y, SeaLevel), Ball.Vel, bSkip ? Ball.Pounds * 0.6f : Ball.Pounds, true);
			if (bSkip)
			{
				Ball.Pos.Z = SeaLevel + 1.f;
				Ball.Vel.Z = -Ball.Vel.Z * 0.45f;
				Ball.Vel.X *= 0.6f; Ball.Vel.Y *= 0.6f;
				++Ball.Bounces;
			}
			else
			{
				bDone = true;
			}
		}

		if (bDone) Balls.RemoveAtSwap(i);
	}

	UpdateRender();
}

void UAntilliaBallistics::UpdateRender()
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld()) return;
	if (!RenderActor)
	{
		FActorSpawnParameters Sp;
		Sp.ObjectFlags |= RF_Transient;
		RenderActor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Sp);
		if (!RenderActor) return;
		BallMesh = NewObject<UInstancedStaticMeshComponent>(RenderActor, TEXT("Kugeln"));
		BallMesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
		BallMesh->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")));
		BallMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BallMesh->SetCastShadow(false);
		RenderActor->SetRootComponent(BallMesh);
		BallMesh->RegisterComponent();
	}
	if (!BallMesh) return;
	BallMesh->ClearInstances();
	TArray<FTransform> Xfs;
	Xfs.Reserve(Balls.Num());
	for (const FBall& Ball : Balls)
	{
		// Kugeldurchmesser: 24 Pfund ~ 14.7 cm; Kugel-Mesh hat 100 cm. Etwas groesser, damit man sie fliegen sieht.
		const float Dia = 4.7f * FMath::Pow(Ball.Pounds, 1.f / 3.f) * 2.f;
		Xfs.Add(FTransform(FRotator::ZeroRotator, Ball.Pos, FVector(Dia / 100.f)));
	}
	BallMesh->AddInstances(Xfs, false, true);
}
