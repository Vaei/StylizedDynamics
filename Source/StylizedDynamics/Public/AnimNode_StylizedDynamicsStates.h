// Copyright (c) Jared Taylor

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "AnimNode_StylizedDynamics.h"

#include "AnimNode_StylizedDynamicsStates.generated.h"

/**
 * Adds tag keyed states to Stylized Dynamics: one shared bone setup, dialled to a different intensity depending
 * on what the character is doing.
 *
 * States carry multipliers rather than bone lists, which is what makes them blendable. The solver's structure
 * is hashed on bone names alone, so switching state never re-initialises and never pops - the whole transition
 * is a scalar interpolation.
 */
USTRUCT(BlueprintInternalUseOnly)
struct STYLIZEDDYNAMICS_API FAnimNode_StylizedDynamicsStates : public FAnimNode_StylizedDynamics
{
	GENERATED_BODY()

	/** Per state multipliers. An unlisted or empty tag falls back to the node's own Global settings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=States, meta=(ForceInlineRow))
	TMap<FGameplayTag, FStylizedDynamicsGlobalSettings> States;

	/** The state to converge on. Drive this from the anim instance. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=States, meta=(PinShownByDefault))
	FGameplayTag State;

	/** Time taken to reach a newly requested state's values. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=States, meta=(PinHiddenByDefault, UIMin="0", ClampMin="0", ForceUnits="s"))
	float BlendTime = 0.25f;

	FAnimNode_StylizedDynamicsStates() = default;

	// FAnimNode_Base interface
	virtual void Initialize_AnyThread(const FAnimationInitializeContext& Context) override;
	virtual void GatherDebugData(FNodeDebugData& DebugData) override;
	// End of FAnimNode_Base interface

protected:

	// FAnimNode_SkeletalControlBase interface
	virtual void UpdateInternal(const FAnimationUpdateContext& Context) override;
	// End of FAnimNode_SkeletalControlBase interface

	virtual void BuildSolveParams(FComponentSpacePoseContext& Output, FStylizedDynamicsSolveParams& OutParams) const override;

	/** Settings the requested state resolves to, falling back to the node's own Global when unlisted. */
	const FStylizedDynamicsGlobalSettings& ResolveState(const FGameplayTag& InState) const;

	/** Snaps to the requested state without blending. Used on init and after a reset. */
	void SnapToState();

	/** What the solver actually runs with: BlendSource interpolated toward the requested state. */
	FStylizedDynamicsGlobalSettings BlendedGlobal;

	/** Values at the moment the current transition began, so an interrupted blend continues from where it was. */
	FStylizedDynamicsGlobalSettings BlendSource;

	FGameplayTag ActiveState;

	float BlendRemaining = 0.f;
	float BlendDuration = 0.f;
};
