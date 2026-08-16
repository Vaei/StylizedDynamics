// Copyright (c) Jared Taylor

#include "StylizedDynamicsPoseSolver.h"

#include "Algo/Reverse.h"
#include "Animation/AnimCurveTypes.h"
#include "BoneContainer.h"
#include "StylizedDynamicsSolver.h"


FHashBuilder FStylizedDynamicsPoseSolver::BuildHash(const TArray<FStylizedDynamicsBoneSettings>& InBoneSettings,
	const TArray<FStylizedDynamicsChainSettings>& InChains, const FBoneContainer& RequiredBones)
{
	FHashBuilder Hash;

	Hash << RequiredBones.GetSkeletonAsset();
	Hash << RequiredBones.GetSkeletalMeshAsset();
	Hash << RequiredBones.GetCompactPoseNumBones();

	for (const FStylizedDynamicsBoneSettings& Setting : InBoneSettings)
	{
		// Names and enablement only. Weights are pin drivable, so hashing them would restructure the solver
		// every time a value was animated.
		Hash << Setting.Bone.BoneName;
		Hash << static_cast<uint8>(Setting.bEnabled ? 1 : 0);
	}

	for (const FStylizedDynamicsChainSettings& Chain : InChains)
	{
		// Only the endpoints change which bones exist; the bias that distributes across them is evaluated
		// per frame, so it can be tuned live without a rebuild.
		Hash << Chain.RootBone.BoneName;
		Hash << Chain.EndBone.BoneName;
		Hash << static_cast<uint8>(Chain.bEnabled ? 1 : 0);
	}

	return Hash;
}

bool FStylizedDynamicsPoseSolver::ResolveChainBones(const FBoneContainer& RequiredBones, const FCompactPoseBoneIndex& Root, 
	const FCompactPoseBoneIndex& End, TArray<FCompactPoseBoneIndex>& OutBones)
{
	OutBones.Reset();

	const int32 NumBones = RequiredBones.GetCompactPoseNumBones();

	if (End != INDEX_NONE)
	{
		// Walking up from the end is the only direction the hierarchy can be traversed unambiguously.
		for (FCompactPoseBoneIndex Current = End; Current != INDEX_NONE; Current = RequiredBones.GetParentBoneIndex(Current))
		{
			OutBones.Add(Current);

			if (Current == Root)
			{
				Algo::Reverse(OutBones);
				return true;
			}

			if (OutBones.Num() > NumBones)
			{
				break;
			}
		}

		OutBones.Reset();
		return false;
	}

	// No end bone, so follow the first child at each level to the end of the branch.
	FCompactPoseBoneIndex Current = Root;
	while (Current != INDEX_NONE && OutBones.Num() <= NumBones)
	{
		OutBones.Add(Current);

		FCompactPoseBoneIndex FirstChild(INDEX_NONE);
		for (int32 Candidate = Current.GetInt() + 1; Candidate < NumBones; ++Candidate)
		{
			const FCompactPoseBoneIndex CandidateIndex(Candidate);
			if (RequiredBones.GetParentBoneIndex(CandidateIndex) == Current)
			{
				FirstChild = CandidateIndex;
				break;
			}
		}

		Current = FirstChild;
	}

	return OutBones.Num() > 0;
}

FVector FStylizedDynamicsPoseSolver::ResolveStretchAxis(const FBoneContainer& RequiredBones, FCompactPoseBoneIndex BoneIndex)
{
	const int32 NumBones = RequiredBones.GetCompactPoseNumBones();
	for (int32 Candidate = BoneIndex.GetInt() + 1; Candidate < NumBones; ++Candidate)
	{
		const FCompactPoseBoneIndex CandidateIndex(Candidate);
		if (RequiredBones.GetParentBoneIndex(CandidateIndex) != BoneIndex)
		{
			continue;
		}

		// A child's reference pose translation is the direction down the bone, expressed in this bone's space.
		// Snapped to a cardinal axis because a scale off the axes is a shear, which FTransform cannot hold.
		const FVector Direction = RequiredBones.GetRefPoseTransform(CandidateIndex).GetTranslation().GetAbs();
		if (Direction.X >= Direction.Y && Direction.X >= Direction.Z)
		{
			return FVector::XAxisVector;
		}
		return Direction.Y >= Direction.Z ? FVector::YAxisVector : FVector::ZAxisVector;
	}

	return FVector::XAxisVector;
}

void FStylizedDynamicsPoseSolver::InitializeIfNeeded(TArray<FStylizedDynamicsBoneSettings>& InBoneSettings,
	TArray<FStylizedDynamicsChainSettings>& InChains, const FBoneContainer& RequiredBones)
{
	const uint32 Hash = BuildHash(InBoneSettings, InChains, RequiredBones).GetHash();
	bNeedsInit |= HashInitializedWith != Hash;

	if (!bNeedsInit)
	{
		// The arrays may have been rebound to identical-shaped copies, so the pointers refresh regardless.
		BoneSettings = &InBoneSettings;
		Chains = &InChains;
		return;
	}

	Initialize(InBoneSettings, InChains, RequiredBones);

	bNeedsInit = false;
	HashInitializedWith = Hash;
}

void FStylizedDynamicsPoseSolver::Initialize(TArray<FStylizedDynamicsBoneSettings>& InBoneSettings,
	TArray<FStylizedDynamicsChainSettings>& InChains, const FBoneContainer& RequiredBones)
{
	BoneSettings = &InBoneSettings;
	Chains = &InChains;
	Entries.Reset();

	if (!RequiredBones.IsValid())
	{
		Release();
		return;
	}

	for (int32 SettingsIndex = 0; SettingsIndex < InBoneSettings.Num(); ++SettingsIndex)
	{
		FStylizedDynamicsBoneSettings& Setting = InBoneSettings[SettingsIndex];
		if (!Setting.bEnabled)
		{
			continue;
		}

		// Resolved here rather than relying on CacheBones, because a graph bound bone array can change
		// without the node ever being re-cached.
		Setting.Bone.Initialize(RequiredBones);
		if (!Setting.Bone.IsValidToEvaluate(RequiredBones))
		{
			continue;
		}

		const FCompactPoseBoneIndex BoneIndex = Setting.Bone.GetCompactPoseIndex(RequiredBones);
		if (BoneIndex == INDEX_NONE)
		{
			continue;
		}

		// A bone listed twice would otherwise be simulated against its own output, so the last entry wins.
		if (FEntry* Existing = Entries.FindByPredicate([BoneIndex](const FEntry& Entry) { return Entry.BoneIndex == BoneIndex; }))
		{
			Existing->SettingsIndex = SettingsIndex;
			Existing->ChainIndex = INDEX_NONE;
			continue;
		}

		FEntry& Entry = Entries.AddDefaulted_GetRef();
		Entry.BoneName = Setting.Bone.BoneName;
		Entry.SettingsIndex = SettingsIndex;
		Entry.BoneIndex = BoneIndex;
		Entry.ParentBoneIndex = RequiredBones.GetParentBoneIndex(BoneIndex);
	}

	TArray<FCompactPoseBoneIndex> ChainBones;
	for (int32 ChainIndex = 0; ChainIndex < InChains.Num(); ++ChainIndex)
	{
		FStylizedDynamicsChainSettings& Chain = InChains[ChainIndex];
		if (!Chain.bEnabled)
		{
			continue;
		}

		Chain.RootBone.Initialize(RequiredBones);
		Chain.EndBone.Initialize(RequiredBones);

		if (!Chain.RootBone.IsValidToEvaluate(RequiredBones))
		{
			continue;
		}

		const FCompactPoseBoneIndex ChainRoot = Chain.RootBone.GetCompactPoseIndex(RequiredBones);
		const FCompactPoseBoneIndex ChainEnd = Chain.EndBone.IsValidToEvaluate(RequiredBones)
			? Chain.EndBone.GetCompactPoseIndex(RequiredBones)
			: FCompactPoseBoneIndex(INDEX_NONE);

		if (!ResolveChainBones(RequiredBones, ChainRoot, ChainEnd, ChainBones))
		{
			continue;
		}

		const int32 LastChainIndex = FMath::Max(ChainBones.Num() - 1, 1);
		for (int32 Link = 0; Link < ChainBones.Num(); ++Link)
		{
			const FCompactPoseBoneIndex BoneIndex = ChainBones[Link];

			// An explicit entry for the same bone overrides the chain rather than fighting it.
			if (Entries.ContainsByPredicate([BoneIndex](const FEntry& Entry) { return Entry.BoneIndex == BoneIndex; }))
			{
				continue;
			}

			FEntry& Entry = Entries.AddDefaulted_GetRef();
			Entry.BoneName = RequiredBones.GetReferenceSkeleton().GetBoneName(RequiredBones.GetSkeletonIndex(BoneIndex));
			Entry.ChainIndex = ChainIndex;
			Entry.ChainAlpha = static_cast<float>(Link) / static_cast<float>(LastChainIndex);
			Entry.ChainBoneCount = ChainBones.Num();
			Entry.BoneIndex = BoneIndex;
			Entry.ParentBoneIndex = RequiredBones.GetParentBoneIndex(BoneIndex);
		}
	}

	// Compact pose indices ascend parents before children, so this is both the hierarchy-safe solve order and
	// the sorted output order LocalBlendCSBoneTransforms asserts on. Details panel order cannot change results.
	Entries.Sort([](const FEntry& A, const FEntry& B) { return A.BoneIndex < B.BoneIndex; });

	for (FEntry& Entry : Entries)
	{
		FCompactPoseBoneIndex Ancestor = Entry.ParentBoneIndex;
		while (Ancestor != INDEX_NONE && Entry.AncestorEntry == INDEX_NONE)
		{
			Entry.AncestorEntry = Entries.IndexOfByPredicate([Ancestor](const FEntry& Other) { return Other.BoneIndex == Ancestor; });
			Ancestor = RequiredBones.GetParentBoneIndex(Ancestor);
		}

		Entry.AutoStretchAxis = ResolveStretchAxis(RequiredBones, Entry.BoneIndex);
	}

	States.Reset();
	States.SetNum(Entries.Num());
	AuthoredComponentSpace.SetNum(Entries.Num());
	SolvedComponentSpace.SetNum(Entries.Num());
	SolvedStretch.Init(FVector::OneVector, Entries.Num());

	bResetRequested = true;
}

void FStylizedDynamicsPoseSolver::Release()
{
	Entries.Reset();
	States.Reset();
	AuthoredComponentSpace.Reset();
	SolvedComponentSpace.Reset();
	SolvedStretch.Reset();
	bResetRequested = true;
	bNeedsInit = true;
}

FTransform FStylizedDynamicsPoseSolver::GetWorkingTransform(FCSPose<FCompactPose>& Pose, const FCompactPoseBoneIndex& BoneIndex, int32 AncestorEntry) const
{
	const FTransform Authored = Pose.GetComponentSpaceTransform(BoneIndex);
	if (AncestorEntry == INDEX_NONE)
	{
		return Authored;
	}

	if (BoneIndex == Entries[AncestorEntry].BoneIndex)
	{
		return SolvedComponentSpace[AncestorEntry];
	}

	return Authored.GetRelativeTransform(AuthoredComponentSpace[AncestorEntry]) * SolvedComponentSpace[AncestorEntry];
}

FTransform FStylizedDynamicsPoseSolver::CarryAncestorDeviation(const FTransform& InComponentSpace, int32 AncestorEntry) const
{
	if (AncestorEntry == INDEX_NONE)
	{
		return InComponentSpace;
	}

	return InComponentSpace.GetRelativeTransform(AuthoredComponentSpace[AncestorEntry]) * SolvedComponentSpace[AncestorEntry];
}

FTransform FStylizedDynamicsPoseSolver::GetSolvedLocalTransform(FCSPose<FCompactPose>& Pose, int32 EntryIndex) const
{
	const FEntry& Entry = Entries[EntryIndex];

	FTransform Local = SolvedComponentSpace[EntryIndex];
	if (Entry.ParentBoneIndex != INDEX_NONE)
	{
		Local = Local.GetRelativeTransform(GetWorkingTransform(Pose, Entry.ParentBoneIndex, Entry.AncestorEntry));
	}

	// Applied after the relative transform rather than before it, since neither operand carries the stretch.
	Local.SetScale3D(Local.GetScale3D() * SolvedStretch[EntryIndex]);
	return Local;
}

void FStylizedDynamicsPoseSolver::Solve(FCSPose<FCompactPose>& Pose, const FBlendedCurve* Curves,
	const FStylizedDynamicsSolveParams& Params, TArray<FBoneTransform>& OutBoneTransforms)
{
	if (!IsValid())
	{
		return;
	}

	if (bResetRequested)
	{
		for (FStylizedDynamicsBoneState& State : States)
		{
			State.bInitialized = false;
		}
		SimulationTimeAccumulator = 0.f;
		bResetRequested = false;
	}

	// Factoring the root out of the reference frame is what stops travelling animations from dragging every
	// bone, and what stops a loop's accumulated root translation reading as a discontinuity at the wrap.
	FTransform SimFrame = FTransform::Identity;
	if (Params.bIgnoreRootTranslation || !Params.bUseRootRotation)
	{
		const FTransform& RootTransform = Pose.GetComponentSpaceTransform(FCompactPoseBoneIndex(0));
		SimFrame = FTransform(
			Params.bUseRootRotation ? FQuat::Identity : RootTransform.GetRotation(),
			Params.bIgnoreRootTranslation ? RootTransform.GetTranslation() : FVector::ZeroVector);
	}

	FStylizedDynamicsSolveContext Context;
	Context.FixedStep = 1.f / FMath::Max(Params.SimulationFrequency, 1.f);

	// The span the current target is reached over is the frame plus whatever was already banked, since the
	// last simulated step landed that far back in time.
	const float TotalTime = SimulationTimeAccumulator + FMath::Max(Params.DeltaTime, 0.f);

	SimulationTimeAccumulator = TotalTime;
	Context.NumSteps = FMath::FloorToInt(SimulationTimeAccumulator / Context.FixedStep);
	SimulationTimeAccumulator -= Context.NumSteps * Context.FixedStep;

	// A hitch must not be paid back as a burst of catch-up steps, so the surplus is dropped rather than queued.
	if (Context.NumSteps > MaxStepsPerEvaluation)
	{
		Context.NumSteps = MaxStepsPerEvaluation;
		SimulationTimeAccumulator = 0.f;
	}

	Context.StepFraction = TotalTime > UE_SMALL_NUMBER
		? Context.FixedStep / TotalTime
		: (Context.NumSteps > 0 ? 1.f / static_cast<float>(Context.NumSteps) : 1.f);

	// How far past the last completed step real time now sits. The bake samples exactly on step boundaries,
	// so it reads the stepped state directly instead.
	Context.InterpolationAlpha = Params.bInterpolateOutput
		? FMath::Clamp(SimulationTimeAccumulator / Context.FixedStep, 0.f, 1.f)
		: 1.f;

	const float TeleportDistanceSquared = FMath::Square(FMath::Max(Params.TeleportDistanceThreshold, 0.f));

	float GlobalCurveAlpha = 1.f;
	if (Curves && Params.Global.Style.AlphaCurveName != NAME_None)
	{
		bool bHasCurve = false;
		GlobalCurveAlpha = FMath::Clamp(Curves->Get(Params.Global.Style.AlphaCurveName, bHasCurve, 1.f), 0.f, 1.f);
	}

	for (int32 EntryIndex = 0; EntryIndex < Entries.Num(); ++EntryIndex)
	{
		const FEntry& Entry = Entries[EntryIndex];

		// Chain distribution is evaluated here rather than baked in at initialisation, so the bias stays live.
		FStylizedDynamicsBoneSettings Source;
		if (Entry.ChainIndex != INDEX_NONE)
		{
			if (!Chains->IsValidIndex(Entry.ChainIndex))
			{
				continue;
			}
			Source = (*Chains)[Entry.ChainIndex].BuildSettings(Entry.ChainAlpha, Entry.ChainBoneCount);
		}
		else
		{
			if (!BoneSettings->IsValidIndex(Entry.SettingsIndex))
			{
				continue;
			}
			Source = (*BoneSettings)[Entry.SettingsIndex];
		}

		const FStylizedDynamicsBoneSettings Setting = Params.Global.Apply(Source);
		FStylizedDynamicsBoneState& State = States[EntryIndex];

		const FTransform Authored = Pose.GetComponentSpaceTransform(Entry.BoneIndex);
		AuthoredComponentSpace[EntryIndex] = Authored;

		// Solved against the authored pose, never against an ancestor's solved output. A child derives its
		// target velocity and acceleration from this, so folding the ancestor's deviation in here would make
		// every level differentiate its parent's spring response - a high-pass at each joint, multiplied by
		// Exaggeration, which is what turns a chain's tip into noise.
		FTransform Frame = SimFrame;
		if (Params.SimulationSpace == EStylizedDynamicsSpace::ParentBoneSpace && Entry.ParentBoneIndex != INDEX_NONE)
		{
			Frame = Pose.GetComponentSpaceTransform(Entry.ParentBoneIndex);
		}

		const FTransform TargetInFrame = Authored.GetRelativeTransform(Frame);

		float BoneAlpha = GlobalCurveAlpha;
		if (Curves && Setting.Style.AlphaCurveName != NAME_None)
		{
			bool bHasCurve = false;
			BoneAlpha *= FMath::Clamp(Curves->Get(Setting.Style.AlphaCurveName, bHasCurve, 1.f), 0.f, 1.f);
		}

		if (BoneAlpha < UE_KINDA_SMALL_NUMBER || !Setting.IsRelevant())
		{
			// Suppressed bones still anchor their children, but contribute nothing and hold no stale state.
			FStylizedDynamicsSolver::Reset(State, TargetInFrame);
			SolvedComponentSpace[EntryIndex] = CarryAncestorDeviation(Authored, Entry.AncestorEntry);
			SolvedStretch[EntryIndex] = FVector::OneVector;
			continue;
		}

		if (State.bInitialized && FVector::DistSquared(TargetInFrame.GetTranslation(), State.PrevTargetLocation) > TeleportDistanceSquared)
		{
			FStylizedDynamicsSolver::Reset(State, TargetInFrame);
		}

		Context.GravityInSimSpace = Frame.InverseTransformVectorNoScale(Params.GravityInComponentSpace);
		Context.ExternalForceInSimSpace = Frame.InverseTransformVectorNoScale(Params.ExternalForceInComponentSpace);
		Context.ExternalTorqueInSimSpace = Frame.InverseTransformVectorNoScale(Params.ExternalTorqueInComponentSpace);

		switch (Setting.Scale.Axis)
		{
		case EStylizedDynamicsStretchAxis::X:	Context.StretchAxisInBoneSpace = FVector::XAxisVector; break;
		case EStylizedDynamicsStretchAxis::Y:	Context.StretchAxisInBoneSpace = FVector::YAxisVector; break;
		case EStylizedDynamicsStretchAxis::Z:	Context.StretchAxisInBoneSpace = FVector::ZAxisVector; break;
		default:								Context.StretchAxisInBoneSpace = Entry.AutoStretchAxis; break;
		}

		FVector Stretch = FVector::OneVector;
		const FTransform SolvedInFrame = FStylizedDynamicsSolver::Step(Setting, State, TargetInFrame, Context, BoneAlpha, Stretch);

		// The ancestor's deviation is carried rigidly after the solve rather than driven through it, so a
		// chain still hangs together without each joint amplifying the one above it.
		const FTransform Solved = CarryAncestorDeviation(SolvedInFrame * Frame, Entry.AncestorEntry);

		// The stretch stays out of the composed frame, so it can neither be sheared by a rotation it is
		// multiplied through nor compound down a chain of simulated bones. Descendants of a stretched bone
		// still ride along, because the engine rebuilds their component space from the transform written here.
		SolvedComponentSpace[EntryIndex] = Solved;
		SolvedStretch[EntryIndex] = Stretch;

		FTransform Output = Solved;
		Output.SetScale3D(Solved.GetScale3D() * Stretch);
		OutBoneTransforms.Add(FBoneTransform(Entry.BoneIndex, Output));
	}
}

void FStylizedDynamicsPoseSolver::SnapshotState(TArray<FStylizedDynamicsBoneState>& OutState) const
{
	OutState = States;
}

bool FStylizedDynamicsPoseSolver::HasConverged(const TArray<FStylizedDynamicsBoneState>& Previous, const FStylizedDynamicsLoopTolerances& Tolerances) const
{
	if (Previous.Num() != States.Num())
	{
		return false;
	}

	const float RotationTolerance = FMath::DegreesToRadians(Tolerances.Rotation);
	const float AngularVelocityTolerance = FMath::DegreesToRadians(Tolerances.AngularVelocity);

	for (int32 Index = 0; Index < States.Num(); ++Index)
	{
		const FStylizedDynamicsBoneState& A = Previous[Index];
		const FStylizedDynamicsBoneState& B = States[Index];

		if (!A.bInitialized || !B.bInitialized)
		{
			return false;
		}

		if (FVector::Dist(A.Offset, B.Offset) > Tolerances.Position
			|| FVector::Dist(A.LinearVelocity, B.LinearVelocity) > Tolerances.Velocity
			|| FVector::Dist(A.AngularVelocity, B.AngularVelocity) > AngularVelocityTolerance)
		{
			return false;
		}

		// The stretch follows the deviation on its own time constant, so it can still be settling after the
		// spring has. A ratio rather than a distance, hence a fixed tolerance rather than an authored one.
		if (FMath::Abs(A.Stretch - B.Stretch) > 0.001f)
		{
			return false;
		}

		const FVector RotationDelta = FStylizedDynamicsSolver::ToRotationVector(B.RotationOffset * A.RotationOffset.Inverse());
		if (RotationDelta.Size() > RotationTolerance)
		{
			return false;
		}
	}

	return true;
}
