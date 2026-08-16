// Copyright (c) Jared Taylor

#include "AnimGraphNode_StylizedDynamicsStates.h"

#include "Components/SkeletalMeshComponent.h"
#include "Kismet2/CompilerResultsLog.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AnimGraphNode_StylizedDynamicsStates)

#define LOCTEXT_NAMESPACE "StylizedDynamics"

UAnimGraphNode_StylizedDynamicsStates::UAnimGraphNode_StylizedDynamicsStates(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

FText UAnimGraphNode_StylizedDynamicsStates::GetControllerDescription() const
{
	return Node.Slot == EStylizedDynamicsSlot::SlotA
		? LOCTEXT("StylizedDynamicsSlotA", "Stylized Dynamics (Slot A)")
		: LOCTEXT("StylizedDynamicsSlotB", "Stylized Dynamics (Slot B)");
}

FString UAnimGraphNode_StylizedDynamicsStates::GetNodeCategory() const
{
	return TEXT("Stylized Dynamics");
}

FText UAnimGraphNode_StylizedDynamicsStates::GetTooltipText() const
{
	return LOCTEXT("AnimGraphNode_StylizedDynamicsStates_Tooltip",
		"One of two alternating Stylized Dynamics slots. Place both in the graph feeding a Blend Poses by Bool, "
		"drive that from the state machine's Blend To Slot B, and bind each node's Slot Config to its slot.");
}

FText UAnimGraphNode_StylizedDynamicsStates::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	return GetControllerDescription();
}

void UAnimGraphNode_StylizedDynamicsStates::ValidateAnimNodeDuringCompilation(USkeleton* ForSkeleton, FCompilerResultsLog& MessageLog)
{
	Super::ValidateAnimNodeDuringCompilation(ForSkeleton, MessageLog);

	if (Node.SimulationFrequency < 1.f)
	{
		MessageLog.Warning(*LOCTEXT("BadFrequency", "@@ has a Simulation Frequency below 1 Hz and will barely simulate.").ToString(), this);
	}
}

void UAnimGraphNode_StylizedDynamicsStates::Draw(FPrimitiveDrawInterface* PDI, USkeletalMeshComponent* PreviewSkelMeshComp) const
{
	if (PreviewSkelMeshComp)
	{
		if (const FAnimNode_StylizedDynamicsStates* ActiveNode = GetActiveInstanceNode<FAnimNode_StylizedDynamicsStates>(PreviewSkelMeshComp->GetAnimInstance()))
		{
			ActiveNode->ConditionalDebugDraw(PDI, PreviewSkelMeshComp);
		}
	}
}

#undef LOCTEXT_NAMESPACE
