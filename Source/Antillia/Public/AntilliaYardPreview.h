// Werft-Vorschau: baut den gewaehlten Entwurf mit der Werft im Code und filmt ihn drehend in eine Textur,
// die der Hafenbildschirm zeigt. Steht hoch ueber dem Hafen; die Aufnahme zeigt nur dieses Schiff vor dem Himmel.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AntilliaShipGenerator.h"
#include "AntilliaYardPreview.generated.h"

class USceneCaptureComponent2D;
class UTextureRenderTarget2D;

UCLASS()
class ANTILLIA_API AAntilliaYardPreview : public AActor
{
	GENERATED_BODY()

public:
	AAntilliaYardPreview();
	virtual void Tick(float DeltaSeconds) override;

	/** Jedes Bild aufrufen, solange die Vorschau zu sehen ist; baut neu, wenn sich der Schluessel aendert */
	UTextureRenderTarget2D* Show(const FString& Key, const FShipBuildParams& Params, const FVector& Where);

	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UAntilliaShipGenerator> Ship;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneCaptureComponent2D> Capture;
	UPROPERTY() TObjectPtr<UTextureRenderTarget2D> Target;

private:
	FString BuiltKey;
	float Spin = 210.f;
	float LastShown = -10.f;
	float LengthCm = 3000.f;
	float MastCm = 2500.f;
};
