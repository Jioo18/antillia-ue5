#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"

/**
 * Normalen und Tangenten wie UKismetProceduralMeshLibrary::CalculateTangentsForMesh (Normalen glatt ueber
 * deckungsgleiche Eckpunkte, Tangenten aus den UV je Eckpunkt), aber in O(n) ueber eine Positions-Hashtabelle.
 * Die Engine-Fassung sucht fuer jede Dreiecksecke alle Eckpunkte linear ab (O(n^2)): ein Schiffsrumpf kostete
 * damit 0,6-1,5 s Ruckler bei jedem neu erscheinenden Schiff (stat dumphitches zeigt sie als "Update Collision").
 */
inline void AntilliaCalcTangents(const TArray<FVector>& V, const TArray<int32>& T, const TArray<FVector2D>& UV, TArray<FVector>& OutN, TArray<FProcMeshTangent>& OutTan)
{
	const int32 NumV = V.Num();
	OutN.Reset();
	OutTan.Reset();
	if (NumV == 0) return;
	const int32 NumT = T.Num() / 3;

	// Deckungsgleiche Eckpunkte zu Gruppen zusammenfassen (Raster 0,001 cm)
	TArray<int32> Group;
	Group.SetNumUninitialized(NumV);
	{
		TMap<FIntVector, int32> Cells;
		Cells.Reserve(NumV);
		for (int32 i = 0; i < NumV; ++i)
		{
			const FIntVector Key(FMath::RoundToInt(V[i].X * 1000.0), FMath::RoundToInt(V[i].Y * 1000.0), FMath::RoundToInt(V[i].Z * 1000.0));
			Group[i] = Cells.FindOrAdd(Key, Cells.Num());
		}
	}
	int32 NumGroups = 0;
	for (int32 G : Group) NumGroups = FMath::Max(NumGroups, G + 1);

	TArray<FVector3f> GroupN, SumX, SumY, VertN;
	GroupN.SetNumZeroed(NumGroups);
	VertN.SetNumZeroed(NumV);
	SumX.SetNumZeroed(NumV);
	SumY.SetNumZeroed(NumV);
	const bool bUV = UV.Num() == NumV;

	for (int32 Tri = 0; Tri < NumT; ++Tri)
	{
		int32 C[3];
		FVector3f P[3];
		for (int32 k = 0; k < 3; ++k)
		{
			C[k] = FMath::Min(T[Tri * 3 + k], NumV - 1);
			P[k] = (FVector3f)V[C[k]];
		}
		const FVector3f E21 = P[1] - P[2];
		const FVector3f E20 = P[0] - P[2];
		const FVector3f Nrm = (E21 ^ E20).GetSafeNormal();
		FVector3f Tx, Ty;
		if (bUV)
		{
			const FVector2D T1 = UV[C[0]], T2 = UV[C[1]], T3 = UV[C[2]];
			const FMatrix ParamToLocal(
				FPlane(P[1].X - P[0].X, P[1].Y - P[0].Y, P[1].Z - P[0].Z, 0),
				FPlane(P[2].X - P[0].X, P[2].Y - P[0].Y, P[2].Z - P[0].Z, 0),
				FPlane(P[0].X, P[0].Y, P[0].Z, 0),
				FPlane(0, 0, 0, 1));
			const FMatrix ParamToTex(
				FPlane(T2.X - T1.X, T2.Y - T1.Y, 0, 0),
				FPlane(T3.X - T1.X, T3.Y - T1.Y, 0, 0),
				FPlane(T1.X, T1.Y, 1, 0),
				FPlane(0, 0, 0, 1));
			const FMatrix TexToLocal = ParamToTex.Inverse() * ParamToLocal;
			Tx = FVector3f(FVector(TexToLocal.TransformVector(FVector(1, 0, 0))).GetSafeNormal());
			Ty = FVector3f(FVector(TexToLocal.TransformVector(FVector(0, 1, 0))).GetSafeNormal());
		}
		else
		{
			Tx = E20.GetSafeNormal();
			Ty = (Tx ^ Nrm).GetSafeNormal();
		}
		// Jede Gruppe nur einmal je Dreieck (wie AddUnique der Engine)
		const int32 G0 = Group[C[0]], G1 = Group[C[1]], G2 = Group[C[2]];
		GroupN[G0] += Nrm;
		if (G1 != G0) GroupN[G1] += Nrm;
		if (G2 != G0 && G2 != G1) GroupN[G2] += Nrm;
		for (int32 k = 0; k < 3; ++k)
		{
			if ((k == 1 && C[1] == C[0]) || (k == 2 && (C[2] == C[0] || C[2] == C[1]))) continue;
			VertN[C[k]] += Nrm;
			SumX[C[k]] += Tx;
			SumY[C[k]] += Ty;
		}
	}

	// Knickwinkel: deckungsgleiche Eckpunkte werden nur geglaettet, wenn ihre eigenen Flaechen weniger als ~55 Grad
	// auseinanderliegen. Sonst behaelt jede Flaeche ihre Normale (Kanten von Quadern, Pfortenrahmen, Leisten bleiben
	// scharf, statt wie Kissen weich auszusehen).
	TArray<int32> First, Next;
	First.Init(-1, NumGroups);
	Next.Init(-1, NumV);
	for (int32 i = NumV - 1; i >= 0; --i) { Next[i] = First[Group[i]]; First[Group[i]] = i; }
	for (FVector3f& Vn : VertN) Vn.Normalize();
	const float CreaseCos = 0.57f;

	OutN.SetNumUninitialized(NumV);
	OutTan.SetNumUninitialized(NumV);
	for (int32 i = 0; i < NumV; ++i)
	{
		FVector3f Z = FVector3f::ZeroVector;
		if (Next[First[Group[i]]] == -1) Z = GroupN[Group[i]]; // allein in der Gruppe
		else
		{
			for (int32 m = First[Group[i]]; m != -1; m = Next[m])
				if ((VertN[m] | VertN[i]) > CreaseCos) Z += VertN[m];
			if (Z.IsNearlyZero()) Z = VertN[i];
		}
		FVector3f X = SumX[i];
		X.Normalize();
		Z.Normalize();
		OutN[i] = (FVector)Z;
		X -= Z * (Z | X);
		X.Normalize();
		const bool bFlip = ((Z ^ X) | SumY[i]) < 0.f;
		OutTan[i] = FProcMeshTangent((FVector)X, bFlip);
	}
}
