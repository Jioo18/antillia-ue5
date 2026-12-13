#include "AntilliaWindSubsystem.h"

void UAntilliaWindSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	ChangeTimer = FMath::FRandRange(60.f, 180.f);
}

void UAntilliaWindSubsystem::Tick(float DeltaTime)
{
	const float Dt = DeltaTime * TimeScale;

	// Alle paar Minuten neues Ziel: Passatwind aus Ost bis Nordost, gelegentlich drehend.
	ChangeTimer -= Dt;
	if (ChangeTimer <= 0.f)
	{
		ChangeTimer = FMath::FRandRange(90.f, 300.f);
		TargetFromDeg = FMath::FRandRange(30.f, 120.f) + (FMath::FRand() < 0.1f ? FMath::FRandRange(-120.f, 120.f) : 0.f);
		TargetKnots = FMath::FRandRange(8.f, 22.f);
	}

	const float DeltaAngle = FMath::FindDeltaAngleDegrees(WindFromDeg, TargetFromDeg);
	WindFromDeg = FMath::UnwindDegrees(WindFromDeg + FMath::Clamp(DeltaAngle, -2.f * Dt, 2.f * Dt));
	BaseKnots = FMath::FInterpTo(BaseKnots, TargetKnots, Dt, 0.02f);

	GustPhase += Dt;
	Gust = BaseKnots * 0.12f * (FMath::Sin(GustPhase * 0.31f) * 0.6f + FMath::Sin(GustPhase * 0.83f + 1.3f) * 0.4f);
}

FVector UAntilliaWindSubsystem::GetWindToDirection() const
{
	const float Rad = FMath::DegreesToRadians(WindFromDeg + 180.f);
	return FVector(FMath::Cos(Rad), FMath::Sin(Rad), 0.f);
}

FText UAntilliaWindSubsystem::GetWindDescription() const
{
	const float K = GetWindKnots();
	if (K < 4.f)  return NSLOCTEXT("Antillia", "Wind0", "Flaute");
	if (K < 7.f)  return NSLOCTEXT("Antillia", "Wind1", "leichte Brise");
	if (K < 11.f) return NSLOCTEXT("Antillia", "Wind2", "schwache Brise");
	if (K < 17.f) return NSLOCTEXT("Antillia", "Wind3", "frische Brise");
	if (K < 22.f) return NSLOCTEXT("Antillia", "Wind4", "steife Brise");
	return NSLOCTEXT("Antillia", "Wind5", "Sturm");
}
