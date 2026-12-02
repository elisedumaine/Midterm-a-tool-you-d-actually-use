#include "ForestEndlessZones.h"

#include "ForestLanguage.h"

namespace
{
	using ForestZones::EZone;

	/** Zones are cells of about this size (cm), their borders bent so they never look like tiles. */
	constexpr float ZoneSize = 16000.0f;

	float Smooth(float Edge0, float Edge1, float X)
	{
		const float T = FMath::Clamp((X - Edge0) / (Edge1 - Edge0), 0.0f, 1.0f);
		return T * T * (3.0f - 2.0f * T);
	}

	uint32 Hash(int32 A, int32 B, int32 C)
	{
		uint32 H = 2166136261u;
		for (const int32 V : {A, B, C})
		{
			H = (H ^ (uint32)V) * 16777619u;
			H ^= H >> 13;
			H *= 0x5bd1e995u;
		}
		return H ^ (H >> 15);
	}

	float Noise(float X, float Y, float Scale, int32 Seed, int32 Salt)
	{
		const uint32 H = Hash(Seed, Salt, 5303);
		const FVector2D Offset((H & 0xffff) * 0.0137f, ((H >> 16) & 0xffff) * 0.0151f);
		return FMath::PerlinNoise2D(FVector2D(X / Scale, Y / Scale) + Offset);
	}

	/** The zone of a cell: ordinary wood the most, marshes the least. */
	EZone ZoneOfCell(int32 CX, int32 CY, int32 Seed)
	{
		// Near the start, the first cell is always ordinary wood: the journey starts somewhere calm.
		if (CX == 0 && CY == 0)
		{
			return EZone::Woodland;
		}
		const float Roll = (Hash(CX, CY, Seed + 71) & 0xffff) / 65535.0f;
		if (Roll < 0.28f) return EZone::Woodland;
		if (Roll < 0.48f) return EZone::DenseWood;
		if (Roll < 0.68f) return EZone::Wildwheat;
		if (Roll < 0.82f) return EZone::Glade;
		return EZone::Marsh;
	}

	FVector2D CellPoint(int32 CX, int32 CY, int32 Seed)
	{
		const uint32 H = Hash(CX, CY, Seed + 72);
		return FVector2D((CX + 0.15f + 0.7f * (H & 0xffff) / 65535.0f) * ZoneSize, (CY + 0.15f + 0.7f * (H >> 16) / 65535.0f) * ZoneSize);
	}

	bool IsField(EZone Zone)
	{
		return Zone == EZone::Wildwheat || Zone == EZone::Glade;
	}
}

ForestZones::FMix ForestZones::MixAt(float X, float Y, int32 Seed)
{
	// Bend the map first: borders wander like old field edges and wood margins.
	const float WX = X + 2600.0f * Noise(X, Y, 9000.0f, Seed, 1) + 900.0f * Noise(X, Y, 2500.0f, Seed, 3);
	const float WY = Y + 2600.0f * Noise(X, Y, 9000.0f, Seed, 2) + 900.0f * Noise(X, Y, 2500.0f, Seed, 4);
	const FVector2D P(WX, WY);
	const int32 CX = FMath::FloorToInt(WX / ZoneSize);
	const int32 CY = FMath::FloorToInt(WY / ZoneSize);

	// The two nearest cell points: the zone, and the one across the border.
	float Best = BIG_NUMBER;
	float Second = BIG_NUMBER;
	FVector2D BestPoint = FVector2D::ZeroVector;
	FVector2D SecondPoint = FVector2D::ZeroVector;
	EZone BestZone = EZone::Woodland;
	EZone SecondZone = EZone::Woodland;
	for (int32 DY = -1; DY <= 1; ++DY)
	{
		for (int32 DX = -1; DX <= 1; ++DX)
		{
			const FVector2D Point = CellPoint(CX + DX, CY + DY, Seed);
			const float D = FVector2D::DistSquared(P, Point);
			const EZone Zone = ZoneOfCell(CX + DX, CY + DY, Seed);
			if (D < Best)
			{
				Second = Best;
				SecondPoint = BestPoint;
				SecondZone = BestZone;
				Best = D;
				BestPoint = Point;
				BestZone = Zone;
			}
			else if (D < Second)
			{
				Second = D;
				SecondPoint = Point;
				SecondZone = Zone;
			}
		}
	}

	FMix Mix;
	Mix.Main = BestZone;
	Mix.Other = SecondZone;
	// Distance to the line halfway between the two points.
	const float Apart = FMath::Max(1.0f, FVector2D::Distance(BestPoint, SecondPoint));
	const float Border = (Second - Best) / (2.0f * Apart);
	Mix.BorderMeters = Border / 100.0f;
	// Soft over 8 m on each side of the border.
	const float Own = 0.5f + 0.5f * Smooth(0.0f, 800.0f, Border);
	Mix.Weights[(int32)BestZone] += Own;
	Mix.Weights[(int32)SecondZone] += 1.0f - Own;
	return Mix;
}

FLinearColor ForestZones::GroundTint(EZone Zone)
{
	switch (Zone)
	{
	case EZone::DenseWood: return FLinearColor(0.62f, 0.72f, 0.6f);		// dark, mossy
	case EZone::Wildwheat: return FLinearColor(1.35f, 1.15f, 0.62f);	// straw gold
	case EZone::Marsh: return FLinearColor(0.72f, 0.82f, 0.62f);		// olive, wet
	case EZone::Glade: return FLinearColor(1.08f, 1.12f, 0.9f);			// bright, sunny
	default: return FLinearColor::White;
	}
}

float ForestZones::WallAt(float X, float Y, int32 Seed)
{
	const FMix Mix = MixAt(X, Y, Seed);
	// Only where a field met something else (or another field): the old boundaries people made.
	if (Mix.Main == Mix.Other || !(IsField(Mix.Main) || IsField(Mix.Other)))
	{
		return 0.0f;
	}
	const float Line = Smooth(1.2f, 0.3f, Mix.BorderMeters);
	// Gaps where it fell, longer stretches where it still stands.
	const float Standing = Smooth(-0.15f, 0.1f, Noise(X, Y, 3500.0f, Seed, 20));
	return Line * Standing;
}

float ForestZones::MarshWater(float X, float Y, int32 Seed)
{
	const FMix Mix = MixAt(X, Y, Seed);
	const float Wet = Smooth(0.6f, 0.9f, Mix.Weights[(int32)EZone::Marsh]);
	if (Wet <= 0.0f)
	{
		return 0.0f;
	}
	// Puddles and pools of every size, joined here and there by channels.
	const float Pools = Noise(X, Y, 2600.0f, Seed, 30) + 0.5f * Noise(X, Y, 900.0f, Seed, 31);
	return Smooth(0.0f, 0.35f, Pools) * 60.0f * Wet;
}

float ForestZones::TreeFactor(EZone Zone)
{
	switch (Zone)
	{
	case EZone::DenseWood: return 2.5f;
	case EZone::Wildwheat: return 0.08f;	// a few young trees creeping in
	case EZone::Marsh: return 0.25f;
	case EZone::Glade: return 0.12f;
	default: return 1.0f;
	}
}

float ForestZones::GrassFactor(EZone Zone)
{
	switch (Zone)
	{
	case EZone::DenseWood: return 0.3f;		// too dark for much grass
	case EZone::Wildwheat: return 0.4f;		// the wheat takes its place
	case EZone::Marsh: return 0.6f;
	case EZone::Glade: return 1.6f;
	default: return 1.0f;
	}
}

TConstArrayView<ForestZones::FZonePlant> ForestZones::Plants(EZone Zone)
{
	const FLinearColor Straw(0.86f, 0.68f, 0.26f);
	const FLinearColor Poppy(0.85f, 0.12f, 0.08f);
	const FLinearColor Fern(0.12f, 0.3f, 0.1f);
	const FLinearColor Reed(0.46f, 0.5f, 0.24f);
	const FLinearColor DeadWood(0.36f, 0.31f, 0.26f);
	static const FZonePlant Wheat[] = {
		{TEXT("grass_large"), Straw, 1100.0f, 1.7f, 2.5f},
		{TEXT("grass_leafsLarge"), Straw * 0.9f, 260.0f, 1.6f, 2.2f},
		{TEXT("flower_redA"), Poppy, 90.0f, 1.8f, 2.4f},
		{TEXT("tree_thin"), FLinearColor(0.3f, 0.5f, 0.16f), 3.0f, 1.6f, 2.4f},
	};
	static const FZonePlant Dense[] = {
		{TEXT("plant_flatTall"), Fern, 260.0f, 2.0f, 3.0f},
		{TEXT("stump_old"), FLinearColor::White, 6.0f, 2.4f, 3.2f},
		{TEXT("log"), FLinearColor::White, 4.0f, 2.6f, 3.2f},
	};
	static const FZonePlant Marsh[] = {
		{TEXT("plant_flatTall"), Reed, 520.0f, 1.8f, 2.8f},
		{TEXT("grass_leafsLarge"), Reed * 1.1f, 300.0f, 1.6f, 2.4f},
		{TEXT("tree_thin"), DeadWood, 8.0f, 2.2f, 3.2f},
		{TEXT("log"), FLinearColor::White, 4.0f, 2.4f, 3.0f},
	};
	static const FZonePlant Glade[] = {
		{TEXT("flower_yellowA"), FLinearColor::White, 120.0f, 1.8f, 2.6f},
		{TEXT("flower_purpleA"), FLinearColor::White, 80.0f, 1.8f, 2.6f},
	};
	switch (Zone)
	{
	case EZone::Wildwheat: return Wheat;
	case EZone::DenseWood: return Dense;
	case EZone::Marsh: return Marsh;
	case EZone::Glade: return Glade;
	default: return {};
	}
}

FString ForestZones::ZoneName(EZone Zone)
{
	switch (Zone)
	{
	case EZone::DenseWood: return ForestLanguage::Pick(TEXT("dense wood"), TEXT("bois dense"));
	case EZone::Wildwheat: return ForestLanguage::Pick(TEXT("wild wheat field"), TEXT("champ de blé sauvage"));
	case EZone::Marsh: return ForestLanguage::Pick(TEXT("marsh"), TEXT("marécage"));
	case EZone::Glade: return ForestLanguage::Pick(TEXT("glade"), TEXT("clairière"));
	default: return ForestLanguage::Pick(TEXT("woodland"), TEXT("sous-bois"));
	}
}
