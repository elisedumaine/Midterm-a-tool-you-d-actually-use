#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ForestCorners.generated.h"

class SWidget;
class UGameViewportClient;

/**
 * The corners of the screen while playing, in one quiet style: no grey boxes,
 * words and small lights with a soft shadow, the fonts of the menus.
 *
 * - Top left, the basket: only what it holds, a coloured dot for each thing.
 * - Top right, the almanac: the day, the hour and the weather, the season,
 *   the nights survived, the fireflies (the gods' lights sit just below).
 * - Bottom right, the keys as little keycaps (H hides them: then only "H  help").
 * - Bottom centre, what E would do; upper centre, the game's short messages.
 *
 * It replaces the old canvas panels of AForestHUD and the season, nights and
 * fireflies badges.  A world subsystem: it lives in every game world by itself.
 */
UCLASS()
class FORESTGAME_API UForestCorners : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;

	static UForestCorners* Get(const UObject* WorldContext);

	/** The game is being played (not the title, the intro, the map or a menu). */
	bool ShowsHud() const;

private:
	TSharedPtr<SWidget> Overlay;
	TWeakObjectPtr<UGameViewportClient> Viewport;
};
