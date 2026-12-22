// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "LithosExample.h"
#include "LithosMods.h"
#include "LithosRegistry.h"
#include "LithosTestTypes.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CQTest.h"

// Opt-in mod roots (T-1058): a temp mods folder plus a Mods.jsonc.
TEST_CLASS(LithosModsTests, "BRS.Lithos.Mods")
{
	FLithosRegistry Registry;
	FString Directory;
	FString CoreDirectory;
	FString ModsFolder;
	FString ListFile;

	BEFORE_EACH()
	{
		Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Automation/LithosTest") / FGuid::NewGuid().ToString());
		CoreDirectory = Directory / TEXT("Core");
		ModsFolder = Directory / TEXT("Mods");
		ListFile = Directory / TEXT("Mods.jsonc");
		FString Error;
		ASSERT_THAT(IsTrue(Lithos::RegisterBuiltInTypes(Registry, Error)));
		Registry.AddRootDirectory(TEXT("Test"), Lithos::PriorityCore, CoreDirectory);
	}

	AFTER_EACH()
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
	}

	void WriteCore(const TCHAR* Name, const TCHAR* Json)
	{
		FFileHelper::SaveStringToFile(Json, *(CoreDirectory / TEXT("Examples") / Name));
	}

	void WriteMod(const TCHAR* Mod, const TCHAR* Name, const TCHAR* Json)
	{
		FFileHelper::SaveStringToFile(Json, *(ModsFolder / Mod / TEXT("Data/Examples") / Name));
	}

	void WriteList(const TCHAR* Json)
	{
		FFileHelper::SaveStringToFile(Json, *ListFile);
	}

	TEST_METHOD(AddModRoots_AddsEnabledModsInListOrder)
	{
		WriteMod(TEXT("Zeta"), TEXT("A.jsonc"), TEXT("{ \"Speed\": 1 }"));
		WriteMod(TEXT("Alpha"), TEXT("B.jsonc"), TEXT("{ \"Speed\": 2 }"));
		WriteList(TEXT("{ // load order, not alphabetical\n \"Zeta\": true, \"Alpha\": true }"));

		const Lithos::FModRootsReport Report = Lithos::AddModRoots(Registry, ModsFolder, ListFile);
		ASSERT_THAT(AreEqual(2, Report.Added.Num()));
		ASSERT_THAT(AreEqual(FName("Mod.Zeta"), Report.Added[0]));
		ASSERT_THAT(AreEqual(FName("Mod.Alpha"), Report.Added[1]));
		ASSERT_THAT(IsTrue(Report.Skipped.IsEmpty()));
		ASSERT_THAT(IsTrue(Registry.GetRootKind("Mod.Zeta") == Lithos::ERootKind::Mod));

		Registry.Rebuild();
		ASSERT_THAT(IsNear(1.f, Registry.FindDefinition<FLithosExampleDefinition>(FName("A"))->Speed, 0.001f));
		ASSERT_THAT(IsNear(2.f, Registry.FindDefinition<FLithosExampleDefinition>(FName("B"))->Speed, 0.001f));
	}

	// Priorities rise with list order, so the later mod wins a record both define, and the earlier one stays below it as a layer.
	TEST_METHOD(AddModRoots_LaterModReplacesEarlierOneAndCoreRecordShowsModAsTopLayer)
	{
		WriteCore(TEXT("A.jsonc"), TEXT("{ \"Speed\": 1 }"));
		WriteMod(TEXT("First"), TEXT("A.jsonc"), TEXT("{ \"Speed\": 5 }"));
		WriteMod(TEXT("Second"), TEXT("A.jsonc"), TEXT("{ \"Speed\": 9 }"));
		WriteList(TEXT("{ \"First\": true, \"Second\": true }"));

		Lithos::AddModRoots(Registry, ModsFolder, ListFile);
		TestRunner->AddExpectedMessagePlain(TEXT("mod Mod.Second replaces record"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
		Registry.Rebuild();

		const FLithosRecord* Record = Registry.FindRecord(Lithos::ExampleTypeName, "A");
		ASSERT_THAT(IsNotNull(Record));
		ASSERT_THAT(AreEqual(3, Record->Layers.Num()));
		ASSERT_THAT(AreEqual(FName("Test"), Record->Layers[0].Root));
		ASSERT_THAT(AreEqual(FName("Mod.First"), Record->Layers[1].Root));
		ASSERT_THAT(AreEqual(FName("Mod.Second"), Record->Root));
		ASSERT_THAT(IsNear(9.f, Registry.FindDefinition<FLithosExampleDefinition>(FName("A"))->Speed, 0.001f));
	}

	TEST_METHOD(AddModRoots_ReversedListReversesTheWinner)
	{
		WriteMod(TEXT("First"), TEXT("A.jsonc"), TEXT("{ \"Speed\": 5 }"));
		WriteMod(TEXT("Second"), TEXT("A.jsonc"), TEXT("{ \"Speed\": 9 }"));
		WriteList(TEXT("{ \"Second\": true, \"First\": true }"));

		Lithos::AddModRoots(Registry, ModsFolder, ListFile);
		TestRunner->AddExpectedMessagePlain(TEXT("mod Mod.First replaces record"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
		Registry.Rebuild();
		ASSERT_THAT(IsNear(5.f, Registry.FindDefinition<FLithosExampleDefinition>(FName("A"))->Speed, 0.001f));
	}

	TEST_METHOD(AddModRoots_SkipsDisabledMissingUnlistedAndUnsafeMods)
	{
		WriteMod(TEXT("Off"), TEXT("A.jsonc"), TEXT("{ \"Speed\": 1 }"));
		WriteMod(TEXT("Unlisted"), TEXT("B.jsonc"), TEXT("{ \"Speed\": 2 }"));
		WriteMod(TEXT("On"), TEXT("C.jsonc"), TEXT("{ \"Speed\": 3 }"));
		WriteList(TEXT("{ \"Off\": false, \"Gone\": true, \"..\": true, \"Bad\": \"yes\", \"On\": true }"));

		const Lithos::FModRootsReport Report = Lithos::AddModRoots(Registry, ModsFolder, ListFile);
		ASSERT_THAT(AreEqual(1, Report.Added.Num()));
		ASSERT_THAT(AreEqual(FName("Mod.On"), Report.Added[0]));
		ASSERT_THAT(AreEqual(4, Report.Skipped.Num()));
		ASSERT_THAT(IsTrue(Report.Skipped[0].StartsWith(TEXT("Off: disabled"))));
		ASSERT_THAT(IsTrue(Report.Skipped[1].StartsWith(TEXT("Gone: no Data folder"))));
		ASSERT_THAT(IsTrue(Report.Skipped[2].StartsWith(TEXT("..: "))));
		ASSERT_THAT(IsTrue(Report.Skipped[3].StartsWith(TEXT("Bad: "))));

		Registry.Rebuild();
		ASSERT_THAT(AreEqual(1, Registry.NumDefinitions()));
		ASSERT_THAT(IsNotNull(Registry.FindDefinition<FLithosExampleDefinition>(FName("C"))));
	}

	// The first enabled mod gets PriorityMod even when disabled or missing ones come before it in the list.
	TEST_METHOD(AddModRoots_PrioritiesCountOnlyAddedMods)
	{
		WriteMod(TEXT("On"), TEXT("A.jsonc"), TEXT("{ \"Speed\": 3 }"));
		WriteList(TEXT("{ \"Off\": false, \"On\": true }"));

		WriteMod(TEXT("Next"), TEXT("B.jsonc"), TEXT("{ \"Speed\": 4 }"));
		WriteList(TEXT("{ \"Off\": false, \"On\": true, \"Next\": true }"));
		Lithos::AddModRoots(Registry, ModsFolder, ListFile);
		ASSERT_THAT(AreEqual(Lithos::PriorityMod, Registry.GetRootPriority("Mod.On")));
		ASSERT_THAT(AreEqual(Lithos::PriorityMod + 1, Registry.GetRootPriority("Mod.Next")));
	}

	TEST_METHOD(AddModRoots_MissingOrMalformedListAddsNothing)
	{
		WriteMod(TEXT("On"), TEXT("A.jsonc"), TEXT("{ \"Speed\": 3 }"));
		ASSERT_THAT(IsTrue(Lithos::AddModRoots(Registry, ModsFolder, ListFile).Added.IsEmpty()));

		WriteList(TEXT("{ \"On\": true "));
		TestRunner->AddExpectedMessagePlain(TEXT("Mods.jsonc"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, -1);
		ASSERT_THAT(IsTrue(Lithos::AddModRoots(Registry, ModsFolder, ListFile).Added.IsEmpty()));
		Registry.Rebuild();
		ASSERT_THAT(AreEqual(0, Registry.NumDefinitions()));
	}
};

#endif
