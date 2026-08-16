// Copyright (c) Jared Taylor

#include "AnimNode_StylizedDynamicsStates.h"

#include "Animation/AnimStats.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AnimNode_StylizedDynamicsStates)

const FStylizedDynamicsGlobalSettings& FAnimNode_StylizedDynamicsStates::ResolveState(const FGameplayTag& InState) const
{
	if (const FStylizedDynamicsGlobalSettings* Found = States.Find(InState))
	{
		return *Found;
	}

	return Global;
}

void FAnimNode_StylizedDynamicsStates::SnapToState()
{
	ActiveState = State;
	BlendedGlobal = ResolveState(State);
	BlendSource = BlendedGlobal;
	BlendRemaining = 0.f;
	BlendDuration = 0.f;
}

void FAnimNode_StylizedDynamicsStates::Initialize_AnyThread(const FAnimationInitializeContext& Context)
{
	DECLARE_SCOPE_HIERARCHICAL_COUNTER_ANIMNODE(Initialize_AnyThread)
	FAnimNode_StylizedDynamics::Initialize_AnyThread(Context);

	SnapToState();
}

void FAnimNode_StylizedDynamicsStates::UpdateInternal(const FAnimationUpdateContext& Context)
{
	DECLARE_SCOPE_HIERARCHICAL_COUNTER_ANIMNODE(UpdateInternal)
	FAnimNode_StylizedDynamics::UpdateInternal(Context);

	if (State != ActiveState)
	{
		// Interrupting mid-blend restarts from wherever the values currently sit, so no value ever jumps.
		BlendSource = BlendedGlobal;
		ActiveState = State;
		BlendDuration = FMath::Max(BlendTime, 0.f);
		BlendRemaining = BlendDuration;
	}

	if (BlendRemaining > 0.f && BlendDuration > 0.f)
	{
		BlendRemaining = FMath::Max(BlendRemaining - Context.GetDeltaTime(), 0.f);

		const float BlendAlpha = FMath::SmoothStep(0.f, 1.f, 1.f - (BlendRemaining / BlendDuration));
		BlendedGlobal = FStylizedDynamicsGlobalSettings::Lerp(BlendSource, ResolveState(ActiveState), BlendAlpha);
	}
	else
	{
		BlendedGlobal = ResolveState(ActiveState);
	}
}

void FAnimNode_StylizedDynamicsStates::BuildSolveParams(FComponentSpacePoseContext& Output, FStylizedDynamicsSolveParams& OutParams) const
{
	FAnimNode_StylizedDynamics::BuildSolveParams(Output, OutParams);

	OutParams.Global = BlendedGlobal;
}

void FAnimNode_StylizedDynamicsStates::GatherDebugData(FNodeDebugData& DebugData)
{
	DECLARE_SCOPE_HIERARCHICAL_COUNTER_ANIMNODE(GatherDebugData)

	FString DebugLine = DebugData.GetNodeName(this);
	DebugLine += FString::Printf(TEXT("(State: %s, Blending: %.2fs, Simulated: %d) "),
		*ActiveState.ToString(), BlendRemaining, PoseSolver.GetNumEntries());
	AddDebugNodeData(DebugLine);

	DebugData.AddDebugItem(DebugLine);
	ComponentPose.GatherDebugData(DebugData);
}
