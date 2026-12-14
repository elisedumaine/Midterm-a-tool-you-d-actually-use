#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/WorldSubsystem.h"
#include "ForestJournal.generated.h"

class AForestAnimal;
class APlayerController;
class SWidget;
class UGameViewportClient;

/** What the journal remembers (slot ForestJournal_<level>). */
UCLASS()
class FORESTGAME_API UForestJournalSave : public USaveGame
{
	GENERATED_BODY()

public:
	/** Species, by their English name ("the deer"). */
	UPROPERTY() TArray<FString> Seen;
	UPROPERTY() TArray<FString> Fed;
	UPROPERTY() TArray<FString> Tamed;
	UPROPERTY() TArray<FString> Tracked;
	/** Followed all the way to the animal. */
	UPROPERTY() TArray<FString> Trailed;
	/** Meals, crafts and camp pieces made, and how many times. */
	UPROPERTY() TMap<FName, int32> Made;
	UPROPERTY() int32 Faints = 0;
	/** The kinds of night lived (EForestNightTheme). */
	UPROPERTY() TArray<uint8> Themes;
	/** Special places found in the endless world (AForestEndlessWorld::PlaceKey). */
	UPROPERTY() TArray<FString> Places;
};

/**
 * The forest journal (J): a book of four pages, turned with the arrow keys.
 *
 * 1. Diary: the dated lines of the survival life (UForestLife::Log).
 * 2. Animals: every species met, fed, tamed, tracked; what each one loves.
 * 3. Nights: nights survived, faints, the kinds of night lived, night advice.
 * 4. Recipes: what the fire (K), the crafting (T) and the camp (B) can make,
 *    and how many times the player made each.
 * 5. Places: the special places found in the endless world, and which way they are.
 *
 * A new discovery shows a small line at the top of the screen.  Saved per
 * level; F9 starts a fresh one with the rest of the camp.
 */
UCLASS()
class FORESTGAME_API UForestJournal : public UTickableWorldSubsystem
{
	GENERATED_BODY()
	/** The journeys (ForestSaves) ask it to write its save file now. */
	friend struct FForestSaveFlush;

public:
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;

	static UForestJournal* Get(const UObject* WorldContext);

	/** The species of the forest, by their English names ("the deer", "the bunny"...). */
	static const TArray<FString>& Species();
	/** An animal's place in Species(), or INDEX_NONE. */
	static int32 SpeciesIndex(const AForestAnimal* Animal);

	void NoteMade(FName Key);
	void NoteFaint();
	void NoteTracksRead(const AForestAnimal* Animal);
	/** True the first time this species is found at the end of its trail. */
	bool NoteTrailFound(const AForestAnimal* Animal);
	/** True the first time a special place is found (Key from AForestEndlessWorld). */
	bool NotePlace(const FString& Key, const FString& Shown);
	bool KnowsPlace(const FString& Key) const { return Places.Contains(Key.ToLower()); }

	/** Opens the journal at a page (0-3), or closes it with -1. */
	UFUNCTION(BlueprintCallable, Category = "Forest|Journal")
	void OpenPage(int32 Page);

	static constexpr int32 NumPages = 5;

	// --- Read by the overlay ----------------------------------------------------------
	bool IsOpen() const { return bOpen; }
	bool ShowsHud() const;
	int32 GetPage() const { return Page; }
	FString PageTitle() const;
	FString PageText() const;
	const FString& GetToast() const { return Toast; }
	float GetToastAlpha() const { return FMath::Clamp(ToastTime, 0.0f, 1.0f); }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void Start();
	void EnsureOverlay();
	void ReadKeys(APlayerController* Controller);
	void Watch();
	bool Note(TArray<FString>& List, const FString& Name);
	void Discover(const FString& What);
	FString SaveSlot() const;
	void SaveJournal() const;
	void Reset();

	FString DiaryPage() const;
	FString AnimalsPage() const;
	FString NightsPage() const;
	FString RecipesPage() const;
	FString PlacesPage() const;

	bool bStarted = false;
	bool bOpen = false;
	bool bNight = false;
	int32 Page = 0;
	float WatchTimer = 0.0f;
	float SaveTimer = 0.0f;
	float ToastTime = 0.0f;
	FString Toast;

	TArray<FString> Seen;
	TArray<FString> Fed;
	TArray<FString> Tamed;
	TArray<FString> Tracked;
	TArray<FString> Trailed;
	TMap<FName, int32> Made;
	int32 Faints = 0;
	TArray<uint8> Themes;
	TArray<FString> Places;

	TSharedPtr<SWidget> Overlay;
	TWeakObjectPtr<UGameViewportClient> Viewport;
};
