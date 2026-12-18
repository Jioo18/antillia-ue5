#include "AntilliaYardPreview.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

AAntilliaYardPreview::AAntilliaYardPreview()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Ship = CreateDefaultSubobject<UAntilliaShipGenerator>(TEXT("Ship"));
	Ship->SetupAttachment(Root);
	Ship->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Capture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("Capture"));
	Capture->SetupAttachment(Root);
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	Capture->FOVAngle = 34.f;
	// Feste Belichtung: eine Aufnahme ohne Vorgeschichte stellt sich sonst erst ueber Sekunden ein
	Capture->PostProcessSettings.bOverride_AutoExposureMethod = true;
	Capture->PostProcessSettings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
	Capture->PostProcessSettings.bOverride_AutoExposureBias = true;
	Capture->PostProcessSettings.AutoExposureBias = 1.0f; // EV100 passend zur Sonne von 10 Lux
	Capture->PostProcessSettings.bOverride_MotionBlurAmount = true;
	Capture->PostProcessSettings.MotionBlurAmount = 0.f;
	Capture->ShowFlags.SetFog(false);
	Capture->ShowFlags.SetVolumetricFog(false);
	SetActorHiddenInGame(false);
}

UTextureRenderTarget2D* AAntilliaYardPreview::Show(const FString& Key, const FShipBuildParams& Params, const FVector& Where)
{
	if (!Target)
	{
		Target = NewObject<UTextureRenderTarget2D>(this);
		Target->RenderTargetFormat = RTF_RGBA8_SRGB;
		Target->ClearColor = FLinearColor(0.30f, 0.42f, 0.55f, 1.f);
		Target->InitAutoFormat(1280, 640);
		Capture->TextureTarget = Target;
		Capture->ShowOnlyActors.Add(this);
	}
	if (Key != BuiltKey)
	{
		BuiltKey = Key;
		SetActorLocation(Where);
		if (!Ship->WoodMaterial) Ship->WoodMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_ShipWood.M_ShipWood"));
		if (!Ship->HullMaterial) Ship->HullMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_ShipHull.M_ShipHull"));
		if (!Ship->SailMaterial) Ship->SailMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_SailCloth.M_SailCloth"));
		if (!Ship->SailMaterial) Ship->SailMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Sail.M_Sail"));
		if (!Ship->FlagMaterial) Ship->FlagMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Flag.M_Flag"));
		Ship->BuildShip(Params);
		// Segel gesetzt, Wind schraeg von achtern: so sieht man Rumpf und Takelage
		Ship->UpdateSails(0.f, 0.8f, 1.f, 150.f);
		LengthCm = Params.Length * 100.f;
		MastCm = Ship->GetMastCount() > 0 ? Ship->GetMastHeight(0) : Params.Length * 80.f;
		for (int32 i = 1; i < Ship->GetMastCount(); ++i) MastCm = FMath::Max(MastCm, Ship->GetMastHeight(i));
	}
	LastShown = GetWorld()->GetTimeSeconds();
	return Target;
}

void AAntilliaYardPreview::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Target || GetWorld()->GetTimeSeconds() - LastShown > 0.3f) return;
	// Langsam drehen; Kamera leicht erhoeht, Abstand nach Laenge und Masthoehe
	Spin = FMath::Fmod(Spin + DeltaSeconds * 14.f, 360.f);
	Ship->SetRelativeRotation(FRotator(0.f, Spin, 0.f));
	const float Size = FMath::Max(LengthCm * 0.62f, MastCm * 0.72f);
	const float Dist = Size / FMath::Tan(FMath::DegreesToRadians(Capture->FOVAngle * 0.5f)) * 1.3f;
	const FVector Look(0.f, 0.f, MastCm * 0.36f);
	const FVector Eye = Look + FRotator(3.f, 0.f, 0.f).Vector() * -Dist; // fast auf Augenhoehe: dahinter steht der Himmel, nicht die Tiefe unter dem Horizont
	Capture->SetRelativeLocation(Eye);
	Capture->SetRelativeRotation((Look - Eye).Rotation());
	Capture->CaptureScene();
}
