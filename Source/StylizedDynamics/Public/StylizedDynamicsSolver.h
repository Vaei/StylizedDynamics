// Copyright (c) Jared Taylor

#pragma once

#include "CoreMinimal.h"
#include "StylizedDynamicsTypes.h"

/** Per-step inputs that are shared by every bone. */
struct FStylizedDynamicsSolveContext
{
	/** Fixed timestep, so results do not vary with frame rate. */
	float FixedStep = 1.f / 60.f;

	/** Steps to run this evaluation. The caller owns the accumulator that produces this. */
	int32 NumSteps = 0;

	/**
	 * Share of the distance from the last simulated target to the current one that a single step covers.
	 *
	 * The step count alternates as the accumulator fills, so subdividing evenly across it would make the
	 * derived target velocity alternate with it, and the acceleration that Inertia reads would be pure noise.
	 * Advancing by a constant share of real elapsed time instead keeps the derived velocity smooth.
	 */
	float StepFraction = 1.f;

	/** Gravity acceleration expressed in the bone's simulation space. */
	FVector GravityInSimSpace = FVector::ZeroVector;

	/** Linear acceleration from an external source, in the bone's simulation space. */
	FVector ExternalForceInSimSpace = FVector::ZeroVector;

	/** Angular acceleration from an external source, in radians, in the bone's simulation space. */
	FVector ExternalTorqueInSimSpace = FVector::ZeroVector;

	/** How far real time sits past the last completed step, 0..1. 1 uses the stepped state directly. */
	float InterpolationAlpha = 1.f;
};

/**
 * The secondary motion maths, and nothing else. Stateless statics over FTransform so the anim graph node and the
 * animation modifier can share it verbatim.
 */
class STYLIZEDDYNAMICS_API FStylizedDynamicsSolver
{
public:

	/** Clears the deviation and seeds the target history, so the next step cannot produce an impulse. */
	static void Reset(FStylizedDynamicsBoneState& State, const FTransform& TargetInSimSpace);

	/** Advances one bone. Target and result are both in simulation space. BoneAlpha is the curve-driven scalar, not the blend weight. */
	static FTransform Step(const FStylizedDynamicsBoneSettings& Settings, FStylizedDynamicsBoneState& State,
		const FTransform& TargetInSimSpace, const FStylizedDynamicsSolveContext& Context, float BoneAlpha);

	/** Builds the stylized transform from the current state without advancing it. */
	static FTransform Compose(const FStylizedDynamicsBoneSettings& Settings, const FStylizedDynamicsBoneState& State,
		const FTransform& TargetInSimSpace, float BoneAlpha, float InterpolationAlpha);

	/** Shortest-arc rotation vector (axis * angle in radians) of a rotation offset. */
	static FVector ToRotationVector(const FQuat& Rotation);
	static FQuat FromRotationVector(const FVector& RotationVector);
};
