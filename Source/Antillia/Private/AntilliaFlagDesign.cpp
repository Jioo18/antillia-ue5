// Flaggen-Designer: eigene Flagge aus Grundfarbe, Teilung, Zweitfarbe und einem Symbol. Alle Symbole sind hier aus
// einfachen Formen (Kreise, Kapseln, Vielecke) gezeichnet, ohne fremde Vorlagen. Das Ergebnis ist eine Textur, die
// als Piratenflagge (Heck) oder als Hausflagge (Wimpel am Grossmast) gefuehrt wird.
#include "AntilliaCareer.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"

namespace
{
	struct FFlagColor { const TCHAR* Name; FColor C; };
	const FFlagColor GFlagColors[] = {
		{ TEXT("Schwarz"), FColor(22, 21, 24) },
		{ TEXT("Weiss"), FColor(238, 233, 220) },
		{ TEXT("Rot"), FColor(186, 26, 34) },
		{ TEXT("Blutrot"), FColor(112, 14, 18) },
		{ TEXT("Blau"), FColor(26, 52, 132) },
		{ TEXT("Gruen"), FColor(22, 96, 50) },
		{ TEXT("Gelb"), FColor(226, 176, 32) },
		{ TEXT("Purpur"), FColor(86, 28, 96) },
	};
	constexpr int32 NumColors = UE_ARRAY_COUNT(GFlagColors);
	const TCHAR* GDivisions[] = { TEXT("keine"), TEXT("quer geteilt"), TEXT("laengs geteilt"), TEXT("Kreuz"), TEXT("Diagonalkreuz"), TEXT("Kanton"), TEXT("Rand") };
	const TCHAR* GSymbols[] = { TEXT("keins"), TEXT("Totenkopf"), TEXT("Saebel"), TEXT("Stundenglas"), TEXT("Anker"), TEXT("Stern"), TEXT("Krone") };
	const TCHAR* GUses[] = { TEXT("Piratenflagge"), TEXT("Hausflagge (Wimpel)"), TEXT("beides"), TEXT("nicht fuehren") };
	const TCHAR* GFields[] = { TEXT("Grundfarbe"), TEXT("Teilung"), TEXT("Zweitfarbe"), TEXT("Symbol"), TEXT("Symbolfarbe"), TEXT("Verwendung") };

	// --- Formen (Symbolraum: x nach rechts, y nach unten, etwa -1..1) ---
	bool InCircle(float X, float Y, float Cx, float Cy, float R) { return FMath::Square(X - Cx) + FMath::Square(Y - Cy) <= R * R; }
	bool InEllipse(float X, float Y, float Cx, float Cy, float Rx, float Ry) { return FMath::Square((X - Cx) / Rx) + FMath::Square((Y - Cy) / Ry) <= 1.f; }
	bool InBox(float X, float Y, float Cx, float Cy, float Hx, float Hy) { return FMath::Abs(X - Cx) <= Hx && FMath::Abs(Y - Cy) <= Hy; }
	bool InCapsule(float X, float Y, FVector2f A, FVector2f B, float R)
	{
		const FVector2f P(X, Y), AB = B - A;
		const float T = FMath::Clamp(FVector2f::DotProduct(P - A, AB) / FMath::Max(AB.SizeSquared(), 1e-6f), 0.f, 1.f);
		return (P - (A + AB * T)).SizeSquared() <= R * R;
	}
	bool InPoly(float X, float Y, std::initializer_list<FVector2f> Pts)
	{
		bool bIn = false;
		const FVector2f* V = Pts.begin();
		const int32 N = (int32)Pts.size();
		for (int32 i = 0, j = N - 1; i < N; j = i++)
		{
			if (((V[i].Y > Y) != (V[j].Y > Y)) && (X < (V[j].X - V[i].X) * (Y - V[i].Y) / (V[j].Y - V[i].Y) + V[i].X)) bIn = !bIn;
		}
		return bIn;
	}
	// Gebogene Klinge: Kette von Kapseln entlang einer quadratischen Kurve, zur Spitze duenner
	bool InBlade(float X, float Y, FVector2f A, FVector2f C, FVector2f B, float R0, float R1)
	{
		FVector2f Prev = A;
		for (int32 k = 1; k <= 12; ++k)
		{
			const float T = k / 12.f;
			const FVector2f Pt = A * FMath::Square(1.f - T) + C * (2.f * T * (1.f - T)) + B * (T * T);
			if (InCapsule(X, Y, Prev, Pt, FMath::Lerp(R0, R1, T))) return true;
			Prev = Pt;
		}
		return false;
	}

	bool InSymbol(int32 Sym, float X, float Y)
	{
		switch (Sym)
		{
		case 1: // Totenkopf mit gekreuzten Knochen
		{
			// Knochen unter dem Schaedel, mit Gelenkkoepfen
			auto Bone = [&](FVector2f A, FVector2f B)
			{
				if (InCapsule(X, Y, A, B, 0.06f)) return true;
				const FVector2f D = (B - A).GetSafeNormal(), N(-D.Y, D.X);
				for (const FVector2f& E : { A, B }) if (InCircle(X, Y, E.X + N.X * 0.065f, E.Y + N.Y * 0.065f, 0.085f) || InCircle(X, Y, E.X - N.X * 0.065f, E.Y - N.Y * 0.065f, 0.085f)) return true;
				return false;
			};
			const bool bBones = Bone({ -0.72f, 0.42f }, { 0.72f, 0.88f }) || Bone({ 0.72f, 0.42f }, { -0.72f, 0.88f });
			bool bSkull = InEllipse(X, Y, 0.f, -0.3f, 0.44f, 0.42f) || InBox(X, Y, 0.f, 0.12f, 0.25f, 0.16f);
			if (bSkull)
			{
				// Augen, Nase, Zahnluecken ausschneiden
				if (InEllipse(X, Y, -0.17f, -0.24f, 0.12f, 0.13f) || InEllipse(X, Y, 0.17f, -0.24f, 0.12f, 0.13f)) bSkull = false;
				else if (InPoly(X, Y, { { 0.f, -0.06f }, { -0.06f, 0.07f }, { 0.06f, 0.07f } })) bSkull = false;
				else if (Y > 0.15f && (FMath::Abs(X + 0.125f) < 0.022f || FMath::Abs(X) < 0.022f || FMath::Abs(X - 0.125f) < 0.022f)) bSkull = false;
			}
			// Der Schaedel liegt ueber den Knochen: dort, wo ausgeschnitten wurde, keine Knochen durchscheinen lassen
			const bool bSkullArea = InEllipse(X, Y, 0.f, -0.3f, 0.44f, 0.42f) || InBox(X, Y, 0.f, 0.12f, 0.25f, 0.16f);
			return bSkull || (bBones && !bSkullArea);
		}
		case 2: // zwei gekreuzte Saebel, Spitzen oben
		{
			for (float S : { -1.f, 1.f })
			{
				const FVector2f Hilt(0.55f * S, 0.62f), Mid(0.05f * S, -0.05f), Tip(-0.62f * S, -0.82f);
				if (InBlade(X, Y, Hilt, Mid + FVector2f(0.18f * S, -0.18f), Tip, 0.1f, 0.025f)) return true;
				// Parierstange quer zur Klinge, Griff, Knauf
				const FVector2f D = (Mid - Hilt).GetSafeNormal(), N(-D.Y, D.X);
				if (InCapsule(X, Y, Hilt - N * 0.16f, Hilt + N * 0.16f, 0.04f)) return true;
				if (InCapsule(X, Y, Hilt, Hilt - D * 0.26f, 0.05f)) return true;
				if (InCircle(X, Y, Hilt.X - D.X * 0.3f, Hilt.Y - D.Y * 0.3f, 0.07f)) return true;
				// Korb (Bogen vom Stichblatt zum Knauf)
				if (InCapsule(X, Y, Hilt + N * 0.16f * S, Hilt - D * 0.28f + N * 0.12f * S, 0.025f)) return true;
			}
			return false;
		}
		case 3: // Stundenglas
		{
			if (InBox(X, Y, 0.f, -0.8f, 0.52f, 0.07f) || InBox(X, Y, 0.f, 0.8f, 0.52f, 0.07f)) return true;
			if (InCapsule(X, Y, { -0.44f, -0.75f }, { -0.44f, 0.75f }, 0.04f) || InCapsule(X, Y, { 0.44f, -0.75f }, { 0.44f, 0.75f }, 0.04f)) return true;
			const bool bGlass = InPoly(X, Y, { { -0.34f, -0.72f }, { 0.34f, -0.72f }, { 0.05f, -0.02f }, { 0.05f, 0.02f }, { 0.34f, 0.72f }, { -0.34f, 0.72f }, { -0.05f, 0.02f }, { -0.05f, -0.02f } });
			const bool bInner = InPoly(X, Y, { { -0.26f, -0.66f }, { 0.26f, -0.66f }, { 0.02f, -0.04f }, { 0.02f, 0.04f }, { 0.26f, 0.66f }, { -0.26f, 0.66f }, { -0.02f, 0.04f }, { -0.02f, -0.04f } });
			// Glas als Umriss, unten Sand (voll), oben wenig Sand
			const bool bSand = bInner && (Y > 0.38f || (Y < -0.1f && Y > -0.3f));
			return (bGlass && !bInner) || bSand;
		}
		case 4: // Anker
		{
			const float Dr = FMath::Sqrt(FMath::Square(X) + FMath::Square(Y + 0.78f));
			if (Dr > 0.1f && Dr < 0.17f) return true; // Ring
			if (InCapsule(X, Y, { -0.42f, -0.56f }, { 0.42f, -0.56f }, 0.05f)) return true; // Stock
			if (InCapsule(X, Y, { 0.f, -0.62f }, { 0.f, 0.78f }, 0.065f)) return true; // Schaft
			const float Da = FMath::Sqrt(FMath::Square(X) + FMath::Square(Y - 0.12f));
			if (Y > 0.2f && Da > 0.56f && Da < 0.67f) return true; // Arme
			if (InPoly(X, Y, { { -0.62f, -0.02f }, { -0.47f, 0.28f }, { -0.8f, 0.24f } }) || InPoly(X, Y, { { 0.62f, -0.02f }, { 0.47f, 0.28f }, { 0.8f, 0.24f } })) return true; // Flunken
			return InCircle(X, Y, 0.f, 0.8f, 0.09f);
		}
		case 5: // fuenfzackiger Stern
		{
			FVector2f P[10];
			for (int32 k = 0; k < 10; ++k)
			{
				const float A = FMath::DegreesToRadians(-90.f + k * 36.f);
				const float R = (k % 2 == 0) ? 0.9f : 0.36f;
				P[k] = FVector2f(FMath::Cos(A) * R, FMath::Sin(A) * R + 0.05f);
			}
			return InPoly(X, Y, { P[0], P[1], P[2], P[3], P[4], P[5], P[6], P[7], P[8], P[9] });
		}
		case 6: // Krone
		{
			if (InBox(X, Y, 0.f, 0.58f, 0.62f, 0.12f)) return true;
			if (InPoly(X, Y, { { -0.62f, 0.47f }, { -0.66f, -0.25f }, { -0.3f, 0.12f }, { 0.f, -0.45f }, { 0.3f, 0.12f }, { 0.66f, -0.25f }, { 0.62f, 0.47f } })) return true;
			return InCircle(X, Y, -0.66f, -0.34f, 0.1f) || InCircle(X, Y, 0.f, -0.56f, 0.11f) || InCircle(X, Y, 0.66f, -0.34f, 0.1f);
		}
		default: return false;
		}
	}

	bool InDivision(int32 Div, float U, float V) // U 0..2, V 0..1
	{
		switch (Div)
		{
		case 1: return V > 0.5f;
		case 2: return U > 1.f;
		case 3: return FMath::Abs(V - 0.5f) < 0.1f || FMath::Abs(U - 0.72f) < 0.1f;
		case 4: return FMath::Abs(U - 2.f * V) / 2.236f < 0.075f || FMath::Abs(U - 2.f * (1.f - V)) / 2.236f < 0.075f;
		case 5: return U < 0.8f && V < 0.5f;
		case 6: return U < 0.09f || U > 1.91f || V < 0.09f || V > 0.91f;
		default: return false;
		}
	}

	UTexture2D* MakeTexture(const TArray<FColor>& Px, int32 W, int32 H, UObject* Outer)
	{
		UTexture2D* T = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8, NAME_None);
		if (!T) return nullptr;
		T->SRGB = true;
		T->AddressX = TA_Clamp;
		T->AddressY = TA_Clamp;
		void* Data = T->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Data, Px.GetData(), Px.Num() * sizeof(FColor));
		T->GetPlatformData()->Mips[0].BulkData.Unlock();
		T->UpdateResource();
		return T;
	}
}

int32 UAntilliaCareer::FlagNumValues(int32 Field)
{
	switch (Field)
	{
	case 0: case 2: case 4: return NumColors;
	case 1: return UE_ARRAY_COUNT(GDivisions);
	case 3: return UE_ARRAY_COUNT(GSymbols);
	case 5: return UE_ARRAY_COUNT(GUses);
	default: return 1;
	}
}

FString UAntilliaCareer::FlagFieldName(int32 Field)
{
	return Field >= 0 && Field < FlagFields ? GFields[Field] : TEXT("?");
}

FString UAntilliaCareer::FlagValueName(int32 Field, int32 V)
{
	V = FMath::Clamp(V, 0, FlagNumValues(Field) - 1);
	switch (Field)
	{
	case 0: case 2: case 4: return GFlagColors[V].Name;
	case 1: return GDivisions[V];
	case 3: return GSymbols[V];
	case 5: return GUses[V];
	default: return TEXT("?");
	}
}

void UAntilliaCareer::RenderFlag(const TArray<uint8>& D0, bool bPennant, int32 W, int32 H, TArray<FColor>& Out)
{
	TArray<uint8> D = D0;
	if (D.Num() != FlagFields) D = { 0, 0, 2, 1, 1, 0 };
	const FColor Base = GFlagColors[D[0] % NumColors].C, Second = GFlagColors[D[2] % NumColors].C, SymC = GFlagColors[D[4] % NumColors].C;
	Out.SetNumUninitialized(W * H);
	// Symbol in der Mitte; bei einem Kanton in der Mitte des freien Feldes
	const float Cx = D[1] == 5 ? 1.3f : 1.f, Cy = D[1] == 5 ? 0.56f : 0.5f, S = 0.36f;
	for (int32 y = 0; y < H; ++y)
		for (int32 x = 0; x < W; ++x)
		{
			// 3x3 Unterabtastung gegen Treppen
			float R = 0.f, G = 0.f, B = 0.f;
			for (int32 sy = 0; sy < 3; ++sy)
				for (int32 sx = 0; sx < 3; ++sx)
				{
					const float U = (x + (sx + 0.5f) / 3.f) / W * 2.f, V = (y + (sy + 0.5f) / 3.f) / H;
					FColor C;
					if (bPennant)
					{
						// Wimpel: am Liek ein Block in der Symbolfarbe, dann ein Band in der Zweitfarbe auf der Grundfarbe
						C = U < 0.25f ? SymC : (FMath::Abs(V - 0.5f) < 0.17f ? Second : Base);
					}
					else
					{
						C = InDivision(D[1], U, V) ? Second : Base;
						if (D[3] > 0 && InSymbol(D[3], (U - Cx) / S, (V - Cy) / S)) C = SymC;
					}
					R += C.R; G += C.G; B += C.B;
				}
			Out[y * W + x] = FColor((uint8)(R / 9.f), (uint8)(G / 9.f), (uint8)(B / 9.f), 255);
		}
}

UTexture2D* UAntilliaCareer::GetCustomFlagTexture()
{
	if (FlagDesign.Num() != FlagFields) return nullptr;
	if (!FlagTex)
	{
		TArray<FColor> Px;
		RenderFlag(FlagDesign, false, 256, 128, Px);
		FlagTex = MakeTexture(Px, 256, 128, this);
	}
	return FlagTex;
}

UTexture2D* UAntilliaCareer::GetCustomPennantTexture()
{
	if (FlagDesign.Num() != FlagFields) return nullptr;
	if (!PennantTex)
	{
		TArray<FColor> Px;
		RenderFlag(FlagDesign, true, 256, 128, Px);
		PennantTex = MakeTexture(Px, 256, 128, this);
	}
	return PennantTex;
}
