// Copyright (c) Jared Taylor

#include "AnimGraphNode_StylizedDynamicsStates.h"

#include "StylizedDynamicsGraphNodeShared.h"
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
	return LOCTEXT("StylizedDynamicsStates", "Stylized Dynamics (States)");
}

FString UAnimGraphNode_StylizedDynamicsStates::GetNodeCategory() const
{
	return TEXT("Stylized Dynamics");
}

FText UAnimGraphNode_StylizedDynamicsStates::GetTooltipText() const
{
	return LOCTEXT("AnimGraphNode_StylizedDynamicsStates_Tooltip",
		"Stylized Dynamics with tag keyed states, for dialling one shared bone setup to a different intensity "
		"per situation. States hold multipliers rather than bone lists, so switching blends instead of popping.");
}

FText UAnimGraphNode_StylizedDynamicsStates::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	if (Node.States.Num() == 0)
	{
		return GetControllerDescription();
	}

	FFormatNamedArguments Args;
	Args.Add(TEXT("ControllerDescription"), GetControllerDescription());
	Args.Add(TEXT("StateCount"), FText::AsNumber(Node.States.Num()));

	const bool bMultiLine = TitleType != ENodeTitleType::ListView && TitleType != ENodeTitleType::MenuTitle;
	return FText::Format(bMultiLine
		? LOCTEXT("StatesTitleMultiLine", "{ControllerDescription}\n{StateCount} States")
		: LOCTEXT("StatesTitleSingleLine", "{ControllerDescription} - {StateCount} States"), Args);
}

void UAnimGraphNode_StylizedDynamicsStates::ValidateAnimNodeDuringCompilation(USkeleton* ForSkeleton, FCompilerResultsLog& MessageLog)
{
	Super::ValidateAnimNodeDuringCompilation(ForSkeleton, MessageLog);

	StylizedDynamicsGraphNode::Validate(Node, this, MessageLog);

	if (Node.States.Num() == 0)
	{
		MessageLog.Warning(*LOCTEXT("NoStates", "@@ has no states configured and will always use its Global settings.").ToString(), this);
	}
	else if (Node.States.Contains(FGameplayTag::EmptyTag))
	{
		MessageLog.Warning(*LOCTEXT("EmptyStateTag", "@@ has a state keyed by an empty tag, which can never be selected.").ToString(), this);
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
