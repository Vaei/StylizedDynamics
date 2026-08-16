// Copyright (c) Jared Taylor

#pragma once

#include "CoreMinimal.h"
#include "BoneControllers/AnimNode_SkeletalControlBase.h"
#include "StylizedDynamicsPoseSolver.h"
#include "StylizedDynamicsTypes.h"

#include "AnimNode_StylizedDynamics.generated.h"

class FPrimitiveDrawInterface;
class USkeletalMeshComponent;

/**
 * Adds stylized secondary motion to the authored pose: selected bones lag, overshoot and settle against their
 * animated transforms. Not a physics simulation - nonphysical values are the point.
 */
USTRUCT(BlueprintInternalUseOnly)
struct STYLIZEDDYNAMICS_API FAnimNode_StylizedDynamics : public FAnimNode_SkeletalControlBase
{
	GENERATED_BODY()

	/** Individually configured bones. Bindable, so a whole setup can be swapped from the graph. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Setup, meta=(PinHiddenByDefault))
	FStylizedDynamicsBones Bones;

	/** Whole chains configured from one entry, for spines and tails. An entry in Bones overrides a chain for the same bone. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Setup, meta=(PinHiddenByDefault))
	FStylizedDynamicsChains Chains;

	/** Multiplied into every bone's matching setting, so one shared bone setup can be dialled up or down as a whole. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Global, meta=(PinHiddenByDefault))
	FStylizedDynamicsGlobalSettings Global;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Setup, meta=(PinHiddenByDefault))
	EStylizedDynamicsSpace SimulationSpace = EStylizedDynamicsSpace::ComponentSpace;

	/** Solve relative to the root bone's translation, so travelling animations do not drag every bone backwards. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Root Motion", meta=(PinHiddenByDefault))
	bool bIgnoreRootTranslation = true;

	/** Let the root bone's rotation drive secondary motion. Off factors it out. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Root Motion", meta=(PinHiddenByDefault))
	bool bUseRootRotation = false;

	/** Fixed simulation rate. Frame time is accumulated and consumed in whole steps, so the result does not vary with frame rate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Simulation, meta=(PinHiddenByDefault, UIMin="30", ClampMin="1", UIMax="120", ForceUnits="Hz"))
	float SimulationFrequency = 60.f;

	/** Take gravity from the world, so a tilted or upside-down character sags correctly. Off uses component down, matching the animation modifier exactly. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Simulation, meta=(PinHiddenByDefault))
	bool bUseWorldGravityDirection = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Simulation, meta=(PinHiddenByDefault, UIMin="0", ClampMin="0", ForceUnits="cm/s2"))
	float GravityMagnitude = 980.f;

	/**
	 * Linear acceleration pushing every bone, for wind, explosions, vehicle motion and so on. An acceleration
	 * rather than a force, since the solver is massless, so a bone settles at roughly Force / Translation
	 * Stiffness away from its authored position.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="External Force", meta=(PinHiddenByDefault, ForceUnits="cm/s2"))
	FVector ExternalForce = FVector::ZeroVector;

	/** Angular acceleration about this axis, for swirl and spin. Magnitude is the rate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="External Force", meta=(PinHiddenByDefault, ForceUnits="deg/s2"))
	FVector ExternalTorque = FVector::ZeroVector;

	/** External Force and Torque are world space. Off treats them as component space, so they follow the mesh. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="External Force", meta=(PinHiddenByDefault))
	bool bExternalForceIsWorldSpace = true;

	/** A frame longer than this is treated as a time discontinuity and reinitialises the simulation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Simulation, meta=(UIMin="0.05", ClampMin="0.01", ForceUnits="s"), AdvancedDisplay)
	float TeleportDeltaTimeThreshold = 0.25f;

	/** A bone whose target jumps further than this in one step reinitialises rather than firing an impulse. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Simulation, meta=(UIMin="10", ClampMin="1", ForceUnits="cm"), AdvancedDisplay)
	float TeleportDistanceThreshold = 100.f;

#if WITH_EDITORONLY_DATA
	/** Draw authored targets, solved positions, displacement and velocity. Also togglable with a.StylizedDynamics.Debug. */
	UPROPERTY(EditAnywhere, Category=Debug)
	bool bEnableDebugDraw = false;

	UPROPERTY(EditAnywhere, Category=Debug, meta=(EditCondition="bEnableDebugDraw", ForceUnits="s"))
	float DebugLifeTime = 0.f;
#endif

	FAnimNode_StylizedDynamics() = default;

#if WITH_EDITOR
	/** Persona viewport visualisation, driven from the editor node's Draw. */
	void ConditionalDebugDraw(FPrimitiveDrawInterface* PDI, USkeletalMeshComponent* MeshComp) const;
#endif

	// FAnimNode_Base interface
	virtual void Initialize_AnyThread(const FAnimationInitializeContext& Context) override;
	virtual void CacheBones_AnyThread(const FAnimationCacheBonesContext& Context) override;
	virtual void GatherDebugData(FNodeDebugData& DebugData) override;
	virtual bool NeedsDynamicReset() const override { return true; }
	virtual void ResetDynamics(ETeleportType InTeleportType) override;

	/** On-screen debug text has to be posted from the game thread, which is the only reason this exists. */
	virtual bool HasPreUpdate() const override { return true; }
	virtual void PreUpdate(const UAnimInstance* InAnimInstance) override;
	// End of FAnimNode_Base interface

protected:
	// FAnimNode_SkeletalControlBase interface
	virtual void UpdateInternal(const FAnimationUpdateContext& Context) override;
	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;
	virtual void InitializeBoneReferences(const FBoneContainer& RequiredBones) override;
	// End of FAnimNode_SkeletalControlBase interface

protected:

	/** Clears the simulation on the next evaluation, seeded so it produces no impulse. */
	void RequestReset();

	/** Fills the solve params from this node. Subclasses override to substitute blended values. */
	virtual void BuildSolveParams(FComponentSpacePoseContext& Output, FStylizedDynamicsSolveParams& OutParams) const;

	/** True when either the CVar or the per-node toggle has debug drawing on. */
	bool ShouldDrawDebug() const;

#if ENABLE_ANIM_DRAW_DEBUG
	/** One line of on-screen status. Read on the game thread from PreUpdate, so it must only touch simple state. */
	virtual FString GetDebugScreenText() const;
#endif

	virtual void DrawDebug(FComponentSpacePoseContext& Output) const;

	FStylizedDynamicsPoseSolver PoseSolver;

	/**
	 * Time banked by updates that have not been evaluated yet.
	 *
	 * Update and evaluate are not paired one to one - update rate optimisation, cached poses, state blends and
	 * the preview viewport all break that - so the time is accumulated and spent whenever evaluation next runs.
	 */
	float PendingDeltaTime = 0.f;

	/** Only a genuinely long absence means the node was LOD disabled or off the active branch long enough to matter. */
	float TimeSinceLastEvaluation = 0.f;

	/** This node's accumulated weight in the graph, which is what tells a blended-out slot from an active one. */
	float CachedBlendWeight = 0.f;

#if WITH_EDITORONLY_DATA
	/** Diagnostic only. A count that climbs every frame means something upstream is thrashing the simulation. */
	int32 ResetCount = 0;
#endif
};
