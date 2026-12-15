#include "ForestGait.h"
#include "ForestGods.h"
#include "ForestGestures.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "ForestHearth.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "HAL/IConsoleManager.h"

namespace
{
	/** The blend space's samples (BS_Idle_Walk_Run, iwb_ual.py): the Universal Animation Library's walk and its fastest clip, the sprint. */
	constexpr float ClipWalk = 100.0f;
	constexpr float ClipJog = 825.0f;
	/** How fast the player goes: a brisk walk (between the two clips), a real run with Shift. */
	constexpr float WalkSpeed = 460.0f;
	constexpr float RunSpeed = 820.0f;
	/** Ctrl held: a real slow walk, the pack's walk clip played a little quicker to keep the feet on the ground. */
	constexpr float StrollSpeed = 130.0f;
	constexpr float StrollStep = 1.25f;
	/** Swimming (UForestGestures) is slower than walking. */
	constexpr float SwimSlow = 0.55f;
	/** Quinn's hip above its ankle, in its reference pose. */
	constexpr float QuinnLegs = 87.34f;
	/**
	 * How much faster short legs step: 1 would keep the feet exactly on the ground but a tiny
	 * chibi would patter at 3.6 times Quinn's pace; a little less slide reads better than frenzy.
	 */
	constexpr float StepPower = 0.75f;
	constexpr float LightFeet = 1.35f;
	/** A snappy jump, about 3.9 m high (v^2 / 2g), quick to rise and quick to land. */
	constexpr float JumpSpeed = 1060.0f;
	constexpr float JumpGravity = 1.45f;

	TAutoConsoleVariable<int32> CVarAutoWalk(
		TEXT("Forest.AutoWalk"), 0,
		TEXT("For tests and videos: the player walks straight ahead by itself (1), or runs (2); 0 stops."));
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

	const int32 AutoWalk = CVarAutoWalk.GetValueOnGameThread();
	bRunning = AutoWalk == 2 || Controller->IsInputKeyDown(EKeys::LeftShift) || Controller->IsInputKeyDown(EKeys::RightShift);
	if (AutoWalk > 0)
	{
		Player->AddMovementInput(Player->GetActorForwardVector(), 1.0f);
	}
	const UForestHearth* Hearth = UForestHearth::Get(this);
	// Light feet (the hearth) and the Air god's gift.
	const UForestGods* Gods = UForestGods::Get(this);
	const float Boost = (Hearth && Hearth->HasLightFeet() ? LightFeet : 1.0f) * (Gods ? Gods->GetSpeedBoost() : 1.0f);
	const bool bStrolling = !bRunning && (Controller->IsInputKeyDown(EKeys::LeftControl) || Controller->IsInputKeyDown(EKeys::RightControl));
	const UForestGestures* Gestures = UForestGestures::Get(this);
	const bool bSwimming = Gestures && Gestures->IsSwimming();
	Movement->MaxWalkSpeed = (bRunning ? RunSpeed : bStrolling ? StrollSpeed : WalkSpeed) * Boost * (bSwimming ? SwimSlow : 1.0f);
	// A real jump (about 3 m), a little floaty at the top, steerable in the air.
	Movement->JumpZVelocity = JumpSpeed;
	Movement->GravityScale = JumpGravity;
	Movement->AirControl = 0.7f;
	// A second jump in the air: out of the deepest hollows.
	Player->JumpMaxCount = 2;
	// Smoother turns: the body swings round instead of snapping.
	Movement->RotationRate = FRotator(0.0f, 420.0f, 0.0f);

	// The body leans into its turns and a little forward when it runs, and settles when it stops.
	if (!Controller->IsMoveInputIgnored())
	{
		if (!bHaveBase)
		{
			BaseMeshRotation = Body->GetRelativeRotation();
			LastYaw = Player->GetActorRotation().Yaw;
			bHaveBase = true;
		}
		const float Step = FMath::Max(DeltaSeconds, 0.001f);
		const float Yaw = Player->GetActorRotation().Yaw;
		const float Turning = FMath::FindDeltaAngleDegrees(LastYaw, Yaw) / Step;   // degrees a second
		LastYaw = Yaw;
		const float Pace = FMath::Clamp(Player->GetVelocity().Size2D() / RunSpeed, 0.0f, 1.0f);
		const bool bGround = Movement->IsMovingOnGround();
		const float WantLean = bGround ? FMath::Clamp(Turning * Pace * 0.035f, -9.0f, 9.0f) : 0.0f;
		// The clips already lean into their stride (iwb_ual.STAND_TALL): only a touch more at a run.
		const float WantTilt = bGround && bRunning ? Pace * 2.5f : 0.0f;
		Lean = FMath::FInterpTo(Lean, WantLean, DeltaSeconds, 6.0f);
		Tilt = FMath::FInterpTo(Tilt, WantTilt, DeltaSeconds, 4.0f);
		// Tilted around the feet, in the character's own frame: roll leans into the turn, a negative pitch bows forward.
		Body->SetRelativeRotation(FRotator(FQuat(FRotator(-Tilt, 0.0f, Lean)) * FQuat(BaseMeshRotation)));
	}

	// Steps quicken only while walking: idling, waking up and the other clips keep their own pace.
	const float Moving = FMath::Clamp(Player->GetVelocity().Size2D() / ClipWalk, 0.0f, 1.0f);
	const bool bOnGround = Movement->IsMovingOnGround();
	// Past the jog (light feet) the blend space can go no faster: the clip itself must.
	const float Faster = bRunning ? RunSpeed / ClipJog : bStrolling ? StrollStep : 1.0f;
	const float Rate = FMath::Pow(Legs, -StepPower) * Faster * (bRunning ? Boost : 1.0f);
	// Swimming plays its own clip at its own pace.
	Body->GlobalAnimRateScale = bOnGround && !bSwimming ? FMath::Lerp(1.0f, Rate, Moving) : 1.0f;
}
