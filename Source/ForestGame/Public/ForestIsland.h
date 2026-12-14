#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/WorldSubsystem.h"
#include "ForestIsland.generated.h"

class AForestBuilding;
class AForestEndlessWorld;
class APlayerController;
class SWidget;
class UGameViewportClient;
class UTexture2D;

/** What the island remembers (slot ForestIsland_<level>): the campfires already found. */
UCLASS()
class FORESTGAME_API UForestIslandSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Seed = 0;
	UPROPERTY() TArray<int32> Found;
};

/** One of the island's campfires. */
struct FForestIslandCamp
{
	FVector Where = FVector::ZeroVector;
	FString Name;
	bool bFound = false;
	TWeakObjectPtr<AForestBuilding> Fire;
	/** Everything built there: the cold ring of stones, or the fire and its lean-to. */
	TArray<TWeakObjectPtr<AActor>> Pieces;
};

/**
 * The island: its map and its campfires.
 *
 * The endless world is an island (AForestEndlessWorld::WorldRadius).  A few old
 * campfires wait in the right places around it (none at the start: the player
 * builds their own first fire there).  Each is cold
 * until the player walks up to it: then it lights up, gets its name on the map,
 * and burns for good (it never needs wood).  A lit campfire is a safe place to
 * come back to.
 *
 * Tab opens the map of the island, drawn from the land itself (hills shaded,
 * lakes, rivers, forests, heights, beaches), with the player, every campfire (cold
 * ones grey, lit ones glowing) and the special places found.  On the map, the
 * arrows choose a lit campfire and Enter walks there in a blink.
 *
 * Saved per level; F9 (a fresh camp) forgets the campfires found.
 */
UCLASS()
class FORESTGAME_API UForestIsland : public UTickableWorldSubsystem
{
	GENERATED_BODY()
	/** The journeys (ForestSaves) ask it to write its save file now. */
	friend struct FForestSaveFlush;

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;

	static UForestIsland* Get(const UObject* WorldContext);

	bool IsMapOpen() const { return bOpen; }
	/** The HUD is showing (not the title, intro or a cutscene). */
	bool ShowsHud() const;

	// --- Read by the map widget ---------------------------------------------------
	UTexture2D* GetMapTexture() const { return MapTexture; }
	/** 0..1: how much of the map is drawn yet. */
	float GetMapProgress() const;
	/** A world point on the map, 0..1 (0,0 top-left = north-west). */
	FVector2D ToMap(const FVector& Where) const;
	const TArray<FForestIslandCamp>& GetCamps() const { return Camps; }
	int32 GetChosenCamp() const { return Chosen; }
	/** Special places found (journal), with their names. */
	void GetFoundPlaces(TArray<TPair<FVector, FString>>& Out) const;
	FVector GetPlayerSpot() const;
	float GetPlayerYaw() const;
	FString GetTitle() const;
	FString GetHint() const;

	/** Console Forest.Map: opens or closes the map (tests, screenshots). */
	void ToggleMap() { bOpen = !bOpen; }

	/** Console Forest.Campfires: light them all (tests, presentation). */
	void FindAllCamps();

	static constexpr int32 MapSize = 256;

private:
	void Start(AForestEndlessWorld* Endless);
	void PlaceCamps(AForestEndlessWorld* Endless);
	void BuildCamp(FForestIslandCamp& Camp);
	void Light(FForestIslandCamp& Camp);
	void Watch(APawn* Player);
	void DrawMapRows(int32 Rows);
	void ReadKeys(APlayerController* Controller);
	void TravelTo(const FForestIslandCamp& Camp);
	void EnsureOverlay();
	FString SaveSlot() const;
	void SaveIsland() const;
	void Reset();
	void ShowToast(const FString& Text);

	bool bStarted = false;
	bool bOpen = false;
	int32 Chosen = INDEX_NONE;
	float Extent = 80000.0f;
	int32 Seed = 0;
	int32 NextRow = 0;
	float WatchTimer = 0.0f;
	TArray<FForestIslandCamp> Camps;
	TArray<FColor> Pixels;
	TArray<float> Heights;

	TWeakObjectPtr<AForestEndlessWorld> World;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> MapTexture;

	TSharedPtr<SWidget> Overlay;
	TWeakObjectPtr<UGameViewportClient> Viewport;

public:
	FString GetToast() const { return Toast; }
	float GetToastAlpha() const { return FMath::Clamp(ToastTime / 1.5f, 0.0f, 1.0f); }

private:
	FString Toast;
	float ToastTime = 0.0f;
};
