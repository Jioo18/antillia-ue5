// Klang: Kanonendonner (mit Schallverzoegerung und Hall), Kugelpfeifen, Einschlaege, Musketen beim Entern,
// Wellen am Rumpf, Wind in der Takelage, Knarzen der Hoelzer und Glasen (Schiffsglocke).
// Alle Geraeusche sind prozedural erzeugt (Tools/gen_sounds.ps1, eigene Arbeit), importiert nach /Game/Audio.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AntilliaAudio.generated.h"

class USoundBase;
class USoundAttenuation;
class UAudioComponent;
class UReverbEffect;

UCLASS()
class ANTILLIA_API UAntilliaAudio : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UAntilliaAudio, STATGROUP_Tickables); }
	virtual void Deinitialize() override;

	/** Kanone feuert (Kaliber in Pfund). Der Donner kommt mit Schallgeschwindigkeit an: 1 km = knapp 3 s. */
	void PlayCannon(const FVector& Loc, float Pounds);
	/** Einschlag in Holz oder Wasser */
	void PlayImpact(const FVector& Loc, bool bWater, float Pounds);
	/** Muskete oder Drehbasse */
	void PlayMusket(const FVector& Loc, bool bSwivel);
	/** Klingen im Nahkampf */
	void PlayClash(const FVector& Loc);
	/** Kugel fliegt nah vorbei */
	void PlayWhistle(const FVector& Loc);

	/** Ort des Zuhoerers (Kamera des Spielers) */
	bool GetListener(FVector& Out) const;

	/** Lautstaerken der Gruppen (Mischung) */
	float CannonVol = 0.9f, ImpactVol = 0.75f, WhistleVol = 0.7f, MusketVol = 0.45f, ClashVol = 0.3f;
	float WavesVol = 0.45f, WindVol = 0.35f, CreakVol = 0.35f, BellVol = 0.55f;

	/** Lautstaerke-Regler des Spielers (0..1,5): Gesamt, Kanonen, Effekte (Einschlaege, Pfeifen, Musketen, Klingen),
	 *  Umgebung (Wellen, Wind, Knarzen, Glocke). Gespeichert in GameUserSettings.ini. */
	enum EGroup : int32 { GMaster = 0, GCannon = 1, GEffects = 2, GAmbient = 3, GNum = 4 };
	void SetUserVol(int32 G, float V);
	float GetUserVol(int32 G) const { return G >= 0 && G < GNum ? UserVol[G] : 1.f; }
	static const TCHAR* GroupName(int32 G);

	/** Zaehler fuer Tests */
	int32 NumPlayed = 0;

private:
	struct FPending
	{
		TObjectPtr<USoundBase> Sound = nullptr;
		FVector Loc = FVector::ZeroVector;
		float Volume = 1.f;
		float Pitch = 1.f;
		float Delay = 0.f;
		bool bCannon = false;
		int32 Group = GEffects;
		TObjectPtr<USoundAttenuation> Att = nullptr;
	};
	TArray<FPending> Pending;

	bool EnsureLoaded();
	void Queue(USoundBase* Sound, const FVector& Loc, float Volume, float Pitch, USoundAttenuation* Att, bool bDelayBySound, bool bCannon = false);
	USoundBase* Pick(const TArray<TObjectPtr<USoundBase>>& Set) const;
	void UpdateAmbience(float Dt);

	bool bLoaded = false, bLoadFailed = false;
	UPROPERTY() TArray<TObjectPtr<USoundBase>> CannonNear;
	UPROPERTY() TArray<TObjectPtr<USoundBase>> CannonFar;
	UPROPERTY() TArray<TObjectPtr<USoundBase>> Muskets;
	UPROPERTY() TArray<TObjectPtr<USoundBase>> Whistles;
	UPROPERTY() TArray<TObjectPtr<USoundBase>> WoodHits;
	UPROPERTY() TArray<TObjectPtr<USoundBase>> Splashes;
	UPROPERTY() TArray<TObjectPtr<USoundBase>> Clashes;
	UPROPERTY() TArray<TObjectPtr<USoundBase>> Creaks;
	UPROPERTY() TObjectPtr<USoundBase> Swivel;
	UPROPERTY() TObjectPtr<USoundBase> Bell;
	UPROPERTY() TObjectPtr<USoundBase> WavesLoop;
	UPROPERTY() TObjectPtr<USoundBase> WindLoop;
	UPROPERTY() TObjectPtr<USoundAttenuation> AttCannon;
	UPROPERTY() TObjectPtr<USoundAttenuation> AttImpact;
	UPROPERTY() TObjectPtr<USoundAttenuation> AttSmall;
	UPROPERTY() TObjectPtr<UAudioComponent> WavesComp;
	UPROPERTY() TObjectPtr<UAudioComponent> WindComp;
	UPROPERTY() TObjectPtr<UReverbEffect> SeaReverb;

	float CannonWindow = 0.f; int32 CannonInWindow = 0;
	float MusketWindow = 0.f; int32 MusketInWindow = 0;
	float CreakTimer = 4.f;
	int32 LastHalfHour = -1;
	double LastBellReal = -1000.0;
	TArray<float> BellStrikes;
	float LogTimer = 0.f;
	float UserVol[GNum] = { 1.f, 1.f, 1.f, 1.f };
	bool bUserVolLoaded = false;
	void LoadUserVol();
	/** Wirkfaktor einer Gruppe (Gesamt mal Gruppe) */
	float Gain(int32 G) const { return UserVol[GMaster] * UserVol[G]; }
	bool bReverbOn = false;
};
