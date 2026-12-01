#pragma once

#include "CoreMinimal.h"

/**
 * What the player can carry and what they can build with it.
 *
 * Items: Mushroom and Berry are food for the animals; Wood and Stone are for
 * building; Plank, Fiber and Resin are for blocks and crafting (ForestBlocks); roast
 * berries, grilled mushrooms and forest soup are cooked on the campfire.  Recipes are the camp pieces of the build menu (B): each one costs
 * a few items and is placed in the world as an AForestBuilding.
 */
namespace ForestCrafting
{
	struct FCost
	{
		FName Item;
		int32 Amount;
	};

	struct FRecipe
	{
		FName Id;
		const TCHAR* English;
		const TCHAR* French;
		const TCHAR* EnglishHint;
		const TCHAR* FrenchHint;
		TArray<FCost> Cost;
	};

	extern const FName Mushroom;
	extern const FName Berry;
	extern const FName Wood;
	extern const FName Stone;
	/** Cut from wood at the workbench; for plank blocks and doors. */
	extern const FName Plank;
	/** Pulled from berry bushes; for leaf blocks, tools and rope. */
	extern const FName Fiber;
	/** Found in wood piles and on trees hit with the axe; for torches and glow blocks. */
	extern const FName Resin;
	/** Meals cooked on a campfire (K, see UForestHearth): they feed the player, not the animals. */
	extern const FName RoastBerries;
	extern const FName GrilledMushroom;
	extern const FName ForestSoup;
	extern const FName HerbTea;
	extern const FName BerryJam;
	extern const FName MushroomStew;
	extern const FName ForestFeast;
	/** Wild herbs, picked in the meadows and the highlands: for tea, stew and the treat. */
	extern const FName Herbs;
	/** Cooked for the animals, not for the player: it tames three times faster. */
	extern const FName AnimalTreat;
	/** What a meal forgotten on the fire becomes; it feeds a campfire like two logs. */
	extern const FName Charcoal;

	/** Every item, in the order the HUD lists them. */
	FORESTGAME_API const TArray<FName>& Items();

	/** Food the animals eat (raw berries and mushrooms). */
	FORESTGAME_API bool IsFood(FName Item);

	/** A cooked meal (for the player). */
	FORESTGAME_API bool IsMeal(FName Item);

	/** The basket always lists this item, even at 0 (the others only show once found). */
	FORESTGAME_API bool AlwaysListed(FName Item);

	/** "Wood" / "Bois", or "3 wood" / "3 bois" when Count is given. */
	FORESTGAME_API FString ItemName(FName Item, int32 Count = -1);

	/** The build menu, in the order of the keys 1, 2, 3... */
	FORESTGAME_API const TArray<FRecipe>& Recipes();

	FORESTGAME_API const FRecipe* FindRecipe(FName Id);

	/** "3 wood + 2 stone" */
	FORESTGAME_API FString CostText(const FRecipe& Recipe);
}
