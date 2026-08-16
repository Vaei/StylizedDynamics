// Copyright (c) Jared Taylor

#pragma once

#include "CoreMinimal.h"
#include "AnimationModifier.h"
#include "StylizedDynamicsTypes.h"

#include "AnimModifier_StylizedDynamics.generated.h"

/** Original keys for one bone track, so a revert restores the sequence exactly rather than approximately. */
USTRUCT()
struct FStylizedDynamicsCachedTrack
{
	GENERATED_BODY()

	UPROPERTY()
	FName BoneName = NAME_None;

	UPROPERTY()
	TArray<FVector3f> PositionalKeys;

	UPROPERTY()
	TArray<FQuat4f> RotationalKeys;

	UPROPERTY()
	TArray<FVector3f> ScalingKeys;

	/** False when the bake created the track, in which case reverting removes it rather than restoring it. */
	UPROPERTY()
	bool bTrackExisted = false;
};

/**
 * Bakes stylized secondary motion into an animation sequence using the same solver as the Stylized Dynamics
 * anim graph node.
 *
 * Looping sequences are simulated repeatedly without recording until the solver state repeats at the loop
 * boundary, so the baked cycle is a genuine steady state rather than a crossfade.
 */
UCLASS()
class UAnimModifier_StylizedDynamics : public UAnimationModifier
{
	GENERATED_BODY()

public:

	/** Bones to simulate. Order here does not affect the result; bones always solve parents before children. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Setup)
	FStylizedDynamicsBones Bones;

	/** Whole chains configured from one entry. An entry in Bones overrides a chain for the same bone. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Setup)
	FStylizedDynamicsChains Chains;

	/** Multiplied into every bone's matching setting, so one shared bone setup can be dialled up or down as a whole. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Global)
	FStylizedDynamicsGlobalSettings Global;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Setup)
	EStylizedDynamicsSpace SimulationSpace = EStylizedDynamicsSpace::ComponentSpace;

	/** Solve relative to the root bone's translation, so a travelling cycle's accumulated root motion is not a discontinuity at the loop wrap. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Root Motion")
	bool bIgnoreRootTranslation = true;

	/** Let the root bone's rotation drive secondary motion. Off factors it out. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Root Motion")
	bool bUseRootRotation = false;

	/** Component space gravity. There is no world transform during a bake, so this is authored directly. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Simulation, meta=(ForceUnits="cm/s2"))
	FVector GravityInComponentSpace = FVector(0.f, 0.f, -980.f);

	/** Constant linear acceleration for the whole bake, in component space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="External Force", meta=(ForceUnits="cm/s2"))
	FVector ExternalForce = FVector::ZeroVector;

	/** Constant angular acceleration for the whole bake, about a component space axis. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="External Force", meta=(ForceUnits="deg/s2"))
	FVector ExternalTorque = FVector::ZeroVector;

	/** Fixed simulation rate, rounded up to the next integer multiple of the sequence's own frame rate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Simulation, meta=(UIMin="30", ClampMin="1", UIMax="120", ForceUnits="Hz"))
	float SimulationFrequency = 60.f;

	/** A looping bake warms the simulation up until it repeats at the loop boundary, then records one traversal. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Looping)
	EStylizedDynamicsLoopMode LoopMode = EStylizedDynamicsLoopMode::Automatic;

	/** How closely the first and last poses must match to call the sequence a cycle. The root and pelvis are not compared. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Looping, meta=(EditCondition="LoopMode == EStylizedDynamicsLoopMode::Automatic", EditConditionHides, UIMin="0", ClampMin="0"))
	float LoopDetectionTolerance = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Looping, meta=(EditCondition="LoopMode != EStylizedDynamicsLoopMode::NonLooping", UIMin="1", ClampMin="1"))
	int32 MinWarmupLoops = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Looping, meta=(EditCondition="LoopMode != EStylizedDynamicsLoopMode::NonLooping", UIMin="1", ClampMin="1"))
	int32 MaxWarmupLoops = 16;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Looping, meta=(EditCondition="LoopMode != EStylizedDynamicsLoopMode::NonLooping"))
	FStylizedDynamicsLoopTolerances LoopTolerances;

	/** Simulate faster than the sequence's own frame rate. Raised to the next integer multiple so recorded samples still land on source frames. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Baking, meta=(InlineEditConditionToggle))
	bool bOverrideBakeSampleRate = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Baking, meta=(EditCondition="bOverrideBakeSampleRate", UIMin="30", ClampMin="1", ForceUnits="Hz"))
	int32 BakeSampleRate = 120;

	virtual void OnApply_Implementation(UAnimSequence* AnimationSequence) override;
	virtual void OnRevert_Implementation(UAnimSequence* AnimationSequence) override;

protected:

	virtual int32 GetNativeClassRevision() const override;

private:

	/** Serialised onto the applied modifier instance, which is what makes revert exact. Costs asset size. */
	UPROPERTY()
	TArray<FStylizedDynamicsCachedTrack> OriginalTracks;
};
