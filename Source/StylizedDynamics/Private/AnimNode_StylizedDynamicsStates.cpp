// Copyright (c) Jared Taylor

#include "AnimNode_StylizedDynamicsStates.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimStats.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AnimNode_StylizedDynamicsStates)

bool FAnimNode_StylizedDynamicsStates::IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones)
{
	// Deliberately not calling Super, whose check reads the bone arrays this node only assigns during evaluate.
	return SlotConfig.State.IsValid()
		&& (SlotConfig.Config.Bones.BoneSettings.Num() > 0 || SlotConfig.Config.Chains.Chains.Num() > 0);
}

void FAnimNode_StylizedDynamicsStates::EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms)
{
	DECLARE_SCOPE_HIERARCHICAL_COUNTER_ANIMNODE(EvaluateSkeletalControl_AnyThread)

	// Changing the bone set is the only thing that rebuilds the solver, and the state machine only ever
	// assigns to the hidden slot, so that rebuild is masked by the cross-fade to this slot.
	Bones = SlotConfig.Config.Bones;
	Chains = SlotConfig.Config.Chains;
	Global = SlotConfig.Config.Global;

	FAnimNode_StylizedDynamics::EvaluateSkeletalControl_AnyThread(Output, OutBoneTransforms);
}

#if ENABLE_ANIM_DRAW_DEBUG
FString FAnimNode_StylizedDynamicsStates::GetDebugScreenText() const
{
	// Which slot is hosting what, and how much of it is actually reaching the pose. During a transition the
	// two slots should read different states, with the incoming one's weight climbing.
	return FString::Printf(TEXT("Stylized Dynamics  Slot %s  |  State %s  |  Blend %.2f  |  Bones %d"),
		Slot == EStylizedDynamicsSlot::SlotA ? TEXT("A") : TEXT("B"),
		SlotConfig.State.IsValid() ? *SlotConfig.State.ToString() : TEXT("None"),
		CachedBlendWeight,
		PoseSolver.GetNumEntries());
}
#endif

void FAnimNode_StylizedDynamicsStates::GatherDebugData(FNodeDebugData& DebugData)
{
	DECLARE_SCOPE_HIERARCHICAL_COUNTER_ANIMNODE(GatherDebugData)

	FString DebugLine = DebugData.GetNodeName(this);
	DebugLine += FString::Printf(TEXT("(Slot: %s, State: %s, Simulated: %d) "),
		Slot == EStylizedDynamicsSlot::SlotA ? TEXT("A") : TEXT("B"),
		*SlotConfig.State.ToString(), PoseSolver.GetNumEntries());
	AddDebugNodeData(DebugLine);

	DebugData.AddDebugItem(DebugLine);
	ComponentPose.GatherDebugData(DebugData);
}
