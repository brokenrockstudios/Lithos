// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosRename.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "LithosConvert.h"
#include "LithosId.h"
#include "LithosJson.h"
#include "LithosRegistry.h"
#include "UObject/UnrealType.h"

#define LOCTEXT_NAMESPACE "LithosRename"

namespace LithosRenamePrivate
{
	const FString KeyExtends = TEXT("Extends");

	/** The state of one scan of one record file. */
	struct FScan
	{
		FName TargetType;
		FName TargetID;
		FLithosKey Referrer;
		FString File;
		TArray<FLithosReference>* Out = nullptr;
		TArray<FText>* Warnings = nullptr;
	};

	bool IsStringNode(const FRockJsonNode* Node)
	{
		return Node && Node->Type == FRockJsonNode::EType::String;
	}

	void AddReference(FScan& Scan, const FString& Field, const FRockJsonNode& IdNode)
	{
		FLithosReference& Reference = Scan.Out->AddDefaulted_GetRef();
		Reference.Referrer = Scan.Referrer;
		Reference.File = Scan.File;
		Reference.Field = Field;
		Reference.Line = IdNode.Line;
		Reference.Begin = IdNode.Begin;
		Reference.End = IdNode.End;
	}

	/** An FLithosId field: `{ "ID": "Wolf" }` or `{ "Type": "Mob", "ID": "Wolf" }`. The type is the object's own or the property's `LithosType`. */
	void CheckId(FScan& Scan, const FProperty* MetaOwner, const FRockJsonNode& Node, const FString& Path)
	{
		const FRockJsonNode* IdNode = Node.IsObject() ? Node.FindField(TEXT("ID")) : nullptr;
		if (!IsStringNode(IdNode) || FName(*IdNode->String) != Scan.TargetID)
		{
			return;
		}
		FName Type;
		if (const FRockJsonNode* TypeNode = Node.FindField(TEXT("Type")); IsStringNode(TypeNode) && !TypeNode->String.IsEmpty())
		{
			Type = FName(*TypeNode->String);
		}
#if WITH_EDITORONLY_DATA
		else if (MetaOwner && MetaOwner->HasMetaData(TEXT("LithosType")))
		{
			Type = FName(*MetaOwner->GetMetaData(TEXT("LithosType")));
		}
#endif
		if (Type == Scan.TargetType)
		{
			AddReference(Scan, Path, *IdNode);
		}
		else if (Type.IsNone() && Scan.Warnings)
		{
			Scan.Warnings->Add(FText::Format(LOCTEXT("UntypedId", "{0}: {1} names \"{2}\" but no record type is known for it, so it was not counted"),
				FText::FromString(Scan.File), FText::FromString(Path), FText::FromName(Scan.TargetID)));
		}
	}

	void WalkStruct(FScan& Scan, const UScriptStruct* Struct, const FRockJsonNode& Node, const FString& Path, const TCHAR* SkipKey);

	void WalkValue(FScan& Scan, const FProperty* Property, const FProperty* MetaOwner, const FRockJsonNode& Node, const FString& Path)
	{
		if (const FArrayProperty* Array = CastField<FArrayProperty>(Property))
		{
			if (Node.Type != FRockJsonNode::EType::Array)
			{
				return;
			}
			if (Lithos::IsInstancedList(Property))
			{
				FString Ignored;
				const UScriptStruct* Base = Lithos::ResolveInstancedBase(Property, Ignored);
				for (int32 Index = 0; Base && Index < Node.Items.Num(); ++Index)
				{
					const FRockJsonNode& Entry = Node.Items[Index];
					const FRockJsonNode* TypeNode = Entry.IsObject() ? Entry.FindField(TEXT("Type")) : nullptr;
					if (const UScriptStruct* Struct = IsStringNode(TypeNode) ? Lithos::FindInstancedStruct(Base, TypeNode->String) : nullptr)
					{
						WalkStruct(Scan, Struct, Entry, FString::Printf(TEXT("%s[%d]"), *Path, Index), TEXT("Type"));
					}
				}
				return;
			}
			for (int32 Index = 0; Index < Node.Items.Num(); ++Index)
			{
				WalkValue(Scan, Array->Inner, Array, Node.Items[Index], FString::Printf(TEXT("%s[%d]"), *Path, Index));
			}
			return;
		}
		if (const FMapProperty* Map = CastField<FMapProperty>(Property))
		{
			// A string-keyed map (T-360): IDs in its values count, its keys are plain text.
			for (int32 Index = 0; Node.IsObject() && Index < Node.Items.Num(); ++Index)
			{
				WalkValue(Scan, Map->ValueProp, Map, Node.Items[Index], FString::Printf(TEXT("%s[\"%s\"]"), *Path, *Node.Keys[Index]));
			}
			return;
		}
		if (const FStructProperty* StructProperty = CastField<FStructProperty>(Property))
		{
			if (StructProperty->Struct == FLithosId::StaticStruct())
			{
				CheckId(Scan, MetaOwner, Node, Path);
			}
			else if (Node.IsObject())
			{
				WalkStruct(Scan, StructProperty->Struct, Node, Path, nullptr);
			}
		}
	}

	void WalkStruct(FScan& Scan, const UScriptStruct* Struct, const FRockJsonNode& Node, const FString& Path, const TCHAR* SkipKey)
	{
		for (int32 Index = 0; Index < Node.Keys.Num(); ++Index)
		{
			if (SkipKey && Node.Keys[Index] == SkipKey)
			{
				continue;
			}
			if (const FProperty* Property = Struct->FindPropertyByName(FName(*Node.Keys[Index], FNAME_Find)))
			{
				WalkValue(Scan, Property, Property, Node.Items[Index], Path.IsEmpty() ? Node.Keys[Index] : Path + TEXT(".") + Node.Keys[Index]);
			}
		}
	}

	/** The one file a rename or delete can act on: records with a mod's replacement or a patch have several, and the lower ones belong to someone else. */
	bool FindOwnFile(const FLithosRegistry& Registry, const FLithosKey& Key, const FLithosRecord*& OutRecord, FText& OutError)
	{
		OutRecord = Registry.FindRecord(Key);
		if (!OutRecord)
		{
			OutError = FText::Format(LOCTEXT("UnknownRecord", "There is no {0} record named {1} (or it failed to load)"), FText::FromName(Key.Type), FText::FromName(Key.ID));
			return false;
		}
		if (OutRecord->Layers.Num() != 1 || OutRecord->bPatch)
		{
			OutError = FText::Format(LOCTEXT("LayeredRecord", "{0} is replaced or patched by another root, so its files are not this record's to change"), FText::FromString(Key.ToString()));
			return false;
		}
		return true;
	}

	FString Quoted(FName ID)
	{
		return TEXT("\"") + ID.ToString() + TEXT("\"");
	}

	void AddCommonWarnings(const FLithosRegistry& Registry, TArray<FText>& Warnings)
	{
		if (Registry.HasErrors())
		{
			Warnings.Add(FText::Format(LOCTEXT("LoadErrors", "{0} errors were found when the records loaded; references in files that did not load are not counted"), FText::AsNumber(Registry.GetErrors().Num())));
		}
		Warnings.Add(Lithos::AssetReferenceWarning());
	}
}

namespace Lithos
{
	FLithosFileAccess FLithosFileAccess::Disk()
	{
		FLithosFileAccess Access;
		Access.Read = [](const FString& File, FString& OutText) { return FFileHelper::LoadFileToString(OutText, *File); };
		Access.CheckOut = [](const FString& File, FString& OutError)
		{
			if (IFileManager::Get().IsReadOnly(*File))
			{
				OutError = File + TEXT(" is read-only");
				return false;
			}
			return true;
		};
		Access.Write = [](const FString& File, const FString& Text, FString& OutError)
		{
			if (!FFileHelper::SaveStringToFile(Text, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
			{
				OutError = TEXT("could not write ") + File;
				return false;
			}
			return true;
		};
		Access.Delete = [](const FString& File, FString& OutError)
		{
			if (!IFileManager::Get().Delete(*File, /*RequireExists*/ true, /*EvenReadOnly*/ true))
			{
				OutError = TEXT("could not delete ") + File;
				return false;
			}
			return true;
		};
		return Access;
	}

	TArray<FLithosReference> FindReferences(const FLithosRegistry& Registry, const FLithosKey& Target, const FLithosFileAccess& Access, TArray<FText>* OutWarnings)
	{
		using namespace LithosRenamePrivate;
		TArray<FLithosReference> Found;
		TSet<FString> Scanned;
		for (const FLithosKey& Key : Registry.GetRecordKeys())
		{
			const FLithosRecord* Record = Registry.FindRecord(Key);
			const FLithosTypeDesc* Desc = Record ? Registry.FindType(Record->TypeName) : nullptr;
			if (!Desc)
			{
				continue;
			}
			for (const FLithosLayer& Layer : Record->Layers)
			{
				bool bAlready = false;
				Scanned.Add(Layer.File, &bAlready);
				FString Text;
				if (bAlready)
				{
					continue;
				}
				FRockJsonNode Root;
				TArray<FLithosError> Errors;
				if (!Access.Read(Layer.File, Text) || !ParseJsonc(Text, FName(*Layer.File), Root, Errors))
				{
					if (OutWarnings)
					{
						OutWarnings->Add(FText::Format(LOCTEXT("Unreadable", "{0} could not be read, so its references were not counted"), FText::FromString(Layer.File)));
					}
					continue;
				}
				FScan Scan;
				Scan.TargetType = Target.Type;
				Scan.TargetID = Target.ID;
				Scan.Referrer = Key;
				Scan.File = Layer.File;
				Scan.Out = &Found;
				Scan.Warnings = OutWarnings;
				if (const FRockJsonNode* Extends = Root.FindField(KeyExtends); IsStringNode(Extends) && Record->TypeName == Target.Type && FName(*Extends->String) == Target.ID)
				{
					AddReference(Scan, KeyExtends, *Extends);
				}
				WalkStruct(Scan, Desc->Struct, Root, FString(), nullptr);
			}
		}
		return Found;
	}

	TArray<FString> FLithosRenamePlan::GetEditedFiles() const
	{
		TArray<FString> Files;
		NewTexts.GetKeys(Files);
		Files.Sort();
		return Files;
	}

	FText AssetReferenceWarning()
	{
		return LOCTEXT("AssetWarning", "Item definitions and other assets that name this ID are not edited or checked; search for the old ID there");
	}

	bool PlanRename(const FLithosRegistry& Registry, const FLithosKey& From, FName NewID, const FLithosFileAccess& Access, FLithosRenamePlan& OutPlan, FText& OutError)
	{
		using namespace LithosRenamePrivate;
		OutPlan = FLithosRenamePlan();
		const FLithosRecord* Record = nullptr;
		if (!FindOwnFile(Registry, From, Record, OutError))
		{
			return false;
		}
		const FString NewName = NewID.ToString();
		bool bValidName = !NewName.IsEmpty();
		for (const TCHAR Char : NewName)
		{
			bValidName &= (Char < 128 && FChar::IsAlnum(Char)) || Char == TEXT('_') || Char == TEXT('-');
		}
		if (!bValidName)
		{
			OutError = LOCTEXT("BadName", "A record name is its ID: letters, digits, '_' and '-' only");
			return false;
		}
		if (NewID == From.ID || Registry.FindRecord(From.Type, NewID))
		{
			OutError = FText::Format(LOCTEXT("NameTaken", "A {0} record named {1} already exists"), FText::FromName(From.Type), FText::FromName(NewID));
			return false;
		}

		OutPlan.From = From;
		OutPlan.NewID = NewID;
		OutPlan.File = Record->SourceFile;
		OutPlan.NewFile = FPaths::GetPath(Record->SourceFile) / NewName + FPaths::GetExtension(Record->SourceFile, /*bIncludeDot*/ true);
		OutPlan.References = FindReferences(Registry, From, Access, &OutPlan.Warnings);
		AddCommonWarnings(Registry, OutPlan.Warnings);

		TMap<FString, TArray<FLithosReference>> ByFile;
		for (const FLithosReference& Reference : OutPlan.References)
		{
			ByFile.FindOrAdd(Reference.File).Add(Reference);
		}
		const FString OldQuoted = Quoted(From.ID);
		const FString NewQuoted = Quoted(NewID);
		for (TPair<FString, TArray<FLithosReference>>& Pair : ByFile)
		{
			FString Text;
			if (!Access.Read(Pair.Key, Text))
			{
				OutError = FText::Format(LOCTEXT("ReadFailed", "Could not read {0}"), FText::FromString(Pair.Key));
				return false;
			}
			const FString Original = Text;
			Pair.Value.Sort([](const FLithosReference& A, const FLithosReference& B) { return A.Begin > B.Begin; });
			for (const FLithosReference& Reference : Pair.Value)
			{
				if (Reference.Begin < 0 || Reference.End > Text.Len() || Text.Mid(Reference.Begin, Reference.End - Reference.Begin) != OldQuoted)
				{
					OutError = FText::Format(LOCTEXT("TextMismatch", "{0} line {1} is not written as \"{2}\" (an escape?); change that reference by hand"),
						FText::FromString(Pair.Key), FText::AsNumber(Reference.Line), FText::FromName(From.ID));
					return false;
				}
				Text = Text.Left(Reference.Begin) + NewQuoted + Text.RightChop(Reference.End);
			}
			OutPlan.OldTexts.Add(Pair.Key, Original);
			OutPlan.NewTexts.Add(Pair.Key, Text);
		}
		return true;
	}

	bool ApplyReferenceEdits(const FLithosRenamePlan& Plan, const FLithosFileAccess& Access, FText& OutError)
	{
		const TArray<FString> Files = Plan.GetEditedFiles();
		TArray<FString> CheckedOut;
		const auto UndoCheckOuts = [&]()
		{
			if (Access.UndoCheckOut)
			{
				for (const FString& File : CheckedOut)
				{
					Access.UndoCheckOut(File);
				}
			}
		};
		for (const FString& File : Files)
		{
			FString Error;
			if (!Access.CheckOut(File, Error))
			{
				OutError = FText::Format(LOCTEXT("CheckOutFailed", "Could not check out {0}: {1}. Nothing was changed."), FText::FromString(File), FText::FromString(Error));
				UndoCheckOuts();
				return false;
			}
			CheckedOut.Add(File);
		}
		TArray<FString> Written;
		for (const FString& File : Files)
		{
			FString Error;
			if (!Access.Write(File, Plan.NewTexts[File], Error))
			{
				OutError = FText::Format(LOCTEXT("WriteFailed", "Could not write {0}: {1}. The files already written were put back."), FText::FromString(File), FText::FromString(Error));
				for (const FString& Done : Written)
				{
					FString Ignored;
					Access.Write(Done, Plan.OldTexts[Done], Ignored);
				}
				UndoCheckOuts();
				return false;
			}
			Written.Add(File);
		}
		return true;
	}

	void RevertReferenceEdits(const FLithosRenamePlan& Plan, const FLithosFileAccess& Access)
	{
		for (const TPair<FString, FString>& Pair : Plan.OldTexts)
		{
			FString Ignored;
			Access.Write(Pair.Key, Pair.Value, Ignored);
		}
	}

	bool PlanDelete(const FLithosRegistry& Registry, const FLithosKey& Key, const FLithosFileAccess& Access, FLithosDeletePlan& OutPlan, FText& OutError)
	{
		using namespace LithosRenamePrivate;
		OutPlan = FLithosDeletePlan();
		const FLithosRecord* Record = nullptr;
		if (!FindOwnFile(Registry, Key, Record, OutError))
		{
			return false;
		}
		OutPlan.Key = Key;
		OutPlan.File = Record->SourceFile;
		OutPlan.References = FindReferences(Registry, Key, Access, &OutPlan.Warnings);
		AddCommonWarnings(Registry, OutPlan.Warnings);
		return true;
	}

	bool CheckDelete(const FLithosDeletePlan& Plan, bool bForce, FText& OutError)
	{
		if (Plan.References.IsEmpty() || bForce)
		{
			return true;
		}
		OutError = FText::Format(LOCTEXT("DeleteReferenced", "{0} is named by {1} other place(s); change those first:\n{2}"),
			FText::FromString(Plan.Key.ToString()), FText::AsNumber(Plan.References.Num()), DescribeReferences(Plan.References));
		return false;
	}

	bool DeleteRecordFile(const FLithosRegistry& Registry, const FLithosKey& Key, const FLithosFileAccess& Access, bool bForce, FText& OutError)
	{
		FLithosDeletePlan Plan;
		if (!PlanDelete(Registry, Key, Access, Plan, OutError) || !CheckDelete(Plan, bForce, OutError))
		{
			return false;
		}
		FString Error;
		if (!Access.Delete(Plan.File, Error))
		{
			OutError = FText::Format(LOCTEXT("DeleteFailed", "Could not delete {0}: {1}"), FText::FromString(Plan.File), FText::FromString(Error));
			return false;
		}
		return true;
	}

	FText DescribeReferences(const TArray<FLithosReference>& References, int32 Max)
	{
		TArray<FText> Lines;
		for (const FLithosReference& Reference : References)
		{
			if (Lines.Num() == Max)
			{
				Lines.Add(FText::Format(LOCTEXT("MoreReferences", "... and {0} more"), FText::AsNumber(References.Num() - Max)));
				break;
			}
			Lines.Add(FText::Format(LOCTEXT("Reference", "{0}: {1} ({2} line {3})"), FText::FromString(Reference.Referrer.ToString()), FText::FromString(Reference.Field),
				FText::FromString(FPaths::GetCleanFilename(Reference.File)), FText::AsNumber(Reference.Line)));
		}
		return FText::Join(FText::FromString(TEXT("\n")), Lines);
	}
}

#undef LOCTEXT_NAMESPACE
