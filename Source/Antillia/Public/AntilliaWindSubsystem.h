// Globaler Wind: Richtung (woher er weht) und Staerke mit langsamer Drift und Boeen.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AntilliaWindSubsystem.generated.h"

UCLASS()
class ANTILLIA_API UAntilliaWindSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UAntilliaWindSubsystem, STATGROUP_Tickables); }

	/** Woher der Wind weht, Grad im Uhrzeigersinn, 0 = aus +X ("Norden" der Spielwelt). Passat: aus Ost-Nordost. */
	UFUNCTION(BlueprintPure, Category = "Antillia|Wind") float GetWindFromDeg() const { return WindFromDeg; }
	/** Windstaerke in Knoten inklusive Boeen */
	UFUNCTION(BlueprintPure, Category = "Antillia|Wind") float GetWindKnots() const { return BaseKnots + Gust; }
	/** Einheitsvektor, wohin der Wind blaest */
	UFUNCTION(BlueprintPure, Category = "Antillia|Wind") FVector GetWindToDirection() const;
	/** Beaufort-Name auf Deutsch */
	UFUNCTION(BlueprintPure, Category = "Antillia|Wind") FText GetWindDescription() const;

	UFUNCTION(BlueprintCallable, Category = "Antillia|Wind") void SetWind(float FromDeg, float Knots) { WindFromDeg = FromDeg; BaseKnots = Knots; TargetFromDeg = FromDeg; TargetKnots = Knots; }

	/** Spielzeit-Faktor, wird vom Zeitsystem gesetzt */
	float TimeScale = 1.f;

private:
	float WindFromDeg = 70.f;
	float BaseKnots = 14.f;
	float TargetFromDeg = 70.f;
	float TargetKnots = 14.f;
	float Gust = 0.f;
	float ChangeTimer = 0.f;
	float GustPhase = 0.f;
};
