// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosDebug.h"
#include "LithosRegistry.h"
#include "LithosTestTypes.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CQTest.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace LithosRegistryTestsPrivate {}
using namespace LithosRegistryTestsPrivate;

namespace LithosRegistryTestsPrivate
{
	const FName GameRoot(TEXT("Game"));
	const FName PluginRoot(TEXT("Plugin"));
	const FName ThingType(TEXT("Thing"));
}

struct FLithosTestFixture
{
	FLithosRegistry Registry;

	void Init()
	{
		FLithosTypeDesc Desc;
		Desc.TypeName = ThingType;
		Desc.Struct = FLithosTestDef::StaticStruct();
		Desc.Folder = TEXT("Things");
		FString Error;
		check(Registry.RegisterType(Desc, Error));
		Registry.AddRoot(GameRoot, 0);
		Registry.AddRoot(PluginRoot, 100);
	}

	void Add(const TCHAR* Path, const TCHAR* Text, FName Root = GameRoot)
	{
		Registry.AddSource(Root, Path, Text);
	}

	bool Build() { return Registry.Build(); }

	const FLithosTestDef* Find(const TCHAR* ID) const { return Registry.FindDefinition<FLithosTestDef>(FName(ID)); }

	/** Index of the first error whose text contains Substring, or INDEX_NONE. */
	int32 ErrorWith(const TCHAR* Substring) const
	{
		return Registry.GetErrors().IndexOfByPredicate([Substring](const FLithosError& E) { return E.ToString().Contains(Substring); });
	}
};

TEST_CLASS(LithosRegistryTests, "BRS.Lithos.Registry")
{
	FLithosTestFixture F;

	BEFORE_EACH()
	{
		F.Init();
	}

	TEST_METHOD(Load_IDIsTheFileName_FoldersAreFree)
	{
		F.Add(TEXT("Things/Arrow/Broadhead.jsonc"), TEXT(R"({ "Count": 3 })"));
		F.Add(TEXT("Things/Flat.jsonc"), TEXT(R"({ "Count": 4 })"));
		F.Add(TEXT("Things/Bullet/Heavy/556x45.jsonc"), TEXT(R"({ "Count": 5 })"));
		F.Add(TEXT("Things/Arrow.Old/Dotted Folder/Spare.jsonc"), TEXT(R"({ "Count": 6 })"));
		ASSERT_THAT(IsTrue(F.Build()));
		ASSERT_THAT(AreEqual(3, F.Find(TEXT("Broadhead")) ? F.Find(TEXT("Broadhead"))->Count : -1));
		ASSERT_THAT(AreEqual(4, F.Find(TEXT("Flat")) ? F.Find(TEXT("Flat"))->Count : -1));
		ASSERT_THAT(AreEqual(5, F.Find(TEXT("556x45")) ? F.Find(TEXT("556x45"))->Count : -1));
		ASSERT_THAT(AreEqual(6, F.Find(TEXT("Spare")) ? F.Find(TEXT("Spare"))->Count : -1));
		ASSERT_THAT(AreEqual(4, F.Registry.GetIDs(ThingType).Num()));
		// The folders are kept for the editor, they are not part of the ID.
		ASSERT_THAT(AreEqual(FString(TEXT("Bullet/Heavy")), F.Registry.FindRecord(ThingType, TEXT("556x45"))->Folder));
		ASSERT_THAT(AreEqual(FString(), F.Registry.FindRecord(ThingType, TEXT("Flat"))->Folder));
	}

	TEST_METHOD(Load_WindowsSeparators_AreAccepted)
	{
		F.Add(TEXT("Things\\Arrow\\Broadhead.jsonc"), TEXT("{}"));
		ASSERT_THAT(IsTrue(F.Build()));
		ASSERT_THAT(IsTrue(F.Find(TEXT("Broadhead")) != nullptr));
	}

	TEST_METHOD(Load_FilesOutsideTypeFolders_AreIgnored)
	{
		ASSERT_THAT(IsFalse(F.Registry.AddSource(GameRoot, TEXT("Other/jsonc"), TEXT("{}"))));
		ASSERT_THAT(IsFalse(F.Registry.AddSource(GameRoot, TEXT("Things/json"), TEXT("{}"))));
		ASSERT_THAT(IsFalse(F.Registry.AddSource(GameRoot, TEXT("Root.jsonc"), TEXT("{}"))));
		ASSERT_THAT(IsTrue(F.Build()));
		ASSERT_THAT(AreEqual(0, F.Registry.NumDefinitions()));
	}

	TEST_METHOD(Load_BadFileName_IsAnError)
	{
		F.Add(TEXT("Things/Dotted.Name.jsonc"), TEXT("{}"));
		F.Add(TEXT("Things/Bad Name.jsonc"), TEXT("{}"));
		ASSERT_THAT(IsFalse(F.Build()));
		ASSERT_THAT(AreEqual(2, F.Registry.GetErrors().Num()));
		ASSERT_THAT(IsTrue(F.ErrorWith(TEXT("not a valid record ID")) != INDEX_NONE));
	}

	TEST_METHOD(Convert_AllSupportedPropertyKinds)
	{
		F.Add(TEXT("Things/All.jsonc"), TEXT(R"({
			"Count": -7, "Small": 200, "Speed": 2.5, "bFlag": true, "Label": "hi", "Name": "Nm",
			"Mode": "Burst", "Tag": "Test.Lithos.Alpha",
			"Inner": { "A": 1.5, "Keys": [1, 2, 3] },
			"List": [ { "A": 1 }, { "A": 2, "Keys": [9] } ]
		})"));
		ASSERT_THAT(IsTrue(F.Build()));
		const FLithosTestDef* Def = F.Find(TEXT("All"));
		ASSERT_THAT(IsTrue(Def != nullptr));
		ASSERT_THAT(AreEqual(-7, Def->Count));
		ASSERT_THAT(AreEqual(200, static_cast<int32>(Def->Small)));
		ASSERT_THAT(IsNear(2.5f, Def->Speed, 0.0001f));
		ASSERT_THAT(IsTrue(Def->bFlag));
		ASSERT_THAT(AreEqual(FString(TEXT("hi")), Def->Label));
		ASSERT_THAT(AreEqual(FName(TEXT("Nm")), Def->Name));
		ASSERT_THAT(IsTrue(Def->Mode == ELithosTestMode::Burst));
		ASSERT_THAT(AreEqual(LithosTest::TagAlpha, Def->Tag.GetTagName()));
		ASSERT_THAT(IsNear(1.5f, Def->Inner.A, 0.0001f));
		ASSERT_THAT(AreEqual(3, Def->Inner.Keys.Num()));
		ASSERT_THAT(AreEqual(2, Def->List.Num()));
		ASSERT_THAT(AreEqual(9, Def->List[1].Keys.Num() == 1 ? static_cast<int32>(Def->List[1].Keys[0]) : -1));
	}

	TEST_METHOD(Convert_MissingFields_KeepTheirDefaults)
	{
		F.Add(TEXT("Things/Empty.jsonc"), TEXT("{}"));
		ASSERT_THAT(IsTrue(F.Build()));
		ASSERT_THAT(IsNear(1.f, F.Find(TEXT("Empty"))->Speed, 0.0001f));
	}

	TEST_METHOD(Convert_UnknownField_FailsWithFileAndLine)
	{
		F.Registry.AddSource(GameRoot, TEXT("Things/A.jsonc"), TEXT("{\n  \"Count\": 1,\n  \"Inner\": {\n    \"Typo\": 2\n  }\n}"), TEXT("D:/Data/Things/A.jsonc"));
		ASSERT_THAT(IsFalse(F.Build()));
		ASSERT_THAT(AreEqual(1, F.Registry.GetErrors().Num()));
		const FLithosError& Error = F.Registry.GetErrors()[0];
		ASSERT_THAT(AreEqual(FString(TEXT("D:/Data/Things/A.jsonc")), Error.File));
		ASSERT_THAT(AreEqual(4, Error.Line));
		ASSERT_THAT(AreEqual(FString(TEXT("A")), Error.Record));
		ASSERT_THAT(IsTrue(Error.Message.Contains(TEXT("Inner.Typo"))));
		ASSERT_THAT(IsNull(F.Find(TEXT("A"))));
	}

	TEST_METHOD(Convert_WrongCaseField_IsRejectedWithAHint)
	{
		F.Add(TEXT("Things/A.jsonc"), TEXT(R"({ "count": 1 })"));
		ASSERT_THAT(IsFalse(F.Build()));
		ASSERT_THAT(IsTrue(F.ErrorWith(TEXT("did you mean \"Count\"")) != INDEX_NONE));
	}

	TEST_METHOD(Convert_WrongType_FailsWithTheValuesLine)
	{
		F.Add(TEXT("Things/A.jsonc"), TEXT("{\n\"Speed\": \"fast\"\n}"));
		ASSERT_THAT(IsFalse(F.Build()));
		ASSERT_THAT(AreEqual(2, F.Registry.GetErrors()[0].Line));
		ASSERT_THAT(IsTrue(F.Registry.GetErrors()[0].Message.Contains(TEXT("expected number, got string"))));
	}

	TEST_METHOD(Convert_IntegerChecks)
	{
		F.Add(TEXT("Things/Frac.jsonc"), TEXT(R"({ "Count": 1.5 })"));
		F.Add(TEXT("Things/Big.jsonc"), TEXT(R"({ "Count": 3000000000 })"));
		F.Add(TEXT("Things/Neg.jsonc"), TEXT(R"({ "Small": -1 })"));
		F.Add(TEXT("Things/Wide.jsonc"), TEXT(R"({ "Small": 256 })"));
		ASSERT_THAT(IsFalse(F.Build()));
		ASSERT_THAT(AreEqual(4, F.Registry.GetErrors().Num()));
		ASSERT_THAT(AreEqual(0, F.Registry.NumDefinitions()));
	}

	TEST_METHOD(Convert_UnknownEnumName_Fails)
	{
		F.Add(TEXT("Things/A.jsonc"), TEXT(R"({ "Mode": "Sideways" })"));
		ASSERT_THAT(IsFalse(F.Build()));
		ASSERT_THAT(IsTrue(F.ErrorWith(TEXT("\"Sideways\" is not a value of")) != INDEX_NONE));
	}

	TEST_METHOD(Convert_UnknownTag_Fails)
	{
		F.Add(TEXT("Things/A.jsonc"), TEXT(R"({ "Tag": "Test.Lithos.Nope" })"));
		ASSERT_THAT(IsFalse(F.Build()));
		ASSERT_THAT(IsTrue(F.ErrorWith(TEXT("unknown gameplay tag")) != INDEX_NONE));
	}

	TEST_METHOD(Load_ParseError_NamesFileAndRecord)
	{
		F.Add(TEXT("Things/Bad.jsonc"), TEXT("{\n\"Count\": ,\n}"));
		ASSERT_THAT(IsFalse(F.Build()));
		ASSERT_THAT(AreEqual(1, F.Registry.GetErrors().Num()));
		ASSERT_THAT(AreEqual(2, F.Registry.GetErrors()[0].Line));
		ASSERT_THAT(AreEqual(FString(TEXT("Bad")), F.Registry.GetErrors()[0].Record));
	}

	TEST_METHOD(Load_DuplicateFieldInFile_Fails)
	{
		F.Add(TEXT("Things/Dup.jsonc"), TEXT("{\n\"Count\": 1,\n\"Count\": 2\n}"));
		ASSERT_THAT(IsFalse(F.Build()));
		ASSERT_THAT(AreEqual(3, F.Registry.GetErrors()[0].Line));
		ASSERT_THAT(IsNull(F.Find(TEXT("Dup"))));
	}

	TEST_METHOD(Load_DuplicateIDAcrossRoots_IsAnErrorNamingBothFiles)
	{
		F.Registry.AddSource(GameRoot, TEXT("Things/X.jsonc"), TEXT("{}"), TEXT("game/X.jsonc"));
		F.Registry.AddSource(PluginRoot, TEXT("Things/X.jsonc"), TEXT("{}"), TEXT("plugin/X.jsonc"));
		ASSERT_THAT(IsFalse(F.Build()));
		ASSERT_THAT(AreEqual(1, F.Registry.GetErrors().Num()));
		const FLithosError& Error = F.Registry.GetErrors()[0];
		ASSERT_THAT(AreEqual(FString(TEXT("plugin/X.jsonc")), Error.File));
		ASSERT_THAT(IsTrue(Error.Message.Contains(TEXT("game/X.jsonc"))));
		// The lower root (game) keeps the slot: a plugin only adds IDs (T-1056).
		ASSERT_THAT(AreEqual(FString(TEXT("game/X.jsonc")), F.Registry.FindRecord(ThingType, TEXT("X"))->SourceFile));
	}

	// Mod layer (T-1056): Mod and User roots replace the record of a lower root; Core and Plugin roots only add.
	TEST_METHOD(ModLayer_RootKindFollowsThePriorityUnlessGiven)
	{
		F.Registry.AddRoot(TEXT("M"), Lithos::PriorityMod);
		F.Registry.AddRoot(TEXT("U"), Lithos::PriorityUser);
		F.Registry.AddRoot(TEXT("Odd"), 0, Lithos::ERootKind::Mod);
		ASSERT_THAT(IsTrue(F.Registry.GetRootKind(GameRoot) == Lithos::ERootKind::Core));
		ASSERT_THAT(IsTrue(F.Registry.GetRootKind(PluginRoot) == Lithos::ERootKind::Plugin));
		ASSERT_THAT(IsTrue(F.Registry.GetRootKind(TEXT("M")) == Lithos::ERootKind::Mod));
		ASSERT_THAT(IsTrue(F.Registry.GetRootKind(TEXT("U")) == Lithos::ERootKind::User));
		ASSERT_THAT(IsTrue(F.Registry.GetRootKind(TEXT("Odd")) == Lithos::ERootKind::Mod));
		ASSERT_THAT(IsTrue(F.Registry.GetRootKind(TEXT("Never")) == Lithos::ERootKind::Core));
	}

	TEST_METHOD(ModLayer_ModReplacesCore_AndKeepsBothLayers)
	{
		F.Registry.AddRoot(TEXT("ModA"), Lithos::PriorityMod);
		// Added mod first: the order of AddSource must not matter, the root priority does.
		F.Registry.AddSource(TEXT("ModA"), TEXT("Things/X.jsonc"), TEXT(R"({ "Count": 2 })"), TEXT("mod/X.jsonc"));
		F.Registry.AddSource(GameRoot, TEXT("Things/X.jsonc"), TEXT(R"({ "Count": 1, "Speed": 4 })"), TEXT("game/X.jsonc"));
		ASSERT_THAT(IsTrue(F.Build()));
		ASSERT_THAT(AreEqual(0, F.Registry.GetWarnings().Num()));
		ASSERT_THAT(AreEqual(2, F.Find(TEXT("X"))->Count));
		// The mod replaces the whole record: the core file's Speed does not leak through.
		ASSERT_THAT(IsNear(1.f, F.Find(TEXT("X"))->Speed, 0.0001f));
		const FLithosRecord* Record = F.Registry.FindRecord(ThingType, TEXT("X"));
		ASSERT_THAT(AreEqual(FName(TEXT("ModA")), Record->Root));
		ASSERT_THAT(AreEqual(FString(TEXT("mod/X.jsonc")), Record->SourceFile));
		ASSERT_THAT(AreEqual(2, Record->Layers.Num()));
		ASSERT_THAT(AreEqual(GameRoot, Record->Layers[0].Root));
		ASSERT_THAT(AreEqual(FString(TEXT("game/X.jsonc")), Record->Layers[0].File));
		ASSERT_THAT(AreEqual(FName(TEXT("ModA")), Record->Layers[1].Root));
		ASSERT_THAT(AreEqual(FString(TEXT("mod/X.jsonc")), Record->Layers[1].File));
		ASSERT_THAT(AreEqual(1, F.Registry.GetIDs(ThingType).Num()));
	}

	TEST_METHOD(Show_ListsTheLayersTopFirstWithRootKindFileAndHow)
	{
		F.Registry.AddRoot(TEXT("ModA"), Lithos::PriorityMod);
		F.Registry.AddRoot(TEXT("Me"), Lithos::PriorityUser);
		F.Registry.AddSource(GameRoot, TEXT("Things/X.jsonc"), TEXT(R"({ "Count": 1 })"), TEXT("game/Data/Things/X.jsonc"));
		F.Registry.AddSource(TEXT("ModA"), TEXT("Things/X.jsonc"), TEXT(R"({ "Count": 2 })"), TEXT("mod/Data/Things/X.jsonc"));
		F.Registry.AddSource(TEXT("Me"), TEXT("Things/X.jsonc"), TEXT(R"({ "Patch": true, "Speed": 9 })"), TEXT("me/Data/Things/X.jsonc"));
		ASSERT_THAT(IsTrue(F.Build()));
		const TArray<FString> Lines = Lithos::FormatShow(F.Registry, ThingType, TEXT("X"));
		const int32 Header = Lines.IndexOfByKey(FString(TEXT("Layers (top first):")));
		ASSERT_THAT(IsTrue(Header != INDEX_NONE));
		ASSERT_THAT(AreEqual(FString(TEXT("  Me (User) Things/X.jsonc  Patch")), Lines[Header + 1]));
		ASSERT_THAT(AreEqual(FString(TEXT("  ModA (Mod) Things/X.jsonc  Replace")), Lines[Header + 2]));
		ASSERT_THAT(AreEqual(FString(TEXT("  Game (Core) Things/X.jsonc  Base")), Lines[Header + 3]));
	}

	TEST_METHOD(Show_ASingleLayerRecordHasNoLayerBlock)
	{
		F.Add(TEXT("Things/Solo.jsonc"), TEXT("{}"));
		ASSERT_THAT(IsTrue(F.Build()));
		ASSERT_THAT(IsFalse(FString::Join(Lithos::FormatShow(F.Registry, ThingType, TEXT("Solo")), TEXT("\n")).Contains(TEXT("Layers"))));
	}

	TEST_METHOD(List_MarksOnlyTheOverriddenRecords)
	{
		F.Registry.AddRoot(TEXT("ModA"), Lithos::PriorityMod);
		F.Registry.AddSource(GameRoot, TEXT("Things/X.jsonc"), TEXT("{}"), TEXT("game/Data/Things/X.jsonc"));
		F.Registry.AddSource(GameRoot, TEXT("Things/Y.jsonc"), TEXT("{}"), TEXT("game/Data/Things/Y.jsonc"));
		F.Registry.AddSource(TEXT("ModA"), TEXT("Things/X.jsonc"), TEXT("{}"), TEXT("mod/Data/Things/X.jsonc"));
		ASSERT_THAT(IsTrue(F.Build()));
		const TArray<FString> Lines = Lithos::FormatList(F.Registry);
		const FString* X = Lines.FindByPredicate([](const FString& L) { return L.StartsWith(TEXT("X (")); });
		const FString* Y = Lines.FindByPredicate([](const FString& L) { return L.StartsWith(TEXT("Y (")); });
		ASSERT_THAT(IsTrue(X && Y));
		ASSERT_THAT(IsTrue(X->EndsWith(TEXT("overridden by ModA"))));
		ASSERT_THAT(IsFalse(Y->Contains(TEXT("overridden"))));
	}

	TEST_METHOD(ModLayer_PluginAgainstCore_StaysAnError)
	{
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Count": 1 })"), GameRoot);
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Count": 2 })"), PluginRoot);
		ASSERT_THAT(IsFalse(F.Build()));
		ASSERT_THAT(IsTrue(F.ErrorWith(TEXT("duplicate ID")) != INDEX_NONE));
		ASSERT_THAT(AreEqual(1, F.Find(TEXT("X"))->Count));
		ASSERT_THAT(AreEqual(1, F.Registry.FindRecord(ThingType, TEXT("X"))->Layers.Num()));
	}

	TEST_METHOD(ModLayer_TwoFilesOfOneModRoot_StayAnError)
	{
		F.Registry.AddRoot(TEXT("ModA"), Lithos::PriorityMod);
		F.Add(TEXT("Things/Arrow/X.jsonc"), TEXT("{}"), TEXT("ModA"));
		F.Add(TEXT("Things/Bullet/X.jsonc"), TEXT("{}"), TEXT("ModA"));
		ASSERT_THAT(IsFalse(F.Build()));
		ASSERT_THAT(AreEqual(1, F.Registry.GetErrors().Num()));
		ASSERT_THAT(IsTrue(F.ErrorWith(TEXT("duplicate ID")) != INDEX_NONE));
	}

	TEST_METHOD(ModLayer_TwoMods_WarnNamingBothAndTheLaterWins)
	{
		F.Registry.AddRoot(TEXT("ModA"), Lithos::PriorityMod);
		F.Registry.AddRoot(TEXT("ModB"), Lithos::PriorityMod);
		F.Registry.AddSource(TEXT("ModB"), TEXT("Things/X.jsonc"), TEXT(R"({ "Count": 3 })"), TEXT("b/X.jsonc"));
		F.Registry.AddSource(TEXT("ModA"), TEXT("Things/X.jsonc"), TEXT(R"({ "Count": 2 })"), TEXT("a/X.jsonc"));
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Count": 1 })"), GameRoot);
		TestRunner->AddExpectedMessagePlain(TEXT("mod ModB replaces record \"X\""), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
		// Build() is still true: a warning is not an error. Core to ModA replaces silently, ModA to ModB warns.
		ASSERT_THAT(IsTrue(F.Build()));
		ASSERT_THAT(AreEqual(1, F.Registry.GetWarnings().Num()));
		const FLithosError& Warning = F.Registry.GetWarnings()[0];
		ASSERT_THAT(AreEqual(FString(TEXT("b/X.jsonc")), Warning.File));
		ASSERT_THAT(IsTrue(Warning.Message.Contains(TEXT("ModA"))));
		ASSERT_THAT(IsTrue(Warning.Message.Contains(TEXT("a/X.jsonc"))));
		ASSERT_THAT(AreEqual(3, F.Find(TEXT("X"))->Count));
		const FLithosRecord* Record = F.Registry.FindRecord(ThingType, TEXT("X"));
		ASSERT_THAT(AreEqual(3, Record->Layers.Num()));
		ASSERT_THAT(AreEqual(FName(TEXT("ModB")), Record->Layers.Last().Root));
		// A second build starts with no warnings of its own.
		F.Registry.Clear();
		ASSERT_THAT(AreEqual(0, F.Registry.GetWarnings().Num()));
	}

	TEST_METHOD(ModLayer_UserOverMod_ReplacesWithoutAWarning)
	{
		F.Registry.AddRoot(TEXT("ModA"), Lithos::PriorityMod);
		F.Registry.AddRoot(TEXT("Me"), Lithos::PriorityUser);
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Count": 1 })"), GameRoot);
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Count": 2 })"), TEXT("ModA"));
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Count": 9 })"), TEXT("Me"));
		ASSERT_THAT(IsTrue(F.Build()));
		ASSERT_THAT(AreEqual(0, F.Registry.GetWarnings().Num()));
		ASSERT_THAT(AreEqual(9, F.Find(TEXT("X"))->Count));
		ASSERT_THAT(AreEqual(3, F.Registry.FindRecord(ThingType, TEXT("X"))->Layers.Num()));
	}

	TEST_METHOD(ModLayer_CoreChildExtendsAReplacedParent_SeesTheModsValues)
	{
		F.Registry.AddRoot(TEXT("ModA"), Lithos::PriorityMod);
		F.Add(TEXT("Things/Parent.jsonc"), TEXT(R"({ "Count": 5, "Speed": 2 })"), GameRoot);
		F.Add(TEXT("Things/Child.jsonc"), TEXT(R"({ "Extends": "Parent", "Label": "kid" })"), GameRoot);
		F.Add(TEXT("Things/Parent.jsonc"), TEXT(R"({ "Count": 9 })"), TEXT("ModA"));
		ASSERT_THAT(IsTrue(F.Build()));
		const FLithosTestDef* Child = F.Find(TEXT("Child"));
		ASSERT_THAT(IsTrue(Child != nullptr));
		ASSERT_THAT(AreEqual(9, Child->Count));
		ASSERT_THAT(IsNear(1.f, Child->Speed, 0.0001f));
		ASSERT_THAT(AreEqual(FString(TEXT("kid")), Child->Label));
		// The child itself was not replaced.
		ASSERT_THAT(AreEqual(1, F.Registry.FindRecord(ThingType, TEXT("Child"))->Layers.Num()));
	}

	TEST_METHOD(ModLayer_ModFileThatFailsToParse_LeavesTheLowerRecord)
	{
		F.Registry.AddRoot(TEXT("ModA"), Lithos::PriorityMod);
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Count": 1 })"), GameRoot);
		F.Registry.AddSource(TEXT("ModA"), TEXT("Things/X.jsonc"), TEXT("{ \"Count\": "), TEXT("mod/X.jsonc"));
		ASSERT_THAT(IsFalse(F.Build()));
		ASSERT_THAT(AreEqual(1, F.Find(TEXT("X"))->Count));
		ASSERT_THAT(AreEqual(1, F.Registry.FindRecord(ThingType, TEXT("X"))->Layers.Num()));
	}

	// Patch records (T-1057): "Patch": true in a Mod or User file merges onto the record below instead of replacing it.
	TEST_METHOD(Patch_OneField_SurvivesAChangeToAnotherBaseField)
	{
		F.Registry.AddRoot(TEXT("ModA"), Lithos::PriorityMod);
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Count": 1, "Speed": 4 })"), GameRoot);
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Patch": true, "Count": 2 })"), TEXT("ModA"));
		ASSERT_THAT(IsTrue(F.Build()));
		ASSERT_THAT(AreEqual(0, F.Registry.GetWarnings().Num()));
		ASSERT_THAT(AreEqual(2, F.Find(TEXT("X"))->Count));
		ASSERT_THAT(IsNear(4.f, F.Find(TEXT("X"))->Speed, 0.0001f));
		const FLithosRecord* Record = F.Registry.FindRecord(ThingType, TEXT("X"));
		ASSERT_THAT(AreEqual(2, Record->Layers.Num()));
		ASSERT_THAT(IsFalse(Record->Layers[0].bPatch));
		ASSERT_THAT(IsTrue(Record->Layers[1].bPatch));
		ASSERT_THAT(IsTrue(Record->bPatch));

		// The base changes another field (as an update of the base game would): the patch still applies on top.
		FLithosTestFixture Updated;
		Updated.Init();
		Updated.Registry.AddRoot(TEXT("ModA"), Lithos::PriorityMod);
		Updated.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Count": 1, "Speed": 7 })"), GameRoot);
		Updated.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Patch": true, "Count": 2 })"), TEXT("ModA"));
		ASSERT_THAT(IsTrue(Updated.Build()));
		ASSERT_THAT(AreEqual(2, Updated.Find(TEXT("X"))->Count));
		ASSERT_THAT(IsNear(7.f, Updated.Find(TEXT("X"))->Speed, 0.0001f));
	}

	TEST_METHOD(Patch_TwoStackedPatches_BothApplyInRootOrder)
	{
		F.Registry.AddRoot(TEXT("ModA"), Lithos::PriorityMod);
		F.Registry.AddRoot(TEXT("ModB"), Lithos::PriorityMod);
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Count": 1, "Speed": 4 })"), GameRoot);
		// Added in reverse: the root order decides, not AddSource order.
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Patch": true, "Count": 3, "Label": "b" })"), TEXT("ModB"));
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Patch": true, "Count": 2, "Speed": 5 })"), TEXT("ModA"));
		ASSERT_THAT(IsTrue(F.Build()));
		ASSERT_THAT(AreEqual(0, F.Registry.GetWarnings().Num()));
		const FLithosTestDef* X = F.Find(TEXT("X"));
		ASSERT_THAT(AreEqual(3, X->Count));
		ASSERT_THAT(IsNear(5.f, X->Speed, 0.0001f));
		ASSERT_THAT(AreEqual(FString(TEXT("b")), X->Label));
		ASSERT_THAT(AreEqual(3, F.Registry.FindRecord(ThingType, TEXT("X"))->Layers.Num()));
	}

	TEST_METHOD(Patch_OverAReplace_MergesOntoTheReplacement)
	{
		F.Registry.AddRoot(TEXT("ModA"), Lithos::PriorityMod);
		F.Registry.AddRoot(TEXT("ModB"), Lithos::PriorityMod);
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Count": 1, "Speed": 4, "Label": "core" })"), GameRoot);
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Count": 2, "Speed": 5 })"), TEXT("ModA"));
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Patch": true, "Count": 9 })"), TEXT("ModB"));
		// The replace warning is for mod over mod; a patch is not a replace, so only the ModA replace of Core (silent) happens.
		ASSERT_THAT(IsTrue(F.Build()));
		ASSERT_THAT(AreEqual(0, F.Registry.GetWarnings().Num()));
		const FLithosTestDef* X = F.Find(TEXT("X"));
		ASSERT_THAT(AreEqual(9, X->Count));
		ASSERT_THAT(IsNear(5.f, X->Speed, 0.0001f));
		// ModA replaced the whole core record, so the core Label does not come back.
		ASSERT_THAT(AreEqual(FString(), X->Label));
	}

	TEST_METHOD(Patch_ThenAReplaceInALaterMod_DropsThePatch)
	{
		F.Registry.AddRoot(TEXT("ModA"), Lithos::PriorityMod);
		F.Registry.AddRoot(TEXT("ModB"), Lithos::PriorityMod);
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Count": 1, "Speed": 4 })"), GameRoot);
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Patch": true, "Label": "a" })"), TEXT("ModA"));
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Count": 7 })"), TEXT("ModB"));
		TestRunner->AddExpectedMessagePlain(TEXT("mod ModB replaces record \"X\""), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
		ASSERT_THAT(IsTrue(F.Build()));
		const FLithosTestDef* X = F.Find(TEXT("X"));
		ASSERT_THAT(AreEqual(7, X->Count));
		ASSERT_THAT(IsNear(1.f, X->Speed, 0.0001f));
		ASSERT_THAT(AreEqual(FString(), X->Label));
		ASSERT_THAT(IsFalse(F.Registry.FindRecord(ThingType, TEXT("X"))->bPatch));
	}

	TEST_METHOD(Patch_Children_SeeThePatchedParent)
	{
		F.Registry.AddRoot(TEXT("ModA"), Lithos::PriorityMod);
		F.Add(TEXT("Things/Parent.jsonc"), TEXT(R"({ "Count": 5, "Speed": 2 })"), GameRoot);
		F.Add(TEXT("Things/Child.jsonc"), TEXT(R"({ "Extends": "Parent", "Label": "kid" })"), GameRoot);
		F.Add(TEXT("Things/Parent.jsonc"), TEXT(R"({ "Patch": true, "Count": 9 })"), TEXT("ModA"));
		ASSERT_THAT(IsTrue(F.Build()));
		const FLithosTestDef* Child = F.Find(TEXT("Child"));
		ASSERT_THAT(AreEqual(9, Child->Count));
		ASSERT_THAT(IsNear(2.f, Child->Speed, 0.0001f));
		ASSERT_THAT(AreEqual(FString(TEXT("kid")), Child->Label));
	}

	TEST_METHOD(Patch_KeepsTheParentOfTheRecordBelow_AndAllowsTheSameExtends)
	{
		F.Registry.AddRoot(TEXT("ModA"), Lithos::PriorityMod);
		F.Registry.AddRoot(TEXT("ModB"), Lithos::PriorityMod);
		F.Add(TEXT("Things/Base.jsonc"), TEXT(R"({ "Count": 5, "Speed": 2 })"), GameRoot);
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Extends": "Base", "Label": "x" })"), GameRoot);
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Patch": true, "Count": 8 })"), TEXT("ModA"));
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Patch": true, "Extends": "Base", "Speed": 6 })"), TEXT("ModB"));
		ASSERT_THAT(IsTrue(F.Build()));
		const FLithosTestDef* X = F.Find(TEXT("X"));
		ASSERT_THAT(AreEqual(8, X->Count));
		ASSERT_THAT(IsNear(6.f, X->Speed, 0.0001f));
		ASSERT_THAT(AreEqual(FString(TEXT("x")), X->Label));
		ASSERT_THAT(AreEqual(FName(TEXT("Base")), F.Registry.FindRecord(ThingType, TEXT("X"))->Parent));
	}

	TEST_METHOD(Patch_WithNothingBelow_IsAnError)
	{
		F.Registry.AddRoot(TEXT("ModA"), Lithos::PriorityMod);
		F.Add(TEXT("Things/Lonely.jsonc"), TEXT(R"({ "Patch": true, "Count": 2 })"), TEXT("ModA"));
		ASSERT_THAT(IsFalse(F.Build()));
		ASSERT_THAT(AreEqual(1, F.Registry.GetErrors().Num()));
		ASSERT_THAT(IsTrue(F.ErrorWith(TEXT("nothing to patch")) != INDEX_NONE));
		ASSERT_THAT(IsTrue(F.Find(TEXT("Lonely")) == nullptr));
	}

	TEST_METHOD(Patch_InACoreOrPluginRoot_IsAnError)
	{
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Count": 1 })"), GameRoot);
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Patch": true, "Count": 2 })"), PluginRoot);
		F.Add(TEXT("Things/Y.jsonc"), TEXT(R"({ "Patch": true, "Count": 2 })"), GameRoot);
		ASSERT_THAT(IsFalse(F.Build()));
		ASSERT_THAT(AreEqual(2, F.Registry.GetErrors().Num()));
		ASSERT_THAT(IsTrue(F.ErrorWith(TEXT("only allowed in a Mod or User root")) != INDEX_NONE));
		ASSERT_THAT(AreEqual(1, F.Find(TEXT("X"))->Count));
		ASSERT_THAT(IsTrue(F.Find(TEXT("Y")) == nullptr));
	}

	TEST_METHOD(Patch_TogetherWithADifferentExtends_IsAnError)
	{
		F.Registry.AddRoot(TEXT("ModA"), Lithos::PriorityMod);
		F.Add(TEXT("Things/Base.jsonc"), TEXT("{}"), GameRoot);
		F.Add(TEXT("Things/Other.jsonc"), TEXT("{}"), GameRoot);
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Extends": "Base", "Count": 1 })"), GameRoot);
		F.Add(TEXT("Things/Y.jsonc"), TEXT(R"({ "Count": 1 })"), GameRoot);
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Patch": true, "Extends": "Other", "Count": 2 })"), TEXT("ModA"));
		F.Add(TEXT("Things/Y.jsonc"), TEXT(R"({ "Patch": true, "Extends": "Base", "Count": 2 })"), TEXT("ModA"));
		ASSERT_THAT(IsFalse(F.Build()));
		ASSERT_THAT(AreEqual(2, F.Registry.GetErrors().Num()));
		ASSERT_THAT(IsTrue(F.ErrorWith(TEXT("different Extends")) != INDEX_NONE));
		// The lower records stay.
		ASSERT_THAT(AreEqual(1, F.Find(TEXT("X"))->Count));
		ASSERT_THAT(AreEqual(1, F.Find(TEXT("Y"))->Count));
	}

	TEST_METHOD(Patch_MustBeABool_AndFalseMeansAReplace)
	{
		F.Registry.AddRoot(TEXT("ModA"), Lithos::PriorityMod);
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Count": 1, "Speed": 4 })"), GameRoot);
		F.Add(TEXT("Things/Y.jsonc"), TEXT(R"({ "Count": 1, "Speed": 4 })"), GameRoot);
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Patch": "yes", "Count": 2 })"), TEXT("ModA"));
		F.Add(TEXT("Things/Y.jsonc"), TEXT(R"({ "Patch": false, "Count": 2 })"), TEXT("ModA"));
		ASSERT_THAT(IsFalse(F.Build()));
		ASSERT_THAT(AreEqual(1, F.Registry.GetErrors().Num()));
		ASSERT_THAT(IsTrue(F.ErrorWith(TEXT("Patch must be true or false")) != INDEX_NONE));
		ASSERT_THAT(AreEqual(1, F.Find(TEXT("X"))->Count));
		ASSERT_THAT(AreEqual(2, F.Find(TEXT("Y"))->Count));
		ASSERT_THAT(IsNear(1.f, F.Find(TEXT("Y"))->Speed, 0.0001f));
	}

	TEST_METHOD(Patch_UnknownFieldInAPatch_FailsTheMergedRecordLikeAnyOtherFile)
	{
		F.Registry.AddRoot(TEXT("ModA"), Lithos::PriorityMod);
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Count": 1 })"), GameRoot);
		F.Add(TEXT("Things/X.jsonc"), TEXT(R"({ "Patch": true, "Cuont": 2 })"), TEXT("ModA"));
		ASSERT_THAT(IsFalse(F.Build()));
		ASSERT_THAT(IsTrue(F.Registry.GetErrors().Num() >= 1));
		ASSERT_THAT(IsTrue(F.Find(TEXT("X")) == nullptr));
	}

	TEST_METHOD(Load_DuplicateIDInDifferentFoldersOfOneType_IsAnErrorNamingBothFiles)
	{
		F.Registry.AddSource(GameRoot, TEXT("Things/Arrow/X.jsonc"), TEXT("{}"), TEXT("game/Arrow/X.jsonc"));
		F.Registry.AddSource(GameRoot, TEXT("Things/Bullet/X.jsonc"), TEXT("{}"), TEXT("game/Bullet/X.jsonc"));
		ASSERT_THAT(IsFalse(F.Build()));
		ASSERT_THAT(AreEqual(1, F.Registry.GetErrors().Num()));
		const FLithosError& Error = F.Registry.GetErrors()[0];
		ASSERT_THAT(AreEqual(FString(TEXT("game/Bullet/X.jsonc")), Error.File));
		ASSERT_THAT(IsTrue(Error.Message.Contains(TEXT("game/Arrow/X.jsonc"))));
		ASSERT_THAT(IsTrue(Error.Message.Contains(TEXT("duplicate ID"))));
		ASSERT_THAT(AreEqual(1, F.Registry.GetIDs(ThingType).Num()));
	}

	TEST_METHOD(Load_SameNameInTwoTypes_IsTwoRecords)
	{
		FLithosTypeDesc Other;
		Other.TypeName = TEXT("Other");
		Other.Struct = FLithosTestOtherDef::StaticStruct();
		Other.Folder = TEXT("Others");
		FString Error;
		ASSERT_THAT(IsTrue(F.Registry.RegisterType(Other, Error)));
		F.Add(TEXT("Things/Shared.jsonc"), TEXT(R"({ "Count": 7 })"));
		F.Add(TEXT("Others/Shared.jsonc"), TEXT(R"({ "Value": 9 })"));
		ASSERT_THAT(IsTrue(F.Build()));
		ASSERT_THAT(AreEqual(2, F.Registry.NumDefinitions()));
		ASSERT_THAT(AreEqual(7, F.Find(TEXT("Shared"))->Count));
		ASSERT_THAT(AreEqual(9, F.Registry.FindDefinition<FLithosTestOtherDef>(TEXT("Shared"))->Value));
		ASSERT_THAT(AreEqual(9, F.Registry.FindDefinition<FLithosTestOtherDef>(FName("Other"), TEXT("Shared"))->Value));
		ASSERT_THAT(IsNull(F.Registry.FindDefinition<FLithosTestOtherDef>(ThingType, TEXT("Shared"))));
		ASSERT_THAT(IsTrue(F.Registry.FindRecord(ThingType, TEXT("Shared")) != F.Registry.FindRecord(FName("Other"), TEXT("Shared"))));
		ASSERT_THAT(AreEqual(2, F.Registry.GetRecordKeys().Num()));
	}

	TEST_METHOD(Show_ANameInTwoTypes_AsksForTheType)
	{
		FLithosTypeDesc Other;
		Other.TypeName = TEXT("Other");
		Other.Struct = FLithosTestOtherDef::StaticStruct();
		Other.Folder = TEXT("Others");
		FString Error;
		ASSERT_THAT(IsTrue(F.Registry.RegisterType(Other, Error)));
		F.Add(TEXT("Things/Shared.jsonc"), TEXT("{}"));
		F.Add(TEXT("Others/Shared.jsonc"), TEXT("{}"));
		F.Add(TEXT("Things/Only.jsonc"), TEXT("{}"));
		ASSERT_THAT(IsTrue(F.Build()));
		const auto Show = [this](const FName A, const FName B = NAME_None)
		{
			return FString::Join(B.IsNone() ? Lithos::FormatShow(F.Registry, A) : Lithos::FormatShow(F.Registry, A, B), TEXT("\n"));
		};
		const FString Ambiguous = Show(FName("Shared"));
		ASSERT_THAT(IsTrue(Ambiguous.Contains(TEXT("is a record of 2 types"))));
		ASSERT_THAT(IsTrue(Ambiguous.Contains(TEXT("  Other"))));
		ASSERT_THAT(IsTrue(Ambiguous.Contains(TEXT("  Thing"))));
		ASSERT_THAT(IsTrue(Show(FName("Other"), FName("Shared")).Contains(TEXT("Shared (Other)"))));
		ASSERT_THAT(IsTrue(Show(FName("Only")).Contains(TEXT("Only (Thing)"))));
		ASSERT_THAT(IsTrue(Show(FName("Other"), FName("Only")).Contains(TEXT("No record \"Only\" of type Other"))));
	}

	TEST_METHOD(Load_RecordRemembersItsRootAndFile)
	{
		F.Registry.AddSource(PluginRoot, TEXT("Things/Y.jsonc"), TEXT("{}"), TEXT("plugin/Y.jsonc"));
		ASSERT_THAT(IsTrue(F.Build()));
		const FLithosRecord* Record = F.Registry.FindRecord(ThingType, TEXT("Y"));
		ASSERT_THAT(IsTrue(Record != nullptr));
		ASSERT_THAT(AreEqual(PluginRoot, Record->Root));
		ASSERT_THAT(AreEqual(FString(TEXT("plugin/Y.jsonc")), Record->SourceFile));
		ASSERT_THAT(AreEqual(ThingType, Record->TypeName));
	}

	TEST_METHOD(Extends_ChildOverridesAndInheritsInnerFields)
	{
		F.Add(TEXT("Things/Base.jsonc"), TEXT(R"({ "Abstract": true, "Count": 1, "Speed": 4, "Inner": { "A": 2, "Keys": [1, 2, 3] } })"));
		F.Add(TEXT("Things/Child.jsonc"), TEXT(R"({ "Extends": "Base", "Speed": 8, "Inner": { "Keys": [7] } })"));
		ASSERT_THAT(IsTrue(F.Build()));
		const FLithosTestDef* Child = F.Find(TEXT("Child"));
		ASSERT_THAT(IsTrue(Child != nullptr));
		ASSERT_THAT(AreEqual(1, Child->Count));
		ASSERT_THAT(IsNear(8.f, Child->Speed, 0.0001f));
		ASSERT_THAT(IsNear(2.f, Child->Inner.A, 0.0001f));
		ASSERT_THAT(AreEqual(1, Child->Inner.Keys.Num()));
	}

	TEST_METHOD(Extends_ThreeLevelChain)
	{
		F.Add(TEXT("Things/A.jsonc"), TEXT(R"({ "Abstract": true, "Count": 1, "Speed": 1 })"));
		F.Add(TEXT("Things/B.jsonc"), TEXT(R"({ "Abstract": true, "Extends": "A", "Speed": 2 })"));
		F.Add(TEXT("Things/C.jsonc"), TEXT(R"({ "Extends": "B", "Label": "c" })"));
		ASSERT_THAT(IsTrue(F.Build()));
		const FLithosTestDef* C = F.Find(TEXT("C"));
		ASSERT_THAT(AreEqual(1, C->Count));
		ASSERT_THAT(IsNear(2.f, C->Speed, 0.0001f));
		ASSERT_THAT(AreEqual(FString(TEXT("c")), C->Label));
	}

	TEST_METHOD(Extends_ParentCanBeConcrete)
	{
		F.Add(TEXT("Things/P.jsonc"), TEXT(R"({ "Count": 1 })"));
		F.Add(TEXT("Things/Q.jsonc"), TEXT(R"({ "Extends": "P", "Speed": 3 })"));
		ASSERT_THAT(IsTrue(F.Build()));
		ASSERT_THAT(IsTrue(F.Find(TEXT("P")) != nullptr));
		ASSERT_THAT(AreEqual(1, F.Find(TEXT("Q"))->Count));
	}

	TEST_METHOD(Extends_ArraysReplaceInsteadOfMerging)
	{
		F.Add(TEXT("Things/Base.jsonc"), TEXT(R"({ "Abstract": true, "List": [ { "A": 1 }, { "A": 2 } ] })"));
		F.Add(TEXT("Things/Child.jsonc"), TEXT(R"({ "Extends": "Base", "List": [ { "A": 9 } ] })"));
		ASSERT_THAT(IsTrue(F.Build()));
		ASSERT_THAT(AreEqual(1, F.Find(TEXT("Child"))->List.Num()));
	}

	TEST_METHOD(Abstract_HasNoDefinitionButIsARecord)
	{
		F.Add(TEXT("Things/Base.jsonc"), TEXT(R"({ "Abstract": true, "Count": 1 })"));
		ASSERT_THAT(IsTrue(F.Build()));
		ASSERT_THAT(IsNull(F.Find(TEXT("Base"))));
		ASSERT_THAT(IsTrue(F.Registry.FindRecord(ThingType, TEXT("Base")) != nullptr));
		ASSERT_THAT(IsTrue(F.Registry.FindRecord(ThingType, TEXT("Base"))->bAbstract));
		ASSERT_THAT(AreEqual(0, F.Registry.GetIDs(ThingType).Num()));
	}

	TEST_METHOD(Abstract_IsNotInherited)
	{
		F.Add(TEXT("Things/Base.jsonc"), TEXT(R"({ "Abstract": true })"));
		F.Add(TEXT("Things/Child.jsonc"), TEXT(R"({ "Extends": "Base" })"));
		ASSERT_THAT(IsTrue(F.Build()));
		ASSERT_THAT(IsTrue(F.Find(TEXT("Child")) != nullptr));
	}

	TEST_METHOD(Extends_MissingParent_FailsAtTheExtendsLine)
	{
		F.Add(TEXT("Things/Child.jsonc"), TEXT("{\n\"Count\": 1,\n\"Extends\": \"Ghost\"\n}"));
		ASSERT_THAT(IsFalse(F.Build()));
		ASSERT_THAT(AreEqual(1, F.Registry.GetErrors().Num()));
		ASSERT_THAT(AreEqual(3, F.Registry.GetErrors()[0].Line));
		ASSERT_THAT(IsTrue(F.Registry.GetErrors()[0].Message.Contains(TEXT("Ghost"))));
		ASSERT_THAT(IsNull(F.Find(TEXT("Child"))));
	}

	TEST_METHOD(Extends_Cycle_IsReportedOnceAndBuildsNothing)
	{
		F.Add(TEXT("Things/A.jsonc"), TEXT(R"({ "Extends": "B" })"));
		F.Add(TEXT("Things/B.jsonc"), TEXT(R"({ "Extends": "A" })"));
		F.Add(TEXT("Things/C.jsonc"), TEXT(R"({ "Extends": "C" })"));
		F.Add(TEXT("Things/Fine.jsonc"), TEXT("{}"));
		ASSERT_THAT(IsFalse(F.Build()));
		ASSERT_THAT(AreEqual(2, F.Registry.GetErrors().Num()));
		ASSERT_THAT(IsTrue(F.ErrorWith(TEXT("Extends cycle: A -> B -> A")) != INDEX_NONE));
		ASSERT_THAT(IsTrue(F.ErrorWith(TEXT("Extends cycle: C -> C")) != INDEX_NONE));
		ASSERT_THAT(AreEqual(1, F.Registry.NumDefinitions()));
	}

	TEST_METHOD(Extends_NamesARecordOfTheSameType_NotOneOfAnotherTypeWithThatName)
	{
		FLithosTypeDesc Other;
		Other.TypeName = TEXT("Other");
		Other.Struct = FLithosTestOtherDef::StaticStruct();
		Other.Folder = TEXT("Others");
		FString Error;
		ASSERT_THAT(IsTrue(F.Registry.RegisterType(Other, Error)));
		F.Add(TEXT("Others/O.jsonc"), TEXT(R"({ "Value": 1 })"));
		F.Add(TEXT("Things/T.jsonc"), TEXT(R"({ "Extends": "O" })"));
		// A Thing named O exists too: T extends that one, not the Other.
		F.Add(TEXT("Things/O.jsonc"), TEXT(R"({ "Count": 8 })"));
		F.Add(TEXT("Things/U.jsonc"), TEXT(R"({ "Extends": "Elsewhere" })"));
		F.Add(TEXT("Others/Elsewhere.jsonc"), TEXT(R"({ "Value": 2 })"));
		ASSERT_THAT(IsFalse(F.Build()));
		ASSERT_THAT(AreEqual(1, F.Registry.GetErrors().Num()));
		ASSERT_THAT(IsTrue(F.ErrorWith(TEXT("Extends \"Elsewhere\", which does not exist in type Thing (there is a Other of that name")) != INDEX_NONE));
		ASSERT_THAT(AreEqual(8, F.Find(TEXT("T"))->Count));
		ASSERT_THAT(IsTrue(F.Registry.FindDefinition<FLithosTestOtherDef>(TEXT("O")) != nullptr));
	}

	TEST_METHOD(Extends_BadHeaderValues_Fail)
	{
		F.Add(TEXT("Things/A.jsonc"), TEXT(R"({ "Extends": 5 })"));
		F.Add(TEXT("Things/B.jsonc"), TEXT(R"({ "Abstract": "yes" })"));
		ASSERT_THAT(IsFalse(F.Build()));
		ASSERT_THAT(AreEqual(2, F.Registry.GetErrors().Num()));
	}

	TEST_METHOD(Extends_ChildFailingToConvert_DoesNotHideSiblings)
	{
		F.Add(TEXT("Things/Base.jsonc"), TEXT(R"({ "Abstract": true, "Count": 1 })"));
		F.Add(TEXT("Things/Good.jsonc"), TEXT(R"({ "Extends": "Base" })"));
		F.Add(TEXT("Things/Bad.jsonc"), TEXT(R"({ "Extends": "Base", "Nope": 1 })"));
		ASSERT_THAT(IsFalse(F.Build()));
		ASSERT_THAT(IsTrue(F.Find(TEXT("Good")) != nullptr));
		ASSERT_THAT(IsNull(F.Find(TEXT("Bad"))));
	}

	TEST_METHOD(Extends_ErrorInInheritedValue_PointsAtTheFileThatWroteIt)
	{
		F.Registry.AddSource(GameRoot, TEXT("Things/Base.jsonc"), TEXT("{\n\"Abstract\": true,\n\"Speed\": \"oops\"\n}"), TEXT("base.jsonc"));
		F.Registry.AddSource(GameRoot, TEXT("Things/Child.jsonc"), TEXT(R"({ "Extends": "Base" })"), TEXT("child.jsonc"));
		ASSERT_THAT(IsFalse(F.Build()));
		ASSERT_THAT(AreEqual(1, F.Registry.GetErrors().Num()));
		ASSERT_THAT(AreEqual(FString(TEXT("base.jsonc")), F.Registry.GetErrors()[0].File));
		ASSERT_THAT(AreEqual(3, F.Registry.GetErrors()[0].Line));
		ASSERT_THAT(AreEqual(FString(TEXT("Child")), F.Registry.GetErrors()[0].Record));
	}

	TEST_METHOD(Merged_KeepsEachValuesSourcePosition)
	{
		F.Registry.AddSource(GameRoot, TEXT("Things/Base.jsonc"), TEXT("{\n\"Abstract\": true,\n\"Count\": 1\n}"), TEXT("base.jsonc"));
		F.Registry.AddSource(GameRoot, TEXT("Things/Child.jsonc"), TEXT("{\n\"Extends\": \"Base\",\n\n\"Speed\": 2\n}"), TEXT("child.jsonc"));
		ASSERT_THAT(IsTrue(F.Build()));
		const FRockJsonNode& Merged = F.Registry.FindRecord(ThingType, TEXT("Child"))->Merged;
		ASSERT_THAT(AreEqual(FName(TEXT("base.jsonc")), Merged.FindField(TEXT("Count"))->File));
		ASSERT_THAT(AreEqual(3, Merged.FindField(TEXT("Count"))->Line));
		ASSERT_THAT(AreEqual(FName(TEXT("child.jsonc")), Merged.FindField(TEXT("Speed"))->File));
		ASSERT_THAT(AreEqual(4, Merged.FindField(TEXT("Speed"))->Line));
		ASSERT_THAT(IsNull(Merged.FindField(TEXT("Extends"))));
		ASSERT_THAT(IsNull(Merged.FindField(TEXT("Abstract"))));
	}

	TEST_METHOD(Schema_Key_IsIgnored)
	{
		F.Add(TEXT("Things/A.jsonc"), TEXT(R"({ "$schema": "../Schema/json", "Count": 2 })"));
		ASSERT_THAT(IsTrue(F.Build()));
		ASSERT_THAT(AreEqual(2, F.Find(TEXT("A"))->Count));
	}

	TEST_METHOD(Bake_FillsRuntimeFields)
	{
		FLithosTestFixture Local;
		FLithosTypeDesc Desc;
		Desc.TypeName = TEXT("Baked");
		Desc.Struct = FLithosTestDef::StaticStruct();
		Desc.Folder = TEXT("Baked");
		Desc.Bake = [](const FLithosRegistry&, const FLithosRecord&, void* Definition, FLithosBakeErrors&)
		{
			FLithosTestDef* Def = static_cast<FLithosTestDef*>(Definition);
			Def->BakedDouble = Def->Count * 2;
		};
		FString Error;
		ASSERT_THAT(IsTrue(Local.Registry.RegisterType(Desc, Error)));
		Local.Registry.AddSource(GameRoot, TEXT("Baked/A.jsonc"), TEXT(R"({ "Count": 21 })"));
		ASSERT_THAT(IsTrue(Local.Registry.Build()));
		ASSERT_THAT(AreEqual(42, Local.Registry.FindDefinition<FLithosTestDef>(TEXT("A"))->BakedDouble));
	}

	TEST_METHOD(Bake_Errors_RemoveTheDefinitionAndNameTheRecord)
	{
		FLithosTestFixture Local;
		FLithosTypeDesc Desc;
		Desc.TypeName = TEXT("Checked");
		Desc.Struct = FLithosTestDef::StaticStruct();
		Desc.Folder = TEXT("Checked");
		Desc.Bake = [](const FLithosRegistry&, const FLithosRecord&, void* Definition, FLithosBakeErrors& Errors)
		{
			if (static_cast<FLithosTestDef*>(Definition)->Count < 0)
			{
				Errors.Add(TEXT("Count must not be negative"));
			}
		};
		FString Error;
		ASSERT_THAT(IsTrue(Local.Registry.RegisterType(Desc, Error)));
		Local.Registry.AddSource(GameRoot, TEXT("Checked/Ok.jsonc"), TEXT(R"({ "Count": 1 })"));
		Local.Registry.AddSource(GameRoot, TEXT("Checked/Bad.jsonc"), TEXT(R"({ "Count": -1 })"), TEXT("bad.jsonc"));
		ASSERT_THAT(IsFalse(Local.Registry.Build()));
		ASSERT_THAT(AreEqual(1, Local.Registry.GetErrors().Num()));
		ASSERT_THAT(AreEqual(FString(TEXT("bad.jsonc")), Local.Registry.GetErrors()[0].File));
		ASSERT_THAT(AreEqual(FString(TEXT("Bad")), Local.Registry.GetErrors()[0].Record));
		ASSERT_THAT(IsNull(Local.Registry.FindDefinition<FLithosTestDef>(TEXT("Bad"))));
		ASSERT_THAT(IsTrue(Local.Registry.FindDefinition<FLithosTestDef>(TEXT("Ok")) != nullptr));
	}

	TEST_METHOD(Bake_CanReadOtherRecords)
	{
		FLithosTestFixture Local;
		FLithosTypeDesc Desc;
		Desc.TypeName = TEXT("Linked");
		Desc.Struct = FLithosTestDef::StaticStruct();
		Desc.Folder = TEXT("Linked");
		Desc.Bake = [](const FLithosRegistry& Registry, const FLithosRecord&, void* Definition, FLithosBakeErrors& Errors)
		{
			const FName Target(*static_cast<FLithosTestDef*>(Definition)->Label);
			if (!Registry.FindRecord(FName("Linked"), Target))
			{
				Errors.Add(FString::Printf(TEXT("no record %s"), *Target.ToString()));
			}
		};
		FString Error;
		ASSERT_THAT(IsTrue(Local.Registry.RegisterType(Desc, Error)));
		Local.Registry.AddSource(GameRoot, TEXT("Linked/A.jsonc"), TEXT(R"({ "Label": "B" })"));
		Local.Registry.AddSource(GameRoot, TEXT("Linked/B.jsonc"), TEXT(R"({ "Label": "A" })"));
		Local.Registry.AddSource(GameRoot, TEXT("Linked/C.jsonc"), TEXT(R"({ "Label": "Missing" })"));
		ASSERT_THAT(IsFalse(Local.Registry.Build()));
		ASSERT_THAT(AreEqual(1, Local.Registry.GetErrors().Num()));
		ASSERT_THAT(AreEqual(2, Local.Registry.NumDefinitions()));
	}

	TEST_METHOD(RegisterType_ObjectClassAndSoftReferences_AreRefused)
	{
		FLithosTypeDesc Desc;
		Desc.TypeName = TEXT("Bad");
		Desc.Folder = TEXT("Bads");
		FString Error;

		Desc.Struct = FLithosTestObjectDef::StaticStruct();
		ASSERT_THAT(IsFalse(F.Registry.RegisterType(Desc, Error)));
		ASSERT_THAT(IsTrue(Error.Contains(TEXT("LithosTestObjectDef.Object"))));

		Desc.Struct = FLithosTestSoftDef::StaticStruct();
		ASSERT_THAT(IsFalse(F.Registry.RegisterType(Desc, Error)));
		ASSERT_THAT(IsTrue(Error.Contains(TEXT("Assets"))));

		Desc.Struct = FLithosTestClassDef::StaticStruct();
		ASSERT_THAT(IsFalse(F.Registry.RegisterType(Desc, Error)));
		ASSERT_THAT(IsTrue(Error.Contains(TEXT("Class"))));
		ASSERT_THAT(IsFalse(F.Registry.IsTypeRegistered(TEXT("Bad"))));
	}

	TEST_METHOD(RegisterType_DuplicateNameOrFolder_IsRefused)
	{
		FLithosTypeDesc Desc;
		Desc.TypeName = ThingType;
		Desc.Struct = FLithosTestOtherDef::StaticStruct();
		Desc.Folder = TEXT("Elsewhere");
		FString Error;
		ASSERT_THAT(IsFalse(F.Registry.RegisterType(Desc, Error)));
		Desc.TypeName = TEXT("Second");
		Desc.Folder = TEXT("things");
		ASSERT_THAT(IsFalse(F.Registry.RegisterType(Desc, Error)));
		ASSERT_THAT(IsTrue(Error.Contains(TEXT("already belongs"))));
	}

	TEST_METHOD(FindDefinition_AsTheWrongStruct_ReturnsNull)
	{
		F.Add(TEXT("Things/A.jsonc"), TEXT("{}"));
		ASSERT_THAT(IsTrue(F.Build()));
		ASSERT_THAT(IsNull(F.Registry.FindDefinition<FLithosTestOtherDef>(TEXT("A"))));
		ASSERT_THAT(IsNull(F.Registry.FindDefinition<FLithosTestDef>(TEXT("Unknown"))));
	}

	TEST_METHOD(Build_Twice_ReplacesTheResults)
	{
		F.Add(TEXT("Things/A.jsonc"), TEXT(R"({ "Count": 1 })"));
		ASSERT_THAT(IsTrue(F.Build()));
		ASSERT_THAT(IsTrue(F.Build()));
		ASSERT_THAT(AreEqual(1, F.Registry.NumDefinitions()));
		F.Registry.Clear();
		ASSERT_THAT(AreEqual(0, F.Registry.NumDefinitions()));
		ASSERT_THAT(IsTrue(F.Build()));
		ASSERT_THAT(AreEqual(0, F.Registry.NumDefinitions()));
	}

	TEST_METHOD(GetIDs_AreSorted)
	{
		F.Add(TEXT("Things/B.jsonc"), TEXT("{}"));
		F.Add(TEXT("Things/A.jsonc"), TEXT("{}"));
		F.Add(TEXT("Things/C/Z.jsonc"), TEXT("{}"));
		ASSERT_THAT(IsTrue(F.Build()));
		const TArray<FName> IDs = F.Registry.GetIDs(ThingType);
		ASSERT_THAT(AreEqual(3, IDs.Num()));
		ASSERT_THAT(AreEqual(FName(TEXT("A")), IDs[0]));
		ASSERT_THAT(AreEqual(FName(TEXT("B")), IDs[1]));
		ASSERT_THAT(AreEqual(FName(TEXT("Z")), IDs[2]));
	}

	TEST_METHOD(Disk_RootDirectory_LoadsRecordsWithTheirPaths)
	{
		const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Automation/LithosTest") / FGuid::NewGuid().ToString());
		FFileHelper::SaveStringToFile(TEXT("{\n  \"Count\": 6\n}"), *(Dir / TEXT("Things/Arrow/Broadhead.jsonc")));
		FFileHelper::SaveStringToFile(TEXT("{ \"Extends\": \"Broadhead\", \"Speed\": 9 }"), *(Dir / TEXT("Things/Arrow/Bodkin.jsonc")));
		FFileHelper::SaveStringToFile(TEXT("not json"), *(Dir / TEXT("Other/Ignored.jsonc")));
		ASSERT_THAT(AreEqual(2, F.Registry.AddRootDirectory(TEXT("Disk"), 5, Dir)));
		ASSERT_THAT(IsTrue(F.Build()));
		ASSERT_THAT(AreEqual(6, F.Find(TEXT("Bodkin")) ? F.Find(TEXT("Bodkin"))->Count : -1));
		ASSERT_THAT(IsTrue(F.Registry.FindRecord(ThingType, TEXT("Broadhead"))->SourceFile.EndsWith(TEXT("Things/Arrow/Broadhead.jsonc"))));

		// A file edited on disk shows up after Rebuild().
		FFileHelper::SaveStringToFile(TEXT("{ \"Count\": 7 }"), *(Dir / TEXT("Things/Arrow/Broadhead.jsonc")));
		F.Registry.Rebuild();
		ASSERT_THAT(IsFalse(F.Registry.HasErrors()));
		ASSERT_THAT(AreEqual(7, F.Find(TEXT("Bodkin")) ? F.Find(TEXT("Bodkin"))->Count : -1));
		IFileManager::Get().DeleteDirectory(*Dir, false, true);
	}

	/** Adds a parent and Count children of it, each with its own file. */
	void AddBulk(int32 Count)
	{
		F.Add(TEXT("Things/Bulk/Parent.jsonc"), TEXT(R"({ "Abstract": true, "Speed": 3 })"));
		for (int32 Index = 0; Index < Count; ++Index)
		{
			F.Add(*FString::Printf(TEXT("Things/Bulk/R%d.jsonc"), Index), *FString::Printf(TEXT(R"({ "Extends": "Parent", "Count": %d })"), Index));
		}
	}

	TEST_METHOD(LoadReport_LargeSourceSet_CountsFilesRecordsAndStages)
	{
		F.Registry.SetLoadWarnMs(0.f);
		AddBulk(5000);
		ASSERT_THAT(IsTrue(F.Build()));
		const FLithosLoadReport& Report = F.Registry.GetLoadReport();
		ASSERT_THAT(AreEqual(5001, Report.RecordFiles));
		ASSERT_THAT(AreEqual(0, Report.TextFiles));
		ASSERT_THAT(AreEqual(5001, Report.Records));
		ASSERT_THAT(AreEqual(5000, Report.Definitions));
		ASSERT_THAT(AreEqual(0, Report.Errors));
		ASSERT_THAT(IsTrue(Report.Bytes > 5000 * 20));
		ASSERT_THAT(IsTrue(Report.ParseMs > 0.0 && Report.MergeMs > 0.0 && Report.BuildMs > 0.0));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Report.TotalMs, Report.ScanMs + Report.ParseMs + Report.MergeMs + Report.BuildMs, 0.001)));
		ASSERT_THAT(AreEqual(5, Report.Slowest.Num()));
		for (int32 Index = 1; Index < Report.Slowest.Num(); ++Index)
		{
			ASSERT_THAT(IsTrue(Report.Slowest[Index - 1].Value >= Report.Slowest[Index].Value));
		}
		ASSERT_THAT(IsTrue(Report.Summary().StartsWith(TEXT("Loaded 5001 records (5000 built, 0 errors)"))));
	}

	TEST_METHOD(LoadReport_OverBudget_LogsOneWarning)
	{
		F.Registry.SetLoadWarnMs(0.001f);
		AddBulk(5000);
		TestRunner->AddExpectedMessagePlain(TEXT("Lithos load is over the"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
		ASSERT_THAT(IsTrue(F.Build()));
	}

	TEST_METHOD(LoadReport_UnderBudget_LogsNoWarning)
	{
		// A warning here would fail the test (warnings are errors), so building is the assertion.
		F.Registry.SetLoadWarnMs(1.0e6f);
		AddBulk(200);
		ASSERT_THAT(IsTrue(F.Build()));
		ASSERT_THAT(IsTrue(F.Registry.GetLoadReport().TotalMs < 1.0e6));
	}

	TEST_METHOD(LoadReport_ZeroBudget_TurnsTheWarningOff)
	{
		F.Registry.SetLoadWarnMs(0.f);
		AddBulk(50);
		ASSERT_THAT(IsTrue(F.Build()));
	}

	TEST_METHOD(LoadReport_DiskRebuild_CountsTheReadStage)
	{
		F.Registry.SetLoadWarnMs(0.f);
		const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Automation/LithosTest") / FGuid::NewGuid().ToString());
		FFileHelper::SaveStringToFile(TEXT("{ \"Count\": 6 }"), *(Dir / TEXT("Things/A.jsonc")));
		FFileHelper::SaveStringToFile(TEXT("{ \"Count\": 7 }"), *(Dir / TEXT("Things/B.jsonc")));
		F.Registry.AddRootDirectory(TEXT("Disk"), 5, Dir);
		F.Registry.Rebuild();
		const FLithosLoadReport& Report = F.Registry.GetLoadReport();
		ASSERT_THAT(AreEqual(2, Report.RecordFiles));
		ASSERT_THAT(IsTrue(Report.ScanMs > 0.0));
		// Strings added without a read have no read stage.
		F.Registry.Clear();
		F.Add(TEXT("Things/C.jsonc"), TEXT("{}"));
		F.Build();
		ASSERT_THAT(IsTrue(F.Registry.GetLoadReport().ScanMs == 0.0));
		IFileManager::Get().DeleteDirectory(*Dir, false, true);
	}
};

#endif // WITH_DEV_AUTOMATION_TESTS
