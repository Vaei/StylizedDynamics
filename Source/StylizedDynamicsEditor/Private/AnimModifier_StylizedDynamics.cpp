// Copyright (c) Jared Taylor

#include "AnimModifier_StylizedDynamics.h"

#include "StylizedDynamics.h"
#include "StylizedDynamicsBaker.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "Animation/AnimData/IAnimationDataModel.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AnimModifier_StylizedDynamics)

#define LOCTEXT_NAMESPACE "UAnimModifier_StylizedDynamics"

int32 UAnimModifier_StylizedDynamics::GetNativeClassRevision() const
{
	// Bump when the solver maths changes, so already applied instances are flagged as out of date.
	return 2;
}

void UAnimModifier_StylizedDynamics::OnApply_Implementation(UAnimSequence* AnimationSequence)
{
	OriginalTracks.Reset();

	if (!AnimationSequence)
	{
		return;
	}

	FStylizedDynamicsBaker::FSettings Settings;
	Settings.BoneSettings = &Bones.BoneSettings;
	Settings.Chains = &Chains.Chains;
	Settings.Global = Global;
	Settings.SimulationSpace = SimulationSpace;
	Settings.bIgnoreRootTranslation = bIgnoreRootTranslation;
	Settings.bUseRootRotation = bUseRootRotation;
	Settings.GravityInComponentSpace = GravityInComponentSpace;
	Settings.ExternalForceInComponentSpace = ExternalForce;
	Settings.ExternalTorqueInComponentSpace = FVector::DegreesToRadians(ExternalTorque);
	Settings.SimulationFrequency = SimulationFrequency;
	Settings.LoopMode = LoopMode;
	Settings.LoopDetectionTolerance = LoopDetectionTolerance;
	Settings.MinWarmupLoops = MinWarmupLoops;
	Settings.MaxWarmupLoops = MaxWarmupLoops;
	Settings.Tolerances = LoopTolerances;
	Settings.bOverrideBakeSampleRate = bOverrideBakeSampleRate;
	Settings.BakeSampleRate = BakeSampleRate;

	FStylizedDynamicsBaker::FResult Result;
	FText FailureReason;
	if (!FStylizedDynamicsBaker::Bake(AnimationSequence, Settings, Result, FailureReason))
	{
		// An Error on the animation log categories makes UAnimationModifier roll the whole apply back, so a
		// bake that produced nothing is reported as a warning and simply leaves the sequence untouched.
		UE_LOG(LogStylizedDynamics, Warning, TEXT("Stylized Dynamics did not modify %s: %s"),
			*AnimationSequence->GetName(), *FailureReason.ToString());
		return;
	}

	const IAnimationDataModel* Model = AnimationSequence->GetDataModel();
	IAnimationDataController& Controller = AnimationSequence->GetController();

	// ApplyToAnimationSequence already opened a controller bracket and a transaction around this call.
	constexpr bool bShouldTransact = false;

	OriginalTracks.Reserve(Result.Tracks.Num());
	for (const FStylizedDynamicsBaker::FBakedTrack& Track : Result.Tracks)
	{
		FStylizedDynamicsCachedTrack& Cached = OriginalTracks.AddDefaulted_GetRef();
		Cached.BoneName = Track.BoneName;
		Cached.bTrackExisted = Model->IsValidBoneTrackName(Track.BoneName);

		if (!Cached.bTrackExisted)
		{
			continue;
		}

		TArray<FTransform> ExistingKeys;
		Model->GetBoneTrackTransforms(Track.BoneName, ExistingKeys);

		Cached.PositionalKeys.Reserve(ExistingKeys.Num());
		Cached.RotationalKeys.Reserve(ExistingKeys.Num());
		Cached.ScalingKeys.Reserve(ExistingKeys.Num());
		for (const FTransform& Key : ExistingKeys)
		{
			Cached.PositionalKeys.Add(FVector3f(Key.GetTranslation()));
			Cached.RotationalKeys.Add(FQuat4f(Key.GetRotation()));
			Cached.ScalingKeys.Add(FVector3f(Key.GetScale3D()));
		}
	}

	for (int32 TrackIndex = 0; TrackIndex < Result.Tracks.Num(); ++TrackIndex)
	{
		const FStylizedDynamicsBaker::FBakedTrack& Track = Result.Tracks[TrackIndex];

		if (!OriginalTracks[TrackIndex].bTrackExisted)
		{
			Controller.AddBoneCurve(Track.BoneName, bShouldTransact);
		}

		Controller.SetBoneTrackKeys(Track.BoneName, Track.PositionalKeys, Track.RotationalKeys, Track.ScalingKeys, bShouldTransact);
	}

	if (Result.bLooping && !Result.bConverged)
	{
		UE_LOG(LogStylizedDynamics, Warning,
			TEXT("Stylized Dynamics: %s did not reach a periodic steady state within %d warmup loops. ")
			TEXT("Raise Max Warmup Loops, raise damping, or loosen the loop tolerances."),
			*AnimationSequence->GetName(), MaxWarmupLoops);
	}
	else
	{
		UE_LOG(LogStylizedDynamics, Log, TEXT("Stylized Dynamics baked %d bone tracks into %s as %s (%d warmup loops, %dx sample rate)."),
			Result.Tracks.Num(), *AnimationSequence->GetName(), Result.bLooping ? TEXT("looping") : TEXT("non-looping"),
			Result.WarmupLoops, Result.EffectiveSampleRateMultiplier);
	}
}

void UAnimModifier_StylizedDynamics::OnRevert_Implementation(UAnimSequence* AnimationSequence)
{
	if (!AnimationSequence || OriginalTracks.Num() == 0)
	{
		return;
	}

	IAnimationDataController& Controller = AnimationSequence->GetController();
	constexpr bool bShouldTransact = false;

	for (const FStylizedDynamicsCachedTrack& Cached : OriginalTracks)
	{
		if (Cached.bTrackExisted)
		{
			Controller.SetBoneTrackKeys(Cached.BoneName, Cached.PositionalKeys, Cached.RotationalKeys, Cached.ScalingKeys, bShouldTransact);
		}
		else
		{
			Controller.RemoveBoneTrack(Cached.BoneName, bShouldTransact);
		}
	}

	OriginalTracks.Reset();
}

#undef LOCTEXT_NAMESPACE
