#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/WorldSubsystem.h"
#include "ForestHouse.generated.h"

class AActor;
class APawn;
class APlayerController;
class SWidget;
class UBoxComponent;
class UGameViewportClient;
class UMaterialInstanceDynamic;
class UPrimitiveComponent;
class UStaticMeshComponent;

/** One piece of a house, between two Play sessions. */
USTRUCT()
struct FForestSavedHousePiece
{
	GENERATED_BODY()

	UPROPERTY() int32 House = 0;
	UPROPERTY() FIntVector Cell = FIntVector::ZeroValue;
	UPROPERTY() uint8 Slot = 0;
	UPROPERTY() uint8 Kind = 0;
	UPROPERTY() uint8 Dir = 0;
};

/** The houses the player built, between two Play sessions. */
UCLASS()
class FORESTGAME_API UForestHouseSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() TArray<FVector> Origins;
	UPROPERTY() TArray<FForestSavedHousePiece> Pieces;
};

/**
 * Houses built piece by piece (M), from the Kenney Fantasy Town pieces.
 *
 * - Pieces snap to a 3 m grid: a floor on a stone foundation, log walls, a wall
 *   with a door (it swings open as the player comes near), a window, a stone
 *   wall, a low wall (a railing upstairs), a gable roof, an upper floor and a
 *   staircase.  Left click places the piece the player aims at, right click
 *   takes it back (the materials come back too), R turns roofs and stairs,
 *   the wheel or 1-9 chooses the piece.
 * - Every house has its own grid, started by its first floor on the ground,
 *   so it sits flat on a slope: the foundation reaches down to the ground.
 * - Walls go on the edges of the floor the player aims at (the nearest edge),
 *   roofs and upper floors over it, so a house goes up storey by storey.
 * - A room closed by walls (doors and windows count) with a roof or a floor
 *   above every cell is a home, like a block house (UForestBlocks::IsHome):
 *   the night beasts cannot reach the player, Z sleeps, the dark does not bite.
 *   Animals hide under the roofs in the rain.
 *
 * It lives in every game world by itself and draws its own piece bar.  Saved
 * per level (ForestHouse_<level>); F9 starts over.  Console: Forest.Cabin.
 */
UCLASS()
class FORESTGAME_API UForestHouse : public UTickableWorldSubsystem
{
	GENERATED_BODY()
	/** The journeys (ForestSaves) ask it to write its save file now. */
	friend struct FForestSaveFlush;

public:
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;

	static UForestHouse* Get(const UObject* WorldContext);

	static constexpr float CellSize = 300.0f;
	static constexpr float LevelHeight = 300.0f;
	static constexpr int32 NumKinds = 9;

	/** The building mode owns the mouse and the number keys. */
	bool WantsInput() const { return bHouseMode; }

	/** Inside a closed room of one of the houses, under its roof. */
	bool IsHome(const FVector& Where) const;

	/** Dry spots under the roofs and upper floors, for the animals in the rain. */
	const TArray<FVector>& GetRoofSpots() const { return RoofSpots; }

	// --- For tests and the presentation ----------------------------------------
	UFUNCTION(BlueprintCallable, Category = "Forest|House")
	void SetHouseMode(bool bOn);

	/** A one-room cabin with a door, a window and a roof, in front of the player (free). */
	UFUNCTION(BlueprintCallable, Category = "Forest|House")
	void BuildDemoCabin();

	/** Places the chosen piece where the player aims, as a left click would. */
	UFUNCTION(BlueprintCallable, Category = "Forest|House")
	void PlaceAimed();

	UFUNCTION(BlueprintCallable, Category = "Forest|House")
	void Choose(int32 Kind) { Selected = FMath::Clamp(Kind, 0, NumKinds - 1); }

	UFUNCTION(BlueprintPure, Category = "Forest|House")
	int32 NumPieces() const;

	UFUNCTION(BlueprintPure, Category = "Forest|House")
	bool IsPlayerHome() const { return bPlayerHome; }

	// --- Read by the overlay ---------------------------------------------------
	bool ShowsHud() const;
	bool IsHouseMode() const { return bHouseMode; }
	int32 GetSelected() const { return Selected; }
	FString KindName(int32 Kind) const;
	FString KindCost(int32 Kind) const;
	bool CanAfford(int32 Kind) const;
	FString HintLine() const;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** Where a piece sits in its house: on a cell, over it, or on one of its edges. */
	enum class ESlot : uint8 { Floor, Roof, Stairs, EdgeX, EdgeY };

	struct FPiece
	{
		uint8 Kind = 0;
		uint8 Dir = 0;
		TArray<TWeakObjectPtr<UPrimitiveComponent>> Parts;
		/** The door leaf, swinging open near the player. */
		TWeakObjectPtr<USceneComponent> Leaf;
		float Open = 0.0f;
	};

	struct FPieceKey
	{
		FIntVector Cell = FIntVector::ZeroValue;
		ESlot Slot = ESlot::Floor;

		bool operator==(const FPieceKey& Other) const { return Cell == Other.Cell && Slot == Other.Slot; }
		friend uint32 GetTypeHash(const FPieceKey& Key) { return HashCombine(GetTypeHash(Key.Cell), uint32(Key.Slot)); }
	};

	struct FHouse
	{
		/** The middle of cell (0, 0) at the top of the ground floor. */
		FVector Origin = FVector::ZeroVector;
		TMap<FPieceKey, FPiece> Pieces;
	};

	/** What the player aims at, in the grid of one house (or the start of a new one). */
	struct FTarget
	{
		int32 House = INDEX_NONE;
		FVector NewOrigin = FVector::ZeroVector;
		FPieceKey Key;
		uint8 Dir = 0;
		bool bValid = false;
		FString Why;
	};

	void Start();
	void EnsureOverlay();
	void ReadKeys(APlayerController* Controller, APawn* Player);
	void UpdateAim(APlayerController* Controller, APawn* Player);
	void UpdateDoors(float DeltaSeconds, const FVector& PlayerSpot);
	bool FindTarget(APlayerController* Controller, APawn* Player, FTarget& Out, FPieceKey* OutAimedPiece, int32* OutAimedHouse) const;
	void ShowGhost(const FTarget& Target);
	void Place();
	void TakeBack();
	void AddPiece(int32 HouseIndex, const FPieceKey& Key, uint8 Kind, uint8 Dir);
	void BuildParts(int32 HouseIndex, const FPieceKey& Key, FPiece& Piece);
	void ClearParts(FPiece& Piece);
	void RebuildSpots();
	void Say(const FString& Text, float Seconds) const;

	FVector CellBase(const FHouse& House, const FIntVector& Cell) const;
	FIntVector CellAt(const FHouse& House, const FVector& Where) const;
	bool Has(const FHouse& House, const FIntVector& Cell, ESlot Slot) const { return House.Pieces.Contains(FPieceKey{Cell, Slot}); }
	/** A wall, door or window between Cell and its neighbour in direction Side (0 +X, 1 +Y, 2 -X, 3 -Y). */
	bool HasWall(const FHouse& House, const FIntVector& Cell, int32 Side) const;
	/** Something to stand on (a floor) or to stand under (a roof) at this cell's level. */
	bool IsCovered(const FHouse& House, const FIntVector& Cell) const;
	static FPieceKey EdgeKey(const FIntVector& Cell, int32 Side);
	int32 NearestHouse(const FVector& Where, float Range) const;
	float GroundZ(const FVector& Where, bool& bFound) const;

	void SaveHouses();
	void LoadHouses();
	void ResetHouses();

	bool bStarted = false;
	bool bHouseMode = false;
	bool bPlayerHome = false;
	bool bDirty = false;
	int32 Selected = 0;
	uint8 Turn = 0;
	float SaveTimer = 0.0f;
	float CheckTimer = 0.0f;
	FTarget Aim;
	bool bHasAimedPiece = false;
	int32 AimedHouse = INDEX_NONE;
	FPieceKey AimedPiece;

	TArray<FHouse> Houses;
	TArray<FVector> RoofSpots;

	UPROPERTY(Transient) TObjectPtr<AActor> Holder;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Ghost;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> GhostExtra;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GhostMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> KitMaterial;
	/** Every collision box, to know which piece the player aims at. */
	TMap<TObjectKey<UPrimitiveComponent>, TPair<int32, FPieceKey>> PartOwners;

	TSharedPtr<SWidget> Overlay;
	TWeakObjectPtr<UGameViewportClient> Viewport;
};
