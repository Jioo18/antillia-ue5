// Leben auf See: setzt KI-Schiffe ausser Sicht um den Spieler herum (Haendler, Patrouillen, Piraten)
// und nimmt ferne wieder heraus. Nation nach den Haefen der Gegend, Schiffe aus den historischen Entwuerfen.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AntilliaTraffic.generated.h"

class AAntilliaShip;

UCLASS()
class ANTILLIA_API AAntilliaTraffic : public AActor
{
	GENERATED_BODY()

public:
	AAntilliaTraffic();
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Verkehr") int32 MaxShips = 7;
	/** Einsetzen zwischen Min und Max Abstand zum Spieler (cm), Entfernen ab Despawn */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Verkehr") float SpawnMin = 700000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Verkehr") float SpawnMax = 1400000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Verkehr") float Despawn = 2500000.f;
	/** Anteile der Rollen */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Verkehr") float TraderShare = 0.55f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Verkehr") float PirateShare = 0.15f;

private:
	float Timer = 2.f;
	TArray<TWeakObjectPtr<AAntilliaShip>> Spawned;
	bool SpawnOne(const FVector& Around, FName ForceRole = NAME_None, float MinR = -1.f, float MaxR = -1.f);
	bool bPirateNearDone = false;
};
