// Copyright (c) Jared Taylor

using UnrealBuildTool;

public class StylizedDynamicsEditor : ModuleRules
{
	public StylizedDynamicsEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
			}
			);


		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"CoreUObject",
				"Engine",
				"StylizedDynamics",
				"GameplayTags",
				"AnimGraph",
				"AnimGraphRuntime",
				"BlueprintGraph",
				"UnrealEd",
				"AnimationModifiers",
				"AnimationBlueprintLibrary",
			}
			);
	}
}
