#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"

struct FSlateBrush;
class SWidget;

/**
 * One look for every window of the game (crafting, building, shop, journal, labels...):
 * rounded panels of dark, warm wood with a thin golden edge, rounded cards for the
 * choices, keys drawn as little keycaps.
 *
 * The brushes carry their own colours: a border using Panel() needs no
 * BorderBackgroundColor.  Card() is plain white, to be tinted like the old flat boxes.
 */
namespace ForestStyle
{
	// Colours.
	FORESTGAME_API extern const FLinearColor Cream;
	FORESTGAME_API extern const FLinearColor Dim;
	FORESTGAME_API extern const FLinearColor Gold;
	FORESTGAME_API extern const FLinearColor Moss;
	/** A card's tint: idle, chosen. */
	FORESTGAME_API extern const FLinearColor CardIdle;
	FORESTGAME_API extern const FLinearColor CardChosen;

	/** A big window: dark warm wood, golden edge, round corners. */
	FORESTGAME_API const FSlateBrush* Panel();
	/** A small label (season, nights, forest life): the same, lighter and rounder. */
	FORESTGAME_API const FSlateBrush* Badge();
	/** A rounded white card, to tint. */
	FORESTGAME_API const FSlateBrush* Card();
	/** A chosen card: gold fill and a bright edge (no tint needed). */
	FORESTGAME_API const FSlateBrush* CardSelected();
	/** Buttons: rounded, a golden edge when the mouse is over them (tint them with ButtonColorAndOpacity). */
	FORESTGAME_API const struct FButtonStyle& Button();
	/** A thin golden line under a title. */
	FORESTGAME_API const FSlateBrush* Rule();

	FORESTGAME_API FSlateFontInfo TitleFont(int32 Size = 17);
	FORESTGAME_API FSlateFontInfo BodyFont(int32 Size = 13);
	FORESTGAME_API FSlateFontInfo SmallFont(int32 Size = 10);

	/** A key drawn as a keycap ("T", "Shift", "1"). */
	FORESTGAME_API TSharedRef<SWidget> Key(const FString& Name);
	/** A row of hints: keycap + what it does, keycap + what it does... (Pairs: key, text, key, text). */
	FORESTGAME_API TSharedRef<SWidget> Hints(TFunction<TArray<FString>()> Pairs);
	/** A window title with its golden line beneath. */
	FORESTGAME_API TSharedRef<SWidget> Title(TFunction<FString()> Text, int32 Size = 17);
}
