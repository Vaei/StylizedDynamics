// Copyright (c) Jared Taylor

#include "AnimNode_StylizedDynamics.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimStats.h"
#include "Engine/Engine.h"

#if WITH_EDITOR
#include "Components/SkeletalMeshComponent.h"
#include "SceneManagement.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(AnimNode_StylizedDynamics)

namespace FStylizedDynamicsCVars
{
	static int32 EnableStylizedDynamics = 1;
	static FAutoConsoleVariableRef CVarEnableStylizedDynamics(
		TEXT("a.StylizedDynamics.Enable"),
		EnableStylizedDynamics,
		TEXT("Enable stylized secondary motion. Disabled passes the authored pose straight through.\n")
		TEXT("0: Disable, 1: Enable"),
		ECVF_Default);
}

#if ENABLE_ANIM_DRAW_DEBUG
namespace FStylizedDynamicsCVars
{
	static int32 DebugStylizedDynamics = 0;
	static FAutoConsoleVariableRef CVarDebugStylizedDynamics(
		TEXT("a.StylizedDynamics.Debug"),
		DebugStylizedDynamics,
		TEXT("Draw authored targets, solved positions, displacement and velocity for every simulated bone.\n")
		TEXT("0: Disable, 1: Enable"),
		ECVF_Default);
}
#endif

void FAnimNode_StylizedDynamics::Initialize_AnyThread(const FAnimationInitializeContext& Context)
{
	DECLARE_SCOPE_HIERARCHICAL_COUNTER_ANIMNODE(Initialize_AnyThread)
	FAnimNode_SkeletalControlBase::Initialize_AnyThread(Context);

	PendingDeltaTime = 0.f;
	TimeSinceLastEvaluation = 0.f;
	PoseSolver.RequestInitialize();
	PoseSolver.RequestReset();
}

void FAnimNode_StylizedDynamics::CacheBones_AnyThread(const FAnimationCacheBonesContext& Context)
{
	DECLARE_SCOPE_HIERARCHICAL_COUNTER_ANIMNODE(CacheBones_AnyThread)
	FAnimNode_SkeletalControlBase::CacheBones_AnyThread(Context);

	PoseSolver.RequestInitialize();
}

void FAnimNode_StylizedDynamics::InitializeBoneReferences(const FBoneContainer& RequiredBones)
{
	DECLARE_SCOPE_HIERARCHICAL_COUNTER_ANIMNODE(InitializeBoneReferences)

	// The solver resolves its own references; this pass exists for the editor's missing-bone warnings.
	for (FStylizedDynamicsBoneSettings& Setting : Bones.BoneSettings)
	{
		InitializeAndValidateBoneRef(Setting.Bone, RequiredBones);
	}

	for (FStylizedDynamicsChainSettings& Chain : Chains.Chains)
	{
		InitializeAndValidateBoneRef(Chain.RootBone, RequiredBones);
		if (Chain.EndBone.BoneName != NAME_None)
		{
			InitializeAndValidateBoneRef(Chain.EndBone, RequiredBones);
		}
	}
}

bool FAnimNode_StylizedDynamics::IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones)
{
	// The bone array is bindable, so validity is decided against the incoming data rather than the last build.
	return Bones.BoneSettings.Num() > 0 || Chains.Chains.Num() > 0;
}

void FAnimNode_StylizedDynamics::ResetDynamics(ETeleportType InTeleportType)
{
	FAnimNode_SkeletalControlBase::ResetDynamics(InTeleportType);

	if (InTeleportType != ETeleportType::None)
	{
		PoseSolver.RequestReset();
	}
}

void FAnimNode_StylizedDynamics::PreUpdate(const UAnimInstance* InAnimInstance)
{
#if ENABLE_ANIM_DRAW_DEBUG
	// GEngine's on-screen messages are not thread safe, and node evaluation runs on a worker, so this is
	// posted here instead - PreUpdate is the one hook guaranteed to be on the game thread.
	if (!ShouldDrawDebug() || GEngine == nullptr)
	{
		return;
	}

	const FColor Color = CachedBlendWeight > 0.5f ? FColor::Green : FColor::Silver;
	GEngine->AddOnScreenDebugMessage(reinterpret_cast<uint64>(this), 0.1f, Color, GetDebugScreenText());
#endif
}

#if ENABLE_ANIM_DRAW_DEBUG
FString FAnimNode_StylizedDynamics::GetDebugScreenText() const
{
	return FString::Printf(TEXT("Stylized Dynamics  |  Blend %.2f  |  Bones %d"),
		CachedBlendWeight, PoseSolver.GetNumEntries());
}
#endif

void FAnimNode_StylizedDynamics::UpdateInternal(const FAnimationUpdateContext& Context)
{
	DECLARE_SCOPE_HIERARCHICAL_COUNTER_ANIMNODE(UpdateInternal)
	FAnimNode_SkeletalControlBase::UpdateInternal(Context);

	CachedBlendWeight = Context.GetFinalBlendWeight();

	const float DeltaTime = Context.GetDeltaTime();
	PendingDeltaTime += DeltaTime;
	TimeSinceLastEvaluation += DeltaTime;

	// A long frame is a hitch, a seek or a resumed pause, none of which should read as animated motion.
	if (DeltaTime > TeleportDeltaTimeThreshold)
	{
		PendingDeltaTime = 0.f;
		RequestReset();
	}
}

void FAnimNode_StylizedDynamics::RequestReset()
{
	PoseSolver.RequestReset();

#if WITH_EDITORONLY_DATA
	++ResetCount;
#endif
}

void FAnimNode_StylizedDynamics::EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms)
{
	DECLARE_SCOPE_HIERARCHICAL_COUNTER_ANIMNODE(EvaluateSkeletalControl_AnyThread)
	check(OutBoneTransforms.Num() == 0);

	// Left to accumulate rather than cleared, so re-enabling reinitialises through the usual gap check
	// instead of resuming against a target the pose left behind long ago.
	if (FStylizedDynamicsCVars::EnableStylizedDynamics == 0)
	{
		return;
	}

	PoseSolver.InitializeIfNeeded(Bones.BoneSettings, Chains.Chains, Output.AnimInstanceProxy->GetRequiredBones());
	if (!PoseSolver.IsValid())
	{
		return;
	}

	// A gap long enough to matter means the pose being resumed against is unrelated to the one left off at.
	if (TimeSinceLastEvaluation > TeleportDeltaTimeThreshold)
	{
		PendingDeltaTime = 0.f;
		RequestReset();
	}
	TimeSinceLastEvaluation = 0.f;

	FStylizedDynamicsSolveParams Params;
	BuildSolveParams(Output, Params);
	PendingDeltaTime = 0.f;

	PoseSolver.Solve(Output.Pose, &Output.Curve, Params, OutBoneTransforms);

	DrawDebug(Output);
}

void FAnimNode_StylizedDynamics::BuildSolveParams(FComponentSpacePoseContext& Output, FStylizedDynamicsSolveParams& OutParams) const
{
	OutParams.DeltaTime = PendingDeltaTime;
	OutParams.SimulationSpace = SimulationSpace;
	OutParams.bIgnoreRootTranslation = bIgnoreRootTranslation;
	OutParams.bUseRootRotation = bUseRootRotation;
	OutParams.SimulationFrequency = SimulationFrequency;
	OutParams.Global = Global;
	OutParams.TeleportDistanceThreshold = TeleportDistanceThreshold;

	const FTransform& ComponentToWorld = Output.AnimInstanceProxy->GetComponentTransform();

	OutParams.GravityInComponentSpace = bUseWorldGravityDirection
		? ComponentToWorld.InverseTransformVectorNoScale(FVector(0.f, 0.f, -1.f)) * GravityMagnitude
		: FVector(0.f, 0.f, -GravityMagnitude);

	const FVector TorqueRadians = FVector::DegreesToRadians(ExternalTorque);
	OutParams.ExternalForceInComponentSpace = bExternalForceIsWorldSpace ? ComponentToWorld.InverseTransformVectorNoScale(ExternalForce) : ExternalForce;
	OutParams.ExternalTorqueInComponentSpace = bExternalForceIsWorldSpace ? ComponentToWorld.InverseTransformVectorNoScale(TorqueRadians) : TorqueRadians;
}

bool FAnimNode_StylizedDynamics::ShouldDrawDebug() const
{
#if ENABLE_ANIM_DRAW_DEBUG
	bool bDraw = FStylizedDynamicsCVars::DebugStylizedDynamics > 0;
#if WITH_EDITORONLY_DATA
	bDraw |= bEnableDebugDraw;
#endif
	return bDraw;
#else
	return false;
#endif
}

void FAnimNode_StylizedDynamics::DrawDebug(FComponentSpacePoseContext& Output) const
{
#if ENABLE_ANIM_DRAW_DEBUG
	if (!ShouldDrawDebug())
	{
		return;
	}

#if WITH_EDITORONLY_DATA
	const float LifeTime = DebugLifeTime > 0.f ? DebugLifeTime : -1.f;
#else
	const float LifeTime = -1.f;
#endif

	// AnimDrawDebug takes world space and queues onto the game thread, so it is safe from a worker evaluation.
	const FTransform& ComponentToWorld = Output.AnimInstanceProxy->GetComponentTransform();

	for (int32 EntryIndex = 0; EntryIndex < PoseSolver.GetNumEntries(); ++EntryIndex)
	{
		const FVector Authored = ComponentToWorld.TransformPosition(PoseSolver.GetAuthoredTransform(EntryIndex).GetTranslation());
		const FVector Solved = ComponentToWorld.TransformPosition(PoseSolver.GetSolvedTransform(EntryIndex).GetTranslation());

		Output.AnimInstanceProxy->AnimDrawDebugSphere(Authored, 1.5f, 8, FColor::Green, false, LifeTime, 0.2f);
		Output.AnimInstanceProxy->AnimDrawDebugSphere(Solved, 1.5f, 8, FColor::Red, false, LifeTime, 0.2f);
		Output.AnimInstanceProxy->AnimDrawDebugLine(Authored, Solved, FColor::Yellow, false, LifeTime, 0.2f);

		const FVector Velocity = ComponentToWorld.TransformVectorNoScale(PoseSolver.GetBoneState(EntryIndex).LinearVelocity);
		if (!Velocity.IsNearlyZero())
		{
			Output.AnimInstanceProxy->AnimDrawDebugDirectionalArrow(Solved, Solved + Velocity * 0.1f, 3.f, FColor::Cyan, false, LifeTime, 0.2f);
		}
	}
#endif
}

#if WITH_EDITOR
void FAnimNode_StylizedDynamics::ConditionalDebugDraw(FPrimitiveDrawInterface* PDI, USkeletalMeshComponent* MeshComp) const
{
	if (!PDI || !MeshComp || PoseSolver.GetNumEntries() == 0)
	{
		return;
	}

	const FTransform& ComponentToWorld = MeshComp->GetComponentTransform();

	for (int32 EntryIndex = 0; EntryIndex < PoseSolver.GetNumEntries(); ++EntryIndex)
	{
		const FVector Authored = ComponentToWorld.TransformPosition(PoseSolver.GetAuthoredTransform(EntryIndex).GetTranslation());
		const FVector Solved = ComponentToWorld.TransformPosition(PoseSolver.GetSolvedTransform(EntryIndex).GetTranslation());

		DrawWireSphere(PDI, Authored, FLinearColor::Green, 1.5f, 8, SDPG_Foreground);
		DrawWireSphere(PDI, Solved, FLinearColor::Red, 1.5f, 8, SDPG_Foreground);
		PDI->DrawLine(Authored, Solved, FLinearColor::Yellow, SDPG_Foreground);

		const FVector Velocity = ComponentToWorld.TransformVectorNoScale(PoseSolver.GetBoneState(EntryIndex).LinearVelocity);
		if (!Velocity.IsNearlyZero())
		{
			PDI->DrawLine(Solved, Solved + Velocity * 0.1f, FLinearColor(0.f, 1.f, 1.f), SDPG_Foreground);
		}
	}
}
#endif

void FAnimNode_StylizedDynamics::GatherDebugData(FNodeDebugData& DebugData)
{
	DECLARE_SCOPE_HIERARCHICAL_COUNTER_ANIMNODE(GatherDebugData)

	FString DebugLine = DebugData.GetNodeName(this);
#if WITH_EDITORONLY_DATA
	DebugLine += FString::Printf(TEXT("(Bones: %d, Chains: %d, Simulated: %d, Resets: %d) "),
		Bones.BoneSettings.Num(), Chains.Chains.Num(), PoseSolver.GetNumEntries(), ResetCount);
#else
	DebugLine += FString::Printf(TEXT("(Bones: %d, Chains: %d, Simulated: %d) "),
		Bones.BoneSettings.Num(), Chains.Chains.Num(), PoseSolver.GetNumEntries());
#endif
	AddDebugNodeData(DebugLine);

	DebugData.AddDebugItem(DebugLine);
	ComponentPose.GatherDebugData(DebugData);
}
