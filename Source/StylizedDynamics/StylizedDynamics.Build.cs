// Copyright (c) Jared Taylor

using UnrealBuildTool;

public class StylizedDynamics : ModuleRules
{
	public StylizedDynamics(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// Public because the solver and node headers expose FBoneReference, FCSPose and FAnimNode_SkeletalControlBase.
		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"AnimGraphRuntime",
				"GameplayTags",
			}
			);


		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
			}
			);
	}
}
