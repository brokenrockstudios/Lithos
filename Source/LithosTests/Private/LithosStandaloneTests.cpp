// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "CQTest.h"

namespace LithosStandaloneTestsPrivate
{
	/** Names of every other plugin in the same folder and of their modules: the dependencies Lithos must not name. */
	TSet<FString> SiblingNames(const FString& PluginsFolder, const FString& Self)
	{
		TSet<FString> Names;
		for (const TSharedRef<IPlugin>& Plugin : IPluginManager::Get().GetDiscoveredPlugins())
		{
			if (Plugin->GetName() == Self || !FPaths::IsSamePath(FPaths::GetPath(Plugin->GetBaseDir()), PluginsFolder))
			{
				continue;
			}
			Names.Add(Plugin->GetName());
			for (const FModuleDescriptor& Module : Plugin->GetDescriptor().Modules)
			{
				Names.Add(Module.Name.ToString());
			}
		}
		return Names;
	}
}

/** Lithos stays standalone (T-1055): its .uplugin and Build.cs files name engine plugins and modules only, never another BRS plugin. */
TEST_CLASS(LithosStandaloneTests, "BRS.Lithos.Standalone")
{
	TEST_METHOD(UpluginAndBuildFiles_NameNoOtherBrsPlugin)
	{
		TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("Lithos"));
		ASSERT_THAT(IsTrue(Plugin.IsValid()));
		const FString Base = Plugin->GetBaseDir();
		const TSet<FString> Forbidden = LithosStandaloneTestsPrivate::SiblingNames(FPaths::GetPath(Base), Plugin->GetName());
		ASSERT_THAT(IsTrue(Forbidden.Num() > 0)); // the sibling scan found the plugins folder

		TArray<FString> Files;
		Files.Add(Base / TEXT("Lithos.uplugin"));
		for (const TCHAR* Module : {TEXT("Lithos"), TEXT("LithosEditor"), TEXT("LithosTests")})
		{
			Files.Add(Base / TEXT("Source") / Module / FString::Printf(TEXT("%s.Build.cs"), Module));
		}

		for (const FString& File : Files)
		{
			FString Text;
			ASSERT_THAT(IsTrue(FFileHelper::LoadFileToString(Text, *File)));
			for (const FString& Name : Forbidden)
			{
				// Quoted, so a module named "Lithos" is not found inside "LithosEditor", and a comment mentioning a plugin is fine.
				ASSERT_THAT(IsFalse(Text.Contains(FString::Printf(TEXT("\"%s\""), *Name))));
			}
		}
	}
};

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
