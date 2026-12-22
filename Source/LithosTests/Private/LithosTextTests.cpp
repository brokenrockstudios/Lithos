// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosRegistry.h"
#include "LithosTestTypes.h"
#include "LithosText.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CQTest.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"

namespace LithosTextTestsPrivate
{
	const FName TextGameRoot(TEXT("Game"));
	const FName TextModRoot(TEXT("Mod"));
	const FName TextUserRoot(TEXT("User"));
	const FName TextThingType(TEXT("Thing"));
	const FName TextKeyA(TEXT("Thing.A.Title"));

	TArray<FString> Cultures(const TCHAR* A = nullptr, const TCHAR* B = nullptr)
	{
		TArray<FString> Out;
		if (A)
		{
			Out.Add(A);
		}
		if (B)
		{
			Out.Add(B);
		}
		return Out;
	}
}
using namespace LithosTextTestsPrivate;

/** The localized text path: text files per language, the lookup order, the missing-text report. */
TEST_CLASS(LithosTextTests, "BRS.Lithos.Text")
{
	FLithosRegistry Registry;

	BEFORE_EACH()
	{
		FLithosTypeDesc Desc;
		Desc.TypeName = TextThingType;
		Desc.Struct = FLithosTestDef::StaticStruct();
		Desc.Folder = TEXT("Things");
		Desc.TextFields = { FName("Title") };
		FString Error;
		ASSERT_THAT(IsTrue(Registry.RegisterType(Desc, Error)));
		Registry.AddRoot(TextGameRoot, 0);
		Registry.AddRoot(TextModRoot, 500);
		Registry.AddRoot(TextUserRoot, 1000);
	}

	FString Find(FName Key, const TArray<FString>& Languages)
	{
		return Registry.FindText(Key, Languages).ToString();
	}

	TEST_METHOD(Lookup_UserOverModOverCore)
	{
		Registry.AddSource(TextGameRoot, TEXT("Text/en.jsonc"), TEXT(R"({ "Thing.A.Title": "core" })"));
		Registry.AddSource(TextModRoot, TEXT("Text/en.jsonc"), TEXT(R"({ "Thing.A.Title": "mod" })"));
		Registry.AddSource(TextUserRoot, TEXT("Text/en.jsonc"), TEXT(R"({ "Thing.A.Title": "user" })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(AreEqual(FString(TEXT("user")), Find(TextKeyA, Cultures(TEXT("en")))));
	}

	TEST_METHOD(Lookup_ModOverCore_WhenNoUserString)
	{
		Registry.AddSource(TextGameRoot, TEXT("Text/en.jsonc"), TEXT(R"({ "Thing.A.Title": "core", "Thing.B.Title": "core b" })"));
		Registry.AddSource(TextModRoot, TEXT("Text/en.jsonc"), TEXT(R"({ "Thing.A.Title": "mod" })"));
		Registry.AddSource(TextUserRoot, TEXT("Text/en.jsonc"), TEXT(R"({ "Thing.C.Title": "user c" })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(AreEqual(FString(TEXT("mod")), Find(TextKeyA, Cultures(TEXT("en")))));
		ASSERT_THAT(AreEqual(FString(TEXT("core b")), Find(FName("Thing.B.Title"), Cultures(TEXT("en")))));
	}

	TEST_METHOD(Lookup_CoreAlone)
	{
		Registry.AddSource(TextGameRoot, TEXT("Text/en.jsonc"), TEXT(R"({ "Thing.A.Title": "core" })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(AreEqual(FString(TEXT("core")), Find(TextKeyA, Cultures(TEXT("en")))));
	}

	TEST_METHOD(Lookup_CurrentLanguageOverDefault_EvenFromALowerRoot)
	{
		Registry.AddSource(TextGameRoot, TEXT("Text/de.jsonc"), TEXT(R"({ "Thing.A.Title": "Deutsch" })"));
		Registry.AddSource(TextUserRoot, TEXT("Text/en.jsonc"), TEXT(R"({ "Thing.A.Title": "English" })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(AreEqual(FString(TEXT("Deutsch")), Find(TextKeyA, Cultures(TEXT("de")))));
	}

	TEST_METHOD(Lookup_ModOverridesCurrentLanguage_OfTheCore)
	{
		Registry.AddSource(TextGameRoot, TEXT("Text/de.jsonc"), TEXT(R"({ "Thing.A.Title": "core de" })"));
		Registry.AddSource(TextModRoot, TEXT("Text/de.jsonc"), TEXT(R"({ "Thing.A.Title": "mod de" })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(AreEqual(FString(TEXT("mod de")), Find(TextKeyA, Cultures(TEXT("de")))));
	}

	TEST_METHOD(Lookup_DefaultLanguageOverKey)
	{
		Registry.AddSource(TextGameRoot, TEXT("Text/en.jsonc"), TEXT(R"({ "Thing.A.Title": "English" })"));
		Registry.AddSource(TextGameRoot, TEXT("Text/de.jsonc"), TEXT(R"({ "Thing.B.Title": "nur deutsch" })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(AreEqual(FString(TEXT("English")), Find(TextKeyA, Cultures(TEXT("de")))));
	}

	TEST_METHOD(Lookup_NoStringAnywhere_ShowsTheKeyInBrackets)
	{
		Registry.AddSource(TextGameRoot, TEXT("Text/en.jsonc"), TEXT(R"({ "Thing.B.Title": "b" })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(AreEqual(FString(TEXT("[Thing.A.Title]")), Find(TextKeyA, Cultures(TEXT("de")))));
	}

	TEST_METHOD(Lookup_NoTextFilesAtAll_ShowsTheKey)
	{
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(AreEqual(FString(TEXT("[Thing.A.Title]")), Find(TextKeyA, Cultures())));
	}

	TEST_METHOD(Lookup_CultureChain_TriesRegionThenLanguage)
	{
		Registry.AddSource(TextGameRoot, TEXT("Text/pt.jsonc"), TEXT(R"({ "Thing.A.Title": "pt", "Thing.B.Title": "pt b" })"));
		Registry.AddSource(TextGameRoot, TEXT("Text/pt-BR.jsonc"), TEXT(R"({ "Thing.A.Title": "pt-BR" })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(AreEqual(FString(TEXT("pt-BR")), Find(TextKeyA, Cultures(TEXT("pt-BR"), TEXT("pt")))));
		ASSERT_THAT(AreEqual(FString(TEXT("pt b")), Find(FName("Thing.B.Title"), Cultures(TEXT("pt-BR"), TEXT("pt")))));
	}

	TEST_METHOD(Lookup_CultureNamesIgnoreCase)
	{
		Registry.AddSource(TextGameRoot, TEXT("Text/pt-BR.jsonc"), TEXT(R"({ "Thing.A.Title": "pt-BR" })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(AreEqual(FString(TEXT("pt-BR")), Find(TextKeyA, Cultures(TEXT("pt-br")))));
	}

	TEST_METHOD(Lookup_DefaultCultureCanBeChanged)
	{
		Registry.SetDefaultCulture(TEXT("de"));
		Registry.AddSource(TextGameRoot, TEXT("Text/de.jsonc"), TEXT(R"({ "Thing.A.Title": "Deutsch" })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(AreEqual(FString(TEXT("Deutsch")), Find(TextKeyA, Cultures(TEXT("fr")))));
	}

	TEST_METHOD(Lookup_CurrentLanguageOverload_FallsBackToTheDefault)
	{
		// Whatever the editor's language is, a key that only the default language has must resolve.
		Registry.AddSource(TextGameRoot, TEXT("Text/en.jsonc"), TEXT(R"({ "Thing.A.Title": "English" })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(AreEqual(FString(TEXT("English")), Registry.FindText(TextKeyA).ToString()));
	}

	TEST_METHOD(Result_IsAnFTextShownAsWritten)
	{
		Registry.AddSource(TextGameRoot, TEXT("Text/en.jsonc"), TEXT(R"({ "Thing.A.Title": "Wide \u00e4 text" })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FText Text = Registry.FindText(TextKeyA, Cultures(TEXT("en")));
		ASSERT_THAT(IsTrue(Text.IsCultureInvariant()));
		ASSERT_THAT(IsFalse(Text.IsEmpty()));
		ASSERT_THAT(AreEqual(FString(TEXT("Wide \u00e4 text")), Text.ToString()));
	}

	TEST_METHOD(Text_ValueMustBeAString)
	{
		Registry.AddSource(TextGameRoot, TEXT("Text/en.jsonc"), TEXT("{\n \"Thing.A.Title\": 5,\n \"Thing.B.Title\": \"ok\"\n}"), TEXT("D:/Data/Text/en.jsonc"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(AreEqual(1, Registry.GetErrors().Num()));
		ASSERT_THAT(AreEqual(2, Registry.GetErrors()[0].Line));
		ASSERT_THAT(IsTrue(Registry.GetErrors()[0].Message.Contains(TEXT("Thing.A.Title"))));
		// The good entry still loads.
		ASSERT_THAT(AreEqual(FString(TEXT("ok")), Find(FName("Thing.B.Title"), Cultures(TEXT("en")))));
	}

	TEST_METHOD(Text_EmptyKeyAndDuplicateKey_AreErrors)
	{
		Registry.AddSource(TextGameRoot, TEXT("Text/en.jsonc"), TEXT(R"({ "": "x" })"));
		Registry.AddSource(TextModRoot, TEXT("Text/en.jsonc"), TEXT(R"({ "Thing.A.Title": "one", "Thing.A.Title": "two" })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(AreEqual(2, Registry.GetErrors().Num()));
	}

	TEST_METHOD(Text_BadFileName_IsAnErrorAndSubfoldersAreIgnored)
	{
		Registry.AddSource(TextGameRoot, TEXT("Text/bad name.jsonc"), TEXT("{}"));
		ASSERT_THAT(IsFalse(Registry.AddSource(TextGameRoot, TEXT("Text/Sub/en.jsonc"), TEXT("{}"))));
		ASSERT_THAT(IsFalse(Registry.AddSource(TextGameRoot, TEXT("Text/en.json"), TEXT("{}"))));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(AreEqual(1, Registry.GetErrors().Num()));
		ASSERT_THAT(IsTrue(Registry.GetErrors()[0].Message.Contains(TEXT("not a language name"))));
	}

	TEST_METHOD(Text_FileIsNotARecord)
	{
		Registry.AddSource(TextGameRoot, TEXT("Text/en.jsonc"), TEXT(R"({ "Thing.A.Title": "x" })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(AreEqual(0, Registry.GetRecordKeys().Num()));
		ASSERT_THAT(AreEqual(1, Registry.GetTextCultures().Num()));
	}

	TEST_METHOD(Register_TextFolderIsReserved)
	{
		FLithosTypeDesc Desc;
		Desc.TypeName = FName("Other");
		Desc.Struct = FLithosTestOtherDef::StaticStruct();
		Desc.Folder = TEXT("text");
		FString Error;
		ASSERT_THAT(IsFalse(Registry.RegisterType(Desc, Error)));
		ASSERT_THAT(IsTrue(Error.Contains(TEXT("reserved"))));
	}

	TEST_METHOD(Register_TextFieldThatIsAStructMember_IsRefused)
	{
		FLithosTypeDesc Desc;
		Desc.TypeName = FName("Other");
		Desc.Struct = FLithosTestDef::StaticStruct();
		Desc.Folder = TEXT("Others");
		Desc.TextFields = { FName("Label") };
		FString Error;
		ASSERT_THAT(IsFalse(Registry.RegisterType(Desc, Error)));
		ASSERT_THAT(IsTrue(Error.Contains(TEXT("Label"))));
	}

	TEST_METHOD(Missing_ListsBuiltRecordsWithoutADefaultLanguageString)
	{
		Registry.AddSource(TextGameRoot, TEXT("Things/Has.jsonc"), TEXT("{}"));
		Registry.AddSource(TextGameRoot, TEXT("Things/Lacks.jsonc"), TEXT("{}"));
		Registry.AddSource(TextGameRoot, TEXT("Things/OnlyGerman.jsonc"), TEXT("{}"));
		Registry.AddSource(TextGameRoot, TEXT("Things/Base.jsonc"), TEXT(R"({ "Abstract": true })"));
		Registry.AddSource(TextGameRoot, TEXT("Things/Broken.jsonc"), TEXT(R"({ "Count": "x" })"));
		Registry.AddSource(TextGameRoot, TEXT("Text/en.jsonc"), TEXT(R"({ "Thing.Has.Title": "Has" })"));
		Registry.AddSource(TextGameRoot, TEXT("Text/de.jsonc"), TEXT(R"({ "Thing.OnlyGerman.Title": "nur deutsch" })"));
		ASSERT_THAT(IsFalse(Registry.Build())); // Broken
		const TArray<FName> Missing = Registry.GetMissingText();
		ASSERT_THAT(AreEqual(2, Missing.Num()));
		ASSERT_THAT(AreEqual(FName("Thing.Lacks.Title"), Missing[0]));
		ASSERT_THAT(AreEqual(FName("Thing.OnlyGerman.Title"), Missing[1]));
	}

	TEST_METHOD(Missing_AnOverrideInAnyRootCounts)
	{
		Registry.AddSource(TextGameRoot, TEXT("Things/A.jsonc"), TEXT("{}"));
		Registry.AddSource(TextUserRoot, TEXT("Text/en.jsonc"), TEXT(R"({ "Thing.A.Title": "from a mod" })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(AreEqual(0, Registry.GetMissingText().Num()));
	}

	TEST_METHOD(Lint_UnusedKeysAreListedPerFileInEveryLanguage)
	{
		Registry.AddSource(TextGameRoot, TEXT("Things/A.jsonc"), TEXT(R"({ "TextKeys": { "Title": "Shared.A" } })"));
		Registry.AddSource(TextGameRoot, TEXT("Things/B.jsonc"), TEXT("{}"));
		Registry.AddSource(TextGameRoot, TEXT("Text/en.jsonc"), TEXT(R"({ "Shared.A": "A", "Thing.B.Title": "B", "Thing.Typo.Title": "x", "Thing.A.Title": "old key" })"), TEXT("Game/Text/en.jsonc"));
		Registry.AddSource(TextGameRoot, TEXT("Text/de.jsonc"), TEXT(R"({ "Thing.B.Title": "B de", "Thing.Gone.Title": "weg" })"), TEXT("Game/Text/de.jsonc"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const TArray<FLithosTextIssue> Unused = Registry.GetUnusedText();
		// Sorted by file, then key. Thing.A.Title is unused because the record names Shared.A.
		ASSERT_THAT(AreEqual(3, Unused.Num()));
		ASSERT_THAT(AreEqual(FName("Thing.Gone.Title"), Unused[0].Key));
		ASSERT_THAT(AreEqual(FString(TEXT("de")), Unused[0].Culture));
		ASSERT_THAT(AreEqual(FName("Thing.A.Title"), Unused[1].Key));
		ASSERT_THAT(AreEqual(FName("Thing.Typo.Title"), Unused[2].Key));
		ASSERT_THAT(AreEqual(FString(TEXT("Game/Text/en.jsonc")), Unused[2].File));
	}

	TEST_METHOD(Lint_AbstractAndFailedRecordsDoNotUseKeys_AndAnotherRootsUseCounts)
	{
		Registry.AddSource(TextGameRoot, TEXT("Things/Base.jsonc"), TEXT(R"({ "Abstract": true })"));
		Registry.AddSource(TextGameRoot, TEXT("Things/Used.jsonc"), TEXT("{}"));
		Registry.AddSource(TextGameRoot, TEXT("Text/en.jsonc"), TEXT(R"({ "Thing.Base.Title": "abstract" })"), TEXT("Game/Text/en.jsonc"));
		Registry.AddSource(TextModRoot, TEXT("Text/en.jsonc"), TEXT(R"({ "Thing.Used.Title": "from a mod" })"), TEXT("Mod/Text/en.jsonc"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const TArray<FLithosTextIssue> Unused = Registry.GetUnusedText();
		ASSERT_THAT(AreEqual(1, Unused.Num()));
		ASSERT_THAT(AreEqual(FName("Thing.Base.Title"), Unused[0].Key));
	}

	TEST_METHOD(Lint_UntranslatedKeysAreOtherLanguagesTheDefaultLacks)
	{
		Registry.AddSource(TextGameRoot, TEXT("Things/A.jsonc"), TEXT("{}"));
		Registry.AddSource(TextGameRoot, TEXT("Text/en.jsonc"), TEXT(R"({ "Thing.A.Title": "A" })"), TEXT("Game/Text/en.jsonc"));
		Registry.AddSource(TextGameRoot, TEXT("Text/de.jsonc"), TEXT(R"({ "Thing.A.Title": "A de", "Thing.Old.Title": "alt" })"), TEXT("Game/Text/de.jsonc"));
		Registry.AddSource(TextModRoot, TEXT("Text/en.jsonc"), TEXT(R"({ "Thing.FromMod.Title": "mod" })"), TEXT("Mod/Text/en.jsonc"));
		Registry.AddSource(TextModRoot, TEXT("Text/fr.jsonc"), TEXT(R"({ "Thing.FromMod.Title": "mod fr", "Thing.Nope.Title": "non" })"), TEXT("Mod/Text/fr.jsonc"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const TArray<FLithosTextIssue> Untranslated = Registry.GetUntranslatedText();
		// A key the default language has in any root is fine; the default language's own file is never listed.
		ASSERT_THAT(AreEqual(2, Untranslated.Num()));
		ASSERT_THAT(AreEqual(FName("Thing.Old.Title"), Untranslated[0].Key));
		ASSERT_THAT(AreEqual(FString(TEXT("de")), Untranslated[0].Culture));
		ASSERT_THAT(AreEqual(FName("Thing.Nope.Title"), Untranslated[1].Key));
		ASSERT_THAT(AreEqual(FString(TEXT("fr")), Untranslated[1].Culture));
	}

	TEST_METHOD(Lint_CleanFilesListNothing)
	{
		Registry.AddSource(TextGameRoot, TEXT("Things/A.jsonc"), TEXT("{}"));
		Registry.AddSource(TextGameRoot, TEXT("Text/en.jsonc"), TEXT(R"({ "Thing.A.Title": "A" })"));
		Registry.AddSource(TextGameRoot, TEXT("Text/de.jsonc"), TEXT(R"({ "Thing.A.Title": "A de" })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(AreEqual(0, Registry.GetUnusedText().Num()));
		ASSERT_THAT(AreEqual(0, Registry.GetUntranslatedText().Num()));
	}

	TEST_METHOD(Build_AgainReplacesTheTexts)
	{
		Registry.AddSource(TextGameRoot, TEXT("Text/en.jsonc"), TEXT(R"({ "Thing.A.Title": "first" })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(AreEqual(1, Registry.GetTextCultures().Num()));
		Registry.Clear();
		ASSERT_THAT(AreEqual(FString(TEXT("[Thing.A.Title]")), Find(TextKeyA, Cultures(TEXT("en")))));
	}

	TEST_METHOD(KeyAndGlobalText_AreImplicitAndVisibleWhenMissing)
	{
		ASSERT_THAT(AreEqual(FName("Weapon.M16.Name"), Lithos::TextKey(FName("Weapon"), FName("M16"), FName("Name"))));
		ASSERT_THAT(AreEqual(FString(TEXT("[Test.NoSuchText.Name]")), Lithos::FieldText(FName("Test"), FName("NoSuchText"), FName("Name")).ToString()));
		ASSERT_THAT(AreEqual(FString(TEXT("[Test.Lithos.NoSuchText]")), Lithos::Text(FName("Test.Lithos.NoSuchText")).ToString()));
	}

	TEST_METHOD(ExplicitKey_TwoRecordsShareOneString)
	{
		Registry.AddSource(TextGameRoot, TEXT("Things/A.jsonc"), TEXT(R"({ "TextKeys": { "Title": "Shared.Rifle" } })"));
		Registry.AddSource(TextGameRoot, TEXT("Things/B.jsonc"), TEXT(R"({ "TextKeys": { "Title": "Shared.Rifle" } })"));
		Registry.AddSource(TextGameRoot, TEXT("Things/C.jsonc"), TEXT("{}"));
		Registry.AddSource(TextGameRoot, TEXT("Text/en.jsonc"), TEXT(R"({ "Shared.Rifle": "Rifle", "Thing.C.Title": "Own" })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(AreEqual(FName("Shared.Rifle"), Registry.GetTextKey(TextThingType, FName("A"), FName("Title"))));
		ASSERT_THAT(AreEqual(FName("Shared.Rifle"), Registry.GetTextKey(TextThingType, FName("B"), FName("Title"))));
		// A record without TextKeys keeps the implicit key.
		ASSERT_THAT(AreEqual(FName("Thing.C.Title"), Registry.GetTextKey(TextThingType, FName("C"), FName("Title"))));
		ASSERT_THAT(AreEqual(FString(TEXT("Rifle")), Find(Registry.GetTextKey(TextThingType, FName("B"), FName("Title")), Cultures(TEXT("en")))));
		ASSERT_THAT(AreEqual(0, Registry.GetMissingText().Num()));
	}

	TEST_METHOD(ExplicitKey_IsInheritedAndAChildCanOverrideIt)
	{
		Registry.AddSource(TextGameRoot, TEXT("Things/Base.jsonc"), TEXT(R"({ "Abstract": true, "TextKeys": { "Title": "Shared.Base" } })"));
		Registry.AddSource(TextGameRoot, TEXT("Things/Inherits.jsonc"), TEXT(R"({ "Extends": "Base" })"));
		Registry.AddSource(TextGameRoot, TEXT("Things/Overrides.jsonc"), TEXT(R"({ "Extends": "Base", "TextKeys": { "Title": "Shared.Other" } })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(AreEqual(FName("Shared.Base"), Registry.GetTextKey(TextThingType, FName("Inherits"), FName("Title"))));
		ASSERT_THAT(AreEqual(FName("Shared.Other"), Registry.GetTextKey(TextThingType, FName("Overrides"), FName("Title"))));
	}

	TEST_METHOD(ExplicitKey_MissingStringIsListedOnceUnderTheSharedKey)
	{
		Registry.AddSource(TextGameRoot, TEXT("Things/A.jsonc"), TEXT(R"({ "TextKeys": { "Title": "Shared.Rifle" } })"));
		Registry.AddSource(TextGameRoot, TEXT("Things/B.jsonc"), TEXT(R"({ "TextKeys": { "Title": "Shared.Rifle" } })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const TArray<FName> Missing = Registry.GetMissingText();
		ASSERT_THAT(AreEqual(1, Missing.Num()));
		ASSERT_THAT(AreEqual(FName("Shared.Rifle"), Missing[0]));
	}

	TEST_METHOD(ExplicitKey_UnknownFieldNotAnObjectAndBadValue_AreErrorsWithLines)
	{
		Registry.AddSource(TextGameRoot, TEXT("Things/Unknown.jsonc"), TEXT("{\n \"TextKeys\": {\n \"Nope\": \"X\"\n }\n}"), TEXT("D:/Data/Things/Unknown.jsonc"));
		Registry.AddSource(TextGameRoot, TEXT("Things/NotObject.jsonc"), TEXT(R"({ "TextKeys": "Shared.Rifle" })"));
		Registry.AddSource(TextGameRoot, TEXT("Things/BadValue.jsonc"), TEXT(R"({ "TextKeys": { "Title": 5 } })"));
		Registry.AddSource(TextGameRoot, TEXT("Things/Empty.jsonc"), TEXT(R"({ "TextKeys": { "Title": "" } })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(AreEqual(4, Registry.GetErrors().Num()));
		ASSERT_THAT(AreEqual(0, Registry.GetRecordKeys().Num()));
		bool bFoundUnknown = false;
		for (const FLithosError& Error : Registry.GetErrors())
		{
			if (Error.Message.Contains(TEXT("not a text field")))
			{
				bFoundUnknown = true;
				ASSERT_THAT(AreEqual(3, Error.Line));
			}
		}
		ASSERT_THAT(IsTrue(bFoundUnknown));
	}

	TEST_METHOD(ExplicitKey_IsNotAMemberOfTheDefinition)
	{
		// TextKeys is reserved: it must not reach the struct conversion as an unknown field.
		Registry.AddSource(TextGameRoot, TEXT("Things/A.jsonc"), TEXT(R"({ "TextKeys": { "Title": "Shared.Rifle" } })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(IsTrue(Registry.FindDefinition<FLithosTestDef>(FName("A")) != nullptr));
	}

	TEST_METHOD(Disk_RootDirectoryReadsTheTextFolder)
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("Automation/LithosTest") / FGuid::NewGuid().ToString();
		FFileHelper::SaveStringToFile(TEXT(R"({ "Thing.A.Title": "from disk" })"), *(Directory / TEXT("Text/en.jsonc")));
		FFileHelper::SaveStringToFile(TEXT("{}"), *(Directory / TEXT("Things/A.jsonc")));
		ASSERT_THAT(AreEqual(2, Registry.AddRootDirectory(TextGameRoot, 0, Directory)));
		Registry.Rebuild();
		const FString Found = Find(TextKeyA, Cultures(TEXT("en")));
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		ASSERT_THAT(IsTrue(Registry.GetErrors().Num() == 0));
		ASSERT_THAT(AreEqual(FString(TEXT("from disk")), Found));
		ASSERT_THAT(AreEqual(0, Registry.GetMissingText().Num()));
	}
};
#endif
