#pragma once

#include "CoreMinimal.h"

/**
 * The wonders of the endless world: small strange waters scattered through the land.
 *
 * - Glow pool: a little lake whose water lights up at night, blue-green, with sparkles.
 * - Acid lake: a bright yellow-green lake that bubbles and glows; wading in it hurts.
 * - Hot spring: a turquoise pool ringed with orange minerals; columns of steam rise
 *   from it and from the vents around it; bathing in it heals.
 *
 * The world is cut into cells (CellSize); a cell holds at most one wonder.  This file
 * only decides where they are and what they are; AForestEndlessWorld digs their
 * basins, lays their water and steam, lights them, and makes them hurt or heal.
 */
namespace ForestWonders
{
	enum class EKind : uint8
	{
		GlowPool,
		AcidLake,
		HotSpring,
		Count
	};

	/** A cell of about this size (cm) holds at most one wonder. */
	constexpr float CellSize = 11000.0f;

	struct FWonder
	{
		EKind Kind = EKind::GlowPool;
		FVector2D Center = FVector2D::ZeroVector;
		/** Radius of the water (cm). */
		float Radius = 0.0f;
		/** How deep the basin is in its middle (cm). */
		float Depth = 0.0f;
		/** The water's surface (cm), set by the world once it knows the ground around. */
		float Surface = 0.0f;
		uint32 Hash = 0;
		/** False when the cell has no wonder (or the ground there did not suit one). */
		bool bValid = false;
	};

	/** The wonder a cell would hold (kind, centre, size), before the ground is checked. */
	bool InCell(int32 CX, int32 CY, int32 Seed, FWonder& Out);

	/** How much further the shore wanders out (or in) at this point, 0.8 .. 1.2 of the radius. */
	float ShoreScale(const FWonder& Wonder, float X, float Y);

	FString Name(EKind Kind);
	/** What the player reads when they first come near one. */
	FString FoundText(EKind Kind);
	/** Colour of the light it gives at night. */
	FLinearColor LightColor(EKind Kind);
	/** /Game path of its water's material. */
	const TCHAR* WaterMaterialPath(EKind Kind);
	/** /Game path of the rising steam's mesh. */
	const TCHAR* SteamMeshPath();
}
