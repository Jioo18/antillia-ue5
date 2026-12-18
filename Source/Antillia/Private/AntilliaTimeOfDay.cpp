#include "AntilliaTimeOfDay.h"
#include "AntilliaWindSubsystem.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "GameFramework/PlayerController.h"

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

	// Automatische Bildschirmfotos fuer Tests:
	//   -AntilliaShot=Name [-AntilliaShotDelay=20] [-AntilliaShotEvery=30 -AntilliaShotCount=4]
	// Laeuft auch mit -RenderOffScreen (kein Fenster). Zeiten in Spielsekunden (slomo zaehlt mit).
	// Mehrere Bilder heissen Name_0, Name_1, ...; nach dem letzten beendet sich das Spiel.
	{
		static FString ShotName;
		static bool bShotParsed = false;
		static int32 ShotCount = 1, ShotsTaken = 0;
		static float ShotDelay = 20.f, ShotEvery = 30.f, ShotTime = 0.f;
		if (!bShotParsed)
		{
			bShotParsed = true;
			FParse::Value(FCommandLine::Get(), TEXT("AntilliaShot="), ShotName);
			FParse::Value(FCommandLine::Get(), TEXT("AntilliaShotDelay="), ShotDelay);
			FParse::Value(FCommandLine::Get(), TEXT("AntilliaShotEvery="), ShotEvery);
			FParse::Value(FCommandLine::Get(), TEXT("AntilliaShotCount="), ShotCount);
		}
		if (!ShotName.IsEmpty())
		{
			ShotTime += DeltaSeconds;
			if (ShotsTaken < ShotCount && ShotTime > ShotDelay + ShotsTaken * ShotEvery)
			{
				const FString File = ShotCount > 1 ? FString::Printf(TEXT("%s_%d"), *ShotName, ShotsTaken) : ShotName;
				if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
				{
					PC->ConsoleCommand(FString::Printf(TEXT("HighResShot 1600x900 filename=%s"), *File));
				}
				++ShotsTaken;
			}
			else if (ShotsTaken >= ShotCount && ShotTime > ShotDelay + (ShotCount - 1) * ShotEvery + 3.f)
			{
				FPlatformMisc::RequestExit(false);
			}
		}
	}

	Hour +=DeltaSeconds * TimeScale / FMath::Max(RealSecondsPerHour, 0.01f);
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
			// Tiefe Sonne: goldenes Abend- und Morgenlicht
			L->SetLightColor(FMath::Lerp(FLinearColor(1.f, 0.58f, 0.32f), FLinearColor::White, FMath::Clamp(SunHeight * 3.5f, 0.f, 1.f)));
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
	static const TCHAR* Months[12] = { TEXT("Januar"), TEXT("Februar"), TEXT("M\u00E4rz"), TEXT("April"), TEXT("Mai"), TEXT("Juni"),
		TEXT("Juli"), TEXT("August"), TEXT("September"), TEXT("Oktober"), TEXT("November"), TEXT("Dezember") };
	const int32 H = FMath::FloorToInt(Hour);
	const int32 M = FMath::FloorToInt((Hour - H) * 60.f);
	return FText::FromString(FString::Printf(TEXT("%d. %s %d, %02d:%02d"), Day, Months[Month - 1], Year, H, M));
}
