// Abgebrochener Mast (mit Rahen und Segeln), der mit Physik ueber Bord faellt,
// im Wasser treibt und nach einiger Zeit versinkt.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ProceduralMeshComponent.h"
#include "AntilliaWreckage.generated.h"

class UMaterialInterface;

UCLASS()
class ANTILLIA_API AAntilliaWreckage : public AActor
{
	GENERATED_BODY()

public:
	AAntilliaWreckage();
	virtual void Tick(float DeltaSeconds) override;

	/** Geometrie lokal zur Bruchstelle (Z nach oben = Mastrichtung) */
	void Init(const TArray<FVector>& V, const TArray<int32>& T, const TArray<FVector2D>& UV, const TArray<FLinearColor>& C,
		UMaterialInterface* Mat, float Length, float Radius, const FVector& FallDirWorld);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Wrack") TObjectPtr<UProceduralMeshComponent> Mesh;

	/** Meeresspiegel (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Wrack") float SeaLevel = 0.f;
	/** Sekunden bis zum Versinken */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Wrack") float FloatTime = 90.f;

private:
	float Age = 0.f;
	float PieceLength = 1000.f;
	float PieceRadius = 30.f;
};
