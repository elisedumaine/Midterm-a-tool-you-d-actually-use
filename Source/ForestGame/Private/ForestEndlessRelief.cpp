#include "ForestEndlessRelief.h"

namespace
{
	float Smooth(float Edge0, float Edge1, float X)
	{
		const float T = FMath::Clamp((X - Edge0) / (Edge1 - Edge0), 0.0f, 1.0f);
		return T * T * (3.0f - 2.0f * T);
	}

	float Noise(float X, float Y, float Scale, int32 Seed, int32 Salt)
	{
		uint32 H = 2166136261u;
		for (const int32 V : {Seed, Salt, 4211})
		{
			H = (H ^ (uint32)V) * 16777619u;
			H ^= H >> 13;
			H *= 0x5bd1e995u;
		}
		const FVector2D Offset((H & 0xffff) * 0.0137f, ((H >> 16) & 0xffff) * 0.0151f);
		return FMath::PerlinNoise2D(FVector2D(X / Scale, Y / Scale) + Offset);
	}
}

float ForestRelief::Small(float X, float Y, int32 Seed)
{
	// Where: lively patches (full of bumps and dips) and calmer stretches between them.
	const float Lively = FMath::Lerp(0.3f, 1.0f, Smooth(-0.15f, 0.25f, Noise(X, Y, 14000.0f, Seed, 1)));
	// Bend the ground a little so nothing lines up.
	const float WX = X + 500.0f * Noise(X, Y, 3000.0f, Seed, 2);
	const float WY = Y + 500.0f * Noise(X, Y, 3000.0f, Seed, 3);

	// Knolls and humps: only the tops of a noise stand up, round and separate.
	const float Hump = FMath::Max(0.0f, Noise(WX, WY, 1700.0f, Seed, 4) + 0.1f);
	float Height = Hump * Hump * 900.0f;
	// Hollows a few metres wide, sometimes a whole little basin.
	Height -= Smooth(0.1f, 0.45f, Noise(WX, WY, 1300.0f, Seed, 5)) * 160.0f;
	Height -= Smooth(0.2f, 0.5f, Noise(X, Y, 4500.0f, Seed, 6)) * 180.0f;
	// Small banks: half-metre steps that wind across the land, soft at the edge.
	const float Level = (Noise(WX, WY, 5500.0f, Seed, 7) + 1.0f) * 3.0f;
	const float Step = FMath::FloorToFloat(Level) + Smooth(0.7f, 1.0f, FMath::Frac(Level));
	Height += (Step - 3.0f) * 55.0f * Smooth(-0.1f, 0.3f, Noise(X, Y, 20000.0f, Seed, 8));
	// Low ridges, like roots or an old wall buried under the grass.
	const float Ridge = 1.0f - FMath::Abs(Noise(WX, WY, 2600.0f, Seed, 9));
	Height += Smooth(0.85f, 1.0f, Ridge) * 90.0f;
	return Height * Lively;
}
