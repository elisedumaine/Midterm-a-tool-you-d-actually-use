#pragma once

#include "CoreMinimal.h"

/**
 * The patchwork of the endless world: small, different places close together.
 *
 * The big regions (forest, autumn, meadow, pines...) were each several hundred metres
 * across: walking for minutes through the same land.  Zones are a finer patchwork on
 * top of them, 100-250 m each, so a short walk crosses several:
 * - Wildwheat: an old wheat field gone wild, gold grass, poppies, young trees creeping in;
 * - DenseWood: a thick, dark wood, trunks close together, ferns, little light;
 * - Marsh: wet ground, puddles of still water, reeds, dead thin trees;
 * - Glade: short grass and flowers, a lone tree;
 * - Woodland: the ordinary mixed wood between them.
 *
 * Old human traces: the zones' borders are where the fields once ended, so along the
 * border of a wheat field run the remains of hedges and low stone walls, broken in
 * places (EdgeAt / WallAt): nature has taken back what people left.
 *
 * Pure functions (no actor, no world): AForestEndlessWorld asks them for each point.
 */
namespace ForestZones
{
	enum class EZone : uint8
	{
		Woodland,
		DenseWood,
		Wildwheat,
		Marsh,
		Glade,
		Count
	};

	struct FMix
	{
		/** 0..1 each, adding up to 1: soft borders a few metres wide. */
		float Weights[(int32)EZone::Count] = {};
		EZone Main = EZone::Woodland;
		/** Main's neighbour across the nearest border (the same as Main far from any border). */
		EZone Other = EZone::Woodland;
		/** Metres to the nearest border between two zones. */
		float BorderMeters = 1000.0f;
	};

	/** Which zones meet here, and how much of each. */
	FMix MixAt(float X, float Y, int32 Seed);

	/** The ground's colour of a zone (multiplied with the region's own). */
	FLinearColor GroundTint(EZone Zone);

	/** 0..1: an old hedge or wall line runs here (the border of a field), with gaps where it fell. */
	float WallAt(float X, float Y, int32 Seed);

	/** How deep the still water of a marsh is here, in cm (0 = dry). The water lies 25 cm below the ground around it. */
	float MarshWater(float X, float Y, int32 Seed);

	/** How many plants of a zone, against the region's own numbers (DenseWood x2.5 trees, Glade x0.15...). */
	float TreeFactor(EZone Zone);
	float GrassFactor(EZone Zone);

	/** What grows only in this zone (Kenney mesh names), with its tint and how many per 64 m square. */
	struct FZonePlant
	{
		const TCHAR* Mesh;
		FLinearColor Tint;
		float PerSquare;
		float MinScale;
		float MaxScale;
	};
	TConstArrayView<FZonePlant> Plants(EZone Zone);

	FString ZoneName(EZone Zone);
}
