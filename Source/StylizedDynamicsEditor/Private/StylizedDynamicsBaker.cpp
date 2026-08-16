// Copyright (c) Jared Taylor

#include "StylizedDynamicsBaker.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/Skeleton.h"
#include "BonePose.h"
#include "StylizedDynamics.h"
#include "StylizedDynamicsPoseSolver.h"

#define LOCTEXT_NAMESPACE "StylizedDynamicsBaker"

namespace
{
	void SampleLocalPose(UAnimSequence* Sequence, const FBoneContainer& BoneContainer, double Time, TArray<FTransform>& OutTransforms)
	{
		FMemMark Mark(FMemStack::Get());

		FCompactPose CompactPose;
		FBlendedCurve Curve;
		UE::Anim::FStackAttributeContainer Attributes;
		CompactPose.SetBoneContainer(&BoneContainer);
		CompactPose.ResetToRefPose();
		Curve.InitFrom(BoneContainer);
		FAnimationPoseData PoseData(CompactPose, Curve, Attributes);

		FAnimExtractContext ExtractContext(Time, /*bExtractRootMotion*/ false);
		ExtractContext.bIgnoreRootLock = true;
		Sequence->GetAnimationPose(PoseData, ExtractContext);

		OutTransforms = CompactPose.GetBones();
	}

	bool IsSequenceLooping(UAnimSequence* Sequence, const FBoneContainer& BoneContainer, double PlayLength, float Tolerance)
	{
		TArray<FTransform> FirstPose;
		TArray<FTransform> LastPose;
		SampleLocalPose(Sequence, BoneContainer, 0.0, FirstPose);
		SampleLocalPose(Sequence, BoneContainer, PlayLength, LastPose);

		if (FirstPose.Num() != LastPose.Num())
		{
			return false;
		}

		// Root and pelvis are skipped. A travelling cycle accumulates translation on the root, and animators
		// sometimes author that travel onto the pelvis instead.
		for (int32 BoneIndex = 2; BoneIndex < FirstPose.Num(); ++BoneIndex)
		{
			if (!FirstPose[BoneIndex].Equals(LastPose[BoneIndex], Tolerance))
			{
				return false;
			}
		}

		return true;
	}
}

bool FStylizedDynamicsBaker::Bake(UAnimSequence* Sequence, const FSettings& Settings, FResult& OutResult, FText& OutFailureReason)
{
	if (!Sequence || !Settings.BoneSettings || !Settings.Chains)
	{
		OutFailureReason = LOCTEXT("NoSequence", "No animation sequence to bake.");
		return false;
	}

	USkeleton* Skeleton = Sequence->GetSkeleton();
	if (!Skeleton)
	{
		OutFailureReason = LOCTEXT("NoSkeleton", "The animation sequence has no skeleton.");
		return false;
	}

	const IAnimationDataModel* Model = Sequence->GetDataModel();
	if (!Model)
	{
		OutFailureReason = LOCTEXT("NoDataModel", "The animation sequence has no animation data model.");
		return false;
	}

	const FFrameRate SourceRate = Model->GetFrameRate();
	const int32 NumFrames = Model->GetNumberOfFrames();
	const int32 NumKeys = Model->GetNumberOfKeys();
	const double PlayLength = Model->GetPlayLength();

	if (NumFrames <= 0 || NumKeys <= 0 || PlayLength <= 0.0 || !SourceRate.IsValid())
	{
		OutFailureReason = LOCTEXT("EmptySequence", "The animation sequence has no frames to bake.");
		return false;
	}

	const int32 NumSkeletonBones = Skeleton->GetReferenceSkeleton().GetNum();
	TArray<FBoneIndexType> RequiredBoneIndexArray;
	RequiredBoneIndexArray.AddUninitialized(NumSkeletonBones);
	for (int32 BoneIndex = 0; BoneIndex < NumSkeletonBones; ++BoneIndex)
	{
		RequiredBoneIndexArray[BoneIndex] = static_cast<FBoneIndexType>(BoneIndex);
	}

	FBoneContainer BoneContainer;
	BoneContainer.InitializeTo(RequiredBoneIndexArray, UE::Anim::FCurveFilterSettings(UE::Anim::ECurveFilterMode::None), *Skeleton);
	BoneContainer.SetUseRAWData(true);

	// The same resolution and ordering the runtime node performs, so the bake and the node cannot diverge.
	FStylizedDynamicsPoseSolver PoseSolver;
	PoseSolver.InitializeIfNeeded(*Settings.BoneSettings, *Settings.Chains, BoneContainer);
	if (!PoseSolver.IsValid())
	{
		OutFailureReason = LOCTEXT("NoValidBones", "None of the configured bones resolved against this sequence's skeleton.");
		return false;
	}

	// Locking the sim rate to an integer multiple of the source rate puts every recorded sample exactly on a
	// source frame, so recording is a plain pick and no resampling filter is involved. The requested rate is
	// therefore rounded up to the next multiple rather than honoured exactly.
	const double RequestedRate = Settings.bOverrideBakeSampleRate && Settings.BakeSampleRate > 0
		? static_cast<double>(Settings.BakeSampleRate)
		: static_cast<double>(Settings.SimulationFrequency);

	int32 Multiplier = 1;
	const double SourceRateDecimal = SourceRate.AsDecimal();
	if (SourceRateDecimal > 0.0 && RequestedRate > 0.0)
	{
		Multiplier = FMath::Max(1, FMath::CeilToInt(RequestedRate / SourceRateDecimal));
	}
	OutResult.EffectiveSampleRateMultiplier = Multiplier;

	const int32 StepsPerLoop = NumFrames * Multiplier;
	const double StepTime = PlayLength / static_cast<double>(StepsPerLoop);

	TArray<FBoneTransform> SolvedBoneTransforms;
	SolvedBoneTransforms.Reserve(PoseSolver.GetNumEntries());

	FStylizedDynamicsSolveParams Params;
	Params.DeltaTime = static_cast<float>(StepTime);
	Params.SimulationSpace = Settings.SimulationSpace;
	Params.bIgnoreRootTranslation = Settings.bIgnoreRootTranslation;
	Params.bUseRootRotation = Settings.bUseRootRotation;
	Params.GravityInComponentSpace = Settings.GravityInComponentSpace;
	Params.ExternalForceInComponentSpace = Settings.ExternalForceInComponentSpace;
	Params.ExternalTorqueInComponentSpace = Settings.ExternalTorqueInComponentSpace;
	Params.Global = Settings.Global;

	// The bake advances exactly one fixed step per sample, so the sim rate is the sample rate. Deriving it
	// from StepTime rather than the setting is what keeps the accumulator from ever carrying a remainder.
	Params.SimulationFrequency = static_cast<float>(1.0 / StepTime);

	// Samples land exactly on step boundaries, so there is nothing to interpolate between.
	Params.bInterpolateOutput = false;

	// A bake never teleports, so the discontinuity guard is disabled rather than left to fire on fast animation.
	Params.TeleportDistanceThreshold = TNumericLimits<float>::Max();

	const int32 NumEntries = PoseSolver.GetNumEntries();
	const FReferenceSkeleton& ReferenceSkeleton = Skeleton->GetReferenceSkeleton();

	// Every entry is simulated, since a skipped bone would still be needed to anchor its children, but only
	// raw bones get a track. Virtual bones are derived at runtime and must not be baked.
	TArray<int32> RecordedEntries;
	RecordedEntries.Reserve(NumEntries);
	OutResult.Tracks.Reset(NumEntries);

	for (int32 EntryIndex = 0; EntryIndex < NumEntries; ++EntryIndex)
	{
		const FName BoneName = PoseSolver.GetBoneName(EntryIndex);
		if (ReferenceSkeleton.FindBoneIndex(BoneName) >= ReferenceSkeleton.GetRawBoneNum())
		{
			UE_LOG(LogStylizedDynamics, Warning, TEXT("Stylized Dynamics cannot bake virtual bone %s, so it is simulated but not written."), *BoneName.ToString());
			continue;
		}

		RecordedEntries.Add(EntryIndex);

		FBakedTrack& Track = OutResult.Tracks.AddDefaulted_GetRef();
		Track.BoneName = BoneName;
		Track.PositionalKeys.Reserve(NumKeys);
		Track.RotationalKeys.Reserve(NumKeys);
		Track.ScalingKeys.Reserve(NumKeys);
	}

	if (RecordedEntries.Num() == 0)
	{
		OutFailureReason = LOCTEXT("NoBakeableBones", "None of the configured bones can be written as animation tracks.");
		return false;
	}

	auto SolveStep = [&](double Time, bool bRecord)
	{
		// Scoped per step, because a long sequence with several warmup loops runs tens of thousands of steps
		// and mem stack allocations are only reclaimed when the mark pops.
		FMemMark Mark(FMemStack::Get());

		FCompactPose CompactPose;
		FBlendedCurve Curve;
		UE::Anim::FStackAttributeContainer Attributes;
		CompactPose.SetBoneContainer(&BoneContainer);

		// SetBoneContainer leaves the transforms uninitialised, and bones without a track are never written.
		CompactPose.ResetToRefPose();
		Curve.InitFrom(BoneContainer);
		FAnimationPoseData PoseData(CompactPose, Curve, Attributes);

		FCSPose<FCompactPose> ComponentSpacePose;

		FAnimExtractContext ExtractContext(Time, /*bExtractRootMotion*/ false);

		// Read the authored pose exactly as stored, including root motion, so the reference frame settings
		// below are what decides whether root travel feeds the simulation.
		ExtractContext.bIgnoreRootLock = true;

		Sequence->GetAnimationPose(PoseData, ExtractContext);

		ComponentSpacePose.InitPose(CompactPose);

		SolvedBoneTransforms.Reset();
		PoseSolver.Solve(ComponentSpacePose, &Curve, Params, SolvedBoneTransforms);

		if (bRecord)
		{
			for (int32 TrackIndex = 0; TrackIndex < RecordedEntries.Num(); ++TrackIndex)
			{
				const FTransform Local = PoseSolver.GetSolvedLocalTransform(ComponentSpacePose, RecordedEntries[TrackIndex]);
				FBakedTrack& Track = OutResult.Tracks[TrackIndex];
				Track.PositionalKeys.Add(FVector3f(Local.GetTranslation()));
				Track.RotationalKeys.Add(FQuat4f(Local.GetRotation()));
				Track.ScalingKeys.Add(FVector3f(Local.GetScale3D()));
			}
		}
	};

	auto RunTraversal = [&](int32 NumSteps, bool bRecord)
	{
		for (int32 Step = 0; Step < NumSteps; ++Step)
		{
			const double Time = FMath::Min(static_cast<double>(Step) * StepTime, PlayLength);
			SolveStep(Time, bRecord && (Step % Multiplier == 0));
		}
	};

	switch (Settings.LoopMode)
	{
	case EStylizedDynamicsLoopMode::Looping:		OutResult.bLooping = true; break;
	case EStylizedDynamicsLoopMode::NonLooping:		OutResult.bLooping = false; break;
	default:										OutResult.bLooping = IsSequenceLooping(Sequence, BoneContainer, PlayLength, Settings.LoopDetectionTolerance); break;
	}

	if (OutResult.bLooping)
	{
		const int32 MinLoops = FMath::Max(Settings.MinWarmupLoops, 1);
		const int32 MaxLoops = FMath::Max(Settings.MaxWarmupLoops, MinLoops);

		TArray<FStylizedDynamicsBoneState> PreviousState;
		OutResult.bConverged = false;

		for (int32 Loop = 0; Loop < MaxLoops; ++Loop)
		{
			PoseSolver.SnapshotState(PreviousState);

			// One period is [0, PlayLength). Sampling PlayLength itself would double up on t = 0 and break
			// the continuity that makes this a genuine steady-state simulation rather than a crossfade.
			RunTraversal(StepsPerLoop, /*bRecord*/ false);

			OutResult.WarmupLoops = Loop + 1;

			if (Loop + 1 >= MinLoops && PoseSolver.HasConverged(PreviousState, Settings.Tolerances))
			{
				OutResult.bConverged = true;
				break;
			}
		}

		RunTraversal(StepsPerLoop, /*bRecord*/ true);

		// The terminal sample of a cycle is the first sample again, so the track loops without an extra frame.
		for (FBakedTrack& Track : OutResult.Tracks)
		{
			if (Track.PositionalKeys.Num() > 0)
			{
				// Copied out first, because TArray rejects adding an element that lives inside itself.
				const FVector3f FirstPosition = Track.PositionalKeys[0];
				const FQuat4f FirstRotation = Track.RotationalKeys[0];
				const FVector3f FirstScale = Track.ScalingKeys[0];

				Track.PositionalKeys.Add(FirstPosition);
				Track.RotationalKeys.Add(FirstRotation);
				Track.ScalingKeys.Add(FirstScale);
			}
		}
	}
	else
	{
		// One extra step so the terminal sample at PlayLength is recorded, matching NumKeys == NumFrames + 1.
		RunTraversal(StepsPerLoop + 1, /*bRecord*/ true);
	}

	for (const FBakedTrack& Track : OutResult.Tracks)
	{
		if (Track.PositionalKeys.Num() != NumKeys)
		{
			OutFailureReason = FText::Format(
				LOCTEXT("KeyCountMismatch", "Baked {0} keys for bone {1} but the sequence expects {2}."),
				FText::AsNumber(Track.PositionalKeys.Num()), FText::FromName(Track.BoneName), FText::AsNumber(NumKeys));
			return false;
		}
	}

	return true;
}

#undef LOCTEXT_NAMESPACE
