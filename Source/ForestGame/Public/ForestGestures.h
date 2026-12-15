#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ForestGestures.generated.h"

class UAnimSequence;
class UStaticMeshComponent;

/** A short move the player's body makes once. */
enum class EForestGesture : uint8
{
	PickUp,
	Spell,
};

/**
 * The player's body does what the player does, with the Universal Animation Library's clips
 * played over the walk (ABP_Wanderer's DefaultSlot):
 *   - picking something up (E),
 *   - casting a little spell when an offering is given at a shrine,
 *   - sitting on a stump by a burning campfire after standing still a moment,
 *   - swimming in deep water (the body floats up to the surface; the lakes have no collision).
 *
 * It lives in every game world by itself (a world subsystem); nothing is saved.
 */
UCLASS()
class FORESTGAME_API UForestGestures : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;

	static UForestGestures* Get(const UObject* WorldContext);

	/** Plays a gesture once (nothing while swimming). */
	void Play(EForestGesture Gesture);

	bool IsSwimming() const { return bSwimming; }
	bool IsSitting() const { return bSitting; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Deinitialize() override;

private:
	UAnimSequence* Clip(const TCHAR* Name);
	void Loop(UAnimSequence* Sequence, float BlendIn);
	void StopLoop(float BlendOut);
	void StandUp();

	UPROPERTY() TMap<FName, TObjectPtr<UAnimSequence>> Clips;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Seat;
	UPROPERTY() TObjectPtr<AActor> SeatActor;

	bool bSwimming = false;
	bool bSitting = false;
	bool bSitLooping = false;
	float Still = 0.0f;
	float SitClock = 0.0f;
	/** How far the body floats up out of the capsule (swimming). */
	float Lift = 0.0f;
	bool bHaveBase = false;
	float BaseMeshZ = 0.0f;
	float BaseArmZ = 0.0f;
	UAnimSequence* Looping = nullptr;
};
