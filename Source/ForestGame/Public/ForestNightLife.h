#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ForestNightLife.generated.h"

class AActor;
class AForestAnimal;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;

/**
 * The glowing life of the night.  When the sun goes down the forest lights up
 * by itself:
 *
 * - Fireflies dance in swarms over the grass.  Each swarm blinks to its own
 *   rhythm, and now and then a whole swarm falls into step and flashes in
 *   waves.  In winter they turn into pale blue snow sprites.
 * - Glowing moths and butterflies (cyan, violet, pink, gold) flutter around
 *   the player and leave a trail of falling sparkles.
 * - The animals shine: a breathing rim of light runs over their bodies
 *   (brighter the more they trust you), and little wisps circle them.
 * - Luminous mushrooms and bulb flowers open at dusk, breathe softly and let
 *   spores of light rise into the air; they close again at dawn.
 *
 * Everything is drawn by three instanced meshes with M_IWB_NightGlow
 * (Content/Python/iwb_night_life.py) and lit by a few point lights given to
 * the nearest glows.  Nothing is computed in the daytime.
 *
 * Console: Forest.NightLife <hour> jumps to that hour (22 = a clear night).
 */
UCLASS()
class FORESTGAME_API UForestNightLife : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;

	static UForestNightLife* Get(const UObject* WorldContext);

	/** 0 in the day, 1 in the middle of the night (soft at dusk and dawn). */
	float GetNight() const { return Night; }

	/** How many lights are shown right now (for the console and tests). */
	FString Describe() const;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** A swarm of fireflies, a clump of mushrooms: one per grid cell, the same every night. */
	struct FSpot
	{
		FVector Centre;
		FLinearColor Colour;
		float Seed;
		int32 Count;
		bool bFlowers;
		/** Mushrooms and flowers: where each one stands (XYZ) and its size (W). */
		TArray<FVector4f> Items;
	};

	struct FMoth
	{
		FVector Position;
		FVector Target;
		FLinearColor Colour;
		float Yaw;
		float Phase;
		float Size;
		float Pause;
		float SparkleClock;
	};

	struct FSparkle
	{
		FVector Position;
		FLinearColor Colour;
		float Age = 100.0f;
		float Life = 1.0f;
	};

	struct FLightCandidate
	{
		FVector Position;
		FLinearColor Colour;
		float Strength;
		float Radius;
	};

	bool EnsureVisuals();
	float ComputeNight() const;
	float Ground(float X, float Y, bool& bWater) const;
	void RefreshSpots(TMap<FIntPoint, FSpot>& Spots, float Cell, float Radius, bool bMushrooms, const FVector& View);
	void RefreshAnimals(float Night01);

	void UpdateFireflies(const FVector& View, float Insects);
	void UpdateMoths(float DeltaSeconds, const FVector& View, float Insects);
	void UpdateSparkles(float DeltaSeconds);
	void UpdateGarden(const FVector& View);
	void UpdateAnimals(float DeltaSeconds);
	void UpdateLights(const FVector& View);

	/** One glowing ball: where, how big, its colour and how bright. */
	void Ball(int32 Index, const FVector& Where, float Size, const FLinearColor& Colour, float Bright, float Shape = 0.0f);
	void Flush();

	TWeakObjectPtr<AActor> Holder;
	TWeakObjectPtr<UInstancedStaticMeshComponent> Balls;
	TWeakObjectPtr<UInstancedStaticMeshComponent> Stems;
	TWeakObjectPtr<UInstancedStaticMeshComponent> Wings;
	TArray<TWeakObjectPtr<UPointLightComponent>> Lights;

	TArray<FTransform> BallTransforms;
	TArray<float> BallData;
	TArray<FTransform> StemTransforms;
	TArray<float> StemData;
	TArray<FTransform> WingTransforms;
	TArray<float> WingData;

	TMap<FIntPoint, FSpot> Swarms;
	TMap<FIntPoint, FSpot> Gardens;
	TArray<FMoth> Moths;
	TArray<FSparkle> Sparkles;
	int32 NextSparkle = 0;
	TArray<FLightCandidate> Candidates;

	TMap<TWeakObjectPtr<AForestAnimal>, TWeakObjectPtr<UMaterialInstanceDynamic>> Auras;
	float AnimalClock = 0.0f;
	bool bAurasOn = false;

	float Night = 0.0f;
	bool bWinter = false;
	float Time = 0.0f;
	bool bShown = false;
};
