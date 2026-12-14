// Ein Hafen der Karibik: Stadt, Fort, Kirche, Lagerhaeuser und Pier, prozedural nach Nation gebaut
// und an die echte Lage (DT_Ports, Laenge/Breite) auf dem Gelaende gesetzt. Dazu ein Ankerplatz im tiefen Wasser.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AntilliaPort.generated.h"

class UProceduralMeshComponent;
class UTextRenderComponent;
class UDataTable;
class UMaterialInterface;
class AAntilliaWorldTerrain;

UCLASS()
class ANTILLIA_API AAntilliaPort : public AActor
{
	GENERATED_BODY()

public:
	AAntilliaPort();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Hafen") TObjectPtr<UDataTable> PortTable;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Hafen") FName PortId;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Hafen") TObjectPtr<UProceduralMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Hafen") TObjectPtr<UProceduralMeshComponent> FlagMesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Hafen") TObjectPtr<UTextRenderComponent> Label;

	/** Ankerplatz (Welt) vor der Stadt */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Hafen") FVector Anchorage = FVector::ZeroVector;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Hafen") FText PortName;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Hafen") FName Nation;

	/** Hafen neu an seine Lage setzen und bauen */
	UFUNCTION(BlueprintCallable, Category = "Antillia|Hafen") void Rebuild();

private:
	AAntilliaWorldTerrain* FindTerrain() const;
};
