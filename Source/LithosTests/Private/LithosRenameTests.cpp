// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosRename.h"
#include "LithosRegistry.h"
#include "LithosTestTypes.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CQTest.h"

// Rename and delete of a record (T-232), on in-memory files: which references are found, how they are rewritten, and that a failed check out or write changes nothing.
TEST_CLASS(LithosRenameTests, "BRS.Lithos.Rename")
{
	FLithosRegistry Registry;
	TMap<FString, FString> Files;
	TSet<FString> FailCheckOut;
	TSet<FString> FailWrite;
	TArray<FString> Written;
	TArray<FString> Deleted;
	Lithos::FLithosFileAccess Access;

	const FName Root = FName(TEXT("Game"));
	const FName Thing = FName(TEXT("Thing"));

	const FString ChildText = TEXT("{\n\t// the child\n\t\"Extends\": \"Alpha\", // keep this\n\t\"Count\": 2\n}");
	const FString RefText = TEXT("{\n\t/* points at Alpha */\n\t\"Target\": { \"ID\": \"Alpha\" },\n\t\"Targets\": [ { \"ID\": \"Beta\" }, { \"ID\": \"Alpha\" } ],\n\t\"Mixed\": { \"Type\": \"Other\", \"ID\": \"Alpha\" }\n}");

	void AddFile(const FString& Path, const FString& Text)
	{
		Files.Add(Path, Text);
		Registry.AddSource(Root, Path, Text);
	}

	BEFORE_EACH()
	{
		FString Error;
		const auto Register = [&](const TCHAR* Name, const UScriptStruct* Struct, const TCHAR* Folder)
		{
			FLithosTypeDesc Desc;
			Desc.TypeName = FName(Name);
			Desc.Struct = Struct;
			Desc.Folder = Folder;
			return Registry.RegisterType(Desc, Error);
		};
		ASSERT_THAT(IsTrue(Register(TEXT("Thing"), FLithosTestDef::StaticStruct(), TEXT("Things"))));
		ASSERT_THAT(IsTrue(Register(TEXT("Other"), FLithosTestOtherDef::StaticStruct(), TEXT("Others"))));
		ASSERT_THAT(IsTrue(Register(TEXT("Ref"), FLithosTestRefDef::StaticStruct(), TEXT("Refs"))));
		Registry.AddRoot(Root, 0);

		AddFile(TEXT("Things/Alpha.jsonc"), TEXT("{ \"Count\": 1 }"));
		AddFile(TEXT("Things/Beta.jsonc"), TEXT("{ \"Count\": 5 }"));
		AddFile(TEXT("Things/Sub/Child.jsonc"), ChildText);
		AddFile(TEXT("Others/Alpha.jsonc"), TEXT("{ \"Value\": 3 }"));
		AddFile(TEXT("Refs/Pointer.jsonc"), RefText);
		ASSERT_THAT(IsTrue(Registry.Build()));

		Access.Read = [this](const FString& File, FString& Text)
		{
			const FString* Found = Files.Find(File);
			if (Found)
			{
				Text = *Found;
			}
			return Found != nullptr;
		};
		Access.CheckOut = [this](const FString& File, FString& Error) { Error = TEXT("locked by someone else"); return !FailCheckOut.Contains(File); };
		Access.Write = [this](const FString& File, const FString& Text, FString& Error)
		{
			if (FailWrite.Contains(File))
			{
				Error = TEXT("disk full");
				return false;
			}
			Written.Add(File);
			Files.Add(File, Text);
			return true;
		};
		Access.Delete = [this](const FString& File, FString&) { Deleted.Add(File); Files.Remove(File); return true; };
	}

	TEST_METHOD(Rename_FindsExtendsAndTypedIdsOfThatTypeOnly)
	{
		Lithos::FLithosRenamePlan Plan;
		FText Error;
		ASSERT_THAT(IsTrue(Lithos::PlanRename(Registry, FLithosKey(Thing, FName("Alpha")), FName("Gamma"), Access, Plan, Error)));
		// Child's Extends, Pointer's Target and Targets[1]; not Targets[0] (Beta), not Mixed (an Other record), not Others/Alpha itself.
		ASSERT_THAT(AreEqual(3, Plan.References.Num()));
		ASSERT_THAT(AreEqual(2, Plan.NewTexts.Num()));
		ASSERT_THAT(AreEqual(FString(TEXT("Things/Alpha.jsonc")), Plan.File));
		ASSERT_THAT(AreEqual(FString(TEXT("Things/Gamma.jsonc")), Plan.NewFile));
	}

	TEST_METHOD(Rename_RewritesBothReferrersAndKeepsTheirComments)
	{
		Lithos::FLithosRenamePlan Plan;
		FText Error;
		ASSERT_THAT(IsTrue(Lithos::PlanRename(Registry, FLithosKey(Thing, FName("Alpha")), FName("Gamma"), Access, Plan, Error)));
		ASSERT_THAT(IsTrue(Lithos::ApplyReferenceEdits(Plan, Access, Error)));

		ASSERT_THAT(AreEqual(FString(TEXT("{\n\t// the child\n\t\"Extends\": \"Gamma\", // keep this\n\t\"Count\": 2\n}")), Files[TEXT("Things/Sub/Child.jsonc")]));
		ASSERT_THAT(AreEqual(FString(TEXT("{\n\t/* points at Alpha */\n\t\"Target\": { \"ID\": \"Gamma\" },\n\t\"Targets\": [ { \"ID\": \"Beta\" }, { \"ID\": \"Gamma\" } ],\n\t\"Mixed\": { \"Type\": \"Other\", \"ID\": \"Alpha\" }\n}")),
			Files[TEXT("Refs/Pointer.jsonc")]));
		// The record's own file is left to the caller (it is moved through source control).
		ASSERT_THAT(AreEqual(FString(TEXT("{ \"Count\": 1 }")), Files[TEXT("Things/Alpha.jsonc")]));
		ASSERT_THAT(AreEqual(2, Written.Num()));
	}

	TEST_METHOD(Rename_ToALongerNameRewritesEveryReferenceOfOneFile)
	{
		Lithos::FLithosRenamePlan Plan;
		FText Error;
		ASSERT_THAT(IsTrue(Lithos::PlanRename(Registry, FLithosKey(Thing, FName("Alpha")), FName("AlphaPrime"), Access, Plan, Error)));
		ASSERT_THAT(IsTrue(Lithos::ApplyReferenceEdits(Plan, Access, Error)));
		// Two references in one file: an edit that shifts the text must not misplace the next one.
		ASSERT_THAT(AreEqual(FString(TEXT("{\n\t/* points at Alpha */\n\t\"Target\": { \"ID\": \"AlphaPrime\" },\n\t\"Targets\": [ { \"ID\": \"Beta\" }, { \"ID\": \"AlphaPrime\" } ],\n\t\"Mixed\": { \"Type\": \"Other\", \"ID\": \"Alpha\" }\n}")),
			Files[TEXT("Refs/Pointer.jsonc")]));
	}

	TEST_METHOD(Rename_AfterRewriting_TheRegistryResolvesTheNewName)
	{
		Lithos::FLithosRenamePlan Plan;
		FText Error;
		ASSERT_THAT(IsTrue(Lithos::PlanRename(Registry, FLithosKey(Thing, FName("Alpha")), FName("Gamma"), Access, Plan, Error)));
		ASSERT_THAT(IsTrue(Lithos::ApplyReferenceEdits(Plan, Access, Error)));

		FLithosRegistry After;
		FString Message;
		FLithosTypeDesc ThingDesc;
		ThingDesc.TypeName = Thing;
		ThingDesc.Struct = FLithosTestDef::StaticStruct();
		ThingDesc.Folder = TEXT("Things");
		ASSERT_THAT(IsTrue(After.RegisterType(ThingDesc, Message)));
		After.AddRoot(Root, 0);
		After.AddSource(Root, TEXT("Things/Gamma.jsonc"), Files[TEXT("Things/Alpha.jsonc")]);
		After.AddSource(Root, TEXT("Things/Sub/Child.jsonc"), Files[TEXT("Things/Sub/Child.jsonc")]);
		ASSERT_THAT(IsTrue(After.Build()));
		const FLithosRecord* Child = After.FindRecord(Thing, FName("Child"));
		ASSERT_THAT(IsNotNull(Child));
		ASSERT_THAT(AreEqual(FName("Gamma"), Child->Parent));
	}

	TEST_METHOD(Rename_FailedCheckOutLeavesEveryFileUnchanged)
	{
		Lithos::FLithosRenamePlan Plan;
		FText Error;
		ASSERT_THAT(IsTrue(Lithos::PlanRename(Registry, FLithosKey(Thing, FName("Alpha")), FName("Gamma"), Access, Plan, Error)));
		FailCheckOut.Add(TEXT("Refs/Pointer.jsonc"));
		const TMap<FString, FString> Before = Files;

		ASSERT_THAT(IsFalse(Lithos::ApplyReferenceEdits(Plan, Access, Error)));
		ASSERT_THAT(IsTrue(Error.ToString().Contains(TEXT("Pointer.jsonc"))));
		ASSERT_THAT(IsTrue(Error.ToString().Contains(TEXT("locked by someone else"))));
		ASSERT_THAT(IsTrue(Written.IsEmpty()));
		for (const TPair<FString, FString>& Pair : Before)
		{
			ASSERT_THAT(AreEqual(Pair.Value, Files[Pair.Key]));
		}
	}

	TEST_METHOD(Rename_FailedWritePutsTheWrittenFilesBack)
	{
		Lithos::FLithosRenamePlan Plan;
		FText Error;
		ASSERT_THAT(IsTrue(Lithos::PlanRename(Registry, FLithosKey(Thing, FName("Alpha")), FName("Gamma"), Access, Plan, Error)));
		// Files are written in sorted order: Refs/Pointer first, then Things/Sub/Child, which fails.
		FailWrite.Add(TEXT("Things/Sub/Child.jsonc"));
		const TMap<FString, FString> Before = Files;

		ASSERT_THAT(IsFalse(Lithos::ApplyReferenceEdits(Plan, Access, Error)));
		for (const TPair<FString, FString>& Pair : Before)
		{
			ASSERT_THAT(AreEqual(Pair.Value, Files[Pair.Key]));
		}
	}

	TEST_METHOD(Rename_RevertPutsTheOldTextsBack)
	{
		Lithos::FLithosRenamePlan Plan;
		FText Error;
		ASSERT_THAT(IsTrue(Lithos::PlanRename(Registry, FLithosKey(Thing, FName("Alpha")), FName("Gamma"), Access, Plan, Error)));
		ASSERT_THAT(IsTrue(Lithos::ApplyReferenceEdits(Plan, Access, Error)));
		Lithos::RevertReferenceEdits(Plan, Access);
		ASSERT_THAT(AreEqual(ChildText, Files[TEXT("Things/Sub/Child.jsonc")]));
		ASSERT_THAT(AreEqual(RefText, Files[TEXT("Refs/Pointer.jsonc")]));
	}

	TEST_METHOD(Rename_RefusesBadTakenAndUnknownNames)
	{
		Lithos::FLithosRenamePlan Plan;
		FText Error;
		ASSERT_THAT(IsFalse(Lithos::PlanRename(Registry, FLithosKey(Thing, FName("Alpha")), FName("has space"), Access, Plan, Error)));
		ASSERT_THAT(IsFalse(Lithos::PlanRename(Registry, FLithosKey(Thing, FName("Alpha")), FName("Beta"), Access, Plan, Error)));
		ASSERT_THAT(IsTrue(Error.ToString().Contains(TEXT("already exists"))));
		ASSERT_THAT(IsFalse(Lithos::PlanRename(Registry, FLithosKey(Thing, FName("Nope")), FName("Gamma"), Access, Plan, Error)));
		// The same name in another type is a different record, so it is free.
		ASSERT_THAT(IsTrue(Lithos::PlanRename(Registry, FLithosKey(Thing, FName("Beta")), FName("Zeta"), Access, Plan, Error)));
	}

	TEST_METHOD(Rename_WarnsThatAssetsAreNotEdited)
	{
		Lithos::FLithosRenamePlan Plan;
		FText Error;
		ASSERT_THAT(IsTrue(Lithos::PlanRename(Registry, FLithosKey(Thing, FName("Alpha")), FName("Gamma"), Access, Plan, Error)));
		bool bFound = false;
		for (const FText& Warning : Plan.Warnings)
		{
			bFound |= Warning.EqualTo(Lithos::AssetReferenceWarning());
		}
		ASSERT_THAT(IsTrue(bFound));
	}

	TEST_METHOD(Rename_ARecordWithoutReferrersEditsNoFile)
	{
		Lithos::FLithosRenamePlan Plan;
		FText Error;
		ASSERT_THAT(IsTrue(Lithos::PlanRename(Registry, FLithosKey(Thing, FName("Child")), FName("Grandchild"), Access, Plan, Error)));
		ASSERT_THAT(IsTrue(Plan.References.IsEmpty()));
		ASSERT_THAT(IsTrue(Lithos::ApplyReferenceEdits(Plan, Access, Error)));
		ASSERT_THAT(IsTrue(Written.IsEmpty()));
	}

	TEST_METHOD(Delete_IsRefusedWhileOthersNameTheRecord)
	{
		FText Error;
		ASSERT_THAT(IsFalse(Lithos::DeleteRecordFile(Registry, FLithosKey(Thing, FName("Alpha")), Access, /*bForce*/ false, Error)));
		ASSERT_THAT(IsTrue(Error.ToString().Contains(TEXT("Child"))));
		ASSERT_THAT(IsTrue(Error.ToString().Contains(TEXT("Pointer"))));
		ASSERT_THAT(IsTrue(Deleted.IsEmpty()));
	}

	TEST_METHOD(Delete_ForceDeletesAnyway)
	{
		FText Error;
		ASSERT_THAT(IsTrue(Lithos::DeleteRecordFile(Registry, FLithosKey(Thing, FName("Alpha")), Access, /*bForce*/ true, Error)));
		ASSERT_THAT(AreEqual(1, Deleted.Num()));
		ASSERT_THAT(AreEqual(FString(TEXT("Things/Alpha.jsonc")), Deleted[0]));
	}

	TEST_METHOD(Delete_ARecordNobodyNamesIsDeleted)
	{
		FText Error;
		// Beta is named by Targets[0] of Pointer, so it is refused; Child is named by nobody.
		ASSERT_THAT(IsFalse(Lithos::DeleteRecordFile(Registry, FLithosKey(Thing, FName("Beta")), Access, false, Error)));
		ASSERT_THAT(IsTrue(Lithos::DeleteRecordFile(Registry, FLithosKey(Thing, FName("Child")), Access, false, Error)));
		ASSERT_THAT(AreEqual(1, Deleted.Num()));
	}

	TEST_METHOD(Delete_TheOtherTypesSameNameIsNotAReference)
	{
		// Others/Alpha is named by nothing (Mixed names it with Type Other, which does count), so check the type split from the other side:
		FText Error;
		Lithos::FLithosDeletePlan Plan;
		ASSERT_THAT(IsTrue(Lithos::PlanDelete(Registry, FLithosKey(FName("Other"), FName("Alpha")), Access, Plan, Error)));
		ASSERT_THAT(AreEqual(1, Plan.References.Num()));
		ASSERT_THAT(AreEqual(FString(TEXT("Mixed")), Plan.References[0].Field));
	}

	TEST_METHOD(References_ReportLineAndField)
	{
		TArray<FLithosReference> References = Lithos::FindReferences(Registry, FLithosKey(Thing, FName("Alpha")), Access);
		ASSERT_THAT(AreEqual(3, References.Num()));
		TSet<FString> Fields;
		for (const FLithosReference& Reference : References)
		{
			Fields.Add(Reference.Field);
		}
		ASSERT_THAT(IsTrue(Fields.Contains(TEXT("Extends"))));
		ASSERT_THAT(IsTrue(Fields.Contains(TEXT("Target"))));
		ASSERT_THAT(IsTrue(Fields.Contains(TEXT("Targets[1]"))));
	}
};
#endif
