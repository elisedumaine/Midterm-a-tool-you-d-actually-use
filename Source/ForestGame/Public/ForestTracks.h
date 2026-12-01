#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ForestTracks.generated.h"

class AActor;
class SWidget;
class UGameViewportClient;
class UInstancedStaticMeshComponent;

/**
 * Tracks and trails: the forest remembers who walked where.
 *
 * - Every animal leaves footprints behind it as it walks (each species its own
 *   size and colour); they fade after a few minutes.
 * - The night beasts leave claw marks that glow a dull red: in the dark they
 *   show where the creatures prowl, and at dawn the player sees how close they
 *   came to the camp.
 * - V reads the tracks at the player's feet: whose they are, how fresh, which
 *   way they go.  The trail then glows and the player can follow it to the
 *   animal (finding it the first time is noted in the journal, and pays a few
 *   fireflies).
 *
 * It lives in every game world by itself (a world subsystem); nothing is saved.
 */
UCLASS()
class FORESTGAME_API UForestTracks : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;

	static UForestTracks* Get(const UObject* WorldContext);

	/** Reads the tracks at the player's feet (as V does). */
	UFUNCTION(BlueprintCallable, Category = "Forest|Tracks")
	void ReadTracks();

	UFUNCTION(BlueprintPure, Category = "Forest|Tracks")
	int32 NumPrints() const { return Prints.Num(); }

	/** How many night creatures left claw marks within Range of a point. */
	int32 CountProwlers(const FVector& Around, float Range) const;

	// --- Read by the overlay ------------------------------------------------------
	bool ShowsHud() const { return bActive; }
	/** "Following the fox's trail: 34 m ahead of you", or empty. */
	FString TrailLine() const;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FPrint
	{
		FTransform Transform;
		float Born = 0.0f;
		/** Look: a species of the journal (0-4), another animal (5) or a claw mark (6). */
		uint8 Kind = 0;
		TWeakObjectPtr<AActor> Owner;
	};

	struct FWalker
	{
		FVector LastStep = FVector::ZeroVector;
		bool bLeft = false;
	};

	void EnsureSetup();
	void EnsureOverlay();
	void Step(AActor* Walker, uint8 Kind, float Stride, float Width);
	void Rebuild();
	void UpdateTrail(const FVector& PlayerSpot);
	void Dawn(const FVector& PlayerSpot);
	FString OwnerName(const FPrint& Print) const;
	void Say(const FString& Text, float Seconds) const;

	bool bActive = false;
	bool bDirty = false;
	bool bNight = false;
	bool bKnowsNight = false;
	float StepTimer = 0.0f;
	float RebuildTimer = 0.0f;
	float TrailTime = 0.0f;
	float TrailDistance = 0.0f;
	float DawnIn = 0.0f;
	FString TrailDirection;
	TArray<FPrint> Prints;
	TMap<TWeakObjectPtr<AActor>, FWalker> Walkers;
	TWeakObjectPtr<AActor> Followed;

	UPROPERTY(Transient) TObjectPtr<AActor> Holder;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Meshes;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Glowing;

	TSharedPtr<SWidget> Overlay;
	TWeakObjectPtr<UGameViewportClient> Viewport;
};
