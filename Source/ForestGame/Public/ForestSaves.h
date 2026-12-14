#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/WorldSubsystem.h"
#include "ForestSaves.generated.h"

class SWidget;
class UGameViewportClient;

/**
 * The journeys: three save slots.  Each journey is a whole game (the camp, the
 * houses, the blocks, the animals, the gods, the island, the journal...).
 *
 * Every system keeps writing its own save file as before; ForestSaves::Name()
 * only puts the journey in front of the file's name ("Voyage2_ForestCamp_...";
 * journey 1 keeps the old names, so older games are journey 1).  The journey
 * being played saves itself: at dawn, every few minutes, when leaving, and
 * with "Save" in the pause menu.  Its card (UForestJourneySave) remembers the
 * day, the hour, the season, where the player stood, and when.
 */
namespace ForestSaves
{
	constexpr int32 Count = 3;
	/** The journey being played, 1..Count (remembered in GameUserSettings.ini). */
	FORESTGAME_API int32 Active();
	/** A save file's name in the journey being played. */
	FORESTGAME_API FString Name(const FString& Base);
	/** True while the HUD would show: the game is really being played (not the title, intro or a menu). */
	FORESTGAME_API bool IsPlaying(const UWorld* World);
}

/** The card of a journey: what the menus show, and where the player wakes up again. */
UCLASS()
class FORESTGAME_API UForestJourneySave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() FDateTime When;
	UPROPERTY() int32 Day = 1;
	UPROPERTY() float Hour = 6.4f;
	UPROPERTY() FName Weather = TEXT("Clear");
	UPROPERTY() int32 Season = 0;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() float Yaw = 0.0f;
	UPROPERTY() float PlaySeconds = 0.0f;
	UPROPERTY() FString Level;
};

/** What to do once the level has loaded again (UForestGameInstance). */
enum class EForestAfterLoad : uint8
{
	None,
	Title,
	Resume,
	NewJourney
};

/** Lets the journeys ask every system to write its save file now (they are its friends). */
struct FORESTGAME_API FForestSaveFlush
{
	static void All(UWorld* World);
};

/**
 * Keeps the journey being played saved, and opens the journeys window
 * (three cards: resume, start, erase).
 */
UCLASS()
class FORESTGAME_API UForestSaves : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;

	static UForestSaves* Get(const UObject* WorldContext);

	/** The card of a journey (null if it was never played). */
	static UForestJourneySave* Card(int32 Slot);
	/** "Day 5 · 18:20 · Spring · 4 Dec 2026, 19:32". */
	static FString Describe(int32 Slot);
	/** A line for the journey: where it stands, poetically. */
	static FString Verse(int32 Slot);

	/** Writes the whole journey now (every system, and its card).  Only while playing. */
	void SaveNow(bool bTell);
	/** Leaves for another journey (or this one again), then resumes it, or starts it if it is new. */
	void Travel(int32 Slot, EForestAfterLoad After);
	/** Erases a journey that is not being played. */
	static void Erase(int32 Slot);

	/** Opens the journeys window over the title screen or the pause menu. */
	void OpenJourneys(bool bFromTitle);
	void CloseJourneys();
	bool IsJourneysOpen() const { return Window.IsValid(); }
	bool IsFromTitle() const { return bFromTitle; }

	/** Erasing asks twice: the slot waiting for its second click. */
	int32 ErasePending = 0;
	/** "Journey saved", shown a moment. */
	FString Toast;
	float ToastTime = 0.0f;

private:
	void WriteCard() const;
	void EnsureToast();

	float AutoTimer = 180.0f;
	float PlaySeconds = 0.0f;
	bool bLoadedCard = false;
	float LastHour = -1.0f;
	bool bFromTitle = false;

	TSharedPtr<SWidget> Window;
	TSharedPtr<SWidget> ToastWidget;
	TWeakObjectPtr<UGameViewportClient> Viewport;
};
