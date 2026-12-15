#include "ForestEndlessWorld.h"
#include "ForestSaves.h"

#include "ForestEndlessRelief.h"
#include "ForestEndlessZones.h"
#include "ForestSurvival.h"
#include "ForestWonders.h"

#include "Components/BoxComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ForestAmbience.h"
#include "ForestAnimal.h"
#include "ForestBirds.h"
#include "ForestBuilding.h"
#include "ForestCrafting.h"
#include "ForestPickup.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/DirectionalLight.h"
#include "Components/DirectionalLightComponent.h"
#include "ForestSky.h"
#include "ForestGame.h"
#include "ForestGameManager.h"
#include "ForestJournal.h"
#include "ForestLanguage.h"
#include "ForestLife.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "EngineUtils.h"

namespace
{
	const TCHAR* GroundMaterialPath = TEXT("/Game/WorldBuilder/Materials/M_IWB_WorldGround.M_IWB_WorldGround");
	const TCHAR* WaterMaterialPath = TEXT("/Game/WorldBuilder/Materials/M_IWB_Water.M_IWB_Water");
	const TCHAR* TintMaterialPath = TEXT("/Game/WorldBuilder/Materials/M_IWB_Tint.M_IWB_Tint");
	const TCHAR* Kenney = TEXT("/Game/WorldBuilder/Imported/Kenney/");
	const TCHAR* Kit = TEXT("/Game/LowPolyStudio/Meshes/");
	const TCHAR* Town = TEXT("/Game/WorldBuilder/Imported/FantasyTown/");

	const TCHAR* HouseKit = TEXT("/Game/WorldBuilder/Imported/FantasyTown/House/");
	const TCHAR* HouseKitMaterialPath = TEXT("/Game/WorldBuilder/Materials/M_IWB_HouseKit.M_IWB_HouseKit");

	// Special places: at most one in each site of 3 x 3 squares (192 m).
	constexpr float SiteSize = 3 * 6400.0f;
	constexpr float PlaceChance = 0.75f;
	/** A pickup that will never grow back. */
	constexpr double Forever = 1.0e12;

	TAutoConsoleVariable<int32> CVarSeed(
		TEXT("Forest.Seed"), 0,
		TEXT("The endless world's seed for the next Play (0: the level's own)."));

	constexpr int32 R = (int32)EForestRegion::Count;

	// Wild animals around the player.
	constexpr int32 WildAnimals = 12;
	constexpr float AnimalNear = 9000.0f;		// count the animals within 90 m
	constexpr float AnimalFar = 32000.0f;		// beyond 320 m they start a new life ahead
	/** Which animals live in each region (Blueprint names in /Game/WorldBuilder/Gameplay). */
	const TCHAR* const RegionAnimals[R][3] = {
		{TEXT("Deer"), TEXT("Bunny"), TEXT("Fox")},		// forest
		{TEXT("Fox"), TEXT("Boar"), TEXT("Deer")},		// autumn
		{TEXT("Bunny"), TEXT("Deer"), TEXT("Bunny")},	// meadow
		{TEXT("Fox"), TEXT("Boar"), TEXT("Deer")},		// pines
		{TEXT("Deer"), TEXT("Deer"), TEXT("Fox")},		// highlands
		{TEXT("Beaver"), TEXT("Beaver"), TEXT("Bunny")},	// shore
	};

	float Smooth(float Edge0, float Edge1, float X)
	{
		const float T = FMath::Clamp((X - Edge0) / (Edge1 - Edge0), 0.0f, 1.0f);
		return T * T * (3.0f - 2.0f * T);
	}

	uint32 Hash(int32 A, int32 B, int32 C)
	{
		uint32 H = 2166136261u;
		for (const int32 V : {A, B, C})
		{
			H = (H ^ (uint32)V) * 16777619u;
			H ^= H >> 13;
			H *= 0x5bd1e995u;
		}
		return H;
	}

	/** The colour of each region's ground (a faceted green, gold, grey...). */
	const FLinearColor RegionGround[R] = {
		FLinearColor(0.19f, 0.35f, 0.09f),	// forest
		FLinearColor(0.50f, 0.34f, 0.11f),	// autumn
		FLinearColor(0.40f, 0.57f, 0.14f),	// meadow
		FLinearColor(0.14f, 0.29f, 0.14f),	// pines
		FLinearColor(0.42f, 0.42f, 0.26f),	// highlands
		FLinearColor(0.74f, 0.64f, 0.42f),	// shore
	};

	FAutoConsoleCommandWithWorld GGoToPlaceCommand(
		TEXT("Forest.GoToPlace"),
		TEXT("Moves the player near the closest special place of the endless world not found yet."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (AForestEndlessWorld* Endless = AForestEndlessWorld::Get(World))
			{
				Endless->GoToNearestPlace();
			}
		}));

	FAutoConsoleCommandWithWorld GGoToHouseCommand(
		TEXT("Forest.GoToHouse"),
		TEXT("Moves the player near the closest abandoned house or hamlet of the endless world not found yet."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (AForestEndlessWorld* Endless = AForestEndlessWorld::Get(World))
			{
				Endless->GoToNearestPlace(EForestPlace::Cottage);
			}
		}));

	FAutoConsoleCommandWithWorld GSurveyCommand(
		TEXT("Forest.Survey"),
		TEXT("Endless world: rivers, paths and heights within 1 km of the player, in the log."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (AForestEndlessWorld* Endless = AForestEndlessWorld::Get(World))
			{
				Endless->Survey(0);
			}
		}));

	FAutoConsoleCommandWithWorld GGoToRiverCommand(
		TEXT("Forest.GoToRiver"),
		TEXT("Moves the player to the bank of the nearest river of the endless world."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (AForestEndlessWorld* Endless = AForestEndlessWorld::Get(World))
			{
				Endless->Survey(1);
			}
		}));

	FAutoConsoleCommandWithWorld GWhereCommand(
		TEXT("Forest.WhereAmI"),
		TEXT("Where the player is in the endless world: the square, the region, the height."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			const AForestEndlessWorld* Endless = AForestEndlessWorld::Get(World);
			const APawn* Player = UGameplayStatics::GetPlayerPawn(World, 0);
			if (!Endless || !Player)
			{
				return;
			}
			const FVector P = Player->GetActorLocation();
			UE_LOG(LogForestGame, Display, TEXT("Endless world: x %.0f m, y %.0f m, ground %.1f m, %s, %s"), P.X / 100.0f, P.Y / 100.0f,
				Endless->HeightAt(P.X, P.Y) / 100.0f, *AForestEndlessWorld::RegionName(Endless->RegionAt(P.X, P.Y)),
				*ForestZones::ZoneName(ForestZones::MixAt(P.X, P.Y, Endless->Seed).Main));
		}));
}

AForestEndlessWorld::AForestEndlessWorld()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Tags.Add(TEXT("IWB_Terrain"));
}

AForestEndlessWorld* AForestEndlessWorld::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AForestEndlessWorld> It(World); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

FString AForestEndlessWorld::RegionName(EForestRegion Region)
{
	switch (Region)
	{
	case EForestRegion::Autumn: return ForestLanguage::Pick(TEXT("Autumn wood"), TEXT("Bois d'automne"));
	case EForestRegion::Meadow: return ForestLanguage::Pick(TEXT("Meadows"), TEXT("Prairies"));
	case EForestRegion::Pines: return ForestLanguage::Pick(TEXT("Pine forest"), TEXT("Forêt de pins"));
	case EForestRegion::Highlands: return ForestLanguage::Pick(TEXT("Highlands"), TEXT("Hautes terres"));
	case EForestRegion::Shore: return ForestLanguage::Pick(TEXT("Lakeshore"), TEXT("Bord du lac"));
	default: return ForestLanguage::Pick(TEXT("Deep forest"), TEXT("Forêt profonde"));
	}
}

// --- The shape of the land -------------------------------------------------------------

float AForestEndlessWorld::Noise(float X, float Y, float Scale, int32 Salt) const
{
	const uint32 H = Hash(Seed, Salt, 977);
	const FVector2D Offset((H & 0xffff) * 0.0137f, ((H >> 16) & 0xffff) * 0.0151f);
	return FMath::PerlinNoise2D(FVector2D(X / Scale, Y / Scale) + Offset);
}

float AForestEndlessWorld::Fbm(float X, float Y, float Scale, int32 Octaves, int32 Salt) const
{
	float Sum = 0.0f;
	float Amplitude = 1.0f;
	float Total = 0.0f;
	for (int32 Octave = 0; Octave < Octaves; ++Octave)
	{
		Sum += Noise(X, Y, Scale, Salt + Octave * 31) * Amplitude;
		Total += Amplitude;
		Amplitude *= 0.5f;
		Scale *= 0.5f;
	}
	return Sum / Total;
}

float AForestEndlessWorld::Relief(float X, float Y) const
{
	// The land is bent before it is shaped (domain warping): no round bumps, no straight lines,
	// shapes that flow into each other like real hills worn by rain and rivers.
	const float WX = X + 7000.0f * Fbm(X, Y, 24000.0f, 2, 90);
	const float WY = Y + 7000.0f * Fbm(X, Y, 24000.0f, 2, 91);
	// Hilly country and gentle plains, in broad patches.
	const float Hilly = Smooth(-0.25f, 0.3f, Noise(X, Y, 50000.0f, 94));
	// Long swells everywhere.
	float Height = Fbm(WX, WY, 50000.0f, 4, 92) * 2600.0f;
	// Hills: soft ridges and spurs (ridged noise, squared so the tops stay round).
	const float Ridge = 1.0f - FMath::Abs(Fbm(WX, WY, 26000.0f, 3, 93));
	Height += Ridge * Ridge * FMath::Lerp(600.0f, 3200.0f, Hilly);
	// Mountains, far apart: long ranges with sharper crests.
	const float Range = Smooth(0.08f, 0.35f, Fbm(X, Y, 90000.0f, 2, 4));
	const float Crest = 1.0f - FMath::Abs(Fbm(WX, WY, 60000.0f, 4, 97));
	Height += Range * Crest * Crest * Crest * 9000.0f;
	// Gentle undulation and small knolls on top of everything.
	Height += Fbm(WX, WY, 9000.0f, 3, 95) * FMath::Lerp(300.0f, 700.0f, Hilly);
	Height += Fbm(X, Y, 2600.0f, 2, 96) * 140.0f;
	return Height;
}

float AForestEndlessWorld::Micro(float X, float Y, float River) const
{
	// Some ground is bumpy (old roots, fallen trunks under the moss), some is smooth: in patches.
	const float Rough = FMath::Lerp(0.5f, 1.0f, Smooth(-0.3f, 0.35f, Noise(X, Y, 9000.0f, 60)));
	// Little mounds and dips a few metres across, bent a little so they never line up.
	const float WX = X + 600.0f * Noise(X, Y, 2500.0f, 61);
	const float WY = Y + 600.0f * Noise(X, Y, 2500.0f, 62);
	float Height = Fbm(WX, WY, 2200.0f, 2, 63) * 260.0f;
	// Hummocks: soft round tufts (billowy noise), half a metre at most.
	Height += (FMath::Abs(Noise(WX, WY, 1100.0f, 64)) - 0.25f) * 130.0f;
	// Shallow hollows here and there, where water would gather after rain.
	Height -= Smooth(0.15f, 0.5f, Noise(X, Y, 3500.0f, 65)) * 170.0f;
	// Knolls, hollows, small banks and buried ridges, in lively patches (ForestEndlessRelief).
	const float Small = ForestRelief::Small(X, Y, Seed);
	// Trodden paths and river beds stay smooth.
	const float Calm = (1.0f - 0.8f * PathAt(X, Y)) * (1.0f - Smooth(0.0f, 0.3f, River));
	// The marshes' pools are dug into the ground (their water lies 25 cm below the ground around).
	return (Height * Rough + Small) * Calm - ForestZones::MarshWater(X, Y, Seed);
}

float AForestEndlessWorld::RiverAt(float X, float Y) const
{
	// Rivers run down the middle of the winding valleys, in some parts of the world, never at the start.
	const float Line = 1.0f - FMath::Abs(Fbm(X, Y, 30000.0f, 3, 13));
	const float Wet = Smooth(-0.6f, -0.3f, Noise(X, Y, 50000.0f, 14));
	const float FromStart = FMath::Sqrt(X * X + Y * Y);
	const float River = Smooth(0.93f, 0.975f, Line) * Wet;
	// Little streams, a few metres wide and shallow, wind between them almost everywhere.
	const float Stream = 0.65f * Smooth(0.975f, 0.99f, StreamLine(X, Y));
	// Brooks, the smallest: a stride wide, ankle deep.
	const float Brook = 0.5f * Smooth(0.988f, 0.996f, BrookLine(X, Y));
	return FMath::Max(River, FMath::Max(Stream, Brook)) * Smooth(1500.0f, 3500.0f, FromStart);
}

float AForestEndlessWorld::BrookLine(float X, float Y) const
{
	const float Line = 1.0f - FMath::Abs(Fbm(X, Y, 8000.0f, 2, 17));
	return Line * Smooth(-0.5f, -0.2f, Noise(X, Y, 30000.0f, 18));
}

float AForestEndlessWorld::StreamLine(float X, float Y) const
{
	const float Line = 1.0f - FMath::Abs(Fbm(X, Y, 16000.0f, 2, 15));
	// Some country is dry: no streams there.
	return Line * Smooth(-0.55f, -0.25f, Noise(X, Y, 40000.0f, 16));
}

float AForestEndlessWorld::PathAt(float X, float Y) const
{
	// Footpaths wind through the land along the zero lines of a noise (a few metres wide).
	return Smooth(0.986f, 0.996f, 1.0f - FMath::Abs(Fbm(X, Y, 38000.0f, 2, 50)));
}

float AForestEndlessWorld::DryHeight(float X, float Y, float* OutRiver) const
{
	const float Land = Fbm(X, Y, 70000.0f, 3, 1);
	// Long winding valleys (the rivers run in some of them): the ground softens and sinks there.
	const float Valley = Smooth(0.8f, 0.96f, 1.0f - FMath::Abs(Fbm(X, Y, 30000.0f, 3, 13)));
	// The first steps of the journey are a little gentler.
	const float FromStart = FMath::Sqrt(X * X + Y * Y);
	const float Quiet = FMath::Lerp(0.5f, 1.0f, Smooth(300.0f, 1500.0f, FromStart));
	// The big volumes are lower now (BigVolumes), but around the same average height (their ridges and
	// ranges stood about 14 m above it on average): the land stays out of the lakes.
	const float BigRelief = Relief(X, Y) * ForestRelief::BigVolumes + (1.0f - ForestRelief::BigVolumes) * 1400.0f;
	float Height = 250.0f + Land * 2500.0f + BigRelief * (1.0f - 0.6f * Valley) * Quiet;
	Height -= Valley * 700.0f;
	// Each stream has worn a small, soft valley of its own.
	Height -= Smooth(0.93f, 0.99f, StreamLine(X, Y)) * 220.0f;
	Height -= Smooth(0.97f, 0.996f, BrookLine(X, Y)) * 90.0f;
	// The lowest land holds lakes.
	Height -= Smooth(-0.25f, -0.55f, Land) * 1400.0f;
	// The world is an island: near WorldRadius the land slopes down under a wide lake (a wandering coast).
	const float Coast = FromStart + 5000.0f * Noise(X, Y, 18000.0f, 41);
	Height = FMath::Lerp(Height, WaterLevel - 700.0f, Smooth(WorldRadius - 10000.0f, WorldRadius, Coast));
	if (OutRiver)
	{
		*OutRiver = RiverAt(X, Y);
	}
	return Height;
}

float AForestEndlessWorld::BaseHeight(float X, float Y) const
{
	float River = 0.0f;
	const float Dry = DryHeight(X, Y, &River);
	return Dry - River * 280.0f + Micro(X, Y, River);
}

float AForestEndlessWorld::RawHeight(float X, float Y) const
{
	return DigWonder(X, Y, BaseHeight(X, Y));
}

// --- Wonders: glowing pools, acid lakes, hot springs (ForestWonders) --------------------

ForestWonders::FWonder AForestEndlessWorld::WonderOfCell(int32 CX, int32 CY) const
{
	const FIntPoint Key(CX, CY);
	if (const ForestWonders::FWonder* Known = WonderCache.Find(Key))
	{
		return *Known;
	}
	ForestWonders::FWonder Wonder;
	if (ForestWonders::InCell(CX, CY, Seed, Wonder))
	{
		const float X = Wonder.Center.X;
		const float Y = Wonder.Center.Y;
		// Not on the island's edge, in a river, on a path or in a marsh.
		bool bFits = FMath::Sqrt(X * X + Y * Y) < WorldRadius - 13000.0f && RiverAt(X, Y) < 0.05f
			&& PathAt(X, Y) < 0.2f && ForestZones::MarshWater(X, Y, Seed) < 5.0f;
		// Its water lies a little under the lowest ground around its shore: it never spills.
		float Lowest = BIG_NUMBER;
		float Highest = -BIG_NUMBER;
		for (int32 Step = 0; Step < 16 && bFits; ++Step)
		{
			const float Angle = Step * PI / 8.0f;
			const float H = BaseHeight(X + FMath::Cos(Angle) * Wonder.Radius * 1.15f, Y + FMath::Sin(Angle) * Wonder.Radius * 1.15f);
			Lowest = FMath::Min(Lowest, H);
			Highest = FMath::Max(Highest, H);
		}
		// Gentle, dry ground only.
		Wonder.bValid = bFits && Highest - Lowest < 380.0f && Lowest > WaterLevel + 80.0f;
		Wonder.Surface = Lowest - 20.0f;
	}
	WonderCache.Add(Key, Wonder);
	return Wonder;
}

bool AForestEndlessWorld::WonderAt(float X, float Y, ForestWonders::FWonder& Out, float Extra) const
{
	const int32 CX = FMath::FloorToInt(X / ForestWonders::CellSize);
	const int32 CY = FMath::FloorToInt(Y / ForestWonders::CellSize);
	for (int32 DY = -1; DY <= 1; ++DY)
	{
		for (int32 DX = -1; DX <= 1; ++DX)
		{
			const ForestWonders::FWonder Wonder = WonderOfCell(CX + DX, CY + DY);
			if (Wonder.bValid && FVector2D::Distance(FVector2D(X, Y), Wonder.Center) < Wonder.Radius * ForestWonders::ShoreScale(Wonder, X, Y) + Extra)
			{
				Out = Wonder;
				return true;
			}
		}
	}
	return false;
}

float AForestEndlessWorld::DigWonder(float X, float Y, float Base) const
{
	ForestWonders::FWonder Wonder;
	if (!WonderAt(X, Y, Wonder, 600.0f))
	{
		return Base;
	}
	const float Shore = Wonder.Radius * ForestWonders::ShoreScale(Wonder, X, Y);
	const float D = FVector2D::Distance(FVector2D(X, Y), Wonder.Center);
	// A bowl: 30 cm deep at the shore, deepest in the middle; outside, the bank climbs back to the ground.
	const float Target = D > Shore
		? Wonder.Surface - 30.0f + (D - Shore) * 0.9f
		: Wonder.Surface - 30.0f - (Wonder.Depth - 30.0f) * Smooth(Shore, Shore * 0.45f, D);
	return FMath::Min(Base, Target);
}

float AForestEndlessWorld::WaterAt(float X, float Y) const
{
	float Water = WaterLevel;
	if (RiverAt(X, Y) > 0.01f)
	{
		Water = FMath::Max(Water, DryHeight(X, Y) - 110.0f);
	}
	// A marsh pool: 25 cm under the ground it was dug from.
	const float Marsh = ForestZones::MarshWater(X, Y, Seed);
	if (Marsh > 25.0f)
	{
		Water = FMath::Max(Water, RawHeight(X, Y) + Marsh - 25.0f);
	}
	ForestWonders::FWonder Wonder;
	if (WonderAt(X, Y, Wonder))
	{
		Water = FMath::Max(Water, Wonder.Surface);
	}
	return Water;
}

float AForestEndlessWorld::HeightAt(float X, float Y) const
{
	// The same facets as the ground mesh: each cell split along one diagonal.
	const float Step = ChunkSize / Cells;
	const float GX = X / Step;
	const float GY = Y / Step;
	const int32 IX = FMath::FloorToInt(GX);
	const int32 IY = FMath::FloorToInt(GY);
	const float U = GX - IX;
	const float V = GY - IY;
	const float H00 = RawHeight(IX * Step, IY * Step);
	const float H10 = RawHeight((IX + 1) * Step, IY * Step);
	const float H01 = RawHeight(IX * Step, (IY + 1) * Step);
	const float H11 = RawHeight((IX + 1) * Step, (IY + 1) * Step);
	if (((IX + IY) & 1) == 0)
	{
		// Diagonal from (0,0) to (1,1).
		return U >= V ? H00 + (H10 - H00) * U + (H11 - H10) * V : H00 + (H01 - H00) * V + (H11 - H01) * U;
	}
	// Diagonal from (1,0) to (0,1).
	return U + V <= 1.0f ? H00 + (H10 - H00) * U + (H01 - H00) * V : H11 + (H01 - H11) * (1.0f - U) + (H10 - H11) * (1.0f - V);
}

AForestEndlessWorld::FRegionMix AForestEndlessWorld::MixAt(float X, float Y, float Height) const
{
	FRegionMix Mix;
	const float Cold = -Noise(X, Y, 60000.0f, 5) + FMath::Max(0.0f, Height - 5500.0f) / 6000.0f;
	const float Dry = -Noise(X, Y, 48000.0f, 6);
	const float Fall = Noise(X, Y, 34000.0f, 7);

	const float High = Smooth(7500.0f, 10000.0f, Height);
	const float Shore = Smooth(WaterLevel + 260.0f, WaterLevel + 50.0f, Height);
	const float Rest = (1.0f - High) * (1.0f - Shore);
	const float Pines = Smooth(0.05f, 0.35f, Cold);
	const float Meadow = Smooth(0.02f, 0.32f, Dry) * (1.0f - Pines);
	const float Autumn = Smooth(0.12f, 0.42f, Fall) * (1.0f - Pines) * (1.0f - Meadow);
	const float Forest = (1.0f - Pines) * (1.0f - Meadow) * (1.0f - Autumn);

	Mix.Weights[(int32)EForestRegion::Forest] = Forest * Rest;
	Mix.Weights[(int32)EForestRegion::Autumn] = Autumn * Rest;
	Mix.Weights[(int32)EForestRegion::Meadow] = Meadow * Rest;
	Mix.Weights[(int32)EForestRegion::Pines] = Pines * Rest;
	Mix.Weights[(int32)EForestRegion::Highlands] = High * (1.0f - Shore);
	Mix.Weights[(int32)EForestRegion::Shore] = Shore;
	float Best = -1.0f;
	for (int32 Index = 0; Index < R; ++Index)
	{
		if (Mix.Weights[Index] > Best)
		{
			Best = Mix.Weights[Index];
			Mix.Main = (EForestRegion)Index;
		}
	}
	return Mix;
}

EForestRegion AForestEndlessWorld::RegionAt(float X, float Y) const
{
	return MixAt(X, Y, HeightAt(X, Y)).Main;
}

FLinearColor AForestEndlessWorld::GroundColor(float X, float Y, float Height, float Slope) const
{
	const FRegionMix Mix = MixAt(X, Y, Height);
	FLinearColor Color = FLinearColor::Black;
	for (int32 Index = 0; Index < R; ++Index)
	{
		Color += RegionGround[Index] * Mix.Weights[Index];
	}
	// Sunny patches of dry, golden grass and darker, lush hollows: the ground is never one flat colour.
	const float Patch = Noise(X, Y, 3200.0f, 30) + 0.5f * Noise(X, Y, 900.0f, 31);
	Color = FMath::Lerp(Color, Color * FLinearColor(1.25f, 1.12f, 0.7f), Smooth(0.05f, 0.4f, Patch));
	Color = FMath::Lerp(Color, Color * FLinearColor(0.75f, 0.88f, 0.8f), Smooth(-0.05f, -0.4f, Patch));
	// The little hollows (see Micro) keep the rain: a darker, greener floor.
	Color = FMath::Lerp(Color, Color * FLinearColor(0.78f, 0.9f, 0.76f), 0.8f * Smooth(0.2f, 0.5f, Noise(X, Y, 3500.0f, 65)));
	// Slopes turn to warm earth, then the steepest sides to bare rock; the tops are white, the lake beds dark sand.
	Color = FMath::Lerp(Color, FLinearColor(0.38f, 0.29f, 0.17f), 0.55f * Smooth(0.3f, 0.5f, Slope));
	Color = FMath::Lerp(Color, FLinearColor(0.45f, 0.4f, 0.33f), Smooth(0.5f, 0.8f, Slope));
	// Sandy river banks, a dark wet bed, and the footpaths' trodden earth.
	const float River = RiverAt(X, Y);
	Color = FMath::Lerp(Color, FLinearColor(0.58f, 0.5f, 0.33f), Smooth(0.06f, 0.25f, River));
	Color = FMath::Lerp(Color, FLinearColor(0.27f, 0.23f, 0.16f), Smooth(0.4f, 0.65f, River));
	Color = FMath::Lerp(Color, FLinearColor(0.44f, 0.33f, 0.2f), 0.85f * Smooth(0.15f, 0.6f, PathAt(X, Y)));
	Color = FMath::Lerp(Color, FLinearColor(0.88f, 0.9f, 0.94f), Smooth(10500.0f, 11500.0f, Height) * Smooth(0.9f, 0.5f, Slope));
	if (Height < WaterLevel)
	{
		Color = FMath::Lerp(Color, FLinearColor(0.36f, 0.32f, 0.22f), 0.7f);
	}
	// The zones' own floors: gold wheat, dark moss, olive marsh, bright glades.
	const ForestZones::FMix Zones = ForestZones::MixAt(X, Y, Seed);
	FLinearColor Tint = FLinearColor::Black;
	for (int32 Index = 0; Index < (int32)ForestZones::EZone::Count; ++Index)
	{
		Tint += ForestZones::GroundTint((ForestZones::EZone)Index) * Zones.Weights[Index];
	}
	if (Height > WaterLevel && Height < 10500.0f)
	{
		Color = Color * FMath::Lerp(FLinearColor::White, Tint, 1.0f - Smooth(0.4f, 0.8f, Slope));
	}
	// Big sweeps of colour across the island, so no two valleys look alike: emerald, sage,
	// blue-green moss, olive and honey grass.
	const float Hue = Noise(X, Y, 15000.0f, 90);
	const float Hue2 = Noise(X, Y, 8000.0f, 91);
	if (Height > WaterLevel && Height < 10500.0f)
	{
		const FLinearColor Emerald(0.82f, 1.12f, 0.86f), Sage(0.95f, 1.0f, 1.08f), Moss(0.78f, 1.0f, 1.1f), Olive(1.1f, 1.04f, 0.72f);
		FLinearColor Sweep = FMath::Lerp(Emerald, Olive, Smooth(-0.35f, 0.35f, Hue));
		Sweep = FMath::Lerp(Sweep, FMath::Lerp(Sage, Moss, Smooth(-0.2f, 0.4f, Hue2)), 0.5f * Smooth(0.0f, 0.45f, FMath::Abs(Hue2)));
		Color = Color * FMath::Lerp(FLinearColor::White, Sweep, 1.0f - Smooth(0.4f, 0.8f, Slope));
		// Heather: soft purple patches on the open heights and some meadows.
		const float Heather = Smooth(0.3f, 0.5f, Noise(X, Y, 7000.0f, 92)) * (Mix.Weights[(int32)EForestRegion::Highlands] + 0.5f * Mix.Weights[(int32)EForestRegion::Meadow]);
		Color = FMath::Lerp(Color, FLinearColor(0.42f, 0.3f, 0.44f), 0.55f * FMath::Clamp(Heather, 0.0f, 1.0f) * (1.0f - Smooth(0.4f, 0.7f, Slope)));
	}
	// Each facet a little lighter or darker: the low-poly sparkle.
	const uint32 Facet = Hash(FMath::FloorToInt(X), FMath::FloorToInt(Y), Seed);
	const float Jitter = 0.93f + 0.14f * (Facet & 1023) / 1023.0f;
	Color = FLinearColor(Color.R * Jitter, Color.G * Jitter, Color.B * Jitter);
	// Wild flowers: a few facets of the meadows and glades painted pink, white, yellow or lilac.
	const float Open = Mix.Weights[(int32)EForestRegion::Meadow] + 0.6f * Zones.Weights[(int32)ForestZones::EZone::Glade];
	if (Height > WaterLevel && Slope < 0.35f && ((Facet >> 10) & 1023) / 1023.0f < 0.07f * FMath::Clamp(Open, 0.0f, 1.0f) * Smooth(-0.2f, 0.3f, Noise(X, Y, 5000.0f, 93)))
	{
		const FLinearColor Flowers[] = {FLinearColor(0.95f, 0.55f, 0.7f), FLinearColor(0.95f, 0.93f, 0.88f), FLinearColor(0.98f, 0.82f, 0.3f), FLinearColor(0.7f, 0.55f, 0.92f)};
		Color = FMath::Lerp(Color, Flowers[(Facet >> 20) & 3], 0.6f);
	}
	// How much the season repaints the ground here (the material reads it from the vertex alpha):
	// fallen leaves under the woods, meadows and heights that stay mostly green, never all one colour.
	const float Woods = Mix.Weights[(int32)EForestRegion::Forest] + Mix.Weights[(int32)EForestRegion::Autumn] + 0.6f * Mix.Weights[(int32)EForestRegion::Pines];
	const float Season = FMath::Clamp(0.12f + 0.5f * Woods + 0.25f * Noise(X, Y, 4500.0f, 94), 0.05f, 0.75f);
	return FLinearColor(Color.R, Color.G, Color.B, Season);
}

// --- What grows there ----------------------------------------------------------------------

UMaterialInterface* AForestEndlessWorld::Tinted(const FLinearColor& Color, bool bSway)
{
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TintMaterialPath);
	if (!Base)
	{
		return nullptr;
	}
	UMaterialInstanceDynamic* Paint = UMaterialInstanceDynamic::Create(Base, this);
	Paint->SetVectorParameterValue(TEXT("Tint"), Color);
	Paint->SetScalarParameterValue(TEXT("Sway"), bSway ? 1.0f : 0.0f);
	KeepAlive.Add(Paint);
	return Paint;
}

void AForestEndlessWorld::DressKenney(FPlantKind& Kind, const FLinearColor& Leaves)
{
	Dress(Kind.Mesh, Leaves, Kind.Materials);
}

void AForestEndlessWorld::Dress(UStaticMesh* Mesh, const FLinearColor& Leaves, TArray<TObjectPtr<UMaterialInterface>>& OutMaterials)
{
	// Kenney's own materials are not bent by the round world: each slot gets the World Builder's tint instead.
	const bool bRock = Mesh->GetName().StartsWith(TEXT("rock")) || Mesh->GetName().StartsWith(TEXT("stone"));
	for (const FStaticMaterial& Slot : Mesh->GetStaticMaterials())
	{
		const FString Name = Slot.MaterialInterface ? Slot.MaterialInterface->GetName() : FString();
		FLinearColor Color(0.5f, 0.5f, 0.5f);
		bool bSway = false;
		if (Name.StartsWith(TEXT("leafs"))) { Color = Leaves; bSway = true; }
		else if (Name.StartsWith(TEXT("wood"))) { Color = Name.Contains(TEXT("Birch")) ? FLinearColor(0.8f, 0.78f, 0.7f) : FLinearColor(0.24f, 0.15f, 0.08f); }
		else if (Name == TEXT("grass")) { Color = bRock ? FLinearColor(0.3f, 0.42f, 0.18f) : Leaves; bSway = !bRock; }
		else if (Name == TEXT("dirt")) { Color = bRock ? FLinearColor(0.46f, 0.44f, 0.41f) : FLinearColor(0.32f, 0.24f, 0.15f); }
		else if (Name == TEXT("colorRed")) { Color = FLinearColor(0.75f, 0.1f, 0.1f); }
		else if (Name == TEXT("colorYellow")) { Color = FLinearColor(0.95f, 0.75f, 0.15f); }
		else if (Name == TEXT("colorPurple")) { Color = FLinearColor(0.5f, 0.27f, 0.72f); }
		else if (Name == TEXT("colorWhite")) { Color = FLinearColor(0.92f, 0.92f, 0.9f); }
		else if (Name == TEXT("colorTan")) { Color = FLinearColor(0.72f, 0.56f, 0.36f); }
		else if (Name.StartsWith(TEXT("stone"))) { Color = FLinearColor(0.46f, 0.44f, 0.41f); }
		OutMaterials.Add(Tinted(Color, bSway));
	}
}

void AForestEndlessWorld::AddKind(const TCHAR* Path, float MinScale, float MaxScale, bool bCollides, const TArray<float>& Density, float SinkCm)
{
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path);
	if (!Mesh)
	{
		UE_LOG(LogForestGame, Warning, TEXT("Endless world: no mesh %s"), Path);
		return;
	}
	FPlantKind& Kind = Kinds.AddDefaulted_GetRef();
	Kind.Mesh = Mesh;
	Kind.MinScale = MinScale;
	Kind.MaxScale = MaxScale;
	Kind.bCollides = bCollides;
	Kind.SinkCm = SinkCm;
	const FString Name = Mesh->GetName();
	Kind.bLow = Name.StartsWith(TEXT("grass")) || Name.StartsWith(TEXT("flower")) || Name.StartsWith(TEXT("plant_flat")) || Name.StartsWith(TEXT("stone_small"));
	Kind.Salt = 40 + Kinds.Num() * 7;
	if (Name == TEXT("tree_plateau") || Name == TEXT("tree_oak"))
	{
		Kind.Growth = 0;  // the lone meadow trees stay alone
	}
	else if (Name.Contains(TEXT("tree")))
	{
		Kind.Growth = 1;
	}
	else if (Name.StartsWith(TEXT("stone_small")) && !Name.Contains(TEXT("Flat")))
	{
		Kind.Growth = 6;  // pebbles, everywhere
	}
	else if (Name.StartsWith(TEXT("rock")) || Name.StartsWith(TEXT("stone")))
	{
		Kind.Growth = 2;
	}
	else if (Name.StartsWith(TEXT("flower")) || Name.StartsWith(TEXT("plant_flat")))
	{
		Kind.Growth = 4;
	}
	else if (Name.StartsWith(TEXT("grass")))
	{
		Kind.Growth = 5;
	}
	else
	{
		Kind.Growth = 3;  // bushes, mushrooms, stumps, logs: the floor of the groves
	}
	for (int32 Index = 0; Index < R && Index < Density.Num(); ++Index)
	{
		Kind.Density[Index] = Density[Index];
	}
	KeepAlive.Add(Mesh);
}

float AForestEndlessWorld::GatherAt(const FPlantKind& Kind, float X, float Y) const
{
	// Woods of every size: clumps of a few trees, groves, great forests, and glades between them.
	auto Woods = [&]()
	{
		const float Clump = Smooth(0.26f, 0.33f, Noise(X, Y, 1600.0f, 60));
		const float Grove = Smooth(0.2f, 0.3f, Noise(X, Y, 5500.0f, 61));
		const float Forest = Smooth(0.1f, 0.22f, Fbm(X, Y, 20000.0f, 2, 62));
		return FMath::Max3(Clump * 0.85f, Grove, Forest);
	};
	switch (Kind.Growth)
	{
	case 1:
	{
		// Inside the woods each species has its corner: a stand of birches, a stand of oaks...
		const float Stand = 0.35f + 0.65f * Smooth(-0.15f, 0.25f, Noise(X, Y, 4500.0f, Kind.Salt));
		return 0.02f + 0.98f * Woods() * Stand;
	}
	case 2:
		// Rocks lie in heaps and scree, a few strays elsewhere.
		return 0.08f + 0.92f * Smooth(0.12f, 0.34f, Noise(X, Y, 2600.0f, Kind.Salt % 3 + 21));
	case 3:
	{
		// Bushes, mushrooms, stumps and logs under the trees, thickest where the wood meets the glade.
		const float W = Woods();
		const float Edge = FMath::Max(0.0f, 1.0f - FMath::Abs(W - 0.5f) / 0.32f);
		return 0.12f + 0.88f * FMath::Max(W * 0.8f, Edge) * (0.5f + 0.5f * Smooth(-0.1f, 0.3f, Noise(X, Y, 1800.0f, Kind.Salt)));
	}
	case 4:
		// Flowers in patches, one colour per patch, mostly in the glades.
		return 0.12f + 0.88f * Smooth(0.05f, 0.3f, Noise(X, Y, 1500.0f, Kind.Salt)) * (1.0f - 0.6f * Woods());
	case 5:
		// Grass everywhere, never a bare patch; thicker in places.
		return 0.45f + 0.55f * Smooth(-0.25f, 0.25f, Noise(X, Y, 3800.0f, Kind.Salt));
	case 6:
		// Pebbles everywhere, more in stony patches.
		return 0.3f + 0.7f * Smooth(-0.1f, 0.3f, Noise(X, Y, 2400.0f, 23));
	default:
		return 1.0f;
	}
}

void AForestEndlessWorld::LoadKinds()
{
	Kinds.Reset();
	// Counts are tries per square (64 m); GatherAt and the regions keep part of them.
	//                                                        Forest Autumn Meadow Pines  High   Shore
	// The kit's trees (Houdini, their own colours): the broad-leaved woods.
	for (const TCHAR* Family : {TEXT("01"), TEXT("02"), TEXT("05"), TEXT("06"), TEXT("07"), TEXT("09"), TEXT("10"), TEXT("11")})
	{
		for (const TCHAR* Variant : {TEXT("2"), TEXT("5")})
		{
			const FString Path = FString::Printf(TEXT("%sSM_LPS_tree_%s_%s.SM_LPS_tree_%s_%s"), Kit, Family, Variant, Family, Variant);
			// 09-11 (giant mushroom, bamboo...) are curiosities: here and there, not a whole wood of them.
			const bool bCurious = FCString::Atoi(Family) >= 9;
			AddKind(*Path, 0.45f, 0.75f, true, bCurious ? TArray<float>{0.3f, 0.1f, 0.05f, 0, 0, 0} : TArray<float>{16.0f, 4.0f, 1.6f, 1.2f, 0.0f, 0.5f}, 10.0f);
		}
	}
	auto KenneyKind = [this](const TCHAR* Name, float MinScale, float MaxScale, bool bCollides, const TArray<float>& Density, const FLinearColor& Leaves, float Sink = 0.0f)
	{
		const FString Path = FString::Printf(TEXT("%s%s.%s"), Kenney, Name, Name);
		const int32 Before = Kinds.Num();
		AddKind(*Path, MinScale, MaxScale, bCollides, Density, Sink);
		if (Kinds.Num() > Before)
		{
			DressKenney(Kinds.Last(), Leaves);
		}
	};
	const FLinearColor Grass(0.32f, 0.5f, 0.16f);
	const FLinearColor DryGrass(0.55f, 0.55f, 0.2f);
	const FLinearColor Stem(0.3f, 0.48f, 0.16f);
	// Autumn trees: gold, orange, red.
	KenneyKind(TEXT("tree_default_fall"), 3.2f, 4.5f, true, {0.7f, 21.6f, 0.5f, 0, 0, 0}, FLinearColor(0.85f, 0.42f, 0.08f));
	KenneyKind(TEXT("tree_oak_fall"), 3.2f, 4.6f, true, {0.5f, 19.8f, 0.7f, 0, 0, 0}, FLinearColor(0.7f, 0.16f, 0.06f));
	KenneyKind(TEXT("tree_fat_fall"), 3.0f, 4.2f, true, {0.0f, 16.2f, 0.0f, 0, 0, 0}, FLinearColor(0.95f, 0.66f, 0.12f));
	KenneyKind(TEXT("tree_detailed_fall"), 3.2f, 4.4f, true, {0.0f, 16.2f, 0.0f, 0, 0, 0}, FLinearColor(0.78f, 0.3f, 0.1f));
	// Pines: dark and tall in the pine forest, small and few up high.
	KenneyKind(TEXT("tree_pineDefaultA"), 3.6f, 5.2f, true, {0.7f, 0, 0, 32.4f, 3.6f, 0}, FLinearColor(0.08f, 0.2f, 0.12f));
	KenneyKind(TEXT("tree_pineTallA"), 3.6f, 5.4f, true, {0.0f, 0, 0, 28.8f, 2.7f, 0}, FLinearColor(0.07f, 0.17f, 0.1f));
	KenneyKind(TEXT("tree_pineRoundB"), 3.4f, 4.8f, true, {0.5f, 0, 0, 23.4f, 1.4f, 0.7f}, FLinearColor(0.1f, 0.23f, 0.13f));
	KenneyKind(TEXT("tree_pineSmallA"), 2.4f, 3.4f, true, {0.0f, 0, 0, 6.0f, 9.0f, 0}, FLinearColor(0.12f, 0.25f, 0.15f));
	// Young trees at the edges of the woods.
	KenneyKind(TEXT("tree_small"), 2.6f, 3.6f, true, {2.0f, 0.5f, 1.5f, 0, 0, 0.5f}, FLinearColor(0.25f, 0.45f, 0.13f));
	KenneyKind(TEXT("tree_small_fall"), 2.6f, 3.6f, true, {0.0f, 3.0f, 0.3f, 0, 0, 0}, FLinearColor(0.88f, 0.5f, 0.1f));
	// Lone meadow trees.
	KenneyKind(TEXT("tree_plateau"), 3.4f, 4.8f, true, {0.0f, 0, 1.2f, 0, 0, 0}, FLinearColor(0.3f, 0.5f, 0.15f));
	KenneyKind(TEXT("tree_oak"), 3.4f, 4.8f, true, {0.5f, 0, 1.0f, 0, 0, 0.3f}, FLinearColor(0.22f, 0.42f, 0.12f));
	// Rocks.
	KenneyKind(TEXT("rock_largeA"), 2.2f, 3.6f, true, {1.0f, 1.0f, 0.6f, 1.5f, 6.0f, 2.0f}, FLinearColor::White, 12.0f);
	KenneyKind(TEXT("rock_largeD"), 2.2f, 3.6f, true, {0.6f, 0.6f, 0.3f, 1.0f, 5.0f, 1.5f}, FLinearColor::White, 12.0f);
	KenneyKind(TEXT("rock_tallB"), 2.4f, 4.0f, true, {0.0f, 0, 0, 0.5f, 4.0f, 0}, FLinearColor::White, 15.0f);
	KenneyKind(TEXT("rock_smallC"), 1.6f, 2.6f, false, {3.0f, 3.0f, 2.0f, 3.0f, 8.0f, 8.0f}, FLinearColor::White, 3.0f);
	KenneyKind(TEXT("stone_smallFlatA"), 1.6f, 2.6f, false, {0.5f, 0.5f, 0.5f, 0.5f, 3.0f, 10.0f}, FLinearColor::White, 2.0f);
	// Pebbles, everywhere.
	KenneyKind(TEXT("stone_smallA"), 1.2f, 2.2f, false, {10.0f, 10.0f, 8.0f, 10.0f, 18.0f, 16.0f}, FLinearColor::White, 1.5f);
	KenneyKind(TEXT("stone_smallD"), 1.2f, 2.2f, false, {8.0f, 8.0f, 6.0f, 8.0f, 14.0f, 14.0f}, FLinearColor::White, 1.5f);
	KenneyKind(TEXT("stone_smallG"), 1.2f, 2.2f, false, {8.0f, 8.0f, 6.0f, 8.0f, 14.0f, 14.0f}, FLinearColor::White, 1.5f);
	// Undergrowth.
	KenneyKind(TEXT("plant_bush"), 1.8f, 2.6f, false, {16.0f, 8.0f, 5.0f, 4.0f, 1.0f, 4.0f}, FLinearColor(0.2f, 0.36f, 0.12f));
	KenneyKind(TEXT("plant_bushSmall"), 1.8f, 2.6f, false, {12.0f, 8.0f, 6.0f, 4.0f, 1.0f, 3.0f}, FLinearColor(0.26f, 0.42f, 0.14f));
	KenneyKind(TEXT("plant_bushLarge"), 1.8f, 2.4f, false, {7.0f, 4.0f, 1.0f, 1.0f, 0, 1.0f}, FLinearColor(0.17f, 0.33f, 0.11f));
	KenneyKind(TEXT("plant_bushDetailed"), 1.8f, 2.4f, false, {3.0f, 10.0f, 0.5f, 0, 0, 0}, FLinearColor(0.55f, 0.32f, 0.1f));
	KenneyKind(TEXT("mushroom_redGroup"), 1.8f, 2.6f, false, {2.0f, 5.0f, 0, 1.5f, 0, 0}, FLinearColor::White);
	KenneyKind(TEXT("mushroom_tanGroup"), 1.8f, 2.6f, false, {2.0f, 5.0f, 0, 2.0f, 0, 0}, FLinearColor::White);
	KenneyKind(TEXT("mushroom_red"), 1.6f, 2.4f, false, {5.0f, 7.0f, 0.5f, 4.0f, 0, 0}, FLinearColor::White);
	KenneyKind(TEXT("mushroom_tanTall"), 1.6f, 2.4f, false, {4.0f, 6.0f, 0.5f, 4.0f, 0, 0}, FLinearColor::White);
	KenneyKind(TEXT("stump_old"), 2.0f, 2.8f, true, {1.5f, 2.0f, 0.3f, 2.0f, 0.5f, 0}, FLinearColor::White, 4.0f);
	KenneyKind(TEXT("log"), 2.4f, 3.2f, true, {1.5f, 2.0f, 0.3f, 1.5f, 0, 0.5f}, FLinearColor::White, 4.0f);
	KenneyKind(TEXT("log_large"), 2.2f, 3.0f, true, {0.8f, 1.0f, 0.1f, 1.0f, 0, 0.3f}, FLinearColor::White, 4.0f);
	// Grass: a fine carpet everywhere (green and dry), a few big tufts for rhythm.
	KenneyKind(TEXT("grass_leafs"), 1.0f, 1.7f, false, {700.0f, 550.0f, 850.0f, 420.0f, 320.0f, 380.0f}, Grass);
	KenneyKind(TEXT("grass_leafs"), 1.4f, 2.4f, false, {420.0f, 360.0f, 520.0f, 260.0f, 160.0f, 160.0f}, FLinearColor(0.38f, 0.55f, 0.17f));
	KenneyKind(TEXT("grass_leafs"), 1.4f, 2.4f, false, {220.0f, 240.0f, 360.0f, 100.0f, 160.0f, 160.0f}, DryGrass);
	KenneyKind(TEXT("grass_large"), 2.2f, 3.4f, false, {40.0f, 25.0f, 70.0f, 20.0f, 15.0f, 15.0f}, Grass);
	KenneyKind(TEXT("grass_leafsLarge"), 2.0f, 3.0f, false, {30.0f, 20.0f, 40.0f, 15.0f, 5.0f, 10.0f}, FLinearColor(0.28f, 0.46f, 0.14f));
	KenneyKind(TEXT("plant_flatShort"), 2.0f, 2.8f, false, {40.0f, 20.0f, 40.0f, 10.0f, 5.0f, 15.0f}, FLinearColor(0.36f, 0.52f, 0.2f));
	KenneyKind(TEXT("plant_flatTall"), 2.0f, 2.8f, false, {20.0f, 10.0f, 15.0f, 5.0f, 0, 10.0f}, FLinearColor(0.3f, 0.47f, 0.17f));
	// Flowers: patches of one colour.
	for (const TCHAR* Flower : {TEXT("flower_redA"), TEXT("flower_redB"), TEXT("flower_yellowA"), TEXT("flower_yellowC"), TEXT("flower_purpleA"), TEXT("flower_purpleB")})
	{
		const bool bPurple = FString(Flower).Contains(TEXT("purple"));
		KenneyKind(Flower, 2.0f, 3.0f, false, {6.0f, 5.0f, 28.0f, bPurple ? 4.0f : 1.0f, bPurple ? 8.0f : 3.0f, 4.0f}, Stem);
	}
	// The footpaths' flat stones (laid along the paths, not scattered).
	KenneyKind(TEXT("stone_smallFlatB"), 1.0f, 1.0f, false, {0, 0, 0, 0, 0, 0}, FLinearColor::White, 2.0f);
	// What grows only in a zone (wheat, reeds, ferns...): counted per square, kept where its zone is.
	for (int32 Zone = 0; Zone < (int32)ForestZones::EZone::Count; ++Zone)
	{
		for (const ForestZones::FZonePlant& Plant : ForestZones::Plants((ForestZones::EZone)Zone))
		{
			const int32 Before = Kinds.Num();
			KenneyKind(Plant.Mesh, Plant.MinScale, Plant.MaxScale, false, {0, 0, 0, 0, 0, 0}, Plant.Tint, 2.0f);
			if (Kinds.Num() > Before)
			{
				Kinds.Last().Zone = Zone;
				Kinds.Last().PerSquare = Plant.PerSquare;
				Kinds.Last().bCollides = !Kinds.Last().bLow && Plant.MaxScale > 2.0f && FString(Plant.Mesh).StartsWith(TEXT("tree"));
			}
		}
	}
	// The old field boundaries: hedges, and low walls of flat stones (laid along WallAt, not scattered).
	const int32 BeforeHedge = Kinds.Num();
	KenneyKind(TEXT("plant_bushLarge"), 1.0f, 1.0f, false, {0, 0, 0, 0, 0, 0}, FLinearColor(0.14f, 0.3f, 0.1f), 6.0f);
	HedgeKind = Kinds.Num() > BeforeHedge ? BeforeHedge : INDEX_NONE;
	const int32 BeforeWall = Kinds.Num();
	KenneyKind(TEXT("rock_smallFlatC"), 1.0f, 1.0f, false, {0, 0, 0, 0, 0, 0}, FLinearColor::White, 4.0f);
	WallStoneKind = Kinds.Num() > BeforeWall ? BeforeWall : INDEX_NONE;
	UE_LOG(LogForestGame, Log, TEXT("Endless world: %d kinds of plants and rocks."), Kinds.Num());
}

// --- Squares ---------------------------------------------------------------------------------

void AForestEndlessWorld::BuildChunk(const FIntPoint& Key, bool bUrgent)
{
	if (Chunks.Contains(Key))
	{
		return;
	}
	const double Started = FPlatformTime::Seconds();
	FChunk& Chunk = Chunks.Add(Key);
	TArray<FPlace> Places;
	PlacesTouching(Key, Places);
	TArray<FVector> Trees;
	const float Step = ChunkSize / Cells;
	const FVector2D Origin(Key.X * ChunkSize, Key.Y * ChunkSize);

	// The heights at the corners of the cells.
	TArray<float> Heights;
	TArray<float> Rivers;
	TArray<float> RiverSurface;
	TArray<float> Marshes;
	Marshes.SetNumUninitialized((Cells + 1) * (Cells + 1));
	Heights.SetNumUninitialized((Cells + 1) * (Cells + 1));
	Rivers.SetNumUninitialized((Cells + 1) * (Cells + 1));
	RiverSurface.SetNumUninitialized((Cells + 1) * (Cells + 1));
	float Lowest = BIG_NUMBER;
	for (int32 J = 0; J <= Cells; ++J)
	{
		for (int32 I = 0; I <= Cells; ++I)
		{
			float River = 0.0f;
			const float Dry = DryHeight(Origin.X + I * Step, Origin.Y + J * Step, &River);
			const float H = DigWonder(Origin.X + I * Step, Origin.Y + J * Step, Dry - River * 280.0f + Micro(Origin.X + I * Step, Origin.Y + J * Step, River));
			const int32 Index = J * (Cells + 1) + I;
			Heights[Index] = H;
			Rivers[Index] = River;
			// One sheet of water for rivers and marsh pools: the higher of the two surfaces.
			Marshes[Index] = ForestZones::MarshWater(Origin.X + I * Step, Origin.Y + J * Step, Seed);
			RiverSurface[Index] = FMath::Max(Dry - 110.0f, H + Marshes[Index] - 25.0f);
			Lowest = FMath::Min(Lowest, H);
		}
	}
	auto Corner = [&](int32 I, int32 J) { return FVector(Origin.X + I * Step, Origin.Y + J * Step, Heights[J * (Cells + 1) + I]); };

	// Faceted ground: every triangle its own three vertices, its own normal and colour.
	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	TArray<FVector> Normals;
	TArray<FLinearColor> Colors;
	TArray<FVector2D> UVs;
	TArray<FProcMeshTangent> Tangents;
	const int32 Count = Cells * Cells * 6;
	Vertices.Reserve(Count);
	Triangles.Reserve(Count);
	Normals.Reserve(Count);
	Colors.Reserve(Count);
	UVs.Reserve(Count);
	auto AddTriangle = [&](const FVector& A, const FVector& B, const FVector& C)
	{
		FVector Normal = FVector::CrossProduct(B - A, C - A).GetSafeNormal();
		FVector P1 = B;
		FVector P2 = C;
		// Unreal is left-handed: a face shows on the side its corners turn away from.
		if (Normal.Z > 0.0f)
		{
			Swap(P1, P2);
		}
		else
		{
			Normal = -Normal;
		}
		const FVector Mid = (A + B + C) / 3.0f;
		const FLinearColor Color = GroundColor(Mid.X, Mid.Y, Mid.Z, 1.0f - Normal.Z * Normal.Z);
		for (const FVector& P : {A, P1, P2})
		{
			Triangles.Add(Vertices.Num());
			Vertices.Add(P - GetActorLocation());
			Normals.Add(Normal);
			Colors.Add(Color);
			UVs.Add(FVector2D(P.X / 400.0f, P.Y / 400.0f));
		}
	};
	for (int32 J = 0; J < Cells; ++J)
	{
		for (int32 I = 0; I < Cells; ++I)
		{
			const int32 GX = Key.X * Cells + I;
			const int32 GY = Key.Y * Cells + J;
			const FVector P00 = Corner(I, J), P10 = Corner(I + 1, J), P01 = Corner(I, J + 1), P11 = Corner(I + 1, J + 1);
			if (((GX + GY) & 1) == 0)
			{
				AddTriangle(P00, P10, P11);
				AddTriangle(P00, P11, P01);
			}
			else
			{
				AddTriangle(P00, P10, P01);
				AddTriangle(P11, P01, P10);
			}
		}
	}

	UProceduralMeshComponent* Ground = NewObject<UProceduralMeshComponent>(this);
	Ground->SetupAttachment(RootComponent);
	// Async cooking, except for the squares the player is about to stand on.
	Ground->bUseAsyncCooking = !bUrgent;
	Ground->SetCollisionProfileName(TEXT("BlockAll"));
	Ground->RegisterComponent();
	Ground->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, UVs, Colors, Tangents, true);
	if (GroundMaterial)
	{
		Ground->SetMaterial(0, GroundMaterial);
	}
	// Lakes: a sheet of water over the lowest ground, no collision.
	if (Lowest < WaterLevel)
	{
		const FVector Base = FVector(Origin.X, Origin.Y, WaterLevel) - GetActorLocation();
		TArray<FVector> Water = {Base, Base + FVector(ChunkSize, 0, 0), Base + FVector(ChunkSize, ChunkSize, 0), Base + FVector(0, ChunkSize, 0)};
		TArray<int32> Faces = {0, 2, 1, 0, 3, 2};
		TArray<FVector> Up = {FVector::UpVector, FVector::UpVector, FVector::UpVector, FVector::UpVector};
		TArray<FVector2D> WaterUV = {FVector2D(0, 0), FVector2D(1, 0), FVector2D(1, 1), FVector2D(0, 1)};
		TArray<FLinearColor> WaterColors;
		Ground->CreateMeshSection_LinearColor(1, Water, Faces, Up, WaterUV, WaterColors, Tangents, false);
		if (WaterMaterial)
		{
			Ground->SetMaterial(1, WaterMaterial);
		}
	}
	// Rivers: a sheet of water over each bed, stepping down the valley with the ground.
	{
		TArray<FVector> RiverVertices;
		TArray<int32> RiverFaces;
		TArray<FVector> RiverNormals;
		TArray<FVector2D> RiverUVs;
		TArray<FLinearColor> RiverColors;
		const int32 Offsets[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
		for (int32 J = 0; J < Cells; ++J)
		{
			for (int32 I = 0; I < Cells; ++I)
			{
				float Most = 0.0f;
				float Pool = 0.0f;
				for (int32 K = 0; K < 4; ++K)
				{
					Most = FMath::Max(Most, Rivers[(J + Offsets[K][1]) * (Cells + 1) + I + Offsets[K][0]]);
					Pool = FMath::Max(Pool, Marshes[(J + Offsets[K][1]) * (Cells + 1) + I + Offsets[K][0]]);
				}
				if (Most < 0.3f && Pool < 25.0f)
				{
					continue;
				}
				const int32 First = RiverVertices.Num();
				for (int32 K = 0; K < 4; ++K)
				{
					const int32 CornerIndex = (J + Offsets[K][1]) * (Cells + 1) + I + Offsets[K][0];
					const FVector P(Origin.X + (I + Offsets[K][0]) * Step, Origin.Y + (J + Offsets[K][1]) * Step, RiverSurface[CornerIndex]);
					RiverVertices.Add(P - GetActorLocation());
					RiverNormals.Add(FVector::UpVector);
					RiverUVs.Add(FVector2D(P.X / 800.0f, P.Y / 800.0f));
				}
				RiverFaces.Append({First, First + 2, First + 1, First, First + 3, First + 2});
			}
		}
		if (!RiverVertices.IsEmpty())
		{
			Ground->CreateMeshSection_LinearColor(2, RiverVertices, RiverFaces, RiverNormals, RiverUVs, RiverColors, Tangents, false);
			if (WaterMaterial)
			{
				Ground->SetMaterial(2, WaterMaterial);
			}
		}
	}
	BuildWonders(Key, Chunk, Ground);
	Chunk.Ground = Ground;

	// The ground under a point of this square, from the corner heights (the same facets as the mesh).
	auto LocalHeight = [&](float X, float Y)
	{
		const float GX = FMath::Clamp((X - Origin.X) / Step, 0.0f, Cells - 0.001f);
		const float GY = FMath::Clamp((Y - Origin.Y) / Step, 0.0f, Cells - 0.001f);
		const int32 I = FMath::FloorToInt(GX);
		const int32 J = FMath::FloorToInt(GY);
		const float U = GX - I;
		const float V = GY - J;
		const float H00 = Heights[J * (Cells + 1) + I];
		const float H10 = Heights[J * (Cells + 1) + I + 1];
		const float H01 = Heights[(J + 1) * (Cells + 1) + I];
		const float H11 = Heights[(J + 1) * (Cells + 1) + I + 1];
		if (((Key.X * Cells + I + Key.Y * Cells + J) & 1) == 0)
		{
			return U >= V ? H00 + (H10 - H00) * U + (H11 - H10) * V : H00 + (H01 - H00) * V + (H11 - H01) * U;
		}
		return U + V <= 1.0f ? H00 + (H10 - H00) * U + (H01 - H00) * V : H11 + (H01 - H11) * (1.0f - U) + (H10 - H11) * (1.0f - V);
	};
	auto AddPlants = [&](const FPlantKind& Kind, const TArray<FTransform>& Placed)
	{
		UHierarchicalInstancedStaticMeshComponent* Plants = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
		Plants->SetStaticMesh(Kind.Mesh);
		Plants->SetupAttachment(RootComponent);
		Plants->SetMobility(EComponentMobility::Movable);
		Plants->SetCollisionProfileName(Kind.bCollides ? TEXT("BlockAll") : TEXT("NoCollision"));
		Plants->SetCastShadow(Kind.bCollides);
		if (!Kind.bCollides)
		{
			// Ground cover vanishes in the distance (the grass first); trees and rocks stay.
			if (Kind.Growth == 5 || Kind.Growth == 6)
			{
				Plants->SetCullDistances(5500, 8000);
			}
			else
			{
				Plants->SetCullDistances(Kind.Growth == 4 ? 7000 : 9000, Kind.Growth == 4 ? 9500 : 12000);
			}
		}
		for (int32 Slot = 0; Slot < Kind.Materials.Num(); ++Slot)
		{
			if (Kind.Materials[Slot])
			{
				Plants->SetMaterial(Slot, Kind.Materials[Slot]);
			}
		}
		Plants->RegisterComponent();
		Plants->AddInstances(Placed, false, false);
		Chunk.Plants.Add(Plants);
	};

	// What grows: a number of tries per kind, kept where the regions want it and where that kind
	// gathers (woods of every size, rock heaps, flower patches, grass everywhere).
	FRandomStream Random((int32)Hash(Key.X, Key.Y, Seed));
	// The zones over this square, every 4 m (asked once, read by thousands of plants).
	constexpr int32 ZoneCells = 16;
	TArray<ForestZones::FMix> ZoneGrid;
	ZoneGrid.SetNum((ZoneCells + 1) * (ZoneCells + 1));
	for (int32 J = 0; J <= ZoneCells; ++J)
	{
		for (int32 I = 0; I <= ZoneCells; ++I)
		{
			ZoneGrid[J * (ZoneCells + 1) + I] = ForestZones::MixAt(Origin.X + I * ChunkSize / ZoneCells, Origin.Y + J * ChunkSize / ZoneCells, Seed);
		}
	}
	auto ZoneAt = [&](float X, float Y) -> const ForestZones::FMix&
	{
		const int32 I = FMath::Clamp(FMath::RoundToInt((X - Origin.X) / ChunkSize * ZoneCells), 0, ZoneCells);
		const int32 J = FMath::Clamp(FMath::RoundToInt((Y - Origin.Y) / ChunkSize * ZoneCells), 0, ZoneCells);
		return ZoneGrid[J * (ZoneCells + 1) + I];
	};
	const FPlantKind* PathStone = nullptr;
	for (const FPlantKind& Kind : Kinds)
	{
		float MostDense = 0.0f;
		for (const float D : Kind.Density)
		{
			MostDense = FMath::Max(MostDense, D);
		}
		// Dense woods hold more trees than any region: more tries, the zones keep their share.
		const bool bTree = Kind.Growth == 1 && Kind.Zone < 0;
		const bool bGrass = Kind.Growth == 5 && Kind.Zone < 0;
		const float ZoneMost = bTree ? ForestZones::TreeFactor(ForestZones::EZone::DenseWood) : bGrass ? ForestZones::GrassFactor(ForestZones::EZone::Glade) : 1.0f;
		const int32 Tries = Kind.Zone >= 0 ? FMath::CeilToInt(Kind.PerSquare) : FMath::CeilToInt(MostDense * ZoneMost);
		const int32 KindIndex = UE_PTRDIFF_TO_INT32(&Kind - Kinds.GetData());
		if (Tries <= 0 || KindIndex == HedgeKind || KindIndex == WallStoneKind)
		{
			if (Kind.Mesh->GetName() == TEXT("stone_smallFlatB"))
			{
				PathStone = &Kind;
			}
			continue;
		}
		TArray<FTransform> Placed;
		for (int32 Try = 0; Try < Tries; ++Try)
		{
			const float X = Origin.X + Random.FRand() * ChunkSize;
			const float Y = Origin.Y + Random.FRand() * ChunkSize;
			const float Roll = Random.FRand();
			const float Yaw = Random.FRand() * 360.0f;
			const float ScaleRoll = Random.FRand();
			const float GatherRoll = Random.FRand();
			// A zone's plant grows where its zone is; the others where they gather (woods, patches...).
			const ForestZones::FMix* Zones = &ZoneAt(X, Y);
			if (Kind.Zone >= 0 ? GatherRoll > Zones->Weights[Kind.Zone] : GatherRoll > GatherAt(Kind, X, Y) && !(bTree && GatherRoll < 0.85f * Zones->Weights[(int32)ForestZones::EZone::DenseWood]))
			{
				continue;
			}
			const float H = LocalHeight(X, Y);
			if (H < WaterLevel + 15.0f)
			{
				continue;
			}
			// The paths stay clear (a little grass between the stones), the rivers too (grass to the water's edge).
			if (PathAt(X, Y) > (Kind.bLow ? 0.5f : 0.1f) && !(Kind.Growth == 5 && GatherRoll < 0.1f))
			{
				continue;
			}
			if (RiverAt(X, Y) > (Kind.bLow ? 0.3f : 0.12f))
			{
				continue;
			}
			// The wonders' water stays open, their banks bare a little further for trees and rocks.
			ForestWonders::FWonder Wonder;
			if (WonderAt(X, Y, Wonder, Kind.bLow ? 60.0f : 280.0f))
			{
				continue;
			}
			// Not on cliffs: compare the ground a little around (grass and flowers grow anywhere).
			if (!Kind.bLow)
			{
				const float Slope = FMath::Abs(LocalHeight(X + 150.0f, Y) - H) + FMath::Abs(LocalHeight(X, Y + 150.0f) - H);
				if (Slope > (Kind.bCollides ? 220.0f : 320.0f))
				{
					continue;
				}
			}
			if (Kind.Zone < 0)
			{
				const FRegionMix Mix = MixAt(X, Y, H);
				float Wanted = 0.0f;
				for (int32 Index = 0; Index < R; ++Index)
				{
					Wanted += Mix.Weights[Index] * Kind.Density[Index];
				}
				// The zone's share: a dense wood doubles the trees, a wheat field keeps almost none.
				float Factor = 1.0f;
				if (bTree || bGrass)
				{
					Factor = 0.0f;
					for (int32 Index = 0; Index < (int32)ForestZones::EZone::Count; ++Index)
					{
						const ForestZones::EZone Zone = (ForestZones::EZone)Index;
						Factor += Zones->Weights[Index] * (bTree ? ForestZones::TreeFactor(Zone) : ForestZones::GrassFactor(Zone));
					}
				}
				if (Roll * MostDense * ZoneMost > Wanted * Factor)
				{
					continue;
				}
			}
			// No trees on the snow.
			if (Kind.bCollides && H > 11000.0f)
			{
				continue;
			}
			// The special places keep their ground clear (only grass and flowers grow there).
			bool bInPlace = false;
			for (const FPlace& Place : Places)
			{
				bInPlace |= !Kind.bLow && FVector::Dist2D(Place.Center, FVector(X, Y, 0.0f)) < Place.Radius;
			}
			if (bInPlace)
			{
				continue;
			}
			const float Scale = FMath::Lerp(Kind.MinScale, Kind.MaxScale, ScaleRoll);
			Placed.Add(FTransform(FRotator(0.0f, Yaw, 0.0f), FVector(X, Y, H - Kind.SinkCm) - GetActorLocation(), FVector(Scale)));
		}
		if (Placed.IsEmpty())
		{
			continue;
		}
		AddPlants(Kind, Placed);
		if (Kind.bCollides && Kind.Mesh->GetName().Contains(TEXT("tree")))
		{
			for (const FTransform& Tree : Placed)
			{
				Trees.Add(Tree.GetLocation() + GetActorLocation());
			}
		}
	}

	// Flat stones along the footpaths, like a path people use.
	if (PathStone)
	{
		TArray<FTransform> Stones;
		for (float SY = Origin.Y + 60.0f; SY < Origin.Y + ChunkSize; SY += 120.0f)
		{
			for (float SX = Origin.X + 60.0f; SX < Origin.X + ChunkSize; SX += 120.0f)
			{
				const float X = SX + Random.FRandRange(-40.0f, 40.0f);
				const float Y = SY + Random.FRandRange(-40.0f, 40.0f);
				const float Keep = Random.FRand();
				const float Yaw = Random.FRand() * 360.0f;
				const float Size = Random.FRandRange(2.4f, 3.4f);
				if (Keep > 0.6f || PathAt(X, Y) < 0.55f)
				{
					continue;
				}
				const float H = LocalHeight(X, Y);
				if (H < WaterLevel + 10.0f || RiverAt(X, Y) > 0.3f)
				{
					continue;
				}
				Stones.Add(FTransform(FRotator(0.0f, Yaw, 0.0f), FVector(X, Y, H - PathStone->SinkCm) - GetActorLocation(), FVector(Size)));
			}
		}
		if (!Stones.IsEmpty())
		{
			AddPlants(*PathStone, Stones);
		}
	}

	// The old field boundaries: a hedge here, a low wall of flat stones there, gaps where they fell.
	if (Kinds.IsValidIndex(HedgeKind) && Kinds.IsValidIndex(WallStoneKind))
	{
		TArray<FTransform> Hedges;
		TArray<FTransform> Walls;
		for (float SY = Origin.Y + 50.0f; SY < Origin.Y + ChunkSize; SY += 100.0f)
		{
			for (float SX = Origin.X + 50.0f; SX < Origin.X + ChunkSize; SX += 100.0f)
			{
				const float X = SX + Random.FRandRange(-25.0f, 25.0f);
				const float Y = SY + Random.FRandRange(-25.0f, 25.0f);
				const float Yaw = Random.FRand() * 360.0f;
				const float Size = Random.FRandRange(0.85f, 1.15f);
				const float Keep = Random.FRand();
				if (Keep > 0.85f || ForestZones::WallAt(X, Y, Seed) < 0.5f || PathAt(X, Y) > 0.3f || RiverAt(X, Y) > 0.1f)
				{
					continue;
				}
				const float H = LocalHeight(X, Y);
				if (H < WaterAt(X, Y) + 10.0f)
				{
					continue;
				}
				// Long stretches of each: hedges where this noise is high, stone walls where it is low.
				if (Noise(X, Y, 6000.0f, 77) > 0.0f)
				{
					Hedges.Add(FTransform(FRotator(0.0f, Yaw, 0.0f), FVector(X, Y, H - Kinds[HedgeKind].SinkCm) - GetActorLocation(), FVector(2.6f * Size)));
				}
				else
				{
					// Two courses of stones, the top one smaller.
					Walls.Add(FTransform(FRotator(0.0f, Yaw, 0.0f), FVector(X, Y, H - Kinds[WallStoneKind].SinkCm) - GetActorLocation(), FVector(3.2f * Size, 3.2f * Size, 4.0f)));
					if (Keep < 0.6f)
					{
						Walls.Add(FTransform(FRotator(0.0f, Yaw + 40.0f, 0.0f), FVector(X, Y, H + 18.0f) - GetActorLocation(), FVector(2.4f * Size, 2.4f * Size, 3.0f)));
					}
				}
			}
		}
		if (!Hedges.IsEmpty())
		{
			AddPlants(Kinds[HedgeKind], Hedges);
		}
		if (!Walls.IsEmpty())
		{
			AddPlants(Kinds[WallStoneKind], Walls);
		}
	}

	SpawnPickups(Key, Chunk, Trees);
	for (const FPlace& Place : Places)
	{
		if (FIntPoint(FMath::FloorToInt(Place.Center.X / ChunkSize), FMath::FloorToInt(Place.Center.Y / ChunkSize)) == Key)
		{
			Chunk.Place = Place;
			BuildPlace(Chunk);
		}
	}

	// How long a square takes to make (every 100 squares in the log).
	BuildSeconds += FPlatformTime::Seconds() - Started;
	if (++BuildCount % 100 == 0)
	{
		UE_LOG(LogForestGame, Log, TEXT("Endless world: %d squares made, %.1f ms each on average."), BuildCount, BuildSeconds * 1000.0 / BuildCount);
	}
}

void AForestEndlessWorld::SpawnPickups(const FIntPoint& Key, FChunk& Chunk, const TArray<FVector>& Trees)
{
	AForestGameManager* Manager = AForestGameManager::Get(this);
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FRandomStream Random((int32)Hash(Key.X, Key.Y, Seed + 77));
	const FVector2D Origin(Key.X * ChunkSize, Key.Y * ChunkSize);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	UClass* MushroomClass = LoadClass<AForestPickup>(nullptr, TEXT("/Game/WorldBuilder/Gameplay/BP_MushroomPickup.BP_MushroomPickup_C"));
	const TMap<int32, double>* Picked = Gathered.Find(Key);
	const double Time = Now();
	auto Place = [&](FName Item, const FVector& Spot)
	{
		const float H = HeightAt(Spot.X, Spot.Y);
		if (H < WaterAt(Spot.X, Spot.Y) + 30.0f)
		{
			return;
		}
		const FTransform Where(FRotator(0.0f, Random.FRand() * 360.0f, 0.0f), FVector(Spot.X, Spot.Y, H + 2.0f));
		// Each pickup is known by its place in the square's list: gathered ones are still gathered.
		const double* ReadyAt = Picked ? Picked->Find(Chunk.Pickups.Num()) : nullptr;
		if (ReadyAt && *ReadyAt >= Forever)
		{
			Chunk.Pickups.Add(nullptr);
			return;
		}
		AForestPickup* Pickup = nullptr;
		if (Item == ForestCrafting::Mushroom && MushroomClass)
		{
			Pickup = World->SpawnActor<AForestPickup>(MushroomClass, Where, Params);
		}
		else
		{
			Pickup = World->SpawnActor<AForestPickup>(AForestPickup::StaticClass(), Where, Params);
			if (Pickup)
			{
				Pickup->Configure(Item);
			}
		}
		Chunk.Pickups.Add(Pickup);
		if (Pickup)
		{
			if (ReadyAt && *ReadyAt > Time)
			{
				Pickup->StartGathered((float)(*ReadyAt - Time));
			}
			if (Manager)
			{
				Manager->AddPickup(Pickup);
			}
		}
	};
	// Wood under the trees.
	for (int32 Index = 0; Index < 3 && Trees.Num() > 0; ++Index)
	{
		const FVector Tree = Trees[Random.RandRange(0, Trees.Num() - 1)];
		const float Angle = Random.FRand() * 2.0f * PI;
		Place(ForestCrafting::Wood, Tree + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f) * Random.FRandRange(150.0f, 350.0f));
	}
	// Stones, berry bushes and mushrooms where their region wants them.
	for (int32 Try = 0; Try < 12; ++Try)
	{
		const FVector Spot(Origin.X + Random.FRand() * ChunkSize, Origin.Y + Random.FRand() * ChunkSize, 0.0f);
		const float Roll = Random.FRand();
		const FRegionMix Mix = MixAt(Spot.X, Spot.Y, HeightAt(Spot.X, Spot.Y));
		const float Rocky = Mix.Weights[(int32)EForestRegion::Highlands] + Mix.Weights[(int32)EForestRegion::Shore] + 0.25f;
		const float Fruit = Mix.Weights[(int32)EForestRegion::Meadow] + Mix.Weights[(int32)EForestRegion::Forest] * 0.6f;
		const float Damp = Mix.Weights[(int32)EForestRegion::Autumn] + Mix.Weights[(int32)EForestRegion::Forest] * 0.5f + Mix.Weights[(int32)EForestRegion::Pines] * 0.5f;
		if (Try < 3)
		{
			if (Roll < Rocky * 0.8f) Place(ForestCrafting::Stone, Spot);
		}
		else if (Try < 8)
		{
			// Food is never far: some berry bushes grow everywhere, more in the meadows.
			if (Roll < 0.2f + Fruit * 0.7f) Place(ForestCrafting::Berry, Spot);
		}
		else if (Roll < 0.15f + Damp * 0.8f)
		{
			Place(ForestCrafting::Mushroom, Spot);
		}
		else if (Random.FRand() < (Mix.Weights[(int32)EForestRegion::Meadow] + Mix.Weights[(int32)EForestRegion::Highlands]) * 0.6f)
		{
			// Wild herbs for the kitchen grow in the open, sunny places.
			Place(ForestCrafting::Herbs, Spot);
		}
	}
}

void AForestEndlessWorld::DropChunk(const FIntPoint& Key)
{
	FChunk* Chunk = Chunks.Find(Key);
	if (!Chunk)
	{
		return;
	}
	RememberGathered(Key, *Chunk);
	if (Chunk->Ground)
	{
		Chunk->Ground->DestroyComponent();
	}
	for (USceneComponent* Prop : Chunk->Props)
	{
		if (Prop)
		{
			Prop->DestroyComponent();
		}
	}
	for (UHierarchicalInstancedStaticMeshComponent* Plants : Chunk->Plants)
	{
		if (Plants)
		{
			Plants->DestroyComponent();
		}
	}
	AForestGameManager* Manager = AForestGameManager::Get(this);
	for (const TWeakObjectPtr<AActor>& Pickup : Chunk->Pickups)
	{
		if (AForestPickup* Each = Cast<AForestPickup>(Pickup.Get()))
		{
			if (Manager)
			{
				Manager->RemovePickup(Each);
			}
			Each->Destroy();
		}
	}
	Chunks.Remove(Key);
}

FVector AForestEndlessWorld::PlayerSpot() const
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	return Player ? Player->GetActorLocation() : FVector::ZeroVector;
}

void AForestEndlessWorld::UpdateStreaming(bool bAll)
{
	const FVector Spot = PlayerSpot();
	const FIntPoint Center(FMath::FloorToInt(Spot.X / ChunkSize), FMath::FloorToInt(Spot.Y / ChunkSize));
	if (Center != LastCenter)
	{
		LastCenter = Center;
		// Far squares go; the missing near ones wait their turn, nearest first.
		TArray<FIntPoint> Far;
		for (const TPair<FIntPoint, FChunk>& Pair : Chunks)
		{
			if (FMath::Abs(Pair.Key.X - Center.X) > LoadRadius + 1 || FMath::Abs(Pair.Key.Y - Center.Y) > LoadRadius + 1)
			{
				Far.Add(Pair.Key);
			}
		}
		for (const FIntPoint& Key : Far)
		{
			DropChunk(Key);
		}
		Pending.Reset();
		for (int32 DY = -LoadRadius; DY <= LoadRadius; ++DY)
		{
			for (int32 DX = -LoadRadius; DX <= LoadRadius; ++DX)
			{
				if (DX * DX + DY * DY <= (LoadRadius + 0.5f) * (LoadRadius + 0.5f) && !Chunks.Contains(Center + FIntPoint(DX, DY)))
				{
					Pending.Add(Center + FIntPoint(DX, DY));
				}
			}
		}
		Pending.Sort([Center](const FIntPoint& A, const FIntPoint& B) { return (A - Center).SizeSquared() > (B - Center).SizeSquared(); });
	}
	// One square per frame (all of them at the start).
	while (Pending.Num() > 0)
	{
		BuildChunk(Pending.Pop(), bAll);
		if (!bAll)
		{
			break;
		}
	}
}

void AForestEndlessWorld::PlacePlayer()
{
	ACharacter* Player = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Player)
	{
		return;
	}
	// The first dry, gentle spot from the middle of the world outwards.
	FVector Best(0.0f, 0.0f, HeightAt(0.0f, 0.0f));
	for (int32 Ring = 0; Ring < 40; ++Ring)
	{
		bool bFound = false;
		for (int32 Step = 0; Step < 12 && !bFound; ++Step)
		{
			const float Angle = Step * PI / 6.0f;
			const float X = FMath::Cos(Angle) * Ring * 800.0f;
			const float Y = FMath::Sin(Angle) * Ring * 800.0f;
			const float H = HeightAt(X, Y);
			if (H > WaterAt(X, Y) + 120.0f && RegionAt(X, Y) != EForestRegion::Highlands)
			{
				Best = FVector(X, Y, H);
				bFound = true;
			}
		}
		if (bFound)
		{
			break;
		}
	}
	StartSpot = Best;
	Player->TeleportTo(Best + FVector(0.0f, 0.0f, 150.0f), Player->GetActorRotation());
	bPlayerPlaced = true;
}

void AForestEndlessWorld::Survey(int32 GoTo)
{
	const FVector From = PlayerSpot();
	int32 Samples = 0;
	int32 RiverSpots = 0;
	int32 PathSpots = 0;
	int32 Steep = 0;
	float Lowest = BIG_NUMBER;
	float Highest = -BIG_NUMBER;
	float MostRiver = 0.0f;
	FVector Nearest = FVector::ZeroVector;
	float NearestDistance = BIG_NUMBER;
	for (float DY = -100000.0f; DY <= 100000.0f; DY += 2000.0f)
	{
		for (float DX = -100000.0f; DX <= 100000.0f; DX += 2000.0f)
		{
			const float X = From.X + DX;
			const float Y = From.Y + DY;
			const float H = RawHeight(X, Y);
			const float River = RiverAt(X, Y);
			++Samples;
			Lowest = FMath::Min(Lowest, H);
			Highest = FMath::Max(Highest, H);
			MostRiver = FMath::Max(MostRiver, River);
			RiverSpots += River > 0.3f;
			PathSpots += PathAt(X, Y) > 0.5f;
			Steep += FMath::Abs(RawHeight(X + 400.0f, Y) - H) > 300.0f;
			const float Distance = FMath::Sqrt(DX * DX + DY * DY);
			if (River > 0.5f && Distance < NearestDistance)
			{
				NearestDistance = Distance;
				Nearest = FVector(X, Y, H);
			}
		}
	}
	UE_LOG(LogForestGame, Log, TEXT("Endless world survey (2 km square): heights %.0f..%.0f m, river %.1f%% (most %.2f), paths %.1f%%, steep %.1f%%, nearest river %.0f m."),
		Lowest / 100.0f, Highest / 100.0f, 100.0f * RiverSpots / Samples, MostRiver, 100.0f * PathSpots / Samples, 100.0f * Steep / Samples,
		NearestDistance < BIG_NUMBER ? NearestDistance / 100.0f : -1.0f);
	if (GoTo == 1 && NearestDistance < BIG_NUMBER)
	{
		// On the bank: step sideways until the ground is dry.
		FVector Bank = Nearest;
		for (int32 Step = 1; Step < 40 && RiverAt(Bank.X, Bank.Y) > 0.1f; ++Step)
		{
			Bank.X = Nearest.X + Step * 150.0f;
		}
		Bank.Z = HeightAt(Bank.X, Bank.Y) + 150.0f;
		PrepareAround(Bank);
		if (APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			Player->TeleportTo(Bank, Player->GetActorRotation());
		}
	}
}

void AForestEndlessWorld::BeginPlay()
{
	Super::BeginPlay();
	if (CVarSeed.GetValueOnGameThread() != 0)
	{
		Seed = CVarSeed.GetValueOnGameThread();
	}
	LoadGathered();
	GroundMaterial = LoadObject<UMaterialInterface>(nullptr, GroundMaterialPath);
	if (UMaterialInterface* Water = LoadObject<UMaterialInterface>(nullptr, WaterMaterialPath))
	{
		UMaterialInstanceDynamic* Lake = UMaterialInstanceDynamic::Create(Water, this);
		Lake->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.08f, 0.28f, 0.33f));
		WaterMaterial = Lake;
	}
	for (int32 Kind = 0; Kind < (int32)ForestWonders::EKind::Count; ++Kind)
	{
		WonderMaterials.Add(LoadObject<UMaterialInterface>(nullptr, ForestWonders::WaterMaterialPath((ForestWonders::EKind)Kind)));
	}
	SteamMesh = LoadObject<UStaticMesh>(nullptr, ForestWonders::SteamMeshPath());
	WeatherCollection = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/WorldBuilder/Materials/MPC_IWB_Weather.MPC_IWB_Weather"));
	LoadKinds();
	BuildHorizon();
	// The land under the player first, all at once, so they never fall through.
	PlacePlayer();
	const int32 Radius = LoadRadius;
	LoadRadius = 2;
	UpdateStreaming(true);
	LoadRadius = Radius;
	LastCenter = FIntPoint(MAX_int32, MAX_int32);
	UE_LOG(LogForestGame, Log, TEXT("Endless world: seed %d, %d squares ready."), Seed, Chunks.Num());
}

void AForestEndlessWorld::BuildHorizon()
{
	// Rings of points around the island, from the far shore of the lake up to the
	// ridges and down behind them; each face flat-shaded like the rest of the world.
	// Two rows of mountains: low wooded hills in front, tall pale peaks behind, every
	// range its own size (giants, long low ridges, passes between).
	constexpr int32 Around = 420;
	constexpr int32 Rows = 14;
	const float Near = WorldRadius + 55000.0f;
	const float Far = WorldRadius + 210000.0f;
	const float Peak = 42000.0f;
	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	TArray<FVector> Normals;
	TArray<FLinearColor> Colors;
	TArray<FVector2D> UVs;
	// (Noise goes from -1 to 1.)
	auto Face = [&](const FVector& A, const FVector& B, const FVector& C)
	{
		FVector Normal = FVector::CrossProduct(B - A, C - A).GetSafeNormal();
		FVector P1 = B;
		FVector P2 = C;
		if (Normal.Z > 0.0f)
		{
			Swap(P1, P2);
		}
		else
		{
			Normal = -Normal;
		}
		const FVector Mid = (A + B + C) / 3.0f;
		const float Height = Mid.Z - WaterLevel;
		const float Jitter = (Hash((int32)Mid.X, (int32)Mid.Y, 74) % 1000) / 1000.0f;
		const FVector2D Dir = FVector2D(Mid.X, Mid.Y).GetSafeNormal();
		// Woods at the foot, in the island's autumn colours: ochre, rust, blue pines, sage.
		const float Kind = Noise(Dir.X * 100000.0f, Dir.Y * 100000.0f, 18000.0f, 81) + 0.35f * (Jitter - 0.5f);
		const FLinearColor Ochre(0.30f, 0.22f, 0.11f), Rust(0.27f, 0.12f, 0.07f), Pine(0.09f, 0.15f, 0.15f), Sage(0.19f, 0.22f, 0.15f);
		FLinearColor Woods = Kind < -0.3f ? Pine : Kind < 0.0f ? Sage : Kind < 0.3f ? Ochre : Rust;
		Woods = FMath::Lerp(Woods, Pine, 0.35f * Smooth(8000.0f, 18000.0f, Height));
		// Rock in layers, warm and cool, then snow on the high faces that look up.
		const float Layer = 0.88f + 0.12f * FMath::Sin(Mid.Z / 1700.0f + 3.0f * Jitter);
		const FLinearColor Rock = FMath::Lerp(FLinearColor(0.24f, 0.19f, 0.19f), FLinearColor(0.16f, 0.18f, 0.24f), Jitter) * Layer;
		const FLinearColor Snow(0.88f, 0.90f, 0.96f);
		FLinearColor Color = FMath::Lerp(Woods, Rock, FMath::Min(1.0f, Smooth(11000.0f, 20000.0f, Height + 3000.0f * Jitter) * Smooth(0.98f, 0.6f, Normal.Z) + Smooth(20000.0f, 28000.0f, Height)));
		Color = FMath::Lerp(Color, Snow, Smooth(36000.0f, 44000.0f, Height + 5000.0f * Jitter) * Smooth(0.35f, 0.7f, Normal.Z));
		// The air between: the farther, the bluer and paler, and thickest low down at their feet.
		const float Away = Smooth(Near, Far + 60000.0f, Mid.Size2D());
		const float Low = 1.0f - Smooth(0.0f, 16000.0f, Height);
		Color = FMath::Lerp(Color, FLinearColor(0.40f, 0.50f, 0.66f), FMath::Min(0.7f, 0.08f + 0.32f * Away + 0.2f * Low));
		// Their own light and shade, painted in: the faces towards the sky's light are brighter.
		const float Shade = 0.55f + 0.5f * FMath::Max(0.0f, FVector::DotProduct(Normal, FVector(0.35f, -0.3f, 0.88f).GetSafeNormal()));
		Color = Color * Shade;
		Color.A = 0.0f;		// the seasons leave the far mountains as they are
		for (const FVector& P : {A, P1, P2})
		{
			Triangles.Add(Vertices.Num());
			Vertices.Add(P - GetActorLocation());
			Normals.Add(Normal);
			Colors.Add(Color);
			UVs.Add(FVector2D(P.X / 4000.0f, P.Y / 4000.0f));
		}
	};
	auto Ring = [&](float From, float To, float Tallest, float Least, int32 Salt)
	{
		auto Point = [&](int32 I, int32 J) -> FVector
		{
			const float Angle = 2.0f * PI * (I % Around) / Around;
			const float T = (float)J / Rows;
			const FVector2D Dir(FMath::Cos(Angle), FMath::Sin(Angle));
			const float Wobble = 0.85f + 0.25f * Noise(Dir.X * 100000.0f, Dir.Y * 100000.0f, 60000.0f, Salt);
			const float Radius = FMath::Lerp(From, To, T) * Wobble;
			const float X = Dir.X * Radius;
			const float Y = Dir.Y * Radius;
			// Ranges of every size: mostly middling, some long and low, a few giants.
			const float Size = Smooth(-0.6f, 0.6f, Noise(Dir.X * 100000.0f, Dir.Y * 100000.0f, 38000.0f, Salt + 1));
			const float Giant = Smooth(0.35f, 0.75f, Noise(Dir.X * 100000.0f, Dir.Y * 100000.0f, 21000.0f, Salt + 2));
			const float Range = FMath::Lerp(Least, 1.0f, FMath::Pow(Size, 1.4f)) * (1.0f + 0.8f * Giant);
			// A ragged crest: sharp ridges, peaks and the valleys between them.
			const float Ridge = 1.0f - FMath::Abs(Noise(X, Y, 26000.0f, Salt + 3));
			const float Crest = 0.25f + 0.55f * Ridge * Ridge + 0.2f * (1.0f - FMath::Abs(Noise(X, Y, 8000.0f, Salt + 4)));
			const float Rise = FMath::Pow(FMath::Max(0.0f, FMath::Sin(PI * FMath::Min(1.0f, T * 1.15f))), 0.8f);
			const float Height = J == 0 ? -1500.0f : Tallest * Range * Crest * Rise;
			return FVector(X, Y, WaterLevel + Height);
		};
		for (int32 J = 0; J < Rows; ++J)
		{
			for (int32 I = 0; I < Around; ++I)
			{
				const FVector P00 = Point(I, J), P10 = Point(I + 1, J), P01 = Point(I, J + 1), P11 = Point(I + 1, J + 1);
				if (((I + J) & 1) == 0)
				{
					Face(P00, P10, P11);
					Face(P00, P11, P01);
				}
				else
				{
					Face(P00, P10, P01);
					Face(P11, P01, P10);
				}
			}
		}
	};
	// Behind: the tall range (giants up to ~1.8 x Peak), drawn first.
	Ring(Near + 45000.0f, Far + 30000.0f, Peak * 1.15f, 0.3f, 171);
	// In front: lower wooded hills, with gaps where the far peaks show.
	Ring(Near - 15000.0f, Near + 85000.0f, Peak * 0.42f, 0.1f, 181);
	UProceduralMeshComponent* Horizon = NewObject<UProceduralMeshComponent>(this, TEXT("Horizon"));
	Horizon->SetupAttachment(RootComponent);
	Horizon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// Far away and huge: no shadows over the island at sunset.
	Horizon->SetCastShadow(false);
	Horizon->RegisterComponent();
	Horizon->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, UVs, Colors, TArray<FProcMeshTangent>(), false);
	// The lake, from the island's shore out under the mountains' feet (the squares
	// near the player bring their own water over it).
	TArray<FVector> Water;
	TArray<int32> WaterFaces;
	TArray<FVector> WaterUp;
	TArray<FVector2D> WaterUV;
	TArray<FLinearColor> WaterColors;
	// From under the island itself: where the round world bends the far land away, water shows.
	const float Inner = 1000.0f;
	const float Outer = Far * 1.2f;
	const float Level = WaterLevel - 25.0f;
	for (int32 I = 0; I < Around; ++I)
	{
		for (const float Radius : {Inner, Outer})
		{
			const float Angle = 2.0f * PI * I / Around;
			const FVector P(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, Level);
			Water.Add(P - GetActorLocation());
			WaterUp.Add(FVector::UpVector);
			WaterUV.Add(FVector2D(P.X / 4000.0f, P.Y / 4000.0f));
			// Deep lake blue by the island, paler towards the mountains.
			WaterColors.Add(Radius == Inner ? FLinearColor(0.07f, 0.22f, 0.28f) : FLinearColor(0.3f, 0.4f, 0.52f));
		}
		const int32 A = I * 2, B = A + 1, C = ((I + 1) % Around) * 2, D = C + 1;
		WaterFaces.Append({A, D, B, A, C, D});
	}
	Horizon->CreateMeshSection_LinearColor(1, Water, WaterFaces, WaterUp, WaterUV, WaterColors, TArray<FProcMeshTangent>(), false);
	if (UMaterialInterface* Paint = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/WorldBuilder/Sky/M_IWB_Horizon.M_IWB_Horizon")))
	{
		HorizonPaint = UMaterialInstanceDynamic::Create(Paint, this);
		Horizon->SetMaterial(0, HorizonPaint);
		Horizon->SetMaterial(1, HorizonPaint);
		UpdateHorizon();
	}
	KeepAlive.Add(Horizon);
	// The haze stays over the island; the mountains behind it keep their shapes.
	for (TActorIterator<AExponentialHeightFog> It(GetWorld()); It; ++It)
	{
		It->GetComponent()->SetFogCutoffDistance(Near * 0.85f);
	}
}

void AForestEndlessWorld::UpdateHorizon()
{
	if (!HorizonPaint)
	{
		return;
	}
	if (!HorizonSun.IsValid())
	{
		for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
		{
			HorizonSun = *It;
			break;
		}
	}
	const AForestSky* Sky = AForestSky::Get(this);
	// The sun's colour by day (golden at dusk), a dim blue by night; the night's brighter
	// exposure is taken back out so the mountains stay dark shapes against the stars.
	const float Day = Sky ? Smooth(-6.0f, 16.0f, Sky->GetSunDegrees()) : 1.0f;
	const FLinearColor Sun = HorizonSun.IsValid() ? HorizonSun->GetLightComponent()->GetLightColor() : FLinearColor::White;
	const FLinearColor Night(0.05f, 0.07f, 0.13f);
	const float Exposure = Sky ? FMath::Pow(2.0f, Sky->GetExposure()) : 1.0f;
	HorizonPaint->SetVectorParameterValue(TEXT("Light"), (Sun * (0.8f * Day) + Night * (1.0f - Day)) * Exposure);
}

void AForestEndlessWorld::EndPlay(const EEndPlayReason::Type Reason)
{
	SaveGathered();
	Chunks.Reset();
	Super::EndPlay(Reason);
}

void AForestEndlessWorld::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bPlayerPlaced)
	{
		PlacePlayer();
	}
	if (bPlayerPlaced && !bCampChecked)
	{
		CheckCamp();
	}
	UpdateStreaming(false);
	UpdateHorizon();
	if (bPlayerPlaced)
	{
		UpdateWonders(DeltaSeconds);
		KeepOnIsland();
	}
	LifeTimer -= DeltaSeconds;
	if (LifeTimer <= 0.0f && bPlayerPlaced)
	{
		LifeTimer = 1.5f;
		UpdateAnimals();
		FollowPlayer();
		VisitPlaces();
		WatchPickups();
	}
	SaveTimer -= DeltaSeconds;
	if (SaveTimer <= 0.0f)
	{
		SaveTimer = 60.0f;
		SaveGathered();
	}
}

void AForestEndlessWorld::PrepareAround(const FVector& Spot)
{
	const FIntPoint Center(FMath::FloorToInt(Spot.X / ChunkSize), FMath::FloorToInt(Spot.Y / ChunkSize));
	for (int32 DY = -1; DY <= 1; ++DY)
	{
		for (int32 DX = -1; DX <= 1; ++DX)
		{
			BuildChunk(Center + FIntPoint(DX, DY), true);
		}
	}
	// The rest comes square by square around the new spot.
	LastCenter = FIntPoint(MAX_int32, MAX_int32);
}

void AForestEndlessWorld::CheckCamp()
{
	// Back to the camp: a saved game wakes up by its campfire, wherever it is.
	bCampChecked = true;
	ACharacter* Player = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Player)
	{
		return;
	}
	for (TActorIterator<AForestBuilding> It(GetWorld()); It; ++It)
	{
		if (It->GetBuildingType() != TEXT("Campfire"))
		{
			continue;
		}
		const FVector Fire = It->GetActorLocation();
		if (FVector::Dist2D(Fire, Player->GetActorLocation()) < 3000.0f)
		{
			return;
		}
		const FVector Spot(Fire.X + 220.0f, Fire.Y, HeightAt(Fire.X + 220.0f, Fire.Y) + 150.0f);
		PrepareAround(Spot);
		Player->TeleportTo(Spot, FRotator(0.0f, 180.0f, 0.0f));
		UE_LOG(LogForestGame, Log, TEXT("Endless world: back to the camp at %.0f m, %.0f m."), Fire.X / 100.0f, Fire.Y / 100.0f);
		return;
	}
}

// --- Life around the player ----------------------------------------------------------------

bool AForestEndlessWorld::FindLand(const FVector& Around, float MinDistance, float MaxDistance, FVector& OutSpot) const
{
	for (int32 Try = 0; Try < 20; ++Try)
	{
		const float Angle = FMath::FRandRange(0.0f, 2.0f * PI);
		const float Distance = FMath::FRandRange(MinDistance, MaxDistance);
		const float X = Around.X + FMath::Cos(Angle) * Distance;
		const float Y = Around.Y + FMath::Sin(Angle) * Distance;
		// Only where the ground is already built (it has collision) and dry and gentle.
		const FIntPoint Key(FMath::FloorToInt(X / ChunkSize), FMath::FloorToInt(Y / ChunkSize));
		const float H = HeightAt(X, Y);
		if (!Chunks.Contains(Key) || H < WaterAt(X, Y) + 60.0f)
		{
			continue;
		}
		if (FMath::Abs(HeightAt(X + 200.0f, Y) - H) + FMath::Abs(HeightAt(X, Y + 200.0f) - H) > 150.0f)
		{
			continue;
		}
		OutSpot = FVector(X, Y, H);
		return true;
	}
	return false;
}

void AForestEndlessWorld::UpdateAnimals()
{
	AForestGameManager* Manager = AForestGameManager::Get(this);
	UWorld* World = GetWorld();
	if (!Manager || !World)
	{
		return;
	}
	const FVector Player = PlayerSpot();
	int32 Near = 0;
	AForestAnimal* Straggler = nullptr;
	for (AForestAnimal* Animal : Manager->GetAnimals())
	{
		if (!IsValid(Animal))
		{
			continue;
		}
		Animal->WorldRadius = 1.0e9f;
		const float Distance = FVector::Dist2D(Animal->GetActorLocation(), Player);
		if (Distance < AnimalNear)
		{
			++Near;
		}
		// Friends stay where they live (a tame one follows anyway); wild ones left far behind move on.
		if (Distance > AnimalFar && !Animal->IsTame() && !Animal->HasMovedIn() && !Straggler)
		{
			Straggler = Animal;
		}
	}
	FVector Spot;
	if (Straggler && FindLand(Player, 6000.0f, 8500.0f, Spot))
	{
		Straggler->Relocate(Spot);
		return;
	}
	if (Near >= WildAnimals || !FindLand(Player, 4500.0f, 8500.0f, Spot))
	{
		return;
	}
	// A newcomer of the region, out at the edge of what the player sees.
	const EForestRegion Region = RegionAt(Spot.X, Spot.Y);
	const FString Species = RegionAnimals[(int32)Region][FMath::RandRange(0, 2)];
	const FString Path = FString::Printf(TEXT("/Game/WorldBuilder/Gameplay/BP_%s.BP_%s_C"), *Species, *Species);
	UClass* Class = LoadClass<AForestAnimal>(nullptr, *Path);
	if (!Class)
	{
		return;
	}
	AForestAnimal* Animal = World->SpawnActorDeferred<AForestAnimal>(Class, FTransform(FRotator(0.0f, FMath::FRandRange(0.0f, 360.0f), 0.0f), Spot + FVector(0.0f, 0.0f, 80.0f)),
		nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (!Animal)
	{
		return;
	}
	Animal->WorldCenter = Spot;
	Animal->WorldRadius = 1.0e9f;
	UGameplayStatics::FinishSpawningActor(Animal, Animal->GetActorTransform());
	Manager->AddAnimal(Animal);
}

void AForestEndlessWorld::FollowPlayer()
{
	// The birds and the forest's sounds live in a circle: it moves with the player.
	const FVector Player = PlayerSpot();
	for (TActorIterator<AForestBirds> It(GetWorld()); It; ++It)
	{
		It->WorldCenter = FVector(Player.X, Player.Y, It->WorldCenter.Z);
	}
	for (TActorIterator<AForestAmbience> It(GetWorld()); It; ++It)
	{
		It->WorldCenter = FVector(Player.X, Player.Y, It->WorldCenter.Z);
	}
}

// --- Special places ---------------------------------------------------------------------------

FString AForestEndlessWorld::PlaceName(EForestPlace Place)
{
	switch (Place)
	{
	case EForestPlace::Ruins: return ForestLanguage::Pick(TEXT("Old ruins"), TEXT("Vieilles ruines"));
	case EForestPlace::StoneCircle: return ForestLanguage::Pick(TEXT("Stone circle"), TEXT("Cercle de pierres"));
	case EForestPlace::AncientTree: return ForestLanguage::Pick(TEXT("Ancient tree"), TEXT("Arbre ancien"));
	case EForestPlace::OldCamp: return ForestLanguage::Pick(TEXT("Abandoned camp"), TEXT("Camp abandonné"));
	case EForestPlace::Cairn: return ForestLanguage::Pick(TEXT("Cairn"), TEXT("Cairn"));
	case EForestPlace::Cottage: return ForestLanguage::Pick(TEXT("Abandoned house"), TEXT("Maison abandonnée"));
	case EForestPlace::Hamlet: return ForestLanguage::Pick(TEXT("Abandoned hamlet"), TEXT("Hameau abandonné"));
	default: return FString();
	}
}

bool AForestEndlessWorld::PlaceInSite(const FIntPoint& Site, FPlace& Out) const
{
	FRandomStream Random((int32)Hash(Site.X, Site.Y, Seed + 313));
	if (Random.FRand() > PlaceChance)
	{
		return false;
	}
	// Which places each region likes.
	using P = EForestPlace;
	static const EForestPlace Liked[R][5] = {
		{P::AncientTree, P::Ruins, P::OldCamp, P::Cottage, P::Hamlet},		// forest
		{P::AncientTree, P::Ruins, P::OldCamp, P::Cottage, P::Cottage},		// autumn
		{P::StoneCircle, P::Ruins, P::Cottage, P::Hamlet, P::Hamlet},		// meadow
		{P::OldCamp, P::StoneCircle, P::Cairn, P::Cottage, P::OldCamp},		// pines
		{P::Cairn, P::StoneCircle, P::Cairn, P::Ruins, P::Cairn},			// highlands
		{P::OldCamp, P::StoneCircle, P::Ruins, P::Cottage, P::Hamlet},		// shore
	};
	static const float Radii[] = {900.0f, 800.0f, 1000.0f, 650.0f, 600.0f, 1000.0f, 1900.0f};
	static const float ChestDistance[] = {150.0f, 200.0f, 430.0f, 330.0f, 330.0f, 520.0f, 380.0f};
	for (int32 Try = 0; Try < 4; ++Try)
	{
		const float X = Site.X * SiteSize + Random.FRandRange(3500.0f, SiteSize - 3500.0f);
		const float Y = Site.Y * SiteSize + Random.FRandRange(3500.0f, SiteSize - 3500.0f);
		const float Yaw = Random.FRand() * 360.0f;
		const int32 Pick = Random.RandRange(0, 4);
		const float H = HeightAt(X, Y);
		if (H < WaterAt(X, Y) + 80.0f || X * X + Y * Y < FMath::Square(4000.0f) || X * X + Y * Y > FMath::Square(WorldRadius - 12000.0f))
		{
			continue;
		}
		// Not on the shore of a wonder.
		ForestWonders::FWonder Wonder;
		if (WonderAt(X, Y, Wonder, 2200.0f))
		{
			continue;
		}
		// Gentle ground all around.
		bool bSteep = false;
		for (int32 Step = 0; Step < 8 && !bSteep; ++Step)
		{
			const float Angle = Step * PI / 4.0f;
			const float Around = HeightAt(X + FMath::Cos(Angle) * 600.0f, Y + FMath::Sin(Angle) * 600.0f);
			bSteep = FMath::Abs(Around - H) > 260.0f || Around < WaterLevel + 20.0f;
		}
		if (bSteep)
		{
			continue;
		}
		Out.Kind = Liked[(int32)RegionAt(X, Y)][Pick];
		// A hamlet wants more room: gentle, dry ground farther out too, or a single house instead.
		if (Out.Kind == EForestPlace::Hamlet)
		{
			for (int32 Step = 0; Step < 8; ++Step)
			{
				const float Angle = Step * PI / 4.0f + PI / 8.0f;
				const float AX = X + FMath::Cos(Angle) * 1300.0f;
				const float AY = Y + FMath::Sin(Angle) * 1300.0f;
				const float Around = HeightAt(AX, AY);
				if (FMath::Abs(Around - H) > 450.0f || Around < WaterAt(AX, AY) + 40.0f)
				{
					Out.Kind = EForestPlace::Cottage;
					break;
				}
			}
		}
		Out.Site = Site;
		Out.Center = FVector(X, Y, H);
		Out.Radius = Radii[(int32)Out.Kind];
		Out.Yaw = Yaw;
		const FVector Dir = FRotator(0.0f, Yaw, 0.0f).Vector();
		Out.ChestSpot = Out.Center + Dir * ChestDistance[(int32)Out.Kind];
		Out.ChestSpot.Z = HeightAt(Out.ChestSpot.X, Out.ChestSpot.Y);
		Out.Hash = Hash(Site.X, Site.Y, Seed + 911);
		return true;
	}
	return false;
}

void AForestEndlessWorld::PlacesTouching(const FIntPoint& Key, TArray<FPlace>& Out) const
{
	const float Margin = 1200.0f;
	const float MinX = Key.X * ChunkSize - Margin, MaxX = (Key.X + 1) * ChunkSize + Margin;
	const float MinY = Key.Y * ChunkSize - Margin, MaxY = (Key.Y + 1) * ChunkSize + Margin;
	for (int32 SY = FMath::FloorToInt(MinY / SiteSize); SY <= FMath::FloorToInt(MaxY / SiteSize); ++SY)
	{
		for (int32 SX = FMath::FloorToInt(MinX / SiteSize); SX <= FMath::FloorToInt(MaxX / SiteSize); ++SX)
		{
			FPlace Place;
			if (PlaceInSite(FIntPoint(SX, SY), Place)
				&& Place.Center.X + Place.Radius > MinX && Place.Center.X - Place.Radius < MaxX
				&& Place.Center.Y + Place.Radius > MinY && Place.Center.Y - Place.Radius < MaxY)
			{
				Out.Add(Place);
			}
		}
	}
}

FString AForestEndlessWorld::PlaceKey(const FPlace& Place)
{
	return FString::Printf(TEXT("place:%d:%d"), Place.Site.X, Place.Site.Y);
}

bool AForestEndlessWorld::ReadPlaceKey(const FString& Key, FString& OutName, FVector& OutWhere) const
{
	TArray<FString> Parts;
	Key.ParseIntoArray(Parts, TEXT(":"));
	FPlace Place;
	if (Parts.Num() != 3 || !PlaceInSite(FIntPoint(FCString::Atoi(*Parts[1]), FCString::Atoi(*Parts[2])), Place))
	{
		return false;
	}
	OutName = PlaceName(Place.Kind);
	OutWhere = Place.Center;
	return true;
}

FString AForestEndlessWorld::WayTo(const FVector& From, const FVector& To)
{
	const FVector Delta = To - From;
	const float Meters = Delta.Size2D() / 100.0f;
	if (Meters < 20.0f)
	{
		return ForestLanguage::Pick(TEXT("right here"), TEXT("ici même"));
	}
	// X is north, Y is east.
	static const TCHAR* English[8] = {TEXT("north"), TEXT("north-east"), TEXT("east"), TEXT("south-east"), TEXT("south"), TEXT("south-west"), TEXT("west"), TEXT("north-west")};
	static const TCHAR* French[8] = {TEXT("au nord"), TEXT("au nord-est"), TEXT("à l'est"), TEXT("au sud-est"), TEXT("au sud"), TEXT("au sud-ouest"), TEXT("à l'ouest"), TEXT("au nord-ouest")};
	const float Angle = FMath::RadiansToDegrees(FMath::Atan2(Delta.Y, Delta.X));
	const int32 Way = ((FMath::RoundToInt(Angle / 45.0f) % 8) + 8) % 8;
	return FOREST_PRINTF(TEXT("%.0f m %s"), TEXT("à %.0f m %s"), Meters, ForestLanguage::Pick(English[Way], French[Way]));
}

UStaticMeshComponent* AForestEndlessWorld::AddProp(FChunk& Chunk, const TCHAR* Path, const FVector& Spot, float Yaw, float Scale, const FLinearColor* Paint, float SinkCm)
{
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path);
	if (!Mesh)
	{
		UE_LOG(LogForestGame, Warning, TEXT("Endless world: no prop %s"), Path);
		return nullptr;
	}
	// Painted once per mesh and colour: Kenney's slots by name (Paint: its leaves), the town's all in one colour, the kit's left as they are.
	const bool bKenney = FString(Path).StartsWith(Kenney);
	const FString PaintKey = FString::Printf(TEXT("%s|%s"), *Mesh->GetName(), Paint ? *Paint->ToString() : TEXT("own"));
	if (!PropPaint.Contains(PaintKey))
	{
		TArray<TObjectPtr<UMaterialInterface>>& Materials = PropPaint.Add(PaintKey);
		if (bKenney)
		{
			Dress(Mesh, Paint ? *Paint : FLinearColor(0.22f, 0.4f, 0.13f), Materials);
		}
		else if (Paint)
		{
			for (int32 Slot = 0; Slot < Mesh->GetStaticMaterials().Num(); ++Slot)
			{
				Materials.Add(Tinted(*Paint, false));
			}
		}
		KeepAlive.Add(Mesh);
	}
	// Its bottom on the ground (a little sunk), its middle on the spot.
	const FRotator Rotation(0.0f, Yaw, 0.0f);
	const FBoxSphereBounds Bounds = Mesh->GetBounds();
	const FVector Middle = Rotation.RotateVector(FVector(Bounds.Origin.X, Bounds.Origin.Y, 0.0f) * Scale);
	const float Ground = Spot.Z == 0.0f ? HeightAt(Spot.X, Spot.Y) : Spot.Z;
	const float Bottom = (Bounds.Origin.Z - Bounds.BoxExtent.Z) * Scale;
	const FVector Location(Spot.X - Middle.X, Spot.Y - Middle.Y, Ground - Bottom - SinkCm);

	UStaticMeshComponent* Prop = NewObject<UStaticMeshComponent>(this);
	Prop->SetStaticMesh(Mesh);
	Prop->SetupAttachment(RootComponent);
	Prop->SetMobility(EComponentMobility::Movable);
	Prop->SetCollisionProfileName(TEXT("BlockAll"));
	Prop->SetWorldTransform(FTransform(Rotation, Location, FVector(Scale)));
	const TArray<TObjectPtr<UMaterialInterface>>& Materials = PropPaint[PaintKey];
	for (int32 Slot = 0; Slot < Materials.Num(); ++Slot)
	{
		if (Materials[Slot])
		{
			Prop->SetMaterial(Slot, Materials[Slot]);
		}
	}
	Prop->RegisterComponent();
	Chunk.Props.Add(Prop);
	return Prop;
}

void AForestEndlessWorld::AddLight(FChunk& Chunk, const FVector& Where)
{
	UPointLightComponent* Light = NewObject<UPointLightComponent>(this);
	Light->SetupAttachment(RootComponent);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetWorldLocation(Where);
	Light->SetIntensity(2500.0f);
	Light->SetAttenuationRadius(900.0f);
	Light->SetLightColor(FLinearColor(1.0f, 0.62f, 0.3f));
	Light->SetCastShadows(false);
	Light->RegisterComponent();
	Chunk.Props.Add(Light);
}

void AForestEndlessWorld::BuildPlace(FChunk& Chunk)
{
	const FPlace& Place = Chunk.Place;
	FRandomStream Random((int32)Place.Hash);
	const FVector C = Place.Center;
	auto At = [&](float AngleDegrees, float Distance)
	{
		const FVector Dir = FRotator(0.0f, Place.Yaw + AngleDegrees, 0.0f).Vector();
		const FVector P = C + Dir * Distance;
		return FVector(P.X, P.Y, HeightAt(P.X, P.Y));
	};
	auto K = [](const TCHAR* Name) { return FString::Printf(TEXT("%s%s.%s"), Kenney, Name, Name); };
	auto T = [](const TCHAR* Name) { return FString::Printf(TEXT("%s%s.%s"), Town, Name, Name); };
	const FLinearColor OldStone(0.5f, 0.48f, 0.43f);
	const FLinearColor Iron(0.12f, 0.1f, 0.09f);

	switch (Place.Kind)
	{
	case EForestPlace::Ruins:
	{
		// A square of old walls (some fallen), rubble, a lantern still burning in a corner.
		const TCHAR* Walls[] = {TEXT("wall-arch-top"), TEXT("wall-arch-top-detail"), TEXT("balcony-wall")};
		for (int32 Side = 0; Side < 4; ++Side)
		{
			for (int32 Half = 0; Half < 2; ++Half)
			{
				if (Random.FRand() < 0.3f)
				{
					continue;
				}
				const float Along = (Half == 0 ? -200.0f : 200.0f);
				const FVector Dir = FRotator(0.0f, Place.Yaw + Side * 90.0f, 0.0f).Vector();
				const FVector Right = FRotator(0.0f, Place.Yaw + Side * 90.0f + 90.0f, 0.0f).Vector();
				const FVector P = C + Dir * 420.0f + Right * Along;
				UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *T(Walls[Random.RandRange(0, 2)]));
				if (!Mesh)
				{
					continue;
				}
				// Scaled to 4 m long; its long side along the wall.
				const FVector Extent = Mesh->GetBounds().BoxExtent;
				const bool bAlongY = Extent.Y > Extent.X;
				const float Scale = 400.0f / (2.0f * FMath::Max(1.0f, FMath::Max(Extent.X, Extent.Y)));
				AddProp(Chunk, *T(*Mesh->GetName()), FVector(P.X, P.Y, 0.0f), Place.Yaw + Side * 90.0f + (bAlongY ? 0.0f : 90.0f), Scale, &OldStone, 25.0f);
			}
		}
		for (int32 Index = 0; Index < 5; ++Index)
		{
			AddProp(Chunk, *K(Random.FRand() < 0.5f ? TEXT("rock_largeA") : TEXT("stone_smallA")), At(Random.FRandRange(30.0f, 330.0f), Random.FRandRange(250.0f, 650.0f)), Random.FRand() * 360.0f, Random.FRandRange(1.6f, 2.4f));
		}
		if (UStaticMeshComponent* Lantern = AddProp(Chunk, *T(TEXT("lantern")), At(225.0f, 330.0f), 0.0f, 1.2f, &Iron, 0.0f))
		{
			AddLight(Chunk, Lantern->Bounds.Origin + FVector(0.0f, 0.0f, 40.0f));
		}
		break;
	}
	case EForestPlace::StoneCircle:
	{
		// Nine standing stones and a flat altar.
		const TCHAR* Stones[] = {TEXT("rock_tallA"), TEXT("rock_tallC"), TEXT("rock_tallE"), TEXT("rock_tallG")};
		for (int32 Index = 0; Index < 9; ++Index)
		{
			AddProp(Chunk, *K(Stones[Random.RandRange(0, 3)]), At(20.0f + Index * 40.0f, 650.0f), Random.FRand() * 360.0f, Random.FRandRange(4.2f, 5.4f), nullptr, 15.0f);
		}
		AddProp(Chunk, *K(TEXT("rock_smallFlatA")), C, Place.Yaw, 5.0f, nullptr, 5.0f);
		break;
	}
	case EForestPlace::AncientTree:
	{
		// A giant oak (golden in the autumn wood), ringed with mushrooms and old logs.
		const bool bAutumn = RegionAt(C.X, C.Y) == EForestRegion::Autumn;
		const FLinearColor Leaves = bAutumn ? FLinearColor(0.9f, 0.5f, 0.08f) : FLinearColor(0.14f, 0.34f, 0.1f);
		AddProp(Chunk, *K(bAutumn ? TEXT("tree_oak_fall") : TEXT("tree_oak")), C, Place.Yaw, 10.0f, &Leaves, 30.0f);
		for (int32 Index = 0; Index < 7; ++Index)
		{
			AddProp(Chunk, *K(Index % 2 ? TEXT("mushroom_redGroup") : TEXT("mushroom_tanGroup")), At(40.0f + Index * 45.0f, Random.FRandRange(480.0f, 650.0f)), Random.FRand() * 360.0f, 2.6f, nullptr, 0.0f);
		}
		AddProp(Chunk, *K(TEXT("log_large")), At(150.0f, 650.0f), Place.Yaw + 70.0f, 3.0f);
		AddProp(Chunk, *K(TEXT("stump_oldTall")), At(250.0f, 620.0f), Random.FRand() * 360.0f, 3.0f);
		break;
	}
	case EForestPlace::OldCamp:
	{
		// A ring of stones where a fire was, logs to sit on, a stump, a stack of wood, a lantern.
		for (int32 Index = 0; Index < 8; ++Index)
		{
			AddProp(Chunk, *K(TEXT("stone_smallA")), At(Index * 45.0f, 75.0f), Random.FRand() * 360.0f, 2.2f, nullptr, 3.0f);
		}
		for (const float Angle : {60.0f, 180.0f, 300.0f})
		{
			AddProp(Chunk, *K(TEXT("log")), At(Angle, 230.0f), Place.Yaw + Angle, 3.0f, nullptr, 4.0f);
		}
		const FVector Stump = At(120.0f, 320.0f);
		AddProp(Chunk, *K(TEXT("stump_round")), Stump, Random.FRand() * 360.0f, 3.0f, nullptr, 4.0f);
		AddProp(Chunk, *K(TEXT("log_stack")), At(240.0f, 400.0f), Place.Yaw + 240.0f, 3.0f, nullptr, 4.0f);
		if (UStaticMeshComponent* Lantern = AddProp(Chunk, *T(TEXT("lantern")), At(100.0f, 370.0f), 0.0f, 1.1f, &Iron, 0.0f))
		{
			AddLight(Chunk, Lantern->Bounds.Origin + FVector(0.0f, 0.0f, 40.0f));
		}
		break;
	}
	case EForestPlace::Cairn:
	{
		// Flat stones piled up, smaller and smaller, and a few around.
		const TCHAR* Flats[] = {TEXT("rock_smallFlatA"), TEXT("rock_smallFlatB"), TEXT("rock_smallFlatC")};
		float Top = HeightAt(C.X, C.Y);
		float Scale = 9.0f;
		for (int32 Layer = 0; Layer < 7; ++Layer)
		{
			UStaticMeshComponent* Stone = AddProp(Chunk, *K(Flats[Layer % 3]), FVector(C.X, C.Y, Top), Random.FRand() * 360.0f, Scale, nullptr, Layer == 0 ? 6.0f : 3.0f);
			if (!Stone)
			{
				break;
			}
			Top = Stone->Bounds.Origin.Z + Stone->Bounds.BoxExtent.Z;
			Scale *= 0.84f;
		}
		for (int32 Index = 0; Index < 6; ++Index)
		{
			AddProp(Chunk, *K(TEXT("rock_smallC")), At(30.0f + Index * 55.0f, Random.FRandRange(400.0f, 500.0f)), Random.FRand() * 360.0f, 2.4f, nullptr, 3.0f);
		}
		break;
	}
	case EForestPlace::Cottage:
	{
		AddCottage(Chunk, C, Place.Yaw, Random.RandRange(2, 3), Random);
		break;
	}
	case EForestPlace::Hamlet:
	{
		// An old fountain on a little square of flagstones, dry and mossy, three houses turned towards it.
		const FTransform Fountain(FRotator(0.0f, Place.Yaw, 0.0f), FVector(C.X, C.Y, HeightAt(C.X, C.Y) - 4.0f), FVector(3.0f));
		AddKitPiece(Chunk, TEXT("../fountain-center"), Fountain);
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			const FRotator Turn(0.0f, Place.Yaw + Corner * 90.0f, 0.0f);
			const FVector P = C + Turn.RotateVector(FVector(300.0f, 300.0f, 0.0f));
			AddKitPiece(Chunk, TEXT("../fountain-corner-inner-square"), FTransform(Turn, FVector(P.X, P.Y, HeightAt(P.X, P.Y) - 4.0f), FVector(3.0f)));
		}
		AddBlocker(Chunk, Fountain, FVector(0.0f, 0.0f, 40.0f), FVector(140.0f, 140.0f, 40.0f));
		for (int32 Index = 0; Index < 10; ++Index)
		{
			AddProp(Chunk, *K(TEXT("stone_smallFlatB")), At(Random.FRand() * 360.0f, Random.FRandRange(480.0f, 700.0f)), Random.FRand() * 360.0f, Random.FRandRange(2.6f, 3.4f), nullptr, 4.0f);
		}
		// The houses around it, their long side to the square.
		const float Start = Random.FRand() * 40.0f;
		for (int32 House = 0; House < 3; ++House)
		{
			const float Angle = Start + 60.0f + House * 120.0f + Random.FRandRange(-15.0f, 15.0f);
			const FVector Spot = At(Angle, Random.FRandRange(1050.0f, 1250.0f));
			AddCottage(Chunk, Spot, Place.Yaw + Angle + 90.0f, House == 0 ? 3 : 2, Random);
		}
		// A lantern that someone still lights: the one warm thing left.
		if (UStaticMeshComponent* Lantern = AddProp(Chunk, *T(TEXT("lantern")), At(Start, 520.0f), 0.0f, 1.3f, &Iron, 0.0f))
		{
			AddLight(Chunk, Lantern->Bounds.Origin + FVector(0.0f, 0.0f, 40.0f));
		}
		break;
	}
	default:
		break;
	}
}

UStaticMeshComponent* AForestEndlessWorld::AddKitPiece(FChunk& Chunk, const TCHAR* Name, const FTransform& Where)
{
	// "../name": a piece of the town kit, one folder up.
	FString Short(Name);
	const bool bTown = Short.RemoveFromStart(TEXT("../"));
	const FString Path = FString::Printf(TEXT("%s%s"), bTown ? Town : HouseKit, *Short);
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s.%s"), *Path, *Short));
	if (!Mesh)
	{
		UE_LOG(LogForestGame, Warning, TEXT("Endless world: no house piece %s"), *Path);
		return nullptr;
	}
	KeepAlive.Add(Mesh);
	UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(this);
	Piece->SetStaticMesh(Mesh);
	Piece->SetupAttachment(RootComponent);
	Piece->SetMobility(EComponentMobility::Movable);
	Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Piece->SetWorldTransform(Where);
	// The house kit's colours, curved with the round world (the town pieces share its atlas).
	if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, HouseKitMaterialPath))
	{
		for (int32 Slot = 0; Slot < Mesh->GetStaticMaterials().Num(); ++Slot)
		{
			Piece->SetMaterial(Slot, Material);
		}
	}
	Piece->RegisterComponent();
	Chunk.Props.Add(Piece);
	return Piece;
}

void AForestEndlessWorld::AddBlocker(FChunk& Chunk, const FTransform& Where, const FVector& Center, const FVector& Extent)
{
	// Center and Extent in the kit's own units (Where's scale applies to both).
	UBoxComponent* Box = NewObject<UBoxComponent>(this);
	Box->SetupAttachment(RootComponent);
	Box->SetMobility(EComponentMobility::Movable);
	Box->SetBoxExtent(Extent * Where.GetScale3D());
	Box->SetCollisionProfileName(TEXT("BlockAll"));
	Box->SetWorldLocationAndRotation(Where.TransformPosition(Center), Where.GetRotation());
	Box->RegisterComponent();
	Chunk.Props.Add(Box);
}

void AForestEndlessWorld::AddCottage(FChunk& Chunk, const FVector& Center, float Yaw, int32 Length, FRandomStream& Random)
{
	constexpr float Cell = 300.0f;
	const FRotator Turn(0.0f, Yaw, 0.0f);
	auto CellSpot = [&](int32 Index) { return Center + Turn.RotateVector(FVector((Index - (Length - 1) * 0.5f) * Cell, 0.0f, 0.0f)); };

	// The floor sits just above the highest ground under the house; a stone base fills in below it.
	float Highest = -BIG_NUMBER;
	float Lowest = BIG_NUMBER;
	for (int32 Index = 0; Index < Length; ++Index)
	{
		for (const FVector2D& Corner : {FVector2D(-1, -1), FVector2D(1, -1), FVector2D(1, 1), FVector2D(-1, 1), FVector2D(0, 0)})
		{
			const FVector P = CellSpot(Index) + Turn.RotateVector(FVector(Corner.X, Corner.Y, 0.0f) * Cell * 0.5f);
			const float H = HeightAt(P.X, P.Y);
			Highest = FMath::Max(Highest, H);
			Lowest = FMath::Min(Lowest, H);
		}
	}
	const float FloorZ = Highest + 20.0f;
	const float Depth = FloorZ - Lowest + 40.0f;

	// Which cell lost its roof (a long house often keeps half of it), where the door is.
	const int32 FallenRoof = Random.FRand() < 0.7f ? Random.RandRange(0, Length - 1) : -1;
	const int32 DoorCell = Random.RandRange(0, Length - 1);
	const int32 DoorSide = Random.FRand() < 0.5f ? 1 : 3;
	for (int32 Index = 0; Index < Length; ++Index)
	{
		const FVector Spot = CellSpot(Index);
		const FTransform Base(Turn, FVector(Spot.X, Spot.Y, FloorZ), FVector(3.0f));
		// Stone base (kit block: 1 m cube, its bottom at its pivot) and the plank floor on it.
		AddKitPiece(Chunk, TEXT("wall-block"), FTransform(Turn, FVector(Spot.X, Spot.Y, FloorZ - 18.0f - Depth), FVector(2.94f, 2.94f, Depth / 100.0f)));
		AddKitPiece(Chunk, TEXT("planks"), FTransform(Turn, FVector(Spot.X, Spot.Y, FloorZ - 18.0f), FVector(3.0f)));
		AddBlocker(Chunk, Base, FVector(0.0f, 0.0f, -(Depth + 18.0f) / 6.0f), FVector(50.0f, 50.0f, (Depth + 18.0f) / 6.0f));
		if (Index == FallenRoof)
		{
			// The roof lies in pieces on the floor, a bush grows through.
			const FVector Fallen = Spot + Turn.RotateVector(FVector(Random.FRandRange(-40.0f, 40.0f), Random.FRandRange(-60.0f, 60.0f), 0.0f));
			AddKitPiece(Chunk, TEXT("planks"), FTransform(FRotator(Random.FRandRange(14.0f, 24.0f), Yaw + Random.FRandRange(-25.0f, 25.0f), 8.0f), FVector(Fallen.X, Fallen.Y, FloorZ + 30.0f), FVector(2.4f)));
			AddProp(Chunk, *FString::Printf(TEXT("%splant_bushLarge.plant_bushLarge"), Kenney), FVector(Spot.X, Spot.Y, FloorZ), Random.FRand() * 360.0f, Random.FRandRange(2.6f, 3.4f), nullptr, 0.0f);
		}
		else
		{
			AddKitPiece(Chunk, TEXT("roof-gable"), FTransform(Turn, FVector(Spot.X, Spot.Y, FloorZ + 300.0f), FVector(3.0f)));
		}
		// The walls of this cell: the two long sides, and the gable ends at the first and last cells.
		for (int32 Side = 0; Side < 4; ++Side)
		{
			if ((Side == 0 && Index != Length - 1) || (Side == 2 && Index != 0))
			{
				continue;
			}
			// Kit walls stand on their cell's +X edge: turning them by a quarter puts them on the next side.
			const FTransform Wall(FRotator(0.0f, Yaw + Side * 90.0f, 0.0f), Base.GetLocation(), FVector(3.0f));
			const float Roll = Random.FRand();
			if (Index == DoorCell && Side == DoorSide)
			{
				AddKitPiece(Chunk, TEXT("wall-wood-doorway-square"), Wall);
				AddBlocker(Chunk, Wall, FVector(45.0f, 37.0f, 50.0f), FVector(5.0f, 13.0f, 50.0f));
				AddBlocker(Chunk, Wall, FVector(45.0f, -37.0f, 50.0f), FVector(5.0f, 13.0f, 50.0f));
			}
			else if (Roll < 0.15f)
			{
				// Gone: its planks lie in the grass where it fell.
				const FVector Out = Wall.GetLocation() + Wall.GetRotation().RotateVector(FVector(230.0f, 0.0f, 0.0f));
				AddKitPiece(Chunk, TEXT("planks"), FTransform(FRotator(4.0f, Yaw + Side * 90.0f + Random.FRandRange(-30.0f, 30.0f), 0.0f), FVector(Out.X, Out.Y, HeightAt(Out.X, Out.Y) + 2.0f), FVector(2.2f, 1.2f, 3.0f)));
			}
			else if (Roll < 0.4f)
			{
				AddKitPiece(Chunk, TEXT("wall-wood-half"), Wall);
				AddBlocker(Chunk, Wall, FVector(45.0f, 0.0f, 25.0f), FVector(5.0f, 50.0f, 25.0f));
			}
			else
			{
				AddKitPiece(Chunk, Roll < 0.7f ? TEXT("wall-wood-window-shutters") : TEXT("wall-wood"), Wall);
				AddBlocker(Chunk, Wall, FVector(45.0f, 0.0f, 50.0f), FVector(5.0f, 50.0f, 50.0f));
			}
		}
	}

	// The yard gone wild: a broken fence on the door's side, bushes against the walls, old firewood, a cold lantern.
	const float HalfLength = Length * Cell * 0.5f;
	auto Around = [&](float X, float Y)
	{
		const FVector P = Center + Turn.RotateVector(FVector(X, Y, 0.0f));
		return FVector(P.X, P.Y, HeightAt(P.X, P.Y));
	};
	const float Front = DoorSide == 1 ? 1.0f : -1.0f;
	for (int32 Post = -Length - 1; Post <= Length + 1; ++Post)
	{
		if (Random.FRand() < 0.35f)
		{
			continue;	// fallen
		}
		// Fence pieces stand on their +X edge too: a quarter turn lines them up along the house.
		const FRotator Along(0.0f, Yaw + (Front > 0.0f ? 90.0f : -90.0f), Random.FRand() < 0.3f ? Random.FRandRange(-16.0f, 16.0f) : 0.0f);
		const FVector P = Around(Post * 160.0f, Front * 560.0f) - FRotator(0.0f, Along.Yaw, 0.0f).RotateVector(FVector(46.0f * 1.6f, 0.0f, 0.0f));
		AddKitPiece(Chunk, TEXT("../fence-gate"), FTransform(Along, FVector(P.X, P.Y, P.Z - 6.0f), FVector(1.6f)));
	}
	const TCHAR* Bushes[] = {TEXT("plant_bushLarge"), TEXT("plant_bushDetailed"), TEXT("plant_bush"), TEXT("plant_flatTall")};
	for (int32 Index = 0; Index < 6; ++Index)
	{
		const float Side = Random.FRand() < 0.5f ? 1.0f : -1.0f;
		AddProp(Chunk, *FString::Printf(TEXT("%s%s.%s"), Kenney, Bushes[Index % 4], Bushes[Index % 4]), Around(Random.FRandRange(-HalfLength - 80.0f, HalfLength + 80.0f), Side * Random.FRandRange(190.0f, 260.0f)), Random.FRand() * 360.0f, Random.FRandRange(2.2f, 3.2f), nullptr, 0.0f);
	}
	AddProp(Chunk, *FString::Printf(TEXT("%slog_stack.log_stack"), Kenney), Around(HalfLength + 130.0f, -Front * 80.0f), Yaw + 90.0f, 3.0f, nullptr, 4.0f);
	const FLinearColor Iron(0.12f, 0.1f, 0.09f);
	AddProp(Chunk, *FString::Printf(TEXT("%slantern.lantern"), Town), Around(-HalfLength - 90.0f, Front * 200.0f), Yaw, 1.1f, &Iron, 0.0f);
	for (int32 Index = 0; Index < 3; ++Index)
	{
		AddProp(Chunk, *FString::Printf(TEXT("%sstone_smallA.stone_smallA"), Kenney), Around(Random.FRandRange(-HalfLength - 200.0f, HalfLength + 200.0f), -Front * Random.FRandRange(260.0f, 420.0f)), Random.FRand() * 360.0f, Random.FRandRange(1.6f, 2.4f));
	}
}

void AForestEndlessWorld::VisitPlaces()
{
	UForestLife* Life = UForestLife::Get(this);
	UForestJournal* Journal = UForestJournal::Get(this);
	AForestGameManager* Manager = AForestGameManager::Get(this);
	const FVector Player = PlayerSpot();
	const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	const bool bAwake = Controller && !Controller->IsMoveInputIgnored();
	for (TPair<FIntPoint, FChunk>& Pair : Chunks)
	{
		FChunk& Chunk = Pair.Value;
		const FPlace& Place = Chunk.Place;
		if (Place.Kind == EForestPlace::None)
		{
			continue;
		}
		// Its chest, once the saved chests are back (a place found before keeps its own, opened or not).
		if (!Chunk.bChestReady && Life && Life->HasStarted())
		{
			Chunk.bChestReady = true;
			if (!Life->HasChestNear(Place.ChestSpot, 400.0f))
			{
				const bool bStar = Place.Kind == EForestPlace::StoneCircle || Place.Kind == EForestPlace::AncientTree;
				Life->SpawnChestAt(Place.ChestSpot, bStar, Place.Yaw + 90.0f);
			}
		}
		if (bAwake && Journal && FVector::Dist2D(Player, Place.Center) < Place.Radius + 1200.0f && Journal->NotePlace(PlaceKey(Place), PlaceName(Place.Kind).ToLower()))
		{
			if (Manager)
			{
				Manager->ShowMessage(FText::FromString(FOREST_PRINTF(TEXT("You found: %s. A chest is hidden here."), TEXT("Tu as trouvé : %s. Un coffre est caché ici."), *PlaceName(Place.Kind))), 5.0f);
			}
			if (Life)
			{
				Life->Log(FOREST_PRINTF(TEXT("Found a place: %s."), TEXT("Trouvé un lieu : %s."), *PlaceName(Place.Kind)));
			}
		}
	}
}

void AForestEndlessWorld::GoToNearestPlace(EForestPlace Only)
{
	ACharacter* Player = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Player)
	{
		return;
	}
	const FVector From = Player->GetActorLocation();
	const UForestJournal* Journal = UForestJournal::Get(this);
	const FIntPoint Here(FMath::FloorToInt(From.X / SiteSize), FMath::FloorToInt(From.Y / SiteSize));
	FPlace Best;
	float BestDistance = BIG_NUMBER;
	for (int32 DY = -4; DY <= 4; ++DY)
	{
		for (int32 DX = -4; DX <= 4; ++DX)
		{
			FPlace Place;
			if (PlaceInSite(Here + FIntPoint(DX, DY), Place) && !(Journal && Journal->KnowsPlace(PlaceKey(Place)))
				&& (Only == EForestPlace::None || Place.Kind == Only || (Only == EForestPlace::Cottage && Place.Kind == EForestPlace::Hamlet)))
			{
				const float Distance = FVector::Dist2D(From, Place.Center);
				if (Distance < BestDistance)
				{
					BestDistance = Distance;
					Best = Place;
				}
			}
		}
	}
	if (Best.Kind == EForestPlace::None)
	{
		return;
	}
	// A little way off, looking at it.
	const FVector Dir = FRotator(0.0f, Best.Yaw + 200.0f, 0.0f).Vector();
	FVector Spot = Best.Center + Dir * (Best.Radius + 1400.0f);
	Spot.Z = HeightAt(Spot.X, Spot.Y) + 150.0f;
	PrepareAround(Spot);
	Player->TeleportTo(Spot, (Best.Center - Spot).Rotation());
	if (APlayerController* Controller = Cast<APlayerController>(Player->GetController()))
	{
		Controller->SetControlRotation(FRotator(-12.0f, (Best.Center - Spot).Rotation().Yaw, 0.0f));
	}
	UE_LOG(LogForestGame, Display, TEXT("Endless world: %s at %.0f m, %.0f m (%.0f m away)."), *PlaceName(Best.Kind), Best.Center.X / 100.0f, Best.Center.Y / 100.0f, BestDistance / 100.0f);
}

// --- What was gathered -------------------------------------------------------------------------

double AForestEndlessWorld::Now() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() : 0.0;
}

void AForestEndlessWorld::RememberGathered(const FIntPoint& Key, const FChunk& Chunk)
{
	TMap<int32, double>& Picked = Gathered.FindOrAdd(Key);
	const double Time = Now();
	for (int32 Index = 0; Index < Chunk.Pickups.Num(); ++Index)
	{
		const AForestPickup* Pickup = Cast<AForestPickup>(Chunk.Pickups[Index].Get());
		if (!Pickup)
		{
			continue;	// never made (gone for good), or already being taken away
		}
		if (Pickup->IsCollected())
		{
			Picked.Add(Index, Time + Pickup->GetRegrowLeft());
		}
		else
		{
			Picked.Remove(Index);
		}
	}
	if (Picked.IsEmpty())
	{
		Gathered.Remove(Key);
	}
}

void AForestEndlessWorld::WatchPickups()
{
	const FVector Player = PlayerSpot();
	for (const TPair<FIntPoint, FChunk>& Pair : Chunks)
	{
		RememberGathered(Pair.Key, Pair.Value);
		// Far pickups (out of reach, too far to see them turn) think twice a second instead of every frame.
		for (const TWeakObjectPtr<AActor>& Each : Pair.Value.Pickups)
		{
			if (AActor* Pickup = Each.Get())
			{
				Pickup->SetActorTickInterval(FVector::Dist2D(Pickup->GetActorLocation(), Player) < 5000.0f ? 0.0f : 0.5f);
			}
		}
	}
}

FString AForestEndlessWorld::GatheredSlot() const
{
	return ForestSaves::Name(FString::Printf(TEXT("ForestEndless_%s_%d"), *UGameplayStatics::GetCurrentLevelName(this, true), Seed));
}

void AForestEndlessWorld::LoadGathered()
{
	Gathered.Reset();
	const UForestEndlessSave* Save = UGameplayStatics::DoesSaveGameExist(GatheredSlot(), 0)
		? Cast<UForestEndlessSave>(UGameplayStatics::LoadGameFromSlot(GatheredSlot(), 0)) : nullptr;
	if (!Save)
	{
		return;
	}
	const double Time = Now();
	for (int32 Index = 0; Index < Save->Squares.Num() && Index < Save->Indices.Num() && Index < Save->Left.Num(); ++Index)
	{
		Gathered.FindOrAdd(Save->Squares[Index]).Add(Save->Indices[Index], Save->Left[Index] < 0.0f ? Forever : Time + Save->Left[Index]);
	}
}

void AForestEndlessWorld::SaveGathered() const
{
	UForestEndlessSave* Save = Cast<UForestEndlessSave>(UGameplayStatics::CreateSaveGameObject(UForestEndlessSave::StaticClass()));
	if (!Save)
	{
		return;
	}
	const double Time = Now();
	for (const TPair<FIntPoint, TMap<int32, double>>& Square : Gathered)
	{
		for (const TPair<int32, double>& Pickup : Square.Value)
		{
			if (Pickup.Value <= Time)
			{
				continue;	// grown back already
			}
			Save->Squares.Add(Square.Key);
			Save->Indices.Add(Pickup.Key);
			Save->Left.Add(Pickup.Value >= Forever ? -1.0f : (float)(Pickup.Value - Time));
		}
	}
	UGameplayStatics::SaveGameToSlot(Save, GatheredSlot(), 0);
}

// --- Wonders in the squares ---------------------------------------------------------------

void AForestEndlessWorld::BuildWonders(const FIntPoint& Key, FChunk& Chunk, UProceduralMeshComponent* Ground)
{
	using ForestWonders::EKind;
	constexpr int32 KindCount = (int32)EKind::Count;
	constexpr int32 Segments = 28;
	TArray<FVector> Vertices[KindCount];
	TArray<int32> Faces[KindCount];
	TArray<FVector> Normals[KindCount];
	TArray<FVector2D> UVs[KindCount];
	const FVector2D Min(Key.X * ChunkSize, Key.Y * ChunkSize);
	const FVector2D Max = Min + FVector2D(ChunkSize, ChunkSize);
	const float Cell = ForestWonders::CellSize;
	for (int32 CY = FMath::FloorToInt(Min.Y / Cell); CY <= FMath::FloorToInt(Max.Y / Cell); ++CY)
	{
		for (int32 CX = FMath::FloorToInt(Min.X / Cell); CX <= FMath::FloorToInt(Max.X / Cell); ++CX)
		{
			const ForestWonders::FWonder Wonder = WonderOfCell(CX, CY);
			// Each wonder is built by the square holding its middle.
			if (!Wonder.bValid || Wonder.Center.X < Min.X || Wonder.Center.X >= Max.X || Wonder.Center.Y < Min.Y || Wonder.Center.Y >= Max.Y)
			{
				continue;
			}
			const int32 K = (int32)Wonder.Kind;
			const FVector Middle(Wonder.Center.X, Wonder.Center.Y, Wonder.Surface);

			// The water: a fan reaching a little under the banks (UV: 0.5, 0.5 in the middle, the edge on a circle).
			const int32 First = Vertices[K].Num();
			Vertices[K].Add(Middle - GetActorLocation());
			UVs[K].Add(FVector2D(0.5f, 0.5f));
			for (int32 Step = 0; Step < Segments; ++Step)
			{
				const float Angle = Step * 2.0f * PI / Segments;
				const FVector2D Dir(FMath::Cos(Angle), FMath::Sin(Angle));
				const FVector2D Edge = Wonder.Center + Dir * Wonder.Radius;
				const float Reach = Wonder.Radius * ForestWonders::ShoreScale(Wonder, Edge.X, Edge.Y) + 120.0f;
				Vertices[K].Add(FVector(Wonder.Center + Dir * Reach, Wonder.Surface) - GetActorLocation());
				UVs[K].Add(FVector2D(0.5f, 0.5f) + Dir * 0.5f);
			}
			for (int32 Step = 0; Step < Segments; ++Step)
			{
				Faces[K].Append({First, First + 1 + (Step + 1) % Segments, First + 1 + Step});
			}
			Normals[K].Init(FVector::UpVector, Vertices[K].Num());

			// Its light, brightened at night by UpdateWonders.
			UPointLightComponent* Light = NewObject<UPointLightComponent>(this);
			Light->SetupAttachment(RootComponent);
			Light->SetMobility(EComponentMobility::Movable);
			Light->SetWorldLocation(Middle + FVector(0.0f, 0.0f, 160.0f));
			Light->SetAttenuationRadius(Wonder.Radius * 2.5f + 700.0f);
			Light->SetLightColor(ForestWonders::LightColor(Wonder.Kind));
			Light->SetIntensity(0.0f);
			Light->SetCastShadows(false);
			Light->RegisterComponent();
			Chunk.Props.Add(Light);
			const float Brightest = Wonder.Kind == EKind::GlowPool ? 14000.0f : Wonder.Kind == EKind::AcidLake ? 6000.0f : 2500.0f;
			WonderLights.Add(TPair<TWeakObjectPtr<UPointLightComponent>, float>(Light, Brightest));

			// Steam: thick columns over a hot spring and from the vents around it, a thin acrid haze over an acid lake.
			if (!SteamMesh || Wonder.Kind == EKind::GlowPool)
			{
				continue;
			}
			FRandomStream Random((int32)Wonder.Hash);
			auto AddSteam = [&](const FVector& Where, float Scale, float Strength, const FLinearColor& Tint)
			{
				UStaticMeshComponent* Steam = NewObject<UStaticMeshComponent>(this);
				Steam->SetupAttachment(RootComponent);
				Steam->SetStaticMesh(SteamMesh);
				Steam->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Steam->SetCastShadow(false);
				Steam->SetCanEverAffectNavigation(false);
				// The puffs are moved by their material, up to 12 m above the mesh.
				Steam->SetBoundsScale(8.0f);
				Steam->SetWorldLocation(Where);
				Steam->SetWorldScale3D(FVector(Scale));
				Steam->RegisterComponent();
				if (UMaterialInstanceDynamic* Look = Steam->CreateDynamicMaterialInstance(0))
				{
					Look->SetScalarParameterValue(TEXT("Strength"), Strength);
					Look->SetScalarParameterValue(TEXT("Phase"), Random.FRand());
					Look->SetVectorParameterValue(TEXT("Tint"), Tint);
				}
				Chunk.Props.Add(Steam);
			};
			if (Wonder.Kind == EKind::HotSpring)
			{
				const FLinearColor White(1.0f, 0.97f, 0.94f);
				AddSteam(Middle, 1.3f, 1.0f, White);
				const int32 Vents = Random.RandRange(2, 4);
				for (int32 Vent = 0; Vent < Vents; ++Vent)
				{
					const float Angle = Random.FRand() * 2.0f * PI;
					const FVector2D Spot = Wonder.Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * (Wonder.Radius + Random.FRandRange(250.0f, 700.0f));
					const FVector Ground3(Spot.X, Spot.Y, HeightAt(Spot.X, Spot.Y));
					AddSteam(Ground3, Random.FRandRange(0.6f, 1.0f), Random.FRandRange(0.6f, 1.0f), White);
					// A ring of pale stones around the vent's mouth.
					AddProp(Chunk, TEXT("/Game/WorldBuilder/Imported/Kenney/rock_smallFlatA.rock_smallFlatA"), Ground3, Random.FRand() * 360.0f, 2.2f, nullptr, 12.0f);
				}
			}
			else
			{
				const FLinearColor Acrid(0.8f, 1.0f, 0.55f);
				for (int32 Puff = 0; Puff < 2; ++Puff)
				{
					const float Angle = Random.FRand() * 2.0f * PI;
					const FVector2D Spot = Wonder.Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Wonder.Radius * Random.FRandRange(0.0f, 0.5f);
					AddSteam(FVector(Spot.X, Spot.Y, Wonder.Surface), Random.FRandRange(1.0f, 1.5f), 0.45f, Acrid);
				}
			}
		}
	}
	TArray<FLinearColor> NoColors;
	TArray<FProcMeshTangent> NoTangents;
	for (int32 K = 0; K < KindCount; ++K)
	{
		if (Vertices[K].IsEmpty())
		{
			continue;
		}
		Ground->CreateMeshSection_LinearColor(3 + K, Vertices[K], Faces[K], Normals[K], UVs[K], NoColors, NoTangents, false);
		if (WonderMaterials.IsValidIndex(K) && WonderMaterials[K])
		{
			Ground->SetMaterial(3 + K, WonderMaterials[K]);
		}
	}
}

void AForestEndlessWorld::UpdateWonders(float DeltaSeconds)
{
	using ForestWonders::EKind;
	WonderTimer -= DeltaSeconds;
	if (WonderTimer > 0.0f)
	{
		return;
	}
	const float Step = 0.25f;
	WonderTimer = Step;

	// Their lights glow faintly by day, fully at night.
	const float Night = WeatherCollection ? UKismetMaterialLibrary::GetScalarParameterValue(this, WeatherCollection, TEXT("Night")) : 0.0f;
	for (int32 Index = WonderLights.Num() - 1; Index >= 0; --Index)
	{
		UPointLightComponent* Light = WonderLights[Index].Key.Get();
		if (!Light)
		{
			WonderLights.RemoveAtSwap(Index);
			continue;
		}
		Light->SetIntensity(WonderLights[Index].Value * (0.1f + 0.9f * Night));
	}

	ACharacter* Player = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Player)
	{
		return;
	}
	const FVector Where = Player->GetActorLocation();
	AForestGameManager* Manager = AForestGameManager::Get(this);
	ForestWonders::FWonder Wonder;
	// A word the first time the player comes near one.
	if (WonderAt(Where.X, Where.Y, Wonder, 1500.0f) && !WondersSeen.Contains(Wonder.Hash))
	{
		WondersSeen.Add(Wonder.Hash);
		if (Manager)
		{
			Manager->ShowMessage(FText::FromString(ForestWonders::FoundText(Wonder.Kind)), 5.0f);
		}
	}
	// In the water: its ground under the surface and the feet in it.
	const float Feet = Where.Z - Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const bool bIn = WonderAt(Where.X, Where.Y, Wonder) && HeightAt(Where.X, Where.Y) < Wonder.Surface - 10.0f && Feet < Wonder.Surface + 40.0f;
	UForestSurvival* Survival = UForestSurvival::Get(this);
	if (bIn && Wonder.Kind == EKind::AcidLake)
	{
		// Acid burns half a heart every second.
		WonderBurn += Step;
		if (WonderBurn >= 1.0f)
		{
			WonderBurn = 0.0f;
			if (Survival)
			{
				Survival->Hurt(1, nullptr, false);
			}
			if (Manager)
			{
				Manager->ShowMessage(FText::FromString(ForestLanguage::Pick(TEXT("The acid burns! Get out!"), TEXT("L'acide brûle ! Sors de là !"))), 1.2f);
			}
		}
	}
	else
	{
		// The first burn comes quickly.
		WonderBurn = 0.75f;
	}
	if (bIn && Wonder.Kind == EKind::HotSpring)
	{
		// A warm bath gives back half a heart every three seconds.
		WonderBath += Step;
		if (WonderBath >= 3.0f)
		{
			WonderBath = 0.0f;
			if (Survival)
			{
				Survival->Heal(1);
			}
		}
	}
	else
	{
		WonderBath = 0.0f;
	}
}

void AForestEndlessWorld::KeepOnIsland()
{
	ACharacter* Player = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Player)
	{
		return;
	}
	IslandWarned = FMath::Max(0.0f, IslandWarned - GetWorld()->GetDeltaSeconds());
	const FVector Where = Player->GetActorLocation();
	const float Coast = Where.Size2D() + 5000.0f * Noise(Where.X, Where.Y, 18000.0f, 41);
	// Out in the lake around the island, where the water gets deep: back to the last dry spot.
	if (Coast > WorldRadius - 10000.0f && BaseHeight(Where.X, Where.Y) < WaterLevel - 120.0f)
	{
		if (!LastIslandSpot.IsZero())
		{
			Player->SetActorLocation(LastIslandSpot, false, nullptr, ETeleportType::TeleportPhysics);
			Player->GetCharacterMovement()->Velocity = FVector::ZeroVector;
		}
		if (IslandWarned <= 0.0f)
		{
			IslandWarned = 6.0f;
			if (AForestGameManager* Manager = AForestGameManager::Get(this))
			{
				Manager->ShowMessage(FText::FromString(ForestLanguage::Pick(TEXT("The water is too deep to go further: this is the edge of the island."), TEXT("L'eau est trop profonde pour aller plus loin : c'est le bord de l'île."))), 3.0f);
			}
		}
		return;
	}
	if (Player->GetCharacterMovement()->IsMovingOnGround() && HeightAt(Where.X, Where.Y) > WaterLevel - 50.0f)
	{
		LastIslandSpot = Where + FVector(0.0f, 0.0f, 20.0f);
	}
}
