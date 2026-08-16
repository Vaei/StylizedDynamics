// Copyright (c) Jared Taylor

#include "StylizedDynamicsGraphNodeShared.h"

#include "AnimGraphNode_Base.h"
#include "AnimNode_StylizedDynamics.h"
#include "Kismet2/CompilerResultsLog.h"

#define LOCTEXT_NAMESPACE "StylizedDynamics"

void StylizedDynamicsGraphNode::Validate(const FAnimNode_StylizedDynamics& Node, UAnimGraphNode_Base* GraphNode, FCompilerResultsLog& MessageLog)
{
	if (Node.Bones.BoneSettings.Num() == 0 && Node.Chains.Chains.Num() == 0)
	{
		MessageLog.Warning(*LOCTEXT("NoBones", "@@ has no bones or chains configured. Bind a pin or add entries.").ToString(), GraphNode);
	}

	for (const FStylizedDynamicsChainSettings& Chain : Node.Chains.Chains)
	{
		if (Chain.RootBone.BoneName == NAME_None)
		{
			MessageLog.Warning(*LOCTEXT("ChainNoRoot", "@@ has a chain with no Root Bone set.").ToString(), GraphNode);
		}
	}

	if (Node.SimulationFrequency < 1.f)
	{
		MessageLog.Warning(*LOCTEXT("BadFrequency", "@@ has a Simulation Frequency below 1 Hz and will barely simulate.").ToString(), GraphNode);
	}

	TSet<FName> SeenBones;
	for (const FStylizedDynamicsBoneSettings& Setting : Node.Bones.BoneSettings)
	{
		if (Setting.Bone.BoneName == NAME_None)
		{
			continue;
		}

		bool bAlreadySeen = false;
		SeenBones.Add(Setting.Bone.BoneName, &bAlreadySeen);
		if (bAlreadySeen)
		{
			FFormatNamedArguments Args;
			Args.Add(TEXT("BoneName"), FText::FromName(Setting.Bone.BoneName));
			MessageLog.Warning(*FText::Format(
				LOCTEXT("DuplicateBone", "@@ lists bone {BoneName} more than once. Only the last entry is used."), Args).ToString(), GraphNode);
		}
	}
}

FText StylizedDynamicsGraphNode::BuildTitle(const FText& ControllerDescription, int32 BoneCount, bool bMultiLine)
{
	FFormatNamedArguments Args;
	Args.Add(TEXT("ControllerDescription"), ControllerDescription);
	Args.Add(TEXT("BoneCount"), FText::AsNumber(BoneCount));

	return bMultiLine
		? FText::Format(LOCTEXT("TitleMultiLine", "{ControllerDescription}\n{BoneCount} Bones"), Args)
		: FText::Format(LOCTEXT("TitleSingleLine", "{ControllerDescription} - {BoneCount} Bones"), Args);
}

#undef LOCTEXT_NAMESPACE
