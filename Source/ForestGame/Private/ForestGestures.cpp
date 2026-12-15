#include "ForestGestures.h"
#include "ForestEndlessWorld.h"
#include "ForestGait.h"
#include "ForestBuilding.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/IConsoleManager.h"

namespace
{
	const FName GestureSlot(TEXT("DefaultSlot"));
	/** The pack's clips, retargeted onto Quinn (iwb_ual.py). */
	const TCHAR* ClipFolder = TEXT("/Game/WorldBuilder/Animation/UAL/OnQuinn/");
	const TCHAR* StumpMesh = TEXT("/Game/WorldBuilder/Imported/Kenney/stump_round.stump_round");

	/** Deep enough to swim (feet this far under the surface), and shallow enough to wade again. */
	constexpr float SwimDepth = 85.0f;
	constexpr float WadeDepth = 60.0f;
	/** The swim clips keep the body around their root: it sits this far under the surface. */
	constexpr float SwimSink = 10.0f;
	/** Standing still this long by a burning campfire, the player sits down. */
	constexpr float SitAfter = 2.5f;
	constexpr float FireReach = 500.0f;
	/** The sitting clip's seat on Quinn: this high, this far behind the feet. */
	constexpr float SeatHeight = 47.0f;
	constexpr float SeatBack = 35.0f;
	/** stump_round's height (from its bounds: -5 to 15.65). */
	constexpr float StumpBottom = -5.0f;
	constexpr float StumpHeight = 20.65f;

	// Tests and the presentation: straight into the nearest deep lake.
	FAutoConsoleCommandWithWorld GSwimCommand(
		TEXT("Forest.Swim"),
		TEXT("Moves the player into the nearest deep water of the endless world, to swim."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			AForestEndlessWorld* Endless = AForestEndlessWorld::Get(World);
			APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
			ACharacter* Player = Controller ? Cast<ACharacter>(Controller->GetPawn()) : nullptr;
			if (!Endless || !Player)
			{
				return;
			}
			const FVector From = Player->GetActorLocation();
			for (float Radius = 0.0f; Radius < 60000.0f; Radius += 300.0f)
			{
				const int32 Steps = FMath::Max(1, FMath::RoundToInt(Radius / 400.0f));
				for (int32 Step = 0; Step < Steps; ++Step)
				{
					const float Angle = 2.0f * PI * Step / Steps;
					const float X = From.X + Radius * FMath::Cos(Angle);
					const float Y = From.Y + Radius * FMath::Sin(Angle);
					// A lake on the island: the deep water around it sends the player back ashore (KeepOnIsland).
					if (Endless->WaterHeightAt(X, Y) - Endless->HeightAt(X, Y) < 180.0f || FVector2D(X, Y).Size() > Endless->WorldRadius - 16000.0f)
					{
						continue;
					}
					const FVector Spot(X, Y, Endless->HeightAt(X, Y) + Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 10.0f);
					Endless->PrepareAround(Spot);
					Player->SetActorLocation(Spot + FVector(0.0f, 0.0f, 40.0f), false, nullptr, ETeleportType::TeleportPhysics);
					UE_LOG(LogTemp, Display, TEXT("Swim: water %.0f cm deep at %.0f, %.0f"), Endless->WaterHeightAt(X, Y) - Endless->HeightAt(X, Y), X, Y);
					return;
				}
			}
			UE_LOG(LogTemp, Display, TEXT("Swim: no deep lake on the island"));
		}));
}

bool UForestGestures::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UForestGestures::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UForestGestures, STATGROUP_Tickables);
}

UForestGestures* UForestGestures::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UForestGestures>() : nullptr;
}

void UForestGestures::Deinitialize()
{
	if (SeatActor)
	{
		SeatActor->Destroy();
		SeatActor = nullptr;
	}
	Super::Deinitialize();
}

UAnimSequence* UForestGestures::Clip(const TCHAR* Name)
{
	const FName Key(Name);
	if (TObjectPtr<UAnimSequence>* Found = Clips.Find(Key))
	{
		return *Found;
	}
	const FString Path = FString::Printf(TEXT("%sUAL_%s.UAL_%s"), ClipFolder, Name, Name);
	UAnimSequence* Sequence = LoadObject<UAnimSequence>(nullptr, *Path);
	Clips.Add(Key, Sequence);
	return Sequence;
}

static UAnimInstance* PlayerAnim(const UWorld* World)
{
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	const ACharacter* Player = Controller ? Cast<ACharacter>(Controller->GetPawn()) : nullptr;
	return Player && Player->GetMesh() ? Player->GetMesh()->GetAnimInstance() : nullptr;
}

void UForestGestures::Loop(UAnimSequence* Sequence, float BlendIn)
{
	UAnimInstance* Anim = PlayerAnim(GetWorld());
	if (Anim && Sequence)
	{
		Anim->PlaySlotAnimationAsDynamicMontage(Sequence, GestureSlot, BlendIn, 0.25f, 1.0f, 100000);
	}
	Looping = Sequence;
}

void UForestGestures::StopLoop(float BlendOut)
{
	if (UAnimInstance* Anim = PlayerAnim(GetWorld()))
	{
		Anim->StopSlotAnimation(BlendOut, GestureSlot);
	}
	Looping = nullptr;
}

void UForestGestures::StandUp()
{
	if (bSitting)
	{
		StopLoop(0.35f);
	}
	bSitting = false;
	bSitLooping = false;
	Still = 0.0f;
	if (SeatActor)
	{
		SeatActor->Destroy();
		SeatActor = nullptr;
		Seat = nullptr;
	}
}

void UForestGestures::Play(EForestGesture Gesture)
{
	if (bSwimming)
	{
		return;
	}
	StandUp();
	UAnimInstance* Anim = PlayerAnim(GetWorld());
	if (!Anim)
	{
		return;
	}
	Looping = nullptr;
	switch (Gesture)
	{
	case EForestGesture::PickUp:
		if (UAnimSequence* Sequence = Clip(TEXT("PickUp_Table")))
		{
			Anim->PlaySlotAnimationAsDynamicMontage(Sequence, GestureSlot, 0.12f, 0.2f, 1.15f, 1);
		}
		break;
	case EForestGesture::Spell:
		if (UAnimSequence* Sequence = Clip(TEXT("Spell_Simple_Shoot")))
		{
			Anim->PlaySlotAnimationAsDynamicMontage(Sequence, GestureSlot, 0.15f, 0.3f, 0.7f, 1);
		}
		break;
	}
}

void UForestGestures::Tick(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	ACharacter* Player = Controller ? Cast<ACharacter>(Controller->GetPawn()) : nullptr;
	USkeletalMeshComponent* Body = Player ? Player->GetMesh() : nullptr;
	UCharacterMovementComponent* Movement = Player ? Player->GetCharacterMovement() : nullptr;
	if (!Body || !Movement || !Body->GetAnimInstance())
	{
		return;
	}
	// Waking up, sleeping, cinematics: they move the body themselves.
	if (Controller->IsMoveInputIgnored())
	{
		StandUp();
		return;
	}

	const FVector Here = Player->GetActorLocation();
	const float Feet = Here.Z - Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float Speed = Player->GetVelocity().Size2D();
	const bool bPushing = Movement->GetCurrentAcceleration().SizeSquared() > 1.0f;

	// --- Swimming: the lakes have no collision, so the capsule walks on the bottom
	// while the body floats up to the surface and swims.
	float Depth = -1.0f;
	if (const AForestEndlessWorld* Endless = AForestEndlessWorld::Get(this))
	{
		if (Endless->IsUnderWater(Here.X, Here.Y))
		{
			Depth = Endless->WaterHeightAt(Here.X, Here.Y) - Feet;
		}
	}
	const bool bWasSwimming = bSwimming;
	bSwimming = bSwimming ? Depth > WadeDepth : Depth > SwimDepth;
	USpringArmComponent* Arm = Player->FindComponentByClass<USpringArmComponent>();
	if (bSwimming && !bWasSwimming)
	{
		UE_LOG(LogTemp, Display, TEXT("Gestures: swimming (%.0f cm deep)"), Depth);
		StandUp();
		if (Lift < 0.5f)
		{
			// Where the body and the camera sit on land (the intro and the wake-up move the body too).
			BaseMeshZ = Body->GetRelativeLocation().Z;
			BaseArmZ = Arm ? Arm->TargetOffset.Z : 0.0f;
			bHaveBase = true;
		}
	}
	const float WantLift = bSwimming ? FMath::Clamp(Depth - SwimSink, 0.0f, 2000.0f) : 0.0f;
	if (bHaveBase && (bSwimming || Lift > 0.0f))
	{
		Lift = FMath::FInterpTo(Lift, WantLift, DeltaSeconds, 4.0f);
		if (!bSwimming && Lift < 0.5f)
		{
			Lift = 0.0f;
		}
		FVector Location = Body->GetRelativeLocation();
		Location.Z = BaseMeshZ + Lift;
		Body->SetRelativeLocation(Location);
		if (Arm)
		{
			Arm->TargetOffset.Z = BaseArmZ + Lift;
		}
	}
	if (bSwimming)
	{
		UAnimSequence* Want = Clip(Speed > 60.0f ? TEXT("Swim_Fwd_Loop") : TEXT("Swim_Idle_Loop"));
		if (Want != Looping)
		{
			Loop(Want, 0.3f);
		}
		return;
	}
	if (bWasSwimming)
	{
		StopLoop(0.3f);
	}

	// --- Sitting by the fire.
	const bool bMoving = Speed > 10.0f || bPushing || !Movement->IsMovingOnGround();
	if (bSitting)
	{
		if (bMoving)
		{
			StandUp();
			return;
		}
		SitClock += DeltaSeconds;
		UAnimSequence* Enter = Clip(TEXT("Sitting_Enter"));
		if (!bSitLooping && SitClock > (Enter ? Enter->GetPlayLength() * 0.95f : 0.0f))
		{
			Loop(Clip(TEXT("Sitting_Idle_Loop")), 0.15f);
			bSitLooping = true;
		}
		return;
	}
	Still = bMoving ? 0.0f : Still + DeltaSeconds;
	if (Still < SitAfter)
	{
		return;
	}
	const AForestBuilding* Fire = nullptr;
	for (TActorIterator<AForestBuilding> It(World); It; ++It)
	{
		if (It->GetBuildingType() == TEXT("Campfire") && It->IsBurning() && FVector::Dist2D(Here, It->GetActorLocation()) < FireReach)
		{
			Fire = *It;
			break;
		}
	}
	if (!Fire)
	{
		Still = SitAfter - 1.0f;   // look again in a second
		return;
	}
	// Face the fire, a stump under the seat, and down.
	FVector ToFire = Fire->GetActorLocation() - Here;
	ToFire.Z = 0.0f;
	if (!ToFire.IsNearlyZero())
	{
		Player->SetActorRotation(ToFire.Rotation());
	}
	const UForestGait* Gait = UForestGait::Get(this);
	const float Legs = Gait ? Gait->GetLegs() : 1.0f;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector Behind = FVector(Here.X, Here.Y, Feet) - Player->GetActorForwardVector() * SeatBack * Legs;
	if (AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Behind), Params))
	{
		USceneComponent* Root = NewObject<USceneComponent>(Actor);
		Actor->SetRootComponent(Root);
		Root->RegisterComponent();
		Actor->SetActorLocation(Behind);
		UStaticMeshComponent* Stump = NewObject<UStaticMeshComponent>(Actor);
		Stump->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, StumpMesh));
		Stump->SetupAttachment(Root);
		Stump->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		const float Tall = SeatHeight * Legs / StumpHeight;
		Stump->SetRelativeScale3D(FVector(1.7f, 1.7f, Tall));
		Stump->SetRelativeLocation(FVector(0.0f, 0.0f, -StumpBottom * Tall));
		Stump->RegisterComponent();
		SeatActor = Actor;
		Seat = Stump;
	}
	if (UAnimSequence* Enter = Clip(TEXT("Sitting_Enter")))
	{
		Body->GetAnimInstance()->PlaySlotAnimationAsDynamicMontage(Enter, GestureSlot, 0.2f, 0.1f, 1.0f, 1);
	}
	Looping = nullptr;
	UE_LOG(LogTemp, Display, TEXT("Gestures: sitting by the fire"));
	bSitting = true;
	bSitLooping = false;
	SitClock = 0.0f;
}
