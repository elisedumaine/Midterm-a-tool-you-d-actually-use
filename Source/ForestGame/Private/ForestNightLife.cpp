#include "ForestNightLife.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ForestAnimal.h"
#include "ForestEndlessWorld.h"
#include "ForestSky.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	const TCHAR* GlowPath = TEXT("/Game/WorldBuilder/Night/M_IWB_NightGlow.M_IWB_NightGlow");
	const TCHAR* AuraPath = TEXT("/Game/WorldBuilder/Night/M_IWB_NightAura.M_IWB_NightAura");

	// Custom data per instance: colour (3), brightness, shape (0 ball, 1 wing).
	constexpr int32 DataFloats = 5;

	// How the glowing balls are shared out.
	constexpr int32 MaxFireflies = 1100;
	constexpr int32 MothCount = 34;
	constexpr int32 SparkleCount = 360;
	constexpr int32 MaxAnimals = 24;
	constexpr int32 WispsPerAnimal = 3;
	constexpr int32 SporeCount = 320;
	constexpr int32 MaxPlants = 560;
	constexpr int32 FireflyStart = 0;
	constexpr int32 BodyStart = FireflyStart + MaxFireflies;
	constexpr int32 SparkleStart = BodyStart + MothCount;
	constexpr int32 WispStart = SparkleStart + SparkleCount;
	constexpr int32 SporeStart = WispStart + MaxAnimals * WispsPerAnimal;
	constexpr int32 CapStart = SporeStart + SporeCount;
	constexpr int32 BallCount = CapStart + MaxPlants;

	constexpr int32 LightCount = 10;
	constexpr float SwarmCell = 1900.0f;
	constexpr float SwarmRadius = 7000.0f;
	constexpr float GardenCell = 1400.0f;
	constexpr float GardenRadius = 6200.0f;

	/** A steady random number in [0, 1) from a few integers. */
	float Hash(int32 A, int32 B = 0, int32 C = 0)
	{
		uint32 H = uint32(A) * 0x8da6b343u ^ uint32(B) * 0xd8163841u ^ uint32(C) * 0xcb1ab31fu;
		H ^= H >> 13;
		H *= 0x5bd1e995u;
		H ^= H >> 15;
		return float(H & 0xFFFFFFu) / float(0x1000000);
	}

	float Smooth(float Edge0, float Edge1, float X)
	{
		const float T = FMath::Clamp((X - Edge0) / (Edge1 - Edge0), 0.0f, 1.0f);
		return T * T * (3.0f - 2.0f * T);
	}

	// The palette of the night.
	const FLinearColor FireflyGold(0.85f, 1.0f, 0.22f);
	const FLinearColor SnowSprite(0.55f, 0.78f, 1.0f);
	const FLinearColor Fantasy[] = {
		FLinearColor(0.18f, 0.85f, 1.0f),   // cyan
		FLinearColor(0.62f, 0.32f, 1.0f),   // violet
		FLinearColor(1.0f, 0.32f, 0.78f),   // pink
		FLinearColor(1.0f, 0.72f, 0.25f),   // gold
		FLinearColor(0.3f, 1.0f, 0.68f),    // mint
	};
	constexpr int32 FantasyCount = UE_ARRAY_COUNT(Fantasy);

	FLinearColor FantasyColour(float Pick)
	{
		return Fantasy[FMath::Clamp(int32(Pick * FantasyCount), 0, FantasyCount - 1)];
	}

	FTransform Hidden()
	{
		return FTransform(FQuat::Identity, FVector(0.0f, 0.0f, -100000.0f), FVector(0.0001f));
	}

	FAutoConsoleCommandWithWorldAndArgs GNightLifeCommand(
		TEXT("Forest.NightLife"),
		TEXT("Forest.NightLife [hour]: jumps to that hour (22 by default) and prints the night's glowing life."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (AForestSky* Sky = AForestSky::Get(World))
			{
				const float Hour = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 22.0f;
				Sky->SetMoment(Hour, Sky->GetWeather(), false);
			}
			if (UForestNightLife* Life = UForestNightLife::Get(World))
			{
				UE_LOG(LogTemp, Display, TEXT("%s"), *Life->Describe());
			}
		}));
}

bool UForestNightLife::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UForestNightLife::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UForestNightLife, STATGROUP_Tickables);
}

UForestNightLife* UForestNightLife::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UForestNightLife>() : nullptr;
}

FString UForestNightLife::Describe() const
{
	return FString::Printf(TEXT("Night %.2f: %d firefly swarms, %d glowing gardens, %d moths, %d glowing animals%s"),
		Night, Swarms.Num(), Gardens.Num(), Moths.Num(), Auras.Num(), bWinter ? TEXT(" (winter: snow sprites)") : TEXT(""));
}

bool UForestNightLife::EnsureVisuals()
{
	if (Holder.IsValid())
	{
		return Balls.IsValid() && Stems.IsValid() && Wings.IsValid();
	}
	UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, GlowPath);
	if (!Glow)
	{
		return false;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Actor = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Actor)
	{
		return false;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Actor);
	Actor->SetRootComponent(Root);
	Root->RegisterComponent();
	Holder = Actor;

	auto Instanced = [Actor, Root, Glow](const TCHAR* MeshPath, int32 Count, TArray<FTransform>& Transforms, TArray<float>& Data)
	{
		UInstancedStaticMeshComponent* Mesh = NewObject<UInstancedStaticMeshComponent>(Actor);
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, MeshPath));
		Mesh->SetupAttachment(Root);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetMaterial(0, Glow);
		Mesh->SetNumCustomDataFloats(DataFloats);
		// The instances move all over the place around the player: never cull the whole batch.
		Mesh->SetBoundsScale(50.0f);
		Mesh->RegisterComponent();
		Transforms.Init(Hidden(), Count);
		Data.Init(0.0f, Count * DataFloats);
		Mesh->AddInstances(Transforms, false, true);
		Mesh->SetVisibility(false);
		return Mesh;
	};
	Balls = Instanced(TEXT("/Engine/BasicShapes/Sphere.Sphere"), BallCount, BallTransforms, BallData);
	Stems = Instanced(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), MaxPlants, StemTransforms, StemData);
	Wings = Instanced(TEXT("/Engine/BasicShapes/Plane.Plane"), MothCount * 4, WingTransforms, WingData);

	for (int32 Index = 0; Index < LightCount; ++Index)
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(Actor);
		Light->SetupAttachment(Root);
		Light->SetAbsolute(true, true, true);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(0.0f);
		Light->SetCastShadows(false);
		Light->SetSourceRadius(20.0f);
		Light->RegisterComponent();
		Lights.Add(Light);
	}
	Sparkles.SetNum(SparkleCount);
	return true;
}

float UForestNightLife::ComputeNight() const
{
	const AForestSky* Sky = AForestSky::Get(GetWorld());
	if (!Sky)
	{
		return 0.0f;
	}
	// The glow wakes as the sun sets and fades as it rises.
	const float Hour = Sky->GetHour();
	const float Dusk = Smooth(18.6f, 20.3f, Hour);
	const float Dawn = 1.0f - Smooth(4.7f, 6.3f, Hour);
	return FMath::Max(Dusk, Dawn);
}

float UForestNightLife::Ground(float X, float Y, bool& bWater) const
{
	bWater = false;
	if (const AForestEndlessWorld* Land = AForestEndlessWorld::Get(GetWorld()))
	{
		bWater = Land->IsUnderWater(X, Y);
		return Land->HeightAt(X, Y);
	}
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(NightLifeGround), false);
	if (GetWorld()->LineTraceSingleByObjectType(Hit, FVector(X, Y, 50000.0f), FVector(X, Y, -20000.0f), FCollisionObjectQueryParams(ECC_WorldStatic), Query))
	{
		return Hit.ImpactPoint.Z;
	}
	bWater = true;
	return 0.0f;
}

void UForestNightLife::RefreshSpots(TMap<FIntPoint, FSpot>& Spots, float Cell, float Radius, bool bMushrooms, const FVector& View)
{
	// Forget the far ones...
	for (auto It = Spots.CreateIterator(); It; ++It)
	{
		if (FVector::Dist2D(It.Value().Centre, View) > Radius + Cell)
		{
			It.RemoveCurrent();
		}
	}
	// ... and find the near ones (each cell always gives the same spot).
	const int32 Reach = FMath::CeilToInt(Radius / Cell);
	const int32 CX = FMath::FloorToInt(View.X / Cell);
	const int32 CY = FMath::FloorToInt(View.Y / Cell);
	const int32 Salt = bMushrooms ? 7 : 3;
	for (int32 DX = -Reach; DX <= Reach; ++DX)
	{
		for (int32 DY = -Reach; DY <= Reach; ++DY)
		{
			const FIntPoint Key(CX + DX, CY + DY);
			if (Spots.Contains(Key) || Hash(Key.X, Key.Y, Salt) > (bMushrooms ? 0.42f : 0.55f))
			{
				continue;
			}
			const float X = (Key.X + 0.15f + 0.7f * Hash(Key.X, Key.Y, Salt + 1)) * Cell;
			const float Y = (Key.Y + 0.15f + 0.7f * Hash(Key.X, Key.Y, Salt + 2)) * Cell;
			if (FVector::Dist2D(FVector(X, Y, 0.0f), View) > Radius)
			{
				continue;
			}
			bool bWater = false;
			const float Z = Ground(X, Y, bWater);
			if (bWater && bMushrooms)
			{
				continue;
			}
			FSpot Spot;
			Spot.Centre = FVector(X, Y, Z);
			Spot.Seed = Hash(Key.X, Key.Y, Salt + 3);
			const float Rare = Hash(Key.X, Key.Y, Salt + 4);
			if (bMushrooms)
			{
				Spot.bFlowers = Rare < 0.35f;
				Spot.Colour = FantasyColour(Hash(Key.X, Key.Y, Salt + 5));
				Spot.Count = Spot.bFlowers ? 3 + int32(Spot.Seed * 5.0f) : 4 + int32(Spot.Seed * 7.0f);
				for (int32 Item = 0; Item < Spot.Count; ++Item)
				{
					const float Angle = Hash(Key.X, Key.Y, 100 + Item) * 2.0f * PI;
					const float Distance = 25.0f + 140.0f * FMath::Sqrt(Hash(Key.X, Key.Y, 200 + Item));
					const float IX = X + FMath::Cos(Angle) * Distance;
					const float IY = Y + FMath::Sin(Angle) * Distance;
					bool bWet = false;
					const float IZ = Ground(IX, IY, bWet);
					if (!bWet)
					{
						Spot.Items.Add(FVector4f(float(IX), float(IY), float(IZ), 0.6f + 0.8f * Hash(Key.X, Key.Y, 300 + Item)));
					}
				}
			}
			else
			{
				// Fireflies are golden; one swarm in four is a fantasy colour.
				Spot.bFlowers = false;
				Spot.Colour = Rare < 0.25f ? FantasyColour(Hash(Key.X, Key.Y, Salt + 5)) : FireflyGold;
				// More of them over the water.
				Spot.Count = 12 + int32(Spot.Seed * 18.0f) + (bWater ? 14 : 0);
				if (bWater)
				{
					// Ground() gave the river bed: dance over the water's surface instead.
					FHitResult Hit;
					const bool bSurface = GetWorld()->LineTraceSingleByChannel(Hit, FVector(X, Y, Z + 5000.0f), FVector(X, Y, Z), ECC_Visibility);
					Spot.Centre.Z = bSurface ? Hit.ImpactPoint.Z : Z + 300.0f;
				}
			}
			Spots.Add(Key, MoveTemp(Spot));
		}
	}
}

void UForestNightLife::Tick(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	if (!World || !EnsureVisuals())
	{
		return;
	}
	const float Step = FMath::Min(DeltaSeconds, 0.1f);
	Time += Step;
	Night = ComputeNight();
	const AForestSky* Sky = AForestSky::Get(World);
	bWinter = Sky && Sky->bWinter;

	AnimalClock -= Step;
	if (AnimalClock <= 0.0f)
	{
		AnimalClock = 1.0f;
		RefreshAnimals(Night);
	}

	const bool bShow = Night > 0.005f;
	if (bShow != bShown)
	{
		bShown = bShow;
		for (const TWeakObjectPtr<UInstancedStaticMeshComponent>& Mesh : {Balls, Stems, Wings})
		{
			Mesh->SetVisibility(bShow);
		}
		if (!bShow)
		{
			for (const TWeakObjectPtr<UPointLightComponent>& Light : Lights)
			{
				if (Light.IsValid())
				{
					Light->SetIntensity(0.0f);
				}
			}
		}
	}
	if (!bShow)
	{
		return;
	}

	FVector View = FVector::ZeroVector;
	if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(World, 0))
	{
		View = Camera->GetCameraLocation();
	}
	if (const APawn* Player = UGameplayStatics::GetPlayerPawn(World, 0))
	{
		// The spots are found around the player (the camera may fly off in the intro).
		const FVector Feet = Player->GetActorLocation();
		if (FVector::Dist2D(Feet, View) < 3000.0f)
		{
			View = FVector(Feet.X, Feet.Y, View.Z);
		}
	}

	// Insects hide from the rain; winter has fewer (and they turn into snow sprites).
	float Insects = 1.0f;
	if (Sky && Sky->IsRaining())
	{
		Insects = 0.2f;
	}
	if (bWinter)
	{
		Insects *= 0.6f;
	}

	RefreshSpots(Swarms, SwarmCell, SwarmRadius, false, View);
	RefreshSpots(Gardens, GardenCell, GardenRadius, true, View);
	Candidates.Reset();
	UpdateFireflies(View, Insects);
	UpdateMoths(Step, View, Insects);
	UpdateSparkles(Step);
	UpdateGarden(View);
	UpdateAnimals(Step);
	UpdateLights(View);
	Flush();
}

void UForestNightLife::Ball(int32 Index, const FVector& Where, float Size, const FLinearColor& Colour, float Bright, float Shape)
{
	if (Bright <= 0.001f || Size <= 0.01f)
	{
		BallTransforms[Index] = Hidden();
		return;
	}
	// The engine sphere is 100 units across: Size is a radius in cm.
	BallTransforms[Index] = FTransform(FQuat::Identity, Where, FVector(Size / 50.0f));
	float* Data = &BallData[Index * DataFloats];
	Data[0] = Colour.R;
	Data[1] = Colour.G;
	Data[2] = Colour.B;
	Data[3] = Bright;
	Data[4] = Shape;
}

void UForestNightLife::UpdateFireflies(const FVector& View, float Insects)
{
	int32 Index = FireflyStart;
	const float Pace = bWinter ? 0.55f : 1.0f;
	for (const TPair<FIntPoint, FSpot>& Pair : Swarms)
	{
		const FSpot& Swarm = Pair.Value;
		const int32 Key = Pair.Key.X * 7919 + Pair.Key.Y;
		const FLinearColor Base = bWinter ? SnowSprite : Swarm.Colour;
		const float Radius = 260.0f + 260.0f * Swarm.Seed;
		const float Period = 2.4f + 2.2f * Swarm.Seed;
		// Now and then the swarm falls into step: its flashes ripple across it in waves.
		const float Sync = Smooth(0.55f, 0.85f, 0.5f + 0.5f * FMath::Sin(Time * 0.045f + Swarm.Seed * 40.0f));
		const float Edge = 1.0f - Smooth(SwarmRadius * 0.8f, SwarmRadius, FVector::Dist2D(Swarm.Centre, View));
		const int32 Shown = FMath::RoundToInt(Swarm.Count * Insects);
		float Sum = 0.0f;
		for (int32 Fly = 0; Fly < Swarm.Count && Index < FireflyStart + MaxFireflies; ++Fly, ++Index)
		{
			if (Fly >= Shown)
			{
				Ball(Index, FVector::ZeroVector, 0.0f, Base, 0.0f);
				continue;
			}
			const float R1 = Hash(Key, Fly, 11), R2 = Hash(Key, Fly, 12), R3 = Hash(Key, Fly, 13), R4 = Hash(Key, Fly, 14);
			const float T = Time * Pace;
			const FVector Wander(
				FMath::Sin(T * (0.21f + 0.2f * R1) + R2 * 30.0f) * Radius * R3 + FMath::Sin(T * 2.7f + R1 * 9.0f) * 9.0f,
				FMath::Cos(T * (0.18f + 0.2f * R2) + R3 * 30.0f) * Radius * R1 + FMath::Cos(T * 2.3f + R2 * 9.0f) * 9.0f,
				35.0f + 200.0f * R4 + FMath::Sin(T * (0.35f + 0.3f * R3) + R4 * 20.0f) * 45.0f);
			const FVector Where = Swarm.Centre + Wander;
			// A quick flash and a slow fade; in step, the phase follows the position (a wave).
			const float Phase = FMath::Lerp(R4, (Wander.X + Wander.Y) / 900.0f, Sync);
			const float Cycle = FMath::Frac(Time / Period + Phase);
			const float Flash = Cycle < 0.07f ? Cycle / 0.07f : FMath::Exp(-(Cycle - 0.07f) * 9.0f);
			const float Glow = 0.05f + Flash;
			// One in seven wears another colour.
			const FLinearColor Colour = (!bWinter && R2 > 0.86f) ? FantasyColour(R3) : Base;
			Ball(Index, Where, 3.0f + 5.0f * Flash, Colour, 26.0f * Glow * Night * Edge);
			Sum += Flash;
		}
		if (Shown > 0)
		{
			Candidates.Add({Swarm.Centre + FVector(0.0f, 0.0f, 130.0f), Base, (0.25f + Sum / Shown) * Night * Edge, Radius + 500.0f});
		}
	}
	for (; Index < FireflyStart + MaxFireflies; ++Index)
	{
		BallTransforms[Index] = Hidden();
	}
}

void UForestNightLife::UpdateMoths(float DeltaSeconds, const FVector& View, float Insects)
{
	const int32 Shown = FMath::RoundToInt(MothCount * Insects);
	if (Moths.Num() != MothCount)
	{
		Moths.SetNum(MothCount);
		for (int32 Index = 0; Index < MothCount; ++Index)
		{
			Moths[Index].Position = FVector(1e9f);
		}
	}
	auto Elsewhere = [this, &View]() -> FVector
	{
		// Most of them come to the player; the others visit the glowing gardens.
		FVector Around = View;
		if (Gardens.Num() > 0 && FMath::FRand() < 0.4f)
		{
			int32 Pick = FMath::RandRange(0, Gardens.Num() - 1);
			for (const TPair<FIntPoint, FSpot>& Pair : Gardens)
			{
				if (Pick-- == 0)
				{
					Around = Pair.Value.Centre;
					break;
				}
			}
		}
		const float Angle = FMath::FRandRange(0.0f, 2.0f * PI);
		const float Distance = FMath::FRandRange(150.0f, 1600.0f);
		const float X = Around.X + FMath::Cos(Angle) * Distance;
		const float Y = Around.Y + FMath::Sin(Angle) * Distance;
		bool bWater = false;
		return FVector(X, Y, Ground(X, Y, bWater) + FMath::FRandRange(70.0f, 330.0f));
	};
	for (int32 Index = 0; Index < MothCount; ++Index)
	{
		FMoth& Moth = Moths[Index];
		const int32 Body = BodyStart + Index;
		if (Index >= Shown)
		{
			BallTransforms[Body] = Hidden();
			for (int32 Wing = 0; Wing < 4; ++Wing)
			{
				WingTransforms[Index * 4 + Wing] = Hidden();
			}
			continue;
		}
		if (FVector::Dist2D(Moth.Position, View) > 4500.0f)
		{
			Moth.Position = Elsewhere();
			Moth.Target = Elsewhere();
			Moth.Colour = FantasyColour(FMath::FRand());
			Moth.Phase = FMath::FRandRange(0.0f, 2.0f * PI);
			Moth.Size = FMath::FRandRange(0.8f, 1.5f);
			Moth.Yaw = FMath::FRandRange(0.0f, 360.0f);
			Moth.Pause = 0.0f;
			Moth.SparkleClock = FMath::FRand() * 0.2f;
		}
		// Flutter towards the target, rest a moment, choose another one.
		const FVector ToTarget = Moth.Target - Moth.Position;
		if (Moth.Pause > 0.0f)
		{
			Moth.Pause -= DeltaSeconds;
			if (Moth.Pause <= 0.0f)
			{
				Moth.Target = Elsewhere();
			}
		}
		else if (ToTarget.Size() < 60.0f)
		{
			Moth.Pause = FMath::FRandRange(0.4f, 2.5f);
		}
		else
		{
			const float WantedYaw = ToTarget.Rotation().Yaw;
			Moth.Yaw = FMath::FixedTurn(Moth.Yaw, WantedYaw, 160.0f * DeltaSeconds);
			const FVector Ahead = FRotator(0.0f, Moth.Yaw, 0.0f).Vector();
			const float Speed = 150.0f + 60.0f * FMath::Sin(Time * 1.3f + Moth.Phase);
			Moth.Position += Ahead * Speed * DeltaSeconds;
			Moth.Position.Z += FMath::Clamp(ToTarget.Z, -60.0f, 60.0f) * DeltaSeconds;
		}
		// The butterfly's bobbing flight.
		const FVector Bob(0.0f, 0.0f, FMath::Sin(Time * 7.0f + Moth.Phase) * 6.0f * Moth.Size);
		const FVector Where = Moth.Position + Bob;
		const float Rest = Moth.Pause > 0.0f ? 0.35f : 1.0f;
		const float Flap = 15.0f + 55.0f * Rest * (0.5f + 0.5f * FMath::Sin(Time * 15.0f + Moth.Phase));
		const float Shine = 0.75f + 0.25f * FMath::Sin(Time * 2.0f + Moth.Phase);

		Ball(Body, Where, 1.6f * Moth.Size, Moth.Colour, 30.0f * Night, 0.0f);
		// Two wings a side: the big forewing and the small hindwing, hinged along the body.
		const FQuat Heading = FRotator(0.0f, Moth.Yaw, 0.0f).Quaternion();
		for (int32 Wing = 0; Wing < 4; ++Wing)
		{
			const float Side = Wing % 2 ? -1.0f : 1.0f;
			const bool bFore = Wing < 2;
			const float Span = (bFore ? 9.0f : 6.5f) * Moth.Size;
			const float Chord = (bFore ? 7.5f : 6.0f) * Moth.Size;
			const float Lift = FMath::DegreesToRadians(bFore ? Flap : Flap * 0.85f);
			const FVector Out(0.0f, Side * FMath::Cos(Lift), FMath::Sin(Lift));
			const FQuat Local = FRotationMatrix::MakeFromXY(FVector::ForwardVector, Out).ToQuat();
			const FVector Centre = FVector(bFore ? 2.0f * Moth.Size : -2.5f * Moth.Size, 0.0f, 0.0f) + Out * (Span * 0.5f);
			// The engine plane is 100 x 100 units.
			WingTransforms[Index * 4 + Wing] = FTransform(Heading * Local, Where + Heading.RotateVector(Centre), FVector(Chord / 100.0f, Span / 100.0f, 1.0f));
			float* Data = &WingData[(Index * 4 + Wing) * DataFloats];
			const FLinearColor Tint = bFore ? Moth.Colour : FMath::Lerp(Moth.Colour, FLinearColor::White, 0.35f);
			Data[0] = Tint.R;
			Data[1] = Tint.G;
			Data[2] = Tint.B;
			Data[3] = 7.0f * Shine * Night;
			Data[4] = 1.0f;
		}
		// A trail of falling sparkles.
		Moth.SparkleClock -= DeltaSeconds;
		if (Moth.SparkleClock <= 0.0f && Moth.Pause <= 0.0f)
		{
			Moth.SparkleClock = FMath::FRandRange(0.08f, 0.22f);
			FSparkle& Sparkle = Sparkles[NextSparkle];
			NextSparkle = (NextSparkle + 1) % Sparkles.Num();
			Sparkle.Position = Where + FMath::VRand() * 4.0f;
			Sparkle.Colour = FMath::Lerp(Moth.Colour, FLinearColor::White, 0.3f);
			Sparkle.Age = 0.0f;
			Sparkle.Life = FMath::FRandRange(1.4f, 2.8f);
		}
		if (Index % 3 == 0)
		{
			Candidates.Add({Where, Moth.Colour, 0.35f * Night, 380.0f});
		}
	}
}

void UForestNightLife::UpdateSparkles(float DeltaSeconds)
{
	for (int32 Index = 0; Index < Sparkles.Num(); ++Index)
	{
		FSparkle& Sparkle = Sparkles[Index];
		Sparkle.Age += DeltaSeconds;
		if (Sparkle.Age >= Sparkle.Life)
		{
			BallTransforms[SparkleStart + Index] = Hidden();
			continue;
		}
		Sparkle.Position += FVector(FMath::Sin(Time * 3.0f + Index) * 12.0f, FMath::Cos(Time * 2.6f + Index) * 12.0f, -28.0f) * DeltaSeconds;
		const float Left = 1.0f - Sparkle.Age / Sparkle.Life;
		const float Twinkle = 0.6f + 0.4f * FMath::Sin(Time * 18.0f + Index * 1.7f);
		Ball(SparkleStart + Index, Sparkle.Position, 0.9f + 1.2f * Left, Sparkle.Colour, 18.0f * Left * Twinkle * Night);
	}
}

void UForestNightLife::UpdateGarden(const FVector& View)
{
	// The mushrooms and bulb flowers open at dusk and close at dawn.
	const float Bloom = Smooth(0.1f, 0.75f, Night);
	int32 Plant = 0;
	int32 Spore = 0;
	const int32 SporesPerGarden = Gardens.Num() > 0 ? FMath::Max(1, SporeCount / Gardens.Num()) : 0;
	for (const TPair<FIntPoint, FSpot>& Pair : Gardens)
	{
		const FSpot& Garden = Pair.Value;
		const int32 Key = Pair.Key.X * 7919 + Pair.Key.Y;
		const float Edge = 1.0f - Smooth(GardenRadius * 0.8f, GardenRadius, FVector::Dist2D(Garden.Centre, View));
		// The whole clump breathes slowly, and a wave of light runs through it.
		const float Breath = 0.65f + 0.35f * FMath::Sin(Time * 0.7f + Garden.Seed * 30.0f);
		for (int32 Item = 0; Item < Garden.Items.Num() && Plant < MaxPlants; ++Item, ++Plant)
		{
			const FVector4f& Spot = Garden.Items[Item];
			const FVector Base(Spot.X, Spot.Y, Spot.Z - 4.0f);
			const float Size = Spot.W * Bloom;
			const float Ripple = 0.75f + 0.25f * FMath::Sin(Time * 2.2f - Item * 0.9f + Garden.Seed * 10.0f);
			const float Light = Breath * Ripple * Night * Edge;
			FVector Up = FVector::UpVector;
			float Height, StemRadius, CapRadius, CapFlat;
			if (Garden.bFlowers)
			{
				// A tall thin stem swaying under a bulb of light.
				Height = (55.0f + 50.0f * Hash(Key, Item, 21)) * Size;
				StemRadius = 1.2f * Size;
				CapRadius = (6.0f + 3.0f * Hash(Key, Item, 22)) * Size;
				CapFlat = 1.15f;
				Up = FVector(FMath::Sin(Time * 1.1f + Item) * 0.12f, FMath::Cos(Time * 0.9f + Item * 1.7f) * 0.12f, 1.0f).GetSafeNormal();
			}
			else
			{
				// A mushroom: short stem, wide glowing cap.
				Height = (10.0f + 22.0f * Hash(Key, Item, 21)) * Size;
				StemRadius = (2.0f + 1.5f * Hash(Key, Item, 22)) * Size;
				CapRadius = StemRadius * (2.8f + 1.2f * Hash(Key, Item, 23));
				CapFlat = 0.45f;
			}
			if (Size < 0.02f)
			{
				StemTransforms[Plant] = Hidden();
				BallTransforms[CapStart + Plant] = Hidden();
				continue;
			}
			const FQuat Lean = FQuat::FindBetweenNormals(FVector::UpVector, Up);
			// The engine cylinder is 100 units tall and wide, centred on its middle.
			StemTransforms[Plant] = FTransform(Lean, Base + Up * (Height * 0.5f), FVector(StemRadius / 50.0f, StemRadius / 50.0f, Height / 100.0f));
			float* Data = &StemData[Plant * DataFloats];
			Data[0] = FMath::Lerp(Garden.Colour.R, 1.0f, 0.3f);
			Data[1] = FMath::Lerp(Garden.Colour.G, 1.0f, 0.3f);
			Data[2] = FMath::Lerp(Garden.Colour.B, 1.0f, 0.3f);
			Data[3] = 1.6f * Light;
			Data[4] = 0.0f;
			const int32 Cap = CapStart + Plant;
			Ball(Cap, Base + Up * Height, CapRadius, Garden.Colour, (Garden.bFlowers ? 16.0f : 9.0f) * Light);
			BallTransforms[Cap].SetScale3D(FVector(CapRadius / 50.0f, CapRadius / 50.0f, CapRadius * CapFlat / 50.0f));
			BallTransforms[Cap].SetRotation(Lean);
		}
		// Spores of light rise from the clump and fade.
		for (int32 Index = 0; Index < SporesPerGarden && Spore < SporeCount; ++Index, ++Spore)
		{
			const float R1 = Hash(Key, Index, 31), R2 = Hash(Key, Index, 32), R3 = Hash(Key, Index, 33);
			const float Rise = FMath::Frac(Time * (0.05f + 0.05f * R1) + R2);
			const float Angle = R3 * 2.0f * PI + Rise * 3.0f;
			const float Spread = 40.0f + 120.0f * R1 + 60.0f * Rise;
			const FVector Where = Garden.Centre + FVector(FMath::Cos(Angle) * Spread, FMath::Sin(Angle) * Spread, 15.0f + Rise * 420.0f);
			const float Fade = FMath::Sin(Rise * PI);
			Ball(SporeStart + Spore, Where, 1.2f + 0.8f * R2, Garden.Colour, 14.0f * Fade * Bloom * Night * Edge);
		}
		if (Garden.Items.Num() > 0)
		{
			Candidates.Add({Garden.Centre + FVector(0.0f, 0.0f, 60.0f), Garden.Colour, 0.8f * Breath * Bloom * Night * Edge, 650.0f});
		}
	}
	for (; Plant < MaxPlants; ++Plant)
	{
		StemTransforms[Plant] = Hidden();
		BallTransforms[CapStart + Plant] = Hidden();
	}
	for (; Spore < SporeCount; ++Spore)
	{
		BallTransforms[SporeStart + Spore] = Hidden();
	}
}

void UForestNightLife::RefreshAnimals(float Night01)
{
	UMaterialInterface* Aura = LoadObject<UMaterialInterface>(nullptr, AuraPath);
	if (!Aura)
	{
		return;
	}
	for (auto It = Auras.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
	const bool bOn = Night01 > 0.01f;
	for (TActorIterator<AForestAnimal> It(GetWorld()); It; ++It)
	{
		AForestAnimal* Animal = *It;
		if (!Animal->Mesh || Auras.Contains(Animal))
		{
			continue;
		}
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Aura, Animal);
		// Each species shines in its own colour.
		const uint32 Kind = GetTypeHash(Animal->DisplayName.ToString());
		Material->SetVectorParameterValue(TEXT("Tint"), FantasyColour(Hash(int32(Kind), 5, 9)));
		Material->SetScalarParameterValue(TEXT("Phase"), Hash(int32(Animal->GetUniqueID()), 1) * 6.28f);
		Material->SetScalarParameterValue(TEXT("Glow"), 0.0f);
		Auras.Add(Animal, Material);
		if (bOn)
		{
			Animal->Mesh->SetOverlayMaterial(Material);
		}
	}
	// Overlays cost a pass: only at night.
	if (bOn != bAurasOn)
	{
		bAurasOn = bOn;
		for (const TPair<TWeakObjectPtr<AForestAnimal>, TWeakObjectPtr<UMaterialInstanceDynamic>>& Pair : Auras)
		{
			if (AForestAnimal* Animal = Pair.Key.Get())
			{
				Animal->Mesh->SetOverlayMaterial(bOn ? Pair.Value.Get() : nullptr);
			}
		}
	}
}

void UForestNightLife::UpdateAnimals(float DeltaSeconds)
{
	int32 Shown = 0;
	for (const TPair<TWeakObjectPtr<AForestAnimal>, TWeakObjectPtr<UMaterialInstanceDynamic>>& Pair : Auras)
	{
		AForestAnimal* Animal = Pair.Key.Get();
		UMaterialInstanceDynamic* Material = Pair.Value.Get();
		if (!Animal || !Material || Animal->IsHidden())
		{
			continue;
		}
		// The more it trusts you, the brighter it shines; asleep, it glows softly.
		const bool bAsleep = Animal->GetAnimalState() == EAnimalState::Sleeping;
		const float Strength = Night * (1.6f + 3.0f * Animal->GetTrust()) * (bAsleep ? 0.55f : 1.0f);
		Material->SetScalarParameterValue(TEXT("Glow"), Strength);
		FLinearColor Tint = FLinearColor::White;
		Material->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Tint")), Tint);
		const FBoxSphereBounds Bounds = Animal->Mesh->Bounds;
		if (Shown < MaxAnimals)
		{
			// Little wisps of light circle around it.
			const float Seed = Hash(int32(Animal->GetUniqueID()), 2);
			const float Orbit = FMath::Max(Bounds.BoxExtent.X, Bounds.BoxExtent.Y) * 1.3f + 25.0f;
			for (int32 Wisp = 0; Wisp < WispsPerAnimal; ++Wisp)
			{
				const float Angle = Time * (0.9f + 0.3f * Wisp) * (Wisp % 2 ? -1.0f : 1.0f) + Wisp * 2.1f + Seed * 6.28f;
				const FVector Where = Bounds.Origin + FVector(FMath::Cos(Angle) * Orbit, FMath::Sin(Angle) * Orbit,
					Bounds.BoxExtent.Z * (0.3f + 0.5f * FMath::Sin(Time * 1.4f + Wisp * 2.0f + Seed * 9.0f)));
				Ball(WispStart + Shown * WispsPerAnimal + Wisp, Where, 2.0f, FMath::Lerp(Tint, FLinearColor::White, 0.4f), 20.0f * Night);
			}
			++Shown;
		}
		Candidates.Add({Bounds.Origin + FVector(0.0f, 0.0f, Bounds.BoxExtent.Z), Tint, 0.6f * Strength / 2.5f, 450.0f});
	}
	for (int32 Index = Shown * WispsPerAnimal; Index < MaxAnimals * WispsPerAnimal; ++Index)
	{
		BallTransforms[WispStart + Index] = Hidden();
	}
}

void UForestNightLife::UpdateLights(const FVector& View)
{
	// The few real lights go to the strongest glows nearest the player.
	Candidates.Sort([&View](const FLightCandidate& A, const FLightCandidate& B)
	{
		return FVector::DistSquared(A.Position, View) / FMath::Max(A.Strength, 0.05f)
			< FVector::DistSquared(B.Position, View) / FMath::Max(B.Strength, 0.05f);
	});
	for (int32 Index = 0; Index < Lights.Num(); ++Index)
	{
		UPointLightComponent* Light = Lights[Index].Get();
		if (!Light)
		{
			continue;
		}
		if (Index >= Candidates.Num() || Candidates[Index].Strength < 0.02f)
		{
			Light->SetIntensity(0.0f);
			continue;
		}
		const FLightCandidate& Glow = Candidates[Index];
		Light->SetWorldLocation(Glow.Position);
		Light->SetLightColor(Glow.Colour);
		Light->SetAttenuationRadius(Glow.Radius);
		Light->SetIntensity(9.0f * Glow.Strength);
	}
}

void UForestNightLife::Flush()
{
	auto Push = [](UInstancedStaticMeshComponent* Mesh, const TArray<FTransform>& Transforms, const TArray<float>& Data)
	{
		if (!Mesh || Mesh->GetInstanceCount() != Transforms.Num())
		{
			return;
		}
		for (int32 Index = 0; Index < Transforms.Num(); ++Index)
		{
			Mesh->SetCustomData(Index, MakeArrayView(&Data[Index * DataFloats], DataFloats), false);
		}
		Mesh->BatchUpdateInstancesTransforms(0, Transforms, true, true, true);
	};
	Push(Balls.Get(), BallTransforms, BallData);
	Push(Stems.Get(), StemTransforms, StemData);
	Push(Wings.Get(), WingTransforms, WingData);
}
