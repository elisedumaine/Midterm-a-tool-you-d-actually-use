#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ForestRescue.generated.h"

/**
 * Out of the hollows: when the player has stayed a while at the bottom of a hollow
 * of the endless world (the land all around is much higher) without getting out,
 * a word says that X climbs back up; X then puts them on the nearest rim, on dry
 * ground.  X works at any time inside a hollow.  Console: Forest.Unstuck.
 * A world subsystem: it lives in every game world by itself.
 */
UCLASS()
class FORESTGAME_API UForestRescue : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;

	static UForestRescue* Get(const UObject* WorldContext);

	/** Puts the player on the nearest rim of the hollow they are in (or nearby high, dry ground). */
	bool ClimbOut();

private:
	/** How deep the player is: how far the land around (12 to 30 m away) rises above them, on most sides. */
	float HollowDepth(const FVector& Spot) const;

	FVector Anchor = FVector::ZeroVector;
	float StuckTime = 0.0f;
	float CheckTimer = 0.0f;
	bool bInHollow = false;
	bool bTold = false;
	/** Controls were off (intro, wake-up, sleep): check the spot when they come back. */
	bool bWaiting = true;
};
