#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/WorldSubsystem.h"
#include "ForestGods.generated.h"

class AForestEndlessWorld;
class AForestPickup;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMeshComponent;
class SWidget;
class UGameViewportClient;

/** The four gods of the island. */
enum class EForestGod : uint8
{
	Forest,
	Water,
	Fire,
	Air,
	Count
};

/** What the gods remember (slot ForestGods_<level>). */
UCLASS()
class FORESTGAME_API UForestGodsSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Seed = 0;
	/** Water, Fire, Air (the Forest is the forest spirit's own life). */
	UPROPERTY() TArray<float> Moods;
	UPROPERTY() TArray<bool> Found;
};

/** A shrine: a ring of standing stones around an orb that shines as brightly as its god is happy. */
struct FForestShrine
{
	EForestGod God = EForestGod::Forest;
	FVector Where = FVector::ZeroVector;
	bool bFound = false;
	TWeakObjectPtr<AActor> Actor;
	TWeakObjectPtr<UStaticMeshComponent> Orb;
	TWeakObjectPtr<UMaterialInstanceDynamic> OrbLook;
	TWeakObjectPtr<UMaterialInstanceDynamic> BeamLook;
	TWeakObjectPtr<UPointLightComponent> Light;
};

/** A little spirit of the forest: it lives in a village by its god's shrine, or alone somewhere. */
struct FForestFolk
{
	EForestGod God = EForestGod::Forest;
	FVector Home = FVector::ZeroVector;
	FVector Spot = FVector::ZeroVector;
	FVector Goal = FVector::ZeroVector;
	float Roam = 1500.0f;
	float Wait = 0.0f;
	float Phase = 0.0f;
	float Size = 1.0f;
	float Yaw = 0.0f;
	int32 GiftDay = -1;
	bool bHermit = false;
	TWeakObjectPtr<AActor> Actor;
	TWeakObjectPtr<USceneComponent> Hat;
	TWeakObjectPtr<USceneComponent> Body;
};

/** A fire of the great blaze (the angry Fire god). */
struct FForestBlaze
{
	FVector Where = FVector::ZeroVector;
	float Age = 0.0f;
	float Life = 40.0f;
	TWeakObjectPtr<AActor> Actor;
	TWeakObjectPtr<UPointLightComponent> Light;
};

/**
 * The gods of the forest: Forest, Water, Fire and Air.  Each has a mood (0-100)
 * that the player must keep up, or it unleashes its catastrophe.
 *
 * - The Forest's mood is the forest spirit's Life of the forest (UForestSpirit).
 *   Water, Fire and Air slowly forget the player and must be visited.
 * - Each god has a shrine on the island, with a village of little spirits of its
 *   kind around it; a few spirits live alone elsewhere.  The spirits talk (and
 *   say where their shrine is), and once a day each gives some food.
 * - At a shrine, E makes an offering: the Forest loves berries and herbs, the
 *   Water river stones, the Fire wood and resin, the Air fibres and planks.  The
 *   spirits sometimes give food back.  Rain pleases the Water and cools the Fire;
 *   lit campfires please the Fire; travelling far pleases the Air.
 * - A happy god (70+) gives a gift: the Forest's spirits give twice as much food,
 *   the Water heals you slowly, the Fire sends an ember that lights the night
 *   around you, the Air makes you run faster.
 * - An abandoned god (10 or less) brings its catastrophe for a while: the forest
 *   withers (brown leaves, the fruit dries up), drought (no rain, thirst away
 *   from water), a great blaze (fires break out around you), a tempest (storm,
 *   gusts that throw you about).
 * - Everything the player can pick up nearby glimmers, food in gold.
 *
 * Console: Forest.Gods (print), Forest.God Water 5 (set a mood: 5 brings the catastrophe).
 */
UCLASS()
class FORESTGAME_API UForestGods : public UTickableWorldSubsystem
{
	GENERATED_BODY()
	/** The journeys (ForestSaves) ask it to write its save file now. */
	friend struct FForestSaveFlush;

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;

	static UForestGods* Get(const UObject* WorldContext);

	/** 0..100. */
	float GetMood(EForestGod God) const;
	void Change(EForestGod God, float Delta);
	void SetMood(EForestGod God, float Value) { Change(God, Value - GetMood(God)); }

	/** The god whose catastrophe is happening (Count: none). */
	EForestGod GetCatastrophe() const { return Raging; }
	/** The shrines (the mini-map shows the ones found). */
	const TArray<FForestShrine>& GetShrines() const { return Shrines; }

	// --- Read by other systems ------------------------------------------------------
	/** 0..1: the forest withers (leaves dull and brown, ForestSeasons). */
	float GetWither() const { return Wither; }
	/** 0..1: the land dries up (grass yellow, ForestSeasons). */
	float GetParch() const { return Parch; }
	/** Walking and running speed (the Air's gift, UForestGait). */
	float GetSpeedBoost() const { return Boost; }

	// --- Read by the HUD -----------------------------------------------------------
	bool ShowsHud() const;
	static FString GodName(EForestGod God);
	static FLinearColor GodColour(EForestGod God);
	FString MoodWord(EForestGod God) const;
	/** Where to go: the shrine of the unhappiest god. */
	FString GetHint() const;
	/** "[E] Offer resin (+8 Fire)", when near a shrine or a spirit. */
	FString GetPrompt() const { return Prompt; }
	/** The catastrophe going on, with what to do. */
	FString GetAlarm() const;

	void Describe() const;

private:
	void Start(AForestEndlessWorld* Endless);
	void PlaceShrines(AForestEndlessWorld* Endless);
	void BuildShrine(FForestShrine& Shrine, AForestEndlessWorld* Endless);
	void AddFolk(EForestGod God, const FVector& Home, float Roam, bool bHermit, FRandomStream& Random, AForestEndlessWorld* Endless);
	void UpdateMoods(float DeltaSeconds, APawn* Player);
	void UpdateFolk(float DeltaSeconds, const FVector& Player);
	void UpdateShrines(float DeltaSeconds, const FVector& Player);
	void UpdateInteraction(APawn* Player);
	void Offer(FForestShrine& Shrine);
	void Talk(FForestFolk& Folk, const FVector& Player);
	void UpdateGlimmer(float DeltaSeconds, const FVector& Player);
	void UpdateGifts(float DeltaSeconds, APawn* Player);
	void UpdateCatastrophe(float DeltaSeconds, APawn* Player);
	void BeginCatastrophe(EForestGod God);
	void EndCatastrophe();
	void SpawnBlaze(const FVector& Player);
	void EnsureOverlay();
	FString SaveSlot() const;
	void SaveGods() const;
	void Say(const FString& Text, float Seconds = 5.0f) const;
	const FForestShrine* ShrineOf(EForestGod God) const;
	FString Direction(const FVector& From, const FVector& To) const;
	int32 GameDay() const;

	bool bStarted = false;
	int32 Seed = 0;
	float Moods[3] = {65.0f, 65.0f, 65.0f};
	float ForestDrift = 0.0f;
	TArray<FForestShrine> Shrines;
	TArray<FForestFolk> Folk;
	TWeakObjectPtr<AForestEndlessWorld> World;

	// What the player is near, and what E would do.
	FString Prompt;
	int32 NearShrine = INDEX_NONE;
	int32 NearFolk = INDEX_NONE;
	FVector LastSpot = FVector::ZeroVector;
	float Walked = 0.0f;
	float SaveTimer = 0.0f;
	float Clock = 0.0f;
	bool bWarned[4] = {false, false, false, false};

	// Gifts of the happy gods.
	float Boost = 1.0f;
	float HealTimer = 0.0f;
	TWeakObjectPtr<AActor> Ember;
	TWeakObjectPtr<UPointLightComponent> EmberLight;

	// The catastrophe.
	EForestGod Raging = EForestGod::Count;
	float RageLeft = 0.0f;
	float Calm = 60.0f;
	float RageTimer = 0.0f;
	float HurtTimer = 0.0f;
	float Wither = 0.0f;
	float Parch = 0.0f;
	bool bTookWeather = false;
	TArray<FForestBlaze> Blazes;

	// The glimmer on what can be picked up.
	float GlimmerTimer = 0.0f;
	/** Each glimmering pickup: its glowing shell and the golden mote above it. */
	TMap<TWeakObjectPtr<AForestPickup>, TArray<TWeakObjectPtr<UStaticMeshComponent>>> Glimmering;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FoodMote;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ThingMote;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FoodGlimmer;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ThingGlimmer;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> SpiritLook;

	TSharedPtr<SWidget> Overlay;
	TWeakObjectPtr<UGameViewportClient> Viewport;
};
