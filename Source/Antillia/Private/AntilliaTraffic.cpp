#include "AntilliaTraffic.h"
#include "AntilliaBattle.h"
#include "AntilliaShip.h"
#include "AntilliaPort.h"
#include "AntilliaWorldTerrain.h"
#include "AntilliaShipDamage.h"
#include "AntilliaTypes.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

AAntilliaTraffic::AAntilliaTraffic()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AAntilliaTraffic::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Timer -= DeltaSeconds;
	if (Timer > 0.f) return;
	Timer = 4.f;
	// Im geladenen Gefecht kein weiterer Seeverkehr
	if (const UAntilliaBattle* B = GetGameInstance() ? GetGameInstance()->GetSubsystem<UAntilliaBattle>() : nullptr; B && B->bActive) return;

	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	APawn* Player = PC ? PC->GetPawn() : nullptr;
	if (!Player) return;
	const FVector P = Player->GetActorLocation();

	// Ferne entfernen (nicht im Gefecht mit dem Spieler)
	for (int32 i = Spawned.Num() - 1; i >= 0; --i)
	{
		AAntilliaShip* S = Spawned[i].Get();
		if (!S) { Spawned.RemoveAt(i); continue; }
		if (FVector::Dist2D(S->GetActorLocation(), P) > Despawn) { S->Destroy(); Spawned.RemoveAt(i); }
	}
	// Test: -AntilliaPirateNear setzt als erstes einen Piraten 2-3 km vom Spieler
	static const bool bPirateNear = FParse::Param(FCommandLine::Get(), TEXT("AntilliaPirateNear"));
	if (bPirateNear && !bPirateNearDone) { bPirateNearDone = SpawnOne(P, TEXT("Pirate"), 80000.f, 110000.f); return; }
	if (Spawned.Num() < MaxShips) SpawnOne(P);
}

bool AAntilliaTraffic::SpawnOne(const FVector& Around, FName ForceRole, float MinR, float MaxR)
{
	AAntilliaWorldTerrain* Terrain = nullptr;
	for (TActorIterator<AAntilliaWorldTerrain> It(GetWorld()); It; ++It) { Terrain = *It; break; }
	UDataTable* Designs = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DT_ShipDesigns.DT_ShipDesigns"));
	UDataTable* Classes = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DT_Ships.DT_Ships"));
	UDataTable* Woods = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DT_Woods.DT_Woods"));
	if (!Terrain || !Designs || !Classes) return false;

	// Ort: offenes Wasser ausser Sicht
	FVector2D Spot;
	bool bFound = false;
	for (int32 Try = 0; Try < 12 && !bFound; ++Try)
	{
		const float A = FMath::FRandRange(0.f, 2.f * PI);
		const float R = FMath::FRandRange(MinR > 0.f ? MinR : SpawnMin, MaxR > 0.f ? MaxR : SpawnMax);
		Spot = FVector2D(Around.X, Around.Y) + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R;
		bFound = Terrain->GetHeightAt(Spot) < Terrain->SeaLevel - 1500.f;
	}
	if (!bFound) return false;

	// Nation: Hafen in der Naehe des Ortes
	FName Nat = TEXT("ESP");
	float BestD = TNumericLimits<float>::Max();
	for (TActorIterator<AAntilliaPort> It(GetWorld()); It; ++It)
	{
		const float D = (float)FVector2D::Distance(FVector2D(It->GetActorLocation().X, It->GetActorLocation().Y), Spot);
		if (D < BestD && It->Nation != TEXT("PIR")) { BestD = D; Nat = It->Nation; }
	}

	// Rolle und passender Entwurf (Haendler: Ostindienfahrer, Fleuten, Briggs, Schoner; Patrouille: Kriegsschiffe;
	// Piraten: kleine schnelle Schiffe unter schwarzer Flagge)
	const float Roll = FMath::FRand();
	const FName NewRole = !ForceRole.IsNone() ? ForceRole : Roll < TraderShare ? FName(TEXT("Trader")) : (Roll < TraderShare + PirateShare ? FName(TEXT("Pirate")) : FName(TEXT("Patrol")));
	TArray<FName> Pick;
	for (const FName& Key : Designs->GetRowNames())
	{
		const FShipDesignRow* D = Designs->FindRow<FShipDesignRow>(Key, TEXT("Traffic"));
		if (!D) continue;
		const FString Cls = D->ShipClass.ToString();
		if (NewRole == TEXT("Trader"))
		{
			if ((Cls == TEXT("indiaman") || Cls == TEXT("schooner") || Cls == TEXT("brig") || Cls == TEXT("sloop") || Cls == TEXT("brigantine")) && D->Nation != TEXT("PIR")) Pick.Add(Key);
		}
		else if (NewRole == TEXT("Pirate"))
		{
			// Piraten fuhren gekaperte, schnelle Schiffe mit 12-24 Kanonen (6-12 je Seite); Schaluppen mit 4-6 Kanonen
			// waren zu harmlos. Die grossen Piratenschiffe (Queen Anne's Revenge, Royal Fortune) nur selten.
			const bool bSmallWar = (Cls == TEXT("sloop") || Cls == TEXT("schooner") || Cls == TEXT("corvette") || Cls == TEXT("brig") || Cls == TEXT("brigantine")) && D->Guns >= 12 && D->Guns <= 24;
			const bool bFamous = D->Nation == TEXT("PIR") && D->Guns > 24 && FMath::FRand() < 0.25f;
			if (bSmallWar || bFamous) Pick.Add(Key);
		}
		else
		{
			// Patrouille: Fregatten und kleinere Kriegsschiffe der Nation, selten ein Linienschiff
			if (D->Nation == Nat && (Cls == TEXT("frigate") || Cls == TEXT("corvette") || Cls == TEXT("brig") || Cls == TEXT("fourth") || (Cls == TEXT("third") && FMath::FRand() < 0.3f))) Pick.Add(Key);
		}
	}
	if (Pick.Num() == 0)
	{
		for (const FName& Key : Designs->GetRowNames())
		{
			const FShipDesignRow* D = Designs->FindRow<FShipDesignRow>(Key, TEXT("Traffic"));
			if (D && (D->ShipClass == TEXT("frigate") || D->ShipClass == TEXT("corvette"))) Pick.Add(Key);
		}
	}
	if (Pick.Num() == 0) return false;
	// Haendler bevorzugt aus der Nation der Gegend; kein Entwurf doppelt auf See (zweimal HMS Bellona)
	TSet<FName> InUse;
	for (TActorIterator<AAntilliaShip> It(GetWorld()); It; ++It) InUse.Add(It->ShipDesign); // auch das Spielerschiff
	TArray<FName> Local, Free;
	for (const FName& K : Pick)
	{
		if (InUse.Contains(K)) continue;
		Free.Add(K);
		const FShipDesignRow* D = Designs->FindRow<FShipDesignRow>(K, TEXT("Traffic"));
		if (D && D->Nation == Nat) Local.Add(K);
	}
	if (NewRole == TEXT("Trader") && Local.Num() > 0 && FMath::FRand() < 0.7f) Pick = Local;
	else if (Free.Num() > 0) Pick = Free;
	const FName Design = Pick[FMath::RandRange(0, Pick.Num() - 1)];

	const FTransform Xf(FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f), FVector(Spot.X, Spot.Y, Terrain->SeaLevel));
	AAntilliaShip* S = GetWorld()->SpawnActorDeferred<AAntilliaShip>(AAntilliaShip::StaticClass(), Xf, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!S) return false;
	S->AutoPossessPlayer = EAutoReceiveInput::Disabled;
	S->AutoPossessAI = EAutoPossessAI::Disabled;
	S->ShipTable = Classes;
	S->WoodTable = Woods;
	S->DesignTable = Designs;
	S->ShipDesign = Design;
	S->ShipRole = NewRole;
	// Haendler fahren unter der Flagge ihres Entwurfs (USS Syren unter spanischer Flagge passte nicht); Piraten unter Schwarz
	S->ForceNation = NewRole == TEXT("Pirate") ? FName(TEXT("PIR")) : NAME_None;
	S->bAutoFire = NewRole != TEXT("Trader");
	S->bShowDebugHud = false;
	S->Team = 0;
	S->bAlwaysGenerate = true;
	S->FinishSpawning(Xf);
	// Seltenheit und Ausruestung: Piraten und Patrouillen haben oefter gute Teile
	S->RollLoot(NewRole == TEXT("Trader") ? 0.f : 0.35f);
	if (NewRole == TEXT("Trader"))
	{
		// Haendler fuehren leichte Bewaffnung und ruhigen Kurs
		S->Sails = ESailSetting::Full;
	}
	if (NewRole == TEXT("Pirate"))
	{
		static const TCHAR* Names[] = { TEXT("Schwarze Moewe"), TEXT("Rache"), TEXT("La Sorciere"), TEXT("Diablo"), TEXT("Blutige Mary"), TEXT("Nachtfalke"), TEXT("El Tiburon"), TEXT("Glueckliche Wiederkehr") };
		S->ShipName = FText::FromString(Names[FMath::RandRange(0, UE_ARRAY_COUNT(Names) - 1)]);
	}
	Spawned.Add(S);
	UE_LOG(LogTemp, Display, TEXT("[Verkehr] %s (%s, %s) bei %.0f/%.0f"), *S->ShipName.ToString(), *NewRole.ToString(), *S->Nation.ToString(), Spot.X, Spot.Y);
	return true;
}
