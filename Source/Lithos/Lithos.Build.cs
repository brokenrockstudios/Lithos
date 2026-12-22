// Copyright Broken Rock Studios LLC. All Rights Reserved.

using UnrealBuildTool;

public class Lithos : ModuleRules
{
	public Lithos(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"GameplayTags"
			}
		);

		PrivateDependencyModuleNames.AddRange(new string[] { "Engine", "AssetRegistry" });

		if (Target.bBuildEditor)
		{
			// Live reload: watches the Data folders.
			PrivateDependencyModuleNames.Add("DirectoryWatcher");
		}
	}
}
