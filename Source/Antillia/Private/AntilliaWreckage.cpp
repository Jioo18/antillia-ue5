#include "AntilliaWreckage.h"
#include "KismetProceduralMeshLibrary.h"
#include "Materials/MaterialInterface.h"

AAntilliaWreckage::AAntilliaWreckage()
{
	PrimaryActorTick.bCanEverTick = true;
	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
	Mesh->bUseComplexAsSimpleCollision = false;
	Mesh->SetCollisionProfileName(TEXT("PhysicsActor"));
	Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore); // faellt durch die Kollisionsbox des Schiffs ins Wasser
	Mesh->CastShadow = true;
}

void AAntilliaWreckage::Init(const TArray<FVector>& V, const TArray<int32>& T, const TArray<FVector2D>& UV, const TArray<FLinearColor>& C,
	UMaterialInterface* Mat, float Length, float Radius, const FVector& FallDirWorld)
{
	PieceLength = FMath::Max(Length, 100.f);
	PieceRadius = FMath::Max(Radius, 10.f);

	TArray<FVector> N;
	TArray<FProcMeshTangent> Tan;
	UKismetProceduralMeshLibrary::CalculateTangentsForMesh(V, T, UV, N, Tan);
	Mesh->CreateMeshSection_LinearColor(0, V, T, N, UV, C, Tan, false);
	if (Mat) Mesh->SetMaterial(0, Mat);

	// Einfache Kollision: Quader entlang des Mastes (Rahen grob mit drin)
	FBox Bounds(ForceInit);
	for (const FVector& P : V) Bounds += P;
	const FVector Mn = Bounds.Min, Mx = Bounds.Max;
	TArray<FVector> Hull = {
		FVector(Mn.X, Mn.Y, Mn.Z), FVector(Mx.X, Mn.Y, Mn.Z), FVector(Mn.X, Mx.Y, Mn.Z), FVector(Mx.X, Mx.Y, Mn.Z),
		FVector(Mn.X, Mn.Y, Mx.Z), FVector(Mx.X, Mn.Y, Mx.Z), FVector(Mn.X, Mx.Y, Mx.Z), FVector(Mx.X, Mx.Y, Mx.Z) };
	Mesh->ClearCollisionConvexMeshes();
	Mesh->AddCollisionConvexMesh(Hull);

	Mesh->SetSimulatePhysics(true);
	Mesh->SetMassOverrideInKg(NAME_None, FMath::Clamp(PieceLength * PieceRadius * PieceRadius * 0.00025f, 200.f, 40000.f), true);
	Mesh->SetLinearDamping(0.1f);
	Mesh->SetAngularDamping(0.3f);

	// Kippen in Fallrichtung: Drehachse senkrecht zu Mast und Fallrichtung
	const FVector Up = GetActorUpVector();
	FVector Axis = FVector::CrossProduct(Up, FallDirWorld).GetSafeNormal();
	if (Axis.IsNearlyZero()) Axis = GetActorRightVector();
	Mesh->SetPhysicsAngularVelocityInDegrees(Axis * 35.f);
	Mesh->SetPhysicsLinearVelocity(FallDirWorld.GetSafeNormal() * 250.f + FVector(0, 0, 100.f));
}

void AAntilliaWreckage::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (!Mesh->IsSimulatingPhysics()) return;

	// Auftrieb: einfacher Ansatz ueber die Eintauchtiefe des Schwerpunkts, nimmt mit der Zeit ab (Holz saugt sich voll)
	const FVector Com = Mesh->GetCenterOfMass();
	const float Depth = SeaLevel - Com.Z;
	if (Depth > -PieceRadius)
	{
		const float Mass = Mesh->GetMass();
		const float Sinking = FMath::Clamp((Age - FloatTime) / 30.f, 0.f, 1.f);
		const float Lift = FMath::Clamp((Depth + PieceRadius) / (2.f * PieceRadius), 0.f, 1.5f) * (1.f - 0.9f * Sinking);
		Mesh->AddForce(FVector(0, 0, 980.f * Mass * Lift * 1.15f));
		// Wasserwiderstand
		Mesh->SetLinearDamping(1.2f);
		Mesh->SetAngularDamping(1.5f);
	}
	if (Age > FloatTime + 45.f) Destroy();
}
