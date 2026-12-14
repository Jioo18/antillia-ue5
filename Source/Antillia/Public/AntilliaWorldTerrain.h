// Die Karibik als Gelaende: Hoehenkarte aus Natural Earth (gemeinfrei, Tools/gen_caribbean_heightmap.py),
// 25 m je Zelle, gleicher Massstab wie AntilliaRules::GeoToWorld (4 km je Grad).
// Kacheln werden um die Kamera herum erzeugt und weit weg wieder entfernt (Streaming), nahe Kacheln mit Kollision.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AntilliaWorldTerrain.generated.h"

class UProceduralMeshComponent;
class UMaterialInterface;

UCLASS()
class ANTILLIA_API AAntilliaWorldTerrain : public AActor
{
	GENERATED_BODY()

public:
	AAntilliaWorldTerrain();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool ShouldTickIfViewportsOnly() const override { return bPreviewInEditor; }

	/** Hoehenkarte relativ zu Content/ (16 Bit Grau, Wert = (Meter + 100) * 50) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Karte") FString HeightmapFile = TEXT("Data/World/Caribbean_Height.png");
	/** Geografische Grenzen der Hoehenkarte (Grad) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Karte") float LonWest = -99.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Karte") float LatNorth = 31.f;
	/** Weltgroesse einer Zelle (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Karte") float CellCm = 2500.f;
	/** Ueberhoehung der Berge */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Karte") float HeightScale = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Karte") float SeaLevel = 0.f;
	/** Sichtweite der Kacheln (cm) und Bereich mit voller Aufloesung und Kollision */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Karte") float ViewRadius = 2500000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Karte") float DetailRadius = 700000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Karte") TObjectPtr<UMaterialInterface> Material;
	/** Auch im Editor-Viewport Kacheln zeigen */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Karte") bool bPreviewInEditor = true;

	/** Gelaendehoehe (cm) an einem Weltpunkt; unter dem Meer negativ */
	UFUNCTION(BlueprintPure, Category = "Antillia|Karte") float GetHeightAt(FVector2D WorldXY);
	/** Naechster Punkt mit mindestens MinDepthCm Wassertiefe in Richtung offenes Meer (Ankerplatz) */
	UFUNCTION(BlueprintPure, Category = "Antillia|Karte") FVector2D FindWaterNear(FVector2D WorldXY, float MinDepthCm, float SearchRadiusCm);

	/** Seeweg um Land und Untiefen herum (A* auf 400-m-Raster, danach geglaettet). Leer, wenn kein Weg. */
	TArray<FVector2D> FindSeaRoute(FVector2D From, FVector2D To, float MinDepthCm);
	/** Freie Sicht ueber Wasser mit Mindesttiefe zwischen zwei Punkten */
	bool IsSeaLineClear(FVector2D A, FVector2D B, float MinDepthCm);

	bool EnsureLoaded();

	/** Seekarte im Stil einer alten Karte (Pergament, Kuestenlinie, Bergschatten), einmal erzeugt */
	UFUNCTION(BlueprintCallable, Category = "Antillia|Karte") class UTexture2D* GetChartTexture();
	/** Umrechnung Welt <-> Kartenkoordinaten 0..1 */
	UFUNCTION(BlueprintPure, Category = "Antillia|Karte") FVector2D WorldToChart(FVector2D WorldXY) const;
	UFUNCTION(BlueprintPure, Category = "Antillia|Karte") FVector2D ChartToWorld(FVector2D Chart) const;
	/** Seitenverhaeltnis der Karte (Breite / Hoehe) */
	UFUNCTION(BlueprintPure, Category = "Antillia|Karte") float GetChartAspect() const { return H > 0 ? (float)W / H : 1.78f; }

private:
	static constexpr int32 TileCells = 128;
	struct FTile
	{
		TObjectPtr<UProceduralMeshComponent> Mesh;
		int32 Step = 0;
		bool bCollision = false;
	};
	TMap<FIntPoint, FTile> Tiles;
	TArray<uint16> Raw;
	TArray<uint8> NavGrid;
	float NavGridDepth = -1.f;
	UPROPERTY(Transient) TObjectPtr<class UTexture2D> ChartTex;
	TMap<FIntPoint, float> TileMaxHeight;
	int32 W = 0, H = 0;
	bool bLoadFailed = false;
	float StreamTimer = 0.f;

	float HeightPx(int32 X, int32 Y) const; // Meter
	FVector2D Origin() const;
	void UpdateStreaming(const FVector& ViewPos, int32 Budget);
	void BuildTile(const FIntPoint& Key, int32 Step, bool bCollision);
};
