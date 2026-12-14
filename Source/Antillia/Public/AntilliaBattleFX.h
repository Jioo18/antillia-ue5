// Gefechtseffekte ohne vorgefertigte Partikel-Assets: Pulverdampf, Muendungsfeuer mit Licht,
// Wassersaeulen, Holzsplitter, Brandrauch und Explosionen. Alles als Instanzen einfacher Kugeln/Quader
// mit weichen, geditherten Materialien (M_Smoke, M_MuzzleFlash, M_Spray, M_Splinter aus setup_testmap.py).

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AntilliaBattleFX.generated.h"

class UInstancedStaticMeshComponent;
class UPointLightComponent;

UCLASS()
class ANTILLIA_API UAntilliaBattleFX : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UAntilliaBattleFX, STATGROUP_Tickables); }

	/** Kanone feuert: Flamme, Lichtblitz, dicke Pulverdampfwolke in Schussrichtung */
	void AddMuzzle(const FVector& Muzzle, const FVector& Dir, float Pounds, const FVector& ShipVelocity);
	/** Einschlag: im Wasser eine Wassersaeule, am Schiff Splitter und Holzstaub */
	void AddImpact(const FVector& Location, const FVector& Velocity, float Pounds, bool bWater);
	/** Brand an Bord: schwarzer Rauch und Glut, Intensitaet 0..1.5 */
	void AddFireSmoke(const FVector& Location, float Intensity, float DeltaTime);
	/** Muskete oder Drehbasse (bSwivel): kleiner Blitz und ein Woelkchen Pulverdampf, z. B. beim Entern */
	void AddMusket(const FVector& Muzzle, const FVector& Dir, bool bSwivel);
	/** Pulverkammer explodiert */
	void AddExplosion(const FVector& Location, float Size);

	/** Hoehe des Meeresspiegels */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Effekte") float SeaLevel = 0.f;
	/** Obergrenze, damit lange Gefechte fluessig bleiben */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Effekte") int32 MaxPuffs = 3000;

private:
	enum class EKind : uint8 { Smoke, Flash, Spray, Splinter };
	struct FPart
	{
		EKind Kind = EKind::Smoke;
		FVector Pos = FVector::ZeroVector;
		FVector Vel = FVector::ZeroVector;
		FVector Scale = FVector::OneVector; // aktuelle Groesse (cm)
		FVector Scale0 = FVector::OneVector; // Anfangsgroesse
		FVector Scale1 = FVector::OneVector; // Endgroesse
		FQuat Rot = FQuat::Identity;
		FVector Spin = FVector::ZeroVector; // Drehachse * Grad/s (Splitter)
		float Age = 0.f;
		float Life = 1.f;
		float Opacity = 1.f;
		float Glow = 0.f;
		float Dark = 0.f;
		float Drag = 1.f;     // Abbremsung (1/s)
		float Rise = 0.f;     // Auftrieb (cm/s)
		float WindFollow = 1.f;
		bool bGravity = false;
	};
	TArray<FPart> Parts;

	struct FFlashLight
	{
		TObjectPtr<UPointLightComponent> Light;
		float Age = 10.f;
		float Life = 0.2f;
		float Peak = 0.f;
	};
	TArray<FFlashLight> Lights;
	int32 NextLight = 0;
	float SmokeRebuild = 0.f;
	bool bNewSmoke = false;
	double FxMs = 0.0;
	int32 FxFrames = 0;
	float FxLogTimer = 0.f;

	UPROPERTY() TObjectPtr<AActor> RenderActor;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> SmokeMesh;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> FlashMesh;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> SprayMesh;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> SplinterMesh;

	bool EnsureRender();
	void Flash(const FVector& Location, float Intensity, float Radius, float Life);
	FPart& Add(EKind Kind);
};
