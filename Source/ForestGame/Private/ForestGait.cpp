#include "ForestGait.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "ForestHearth.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

namespace
{
	/** The blend space's samples (BS_Idle_Walk_Run): Quinn's walk and jog. */
	constexpr float WalkSpeed = 300.0f;
	constexpr float RunSpeed = 600.0f;
	/** Quinn's hip above its ankle, in its reference pose. */
	constexpr float QuinnLegs = 87.34f;
	/**
	 * How much faster short legs step: 1 would keep the feet exactly on the ground but a tiny
	 * chibi would patter at 3.6 times Quinn's pace; a little less slide reads better than frenzy.
	 */
	constexpr float StepPower = 0.75f;
	constexpr float LightFeet = 1.35f;
}

bool UForestGait::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UForestGait::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UForestGait, STATGROUP_Tickables);
}

UForestGait* UForestGait::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UForestGait>() : nullptr;
}

float UForestGait::MeasureLegs(const USkeletalMesh* Mesh)
{
	if (!Mesh)
	{
		return 1.0f;
	}
	const FReferenceSkeleton& Skeleton = Mesh->GetRefSkeleton();
	const TArray<FTransform>& Pose = Skeleton.GetRefBonePose();
	// A bone's place in the mesh: its local offsets added up its chain of parents.
	auto Place = [&](const TCHAR* Name)
	{
		int32 Bone = Skeleton.FindBoneIndex(Name);
		if (Bone == INDEX_NONE)
		{
			return TOptional<FVector>();
		}
		FTransform Total = FTransform::Identity;
		while (Bone != INDEX_NONE)
		{
			Total = Total * Pose[Bone];
			Bone = Skeleton.GetParentIndex(Bone);
		}
		return TOptional<FVector>(Total.GetLocation());
	};
	const TOptional<FVector> Hip = Place(TEXT("thigh_l"));
	const TOptional<FVector> Ankle = Place(TEXT("foot_l"));
	if (!Hip || !Ankle)
	{
		return 1.0f;
	}
	return FMath::Clamp((Hip->Z - Ankle->Z) / QuinnLegs, 0.2f, 1.5f);
}

void UForestGait::Tick(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	ACharacter* Player = Controller ? Cast<ACharacter>(Controller->GetPawn()) : nullptr;
	USkeletalMeshComponent* Body = Player ? Player->GetMesh() : nullptr;
	UCharacterMovementComponent* Movement = Player ? Player->GetCharacterMovement() : nullptr;
	if (!Body || !Movement)
	{
		return;
	}
	const USkeletalMesh* Mesh = Body->GetSkeletalMeshAsset();
	if (MeasuredMesh.Get() != Mesh)
	{
		MeasuredMesh = Mesh;
		Legs = MeasureLegs(Mesh);
	}

	bRunning = Controller->IsInputKeyDown(EKeys::LeftShift) || Controller->IsInputKeyDown(EKeys::RightShift);
	const UForestHearth* Hearth = UForestHearth::Get(this);
	const float Boost = Hearth && Hearth->HasLightFeet() ? LightFeet : 1.0f;
	Movement->MaxWalkSpeed = (bRunning ? RunSpeed : WalkSpeed) * Boost;

	// Steps quicken only while walking: idling, waking up and the other clips keep their own pace.
	const float Moving = FMath::Clamp(Player->GetVelocity().Size2D() / WalkSpeed, 0.0f, 1.0f);
	const bool bOnGround = Movement->IsMovingOnGround();
	// Past the jog (light feet) the blend space can go no faster: the clip itself must.
	const float Rate = FMath::Pow(Legs, -StepPower) * (bRunning ? Boost : 1.0f);
	Body->GlobalAnimRateScale = bOnGround ? FMath::Lerp(1.0f, Rate, Moving) : 1.0f;
}
