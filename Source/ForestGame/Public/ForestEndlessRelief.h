#pragma once

#include "CoreMinimal.h"

/**
 * The small relief of the endless world: what you feel under your feet as you walk.
 *
 * The big shapes (hills, ranges, valleys) stay in AForestEndlessWorld::Relief, but much
 * lower (BigVolumes); the land's character comes from the small things, in patches:
 * - knolls and humps a metre or two high, a few metres across;
 * - little hollows and dips where the rain gathers;
 * - small banks (talus), half a metre steps that wind across the meadows;
 * - low ridges, like old roots or a buried wall under the grass.
 * Some places are full of them, some stay smooth: never the same everywhere.
 */
namespace ForestRelief
{
	/** How much of the big hills and ranges is kept (1 = as before). */
	constexpr float BigVolumes = 0.4f;

	/** The small ups and downs at this spot, in cm (about -2.5 m .. +3 m). */
	float Small(float X, float Y, int32 Seed);
}
