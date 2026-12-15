#include "ForestRescue.h"

#include "ForestEndlessWorld.h"
#include "ForestGameManager.h"
#include "ForestLanguage.h"

#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	constexpr float DeepEnough = 450.0f;     // the land around rises this much: a hollow
	constexpr float WanderRadius = 900.0f;   // staying within this circle counts as stuck
	constexpr float TellAfter = 5.0f;        // seconds stuck before the hint

	FAutoConsoleCommandWithWorld GUnstuckCommand(
		TEXT("Forest.Unstuck"),
		TEXT("Climb out of the hollow the player is in."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UForestRescue* Rescue = UForestRescue::Get(World))
			{
				Rescue->ClimbOut();
			}
		}));
}

bool UForestRescue::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UForestRescue::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UForestRescue, STATGROUP_Tickables);
}

UForestRescue* UForestRescue::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UForestRescue>() : nullptr;
}

float UForestRescue::HollowDepth(const FVector& Spot) const
{
	const AForestEndlessWorld* Endless = AForestEndlessWorld::Get(GetWorld());
	if (!Endless)
	{
		return 0.0f;
	}
	const float Here = Endless->HeightAt(Spot.X, Spot.Y);
	// On most sides (12 of 16) the land must rise: the depth is the 4th lowest rise.
	TArray<float> Rises;
	for (int32 Side = 0; Side < 16; ++Side)
	{
		const float Angle = Side * 2.0f * PI / 16.0f;
		float Highest = -1e9f;
		for (const float Distance : {1200.0f, 2000.0f, 3000.0f})
		{
			Highest = FMath::Max(Highest, Endless->HeightAt(Spot.X + FMath::Cos(Angle) * Distance, Spot.Y + FMath::Sin(Angle) * Distance));
		}
		Rises.Add(Highest - Here);
	}
	Rises.Sort();
	return Rises[3];
}

void UForestRescue::Tick(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	APawn* Player = Controller ? Controller->GetPawn() : nullptr;
	if (!Player || Controller->IsMoveInputIgnored())
	{
		bWaiting = true;
		return;
	}
	const FVector Spot = Player->GetActorLocation();
	// Just woke up (a new game, a saved one, after sleep or a faint): never at the bottom of a hollow.
	if (bWaiting)
	{
		bWaiting = false;
		const float Depth = HollowDepth(Spot);
		UE_LOG(LogTemp, Display, TEXT("Rescue: woke up %.0f cm deep in the land"), Depth);
		if (Depth > DeepEnough * 0.8f && ClimbOut())
		{
			return;
		}
	}
	CheckTimer -= DeltaSeconds;
	if (CheckTimer <= 0.0f)
	{
		CheckTimer = 1.0f;
		bInHollow = HollowDepth(Spot) > DeepEnough;
	}
	// Stuck: in a hollow, and still near the same place after a while.
	if (!bInHollow || FVector::Dist2D(Spot, Anchor) > WanderRadius)
	{
		Anchor = Spot;
		StuckTime = 0.0f;
		bTold = false;
	}
	else
	{
		StuckTime += DeltaSeconds;
	}
	if (bInHollow && StuckTime > TellAfter && !bTold)
	{
		bTold = true;
		if (AForestGameManager* Manager = AForestGameManager::Get(World))
		{
			Manager->ShowMessage(FText::FromString(ForestLanguage::Pick(
				TEXT("Stuck in this hollow?  Press X and the wind lifts you to its rim."),
				TEXT("Coincé·e dans ce creux ?  Appuie sur X : le vent te porte jusqu'au bord."))), 7.0f);
		}
	}
	if (bInHollow && Controller->WasInputKeyJustPressed(EKeys::X))
	{
		ClimbOut();
	}
}

bool UForestRescue::ClimbOut()
{
	UWorld* World = GetWorld();
	ACharacter* Player = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
	const AForestEndlessWorld* Endless = AForestEndlessWorld::Get(World);
	if (!Player || !Endless)
	{
		return false;
	}
	const FVector Spot = Player->GetActorLocation();
	const float Here = Endless->HeightAt(Spot.X, Spot.Y);
	// The nearest place, ring after ring, that is high, dry and not itself in a hollow.
	for (float Distance = 800.0f; Distance <= 9000.0f; Distance += 400.0f)
	{
		FVector Best = FVector::ZeroVector;
		float BestHeight = -1e9f;
		for (int32 Side = 0; Side < 24; ++Side)
		{
			const float Angle = Side * 2.0f * PI / 24.0f;
			const FVector Try(Spot.X + FMath::Cos(Angle) * Distance, Spot.Y + FMath::Sin(Angle) * Distance, 0.0f);
			const float Height = Endless->HeightAt(Try.X, Try.Y);
			if (Endless->IsUnderWater(Try.X, Try.Y) || Height < Here + DeepEnough * 0.6f)
			{
				continue;
			}
			if (Height > BestHeight && HollowDepth(FVector(Try.X, Try.Y, Height)) < DeepEnough * 0.5f)
			{
				BestHeight = Height;
				Best = Try;
			}
		}
		if (BestHeight > -1e8f)
		{
			Player->TeleportTo(FVector(Best.X, Best.Y, BestHeight + 160.0f), Player->GetActorRotation());
			Anchor = Player->GetActorLocation();
			StuckTime = 0.0f;
			bInHollow = false;
			if (AForestGameManager* Manager = AForestGameManager::Get(World))
			{
				Manager->ShowMessage(FText::FromString(ForestLanguage::Pick(TEXT("A gust of wind sets you down on the rim."), TEXT("Une bourrasque te dépose sur le bord."))), 4.0f);
			}
			return true;
		}
	}
	return false;
}
