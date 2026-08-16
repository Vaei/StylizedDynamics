// Copyright (c) Jared Taylor

#pragma once

#include "CoreMinimal.h"

class FCompilerResultsLog;
class UAnimGraphNode_Base;
class USkeletalMeshComponent;
class FPrimitiveDrawInterface;
struct FAnimNode_StylizedDynamics;

namespace StylizedDynamicsGraphNode
{
	/** Warnings shared by every Stylized Dynamics graph node. Bone name validation is handled by the base class. */
	void Validate(const FAnimNode_StylizedDynamics& Node, UAnimGraphNode_Base* GraphNode, FCompilerResultsLog& MessageLog);

	/** Node title, given the controller description and the configured bone count. */
	FText BuildTitle(const FText& ControllerDescription, int32 BoneCount, bool bMultiLine);
}
