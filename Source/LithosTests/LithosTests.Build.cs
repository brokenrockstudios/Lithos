// Copyright Broken Rock Studios LLC. All Rights Reserved.

using UnrealBuildTool;

// Automation tests for Lithos. Developer module: not built for Shipping, so CQTest never leaks into a shipped target.
public class LithosTests : ModuleRules
{
	public LithosTests(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"AssetRegistry",
				"GameplayTags",
				"CQTest",
					"Projects", // IPluginManager (standalone test)
				"Lithos",
			}
		);

		// The Content Browser source lives in an Editor module, which game targets don't have. Its tests are guarded by WITH_EDITOR.
		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new string[] { "LithosEditor", "ContentBrowserData", "ContentBrowserFileDataSource", "SourceControl" });
		}
	}
}
