#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/SaveGame.h"
#include "ForestWonders.h"
#include "ForestEndlessWorld.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UMaterialInterface;
class UPointLightComponent;
class UMaterialParameterCollection;
class UProceduralMeshComponent;
class USceneComponent;
class UStaticMesh;

/** The kinds of land the endless forest is made of. */
UENUM(BlueprintType)
enum class EForestRegion : uint8
{
	Forest,		// dense green woods
	Autumn,		// red and gold trees, mushrooms
	Meadow,		// open grass and flowers, a lone tree here and there
	Pines,		// dark pine forest on cool ground
	Highlands,	// rocky heights, small pines, snow on the tops
	Shore,		// sand and pebbles around the lakes
	Count
};

/** The special places of the endless world: each hides a chest. */
UENUM(BlueprintType)
enum class EForestPlace : uint8
{
	Ruins,			// old stone walls, a lantern still burning
	StoneCircle,	// standing stones around an altar
	AncientTree,	// a giant tree ringed with mushrooms
	OldCamp,		// a fire ring, logs to sit on, a lantern
	Cairn,			// a pile of flat stones on the heights
	Cottage,		// an abandoned house, its roof fallen in, its yard overgrown
	Hamlet,			// three abandoned houses around an old fountain
	None
};

/** What the endless world remembers between two Play sessions: the pickups gathered, not grown back yet. */
UCLASS()
class FORESTGAME_API UForestEndlessSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() TArray<FIntPoint> Squares;
	UPROPERTY() TArray<int32> Indices;
	/** Seconds before it grows back (-1: never). */
	UPROPERTY() TArray<float> Left;
};

/**
 * An endless world, made while the player walks (no World Builder needed).
 *
 * The land is cut into squares (chunks, 64 m).  Around the player, each square is
 * built from a seed: its ground (faceted, coloured by region, with collision), the
 * water of its lakes, and its trees, rocks, bushes, grass and flowers.  Squares
 * far behind are dropped and made again, the same, when the player comes back.
 *
 * Regions come from slow noises over the world: warm or cool, wet or dry, high or
 * low.  They blend into each other: a forest thins into a meadow, pines climb
 * into rocky highlands with snow on top, lakes fill the lowest land.
 *
 * Special places are scattered through the world (about one every 250 m):
 * ruins, stone circles, ancient trees, old camps, cairns.  Each hides a
 * chest; finding one writes it in the journal (page 5, with its way).
 *
 * What was gathered stays gathered until it grows back, even when its square
 * is dropped and made again, and between two sessions.
 *
 * Life follows the player too: each square has its wood piles, stones, berry
 * bushes and mushrooms to gather; wild animals of the region roam around the
 * player (those left far behind start a new life ahead); the birds and the
 * forest's sounds stay with the player.
 *
 * The actor carries the tag IWB_Terrain so the rest of the game (the wake-up, the
 * night creatures, the animals) treats its ground like the World Builder's.
 *
 * Console: Forest.Seed 1234 (another world, next Play), Forest.WhereAmI,
 * Forest.GoToPlace (to the nearest special place not found yet).
 */
UCLASS()
class FORESTGAME_API AForestEndlessWorld : public AActor
{
	GENERATED_BODY()
	/** The journeys (ForestSaves) ask it to write its save file now. */
	friend struct FForestSaveFlush;

public:
	AForestEndlessWorld();

	virtual void Tick(float DeltaSeconds) override;

	static AForestEndlessWorld* Get(const UObject* WorldContext);

	/** Ground height (cm) at a point, exactly on the faceted surface. */
	float HeightAt(float X, float Y) const;
	EForestRegion RegionAt(float X, float Y) const;
	static FString RegionName(EForestRegion Region);
	bool IsUnderWater(float X, float Y) const { return HeightAt(X, Y) < WaterAt(X, Y); }
	/** The water's surface (cm) at a point (below the ground where there is no lake). */
	float WaterHeightAt(float X, float Y) const { return WaterAt(X, Y); }

	/** Where the journey began (the first dry spot near the middle of the world). */
	FVector GetStartSpot() const { return StartSpot; }
	/** Makes the land around a point now, with its collision (before a teleport). */
	void PrepareAround(const FVector& Spot);

	static FString PlaceName(EForestPlace Place);
	/** The journal's key of a special place back into its name and where it is. */
	bool ReadPlaceKey(const FString& Key, FString& OutName, FVector& OutWhere) const;
	/** "340 m north-east" from a point to another. */
	static FString WayTo(const FVector& From, const FVector& To);
	/** Rivers, paths and heights around the player in the log; GoTo 1: to the nearest river's bank. */
	void Survey(int32 GoTo);
	/** Moves the player near the closest special place not found yet (tests, presentation). */
	/** Only = None: any kind of place; else the nearest of that kind (a hamlet counts as a house). */
	void GoToNearestPlace(EForestPlace Only = EForestPlace::None);

	/** The world's seed (the same seed always makes the same world). */
	UPROPERTY(EditAnywhere, Category = "Endless World")
	int32 Seed = 1847;

	/** Squares built around the player, in each direction. */
	UPROPERTY(EditAnywhere, Category = "Endless World")
	int32 LoadRadius = 4;

	UPROPERTY(EditAnywhere, Category = "Endless World")
	float WaterLevel = 0.0f;

	/** The world is an island this wide (radius, cm): past it the land sinks into a lake the player cannot cross. */
	UPROPERTY(EditAnywhere, Category = "Endless World")
	float WorldRadius = 40000.0f;

	/** The wonder whose water covers this point, or comes within Extra cm of it (glowing pool, acid lake, hot spring). */
	bool WonderAt(float X, float Y, ForestWonders::FWonder& Out, float Extra = 0.0f) const;

	static constexpr float ChunkSize = 6400.0f;
	static constexpr int32 Cells = 32;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	struct FRegionMix
	{
		float Weights[(int32)EForestRegion::Count] = {};
		EForestRegion Main = EForestRegion::Forest;
	};

	struct FPlace
	{
		EForestPlace Kind = EForestPlace::None;
		FIntPoint Site = FIntPoint::ZeroValue;
		FVector Center = FVector::ZeroVector;
		float Radius = 0.0f;
		float Yaw = 0.0f;
		FVector ChestSpot = FVector::ZeroVector;
		uint32 Hash = 0;
	};

	struct FChunk
	{
		TObjectPtr<UProceduralMeshComponent> Ground = nullptr;
		TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> Plants;
		/** What can be gathered there (wood, stones, berries, mushrooms), by their index in the square. */
		TArray<TWeakObjectPtr<AActor>> Pickups;
		/** The special place whose middle is in this square, its stones and lights. */
		FPlace Place;
		TArray<TObjectPtr<USceneComponent>> Props;
		bool bChestReady = false;
	};

	struct FPlantKind
	{
		TObjectPtr<UStaticMesh> Mesh = nullptr;
		float MinScale = 1.0f;
		float MaxScale = 1.0f;
		bool bCollides = false;
		/** Per region: how many per square. */
		float Density[(int32)EForestRegion::Count] = {};
		TArray<TObjectPtr<UMaterialInterface>> Materials;
		float SinkCm = 0.0f;
		/** Grass and flowers: they may grow inside the special places. */
		bool bLow = false;
		/** How it gathers: 0 alone, 1 groves of trees, 2 heaps of rocks, 3 forest floor (under the groves), 4 flower patches, 5 grass, 6 pebbles. */
		int32 Growth = 0;
		/** Its own noise, so each species and colour has its own patches. */
		int32 Salt = 0;
		/** A zone's own plant (ForestZones::EZone), -1 for the regions' plants. */
		int32 Zone = -1;
		/** A zone's plant: how many per square where its zone is all there is. */
		float PerSquare = 0.0f;
	};

	/** The old hedges and low stone walls along the borders of the fields (indices in Kinds). */
	int32 HedgeKind = INDEX_NONE;
	int32 WallStoneKind = INDEX_NONE;

	/** 0..1: how much a kind of growth wants this spot (woods of every size, glades, rock heaps, flower patches). */
	float GatherAt(const FPlantKind& Kind, float X, float Y) const;

	float RawHeight(float X, float Y) const;
	/** The ground before the wonders dig their basins. */
	float BaseHeight(float X, float Y) const;
	/** The ground at a point once a wonder's basin is dug there (Base: the ground before). */
	float DigWonder(float X, float Y, float Base) const;
	/** The wonder of a cell, its water level found from the ground around (cached). */
	ForestWonders::FWonder WonderOfCell(int32 CX, int32 CY) const;
	/** Its water, steam and light, in the square holding its middle. */
	void BuildWonders(const FIntPoint& Key, FChunk& Chunk, UProceduralMeshComponent* Ground);
	/** Lights brighter at night; acid burns, hot water heals; a word the first time one is seen. */
	void UpdateWonders(float DeltaSeconds);
	/** Keeps the player on the island. */
	void KeepOnIsland();
	/** The ground before the rivers dig their beds (OutRiver 0..1: how much river runs there). */
	float DryHeight(float X, float Y, float* OutRiver = nullptr) const;
	/** The hills, swells and knolls (before the valleys, lakes and rivers): warped noise at every scale. */
	float Relief(float X, float Y) const;
	/** The small ups and downs of the ground (hummocks, little dips and hollows), a metre or less: never under rivers or on paths. */
	float Micro(float X, float Y, float River) const;
	/** 0..1, 1 in the middle of a river (big rivers and little streams). */
	float RiverAt(float X, float Y) const;
	/** 0..1, 1 on the line of a little stream (its small valley is wider than the water). */
	float StreamLine(float X, float Y) const;
	/** 0..1, 1 on the line of a brook, the smallest water (a step across). */
	float BrookLine(float X, float Y) const;
	/** 0..1, 1 in the middle of a footpath. */
	float PathAt(float X, float Y) const;
	/** The water's surface there (a lake, a river), or very low where there is none. */
	float WaterAt(float X, float Y) const;
	FRegionMix MixAt(float X, float Y, float Height) const;
	FLinearColor GroundColor(float X, float Y, float Height, float Slope) const;
	float Noise(float X, float Y, float Scale, int32 Salt) const;
	float Fbm(float X, float Y, float Scale, int32 Octaves, int32 Salt) const;

	void LoadKinds();
	/** The far mountains all around, across the lake (seen from anywhere on the island, never reached). */
	void BuildHorizon();
	void AddKind(const TCHAR* Path, float MinScale, float MaxScale, bool bCollides, const TArray<float>& Density, float SinkCm = 0.0f);
	UMaterialInterface* Tinted(const FLinearColor& Color, bool bSway);
	void DressKenney(FPlantKind& Kind, const FLinearColor& Leaves);
	void Dress(UStaticMesh* Mesh, const FLinearColor& Leaves, TArray<TObjectPtr<UMaterialInterface>>& OutMaterials);

	void BuildChunk(const FIntPoint& Key, bool bUrgent = false);
	void DropChunk(const FIntPoint& Key);
	void UpdateStreaming(bool bAll);
	FVector PlayerSpot() const;
	void PlacePlayer();
	void SpawnPickups(const FIntPoint& Key, FChunk& Chunk, const TArray<FVector>& Trees);
	void UpdateAnimals();
	void FollowPlayer();
	/** A dry, gentle spot between two distances from a point (false if none was found). */
	bool FindLand(const FVector& Around, float MinDistance, float MaxDistance, FVector& OutSpot) const;

	// Special places.
	bool PlaceInSite(const FIntPoint& Site, FPlace& Out) const;
	void PlacesTouching(const FIntPoint& Key, TArray<FPlace>& Out) const;
	static FString PlaceKey(const FPlace& Place);
	void BuildPlace(FChunk& Chunk);
	/** A prop of a special place, its bottom on the ground at a spot (Paint: one colour for all its slots). */
	UStaticMeshComponent* AddProp(FChunk& Chunk, const TCHAR* Path, const FVector& Spot, float Yaw, float Scale, const FLinearColor* Paint = nullptr, float SinkCm = 8.0f);
	void AddLight(FChunk& Chunk, const FVector& Where);
	/** A piece of the house kit (1 m to a cell, scaled to 3 m), its pivot at Where: no collision of its own. */
	UStaticMeshComponent* AddKitPiece(FChunk& Chunk, const TCHAR* Name, const FTransform& Where);
	/** An invisible wall to bump into, in the frame of Where. */
	void AddBlocker(FChunk& Chunk, const FTransform& Where, const FVector& Center, const FVector& Extent);
	/** An abandoned house of Length cells along Yaw: broken walls, a roof half fallen in, its yard gone wild. */
	void AddCottage(FChunk& Chunk, const FVector& Center, float Yaw, int32 Length, FRandomStream& Random);
	void VisitPlaces();
	void CheckCamp();

	// What was gathered.
	void RememberGathered(const FIntPoint& Key, const FChunk& Chunk);
	void WatchPickups();
	void LoadGathered();
	void SaveGathered() const;
	FString GatheredSlot() const;
	double Now() const;

	TMap<FIntPoint, FChunk> Chunks;
	TArray<FPlantKind> Kinds;
	TArray<FIntPoint> Pending;
	FIntPoint LastCenter = FIntPoint(MAX_int32, MAX_int32);
	bool bPlayerPlaced = false;
	bool bCampChecked = false;
	float LifeTimer = 0.0f;
	float SaveTimer = 60.0f;
	FVector StartSpot = FVector::ZeroVector;
	/** Per square, per pickup: the world time it grows back. */
	TMap<FIntPoint, TMap<int32, double>> Gathered;
	/** Painted materials of the props, by mesh and colour. */
	TMap<FString, TArray<TObjectPtr<UMaterialInterface>>> PropPaint;
	double BuildSeconds = 0.0;
	int32 BuildCount = 0;

	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> GroundMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> WaterMaterial;
	/** The far mountains' paint: their colours lit by the sun's (unlit, so they need no light of their own out there). */
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> HorizonPaint;
	TWeakObjectPtr<class ADirectionalLight> HorizonSun;
	void UpdateHorizon();
	UPROPERTY(Transient) TArray<TObjectPtr<UObject>> KeepAlive;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> WonderMaterials;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> SteamMesh;

	mutable TMap<FIntPoint, ForestWonders::FWonder> WonderCache;
	/** The wonders' lights and their kinds, to brighten them at night. */
	TArray<TPair<TWeakObjectPtr<UPointLightComponent>, float>> WonderLights;
	/** Wonders the player has been told about (by their hash). */
	TSet<uint32> WondersSeen;
	float WonderTimer = 0.0f;
	float WonderBurn = 0.0f;
	float WonderBath = 0.0f;
	/** The last spot on the island the player stood on (they are brought back there from deep water). */
	FVector LastIslandSpot = FVector::ZeroVector;
	float IslandWarned = 0.0f;
	UPROPERTY(Transient) TObjectPtr<UMaterialParameterCollection> WeatherCollection;
};
