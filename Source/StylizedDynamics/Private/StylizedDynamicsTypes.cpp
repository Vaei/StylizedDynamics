// Copyright (c) Jared Taylor

#include "StylizedDynamicsTypes.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(StylizedDynamicsTypes)

void FStylizedDynamicsStateMachine::ApplyStateConfig(const FGameplayTag& State, FStylizedDynamicsSlotResult& OutResult) const
{
	OutResult.State = State;

	if (const FStylizedDynamicsState* Config = States.Find(State))
	{
		OutResult.Config = *Config;
		return;
	}

	OutResult.Config.Bones.BoneSettings.Reset();
	OutResult.Config.Chains.Chains.Reset();
}

void FStylizedDynamicsStateMachine::Update(const FGameplayTag& RequestedState, float DeltaTime)
{
	const EStylizedDynamicsSlot VisibleSlot = bBlendToSlotB ? EStylizedDynamicsSlot::SlotB : EStylizedDynamicsSlot::SlotA;
	const EStylizedDynamicsSlot HiddenSlot = bBlendToSlotB ? EStylizedDynamicsSlot::SlotA : EStylizedDynamicsSlot::SlotB;

	FGameplayTag TargetState = RequestedState;

	if (bBlending)
	{
		BlendTimer -= DeltaTime;
		if (BlendTimer <= 0.f)
		{
			bBlending = false;

			// The outgoing slot is retired only once it is fully hidden, so it blends out against its last
			// good configuration rather than being torn down under a visible weight.
			GetMutableSlotResult(HiddenSlot).Reset();

			if (PendingState.IsValid())
			{
				TargetState = PendingState;
				PendingState = FGameplayTag::EmptyTag;
			}
		}
	}

	if (TargetState == GetSlotResult(VisibleSlot).State)
	{
		return;
	}

	if (bBlending)
	{
		// Only one transition can be in flight; the latest request wins once this one finishes.
		PendingState = TargetState;
		return;
	}

	ApplyStateConfig(TargetState, GetMutableSlotResult(HiddenSlot));
	bBlendToSlotB = !bBlendToSlotB;
	bBlending = true;
	BlendTimer = BlendTime;
}

void FStylizedDynamicsStateMachine::ToggleState()
{
	const EStylizedDynamicsSlot VisibleSlot = bBlendToSlotB ? EStylizedDynamicsSlot::SlotB : EStylizedDynamicsSlot::SlotA;
	const EStylizedDynamicsSlot HiddenSlot = bBlendToSlotB ? EStylizedDynamicsSlot::SlotA : EStylizedDynamicsSlot::SlotB;

	if (GetSlotResult(VisibleSlot).State.IsValid())
	{
		GetMutableSlotResult(HiddenSlot).Reset();
		bBlendToSlotB = !bBlendToSlotB;
		bBlending = true;
		BlendTimer = BlendTime;
	}
	else if (GetSlotResult(HiddenSlot).State.IsValid())
	{
		GetMutableSlotResult(VisibleSlot).Reset();
		bBlendToSlotB = !bBlendToSlotB;
		bBlending = true;
		BlendTimer = BlendTime;
	}
}

float FStylizedDynamicsChainBias::GetShapedAlpha(float ChainAlpha) const
{
	return FMath::Pow(FMath::Clamp(ChainAlpha, 0.f, 1.f), FMath::Max(Falloff, 0.01f));
}

float FStylizedDynamicsChainBias::GetDistribution(float ChainAlpha, int32 ChainBoneCount) const
{
	const float Alpha = GetShapedAlpha(ChainAlpha);
	const float ClampedBias = FMath::Clamp(Bias, -1.f, 1.f);

	auto Weight = [ClampedBias](float In)
	{
		return ClampedBias >= 0.f
			? FMath::Lerp(1.f - ClampedBias, 1.f, In)
			: FMath::Lerp(1.f, 1.f + ClampedBias, In);
	};

	const float Result = Weight(Alpha);
	if (!bDistributeAcrossChain || ChainBoneCount <= 1)
	{
		return Result;
	}

	// Normalised by what the whole chain sums to, so the tip lands on the authored settings rather than on
	// their sum. Recomputed per evaluation so the bias stays live tunable.
	float Total = 0.f;
	const float Last = static_cast<float>(ChainBoneCount - 1);
	for (int32 Link = 0; Link < ChainBoneCount; ++Link)
	{
		Total += Weight(GetShapedAlpha(static_cast<float>(Link) / Last));
	}

	return Total > UE_KINDA_SMALL_NUMBER ? Result / Total : Result;
}

FStylizedDynamicsBoneSettings FStylizedDynamicsChainSettings::BuildSettings(float ChainAlpha, int32 ChainBoneCount) const
{
	FStylizedDynamicsBoneSettings Result;
	Result.bEnabled = bEnabled;
	Result.Translation = Translation;
	Result.Rotation = Rotation;
	Result.Scale = Scale;
	Result.Response = Response;
	Result.Style = Style;

	const float Alpha = Bias.GetShapedAlpha(ChainAlpha);
	Result.Style.BlendWeight *= Bias.GetDistribution(ChainAlpha, ChainBoneCount);

	const float StiffnessScale = FMath::Lerp(1.f, FMath::Max(Bias.TipStiffnessScale, 0.01f), Alpha);
	Result.Translation.Stiffness *= StiffnessScale;
	Result.Rotation.Stiffness *= StiffnessScale;

	// Damping tracks the square root of stiffness, which is what keeps the damping ratio - and so the amount
	// of bounce - constant along a chain whose tip is deliberately looser than its base.
	const float DampingScale = FMath::Sqrt(StiffnessScale);
	Result.Translation.Damping *= DampingScale;
	Result.Rotation.Damping *= DampingScale;

	Result.Style.Exaggeration *= FMath::Lerp(1.f, FMath::Max(Bias.TipExaggerationScale, 0.f), Alpha);

	return Result;
}

FStylizedDynamicsBoneSettings FStylizedDynamicsGlobalSettings::Apply(const FStylizedDynamicsBoneSettings& Bone) const
{
	FStylizedDynamicsBoneSettings Result = Bone;

	Result.Translation.Weight *= Translation.Weight;
	Result.Translation.Stiffness *= Translation.Stiffness;
	Result.Translation.Damping *= Translation.Damping;
	Result.Translation.MaxOffset *= Translation.MaxOffset;

	Result.Rotation.Weight *= Rotation.Weight;
	Result.Rotation.Stiffness *= Rotation.Stiffness;
	Result.Rotation.Damping *= Rotation.Damping;
	Result.Rotation.MaxAngleDegrees *= Rotation.MaxAngleDegrees;

	Result.Scale.Amount *= Scale.Amount;
	Result.Scale.ReferenceOffset *= Scale.ReferenceOffset;

	Result.Response.Inertia *= Response.Inertia;
	Result.Response.VelocityInfluence *= Response.VelocityInfluence;
	Result.Response.AccelerationInfluence *= Response.AccelerationInfluence;
	Result.Response.GravityScale *= Response.GravityScale;
	Result.Response.ExternalForceScale *= Response.ExternalForceScale;
	Result.Response.ExternalTorqueScale *= Response.ExternalTorqueScale;

	Result.Style.Exaggeration *= Style.Exaggeration;
	Result.Style.BlendWeight *= Style.BlendWeight;

	return Result;
}

FStylizedDynamicsGlobalSettings FStylizedDynamicsGlobalSettings::Lerp(const FStylizedDynamicsGlobalSettings& A, const FStylizedDynamicsGlobalSettings& B, float Alpha)
{
	FStylizedDynamicsGlobalSettings Result;

	Result.Translation.Weight = FMath::Lerp(A.Translation.Weight, B.Translation.Weight, Alpha);
	Result.Translation.Stiffness = FMath::Lerp(A.Translation.Stiffness, B.Translation.Stiffness, Alpha);
	Result.Translation.Damping = FMath::Lerp(A.Translation.Damping, B.Translation.Damping, Alpha);
	Result.Translation.MaxOffset = FMath::Lerp(A.Translation.MaxOffset, B.Translation.MaxOffset, Alpha);

	Result.Rotation.Weight = FMath::Lerp(A.Rotation.Weight, B.Rotation.Weight, Alpha);
	Result.Rotation.Stiffness = FMath::Lerp(A.Rotation.Stiffness, B.Rotation.Stiffness, Alpha);
	Result.Rotation.Damping = FMath::Lerp(A.Rotation.Damping, B.Rotation.Damping, Alpha);
	Result.Rotation.MaxAngleDegrees = FMath::Lerp(A.Rotation.MaxAngleDegrees, B.Rotation.MaxAngleDegrees, Alpha);

	Result.Scale.Amount = FMath::Lerp(A.Scale.Amount, B.Scale.Amount, Alpha);
	Result.Scale.ReferenceOffset = FMath::Lerp(A.Scale.ReferenceOffset, B.Scale.ReferenceOffset, Alpha);

	Result.Response.Inertia = FMath::Lerp(A.Response.Inertia, B.Response.Inertia, Alpha);
	Result.Response.VelocityInfluence = FMath::Lerp(A.Response.VelocityInfluence, B.Response.VelocityInfluence, Alpha);
	Result.Response.AccelerationInfluence = FMath::Lerp(A.Response.AccelerationInfluence, B.Response.AccelerationInfluence, Alpha);
	Result.Response.GravityScale = FMath::Lerp(A.Response.GravityScale, B.Response.GravityScale, Alpha);
	Result.Response.ExternalForceScale = FMath::Lerp(A.Response.ExternalForceScale, B.Response.ExternalForceScale, Alpha);
	Result.Response.ExternalTorqueScale = FMath::Lerp(A.Response.ExternalTorqueScale, B.Response.ExternalTorqueScale, Alpha);

	Result.Style.Exaggeration = FMath::Lerp(A.Style.Exaggeration, B.Style.Exaggeration, Alpha);
	Result.Style.BlendWeight = FMath::Lerp(A.Style.BlendWeight, B.Style.BlendWeight, Alpha);
	Result.Style.AlphaCurveName = B.Style.AlphaCurveName;

	return Result;
}
