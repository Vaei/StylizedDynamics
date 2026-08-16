// Copyright (c) Jared Taylor

#include "AnimGraphNode_StylizedDynamics.h"

#include "StylizedDynamicsGraphNodeShared.h"
#include "Components/SkeletalMeshComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AnimGraphNode_StylizedDynamics)

#define LOCTEXT_NAMESPACE "StylizedDynamics"

UAnimGraphNode_StylizedDynamics::UAnimGraphNode_StylizedDynamics(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

FText UAnimGraphNode_StylizedDynamics::GetControllerDescription() const
{
	return LOCTEXT("StylizedDynamics", "Stylized Dynamics");
}

FString UAnimGraphNode_StylizedDynamics::GetNodeCategory() const
{
	return TEXT("Stylized Dynamics");
}

FText UAnimGraphNode_StylizedDynamics::GetTooltipText() const
{
	return LOCTEXT("AnimGraphNode_StylizedDynamics_Tooltip",
		"Adds stylized secondary motion to the authored pose. Selected bones lag behind, overshoot and settle "
		"against their animated transforms, for overlapping action and follow-through. Not a physics simulation.");
}

FText UAnimGraphNode_StylizedDynamics::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	const int32 BoneCount = Node.Bones.BoneSettings.Num() + Node.Chains.Chains.Num();
	if (BoneCount == 0)
	{
		return GetControllerDescription();
	}

	const bool bMultiLine = TitleType != ENodeTitleType::ListView && TitleType != ENodeTitleType::MenuTitle;
	CachedNodeTitles.SetCachedTitle(TitleType,
		StylizedDynamicsGraphNode::BuildTitle(GetControllerDescription(), BoneCount, bMultiLine), this);

	return CachedNodeTitles[TitleType];
}

void UAnimGraphNode_StylizedDynamics::ValidateAnimNodeDuringCompilation(USkeleton* ForSkeleton, FCompilerResultsLog& MessageLog)
{
	// The base walks every FBoneReference on this node and warns on bones missing from the skeleton. It is
	// correctly silent for Animation Blueprint Templates, where ForSkeleton is null.
	Super::ValidateAnimNodeDuringCompilation(ForSkeleton, MessageLog);

	StylizedDynamicsGraphNode::Validate(Node, this, MessageLog);
}

void UAnimGraphNode_StylizedDynamics::Draw(FPrimitiveDrawInterface* PDI, USkeletalMeshComponent* PreviewSkelMeshComp) const
{
	if (PreviewSkelMeshComp)
	{
		if (const FAnimNode_StylizedDynamics* ActiveNode = GetActiveInstanceNode<FAnimNode_StylizedDynamics>(PreviewSkelMeshComp->GetAnimInstance()))
		{
			ActiveNode->ConditionalDebugDraw(PDI, PreviewSkelMeshComp);
		}
	}
}

#undef LOCTEXT_NAMESPACE
