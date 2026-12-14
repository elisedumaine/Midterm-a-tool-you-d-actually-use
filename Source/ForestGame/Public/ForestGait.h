#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ForestGait.generated.h"

class USkeletalMesh;

/**
 * How the player walks.
 *
 * Quinn's walk and jog clips move every silhouette, but a chibi's legs are a third
 * as long as Quinn's: at Quinn's speed its feet slid on the ground.  So the clips
 * play faster for short legs (more, smaller steps) and slower for long ones,
 * measured from each body's own bones.
 *
 * The player walks (Quinn's walk, 3 m/s) and runs while Shift is held (the jog,
 * 6 m/s): both speeds sit exactly on the blend space's samples, so each is one
 * clean clip, never a mix of two.  Light feet (jam) makes both a third faster.
 *
 * It lives in every game world by itself (a world subsystem); nothing is saved.
 */
UCLASS()
class FORESTGAME_API UForestGait : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;

	static UForestGait* Get(const UObject* WorldContext);

	/** The player's legs against Quinn's (1 = Quinn, 0.3 = a tiny chibi). */
	float GetLegs() const { return Legs; }
	bool IsRunning() const { return bRunning; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	static float MeasureLegs(const USkeletalMesh* Mesh);

	TWeakObjectPtr<const USkeletalMesh> MeasuredMesh;
	float Legs = 1.0f;
	bool bRunning = false;
	// Leaning into turns and forward when running.
	FRotator BaseMeshRotation = FRotator::ZeroRotator;
	bool bHaveBase = false;
	float LastYaw = 0.0f;
	float Lean = 0.0f;
	float Tilt = 0.0f;
};
