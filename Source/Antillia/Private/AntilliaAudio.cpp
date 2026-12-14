#include "AntilliaAudio.h"
#include "AntilliaShip.h"
#include "AntilliaTimeOfDay.h"
#include "AntilliaWindSubsystem.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/ReverbEffect.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformTime.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	constexpr float SoundSpeedCm = 34300.f; // Schall in Luft bei ~25 Grad: 343 m/s

	USoundBase* LoadSnd(const TCHAR* Name)
	{
		return LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Audio/%s.%s"), Name, Name));
	}
}

void UAntilliaAudio::Deinitialize()
{
	if (WavesComp) WavesComp->Stop();
	if (WindComp) WindComp->Stop();
	Super::Deinitialize();
}

bool UAntilliaAudio::EnsureLoaded()
{
	if (bLoaded) return true;
	if (bLoadFailed) return false;
	UWorld* W = GetWorld();
	if (!W || !W->IsGameWorld()) return false;

	auto Set = [](TArray<TObjectPtr<USoundBase>>& Out, std::initializer_list<const TCHAR*> Names)
	{
		for (const TCHAR* N : Names) if (USoundBase* S = LoadSnd(N)) Out.Add(S);
	};
	Set(CannonNear, { TEXT("S_Cannon_Near_1"), TEXT("S_Cannon_Near_2"), TEXT("S_Cannon_Near_3") });
	Set(CannonFar, { TEXT("S_Cannon_Far_1"), TEXT("S_Cannon_Far_2") });
	Set(Muskets, { TEXT("S_Musket_1"), TEXT("S_Musket_2") });
	Set(Whistles, { TEXT("S_Whistle_1"), TEXT("S_Whistle_2") });
	Set(WoodHits, { TEXT("S_WoodHit_1"), TEXT("S_WoodHit_2"), TEXT("S_WoodHit_3") });
	Set(Splashes, { TEXT("S_Splash_1"), TEXT("S_Splash_2") });
	Set(Clashes, { TEXT("S_Clash_1"), TEXT("S_Clash_2") });
	Set(Creaks, { TEXT("S_Creak_1"), TEXT("S_Creak_2"), TEXT("S_Creak_3") });
	Swivel = LoadSnd(TEXT("S_Swivel"));
	Bell = LoadSnd(TEXT("S_Bell"));
	WavesLoop = LoadSnd(TEXT("S_Waves_Loop"));
	WindLoop = LoadSnd(TEXT("S_Wind_Loop"));
	if (CannonNear.Num() == 0)
	{
		bLoadFailed = true;
		UE_LOG(LogTemp, Warning, TEXT("[Klang] Geraeusche fehlen (/Game/Audio, Scripts/import_sounds.py)"));
		return false;
	}

	// Ausbreitung: weiter Donner ist dumpf (Luft daempft die Hoehen) und hallt von Wasser und Kuesten wider
	auto MakeAtt = [this](float Inner, float Falloff, float LpfFar, float ReverbFar)
	{
		USoundAttenuation* A = NewObject<USoundAttenuation>(this);
		FSoundAttenuationSettings& S = A->Attenuation;
		S.bAttenuate = true;
		S.bSpatialize = true;
		S.AttenuationShape = EAttenuationShape::Sphere;
		S.AttenuationShapeExtents = FVector(Inner, 0.f, 0.f);
		S.FalloffDistance = Falloff;
		S.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
		S.dBAttenuationAtMax = -45.f;
		S.bAttenuateWithLPF = true;
		S.LPFRadiusMin = Inner;
		S.LPFRadiusMax = Inner + Falloff;
		S.LPFFrequencyAtMin = 20000.f;
		S.LPFFrequencyAtMax = LpfFar;
		S.bEnableReverbSend = true;
		S.ReverbWetLevelMin = 0.2f;
		S.ReverbWetLevelMax = ReverbFar;
		S.ReverbDistanceMin = Inner;
		S.ReverbDistanceMax = Inner + Falloff;
		return A;
	};
	AttCannon = MakeAtt(4000.f, 800000.f, 700.f, 0.9f);  // bis 8 km hoerbar
	AttImpact = MakeAtt(2500.f, 150000.f, 1500.f, 0.6f);
	AttSmall = MakeAtt(3000.f, 40000.f, 2500.f, 0.4f);

	// Hall ueber offenem Wasser: wenige fruehe Reflexionen, langer, duenner Nachhall
	SeaReverb = NewObject<UReverbEffect>(this);
	SeaReverb->Density = 0.3f;
	SeaReverb->Diffusion = 0.6f;
	SeaReverb->Gain = 0.4f;
	SeaReverb->GainHF = 0.45f;
	SeaReverb->DecayTime = 3.2f;
	SeaReverb->DecayHFRatio = 0.5f;
	SeaReverb->ReflectionsGain = 0.05f;
	SeaReverb->ReflectionsDelay = 0.06f;
	SeaReverb->LateGain = 1.1f;
	SeaReverb->LateDelay = 0.12f;
	bLoaded = true;
	UE_LOG(LogTemp, Display, TEXT("[Klang] %d Geraeusche geladen"), CannonNear.Num() + CannonFar.Num() + Muskets.Num() + Whistles.Num() + WoodHits.Num() + Splashes.Num() + Clashes.Num() + Creaks.Num() + 4);
	return true;
}

const TCHAR* UAntilliaAudio::GroupName(int32 G)
{
	static const TCHAR* N[GNum] = { TEXT("Gesamt"), TEXT("Kanonen"), TEXT("Effekte"), TEXT("Umgebung") };
	return G >= 0 && G < GNum ? N[G] : TEXT("?");
}

void UAntilliaAudio::LoadUserVol()
{
	bUserVolLoaded = true;
	for (int32 G = 0; G < GNum; ++G)
	{
		float V = 1.f;
		if (GConfig && GConfig->GetFloat(TEXT("Antillia.Klang"), GroupName(G), V, GGameUserSettingsIni)) UserVol[G] = FMath::Clamp(V, 0.f, 1.5f);
	}
	// Test: -AntilliaVol=Gesamt_Kanonen_Effekte_Umgebung (z. B. 0.8_1_1_0.5)
	FString S;
	TArray<FString> Pp;
	if (FParse::Value(FCommandLine::Get(), TEXT("AntilliaVol="), S) && S.ParseIntoArray(Pp, TEXT("_")) == GNum)
		for (int32 G = 0; G < GNum; ++G) UserVol[G] = FMath::Clamp(FCString::Atof(*Pp[G]), 0.f, 1.5f);
	UE_LOG(LogTemp, Display, TEXT("[Klang] Regler: Gesamt %.0f %%, Kanonen %.0f %%, Effekte %.0f %%, Umgebung %.0f %%"), UserVol[0] * 100.f, UserVol[1] * 100.f, UserVol[2] * 100.f, UserVol[3] * 100.f);
}

void UAntilliaAudio::SetUserVol(int32 G, float V)
{
	if (G < 0 || G >= GNum) return;
	if (!bUserVolLoaded) LoadUserVol();
	UserVol[G] = FMath::Clamp(FMath::RoundToFloat(V * 20.f) / 20.f, 0.f, 1.5f);
	if (GConfig)
	{
		GConfig->SetFloat(TEXT("Antillia.Klang"), GroupName(G), UserVol[G], GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	UE_LOG(LogTemp, Display, TEXT("[Klang] %s: %.0f %%"), GroupName(G), UserVol[G] * 100.f);
}

bool UAntilliaAudio::GetListener(FVector& Out) const
{
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	if (!PC) return false;
	if (PC->PlayerCameraManager) { Out = PC->PlayerCameraManager->GetCameraLocation(); return true; }
	if (APawn* P = PC->GetPawn()) { Out = P->GetActorLocation(); return true; }
	return false;
}

USoundBase* UAntilliaAudio::Pick(const TArray<TObjectPtr<USoundBase>>& Set) const
{
	return Set.Num() ? Set[FMath::RandRange(0, Set.Num() - 1)].Get() : nullptr;
}

void UAntilliaAudio::Queue(USoundBase* Sound, const FVector& Loc, float Volume, float Pitch, USoundAttenuation* Att, bool bDelayBySound, bool bCannon)
{
	if (!Sound) return;
	FPending P;
	P.Sound = Sound;
	P.Loc = Loc;
	P.Volume = Volume;
	P.Pitch = Pitch;
	P.Att = Att;
	P.bCannon = bCannon;
	P.Group = bCannon ? GCannon : GEffects;
	FVector L;
	if (bDelayBySound && GetListener(L)) P.Delay = (float)FVector::Dist(L, Loc) / SoundSpeedCm;
	Pending.Add(P);
}

void UAntilliaAudio::PlayCannon(const FVector& Loc, float Pounds)
{
	if (!EnsureLoaded()) return;
	FVector L;
	const float Dist = GetListener(L) ? (float)FVector::Dist(L, Loc) : 0.f;
	// Grosse Kaliber tiefer und lauter. Ueber 1,2 km die dumpfe, rollende Fassung.
	const float Size = FMath::Clamp(Pounds / 24.f, 0.2f, 1.6f);
	const float Pitch = FMath::Clamp(1.15f - 0.25f * Size, 0.75f, 1.2f) * FMath::FRandRange(0.94f, 1.06f);
	const float Vol = CannonVol * FMath::Clamp(0.55f + 0.35f * Size, 0.5f, 1.1f);
	Queue(Dist > 120000.f ? Pick(CannonFar) : Pick(CannonNear), Loc, Vol, Pitch, AttCannon, true, true);
}

void UAntilliaAudio::PlayImpact(const FVector& Loc, bool bWater, float Pounds)
{
	if (!EnsureLoaded()) return;
	const float Size = FMath::Clamp(Pounds / 24.f, 0.2f, 1.5f);
	Queue(bWater ? Pick(Splashes) : Pick(WoodHits), Loc, ImpactVol * (0.6f + 0.4f * Size), FMath::Clamp(1.2f - 0.3f * Size, 0.8f, 1.2f) * FMath::FRandRange(0.92f, 1.08f), AttImpact, true);
}

void UAntilliaAudio::PlayMusket(const FVector& Loc, bool bSwivel)
{
	if (!EnsureLoaded()) return;
	// Viele Schuesse kurz nacheinander: nicht jeden einzeln abspielen (Stimmen sparen), Rest geht im Laerm unter
	if (MusketInWindow >= 6) return;
	MusketInWindow++;
	Queue(bSwivel ? Swivel.Get() : Pick(Muskets), Loc, MusketVol * (bSwivel ? 1.3f : 1.f), FMath::FRandRange(0.88f, 1.12f), AttSmall, true);
}

void UAntilliaAudio::PlayClash(const FVector& Loc)
{
	if (!EnsureLoaded()) return;
	Queue(Pick(Clashes), Loc, ClashVol, FMath::FRandRange(0.85f, 1.2f), AttSmall, true);
}

void UAntilliaAudio::PlayWhistle(const FVector& Loc)
{
	if (!EnsureLoaded()) return;
	Queue(Pick(Whistles), Loc, WhistleVol, FMath::FRandRange(0.85f, 1.15f), AttSmall, false);
}

void UAntilliaAudio::Tick(float DeltaTime)
{
	UWorld* W = GetWorld();
	if (!W || !W->IsGameWorld() || !EnsureLoaded()) return;
	if (!bUserVolLoaded) LoadUserVol();

	// Hall einschalten (einmal)
	if (!bReverbOn && SeaReverb)
	{
		bReverbOn = true;
		UGameplayStatics::ActivateReverbEffect(W, SeaReverb, TEXT("OffeneSee"), 1.f, 0.7f, 1.f);
	}

	CannonWindow -= DeltaTime;
	if (CannonWindow <= 0.f) { CannonWindow = 0.12f; CannonInWindow = 0; }
	MusketWindow -= DeltaTime;
	if (MusketWindow <= 0.f) { MusketWindow = 0.25f; MusketInWindow = 0; }

	// Verzoegerte Geraeusche abspielen. Eine Breitseite sind 20-50 Schuesse in wenigen Sekunden: hoechstens
	// 4 Donner je 0,12 s einzeln, die uebrigen machen die Gespielten lauter (sie verschmelzen ohnehin).
	float Boost = 0.f;
	for (int32 i = Pending.Num() - 1; i >= 0; --i)
	{
		FPending& P = Pending[i];
		P.Delay -= DeltaTime;
		if (P.Delay > 0.f) continue;
		if (P.bCannon)
		{
			if (CannonInWindow >= 4) { Boost += 0.15f; Pending.RemoveAt(i); continue; }
			CannonInWindow++;
		}
		UGameplayStatics::PlaySoundAtLocation(W, P.Sound, P.Loc, FMath::Min(P.Volume * (1.f + (P.bCannon ? Boost : 0.f)), 1.25f) * Gain(P.Group), P.Pitch, 0.f, P.Att);
		NumPlayed++;
		Pending.RemoveAt(i);
	}

	UpdateAmbience(DeltaTime);

	LogTimer += DeltaTime;
	if (LogTimer > 20.f)
	{
		LogTimer = 0.f;
		UE_LOG(LogTemp, Display, TEXT("[Klang] %d Geraeusche gespielt, %d warten (Schall unterwegs), Wellen %.2f, Wind %.2f"),
			NumPlayed, Pending.Num(), WavesComp ? WavesComp->VolumeMultiplier : 0.f, WindComp ? WindComp->VolumeMultiplier : 0.f);
	}
}

void UAntilliaAudio::UpdateAmbience(float Dt)
{
	UWorld* W = GetWorld();
	APlayerController* PC = W->GetFirstPlayerController();
	AAntilliaShip* Ship = PC ? Cast<AAntilliaShip>(PC->GetPawn()) : nullptr;
	if (!Ship) return;
	const UAntilliaWindSubsystem* Wind = W->GetSubsystem<UAntilliaWindSubsystem>();
	const float WindKn = Wind ? Wind->GetWindKnots() : 12.f;
	const float Kn = FMath::Abs(Ship->SpeedKnots);

	// Wellen am Rumpf: lauter und heller mit mehr Fahrt und Seegang
	if (!WavesComp && WavesLoop)
	{
		WavesComp = UGameplayStatics::CreateSound2D(W, WavesLoop, 0.1f, 1.f, 0.f, nullptr, false, false);
		if (WavesComp) WavesComp->Play();
	}
	if (WavesComp)
	{
		WavesComp->SetVolumeMultiplier(Gain(GAmbient) * WavesVol * FMath::Clamp(0.25f + Kn * 0.07f + WindKn * 0.01f, 0.2f, 1.3f));
		WavesComp->SetPitchMultiplier(FMath::Clamp(0.85f + Kn * 0.025f, 0.85f, 1.2f));
	}
	// Wind in der Takelage: mit der Windstaerke, bei Sturm hoeher (die Wanten singen)
	if (!WindComp && WindLoop)
	{
		WindComp = UGameplayStatics::CreateSound2D(W, WindLoop, 0.1f, 1.f, 0.f, nullptr, false, false);
		if (WindComp) WindComp->Play();
	}
	if (WindComp)
	{
		WindComp->SetVolumeMultiplier(Gain(GAmbient) * WindVol * FMath::Clamp(WindKn / 20.f, 0.08f, 1.5f));
		WindComp->SetPitchMultiplier(FMath::Clamp(0.8f + WindKn / 60.f, 0.8f, 1.35f));
	}

	// Knarzen der Hoelzer: haeufiger bei Seegang, Kraengung und Wind
	CreakTimer -= Dt;
	if (CreakTimer <= 0.f)
	{
		const float Work = 0.4f + FMath::Abs(Ship->Heel) / 8.f + WindKn / 25.f;
		CreakTimer = FMath::FRandRange(3.f, 10.f) / FMath::Max(Work, 0.3f);
		const FVector Ext = Ship->GetHullSizeCm();
		const FVector P = Ship->GetActorLocation() + Ship->GetActorForwardVector() * FMath::FRandRange(-0.4f, 0.4f) * Ext.X + FVector(0.f, 0.f, Ship->GetDeckHeightCm() * FMath::FRandRange(0.f, 1.5f));
		UGameplayStatics::PlaySoundAtLocation(W, Pick(Creaks), P, Gain(GAmbient) * CreakVol * FMath::FRandRange(0.6f, 1.f) * FMath::Clamp(Work, 0.5f, 1.4f), FMath::FRandRange(0.8f, 1.2f), 0.f, AttSmall);
		NumPlayed++;
	}

	// Glasen: alle halbe Stunde die Schiffsglocke, 1 bis 8 Glasen je Wache, paarweise angeschlagen
	// (Ding-ding, Pause, ding-ding ...). Die Spielzeit laeuft schnell (1 Stunde = 20 s): darum hoechstens
	// einmal je 45 s wirklich laeuten, sonst bimmelt es ohne Pause.
	for (TActorIterator<AAntilliaTimeOfDay> It(W); It; ++It)
	{
		const int32 Half = FMath::FloorToInt(It->Hour * 2.f);
		if (LastHalfHour >= 0 && Half != LastHalfHour && FPlatformTime::Seconds() - LastBellReal > 45.0)
		{
			int32 Glasen = Half % 8;
			if (Glasen == 0) Glasen = 8;
			LastBellReal = FPlatformTime::Seconds();
			float T = 0.2f;
			for (int32 k = 0; k < Glasen; ++k) { BellStrikes.Add(T); T += (k % 2 == 0) ? 0.38f : 1.05f; }
			UE_LOG(LogTemp, Display, TEXT("[Klang] %d Glasen (%.1f Uhr)"), Glasen, It->Hour);
		}
		LastHalfHour = Half;
		break;
	}
	for (int32 i = BellStrikes.Num() - 1; i >= 0; --i)
	{
		BellStrikes[i] -= Dt;
		if (BellStrikes[i] > 0.f) continue;
		BellStrikes.RemoveAt(i);
		const FVector P = Ship->GetActorLocation() + Ship->GetActorForwardVector() * Ship->GetHullSizeCm().X * 0.3f + FVector(0.f, 0.f, Ship->GetDeckHeightCm() + 200.f);
		UGameplayStatics::PlaySoundAtLocation(W, Bell, P, Gain(GAmbient) * BellVol, FMath::FRandRange(0.99f, 1.01f), 0.f, AttSmall);
		NumPlayed++;
	}
}
