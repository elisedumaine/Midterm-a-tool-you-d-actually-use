#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ForestHearth.generated.h"

class AForestBuilding;
class APawn;
class APlayerController;
class SWidget;
class UGameViewportClient;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/**
 * The fire at the heart of the camp: cooking, and light as the thing that keeps
 * the player alive at night.
 *
 * - Cooking (K by a burning campfire): a number puts a meal on the fire; it
 *   cooks for a few seconds, you can watch it brown, and goes to the basket
 *   when it is done and the player is near.  Left too long on the fire while
 *   the player is away, it burns to charcoal (which feeds a fire like two
 *   logs).  A fire that goes out stops the cooking.  Eight recipes: skewers,
 *   grilled mushrooms, herb tea, berry jam, soup, mushroom stew, a treat that
 *   tames animals three times faster, and the forest feast, cooked from other
 *   meals.  Wild herbs grow in the meadows and the highlands.
 * - Meals do more than feed (C eats the meal the player needs most, see
 *   UForestLife): soup makes the player warm (the dark does not bite), tea
 *   gives night eyes (the dark creeps in slowly), jam gives light feet (runs
 *   faster), stew keeps hunger away, and the feast does all of it.
 * - Darkness: at night, out of the light of a fire, a lantern, a glow block,
 *   a torch or a home, the dark creeps in (the screen darkens); once it has
 *   taken hold it bites, half a heart at a time.  Warm from soup, it comes
 *   slowly and does not bite.
 * - The fire panel (bottom left): light or dark, how long the nearby fire will
 *   burn, what is cooking; and a warning when a campfire is dying at night.
 *
 * Console: Forest.Fuel 30 (every fire and lantern gets 30 seconds of fuel), Forest.Cook.
 */
UCLASS()
class FORESTGAME_API UForestHearth : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;

	static UForestHearth* Get(const UObject* WorldContext);

	/** Opens the cooking panel when a burning campfire is near (as K does). */
	void OpenCookMenu();

	/** The cooking panel owns the number keys while it is open. */
	bool WantsInput() const { return bCookMenu; }

	/** Soup in the belly: hunger comes slowly and the dark does not bite. */
	bool IsWarm() const { return WarmTime > 0.0f; }
	void MakeWarm(float Seconds = 240.0f);
	/** Stew in the belly: no hunger at all for a while. */
	bool IsSated() const { return SatedTime > 0.0f; }
	/** Jam in the belly: the player walks faster (UForestGait reads it). */
	bool HasLightFeet() const { return SwiftTime > 0.0f; }

	/** The player just ate this meal: its effects and a word about it. */
	void OnAte(FName Meal);

	/** Puts meal Index of the K panel on the nearest campfire (as its number key would). */
	UFUNCTION(BlueprintCallable, Category = "Forest|Hearth")
	bool Cook(int32 Index);

	// --- Read by the overlay and the journal ---------------------------------------
	bool ShowsHud() const { return bActive; }
	bool IsCookMenuOpen() const { return bCookMenu; }
	float GetDarkness() const { return Darkness; }
	bool IsNightNow() const { return bNight; }
	bool IsInLightNow() const { return bInLight; }
	float GetWarmTime() const { return WarmTime; }
	/** The meals' effects still running, with their time left ("Warm 3:20 · Light feet 1:10"). */
	FString BuffLine() const;
	FString FireLine() const;
	FString CookingLine() const;

	static int32 NumMeals();
	static FName MealItem(int32 Index);
	static FString MealName(int32 Index);
	static FString MealCost(int32 Index);
	FString MealLine(int32 Index) const;
	bool CanCook(int32 Index) const;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FCooking
	{
		int32 Meal = 0;
		/** Where it sits over the fire: 0 left, 1 middle, 2 right. */
		int32 Slot = 1;
		float TimeLeft = 0.0f;
		/** Done, waiting for the player; burns after a while. */
		bool bReady = false;
		bool bBurnt = false;
		bool bWarned = false;
		float ReadyFor = 0.0f;
		TWeakObjectPtr<AForestBuilding> Fire;
		TArray<TWeakObjectPtr<UStaticMeshComponent>> Bits;
		TWeakObjectPtr<UMaterialInstanceDynamic> Look;
	};

	void EnsureOverlay();
	void ReadKeys(APlayerController* Controller);
	void UpdateCooking(float DeltaSeconds);
	void UpdateBuffs(float DeltaSeconds, APawn* Player);
	void UpdateDarkness(float DeltaSeconds, APawn* Player);
	void WatchFires(const APawn* Player);
	void ShowOnFire(FCooking& Cooking);
	void ClearBits(FCooking& Cooking);
	AForestBuilding* NearestFire(const FVector& From, float Range, bool bBurningOnly) const;
	void Say(const FString& Text, float Seconds) const;

	bool bActive = false;
	bool bCookMenu = false;
	bool bNight = false;
	bool bInLight = true;
	bool bWarnedDark = false;
	bool bWarnedBite = false;
	bool bAfterFaint = false;
	float Darkness = 0.0f;
	float ColdTimer = 0.0f;
	float WarmTime = 0.0f;
	float EyesTime = 0.0f;
	float SatedTime = 0.0f;
	float SwiftTime = 0.0f;
	float FireCheck = 0.0f;
	FVector PlayerSpot = FVector::ZeroVector;
	TArray<FCooking> Cooking;
	/** Campfires already warned about tonight while they were dying. */
	TSet<TWeakObjectPtr<AForestBuilding>> WarnedFires;

	TSharedPtr<SWidget> Overlay;
	TWeakObjectPtr<UGameViewportClient> Viewport;
};
