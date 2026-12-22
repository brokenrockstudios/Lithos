// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosDebug.h"
#include "LithosExample.h"
#include "LithosJson.h"
#include "LithosRegistry.h"
#include "LithosText.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CQTest.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"

namespace LithosExampleTestsPrivate
{
	const FName ExampleGameRoot(TEXT("Game"));
	const FName ExampleBaseID(TEXT("Base"));
	const FName ExampleChildID(TEXT("Child"));
	const FName ExampleFancyID(TEXT("FancyChild"));

	FString JoinLines(const TArray<FString>& Lines)
	{
		return FString::Join(Lines, TEXT("\n"));
	}
}
using namespace LithosExampleTestsPrivate;

/** Loads the real files from game/Content/Data/Examples, the ones modders read. */
TEST_CLASS(LithosExampleTests, "BRS.Lithos.Example")
{
	FLithosRegistry Registry;

	BEFORE_EACH()
	{
		FString Error;
		ASSERT_THAT(IsTrue(Lithos::RegisterBuiltInTypes(Registry, Error)));
		Registry.AddRootDirectory(ExampleGameRoot, 0, FPaths::ProjectContentDir() / TEXT("Data"));
		Registry.Build();
	}

	TEST_METHOD(RealFiles_LoadWithoutErrors)
	{
		for (const FLithosError& Error : Registry.GetErrors())
		{
			AddError(Error.ToString());
		}
		ASSERT_THAT(AreEqual(2, Registry.GetIDs(Lithos::ExampleTypeName).Num()));
		ASSERT_THAT(IsTrue(Registry.FindRecord(Lithos::ExampleTypeName, ExampleBaseID) != nullptr));
	}

	TEST_METHOD(Base_IsAbstractAndBuildsNoDefinition)
	{
		const FLithosRecord* Base = Registry.FindRecord(Lithos::ExampleTypeName, ExampleBaseID);
		ASSERT_THAT(IsTrue(Base != nullptr && Base->bAbstract));
		ASSERT_THAT(IsTrue(Registry.FindDefinition<FLithosExampleDefinition>(ExampleBaseID) == nullptr));
	}

	TEST_METHOD(Child_OverridesAndInherits)
	{
		const FLithosExampleDefinition* Child = Registry.FindDefinition<FLithosExampleDefinition>(ExampleChildID);
		ASSERT_THAT(IsTrue(Child != nullptr));
		ASSERT_THAT(IsTrue(Child->Speed == 25.5f));
		ASSERT_THAT(IsTrue(Child->Mode == ELithosExampleMode::Fast));
		ASSERT_THAT(AreEqual(3, Child->Count));
		ASSERT_THAT(IsTrue(Child->bEnabled));
		ASSERT_THAT(IsTrue(Child->Kind == TAG_Lithos_Example_Kind_Plain.GetTag()));
		ASSERT_THAT(AreEqual(2, Child->Entries.Num()));
		ASSERT_THAT(IsTrue(Child->Entries[1].Label == FName("Second") && Child->Entries[1].Weight == 2));
	}

	TEST_METHOD(FancyChild_ReplacesTheArray)
	{
		const FLithosExampleDefinition* Fancy = Registry.FindDefinition<FLithosExampleDefinition>(ExampleFancyID);
		ASSERT_THAT(IsTrue(Fancy != nullptr));
		ASSERT_THAT(AreEqual(1, Fancy->Entries.Num()));
		ASSERT_THAT(AreEqual(5, Fancy->Entries[0].Weight));
		ASSERT_THAT(AreEqual(8, Fancy->Count));
		ASSERT_THAT(IsTrue(Fancy->Speed == 10.f));
		ASSERT_THAT(IsTrue(Fancy->Kind == TAG_Lithos_Example_Kind_Fancy.GetTag()));
	}

	TEST_METHOD(List_HasOneLinePerRecordWithNameAndSource)
	{
		const FString List = JoinLines(Lithos::FormatList(Registry));
		ASSERT_THAT(IsTrue(List.Contains(TEXT("Base (Example) abstract"))));
		ASSERT_THAT(IsTrue(List.Contains(TEXT("Child (Example) \"Child\" - Speed 25.5, Fast, 2 entries  [Game: Examples/Child.jsonc]"))));
		ASSERT_THAT(IsTrue(List.Contains(TEXT("\"Fancy child\""))));
		ASSERT_THAT(IsTrue(List.Contains(TEXT("3 records, 2 built"))));
		ASSERT_THAT(IsFalse(List.Contains(TEXT("load errors"))));
	}

	TEST_METHOD(List_ShowsTheLastLoadLine)
	{
		const FString List = JoinLines(Lithos::FormatList(Registry));
		ASSERT_THAT(IsTrue(List.Contains(TEXT("Loaded 3 records (2 built, 0 errors) from 3 files + 1 text files"))));
		ASSERT_THAT(IsTrue(List.Contains(TEXT("Slowest records: "))));
	}

	TEST_METHOD(Child_HasALocalizedDisplayName)
	{
		const FName Key = Lithos::TextKey(Lithos::ExampleTypeName, ExampleChildID, FName("DisplayName"));
		ASSERT_THAT(AreEqual(FName("Example.Child.DisplayName"), Key));
		ASSERT_THAT(AreEqual(FString(TEXT("Child")), Registry.FindText(Key).ToString()));
		ASSERT_THAT(AreEqual(FString(TEXT("Fancy child")), Registry.FindText(Lithos::TextKey(Lithos::ExampleTypeName, ExampleFancyID, FName("DisplayName"))).ToString()));
		ASSERT_THAT(AreEqual(0, Registry.GetMissingText().Num()));
	}

	TEST_METHOD(Child_HasSeveralTextFields)
	{
		ASSERT_THAT(IsTrue(Registry.FindText(Lithos::TextKey(Lithos::ExampleTypeName, ExampleChildID, FName("Description"))).ToString().Contains(TEXT("plain child"))));
		ASSERT_THAT(AreEqual(FString(TEXT("Fast child")), Registry.FindText(Lithos::TextKey(Lithos::ExampleTypeName, ExampleChildID, FName("Tooltip"))).ToString()));
		ASSERT_THAT(IsTrue(Registry.FindText(Lithos::TextKey(Lithos::ExampleTypeName, ExampleFancyID, FName("Description"))).ToString().Contains(TEXT("fancy child"))));
	}

	TEST_METHOD(Text_ALaterRootOverridesTheGameString)
	{
		Registry.AddSource(FName("User"), TEXT("Text/en.jsonc"), TEXT(R"({ "Example.Child.DisplayName": "Mine" })"));
		Registry.AddRoot(FName("User"), 1000);
		Registry.Build();
		ASSERT_THAT(AreEqual(FString(TEXT("Mine")), Registry.FindText(FName("Example.Child.DisplayName")).ToString()));
		ASSERT_THAT(AreEqual(FString(TEXT("Fancy child")), Registry.FindText(FName("Example.FancyChild.DisplayName")).ToString()));
	}

	TEST_METHOD(List_ReportsRecordsWithoutDefaultLanguageText)
	{
		Registry.AddSource(ExampleGameRoot, TEXT("Examples/NoText.jsonc"), TEXT("{}"));
		Registry.Build();
		const FString List = JoinLines(Lithos::FormatList(Registry));
		ASSERT_THAT(IsTrue(List.Contains(TEXT("3 texts missing in the default language (en):"))));
		ASSERT_THAT(IsTrue(List.Contains(TEXT("  Example.NoText.DisplayName"))));
		ASSERT_THAT(IsTrue(List.Contains(TEXT("  Example.NoText.Description"))));
		ASSERT_THAT(IsTrue(List.Contains(TEXT("  Example.NoText.Tooltip"))));
		ASSERT_THAT(IsFalse(List.Contains(TEXT("  Example.Child.DisplayName"))));
	}

	TEST_METHOD(List_ReportsUnusedAndUntranslatedTextKeys)
	{
		Registry.AddSource(ExampleGameRoot, TEXT("Text/extra.jsonc"), TEXT(R"({ "Example.Typo.DisplayName": "x" })"), TEXT("D:/p/Content/Data/Text/extra.jsonc"));
		Registry.AddSource(ExampleGameRoot, TEXT("Text/de.jsonc"), TEXT(R"({ "Example.OnlyDe.DisplayName": "nur" })"), TEXT("D:/p/Content/Data/Text/de.jsonc"));
		Registry.Build();
		const FString List = JoinLines(Lithos::FormatList(Registry));
		ASSERT_THAT(IsTrue(List.Contains(TEXT("text keys that no record uses:"))));
		ASSERT_THAT(IsTrue(List.Contains(TEXT("  Example.Typo.DisplayName  [Text/extra.jsonc]"))));
		ASSERT_THAT(IsTrue(List.Contains(TEXT("text keys missing from the default language (en):"))));
		ASSERT_THAT(IsTrue(List.Contains(TEXT("  Example.OnlyDe.DisplayName  [Text/de.jsonc]"))));
	}

	TEST_METHOD(List_ShowsLoadErrorsAndFailedRecords)
	{
		Registry.AddSource(ExampleGameRoot, TEXT("Examples/Broken.jsonc"), TEXT(R"({ "Speed": "fast" })"));
		Registry.AddSource(ExampleGameRoot, TEXT("Examples/Garbage.jsonc"), TEXT("{ not json"));
		Registry.Build();
		const FString List = JoinLines(Lithos::FormatList(Registry));
		ASSERT_THAT(IsTrue(List.Contains(TEXT("Broken (Example) FAILED"))));
		ASSERT_THAT(IsTrue(List.Contains(TEXT("load errors:"))));
		ASSERT_THAT(IsTrue(List.Contains(TEXT("Garbage"))));
	}

	TEST_METHOD(Show_GivesMergedJsonAndDefinition)
	{
		const FString Show = JoinLines(Lithos::FormatShow(Registry, ExampleChildID));
		ASSERT_THAT(IsTrue(Show.Contains(TEXT("Extends Base"))));
		ASSERT_THAT(IsTrue(Show.Contains(TEXT("\"Speed\": 25.5"))));
		ASSERT_THAT(IsTrue(Show.Contains(TEXT("\"Count\": 3"))));
		ASSERT_THAT(IsTrue(Show.Contains(TEXT("Definition:"))));
		ASSERT_THAT(IsTrue(Show.Contains(TEXT("Text Example.Child.DisplayName = \"Child\""))));
	}

	TEST_METHOD(Show_UnknownAndFailedRecords_SayWhy)
	{
		ASSERT_THAT(IsTrue(JoinLines(Lithos::FormatShow(Registry, FName("Nope"))).Contains(TEXT("No record \"Nope\""))));
		Registry.AddSource(ExampleGameRoot, TEXT("Examples/Broken.jsonc"), TEXT(R"({ "Speed": "fast" })"));
		Registry.Build();
		const FString Show = JoinLines(Lithos::FormatShow(Registry, FName("Broken")));
		ASSERT_THAT(IsTrue(Show.Contains(TEXT("No definition was built:"))));
		ASSERT_THAT(IsTrue(Show.Contains(TEXT("Speed"))));
	}

	TEST_METHOD(ConsoleCommands_AreRegistered)
	{
		ASSERT_THAT(IsTrue(IConsoleManager::Get().FindConsoleObject(TEXT("Lithos.List")) != nullptr));
		ASSERT_THAT(IsTrue(IConsoleManager::Get().FindConsoleObject(TEXT("Lithos.Show")) != nullptr));
	}

	TEST_METHOD(BuiltInTypes_RefuseASecondRegistration)
	{
		FString Error;
		ASSERT_THAT(IsFalse(Lithos::RegisterBuiltInTypes(Registry, Error)));
		ASSERT_THAT(IsTrue(Error.Contains(TEXT("already registered"))));
	}

	TEST_METHOD(ToJsonText_RoundTrips)
	{
		const FLithosRecord* Child = Registry.FindRecord(Lithos::ExampleTypeName, ExampleChildID);
		ASSERT_THAT(IsTrue(Child != nullptr));
		const FString Text = Lithos::ToJsonText(Child->Merged);
		FRockJsonNode Parsed;
		TArray<FLithosError> Errors;
		ASSERT_THAT(IsTrue(Lithos::ParseJsonc(Text, FName("RoundTrip"), Parsed, Errors)));
		ASSERT_THAT(IsTrue(Lithos::ToJsonText(Parsed) == Text));
	}
};
#endif
