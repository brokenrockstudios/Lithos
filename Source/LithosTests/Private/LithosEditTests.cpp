// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosEdit.h"
#include "LithosRegistry.h"
#include "LithosTestTypes.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CQTest.h"
#include "UObject/UnrealType.h"

namespace LithosEditTestsPrivate {}
using namespace LithosEditTestsPrivate;

namespace LithosEditTestsPrivate
{
	const FName EditRoot(TEXT("Game"));
	const FName EditThingType(TEXT("Thing"));
	const FName EditValueType(TEXT("Value"));

	const TCHAR* const BaseText = TEXT(R"({ "Abstract": true, "Speed": 2, "Inner": { "A": 1 } })");

	/** A file with comments on every kind of line, extending Base. */
	FString ChildText()
	{
		return TEXT("// child\n{\n\t\"Extends\": \"Base\",\n\t// why: playtest\n\t\"Count\": 3, // tuned\n\t\"Inner\": {\n\t\t\"A\": 0.5, // half\n\t},\n}\n");
	}

	void RegisterTypes(FLithosRegistry& Registry)
	{
		FString Error;
		FLithosTypeDesc Thing;
		Thing.TypeName = EditThingType;
		Thing.Struct = FLithosTestDef::StaticStruct();
		Thing.Folder = TEXT("Things");
		check(Registry.RegisterType(Thing, Error));
		FLithosTypeDesc Value;
		Value.TypeName = EditValueType;
		Value.Struct = FLithosTestValueDef::StaticStruct();
		Value.Folder = TEXT("Values");
		check(Registry.RegisterType(Value, Error));
		Registry.AddRoot(EditRoot, 0);
	}

	/** Builds a registry holding Base and the given Child text. */
	void LoadThings(FLithosRegistry& Registry, const FString& Child)
	{
		RegisterTypes(Registry);
		Registry.AddSource(EditRoot, TEXT("Things/Base.jsonc"), BaseText);
		Registry.AddSource(EditRoot, TEXT("Things/Child.jsonc"), Child);
		check(Registry.Build());
	}
}

TEST_CLASS(LithosEditTests, "BRS.Lithos.Edit")
{
	TSharedPtr<FLithosRecordEdit> Edit;

	FLithosTestDef& Def() { return *reinterpret_cast<FLithosTestDef*>(Edit->GetEditedStruct()->GetStructMemory()); }

	void Open(const FString& Child)
	{
		FLithosRegistry Registry;
		LoadThings(Registry, Child);
		FString Error;
		Edit = FLithosRecordEdit::Create(Registry, FLithosKey(EditThingType, FName(TEXT("Child"))), Child, Error);
		check(Edit.IsValid());
	}

	FString Save()
	{
		FString Text, Error;
		check(Edit->BuildText(Text, Error));
		return Text;
	}

	/** Loads Saved as the child record and checks that its definition equals the edited struct: the text says what the editor showed. */
	bool SavedReadsBackAsEdited(const FString& Saved)
	{
		FLithosRegistry Fresh;
		LoadThings(Fresh, Saved);
		const FLithosTestDef* Loaded = Fresh.FindDefinition<FLithosTestDef>(FName(TEXT("Child")));
		return Loaded && Lithos::NodesEqual(Lithos::StructToNode(FLithosTestDef::StaticStruct(), Loaded), Lithos::StructToNode(FLithosTestDef::StaticStruct(), &Def()));
	}

	TEST_METHOD(Create_RefusesAPatchFileCleanly)
	{
		FLithosRegistry Registry;
		RegisterTypes(Registry);
		Registry.AddRoot(TEXT("ModA"), Lithos::PriorityMod);
		Registry.AddSource(EditRoot, TEXT("Things/Child.jsonc"), TEXT(R"({ "Count": 1, "Speed": 2 })"));
		const FString PatchText = TEXT(R"({ "Patch": true, "Count": 5 })");
		Registry.AddSource(TEXT("ModA"), TEXT("Things/Child.jsonc"), PatchText);
		ASSERT_THAT(IsTrue(Registry.Build()));
		FString Error;
		TSharedPtr<FLithosRecordEdit> Refused = FLithosRecordEdit::Create(Registry, FLithosKey(EditThingType, FName(TEXT("Child"))), PatchText, Error);
		ASSERT_THAT(IsFalse(Refused.IsValid()));
		ASSERT_THAT(IsTrue(Error.Contains(TEXT("patch"))));
	}

	TEST_METHOD(Jsonc_ValuesRememberTheirTextRange)
	{
		const FString Text = TEXT("{ \"A\": 12, \"B\": [1, 2] }");
		FRockJsonNode Root;
		TArray<FLithosError> Errors;
		ASSERT_THAT(IsTrue(Lithos::ParseJsonc(Text, TEXT("t.jsonc"), Root, Errors)));
		ASSERT_THAT(AreEqual(0, Root.Begin));
		ASSERT_THAT(AreEqual(Text.Len(), Root.End));
		ASSERT_THAT(AreEqual(2, Root.KeyBegins[0]));
		const FRockJsonNode* A = Root.FindField(TEXT("A"));
		const FRockJsonNode* B = Root.FindField(TEXT("B"));
		ASSERT_THAT(AreEqual(FString(TEXT("12")), Text.Mid(A->Begin, A->End - A->Begin)));
		ASSERT_THAT(AreEqual(FString(TEXT("[1, 2]")), Text.Mid(B->Begin, B->End - B->Begin)));
	}

	TEST_METHOD(StructToNode_FloatIsTheShortestNumberThatReadsBack)
	{
		FLithosTestDef Thing;
		Thing.Speed = 0.1f;
		const FRockJsonNode Node = Lithos::StructToNode(FLithosTestDef::StaticStruct(), &Thing);
		ASSERT_THAT(IsTrue(Node.FindField(TEXT("Speed"))->Number == 0.1));
		ASSERT_THAT(AreEqual(FString(TEXT("0.1")), Lithos::NodeToCompactText(*Node.FindField(TEXT("Speed")))));
	}

	TEST_METHOD(Save_Unchanged_IsByteIdentical)
	{
		Open(ChildText());
		ASSERT_THAT(IsFalse(Edit->IsDirty()));
		ASSERT_THAT(AreEqual(ChildText(), Save()));
	}

	TEST_METHOD(Save_UnchangedWithRedundantOverride_IsByteIdentical)
	{
		// The file writes a value that equals its parent's; an unchanged save must not tidy it away.
		const FString Text = TEXT("{\n\t\"Extends\": \"Base\",\n\t\"Speed\": 2, // same as Base on purpose\n}\n");
		Open(Text);
		ASSERT_THAT(AreEqual(Text, Save()));
	}

	TEST_METHOD(Save_EditedValue_IsWrittenInPlaceWithCommentsIntact)
	{
		Open(ChildText());
		Def().Count = 7;
		ASSERT_THAT(IsTrue(Edit->IsDirty()));
		const FString Saved = Save();
		ASSERT_THAT(AreEqual(ChildText().Replace(TEXT("\"Count\": 3,"), TEXT("\"Count\": 7,")), Saved));
		ASSERT_THAT(IsTrue(SavedReadsBackAsEdited(Saved)));
	}

	TEST_METHOD(Save_EditedFloat_WritesTheShortestNumber)
	{
		Open(ChildText());
		Def().Inner.A = 0.35f;
		const FString Saved = Save();
		ASSERT_THAT(AreEqual(ChildText().Replace(TEXT("\"A\": 0.5,"), TEXT("\"A\": 0.35,")), Saved));
		ASSERT_THAT(IsTrue(SavedReadsBackAsEdited(Saved)));
	}

	TEST_METHOD(Save_ValueResetToParent_IsRemovedFromTheFile)
	{
		Open(ChildText());
		ASSERT_THAT(IsTrue(Edit->DiffersFromParent(TEXT("Inner.A"))));
		ASSERT_THAT(IsTrue(Edit->ResetToParent(TEXT("Inner.A"))));
		ASSERT_THAT(IsFalse(Edit->DiffersFromParent(TEXT("Inner.A"))));
		const FString Saved = Save();
		ASSERT_THAT(IsFalse(Saved.Contains(TEXT("Inner"))));
		ASSERT_THAT(IsTrue(Saved.Contains(TEXT("// child"))));
		ASSERT_THAT(IsTrue(Saved.Contains(TEXT("// why: playtest"))));
		ASSERT_THAT(IsTrue(Saved.Contains(TEXT("\"Count\": 3, // tuned"))));
		ASSERT_THAT(IsTrue(SavedReadsBackAsEdited(Saved)));
	}

	TEST_METHOD(Save_OneFieldResetInsideAnObject_KeepsTheOthers)
	{
		const FString Text = TEXT("{\n\t\"Extends\": \"Base\",\n\t\"Inner\": {\n\t\t\"A\": 0.5, // half\n\t\t\"Keys\": [1, 2],\n\t},\n}\n");
		Open(Text);
		ASSERT_THAT(IsTrue(Edit->ResetToParent(TEXT("Inner.A"))));
		const FString Saved = Save();
		ASSERT_THAT(AreEqual(FString(TEXT("{\n\t\"Extends\": \"Base\",\n\t\"Inner\": {\n\t\t\"Keys\": [1, 2],\n\t},\n}\n")), Saved));
		ASSERT_THAT(IsTrue(SavedReadsBackAsEdited(Saved)));
	}

	TEST_METHOD(Save_InheritedValueEdited_IsAppendedBeforeTheClosingBrace)
	{
		Open(ChildText());
		ASSERT_THAT(IsFalse(Edit->DiffersFromParent(TEXT("Speed"))));
		Def().Speed = 9.f;
		const FString Saved = Save();
		ASSERT_THAT(AreEqual(ChildText().Replace(TEXT("\t},\n}\n"), TEXT("\t},\n\t\"Speed\": 9,\n}\n")), Saved));
		ASSERT_THAT(IsTrue(SavedReadsBackAsEdited(Saved)));
	}

	TEST_METHOD(Save_NewFieldInsideAnExistingObject_GoesInThatObject)
	{
		Open(ChildText());
		Def().Inner.Keys = { 1.f, 2.f };
		const FString Saved = Save();
		ASSERT_THAT(AreEqual(ChildText().Replace(TEXT("// half\n"), TEXT("// half\n\t\t\"Keys\": [1, 2],\n")), Saved));
		ASSERT_THAT(IsTrue(SavedReadsBackAsEdited(Saved)));
	}

	TEST_METHOD(Save_CrLfFile_KeepsItsLineEndings)
	{
		const FString Text = ChildText().Replace(TEXT("\n"), TEXT("\r\n"));
		Open(Text);
		Def().Speed = 9.f;
		const FString Saved = Save();
		ASSERT_THAT(AreEqual(Text.Replace(TEXT("\t},\r\n}\r\n"), TEXT("\t},\r\n\t\"Speed\": 9,\r\n}\r\n")), Saved));
		ASSERT_THAT(IsFalse(Saved.Replace(TEXT("\r\n"), TEXT("")).Contains(TEXT("\n"))));
	}

	TEST_METHOD(Save_LastFieldWithoutTrailingComma_GetsOneBeforeTheNewField)
	{
		const FString Text = TEXT("{\n\t\"Extends\": \"Base\",\n\t\"Count\": 3 // last\n}\n");
		Open(Text);
		Def().Speed = 9.f;
		const FString Saved = Save();
		ASSERT_THAT(AreEqual(FString(TEXT("{\n\t\"Extends\": \"Base\",\n\t\"Count\": 3, // last\n\t\"Speed\": 9,\n}\n")), Saved));
		ASSERT_THAT(IsTrue(SavedReadsBackAsEdited(Saved)));
	}

	TEST_METHOD(Save_OneLineFile_StaysOnOneLine)
	{
		const FString Text = TEXT("{ \"Extends\": \"Base\", \"Count\": 3 }");
		Open(Text);
		Def().Speed = 9.f;
		FString Saved = Save();
		ASSERT_THAT(AreEqual(FString(TEXT("{ \"Extends\": \"Base\", \"Count\": 3, \"Speed\": 9 }")), Saved));
		ASSERT_THAT(IsTrue(SavedReadsBackAsEdited(Saved)));

		// And back: Speed reset to the parent's 2 takes the field out with its comma.
		Open(Saved);
		ASSERT_THAT(IsTrue(Edit->ResetToParent(TEXT("Speed"))));
		Saved = Save();
		ASSERT_THAT(AreEqual(Text, Saved));
	}

	TEST_METHOD(Save_ArrayOfStructs_ReplacesTheArray)
	{
		const FString Text = TEXT("{\n\t\"Extends\": \"Base\",\n\t\"List\": [ { \"A\": 1 }, { \"A\": 2 } ], // two\n}\n");
		Open(Text);
		Def().List[1].A = 5.f;
		const FString Saved = Save();
		ASSERT_THAT(AreEqual(Text.Replace(TEXT("{ \"A\": 2 }"), TEXT("{ \"A\": 5 }")), Saved));
		ASSERT_THAT(IsTrue(SavedReadsBackAsEdited(Saved)));
		Def().List.Add(FLithosTestInner());
		ASSERT_THAT(IsTrue(SavedReadsBackAsEdited(Save())));
	}

	TEST_METHOD(Save_CurveKeyEdited_KeepsTheCurvesLayout)
	{
		const FString Text = TEXT("{\n\t\"Damage\": {\n\t\t\"Curve\": [\n\t\t\t[0, 1],\n\t\t\t[100, 0.5], // end\n\t\t],\n\t\t\"Input\": \"Distance\",\n\t},\n}\n");
		FLithosRegistry Local;
		RegisterTypes(Local);
		Local.AddSource(EditRoot, TEXT("Values/Curved.jsonc"), Text);
		ASSERT_THAT(IsTrue(Local.Build()));
		FString Error;
		TSharedPtr<FLithosRecordEdit> CurveEdit = FLithosRecordEdit::Create(Local, FLithosKey(EditValueType, FName(TEXT("Curved"))), Text, Error);
		ASSERT_THAT(IsTrue(CurveEdit.IsValid()));
		FLithosTestValueDef& ValueDef = *reinterpret_cast<FLithosTestValueDef*>(CurveEdit->GetEditedStruct()->GetStructMemory());
		ValueDef.Damage.Keys[1].Y = 0.25f;
		FString Saved;
		ASSERT_THAT(IsTrue(CurveEdit->BuildText(Saved, Error)));
		ASSERT_THAT(AreEqual(Text.Replace(TEXT("[100, 0.5], // end"), TEXT("[100, 0.25], // end")), Saved));
	}

	TEST_METHOD(Save_ConstantChangedToCurve_ReplacesTheValue)
	{
		const FString Text = TEXT("{\n\t\"Damage\": 10, // base\n}\n");
		FLithosRegistry Local;
		RegisterTypes(Local);
		Local.AddSource(EditRoot, TEXT("Values/Plain.jsonc"), Text);
		ASSERT_THAT(IsTrue(Local.Build()));
		FString Error;
		TSharedPtr<FLithosRecordEdit> ValueEdit = FLithosRecordEdit::Create(Local, FLithosKey(EditValueType, FName(TEXT("Plain"))), Text, Error);
		ASSERT_THAT(IsTrue(ValueEdit.IsValid()));
		FLithosTestValueDef& ValueDef = *reinterpret_cast<FLithosTestValueDef*>(ValueEdit->GetEditedStruct()->GetStructMemory());
		FLithosCurveKey KeyA;
		FLithosCurveKey KeyB;
		KeyB.X = 100.f;
		KeyB.Y = 2.f;
		ValueDef.Damage.Keys = { KeyA, KeyB };
		ValueDef.Damage.Input = FName(TEXT("Distance"));
		FString Saved;
		ASSERT_THAT(IsTrue(ValueEdit->BuildText(Saved, Error)));
		ASSERT_THAT(AreEqual(FString(TEXT("{\n\t\"Damage\": { \"Curve\": [[0, 0], [100, 2]], \"Input\": \"Distance\" }, // base\n}\n")), Saved));
	}

	TEST_METHOD(Save_FileThatDoesNotParse_FailsAndChangesNothing)
	{
		FLithosTestDef Before;
		FLithosTestDef After;
		After.Count = 7;
		const FRockJsonNode BeforeNode = Lithos::StructToNode(FLithosTestDef::StaticStruct(), &Before);
		const FRockJsonNode AfterNode = Lithos::StructToNode(FLithosTestDef::StaticStruct(), &After);
		const FString Broken = TEXT("{ \"Count\": ");
		FString Out, Error;
		ASSERT_THAT(IsFalse(Lithos::PatchRecordText(Broken, BeforeNode, AfterNode, BeforeNode, Out, Error)));
		ASSERT_THAT(IsFalse(Error.IsEmpty()));
		ASSERT_THAT(AreEqual(Broken, Out));
	}

	TEST_METHOD(RevertEdits_GoesBackToTheResolvedRecord)
	{
		Open(ChildText());
		Def().Count = 7;
		ASSERT_THAT(IsTrue(Edit->IsDirty()));
		Edit->RevertEdits();
		ASSERT_THAT(IsFalse(Edit->IsDirty()));
		ASSERT_THAT(AreEqual(3, Def().Count));
	}

	TEST_METHOD(Paths_AreFoundFromAnAddressAndBackToTheParentsValue)
	{
		const FString Text = TEXT("{\n\t\"Extends\": \"Base\",\n\t\"List\": [ { \"A\": 1 }, { \"A\": 2 } ],\n}\n");
		Open(Text);
		const FProperty* InnerA = FLithosTestInner::StaticStruct()->FindPropertyByName(TEXT("A"));
		ASSERT_THAT(AreEqual(FString(TEXT("Inner.A")), Edit->FindPath(&Def().Inner.A, InnerA)));
		ASSERT_THAT(AreEqual(FString(TEXT("List[1].A")), Edit->FindPath(&Def().List[1].A, InnerA)));
		ASSERT_THAT(IsTrue(Edit->FindPath(&Def().Count, InnerA).IsEmpty()));

		// The parent has no List: any element, and the array itself, differ from it; resetting an element resets the array.
		ASSERT_THAT(IsTrue(Edit->DiffersFromParent(TEXT("List[1].A"))));
		ASSERT_THAT(IsTrue(Edit->ResetToParent(TEXT("List[1].A"))));
		ASSERT_THAT(AreEqual(0, Def().List.Num()));
		ASSERT_THAT(IsFalse(Edit->DiffersFromParent(TEXT("List"))));
		ASSERT_THAT(IsFalse(Edit->ResetToParent(TEXT("Nope.Field"))));
	}
};

#if WITH_EDITOR
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "LithosRecordEditor.h"

/** The disk side of the record editor: finding the record of a file, and saving the edited text into it. */
TEST_CLASS(LithosRecordEditorTests, "BRS.Lithos.RecordEditor")
{
	FString Dir;
	FString ChildFile;

	BEFORE_EACH()
	{
		Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Temp/LithosRecordEditor") / FGuid::NewGuid().ToString());
		ChildFile = Dir / TEXT("Things/Child.jsonc");
		check(FFileHelper::SaveStringToFile(BaseText, *(Dir / TEXT("Things/Base.jsonc")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
		check(FFileHelper::SaveStringToFile(ChildText(), *ChildFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	}

	AFTER_EACH()
	{
		IFileManager::Get().DeleteDirectory(*Dir, false, true);
	}

	void LoadFromDisk(FLithosRegistry& Registry)
	{
		FString Error;
		FLithosTypeDesc Thing;
		Thing.TypeName = EditThingType;
		Thing.Struct = FLithosTestDef::StaticStruct();
		Thing.Folder = TEXT("Things");
		check(Registry.RegisterType(Thing, Error));
		Registry.AddRootDirectory(EditRoot, 0, Dir);
		check(Registry.Build());
	}

	TEST_METHOD(FindRecordForFile_MatchesTheFileTheRecordCameFrom)
	{
		FLithosRegistry Registry;
		LoadFromDisk(Registry);
		FLithosKey Key;
		ASSERT_THAT(IsTrue(LithosEditor::FindRecordForFile(Registry, ChildFile, Key)));
		ASSERT_THAT(IsTrue(Key == FLithosKey(EditThingType, FName(TEXT("Child")))));
		ASSERT_THAT(IsFalse(LithosEditor::FindRecordForFile(Registry, Dir / TEXT("Things/Missing.jsonc"), Key)));
	}

	TEST_METHOD(IsOverridden_TrueOnlyForAFileBelowTheTopLayer)
	{
		FLithosRegistry Registry;
		RegisterTypes(Registry);
		Registry.AddRoot(TEXT("ModA"), Lithos::PriorityMod);
		Registry.AddSource(EditRoot, TEXT("Things/Child.jsonc"), TEXT(R"({ "Count": 1 })"), TEXT("game/Things/Child.jsonc"));
		Registry.AddSource(TEXT("ModA"), TEXT("Things/Child.jsonc"), TEXT(R"({ "Count": 2 })"), TEXT("mod/Things/Child.jsonc"));
		Registry.AddSource(EditRoot, TEXT("Things/Lone.jsonc"), TEXT("{}"), TEXT("game/Things/Lone.jsonc"));
		check(Registry.Build());
		const FLithosKey Child(EditThingType, FName(TEXT("Child")));
		FName Top;
		ASSERT_THAT(IsTrue(LithosEditor::IsOverridden(Registry, Child, TEXT("game/Things/Child.jsonc"), Top)));
		ASSERT_THAT(AreEqual(FName(TEXT("ModA")), Top));
		ASSERT_THAT(IsFalse(LithosEditor::IsOverridden(Registry, Child, TEXT("mod/Things/Child.jsonc"), Top)));
		ASSERT_THAT(IsFalse(LithosEditor::IsOverridden(Registry, FLithosKey(EditThingType, FName(TEXT("Lone"))), TEXT("game/Things/Lone.jsonc"), Top)));
	}

	TEST_METHOD(FindRecordForLayerFile_FindsTheBaseFileUnderAMod_ButFindRecordForFileDoesNot)
	{
		FLithosRegistry Registry;
		RegisterTypes(Registry);
		Registry.AddRoot(TEXT("ModA"), Lithos::PriorityMod);
		Registry.AddSource(EditRoot, TEXT("Things/Child.jsonc"), TEXT(R"({ "Count": 1 })"), TEXT("game/Things/Child.jsonc"));
		Registry.AddSource(TEXT("ModA"), TEXT("Things/Child.jsonc"), TEXT(R"({ "Count": 2 })"), TEXT("mod/Things/Child.jsonc"));
		check(Registry.Build());
		FLithosKey Key;
		ASSERT_THAT(IsFalse(LithosEditor::FindRecordForFile(Registry, TEXT("game/Things/Child.jsonc"), Key)));
		ASSERT_THAT(IsTrue(LithosEditor::FindRecordForLayerFile(Registry, TEXT("game/Things/Child.jsonc"), Key)));
		ASSERT_THAT(IsTrue(Key == FLithosKey(EditThingType, FName(TEXT("Child")))));
		ASSERT_THAT(IsTrue(LithosEditor::FindRecordForLayerFile(Registry, TEXT("mod/Things/Child.jsonc"), Key)));
		ASSERT_THAT(IsFalse(LithosEditor::FindRecordForLayerFile(Registry, TEXT("game/Things/Other.jsonc"), Key)));
	}

	TEST_METHOD(Save_EditedRecord_ReachesTheFileAndLoadsBack)
	{
		FLithosRegistry Registry;
		LoadFromDisk(Registry);
		FString Disk;
		check(FFileHelper::LoadFileToString(Disk, *ChildFile));
		FString Error;
		TSharedPtr<FLithosRecordEdit> Edit = FLithosRecordEdit::Create(Registry, FLithosKey(EditThingType, FName(TEXT("Child"))), Disk, Error);
		ASSERT_THAT(IsTrue(Edit.IsValid()));
		reinterpret_cast<FLithosTestDef*>(Edit->GetEditedStruct()->GetStructMemory())->Count = 7;
		FString NewText;
		ASSERT_THAT(IsTrue(Edit->BuildText(NewText, Error)));

		FText SaveError;
		ASSERT_THAT(IsTrue(LithosEditor::SaveRecordText(ChildFile, Disk, NewText, SaveError, false)));
		FString After;
		check(FFileHelper::LoadFileToString(After, *ChildFile));
		ASSERT_THAT(AreEqual(ChildText().Replace(TEXT("\"Count\": 3,"), TEXT("\"Count\": 7,")), After));

		Registry.Rebuild();
		const FLithosTestDef* Loaded = Registry.FindDefinition<FLithosTestDef>(FName(TEXT("Child")));
		ASSERT_THAT(IsTrue(Loaded != nullptr));
		ASSERT_THAT(AreEqual(7, Loaded ? Loaded->Count : -1));
	}

	TEST_METHOD(Save_UnchangedText_DoesNotTouchTheFile)
	{
		// A read-only file proves nothing was written: an actual write would fail.
		FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*ChildFile, true);
		FText Error;
		ASSERT_THAT(IsTrue(LithosEditor::SaveRecordText(ChildFile, ChildText(), ChildText(), Error, false)));
		FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*ChildFile, false);
		FString After;
		check(FFileHelper::LoadFileToString(After, *ChildFile));
		ASSERT_THAT(AreEqual(ChildText(), After));
	}

	TEST_METHOD(Save_ReadOnlyFile_IsRefusedNotForced)
	{
		FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*ChildFile, true);
		FText Error;
		const bool bSaved = LithosEditor::SaveRecordText(ChildFile, ChildText(), TEXT("{}"), Error, false);
		FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*ChildFile, false);
		ASSERT_THAT(IsFalse(bSaved));
		FString After;
		check(FFileHelper::LoadFileToString(After, *ChildFile));
		ASSERT_THAT(AreEqual(ChildText(), After));
	}

	TEST_METHOD(Save_FileChangedSinceItWasRead_IsRefused)
	{
		FText Error;
		ASSERT_THAT(IsFalse(LithosEditor::SaveRecordText(ChildFile, TEXT("{ \"Count\": 1 }"), TEXT("{}"), Error, false)));
		FString After;
		check(FFileHelper::LoadFileToString(After, *ChildFile));
		ASSERT_THAT(AreEqual(ChildText(), After));
	}

	TEST_METHOD(Save_FileWithAByteOrderMark_KeepsIt)
	{
		check(FFileHelper::SaveStringToFile(ChildText(), *ChildFile, FFileHelper::EEncodingOptions::ForceUTF8));
		FString Disk;
		check(FFileHelper::LoadFileToString(Disk, *ChildFile));
		FText Error;
		ASSERT_THAT(IsTrue(LithosEditor::SaveRecordText(ChildFile, Disk, Disk.Replace(TEXT("\"Count\": 3,"), TEXT("\"Count\": 4,")), Error, false)));
		TArray<uint8> Bytes;
		check(FFileHelper::LoadFileToArray(Bytes, *ChildFile));
		ASSERT_THAT(IsTrue(Bytes.Num() > 3 && Bytes[0] == 0xEF && Bytes[1] == 0xBB && Bytes[2] == 0xBF));
	}
};
#endif // WITH_EDITOR

#endif // WITH_DEV_AUTOMATION_TESTS
