// Copyright (c) Jared Taylor

#pragma once

#include "CoreMinimal.h"
#include "Animation/BoneReference.h"
#include "GameplayTagContainer.h"

#include "StylizedDynamicsTypes.generated.h"

/** Reference frame the secondary motion is solved in. */
UENUM(BlueprintType)
enum class EStylizedDynamicsSpace : uint8
{
	/** Offsets live in mesh space. Suits props, weapons and whole-body sway. */
	ComponentSpace,
	/** Offsets live in the parent bone's frame. Suits chains such as tails, antennae and cloth strips. */
	ParentBoneSpace
};

USTRUCT(BlueprintType)
struct STYLIZEDDYNAMICS_API FStylizedDynamicsTranslationSettings
{
	GENERATED_BODY()

	/** How much of the solved positional offset is applied. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Translation, meta=(UIMin="0", ClampMin="0", UIMax="1", ClampMax="1", Delta="0.05"))
	float Weight = 1.f;

	/** Spring rate pulling the bone back onto its authored position. Higher settles sooner. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Translation, meta=(UIMin="0", ClampMin="0", UIMax="2000"))
	float Stiffness = 250.f;

	/** Resistance to motion. Low values overshoot and wobble, high values settle without bouncing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Translation, meta=(UIMin="0", ClampMin="0", UIMax="100"))
	float Damping = 12.f;

	/** Hard limit on how far the bone may deviate from its authored position. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Translation, meta=(UIMin="0", ClampMin="0", UIMax="100", ForceUnits="cm"))
	float MaxOffset = 15.f;

	bool IsRelevant() const { return Weight > UE_KINDA_SMALL_NUMBER && MaxOffset > UE_KINDA_SMALL_NUMBER; }
};

USTRUCT(BlueprintType)
struct STYLIZEDDYNAMICS_API FStylizedDynamicsRotationSettings
{
	GENERATED_BODY()

	/** How much of the solved rotational offset is applied. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Rotation, meta=(UIMin="0", ClampMin="0", UIMax="1", ClampMax="1", Delta="0.05"))
	float Weight = 1.f;

	/** Spring rate pulling the bone back onto its authored orientation. Higher settles sooner. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Rotation, meta=(UIMin="0", ClampMin="0", UIMax="2000"))
	float Stiffness = 250.f;

	/** Resistance to rotation. Low values overshoot and wobble, high values settle without bouncing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Rotation, meta=(UIMin="0", ClampMin="0", UIMax="100"))
	float Damping = 12.f;

	/** Hard limit on how far the bone may deviate from its authored orientation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Rotation, meta=(UIMin="0", ClampMin="0", UIMax="170", ClampMax="179", ForceUnits="deg"))
	float MaxAngleDegrees = 30.f;

	bool IsRelevant() const { return Weight > UE_KINDA_SMALL_NUMBER && MaxAngleDegrees > UE_KINDA_SMALL_NUMBER; }
};

/** Axis a bone squashes and stretches along, in its own space. */
UENUM(BlueprintType)
enum class EStylizedDynamicsStretchAxis : uint8
{
	/** The cardinal axis nearest the reference pose direction to the first child. Correct for almost every rig. */
	Automatic,
	X,
	Y,
	Z
};

USTRUCT(BlueprintType)
struct STYLIZEDDYNAMICS_API FStylizedDynamicsScaleSettings
{
	GENERATED_BODY()

	/**
	 * Squash and stretch driven by the same deviation that produces the lag, so it stretches while the bone
	 * trails the authored pose and squashes as it overshoots. 0 disables it, negative inverts it.
	 *
	 * The deviation is read before Translation Weight, so a weight of 0 squashes the bone without moving it.
	 * Translation Max Offset still bounds it, so leaving that at 0 disables squash and stretch too.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Scale, meta=(UIMin="-1", ClampMin="-2", UIMax="1", ClampMax="2", Delta="0.05"))
	float Amount = 0.f;

	/** Deviation that reaches the full Amount. Smaller reaches full stretch sooner. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Scale, meta=(UIMin="1", ClampMin="0.01", UIMax="50", ForceUnits="cm"))
	float ReferenceOffset = 10.f;

	/** How long the stretch takes to follow the deviation. Raise it if the squash reads as a snap. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Scale, meta=(UIMin="0", ClampMin="0", UIMax="0.5", Delta="0.01", ForceUnits="s"))
	float Smoothing = 0.08f;

	/**
	 * How long a deviation has to hold before it counts as the bone's new neutral.
	 *
	 * Gravity sag and the constant trail from Velocity Influence are permanent offsets, so without this the
	 * bone sits squashed while standing still. 0 measures against the authored pose instead.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Scale, meta=(UIMin="0", ClampMin="0", UIMax="4", Delta="0.05", ForceUnits="s"))
	float RestAdaptTime = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Scale)
	EStylizedDynamicsStretchAxis Axis = EStylizedDynamicsStretchAxis::Automatic;

	/** Thin the other two axes as the bone stretches, so it keeps roughly its volume. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Scale)
	bool bPreserveVolume = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Scale, meta=(UIMin="0.1", ClampMin="0.01", UIMax="1", ClampMax="1", Delta="0.05", ForceUnits="x"))
	float MinScale = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Scale, meta=(UIMin="1", ClampMin="1", UIMax="4", Delta="0.05", ForceUnits="x"))
	float MaxScale = 1.8f;

	bool IsRelevant() const
	{
		return FMath::Abs(Amount) > UE_KINDA_SMALL_NUMBER && ReferenceOffset > UE_KINDA_SMALL_NUMBER;
	}
};

USTRUCT(BlueprintType)
struct STYLIZEDDYNAMICS_API FStylizedDynamicsResponseSettings
{
	GENERATED_BODY()

	/**
	 * Resistance to being dragged around by the animation. This is the integrated term, so it changes how the
	 * bone settles as well as how far it lags. Raise it for heavy appendages, drop it for light ones.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Motion Response", meta=(UIMin="0", ClampMin="0", UIMax="10"))
	float Inertia = 1.f;

	/**
	 * Trail behind the authored motion proportional to its speed. Fed forward rather than integrated, so it
	 * produces a constant offset during constant motion that a spring alone would settle out.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Motion Response", meta=(UIMin="0", ClampMin="0", UIMax="0.5", ForceUnits="s"))
	float VelocityInfluence = 0.f;

	/** Snap on acceleration and deceleration. Fed forward, so it sharpens the response without altering settle time. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Motion Response", meta=(UIMin="0", ClampMin="0", UIMax="0.05"))
	float AccelerationInfluence = 0.f;

	/** Downward sag. The bone settles at roughly Gravity * Scale / Translation Stiffness below its authored position. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Motion Response", meta=(UIMin="0", ClampMin="0", UIMax="4", Delta="0.05"))
	float GravityScale = 0.f;

	/** How much of the node's External Force this bone receives. Lighter appendages want more, anchored ones less. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Motion Response", meta=(UIMin="0", ClampMin="0", UIMax="4", Delta="0.05"))
	float ExternalForceScale = 1.f;

	/** How much of the node's External Torque this bone receives. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Motion Response", meta=(UIMin="0", ClampMin="0", UIMax="4", Delta="0.05"))
	float ExternalTorqueScale = 1.f;
};

USTRUCT(BlueprintType)
struct STYLIZEDDYNAMICS_API FStylizedDynamicsStyleSettings
{
	GENERATED_BODY()

	/**
	 * Scales the deviation from the authored pose without touching the spring, so the response stays stable at
	 * any value. 1 is the simulated response, 1.5 reads as cartoony, 2 and above is strongly exaggerated.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Stylization, meta=(UIMin="0", ClampMin="0", UIMax="4", Delta="0.05", ForceUnits="x"))
	float Exaggeration = 1.f;

	/** Blend between the authored transform and the solved one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Stylization, meta=(UIMin="0", ClampMin="0", UIMax="1", ClampMax="1", Delta="0.05"))
	float BlendWeight = 1.f;

	/**
	 * Optional animation curve scaling this bone's blend weight, for pinning a hand to a railing or a weapon.
	 * Distinct from the node's own Alpha Curve Name, which scales the whole node. Absent curves read as 1.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Stylization)
	FName AlphaCurveName = NAME_None;
};

USTRUCT(BlueprintType)
struct STYLIZEDDYNAMICS_API FStylizedDynamicsBoneSettings
{
	GENERATED_BODY()

	/** Bone to add secondary motion to. FBoneReference rather than FBoneSocketTarget, as only the former stays authorable in an Animation Blueprint Template. */
	UPROPERTY(EditAnywhere, Category=Bone)
	FBoneReference Bone;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Bone)
	bool bEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Translation)
	FStylizedDynamicsTranslationSettings Translation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Rotation)
	FStylizedDynamicsRotationSettings Rotation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Scale)
	FStylizedDynamicsScaleSettings Scale;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Motion Response")
	FStylizedDynamicsResponseSettings Response;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Stylization)
	FStylizedDynamicsStyleSettings Style;

	/**
	 * True when this entry can produce visible motion. Checked per evaluation rather than at initialisation,
	 * because the weights are pin drivable and a bone dropping to zero must not restructure the solver.
	 */
	bool IsRelevant() const
	{
		return Style.BlendWeight > UE_KINDA_SMALL_NUMBER
			&& Style.Exaggeration > UE_KINDA_SMALL_NUMBER
			&& (Translation.IsRelevant() || Rotation.IsRelevant() || Scale.IsRelevant());
	}
};

/**
 * Wraps the bone array so it can be exposed as a single anim graph pin. A bare TArray pin is unusable in the
 * graph, so the array is nested one level and the wrapper is what gets bound.
 */
USTRUCT(BlueprintType)
struct STYLIZEDDYNAMICS_API FStylizedDynamicsBones
{
	GENERATED_BODY()

	/** Bones to simulate. Order here does not affect the result; bones always solve parents before children. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Setup, meta=(TitleProperty="Bone"))
	TArray<FStylizedDynamicsBoneSettings> BoneSettings;
};

/** How a chain's settings are distributed from its root to its tip. */
USTRUCT(BlueprintType)
struct STYLIZEDDYNAMICS_API FStylizedDynamicsChainBias
{
	GENERATED_BODY()

	/** Where the motion concentrates. 0 spreads it evenly, +1 fades it out toward the base, -1 toward the tip. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Bias, meta=(UIMin="-1", ClampMin="-1", UIMax="1", ClampMax="1", Delta="0.05"))
	float Bias = 0.f;

	/** Shapes the falloff. 1 is linear; above 1 holds the strong end longer before dropping off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Bias, meta=(UIMin="0.25", ClampMin="0.1", UIMax="4", Delta="0.05"))
	float Falloff = 1.f;

	/** Stiffness multiplier at the tip. Below 1 loosens the tip; damping follows so the bounce stays consistent. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Bias, meta=(UIMin="0.1", ClampMin="0.01", UIMax="2", Delta="0.05", ForceUnits="x"))
	float TipStiffnessScale = 1.f;

	/** Exaggeration multiplier at the tip, for a whip that grows toward the end. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Bias, meta=(UIMin="0", ClampMin="0", UIMax="4", Delta="0.05", ForceUnits="x"))
	float TipExaggerationScale = 1.f;

	/**
	 * Treat the settings as the whole chain's motion rather than every bone's.
	 *
	 * A child inherits its parent's deviation and adds its own, so without this a chain's tip shows roughly
	 * the sum of every bone and lengthening the chain multiplies the result. On, the per-bone contribution is
	 * normalised so the tip lands near the authored settings however many bones the chain covers.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Bias)
	bool bDistributeAcrossChain = true;

	/** Evaluated at 0 for the chain's first bone and 1 for its last. */
	float GetShapedAlpha(float ChainAlpha) const;

	/** Share of the chain's total motion one bone contributes, at 0 for the first bone and 1 for the last. */
	float GetDistribution(float ChainAlpha, int32 ChainBoneCount) const;
};

/**
 * Simulates a whole bone chain from one entry, instead of listing every spine or tail bone by hand.
 *
 * The settings here describe the chain's root; Bias redistributes them along its length. Distribution is
 * evaluated every frame rather than baked in at setup, so the bias can be tuned live and driven from the graph.
 */
USTRUCT(BlueprintType)
struct STYLIZEDDYNAMICS_API FStylizedDynamicsChainSettings
{
	GENERATED_BODY()

	/** First bone in the chain. */
	UPROPERTY(EditAnywhere, Category=Chain)
	FBoneReference RootBone;

	/** Last bone, which must be a descendant of Root Bone. Left as None the chain follows first children to the end of the branch. */
	UPROPERTY(EditAnywhere, Category=Chain)
	FBoneReference EndBone;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Chain)
	bool bEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Bias)
	FStylizedDynamicsChainBias Bias;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Translation)
	FStylizedDynamicsTranslationSettings Translation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Rotation)
	FStylizedDynamicsRotationSettings Rotation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Scale)
	FStylizedDynamicsScaleSettings Scale;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Motion Response")
	FStylizedDynamicsResponseSettings Response;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Stylization)
	FStylizedDynamicsStyleSettings Style;

	/** Settings for one bone of the chain, at 0 for the first and 1 for the last. */
	FStylizedDynamicsBoneSettings BuildSettings(float ChainAlpha, int32 ChainBoneCount) const;
};

/** Wraps the chain array so it can be exposed as a single anim graph pin. */
USTRUCT(BlueprintType)
struct STYLIZEDDYNAMICS_API FStylizedDynamicsChains
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Setup, meta=(TitleProperty="RootBone"))
	TArray<FStylizedDynamicsChainSettings> Chains;
};

USTRUCT(BlueprintType)
struct STYLIZEDDYNAMICS_API FStylizedDynamicsTranslationScalars
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Translation, meta=(UIMin="0", ClampMin="0", UIMax="2", Delta="0.05", ForceUnits="x"))
	float Weight = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Translation, meta=(UIMin="0", ClampMin="0", UIMax="4", Delta="0.05", ForceUnits="x"))
	float Stiffness = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Translation, meta=(UIMin="0", ClampMin="0", UIMax="4", Delta="0.05", ForceUnits="x"))
	float Damping = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Translation, meta=(UIMin="0", ClampMin="0", UIMax="4", Delta="0.05", ForceUnits="x"))
	float MaxOffset = 1.f;
};

USTRUCT(BlueprintType)
struct STYLIZEDDYNAMICS_API FStylizedDynamicsRotationScalars
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Rotation, meta=(UIMin="0", ClampMin="0", UIMax="2", Delta="0.05", ForceUnits="x"))
	float Weight = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Rotation, meta=(UIMin="0", ClampMin="0", UIMax="4", Delta="0.05", ForceUnits="x"))
	float Stiffness = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Rotation, meta=(UIMin="0", ClampMin="0", UIMax="4", Delta="0.05", ForceUnits="x"))
	float Damping = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Rotation, meta=(UIMin="0", ClampMin="0", UIMax="4", Delta="0.05", ForceUnits="x"))
	float MaxAngleDegrees = 1.f;
};

USTRUCT(BlueprintType)
struct STYLIZEDDYNAMICS_API FStylizedDynamicsScaleScalars
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Scale, meta=(UIMin="0", ClampMin="0", UIMax="4", Delta="0.05", ForceUnits="x"))
	float Amount = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Scale, meta=(UIMin="0", ClampMin="0.01", UIMax="4", Delta="0.05", ForceUnits="x"))
	float ReferenceOffset = 1.f;
};

USTRUCT(BlueprintType)
struct STYLIZEDDYNAMICS_API FStylizedDynamicsResponseScalars
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Motion Response", meta=(UIMin="0", ClampMin="0", UIMax="4", Delta="0.05", ForceUnits="x"))
	float Inertia = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Motion Response", meta=(UIMin="0", ClampMin="0", UIMax="4", Delta="0.05", ForceUnits="x"))
	float VelocityInfluence = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Motion Response", meta=(UIMin="0", ClampMin="0", UIMax="4", Delta="0.05", ForceUnits="x"))
	float AccelerationInfluence = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Motion Response", meta=(UIMin="0", ClampMin="0", UIMax="4", Delta="0.05", ForceUnits="x"))
	float GravityScale = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Motion Response", meta=(UIMin="0", ClampMin="0", UIMax="4", Delta="0.05", ForceUnits="x"))
	float ExternalForceScale = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Motion Response", meta=(UIMin="0", ClampMin="0", UIMax="4", Delta="0.05", ForceUnits="x"))
	float ExternalTorqueScale = 1.f;
};

USTRUCT(BlueprintType)
struct STYLIZEDDYNAMICS_API FStylizedDynamicsStyleScalars
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Stylization, meta=(UIMin="0", ClampMin="0", UIMax="4", Delta="0.05", ForceUnits="x"))
	float Exaggeration = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Stylization, meta=(UIMin="0", ClampMin="0", UIMax="1", ClampMax="1", Delta="0.05", ForceUnits="x"))
	float BlendWeight = 1.f;

	/** Optional animation curve scaling every bone, on top of each bone's own alpha curve. Absent curves read as 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Stylization)
	FName AlphaCurveName = NAME_None;
};

/**
 * Node-wide multipliers applied to every bone's corresponding setting. Multipliers rather than offsets, so 1
 * is always a no-op and a state can be authored as a relative intensity of one shared bone setup.
 */
USTRUCT(BlueprintType)
struct STYLIZEDDYNAMICS_API FStylizedDynamicsGlobalSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Translation)
	FStylizedDynamicsTranslationScalars Translation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Rotation)
	FStylizedDynamicsRotationScalars Rotation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Scale)
	FStylizedDynamicsScaleScalars Scale;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Motion Response")
	FStylizedDynamicsResponseScalars Response;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Stylization)
	FStylizedDynamicsStyleScalars Style;

	/** Folds these multipliers into a bone's settings. */
	FStylizedDynamicsBoneSettings Apply(const FStylizedDynamicsBoneSettings& Bone) const;

	/** Alpha Curve Name is taken from B rather than interpolated, since a curve name has no midpoint. */
	static FStylizedDynamicsGlobalSettings Lerp(const FStylizedDynamicsGlobalSettings& A, const FStylizedDynamicsGlobalSettings& B, float Alpha);
};

/** Which of the two ping-pong solver slots a node instance represents. */
UENUM(BlueprintType)
enum class EStylizedDynamicsSlot : uint8
{
	SlotA,
	SlotB
};

/** Everything a state configures, including the bone set, not just the multipliers. */
USTRUCT(BlueprintType)
struct STYLIZEDDYNAMICS_API FStylizedDynamicsState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Setup)
	FStylizedDynamicsBones Bones;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Setup)
	FStylizedDynamicsChains Chains;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Global)
	FStylizedDynamicsGlobalSettings Global;
};

/** Per-slot snapshot. The slot node copies this into itself before solving. */
USTRUCT(BlueprintType)
struct STYLIZEDDYNAMICS_API FStylizedDynamicsSlotResult
{
	GENERATED_BODY()

	/** State this slot is hosting. An empty tag means the slot is inactive, and the node does nothing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Stylized Dynamics")
	FGameplayTag State;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Stylized Dynamics")
	FStylizedDynamicsState Config;

	/** Clears only what gates evaluation; the config is fully overwritten whenever a state is assigned. */
	void Reset()
	{
		State = FGameplayTag::EmptyTag;
		Config.Bones.BoneSettings.Reset();
		Config.Chains.Chains.Reset();
	}
};

/**
 * Double buffers two solver slots so a state can change the bone set without popping.
 *
 * A bone set change rebuilds the solver, so the requested state is always assigned to the *hidden* slot and
 * bBlendToSlotB is flipped; a Blend Poses by Bool then cross-fades to it, and the rebuild happens while that
 * slot's pose weight is still ramping from zero. Live on the anim instance, updated from its thread safe update.
 */
USTRUCT(BlueprintType)
struct STYLIZEDDYNAMICS_API FStylizedDynamicsStateMachine
{
	GENERATED_BODY()

	/** Per state configuration, keyed by tag. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Stylized Dynamics", meta=(ForceInlineRow))
	TMap<FGameplayTag, FStylizedDynamicsState> States;

	/** How long the cross-fade lasts. Match this to the Blend Poses by Bool blend time in the anim graph. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Stylized Dynamics", meta=(UIMin="0", ClampMin="0", ForceUnits="s"))
	float BlendTime = 0.2f;

	/** Drives Blend Poses by Bool. True means Slot B is the visible slot. */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Stylized Dynamics")
	bool bBlendToSlotB = false;

	/** Bind the Slot A node's Slot Config pin to this. */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Stylized Dynamics")
	FStylizedDynamicsSlotResult SlotA;

	/** Bind the Slot B node's Slot Config pin to this. */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Stylized Dynamics")
	FStylizedDynamicsSlotResult SlotB;

	/** Call once per frame from the anim instance's thread safe update. */
	void Update(const FGameplayTag& RequestedState, float DeltaTime);
	
	void ToggleState();

	const FStylizedDynamicsSlotResult& GetSlotResult(EStylizedDynamicsSlot Slot) const
	{
		return Slot == EStylizedDynamicsSlot::SlotA ? SlotA : SlotB;
	}

	/** True while either slot is driving, including through a cross-fade out. */
	bool IsActive() const { return SlotA.State.IsValid() || SlotB.State.IsValid(); }

private:

	FStylizedDynamicsSlotResult& GetMutableSlotResult(EStylizedDynamicsSlot Slot)
	{
		return Slot == EStylizedDynamicsSlot::SlotA ? SlotA : SlotB;
	}

	void ApplyStateConfig(const FGameplayTag& State, FStylizedDynamicsSlotResult& OutResult) const;

	/** A state requested while a cross-fade was already running, applied once it completes. */
	FGameplayTag PendingState;

	bool bBlending = false;
	float BlendTimer = 0.f;
};

/** How the animation modifier decides whether a sequence is a cycle. */
UENUM(BlueprintType)
enum class EStylizedDynamicsLoopMode : uint8
{
	/** Compare the first and last poses and treat the sequence as a cycle when they match. */
	Automatic,
	/** Warm the simulation up to a periodic steady state and make the baked cycle wrap seamlessly. */
	Looping,
	/** Start from rest at the first frame and record straight through. */
	NonLooping
};

/** Convergence thresholds for the animation modifier's steady-state loop warmup. */
USTRUCT(BlueprintType)
struct STYLIZEDDYNAMICS_API FStylizedDynamicsLoopTolerances
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Looping, meta=(UIMin="0", ClampMin="0", ForceUnits="cm"))
	float Position = 0.01f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Looping, meta=(UIMin="0", ClampMin="0", ForceUnits="cm/s"))
	float Velocity = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Looping, meta=(UIMin="0", ClampMin="0", ForceUnits="deg"))
	float Rotation = 0.01f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Looping, meta=(UIMin="0", ClampMin="0", ForceUnits="deg/s"))
	float AngularVelocity = 0.1f;
};

/**
 * Per-bone simulation state. Deliberately not reflected: it is transient, it is compared bit-for-bit by the
 * modifier's loop convergence test, and it must stay cheap to snapshot.
 */
struct FStylizedDynamicsBoneState
{
	/** Positional deviation from the authored target, in simulation space. */
	FVector Offset = FVector::ZeroVector;
	FVector LinearVelocity = FVector::ZeroVector;

	/** Rotational deviation from the authored target, in simulation space. */
	FQuat RotationOffset = FQuat::Identity;

	/** Radians per second, in simulation space. */
	FVector AngularVelocity = FVector::ZeroVector;

	/** Non-integrated contribution from Velocity Influence and Acceleration Influence. */
	FVector FeedForwardOffset = FVector::ZeroVector;
	FVector FeedForwardRotationVector = FVector::ZeroVector;

	/** Squash and stretch along the bone, 1 being neutral. Smoothed and saturated, so it is stateful. */
	float Stretch = 1.f;

	/**
	 * Slowly following average of the deviation, subtracted before the stretch is derived from it.
	 *
	 * Gravity sag and a constant velocity trail are permanent offsets, so measuring stretch against the raw
	 * deviation would leave a bone squashed while it is standing still.
	 */
	FVector StretchBaseline = FVector::ZeroVector;

	/**
	 * The same four values one simulation step ago.
	 *
	 * The simulation runs at a fixed rate that rarely matches the frame rate, so the output is interpolated
	 * between the last two steps. Without this the deviation is held constant between steps and the pose
	 * stair-steps, which reads as jitter and, worse, is differentiated into noise by anything downstream.
	 */
	FVector PrevStepOffset = FVector::ZeroVector;
	FQuat PrevStepRotationOffset = FQuat::Identity;
	FVector PrevStepFeedForwardOffset = FVector::ZeroVector;
	FVector PrevStepFeedForwardRotationVector = FVector::ZeroVector;
	float PrevStepStretch = 1.f;

	FVector PrevTargetLocation = FVector::ZeroVector;
	FVector PrevTargetLinearVelocity = FVector::ZeroVector;
	FQuat PrevTargetRotation = FQuat::Identity;
	FVector PrevTargetAngularVelocity = FVector::ZeroVector;

	bool bInitialized = false;
};
