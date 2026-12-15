#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ForestCharacterTools.generated.h"

class USkeleton;
class UBlendSpace;
class UAnimSequence;

/**
 * Helpers for the character silhouettes (Content/Python/lowpoly_character_v2.py).
 *
 * The silhouettes (average, grandma, chibi...) are meshes on Quinn's skeleton whose
 * bones sit in other places: shorter legs, a bigger head, a hunched back.  For
 * Quinn's animations to keep those proportions, each bone must take its length from
 * the mesh, not from the animation: "Skeleton" translation retargeting, except the
 * root (the animation's own) and the pelvis (the animation's, scaled to the mesh's
 * height, so short legs still reach the ground).
 */
UCLASS()
class FORESTGAME_API UForestCharacterTools : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Sets the translation retargeting of every bone as described above; returns how many bones changed. */
	UFUNCTION(BlueprintCallable, Category = "Forest|Character")
	static int32 UseMeshProportions(USkeleton* Skeleton);

	/** True if the skeleton is already set up for the silhouettes. */
	UFUNCTION(BlueprintPure, Category = "Forest|Character")
	static bool UsesMeshProportions(const USkeleton* Skeleton);

	/**
	 * Editor only (Content/Python/iwb_ual.py): replaces every sample of a blend space and
	 * rebuilds its triangulation (setting its samples from Python leaves the old one).
	 */
	UFUNCTION(BlueprintCallable, Category = "Forest|Character")
	static int32 SetBlendSpaceSamples(UBlendSpace* Space, const TArray<UAnimSequence*>& Animations, const TArray<FVector>& Values);
};
