#include "AntilliaWorldTerrain.h"
#include "AntilliaTypes.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Modules/ModuleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Engine/World.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"

AAntilliaWorldTerrain::AAntilliaWorldTerrain()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AAntilliaWorldTerrain::BeginPlay()
{
	Super::BeginPlay();
	EnsureLoaded();
}

bool AAntilliaWorldTerrain::EnsureLoaded()
{
	if (Raw.Num() > 0) return true;
	if (bLoadFailed) return false;
	bLoadFailed = true;

	TArray<uint8> File;
	const FString Path = FPaths::ProjectContentDir() / HeightmapFile;
	if (!FFileHelper::LoadFileToArray(File, *Path))
	{
		UE_LOG(LogTemp, Error, TEXT("[Antillia] Hoehenkarte fehlt: %s"), *Path);
		return false;
	}
	IImageWrapperModule& Mod = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	TSharedPtr<IImageWrapper> Img = Mod.CreateImageWrapper(EImageFormat::PNG);
	TArray64<uint8> Pixels;
	if (!Img.IsValid() || !Img->SetCompressed(File.GetData(), File.Num()) || !Img->GetRaw(ERGBFormat::Gray, 16, Pixels))
	{
		UE_LOG(LogTemp, Error, TEXT("[Antillia] Hoehenkarte nicht lesbar: %s"), *Path);
		return false;
	}
	W = (int32)Img->GetWidth();
	H = (int32)Img->GetHeight();
	Raw.SetNumUninitialized(W * H);
	FMemory::Memcpy(Raw.GetData(), Pixels.GetData(), FMath::Min<int64>(Pixels.Num(), (int64)W * H * 2));

	// Hoechster Punkt je Kachel, um reine Meereskacheln zu ueberspringen
	for (int32 ty = 0; ty * TileCells < H; ++ty)
	{
		for (int32 tx = 0; tx * TileCells < W; ++tx)
		{
			float MaxH = -1000.f;
			for (int32 y = ty * TileCells; y <= FMath::Min((ty + 1) * TileCells, H - 1); y += 2)
				for (int32 x = tx * TileCells; x <= FMath::Min((tx + 1) * TileCells, W - 1); x += 2)
					MaxH = FMath::Max(MaxH, HeightPx(x, y));
			TileMaxHeight.Add(FIntPoint(tx, ty), MaxH);
		}
	}
	bLoadFailed = false;
	UE_LOG(LogTemp, Display, TEXT("[Antillia] Hoehenkarte %dx%d geladen"), W, H);
	return true;
}

float AAntilliaWorldTerrain::HeightPx(int32 X, int32 Y) const
{
	X = FMath::Clamp(X, 0, W - 1);
	Y = FMath::Clamp(Y, 0, H - 1);
	return Raw[Y * W + X] / 50.f - 100.f;
}

FVector2D AAntilliaWorldTerrain::Origin() const
{
	return AntilliaRules::GeoToWorld(LonWest, LatNorth);
}

float AAntilliaWorldTerrain::GetHeightAt(FVector2D WorldXY)
{
	if (!EnsureLoaded()) return -10000.f;
	const FVector2D P = (WorldXY - Origin()) / CellCm;
	const int32 X0 = FMath::FloorToInt(P.X), Y0 = FMath::FloorToInt(P.Y);
	const float Fx = P.X - X0, Fy = P.Y - Y0;
	const float Hm = FMath::Lerp(FMath::Lerp(HeightPx(X0, Y0), HeightPx(X0 + 1, Y0), Fx), FMath::Lerp(HeightPx(X0, Y0 + 1), HeightPx(X0 + 1, Y0 + 1), Fx), Fy);
	return Hm * 100.f * HeightScale + SeaLevel;
}

FVector2D AAntilliaWorldTerrain::FindWaterNear(FVector2D WorldXY, float MinDepthCm, float SearchRadiusCm)
{
	FVector2D Best = WorldXY;
	float BestD = TNumericLimits<float>::Max();
	const float StepCm = CellCm * 2.f;
	for (float R = 0.f; R <= SearchRadiusCm; R += StepCm)
	{
		const int32 N = FMath::Max(8, FMath::RoundToInt(2.f * PI * R / StepCm));
		for (int32 i = 0; i < N; ++i)
		{
			const float A = 2.f * PI * i / N;
			const FVector2D P = WorldXY + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R;
			if (GetHeightAt(P) < SeaLevel - MinDepthCm && R < BestD) { BestD = R; Best = P; }
		}
		if (BestD < TNumericLimits<float>::Max()) break;
	}
	return Best;
}

void AAntilliaWorldTerrain::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!EnsureLoaded()) return;
	StreamTimer -= DeltaSeconds;
	if (StreamTimer > 0.f) return;
	StreamTimer = 0.25f;

	FVector View = GetActorLocation();
	if (UWorld* World = GetWorld())
	{
		if (World->ViewLocationsRenderedLastFrame.Num() > 0) View = World->ViewLocationsRenderedLastFrame[0];
	}
	UpdateStreaming(View, View.Z > 100000.f ? 10 : 3);
}

void AAntilliaWorldTerrain::UpdateStreaming(const FVector& ViewPos, int32 Budget)
{
	const FVector2D Org = Origin();
	const float TileCm = TileCells * CellCm;
	const FVector2D Local = (FVector2D(ViewPos.X, ViewPos.Y) - Org) / TileCm;
	const int32 Reach = FMath::CeilToInt(ViewRadius / TileCm);

	// Wunschzustand je Kachel: Aufloesung nach Entfernung
	struct FWant { FIntPoint Key; int32 Step; bool bCol; float Dist; };
	TArray<FWant> Wants;
	for (int32 dy = -Reach; dy <= Reach; ++dy)
	{
		for (int32 dx = -Reach; dx <= Reach; ++dx)
		{
			const FIntPoint Key(FMath::FloorToInt(Local.X) + dx, FMath::FloorToInt(Local.Y) + dy);
			const float* MaxH = TileMaxHeight.Find(Key);
			if (!MaxH || *MaxH < -8.f) continue; // nur tiefes Meer
			const FVector2D Center = Org + (FVector2D(Key.X, Key.Y) + 0.5f) * TileCm;
			const float Dist = (float)FVector2D::Distance(Center, FVector2D(ViewPos.X, ViewPos.Y));
			if (Dist > ViewRadius) continue;
			// Aufloesung nach Entfernung; aus grosser Hoehe (Weltkarte) reicht grob, fern noch grober
			const float Near = FMath::Max(DetailRadius, (float)ViewPos.Z * 1.2f);
			const int32 Step = Dist < Near ? (ViewPos.Z > 300000.f ? 4 : 1) : (Dist < Near * 2.5f ? 4 : (Dist < Near * 6.f ? 8 : (Dist < Near * 14.f ? 16 : 32)));
			Wants.Add({ Key, Step, Dist < TileCm * 1.6f, Dist }); // Kollision nur ganz nah (Auflaufen regelt die Hoehenkarte)
		}
	}
	Wants.Sort([](const FWant& A, const FWant& B) { return A.Dist < B.Dist; });

	TSet<FIntPoint> Keep;
	for (const FWant& Wt : Wants)
	{
		Keep.Add(Wt.Key);
		const FTile* Have = Tiles.Find(Wt.Key);
		if (Have && Have->Step == Wt.Step && Have->bCollision == Wt.bCol) continue;
		if (Budget <= 0) continue;
		Budget -= Wt.Step == 1 ? 3 : 1; // volle Aufloesung kostet am meisten: eine solche Kachel je Durchgang
		BuildTile(Wt.Key, Wt.Step, Wt.bCol);
	}
	// Ferne Kacheln entfernen
	TArray<FIntPoint> Drop;
	for (const TPair<FIntPoint, FTile>& Pair : Tiles) if (!Keep.Contains(Pair.Key)) Drop.Add(Pair.Key);
	for (const FIntPoint& K : Drop)
	{
		if (Tiles[K].Mesh) Tiles[K].Mesh->DestroyComponent();
		Tiles.Remove(K);
	}
}

void AAntilliaWorldTerrain::BuildTile(const FIntPoint& Key, int32 Step, bool bCollision)
{
	FTile& Tile = Tiles.FindOrAdd(Key);
	if (!Tile.Mesh)
	{
		Tile.Mesh = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient); // nicht mit der Karte speichern (sonst ~78 MB)
		Tile.Mesh->bUseAsyncCooking = true;
		Tile.Mesh->SetupAttachment(RootComponent);
		Tile.Mesh->RegisterComponent();
		Tile.Mesh->SetCollisionProfileName(TEXT("BlockAll"));
	}
	Tile.Step = Step;
	Tile.bCollision = bCollision;

	const int32 N = TileCells / Step;
	const int32 X0 = Key.X * TileCells, Y0 = Key.Y * TileCells;
	const FVector2D Org = Origin();
	TArray<FVector> V; TArray<FVector> Nrm; TArray<FVector2D> UV; TArray<FLinearColor> Col; TArray<int32> Tri; TArray<FProcMeshTangent> Tan;
	V.Reserve((N + 1) * (N + 1));
	for (int32 j = 0; j <= N; ++j)
	{
		for (int32 i = 0; i <= N; ++i)
		{
			const int32 Px = X0 + i * Step, Py = Y0 + j * Step;
			const float Hm = HeightPx(Px, Py);
			const FVector2D Wp = Org + FVector2D(Px, Py) * CellCm;
			V.Add(FVector(Wp.X, Wp.Y, Hm * 100.f * HeightScale + SeaLevel) - GetActorLocation());
			// Normale aus Nachbarhoehen
			const float Dx = (HeightPx(Px + Step, Py) - HeightPx(Px - Step, Py)) * 100.f * HeightScale / (2.f * Step * CellCm);
			const float Dy = (HeightPx(Px, Py + Step) - HeightPx(Px, Py - Step)) * 100.f * HeightScale / (2.f * Step * CellCm);
			const FVector Nn = FVector(-Dx, -Dy, 1.f).GetSafeNormal();
			Nrm.Add(Nn);
			Tan.Add(FProcMeshTangent(FVector(1.f, 0.f, Dx).GetSafeNormal(), false));
			UV.Add(Wp / 10000.f);
			// Farbe: Schelf (Sand unter Wasser), Strand, Grasland/Wald, Fels an steilen Haengen
			const float Slope = 1.f - Nn.Z;
			FLinearColor C;
			if (Hm < 0.f) C = FLinearColor(0.42f, 0.38f, 0.27f, 0.9f);
			else if (Hm < 3.5f && Slope < 0.08f) C = FLinearColor(0.62f, 0.55f, 0.38f, 0.85f);
			else
			{
				const float Hn = FMath::Clamp(Hm / 500.f, 0.f, 1.f);
				C = FMath::Lerp(FLinearColor(0.05f, 0.11f, 0.03f, 0.9f), FLinearColor(0.11f, 0.13f, 0.06f, 0.9f), Hn);
				if (Slope > 0.25f) C = FMath::Lerp(C, FLinearColor(0.22f, 0.2f, 0.17f, 0.85f), FMath::Clamp((Slope - 0.25f) * 4.f, 0.f, 1.f));
			}
			Col.Add(C);
		}
	}
	for (int32 j = 0; j < N; ++j)
	{
		for (int32 i = 0; i < N; ++i)
		{
			const int32 A = j * (N + 1) + i, B = A + 1, Cc = A + (N + 1), D = Cc + 1;
			// tiefes Meer weglassen
			if (FMath::Max(FMath::Max(V[A].Z, V[B].Z), FMath::Max(V[Cc].Z, V[D].Z)) < -900.f + SeaLevel - GetActorLocation().Z) continue;
			Tri.Add(A); Tri.Add(Cc); Tri.Add(B);
			Tri.Add(B); Tri.Add(Cc); Tri.Add(D);
		}
	}
	Tile.Mesh->ClearAllMeshSections();
	Tile.Mesh->CreateMeshSection_LinearColor(0, V, Tri, Nrm, UV, Col, Tan, bCollision);
	if (Material) Tile.Mesh->SetMaterial(0, Material);
	Tile.Mesh->SetCollisionEnabled(bCollision ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
}

FVector2D AAntilliaWorldTerrain::WorldToChart(FVector2D WorldXY) const
{
	if (W == 0 || H == 0) return FVector2D::ZeroVector;
	const FVector2D P = (WorldXY - Origin()) / CellCm;
	return FVector2D(P.X / W, P.Y / H);
}

FVector2D AAntilliaWorldTerrain::ChartToWorld(FVector2D Chart) const
{
	return Origin() + FVector2D(Chart.X * W, Chart.Y * H) * CellCm;
}

UTexture2D* AAntilliaWorldTerrain::GetChartTexture()
{
	if (ChartTex) return ChartTex;
	if (!EnsureLoaded()) return nullptr;
	const int32 Ds = 4;
	const int32 Tw = W / Ds, Th = H / Ds;
	TArray<FColor> Px;
	Px.SetNumUninitialized(Tw * Th);
	auto Hs = [&](int32 X, int32 Y) { return HeightPx(X * Ds, Y * Ds); };
	for (int32 y = 0; y < Th; ++y)
	{
		for (int32 x = 0; x < Tw; ++x)
		{
			const float Hm = Hs(x, y);
			const bool bLand = Hm > 0.f;
			// Pergament; Land ockerbraun und nach Hoehe/Hang schattiert, Kuesten dunkel, Untiefen leicht getoent
			FLinearColor C(0.88f, 0.80f, 0.62f);
			if (bLand)
			{
				const float Shade = FMath::Clamp((Hs(x - 1, y - 1) - Hs(x + 1, y + 1)) / 60.f, -0.4f, 0.4f);
				C = FMath::Lerp(FLinearColor(0.78f, 0.66f, 0.45f), FLinearColor(0.55f, 0.43f, 0.27f), FMath::Clamp(Hm / 600.f, 0.f, 1.f));
				C = C * (1.f + Shade);
			}
			else if (Hm > -6.f) C = FLinearColor(0.80f, 0.76f, 0.62f); // Untiefen/Schelf
			bool bCoast = false;
			for (int32 dy = -1; dy <= 1 && !bCoast; ++dy)
				for (int32 dx = -1; dx <= 1; ++dx)
					if ((Hs(x + dx, y + dy) > 0.f) != bLand) { bCoast = true; break; }
			if (bCoast) C = FLinearColor(0.28f, 0.18f, 0.09f);
			// Gradnetz alle 5 Grad (160 Pixel je Grad bei voller Aufloesung)
			const int32 Gx = x * Ds, Gy = y * Ds;
			const int32 PxDeg = FMath::RoundToInt(400000.f / CellCm);
			const int32 LonOff = FMath::RoundToInt((5.f - FMath::Fmod(FMath::Abs(LonWest), 5.f)) * PxDeg);
			const int32 LatOff = FMath::RoundToInt((5.f - FMath::Fmod(FMath::Abs(LatNorth), 5.f)) * PxDeg);
			if (((Gx + LonOff) % (5 * PxDeg)) < Ds || ((Gy + LatOff) % (5 * PxDeg)) < Ds) C = C * 0.82f;
			Px[y * Tw + x] = C.ToFColor(true);
		}
	}
	ChartTex = UTexture2D::CreateTransient(Tw, Th, PF_B8G8R8A8);
	if (!ChartTex) return nullptr;
	void* Data = ChartTex->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(Data, Px.GetData(), Px.Num() * sizeof(FColor));
	ChartTex->GetPlatformData()->Mips[0].BulkData.Unlock();
	ChartTex->SRGB = true;
	ChartTex->UpdateResource();
	return ChartTex;
}

bool AAntilliaWorldTerrain::IsSeaLineClear(FVector2D A, FVector2D B, float MinDepthCm)
{
	const float Len = (float)FVector2D::Distance(A, B);
	const int32 N = FMath::Max(1, FMath::CeilToInt(Len / 10000.f)); // alle 100 m
	for (int32 i = 0; i <= N; ++i)
	{
		if (GetHeightAt(FMath::Lerp(A, B, (float)i / N)) > SeaLevel - MinDepthCm) return false;
	}
	return true;
}

TArray<FVector2D> AAntilliaWorldTerrain::FindSeaRoute(FVector2D From, FVector2D To, float MinDepthCm)
{
	TArray<FVector2D> Route;
	if (!EnsureLoaded()) return Route;
	if (IsSeaLineClear(From, To, MinDepthCm)) { Route.Add(To); return Route; }

	// Befahrbarkeitsraster: 16 Pixel (400 m) je Zelle, befahrbar wenn ueberall tief genug
	constexpr int32 C = 16;
	const int32 Gw = W / C, Gh = H / C;
	const float MinDepthM = MinDepthCm / 100.f;
	if (NavGrid.Num() != Gw * Gh || NavGridDepth != MinDepthM)
	{
		NavGrid.SetNumZeroed(Gw * Gh);
		NavGridDepth = MinDepthM;
		for (int32 gy = 0; gy < Gh; ++gy)
			for (int32 gx = 0; gx < Gw; ++gx)
			{
				bool bFree = true;
				for (int32 y = 0; y <= C && bFree; y += 4)
					for (int32 x = 0; x <= C && bFree; x += 4)
						if (HeightPx(gx * C + x, gy * C + y) > -MinDepthM) bFree = false;
				NavGrid[gy * Gw + gx] = bFree ? 1 : 0;
			}
	}
	const FVector2D Org = Origin();
	const float CellW = C * CellCm;
	auto ToCell = [&](const FVector2D& P) { return FIntPoint(FMath::Clamp(FMath::FloorToInt((P.X - Org.X) / CellW), 0, Gw - 1), FMath::Clamp(FMath::FloorToInt((P.Y - Org.Y) / CellW), 0, Gh - 1)); };
	auto CellCenter = [&](int32 I) { return Org + (FVector2D(I % Gw, I / Gw) + 0.5f) * CellW; };
	auto Free = [&](const FIntPoint& Pt) { return Pt.X >= 0 && Pt.Y >= 0 && Pt.X < Gw && Pt.Y < Gh && NavGrid[Pt.Y * Gw + Pt.X]; };
	// Start/Ziel duerfen in Kuestennaehe liegen: naechste befahrbare Zelle nehmen
	auto Nearest = [&](FIntPoint P) -> int32
	{
		for (int32 R = 0; R < 8; ++R)
			for (int32 dy = -R; dy <= R; ++dy)
				for (int32 dx = -R; dx <= R; ++dx)
					if (FMath::Max(FMath::Abs(dx), FMath::Abs(dy)) == R && Free(P + FIntPoint(dx, dy))) return (P.Y + dy) * Gw + P.X + dx;
		return INDEX_NONE;
	};
	const int32 S = Nearest(ToCell(From)), G = Nearest(ToCell(To));
	if (S == INDEX_NONE || G == INDEX_NONE) return Route;

	TArray<float> Cost; Cost.Init(TNumericLimits<float>::Max(), Gw * Gh);
	TArray<int32> Parent; Parent.Init(INDEX_NONE, Gw * Gh);
	struct FNode { int32 I; float F; };
	TArray<FNode> Open;
	auto Pred = [](const FNode& A, const FNode& B) { return A.F < B.F; };
	const FIntPoint Gp(G % Gw, G / Gw);
	auto Hdist = [&](int32 I) { return (float)FVector2D::Distance(FVector2D(I % Gw, I / Gw), FVector2D(Gp)); };
	Cost[S] = 0.f;
	Open.HeapPush({ S, Hdist(S) }, Pred);
	static const int32 Dx[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, Dy[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
	int32 Expanded = 0;
	while (Open.Num() > 0 && Expanded < 200000)
	{
		FNode N; Open.HeapPop(N, Pred, EAllowShrinking::No);
		if (N.I == G) break;
		++Expanded;
		const FIntPoint P(N.I % Gw, N.I / Gw);
		for (int32 k = 0; k < 8; ++k)
		{
			const FIntPoint Q(P.X + Dx[k], P.Y + Dy[k]);
			if (!Free(Q)) continue;
			if (k >= 4 && (!Free(FIntPoint(P.X + Dx[k], P.Y)) || !Free(FIntPoint(P.X, P.Y + Dy[k])))) continue; // keine Ecken schneiden
			const int32 Qi = Q.Y * Gw + Q.X;
			const float Nc = Cost[N.I] + (k < 4 ? 1.f : 1.4142f);
			if (Nc < Cost[Qi]) { Cost[Qi] = Nc; Parent[Qi] = N.I; Open.HeapPush({ Qi, Nc + Hdist(Qi) }, Pred); }
		}
	}
	if (Parent[G] == INDEX_NONE && G != S) return Route;

	TArray<FVector2D> Cells;
	for (int32 I = G; I != INDEX_NONE; I = Parent[I]) Cells.Insert(CellCenter(I), 0);
	Cells[0] = From;
	Cells.Last() = To;
	// Glaetten: vom aktuellen Punkt aus den entferntesten frei sichtbaren nehmen
	int32 Cur = 0;
	while (Cur < Cells.Num() - 1)
	{
		int32 Next = Cur + 1;
		for (int32 j = Cells.Num() - 1; j > Cur + 1; --j)
		{
			if (IsSeaLineClear(Cells[Cur], Cells[j], MinDepthCm * 0.7f)) { Next = j; break; }
		}
		Route.Add(Cells[Next]);
		Cur = Next;
	}
	return Route;
}
