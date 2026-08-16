// Copyright (c) Jared Taylor

#pragma once

#include "CoreMinimal.h"
#include "AnimNode_StylizedDynamics.h"

#include "AnimNode_StylizedDynamicsStates.generated.h"

/**
 * One of two alternating Stylized Dynamics slots, driven by FStylizedDynamicsStateMachine.
 *
 * A state may change the bone set, which rebuilds the solver, so two of these are placed in the graph feeding a
 * Blend Poses by Bool. The state machine only ever assigns to the hidden slot, so the rebuild happens while that
 * slot's pose weight is still ramping from zero and is never visible.
 */
USTRUCT(BlueprintInternalUseOnly)
struct STYLIZEDDYNAMICS_API FAnimNode_StylizedDynamicsStates : public FAnimNode_StylizedDynamics
{
	GENERATED_BODY()

	/** Which of the two ping-pong slots this node instance represents. */
	UPROPERTY(EditDefaultsOnly, Category=States)
	EStylizedDynamicsSlot Slot = EStylizedDynamicsSlot::SlotA;

	/** Bind to the matching Slot A / Slot B member of the anim instance's state machine. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=States, meta=(PinShownByDefault))
	FStylizedDynamicsSlotResult SlotConfig;

	FAnimNode_StylizedDynamicsStates() = default;

	// FAnimNode_Base interface
	virtual void GatherDebugData(FNodeDebugData& DebugData) override;
	// End of FAnimNode_Base interface

protected:

	// FAnimNode_SkeletalControlBase interface
	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;
	// End of FAnimNode_SkeletalControlBase interface

#if ENABLE_ANIM_DRAW_DEBUG
	virtual FString GetDebugScreenText() const override;
#endif
};
