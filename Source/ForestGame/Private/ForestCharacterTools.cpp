#include "ForestCharacterTools.h"

#include "Animation/Skeleton.h"
#include "ForestGame.h"

namespace
{
	EBoneTranslationRetargetingMode::Type WantedMode(const FName Bone, int32 Index)
	{
		if (Index == 0)
		{
			return EBoneTranslationRetargetingMode::Animation;
		}
		if (Bone == TEXT("pelvis"))
		{
			return EBoneTranslationRetargetingMode::AnimationScaled;
		}
		return EBoneTranslationRetargetingMode::Skeleton;
	}
}

int32 UForestCharacterTools::UseMeshProportions(USkeleton* Skeleton)
{
	if (!Skeleton)
	{
		return 0;
	}
	const FReferenceSkeleton& Reference = Skeleton->GetReferenceSkeleton();
	int32 Changed = 0;
	for (int32 Index = 0; Index < Reference.GetNum(); ++Index)
	{
		const EBoneTranslationRetargetingMode::Type Mode = WantedMode(Reference.GetBoneName(Index), Index);
		if (Skeleton->GetBoneTranslationRetargetingMode(Index) != Mode)
		{
			Skeleton->SetBoneTranslationRetargetingMode(Index, Mode);
			++Changed;
		}
	}
	if (Changed > 0)
	{
		UE_LOG(LogForestGame, Log, TEXT("%s: %d bones now take their length from the mesh (silhouettes)."), *Skeleton->GetName(), Changed);
	}
	return Changed;
}

bool UForestCharacterTools::UsesMeshProportions(const USkeleton* Skeleton)
{
	if (!Skeleton)
	{
		return false;
	}
	const FReferenceSkeleton& Reference = Skeleton->GetReferenceSkeleton();
	for (int32 Index = 0; Index < Reference.GetNum(); ++Index)
	{
		if (Skeleton->GetBoneTranslationRetargetingMode(Index) != WantedMode(Reference.GetBoneName(Index), Index))
		{
			return false;
		}
	}
	return true;
}
