// Copyright (c) Jared Taylor

#include "StylizedDynamicsSolver.h"

namespace StylizedDynamics
{
	namespace Private
	{
		/**
		 * Backward Euler on v' = -k*x - c*v + F. Unconditionally stable, so nonphysical stiffness and damping
		 * cannot blow the simulation up and the substep settings only trade accuracy, never safety.
		 */
		static void SolveSpring(FVector& InOutOffset, FVector& InOutVelocity, const FVector& Force,
			float Stiffness, float Damping, float Step)
		{
			const float Denominator = 1.f + Step * Damping + Step * Step * Stiffness;
			InOutVelocity = (InOutVelocity + (Force - InOutOffset * Stiffness) * Step) / Denominator;
			InOutOffset += InOutVelocity * Step;
		}

		/**
		 * Eases the deviation into its limit instead of stopping dead at it.
		 *
		 * A hard clamp that zeroes the outward velocity chatters: the spring drives the bone into the wall,
		 * the velocity is discarded, the spring pulls it back, and it hits again a frame later. Saturating
		 * smoothly above half the limit, and bleeding off only the outward component in proportion to how
		 * saturated it is, keeps the bound without ever introducing a discontinuity.
		 */
		static void ClampDeviation(FVector& InOutOffset, FVector& InOutVelocity, float MaxSize)
		{
			if (MaxSize <= UE_KINDA_SMALL_NUMBER)
			{
				InOutOffset = FVector::ZeroVector;
				InOutVelocity = FVector::ZeroVector;
				return;
			}

			const double Half = MaxSize * 0.5;
			const double Size = InOutOffset.Size();
			if (Size <= Half)
			{
				return;
			}

			const double Range = MaxSize - Half;
			const FVector Direction = InOutOffset / Size;

			const double Saturated = Half + Range * FMath::Tanh((Size - Half) / Range);
			InOutOffset = Direction * Saturated;

			const double Outward = FVector::DotProduct(InOutVelocity, Direction);
			if (Outward > 0.0)
			{
				const double Saturation = FMath::Clamp((Size - Half) / Range, 0.0, 1.0);
				InOutVelocity -= Direction * (Outward * Saturation);
			}
		}

		/** Fraction of the remaining distance an exponential follower covers in one step. */
		static float FollowRate(float TimeConstant, float Step)
		{
			return TimeConstant > UE_KINDA_SMALL_NUMBER ? 1.f - FMath::Exp(-Step / TimeConstant) : 1.f;
		}

		/**
		 * Eases the stretch into its bounds rather than clamping at them.
		 *
		 * A hard clamp holds the bone at the limit for as long as the deviation stays past it and then releases
		 * in one step, which is the snap. Saturating asymptotically means the bound is approached but never
		 * reached, so the stretch is always still moving with the deviation.
		 */
		static float SaturateStretch(float Excess, float MinScale, float MaxScale)
		{
			const float Range = Excess >= 0.f
				? FMath::Max(MaxScale - 1.f, UE_KINDA_SMALL_NUMBER)
				: FMath::Max(1.f - MinScale, UE_KINDA_SMALL_NUMBER);

			return 1.f + Range * FMath::Tanh(Excess / Range);
		}

		static void SolveStretch(const FStylizedDynamicsBoneSettings& Settings, FStylizedDynamicsBoneState& State,
			const FQuat& TargetRotation, float Step, const FStylizedDynamicsSolveContext& Context)
		{
			const FStylizedDynamicsScaleSettings& Scale = Settings.Scale;
			if (!Scale.IsRelevant())
			{
				State.StretchBaseline = FVector::ZeroVector;
				State.Stretch = 1.f;
				return;
			}

			const FVector Total = State.Offset + State.FeedForwardOffset;
			if (Scale.RestAdaptTime > UE_KINDA_SMALL_NUMBER)
			{
				State.StretchBaseline += (Total - State.StretchBaseline) * FollowRate(Scale.RestAdaptTime, Step);
			}
			else
			{
				State.StretchBaseline = FVector::ZeroVector;
			}

			const FVector Axis = TargetRotation.RotateVector(Context.StretchAxisInBoneSpace);
			const double Along = FVector::DotProduct(Total - State.StretchBaseline, Axis)
				* FMath::Max(Settings.Style.Exaggeration, 0.f) / FMath::Max(Scale.ReferenceOffset, UE_KINDA_SMALL_NUMBER);

			const float MinScale = FMath::Max(Scale.MinScale, 0.01f);
			const float Target = SaturateStretch(Scale.Amount * static_cast<float>(Along), MinScale, FMath::Max(Scale.MaxScale, MinScale));

			State.Stretch += (Target - State.Stretch) * FollowRate(Scale.Smoothing, Step);
		}

		static void Integrate(const FStylizedDynamicsBoneSettings& Settings, FStylizedDynamicsBoneState& State,
			const FVector& TargetLocation, const FQuat& TargetRotation, float Step,
			const FStylizedDynamicsSolveContext& Context)
		{
			// Snapshotted before advancing, so the output can be interpolated between steps rather than
			// held constant and stair-stepping whenever the sim rate differs from the frame rate.
			State.PrevStepOffset = State.Offset;
			State.PrevStepRotationOffset = State.RotationOffset;
			State.PrevStepFeedForwardOffset = State.FeedForwardOffset;
			State.PrevStepFeedForwardRotationVector = State.FeedForwardRotationVector;
			State.PrevStepStretch = State.Stretch;

			const float InvStep = 1.f / Step;

			const FVector TargetLinearVelocity = (TargetLocation - State.PrevTargetLocation) * InvStep;
			const FVector TargetLinearAccel = (TargetLinearVelocity - State.PrevTargetLinearVelocity) * InvStep;

			// Shortest arc, so a hemisphere flip in the authored quaternions cannot read as a full-turn spin.
			const FVector TargetRotationDelta = FStylizedDynamicsSolver::ToRotationVector(TargetRotation * State.PrevTargetRotation.Inverse());
			const FVector TargetAngularVelocity = TargetRotationDelta * InvStep;
			const FVector TargetAngularAccel = (TargetAngularVelocity - State.PrevTargetAngularVelocity) * InvStep;

			const FStylizedDynamicsResponseSettings& Response = Settings.Response;

			// The bone is dragged by the animation, so the pseudo-force opposes the target's acceleration.
			const FVector Force = Context.GravityInSimSpace * Response.GravityScale
				+ Context.ExternalForceInSimSpace * Response.ExternalForceScale
				- TargetLinearAccel * Response.Inertia;
			SolveSpring(State.Offset, State.LinearVelocity, Force, Settings.Translation.Stiffness, Settings.Translation.Damping, Step);
			ClampDeviation(State.Offset, State.LinearVelocity, FMath::Max(Settings.Translation.MaxOffset, 0.f));

			FVector RotationOffsetVector = FStylizedDynamicsSolver::ToRotationVector(State.RotationOffset);
			const FVector Torque = Context.ExternalTorqueInSimSpace * Response.ExternalTorqueScale
				- TargetAngularAccel * Response.Inertia;
			SolveSpring(RotationOffsetVector, State.AngularVelocity, Torque, Settings.Rotation.Stiffness, Settings.Rotation.Damping, Step);

			// Also keeps the offset inside a single quaternion cover, so it can never wrap and read as a spin.
			ClampDeviation(RotationOffsetVector, State.AngularVelocity, FMath::Min(FMath::DegreesToRadians(FMath::Max(Settings.Rotation.MaxAngleDegrees, 0.f)), UE_PI * 0.99f));
			State.RotationOffset = FStylizedDynamicsSolver::FromRotationVector(RotationOffsetVector);

			State.FeedForwardOffset = -(TargetLinearVelocity * Response.VelocityInfluence + TargetLinearAccel * Response.AccelerationInfluence);
			State.FeedForwardRotationVector = -(TargetAngularVelocity * Response.VelocityInfluence + TargetAngularAccel * Response.AccelerationInfluence);

			SolveStretch(Settings, State, TargetRotation, Step, Context);

			State.PrevTargetLocation = TargetLocation;
			State.PrevTargetLinearVelocity = TargetLinearVelocity;
			State.PrevTargetRotation = TargetRotation;
			State.PrevTargetAngularVelocity = TargetAngularVelocity;
		}
	}
}

FVector FStylizedDynamicsSolver::ToRotationVector(const FQuat& Rotation)
{
	FQuat Normalized = Rotation.GetNormalized();

	// Log() is only single-cover, so the sign has to be forced before conversion or the angle can exceed PI.
	if (Normalized.W < 0.f)
	{
		Normalized = -Normalized;
	}

	return Normalized.ToRotationVector();
}

FQuat FStylizedDynamicsSolver::FromRotationVector(const FVector& RotationVector)
{
	return FQuat::MakeFromRotationVector(RotationVector).GetNormalized();
}

void FStylizedDynamicsSolver::Reset(FStylizedDynamicsBoneState& State, const FTransform& TargetInSimSpace)
{
	State.Offset = FVector::ZeroVector;
	State.LinearVelocity = FVector::ZeroVector;
	State.RotationOffset = FQuat::Identity;
	State.AngularVelocity = FVector::ZeroVector;
	State.FeedForwardOffset = FVector::ZeroVector;
	State.FeedForwardRotationVector = FVector::ZeroVector;
	State.Stretch = 1.f;
	State.StretchBaseline = FVector::ZeroVector;

	State.PrevStepOffset = FVector::ZeroVector;
	State.PrevStepRotationOffset = FQuat::Identity;
	State.PrevStepFeedForwardOffset = FVector::ZeroVector;
	State.PrevStepFeedForwardRotationVector = FVector::ZeroVector;
	State.PrevStepStretch = 1.f;

	State.PrevTargetLocation = TargetInSimSpace.GetTranslation();
	State.PrevTargetLinearVelocity = FVector::ZeroVector;
	State.PrevTargetRotation = TargetInSimSpace.GetRotation().GetNormalized();
	State.PrevTargetAngularVelocity = FVector::ZeroVector;

	State.bInitialized = true;
}

FTransform FStylizedDynamicsSolver::Step(const FStylizedDynamicsBoneSettings& Settings, FStylizedDynamicsBoneState& State,
	const FTransform& TargetInSimSpace, const FStylizedDynamicsSolveContext& Context, float BoneAlpha,
	FVector& OutStretch)
{
	using namespace StylizedDynamics::Private;

	if (!State.bInitialized)
	{
		Reset(State, TargetInSimSpace);
	}

	if (Context.NumSteps > 0 && Context.FixedStep > UE_SMALL_NUMBER)
	{
		// Interpolating the target across the steps keeps the derived velocities smooth when a frame covers
		// several fixed steps, rather than delivering the whole move as one spike on the last one.
		const FVector StartLocation = State.PrevTargetLocation;
		const FQuat StartRotation = State.PrevTargetRotation;
		const FVector EndLocation = TargetInSimSpace.GetTranslation();
		const FQuat EndRotation = TargetInSimSpace.GetRotation().GetNormalized();

		for (int32 Step = 0; Step < Context.NumSteps; ++Step)
		{
			const float StepAlpha = FMath::Clamp(static_cast<float>(Step + 1) * Context.StepFraction, 0.f, 1.f);
			const FVector StepLocation = FMath::Lerp(StartLocation, EndLocation, StepAlpha);
			const FQuat StepRotation = FQuat::Slerp(StartRotation, EndRotation, StepAlpha).GetNormalized();

			Integrate(Settings, State, StepLocation, StepRotation, Context.FixedStep, Context);
		}
	}

	return Compose(Settings, State, TargetInSimSpace, BoneAlpha, Context.InterpolationAlpha, Context.StretchAxisInBoneSpace, OutStretch);
}

FTransform FStylizedDynamicsSolver::Compose(const FStylizedDynamicsBoneSettings& Settings, const FStylizedDynamicsBoneState& State,
	const FTransform& TargetInSimSpace, float BoneAlpha, float InterpolationAlpha,
	const FVector& StretchAxisInBoneSpace, FVector& OutStretch)
{
	OutStretch = FVector::OneVector;

	const float Exaggeration = FMath::Max(Settings.Style.Exaggeration, 0.f);

	// The simulation runs at a fixed rate that rarely divides into the frame rate, so the output is read
	// between the last two steps. Returning the raw stepped state instead makes the pose stair-step at the
	// simulation rate, which reads as jitter and is differentiated into noise by anything downstream.
	const float StepAlpha = FMath::Clamp(InterpolationAlpha, 0.f, 1.f);
	const FVector StateOffset = FMath::Lerp(State.PrevStepOffset, State.Offset, StepAlpha);
	const FVector StateFeedForward = FMath::Lerp(State.PrevStepFeedForwardOffset, State.FeedForwardOffset, StepAlpha);
	const FVector StateRotation = FMath::Lerp(ToRotationVector(State.PrevStepRotationOffset), ToRotationVector(State.RotationOffset), StepAlpha);
	const FVector StateFeedForwardRotation = FMath::Lerp(State.PrevStepFeedForwardRotationVector, State.FeedForwardRotationVector, StepAlpha);

	// Exaggeration and the clamps act on the output only, leaving the integrated state physical at any value.
	FVector Offset = (StateOffset + StateFeedForward) * (Exaggeration * Settings.Translation.Weight);
	Offset = Offset.GetClampedToMaxSize(Settings.Translation.MaxOffset);

	if (Settings.Scale.IsRelevant())
	{
		const float Stretch = FMath::Max(FMath::Lerp(State.PrevStepStretch, State.Stretch, StepAlpha), 0.01f);
		const float Perpendicular = Settings.Scale.bPreserveVolume ? 1.f / FMath::Sqrt(Stretch) : 1.f;

		// Blending by the axis rather than indexing it keeps a non-cardinal axis meaningful instead of snapping.
		const FVector Along3 = StretchAxisInBoneSpace.GetAbs();
		OutStretch = FVector(
			FMath::Lerp(Perpendicular, Stretch, Along3.X),
			FMath::Lerp(Perpendicular, Stretch, Along3.Y),
			FMath::Lerp(Perpendicular, Stretch, Along3.Z));
	}

	FVector RotationVector = (StateRotation + StateFeedForwardRotation) * (Exaggeration * Settings.Rotation.Weight);
	RotationVector = RotationVector.GetClampedToMaxSize(FMath::DegreesToRadians(Settings.Rotation.MaxAngleDegrees));

	const FTransform Stylized(
		(FromRotationVector(RotationVector) * TargetInSimSpace.GetRotation()).GetNormalized(),
		TargetInSimSpace.GetTranslation() + Offset,
		TargetInSimSpace.GetScale3D());

	const float Alpha = FMath::Clamp(Settings.Style.BlendWeight * BoneAlpha, 0.f, 1.f);
	if (Alpha >= 1.f - UE_KINDA_SMALL_NUMBER)
	{
		return Stylized;
	}

	OutStretch = FMath::Lerp(FVector::OneVector, OutStretch, static_cast<double>(Alpha));

	FTransform Result;
	Result.Blend(TargetInSimSpace, Stylized, Alpha);
	return Result;
}
