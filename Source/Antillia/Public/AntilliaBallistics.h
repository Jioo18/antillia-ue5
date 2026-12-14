// Flug aller Kanonenkugeln: Schwerkraft, Luftwiderstand, Abpraller auf dem Wasser ("Ricochet"),
// Treffer auf Rumpf und Takelage. Die Treffer werden an das Schadensmodell des Schiffs weitergereicht.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AntilliaTypes.h"
#include "AntilliaBallistics.generated.h"

class AAntilliaShip;
class UInstancedStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnBallImpact, FVector, Location, FVector, Velocity, float, Pounds, bool, bWater);

UCLASS()
class ANTILLIA_API UAntilliaBallistics : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UAntilliaBallistics, STATGROUP_Tickables); }
	virtual void Deinitialize() override;

	/** Kugel abfeuern (Weltkoordinaten, cm und cm/s) */
	void Fire(const FVector& Origin, const FVector& Velocity, float Pounds, EAmmoType Ammo, AActor* Shooter);

	UFUNCTION(BlueprintPure, Category = "Antillia|Gefecht") int32 GetBallsInFlight() const { return Balls.Num(); }

	/** Einschlag im Wasser oder Schiff (fuer Gischt, Splitter, Ton) */
	UPROPERTY(BlueprintAssignable, Category = "Antillia|Gefecht") FOnBallImpact OnImpact;

	/** Hoehe des Meeresspiegels */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Gefecht") float SeaLevel = 0.f;

private:
	struct FBall
	{
		FVector Pos;
		FVector Vel;
		float Pounds = 12.f;
		EAmmoType Ammo = EAmmoType::Round;
		TWeakObjectPtr<AActor> Shooter;
		TWeakObjectPtr<AActor> LastRigHit;
		float Age = 0.f;
		int32 Bounces = 0;
		bool bWhistled = false;
	};
	TArray<FBall> Balls;

	/** Schnittpunkt Strecke/Box im lokalen Raum, T in [0,1] */
	static bool SegmentBox(const FVector& A, const FVector& B, const FVector& Min, const FVector& Max, float& OutT);

	UPROPERTY() TObjectPtr<AActor> RenderActor;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> BallMesh;
	void UpdateRender();
};
