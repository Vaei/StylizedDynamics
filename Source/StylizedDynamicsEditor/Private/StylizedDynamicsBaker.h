// Copyright (c) Jared Taylor

#pragma once

#include "CoreMinimal.h"
#include "StylizedDynamicsTypes.h"

class UAnimSequence;

/**
 * Drives FStylizedDynamicsPoseSolver over a sequence and produces baked local bone tracks.
 *
 * Sampling is locked to an integer multiple of the sequence's own frame rate, so every recorded sample lands
 * exactly on a source frame and no resampling filter is ever needed.
 */
class FStylizedDynamicsBaker
{
public:

	struct FSettings
	{
		TArray<FStylizedDynamicsBoneSettings>* BoneSettings = nullptr;
		TArray<FStylizedDynamicsChainSettings>* Chains = nullptr;

		FStylizedDynamicsGlobalSettings Global;

		EStylizedDynamicsSpace SimulationSpace = EStylizedDynamicsSpace::ComponentSpace;
		bool bIgnoreRootTranslation = true;
		bool bUseRootRotation = false;
		FVector GravityInComponentSpace = FVector(0.f, 0.f, -980.f);
		FVector ExternalForceInComponentSpace = FVector::ZeroVector;
		FVector ExternalTorqueInComponentSpace = FVector::ZeroVector;
		float SimulationFrequency = 60.f;

		EStylizedDynamicsLoopMode LoopMode = EStylizedDynamicsLoopMode::Automatic;
		float LoopDetectionTolerance = 0.1f;
		int32 MinWarmupLoops = 2;
		int32 MaxWarmupLoops = 16;
		FStylizedDynamicsLoopTolerances Tolerances;

		bool bOverrideBakeSampleRate = false;
		int32 BakeSampleRate = 120;
	};

	struct FBakedTrack
	{
		FName BoneName;
		TArray<FVector3f> PositionalKeys;
		TArray<FQuat4f> RotationalKeys;
		TArray<FVector3f> ScalingKeys;
	};

	struct FResult
	{
		TArray<FBakedTrack> Tracks;

		/** What the bake actually treated the sequence as, which is the detection result under Automatic. */
		bool bLooping = true;

		/** Warmup loops actually run before recording. Equal to MaxWarmupLoops when the state never converged. */
		int32 WarmupLoops = 0;
		bool bConverged = true;

		/** Set when the requested bake rate was raised to the next integer multiple of the sequence's rate. */
		int32 EffectiveSampleRateMultiplier = 1;
	};

	static bool Bake(UAnimSequence* Sequence, const FSettings& Settings, FResult& OutResult, FText& OutFailureReason);
};
