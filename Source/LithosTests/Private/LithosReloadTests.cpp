// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "LithosExample.h"
#include "LithosRegistry.h"
#include "LithosReload.h"
#include "LithosTestTypes.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CQTest.h"

// Live reload (T-140): Reload() reports what changed on disk, and the delegate carries the changed keys.
TEST_CLASS(LithosReloadTests, "BRS.Lithos.Reload")
{
	FLithosRegistry Registry;
	FString Directory;
	FString ModDirectory;

	BEFORE_EACH()
	{
		Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Automation/LithosTest") / FGuid::NewGuid().ToString());
		ModDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Automation/LithosTest") / FGuid::NewGuid().ToString());
		FString Error;
		ASSERT_THAT(IsTrue(Lithos::RegisterBuiltInTypes(Registry, Error)));
		Registry.AddRootDirectory(TEXT("Test"), 0, Directory);
	}

	AFTER_EACH()
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		IFileManager::Get().DeleteDirectory(*ModDirectory, false, true);
	}

	void Write(const TCHAR* Name, const TCHAR* Json)
	{
		FFileHelper::SaveStringToFile(Json, *(Directory / TEXT("Examples") / Name));
	}

	TEST_METHOD(Reload_ReportsOnlyTheRecordsThatChanged)
	{
		Write(TEXT("A.jsonc"), TEXT("{ \"Speed\": 1 }"));
		Write(TEXT("B.jsonc"), TEXT("{ \"Speed\": 2 }"));
		Registry.Rebuild();
		ASSERT_THAT(AreEqual(2, Registry.NumDefinitions()));

		Write(TEXT("A.jsonc"), TEXT("{ \"Speed\": 5 }"));
		const TArray<FLithosKey> Changed = Registry.Reload();
		ASSERT_THAT(AreEqual(1, Changed.Num()));
		ASSERT_THAT(IsTrue(Changed[0] == FLithosKey(Lithos::ExampleTypeName, "A")));
		ASSERT_THAT(IsNear(5.f, Registry.FindDefinition<FLithosExampleDefinition>(FName("A"))->Speed, 0.001f));
		ASSERT_THAT(AreEqual(0, Registry.Reload().Num()));
	}

	// Mod layer (T-1056): a mod file appearing over a core record is a change to that key, even when its content is the same.
	TEST_METHOD(Reload_ReportsTheKeyAModReplaces)
	{
		Registry.AddRootDirectory(TEXT("Mod"), Lithos::PriorityMod, ModDirectory);
		Write(TEXT("A.jsonc"), TEXT("{ \"Speed\": 1 }"));
		Write(TEXT("B.jsonc"), TEXT("{ \"Speed\": 2 }"));
		Registry.Rebuild();
		ASSERT_THAT(AreEqual(2, Registry.NumDefinitions()));

		FFileHelper::SaveStringToFile(TEXT("{ \"Speed\": 7 }"), *(ModDirectory / TEXT("Examples/A.jsonc")));
		TArray<FLithosKey> Changed = Registry.Reload();
		ASSERT_THAT(AreEqual(1, Changed.Num()));
		ASSERT_THAT(IsTrue(Changed[0] == FLithosKey(Lithos::ExampleTypeName, "A")));
		ASSERT_THAT(IsNear(7.f, Registry.FindDefinition<FLithosExampleDefinition>(FName("A"))->Speed, 0.001f));
		ASSERT_THAT(AreEqual(2, Registry.FindRecord(Lithos::ExampleTypeName, "A")->Layers.Num()));

		// Same content as the core record: only the layer is new, and it still counts.
		FFileHelper::SaveStringToFile(TEXT("{ \"Speed\": 2 }"), *(ModDirectory / TEXT("Examples/B.jsonc")));
		Changed = Registry.Reload();
		ASSERT_THAT(AreEqual(1, Changed.Num()));
		ASSERT_THAT(IsTrue(Changed[0] == FLithosKey(Lithos::ExampleTypeName, "B")));

		// Removing the mod file brings the core record back.
		IFileManager::Get().Delete(*(ModDirectory / TEXT("Examples/A.jsonc")));
		Changed = Registry.Reload();
		ASSERT_THAT(AreEqual(1, Changed.Num()));
		ASSERT_THAT(IsTrue(Changed[0] == FLithosKey(Lithos::ExampleTypeName, "A")));
		ASSERT_THAT(IsNear(1.f, Registry.FindDefinition<FLithosExampleDefinition>(FName("A"))->Speed, 0.001f));
	}

	TEST_METHOD(Reload_ListsAddedRemovedAndChildrenOfAChangedParent)
	{
		Write(TEXT("Parent.jsonc"), TEXT("{ \"Speed\": 1 }"));
		Write(TEXT("Child.jsonc"), TEXT("{ \"Extends\": \"Parent\" }"));
		Write(TEXT("Gone.jsonc"), TEXT("{ \"Speed\": 3 }"));
		Registry.Rebuild();

		Write(TEXT("Parent.jsonc"), TEXT("{ \"Speed\": 9 }"));
		Write(TEXT("New.jsonc"), TEXT("{ \"Speed\": 4 }"));
		IFileManager::Get().Delete(*(Directory / TEXT("Examples/Gone.jsonc")));
		const TArray<FLithosKey> Changed = Registry.Reload();
		ASSERT_THAT(AreEqual(4, Changed.Num()));
		ASSERT_THAT(IsTrue(Changed.Contains(FLithosKey(Lithos::ExampleTypeName, "Child"))));
		ASSERT_THAT(IsTrue(Changed.Contains(FLithosKey(Lithos::ExampleTypeName, "Gone"))));
		ASSERT_THAT(IsTrue(Changed.Contains(FLithosKey(Lithos::ExampleTypeName, "New"))));
		ASSERT_THAT(IsTrue(Changed.Contains(FLithosKey(Lithos::ExampleTypeName, "Parent"))));
	}

	TEST_METHOD(ReloadAndLog_DelegateCarriesTheSortedChangedKeys)
	{
		Write(TEXT("A.jsonc"), TEXT("{ \"Speed\": 1 }"));
		Write(TEXT("B.jsonc"), TEXT("{ \"Speed\": 2 }"));
		Registry.Rebuild();
		TArray<TArray<FLithosKey>> Notices;
		Registry.OnReloaded().AddLambda([&Notices](const TArray<FLithosKey>& Keys) { Notices.Add(Keys); });

		ASSERT_THAT(AreEqual(0, Lithos::ReloadAndLog(Registry).Num()));
		ASSERT_THAT(AreEqual(0, Notices.Num()));

		Write(TEXT("B.jsonc"), TEXT("{ \"Speed\": 7 }"));
		Write(TEXT("A.jsonc"), TEXT("{ \"Speed\": 8 }"));
		const TArray<FLithosKey> Changed = Lithos::ReloadAndLog(Registry);
		ASSERT_THAT(AreEqual(1, Notices.Num()));
		ASSERT_THAT(AreEqual(2, Notices[0].Num()));
		ASSERT_THAT(IsTrue(Notices[0] == Changed));
		ASSERT_THAT(IsTrue(Notices[0][0] == FLithosKey(Lithos::ExampleTypeName, "A")));
		ASSERT_THAT(IsTrue(Notices[0][1] == FLithosKey(Lithos::ExampleTypeName, "B")));
	}

	TEST_METHOD(OnReloaded_FiresOnlyWhenSomethingChanged)
	{
		Write(TEXT("A.jsonc"), TEXT("{ \"Speed\": 1 }"));
		Registry.Rebuild();
		int32 Calls = 0;
		Registry.OnReloaded().AddLambda([&Calls](const TArray<FLithosKey>&) { ++Calls; });
		Registry.Reload();
		ASSERT_THAT(AreEqual(0, Calls));
		Write(TEXT("A.jsonc"), TEXT("{ \"Speed\": 2 }"));
		Registry.Reload();
		ASSERT_THAT(AreEqual(1, Calls));
	}
};
#endif
