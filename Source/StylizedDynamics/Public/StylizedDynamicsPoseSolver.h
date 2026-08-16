// Copyright (c) Jared Taylor

#pragma once

#include "CoreMinimal.h"
#include "BonePose.h"
#include "Misc/HashBuilder.h"
#include "StylizedDynamicsTypes.h"

struct FBoneContainer;
struct FBlendedCurve;

/** Per-evaluation inputs shared by the anim graph node and the animation modifier. */
struct FStylizedDynamicsSolveParams
{
	float DeltaTime = 0.f;

	EStylizedDynamicsSpace SimulationSpace = EStylizedDynamicsSpace::ComponentSpace;

	/** Solve relative to the root bone's translation, so travelling animations do not drag every bone. */
	bool bIgnoreRootTranslation = true;

	/** Let the root bone's rotation drive secondary motion. Off factors it out. */
	bool bUseRootRotation = false;

	FVector GravityInComponentSpace = FVector(0.f, 0.f, -980.f);

	/** Linear acceleration from wind, an explosion, a vehicle and so on. Component space. */
	FVector ExternalForceInComponentSpace = FVector::ZeroVector;

	/** Angular acceleration in radians, about a component space axis. */
	FVector ExternalTorqueInComponentSpace = FVector::ZeroVector;

	/** Fixed simulation rate in Hz. Frame time is accumulated and consumed in whole steps of 1/Frequency. */
	float SimulationFrequency = 60.f;

	/** Interpolate the output between simulation steps. Off for baking, which samples exactly on step boundaries. */
	bool bInterpolateOutput = true;

	/** Node-wide multipliers folded into every bone. Passed by value because state blending recomputes it per frame. */
	FStylizedDynamicsGlobalSettings Global;

	/** A target jumping further than this in one step reinitialises that bone rather than firing an impulse. */
	float TeleportDistanceThreshold = 100.f;
};

/**
 * Drives FStylizedDynamicsSolver across a whole configured bone set against a component space pose.
 *
 * Depends only on Engine pose types, never on AnimGraphRuntime, so the animation modifier runs the identical
 * code path as the runtime node rather than a reimplementation of it.
 */
class STYLIZEDDYNAMICS_API FStylizedDynamicsPoseSolver
{
public:

	/**
	 * Rebuilds only when the bone set, mesh or LOD has actually changed. The hash covers bone names rather
	 * than values, so pin driven weights and state blending never restructure the solver.
	 *
	 * @note InBoneSettings must outlive the solver. Both call sites hold it as a member, which is what lets
	 *       settings be tuned live in PIE and driven from the graph.
	 */
	void InitializeIfNeeded(TArray<FStylizedDynamicsBoneSettings>& InBoneSettings,
		TArray<FStylizedDynamicsChainSettings>& InChains, const FBoneContainer& RequiredBones);

	/** Forces the next InitializeIfNeeded to rebuild regardless of the hash. */
	void RequestInitialize() { bNeedsInit = true; }

	void Release();

	/** Reinitialises every bone from its authored pose on the next solve, without generating an impulse. */
	void RequestReset() { bResetRequested = true; }

	bool IsValid() const { return Entries.Num() > 0 && BoneSettings != nullptr && Chains != nullptr; }
	int32 GetNumEntries() const { return Entries.Num(); }

	/** OutBoneTransforms is appended in ascending compact pose index order, as LocalBlendCSBoneTransforms requires. */
	void Solve(FCSPose<FCompactPose>& Pose, const FBlendedCurve* Curves, const FStylizedDynamicsSolveParams& Params,
		TArray<FBoneTransform>& OutBoneTransforms);

	void SnapshotState(TArray<FStylizedDynamicsBoneState>& OutState) const;
	bool HasConverged(const TArray<FStylizedDynamicsBoneState>& Previous, const FStylizedDynamicsLoopTolerances& Tolerances) const;

	/**
	 * Parent relative transform of a solved bone, which is what an animation track stores. Valid immediately
	 * after Solve, against the same unmodified pose that was solved.
	 */
	FTransform GetSolvedLocalTransform(FCSPose<FCompactPose>& Pose, int32 EntryIndex) const;

	FCompactPoseBoneIndex GetBoneIndex(int32 EntryIndex) const { return Entries[EntryIndex].BoneIndex; }
	FName GetBoneName(int32 EntryIndex) const { return Entries[EntryIndex].BoneName; }
	const FTransform& GetAuthoredTransform(int32 EntryIndex) const { return AuthoredComponentSpace[EntryIndex]; }
	const FTransform& GetSolvedTransform(int32 EntryIndex) const { return SolvedComponentSpace[EntryIndex]; }
	const FStylizedDynamicsBoneState& GetBoneState(int32 EntryIndex) const { return States[EntryIndex]; }

private:

	struct FEntry
	{
		FName BoneName = NAME_None;

		/** Index into the explicit bone array, or INDEX_NONE when this entry came from a chain. */
		int32 SettingsIndex = INDEX_NONE;

		/** Index into the chain array, or INDEX_NONE when this entry is an explicit bone. */
		int32 ChainIndex = INDEX_NONE;

		/** 0 at the chain's first bone, 1 at its last. Unused for explicit bones. */
		float ChainAlpha = 0.f;

		/** Bones the owning chain covers, so the contribution can be normalised across it. */
		int32 ChainBoneCount = 0;

		FCompactPoseBoneIndex BoneIndex = FCompactPoseBoneIndex(INDEX_NONE);
		FCompactPoseBoneIndex ParentBoneIndex = FCompactPoseBoneIndex(INDEX_NONE);

		/** Nearest ancestor that is also simulated, so a child can inherit its parent's secondary motion. */
		int32 AncestorEntry = INDEX_NONE;

		/** Cardinal axis down the bone, used when the settings leave the stretch axis on Automatic. */
		FVector AutoStretchAxis = FVector::XAxisVector;
	};

	/** Cardinal axis nearest the reference pose direction from a bone to its first child, in that bone's space. */
	static FVector ResolveStretchAxis(const FBoneContainer& RequiredBones, FCompactPoseBoneIndex BoneIndex);

	/** Walks Root to End, or follows first children to the end of the branch when End is unset. */
	static bool ResolveChainBones(const FBoneContainer& RequiredBones, const FCompactPoseBoneIndex& Root, const FCompactPoseBoneIndex& End, TArray<FCompactPoseBoneIndex>& OutBones);

	/** Working component space transform of an arbitrary bone, accounting for any simulated ancestor. */
	FTransform GetWorkingTransform(FCSPose<FCompactPose>& Pose, const FCompactPoseBoneIndex& BoneIndex, int32 AncestorEntry) const;

	/** Re-parents a solved transform onto its ancestor's deviation, without that deviation entering the solve. */
	FTransform CarryAncestorDeviation(const FTransform& InComponentSpace, int32 AncestorEntry) const;

	/** Covers only what changes the solver's structure: bone identity, the mesh it resolves against, and LOD. */
	static FHashBuilder BuildHash(const TArray<FStylizedDynamicsBoneSettings>& InBoneSettings,
		const TArray<FStylizedDynamicsChainSettings>& InChains, const FBoneContainer& RequiredBones);

	void Initialize(TArray<FStylizedDynamicsBoneSettings>& InBoneSettings,
		TArray<FStylizedDynamicsChainSettings>& InChains, const FBoneContainer& RequiredBones);

	const TArray<FStylizedDynamicsBoneSettings>* BoneSettings = nullptr;
	const TArray<FStylizedDynamicsChainSettings>* Chains = nullptr;

	/** Sorted ascending by BoneIndex, which the bone container guarantees is parents before children. */
	TArray<FEntry> Entries;

	TArray<FStylizedDynamicsBoneState> States;
	TArray<FTransform> AuthoredComponentSpace;

	/** Deliberately holds the authored scale, never the squash and stretch, so descendants' frames stay clean. */
	TArray<FTransform> SolvedComponentSpace;

	TArray<FVector> SolvedStretch;

	/** Leftover frame time carried between evaluations, so the fixed step is honoured across variable frames. */
	float SimulationTimeAccumulator = 0.f;

	uint32 HashInitializedWith = 0;
	bool bNeedsInit = true;

	bool bResetRequested = true;

	/** Ceiling on catch-up work after a hitch. Not exposed; it exists to bound cost, not to shape the look. */
	static constexpr int32 MaxStepsPerEvaluation = 8;
};
