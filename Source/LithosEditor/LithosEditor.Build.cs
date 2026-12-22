// Copyright Broken Rock Studios LLC. All Rights Reserved.

using UnrealBuildTool;

public class LithosEditor : ModuleRules
{
	public LithosEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"ContentBrowserData",
				"ContentBrowserFileDataSource",
				"Lithos",
				"AssetRegistry" // asset index (T-782)
			}
		);

		// The FLithosId picker (T-222); source control for the files New and Duplicate add (T-158).
		PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore", "PropertyEditor", "SourceControl", "InputCore" });
	}
}
