#include "ForestCharacterTools.h"

#include "Animation/Skeleton.h"
#include "Animation/BlendSpace.h"
#include "Animation/AnimSequence.h"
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

int32 UForestCharacterTools::SetBlendSpaceSamples(UBlendSpace* Space, const TArray<UAnimSequence*>& Animations, const TArray<FVector>& Values)
{
#if WITH_EDITOR
	if (!Space || Animations.Num() != Values.Num())
	{
		return 0;
	}
	Space->Modify();
	for (int32 Index = Space->GetNumberOfBlendSamples() - 1; Index >= 0; --Index)
	{
		Space->DeleteSample(Index);
	}
	int32 Added = 0;
	for (int32 Index = 0; Index < Animations.Num(); ++Index)
	{
		if (Animations[Index] && Space->AddSample(Animations[Index], Values[Index]) != INDEX_NONE)
		{
			++Added;
		}
	}
	Space->ValidateSampleData();
	Space->ResampleData();
	Space->MarkPackageDirty();
	UE_LOG(LogForestGame, Log, TEXT("Blend space %s: %d samples, triangulation rebuilt."), *Space->GetName(), Added);
	return Added;
#else
	return 0;
#endif
}
