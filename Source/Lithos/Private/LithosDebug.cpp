// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosDebug.h"

#include "LithosJson.h"
#include "LithosRegistry.h"
#include "LithosText.h"
#include "UObject/Class.h"

namespace Lithos
{
	namespace LithosDebugPrivate {}
	using namespace LithosDebugPrivate;

	namespace LithosDebugPrivate
	{
		/** "Game: Examples/Child.jsonc" instead of the absolute path. */
		FString ShortFile(const FString& SourceFile)
		{
			FString File = SourceFile.Replace(TEXT("\\"), TEXT("/"));
			const int32 DataIndex = File.Find(TEXT("/Data/"), ESearchCase::IgnoreCase, ESearchDir::FromEnd);
			if (DataIndex != INDEX_NONE)
			{
				File = File.Mid(DataIndex + 6);
			}
			return File;
		}

		FString ShortSource(const FLithosRecord& Record)
		{
			return FString::Printf(TEXT("%s: %s"), *Record.Root.ToString(), *ShortFile(Record.SourceFile));
		}

		const TCHAR* KindName(Lithos::ERootKind Kind)
		{
			switch (Kind)
			{
			case Lithos::ERootKind::Core: return TEXT("Core");
			case Lithos::ERootKind::Plugin: return TEXT("Plugin");
			case Lithos::ERootKind::Mod: return TEXT("Mod");
			default: return TEXT("User");
			}
		}

		bool IsErrorFor(const FLithosError& Error, const FString& ID)
		{
			return Error.Record == ID;
		}
	}

	TArray<FString> FormatList(const FLithosRegistry& Registry)
	{
		TArray<FString> Lines;
		const TArray<FLithosKey> Keys = Registry.GetRecordKeys();
		for (const FLithosKey& Key : Keys)
		{
			const FLithosRecord& Record = *Registry.FindRecord(Key);
			FString Line = FString::Printf(TEXT("%s (%s)"), *Key.ID.ToString(), *Record.TypeName.ToString());
			if (Record.bAbstract)
			{
				Line += TEXT(" abstract");
			}
			else if (const FStructOnScope* Definition = Registry.FindDefinitionScope(Key))
			{
				const FLithosTypeDesc* Type = Registry.FindType(Record.TypeName);
				FString Name, Detail;
				if (Type && Type->Describe)
				{
					Type->Describe(Definition->GetStructMemory(), Name, Detail);
				}
				if (Name.IsEmpty() && Type && Type->TextFields.Num() > 0)
				{
					// The first text field is the name; it shows only when the default language has it (the missing ones are listed below).
					Registry.TryFindString(Registry.GetTextKey(Key.Type, Key.ID, Type->TextFields[0]), { Registry.GetDefaultCulture() }, Name);
				}
				if (!Name.IsEmpty())
				{
					Line += FString::Printf(TEXT(" \"%s\""), *Name);
				}
				if (!Detail.IsEmpty())
				{
					Line += TEXT(" - ") + Detail;
				}
			}
			else
			{
				Line += TEXT(" FAILED");
			}
			Line += TEXT("  [") + ShortSource(Record) + TEXT("]");
			if (Record.Layers.Num() > 1)
			{
				Line += FString::Printf(TEXT(" overridden by %s"), *Record.Root.ToString());
			}
			Lines.Add(Line);
		}
		Lines.Add(FString::Printf(TEXT("%d records, %d built"), Keys.Num(), Registry.NumDefinitions()));
		Lines.Append(Registry.GetLoadReport().Lines());
		const TArray<FName> MissingText = Registry.GetMissingText();
		if (MissingText.Num() > 0)
		{
			Lines.Add(FString::Printf(TEXT("%d texts missing in the default language (%s):"), MissingText.Num(), *Registry.GetDefaultCulture()));
			for (const FName Key : MissingText)
			{
				Lines.Add(TEXT("  ") + Key.ToString());
			}
		}
		const TArray<FLithosTextIssue> Unused = Registry.GetUnusedText();
		if (Unused.Num() > 0)
		{
			Lines.Add(FString::Printf(TEXT("%d text keys that no record uses:"), Unused.Num()));
			for (const FLithosTextIssue& Issue : Unused)
			{
				Lines.Add(FString::Printf(TEXT("  %s  [%s]"), *Issue.Key.ToString(), *ShortFile(Issue.File)));
			}
		}
		const TArray<FLithosTextIssue> Untranslated = Registry.GetUntranslatedText();
		if (Untranslated.Num() > 0)
		{
			Lines.Add(FString::Printf(TEXT("%d text keys missing from the default language (%s):"), Untranslated.Num(), *Registry.GetDefaultCulture()));
			for (const FLithosTextIssue& Issue : Untranslated)
			{
				Lines.Add(FString::Printf(TEXT("  %s  [%s]"), *Issue.Key.ToString(), *ShortFile(Issue.File)));
			}
		}
		if (Registry.HasErrors())
		{
			Lines.Add(FString::Printf(TEXT("%d load errors:"), Registry.GetErrors().Num()));
			for (const FLithosError& Error : Registry.GetErrors())
			{
				Lines.Add(TEXT("  ") + Error.ToString());
			}
		}
		return Lines;
	}

	TArray<FString> FormatShow(const FLithosRegistry& Registry, FName ID)
	{
		TArray<FLithosKey> Matches;
		for (const FLithosKey& Key : Registry.GetRecordKeys())
		{
			if (Key.ID == ID)
			{
				Matches.Add(Key);
			}
		}
		if (Matches.Num() == 1)
		{
			return FormatShow(Registry, Matches[0].Type, ID);
		}
		TArray<FString> Lines;
		if (Matches.Num() == 0)
		{
			Lines.Add(FString::Printf(TEXT("No record \"%s\". Lithos.List shows the IDs."), *ID.ToString()));
			return Lines;
		}
		Lines.Add(FString::Printf(TEXT("\"%s\" is a record of %d types; say which: Lithos.Show <Type> %s"), *ID.ToString(), Matches.Num(), *ID.ToString()));
		for (const FLithosKey& Key : Matches)
		{
			Lines.Add(TEXT("  ") + Key.Type.ToString());
		}
		return Lines;
	}

	TArray<FString> FormatShow(const FLithosRegistry& Registry, FName TypeName, FName ID)
	{
		TArray<FString> Lines;
		const FLithosKey Key(TypeName, ID);
		const FLithosRecord* Record = Registry.FindRecord(Key);
		if (!Record)
		{
			Lines.Add(FString::Printf(TEXT("No record \"%s\" of type %s. Lithos.List shows the IDs."), *ID.ToString(), *TypeName.ToString()));
			return Lines;
		}
		Lines.Add(FString::Printf(TEXT("%s (%s)%s  [%s]"), *ID.ToString(), *Record->TypeName.ToString(), Record->bAbstract ? TEXT(" abstract") : TEXT(""), *ShortSource(*Record)));
		if (!Record->Parent.IsNone())
		{
			Lines.Add(FString::Printf(TEXT("Extends %s"), *Record->Parent.ToString()));
		}
		if (Record->Layers.Num() > 1)
		{
			// Top first: the first line is the file whose values count.
			Lines.Add(TEXT("Layers (top first):"));
			for (int32 Index = Record->Layers.Num() - 1; Index >= 0; --Index)
			{
				const FLithosLayer& Layer = Record->Layers[Index];
				const TCHAR* How = Layer.bPatch ? TEXT("Patch") : Index == 0 ? TEXT("Base") : TEXT("Replace");
				Lines.Add(FString::Printf(TEXT("  %s (%s) %s  %s"), *Layer.Root.ToString(), KindName(Registry.GetRootKind(Layer.Root)), *ShortFile(Layer.File), How));
			}
		}
		Lines.Add(TEXT("Merged JSON:"));
		TArray<FString> JsonLines;
		ToJsonText(Record->Merged).ParseIntoArrayLines(JsonLines, false);
		Lines.Append(JsonLines);
		const FStructOnScope* Definition = Registry.FindDefinitionScope(Key);
		if (Definition)
		{
			FString Text;
			CastChecked<UScriptStruct>(Definition->GetStruct())->ExportText(Text, Definition->GetStructMemory(), nullptr, nullptr, PPF_None, nullptr);
			Lines.Add(TEXT("Definition:"));
			Lines.Add(Text);
			if (const FLithosTypeDesc* Type = Registry.FindType(Record->TypeName))
			{
				for (const FName Field : Type->TextFields)
				{
					FString Value;
					const FName TextKey = Registry.GetTextKey(TypeName, ID, Field);
					const bool bFound = Registry.TryFindString(TextKey, { Registry.GetDefaultCulture() }, Value);
					Lines.Add(FString::Printf(TEXT("Text %s = %s"), *TextKey.ToString(), bFound ? *FString::Printf(TEXT("\"%s\""), *Value) : TEXT("(missing)")));
				}
			}
		}
		else if (!Record->bAbstract)
		{
			Lines.Add(TEXT("No definition was built:"));
			for (const FLithosError& Error : Registry.GetErrors())
			{
				if (IsErrorFor(Error, ID.ToString()))
				{
					Lines.Add(TEXT("  ") + Error.ToString());
				}
			}
		}
		return Lines;
	}
}
