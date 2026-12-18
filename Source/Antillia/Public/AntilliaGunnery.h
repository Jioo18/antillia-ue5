// Batterien eines Schiffs: Laden, Munitionsart, gestaffelte Breitseiten, Richten auf Entfernung,
// Streuung nach Seegang und Mannschaft. KI-Schiffe feuern selbststaendig, wenn ein Gegner querab liegt.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AntilliaTypes.h"
#include "AntilliaGunnery.generated.h"

class AAntilliaShip;
class AActor;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnGunFired, FVector, Muzzle, FVector, Direction, float, Pounds, AActor*, Ship);

UCLASS(ClassGroup = (Antillia), meta = (BlueprintSpawnableComponent))
class ANTILLIA_API UAntilliaGunnery : public UActorComponent
{
	GENERATED_BODY()

public:
	UAntilliaGunnery();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	void Setup(AAntilliaShip* InShip, float InPounds, int32 InGunsPerSide);

	/** Breitseite: Side -1 Backbord, +1 Steuerbord. Target optional (Weltpunkt) fuer die Rohrerhoehung. */
	UFUNCTION(BlueprintCallable, Category = "Antillia|Gefecht") void FireBroadside(int32 Side, FVector TargetWorld, bool bHasTarget);
	/** Munition wechseln: die geladenen Kanonen werden neu geladen */
	UFUNCTION(BlueprintCallable, Category = "Antillia|Gefecht") void SetAmmo(EAmmoType NewAmmo);

	/** Anteil geladener Kanonen einer Seite (0..1) */
	UFUNCTION(BlueprintPure, Category = "Antillia|Gefecht") float GetLoadedFraction(int32 Side) const;
	/** Sekunden bis die Seite wieder ganz geladen ist */
	UFUNCTION(BlueprintPure, Category = "Antillia|Gefecht") float GetReloadRemaining(int32 Side) const;
	UFUNCTION(BlueprintPure, Category = "Antillia|Gefecht") FString GetStatusText() const;
	/** Naechstes feindliches Schiff querab der Seite, das in Reichweite ist */
	AAntilliaShip* FindTarget(int32 Side, float MaxRangeCm) const;
	/** Bevorzugtes Ziel (Angriffsbefehl im Flottenkommando) */
	TWeakObjectPtr<AAntilliaShip> PreferTarget;

	/** Kaliber der Hauptbatterie (Pfund) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Gefecht") float Pounds = 12.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Gefecht") EAmmoType Ammo = EAmmoType::Round;
	/** KI feuert selbst, sobald ein Gegner querab in Reichweite liegt */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Gefecht") bool bAutoFire = false;
	/** Feuer eroeffnen ab dieser Entfernung (cm). Historisch meist unter 500 m, oft "auf Pistolenschussweite". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Gefecht") float OpenFireRange = 60000.f;
	/** Muendungsgeschwindigkeit (cm/s); Rundkugel volle Ladung ~ 450 m/s */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Gefecht") float MuzzleVelocity = 45000.f;
	/** Ausbildung der Geschuetzmannschaften (0.5 Rekruten .. 1.3 Veteranen); beeinflusst Ladezeit und Streuung */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antillia|Gefecht") float Drill = 1.f;

	UPROPERTY(BlueprintAssignable, Category = "Antillia|Gefecht") FOnGunFired OnGunFired;

private:
	struct FGun
	{
		float Reload = 0.f; // Sekunden bis geladen, 0 = geladen
		EAmmoType Loaded = EAmmoType::Round;
	};
	TArray<FGun> PortGuns, StarboardGuns;
	struct FPendingShot
	{
		int32 Side = 1;
		int32 Index = 0;
		float Delay = 0.f;
		FVector Target = FVector::ZeroVector;
		bool bHasTarget = false;
	};
	TArray<FPendingShot> Pending;

	TObjectPtr<AAntilliaShip> Ship;
	float AutoCheck = 0.f;

public:
	float BaseReloadSeconds() const;
private:
	void FireGun(const FPendingShot& Shot);
	TArray<FGun>& GunsFor(int32 Side) { return Side > 0 ? StarboardGuns : PortGuns; }
	const TArray<FGun>& GunsFor(int32 Side) const { return Side > 0 ? StarboardGuns : PortGuns; }
};
