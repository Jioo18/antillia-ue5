#include "AntilliaTimeOfDay.h"
#include "AntilliaWindSubsystem.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/World.h"

AAntilliaTimeOfDay::AAntilliaTimeOfDay()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AAntilliaTimeOfDay::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyLighting(); // Vorschau im Editor beim Verschieben des Stundenreglers
}

void AAntilliaTimeOfDay::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	Hour += DeltaSeconds * TimeScale / FMath::Max(RealSecondsPerHour, 0.01f);
	while (Hour >= 24.f)
	{
		Hour -= 24.f;
		AdvanceDay();
	}

	if (UWorld* World = GetWorld())
	{
		if (UAntilliaWindSubsystem* Wind = World->GetSubsystem<UAntilliaWindSubsystem>())
		{
			Wind->TimeScale = TimeScale;
		}
	}

	ApplyLighting();

	// Himmelslicht regelmaessig neu erfassen (falls nicht auf Real Time Capture gestellt)
	SkyRecaptureTimer -= DeltaSeconds;
	if (SkyLight && SkyRecaptureTimer <= 0.f)
	{
		SkyRecaptureTimer = 2.f;
		if (USkyLightComponent* SL = SkyLight->GetLightComponent())
		{
			if (!SL->bRealTimeCapture) SL->RecaptureSky();
		}
	}
}

void AAntilliaTimeOfDay::ApplyLighting()
{
	// 6 Uhr: Sonne am Horizont, 12 Uhr: hoechster Stand, 18 Uhr: Untergang.
	const float SunPitch = -(Hour - 6.f) / 12.f * 180.f;
	const float SunHeight = FMath::Sin(FMath::DegreesToRadians((Hour - 6.f) / 12.f * 180.f)); // >0 am Tag

	if (Sun)
	{
		Sun->SetActorRotation(FRotator(SunPitch, SunriseYaw, 0.f));
		if (UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			L->SetIntensity(SunLux * FMath::Clamp(SunHeight * 4.f + 0.15f, 0.f, 1.f));
		}
	}
	if (Moon)
	{
		Moon->SetActorRotation(FRotator(SunPitch + 180.f + 25.f, SunriseYaw + 20.f, 0.f));
		if (UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(Moon->GetLightComponent()))
		{
			L->SetIntensity(MoonLux * FMath::Clamp(-SunHeight * 4.f, 0.f, 1.f));
		}
	}
}

void AAntilliaTimeOfDay::AdvanceDay()
{
	static const int32 DaysInMonth[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
	++CampaignDay;
	if (++Day > DaysInMonth[Month - 1])
	{
		Day = 1;
		if (++Month > 12) { Month = 1; ++Year; }
	}
	OnNewDay.Broadcast(CampaignDay);
}

FText AAntilliaTimeOfDay::GetDateText() const
{
	static const TCHAR* Months[12] = { TEXT("Januar"), TEXT("Februar"), TEXT("März"), TEXT("April"), TEXT("Mai"), TEXT("Juni"),
		TEXT("Juli"), TEXT("August"), TEXT("September"), TEXT("Oktober"), TEXT("November"), TEXT("Dezember") };
	const int32 H = FMath::FloorToInt(Hour);
	const int32 M = FMath::FloorToInt((Hour - H) * 60.f);
	return FText::FromString(FString::Printf(TEXT("%d. %s %d, %02d:%02d"), Day, Months[Month - 1], Year, H, M));
}
