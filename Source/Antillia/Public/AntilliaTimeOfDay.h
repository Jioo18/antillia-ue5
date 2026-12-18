// Tag-Nacht-Zyklus und Kalender (ab 1. Maerz 1715).
// In die Karte ziehen und Sonne und Mond (Directional Lights) zuweisen.
// Sonne: "Atmosphere Sun Light" an, Index 0. Mond: Index 1, schwach blaeulich.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AntilliaTimeOfDay.generated.h"

class ADirectionalLight;
class ASkyLight;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnNewDay, int32, DayOfCampaign);

UCLASS()
class ANTILLIA_API AAntilliaTimeOfDay : public AActor
{
	GENERATED_BODY()

public:
	AAntilliaTimeOfDay();
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnConstruction(const FTransform& Transform) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Zeit") TObjectPtr<ADirectionalLight> Sun;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Zeit") TObjectPtr<ADirectionalLight> Moon;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Zeit") TObjectPtr<ASkyLight> SkyLight;

	/** Aktuelle Stunde 0..24 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Zeit", meta = (ClampMin = 0, ClampMax = 24)) float Hour = 14.f;
	/** Echte Sekunden pro Spielstunde bei Faktor 1 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Zeit") float RealSecondsPerHour = 20.f;
	/** Zeitraffer (1x, 2x, 4x), wirkt auch auf den Wind */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Zeit") float TimeScale = 1.f;
	/** Richtung, in der die Sonne aufgeht (Yaw in Grad) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Zeit") float SunriseYaw = 90.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Zeit") float SunLux = 10.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Zeit") float MoonLux = 0.25f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Zeit") int32 Day = 1;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Zeit") int32 Month = 3;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Zeit") int32 Year = 1715;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antillia|Zeit") int32 CampaignDay = 0;

	UPROPERTY(BlueprintAssignable, Category = "Antillia|Zeit") FOnNewDay OnNewDay;

	/** z.B. "1. Maerz 1715, 14:00" */
	UFUNCTION(BlueprintPure, Category = "Antillia|Zeit") FText GetDateText() const;
	UFUNCTION(BlueprintPure, Category = "Antillia|Zeit") bool IsNight() const { return Hour < 5.5f || Hour > 19.f; }

private:
	void ApplyLighting();
public:
	void AdvanceDay();
private:
	float SkyRecaptureTimer = 0.f;
};
