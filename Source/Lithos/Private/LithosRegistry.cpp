// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosRegistry.h"
#include "LithosSchema.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/Text.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "LithosConvert.h"
#include "LithosEngineText.h"
#include "LithosText.h"
#include "LithosValue.h"

DEFINE_LOG_CATEGORY_STATIC(LogLithos, Log, All);

static TAutoConsoleVariable<float> CVarLithosLoadWarnMs(
	TEXT("Lithos.LoadWarnMs"),
	100.f,
	TEXT("A Lithos load whose total time, or one stage (read, parse, merge, build), takes longer than this many milliseconds logs a warning. 0 or less turns the warning off."),
	ECVF_Default);

namespace Lithos
{
	namespace LithosRegistryPrivate
	{
		const FString KeyExtends = TEXT("Extends");
		const FString KeyAbstract = TEXT("Abstract");
		const FString KeySchema = TEXT("$schema");
		const FString KeyTextKeys = TEXT("TextKeys");
		const FString KeyPatch = TEXT("Patch");
		const TCHAR* const Extension = TEXT(".jsonc");
		/** Folder below a Data root that holds `<culture>.jsonc` text files. Not a type folder. */
		const TCHAR* const TextFolder = TEXT("Text");

		bool IsValidSegment(const FString& Segment)
		{
			if (Segment.IsEmpty())
			{
				return false;
			}
			for (const TCHAR C : Segment)
			{
				if (!FChar::IsAlnum(C) && C != TEXT('_') && C != TEXT('-'))
				{
					return false;
				}
			}
			return true;
		}

		/** Splits "Shots/Arrow/Broadhead.jsonc" into the type folder ("Shots"), the free folders below it ("Arrow") and the ID, the file name ("Broadhead"). */
		bool SplitPath(const FString& RelativePath, FString& OutFolder, FString& OutSubfolder, FString& OutID, FString& OutError)
		{
			FString Path = RelativePath.Replace(TEXT("\\"), TEXT("/"));
			if (!Path.EndsWith(Extension, ESearchCase::IgnoreCase))
			{
				OutError = TEXT("not a .jsonc file");
				return false;
			}
			Path.LeftChopInline(FCString::Strlen(Extension));
			TArray<FString> Parts;
			Path.ParseIntoArray(Parts, TEXT("/"), false);
			if (Parts.Num() < 2)
			{
				OutError = TEXT("a record must sit in a type folder");
				return false;
			}
			OutFolder = Parts[0];
			OutID = Parts.Last();
			if (!IsValidSegment(OutID))
			{
				OutError = FString::Printf(TEXT("\"%s\" is not a valid record ID (the file name: letters, digits, '_' and '-' only; no dots or spaces)"), *OutID);
				return false;
			}
			Parts.RemoveAt(Parts.Num() - 1);
			Parts.RemoveAt(0);
			OutSubfolder = FString::Join(Parts, TEXT("/"));
			return true;
		}
	}
	using namespace LithosRegistryPrivate;
}

FLithosRegistry& FLithosRegistry::Get()
{
	static FLithosRegistry Instance;
	// Configured in place, not built and copied: the engine text state registers this instance's address with the text source.
	static const bool bConfigured = []()
	{
		Instance.SetAssetResolver(Lithos::MakeAssetRegistryResolver());
		Instance.EnableEngineText(FName(Lithos::EngineTextTable));
		return true;
	}();
	(void)bConfigured;
	return Instance;
}

TArray<FName> FLithosRegistry::GetTypeNames() const
{
	TArray<FName> Names;
	Types.GenerateKeyArray(Names);
	Names.Sort(FNameLexicalLess());
	return Names;
}

bool FLithosRegistry::RegisterType(const FLithosTypeDesc& Desc, FString& OutError)
{
	if (Desc.TypeName.IsNone() || Desc.Folder.IsEmpty() || !Desc.Struct)
	{
		OutError = TEXT("a type needs a name, a folder and a struct");
		return false;
	}
	if (!Lithos::ValidateStructType(Desc.Struct, OutError))
	{
		return false;
	}
	if (Desc.Folder.Equals(Lithos::TextFolder, ESearchCase::IgnoreCase))
	{
		OutError = FString::Printf(TEXT("folder \"%s\" is reserved for text files"), Lithos::TextFolder);
		return false;
	}
	if (Desc.Folder.Equals(Lithos::SchemaFolder, ESearchCase::IgnoreCase))
	{
		OutError = FString::Printf(TEXT("folder \"%s\" is reserved for the generated schemas"), Lithos::SchemaFolder);
		return false;
	}
	for (const FName Field : Desc.TextFields)
	{
		if (Desc.Struct->FindPropertyByName(Field))
		{
			OutError = FString::Printf(TEXT("text field \"%s\" is also a member of the struct; text comes from the text files, so remove the member"), *Field.ToString());
			return false;
		}
	}
	if (Types.Contains(Desc.TypeName))
	{
		OutError = FString::Printf(TEXT("type \"%s\" is already registered"), *Desc.TypeName.ToString());
		return false;
	}
	for (const TPair<FName, FLithosTypeDesc>& Pair : Types)
	{
		if (Pair.Value.Folder.Equals(Desc.Folder, ESearchCase::IgnoreCase))
		{
			OutError = FString::Printf(TEXT("folder \"%s\" already belongs to type \"%s\""), *Desc.Folder, *Pair.Key.ToString());
			return false;
		}
	}
	Types.Add(Desc.TypeName, Desc);
	return true;
}

void FLithosRegistry::AddRoot(FName Root, int32 Priority)
{
	AddRoot(Root, Priority, Lithos::KindForPriority(Priority));
}

void FLithosRegistry::AddRoot(FName Root, int32 Priority, Lithos::ERootKind Kind)
{
	if (FRootInfo* Existing = Roots.FindByPredicate([Root](const FRootInfo& Info) { return Info.Name == Root; }))
	{
		Existing->Priority = Priority;
		Existing->Kind = Kind;
		return;
	}
	FRootInfo& Info = Roots.AddDefaulted_GetRef();
	Info.Name = Root;
	Info.Priority = Priority;
	Info.Kind = Kind;
}

Lithos::ERootKind FLithosRegistry::GetRootKind(FName Root) const
{
	const FRootInfo* Info = Roots.FindByPredicate([Root](const FRootInfo& I) { return I.Name == Root; });
	return Info ? Info->Kind : Lithos::ERootKind::Core;
}

int32 FLithosRegistry::GetRootPriority(FName Root) const
{
	const FRootInfo* Info = Roots.FindByPredicate([Root](const FRootInfo& I) { return I.Name == Root; });
	return Info ? Info->Priority : 0;
}

int32 FLithosRegistry::AddRootDirectory(FName Root, int32 Priority, const FString& Directory)
{
	AddRoot(Root, Priority);
	Roots.FindByPredicate([Root](const FRootInfo& Info) { return Info.Name == Root; })->Directory = Directory;
	return ScanDirectory(Root, Directory);
}

int32 FLithosRegistry::ScanDirectory(FName Root, const FString& Directory)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Lithos::Scan);
	const double ScanStart = FPlatformTime::Seconds();
	int32 Count = 0;
	FString NormalizedDirectory = Directory;
	FPaths::NormalizeDirectoryName(NormalizedDirectory);
	for (const TPair<FName, FLithosTypeDesc>& Pair : Types)
	{
		const FString TypeDirectory = FPaths::Combine(Directory, Pair.Value.Folder);
		TArray<FString> Files;
		IFileManager::Get().FindFilesRecursive(Files, *TypeDirectory, TEXT("*.jsonc"), true, false);
		Files.Sort();
		for (const FString& File : Files)
		{
			FString Text;
			if (!FFileHelper::LoadFileToString(Text, *File))
			{
				FLithosError& LoadError = LoadErrors.AddDefaulted_GetRef();
				LoadError.File = File;
				LoadError.Message = TEXT("could not read the file");
				continue;
			}
			FString Relative = File;
			FPaths::NormalizeFilename(Relative);
			FPaths::MakePathRelativeTo(Relative, *(NormalizedDirectory / TEXT("")));
			AddSource(Root, Relative, Text, File);
			++Count;
		}
	}

	TArray<FString> TextFiles;
	IFileManager::Get().FindFiles(TextFiles, *(FPaths::Combine(Directory, Lithos::TextFolder) / TEXT("*.jsonc")), true, false);
	TextFiles.Sort();
	for (const FString& Name : TextFiles)
	{
		const FString File = FPaths::Combine(Directory, Lithos::TextFolder, Name);
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *File))
		{
			FLithosError& LoadError = LoadErrors.AddDefaulted_GetRef();
			LoadError.File = File;
			LoadError.Message = TEXT("could not read the file");
			continue;
		}
		AddSource(Root, FString(Lithos::TextFolder) / Name, Text, File);
		++Count;
	}
	PendingScanSeconds += FPlatformTime::Seconds() - ScanStart;
	return Count;
}

bool FLithosRegistry::AddSource(FName Root, const FString& RelativePath, const FString& Text, const FString& DisplayFile)
{
	if (!RelativePath.EndsWith(Lithos::Extension, ESearchCase::IgnoreCase))
	{
		return false;
	}
	const FString Normalized = RelativePath.Replace(TEXT("\\"), TEXT("/"));
	FString FirstFolder;
	if (!Normalized.Split(TEXT("/"), &FirstFolder, nullptr))
	{
		return false;
	}
	if (FirstFolder.Equals(Lithos::TextFolder, ESearchCase::IgnoreCase))
	{
		if (Normalized.Find(TEXT("/"), ESearchCase::CaseSensitive, ESearchDir::FromEnd) != FirstFolder.Len())
		{
			return false;
		}
		if (!Roots.ContainsByPredicate([Root](const FRootInfo& Info) { return Info.Name == Root; }))
		{
			AddRoot(Root, 0);
		}
		FSource& TextSource = Sources.AddDefaulted_GetRef();
		TextSource.Root = Root;
		TextSource.bText = true;
		TextSource.RelativePath = Normalized;
		TextSource.DisplayFile = DisplayFile.IsEmpty() ? Normalized : DisplayFile;
		TextSource.Text = Text;
		return true;
	}
	FName TypeName;
	for (const TPair<FName, FLithosTypeDesc>& Pair : Types)
	{
		if (Pair.Value.Folder.Equals(FirstFolder, ESearchCase::IgnoreCase))
		{
			TypeName = Pair.Key;
			break;
		}
	}
	if (TypeName.IsNone())
	{
		return false;
	}
	if (!Roots.ContainsByPredicate([Root](const FRootInfo& Info) { return Info.Name == Root; }))
	{
		AddRoot(Root, 0);
	}
	FSource& Source = Sources.AddDefaulted_GetRef();
	Source.Root = Root;
	Source.TypeName = TypeName;
	Source.RelativePath = Normalized;
	Source.DisplayFile = DisplayFile.IsEmpty() ? Normalized : DisplayFile;
	Source.Text = Text;
	return true;
}

void FLithosRegistry::Clear()
{
	LoadErrors.Empty();
	Sources.Empty();
	Records.Empty();
	Definitions.Empty();
	TextTables.Empty();
	Errors.Empty();
	Warnings.Empty();
	PendingScanSeconds = 0.0;
	LoadReport = FLithosLoadReport();
}

void FLithosRegistry::Rebuild()
{
	Sources.Empty();
	LoadErrors.Empty();
	PendingScanSeconds = 0.0;
	const TArray<FRootInfo> Snapshot = Roots;
	for (const FRootInfo& Info : Snapshot)
	{
		if (!Info.Directory.IsEmpty())
		{
			ScanDirectory(Info.Name, Info.Directory);
		}
	}
	Build();
}

TArray<FLithosKey> FLithosRegistry::Reload()
{
	auto Fingerprints = [this]()
	{
		TMap<FLithosKey, FString> Result;
		for (const TPair<FLithosKey, FLithosRecord>& Pair : Records)
		{
			const FLithosRecord& Record = Pair.Value;
			Result.Add(Pair.Key, FString::Printf(TEXT("%s|%d|%d|%s"), *Record.TypeName.ToString(), Record.bAbstract ? 1 : 0,
				Definitions.Contains(Pair.Key) ? 1 : 0, *Lithos::ToJsonText(Record.Merged)));
			// A layer added or removed counts as a change even when the effective content is the same.
			Result[Pair.Key] += FString::Printf(TEXT("|%d"), Record.Layers.Num());
		}
		return Result;
	};

	const TMap<FLithosKey, FString> Before = Fingerprints();
	Rebuild();
	const TMap<FLithosKey, FString> After = Fingerprints();

	TArray<FLithosKey> Changed;
	for (const TPair<FLithosKey, FString>& Pair : After)
	{
		const FString* Old = Before.Find(Pair.Key);
		if (!Old || *Old != Pair.Value)
		{
			Changed.Add(Pair.Key);
		}
	}
	for (const TPair<FLithosKey, FString>& Pair : Before)
	{
		if (!After.Contains(Pair.Key))
		{
			Changed.Add(Pair.Key);
		}
	}
	Changed.Sort([](const FLithosKey& A, const FLithosKey& B) { return A.LexicalLess(B); });
	if (Changed.Num() > 0)
	{
		ReloadedDelegate.Broadcast(Changed);
	}
	return Changed;
}

void FLithosRegistry::AddError(const FString& File, int32 Line, FName Record, const FString& Message)
{
	FLithosError& Error = Errors.AddDefaulted_GetRef();
	Error.File = File;
	Error.Line = Line;
	Error.Record = Record.IsNone() ? FString() : Record.ToString();
	Error.Message = Message;
}

void FLithosRegistry::LogErrors() const
{
	for (const FLithosError& Error : Errors)
	{
		UE_LOG(LogLithos, Error, TEXT("%s"), *Error.ToString());
	}
}

float FLithosRegistry::GetLoadWarnMs() const
{
	return LoadWarnMsOverride.IsSet() ? LoadWarnMsOverride.GetValue() : CVarLithosLoadWarnMs.GetValueOnAnyThread();
}

FString FLithosLoadReport::Summary() const
{
	return FString::Printf(TEXT("Loaded %d records (%d built, %d errors) from %d files + %d text files, %lld bytes, in %.1f ms: read %.1f, parse %.1f, merge %.1f, build %.1f"),
		Records, Definitions, Errors, RecordFiles, TextFiles, Bytes, TotalMs, ScanMs, ParseMs, MergeMs, BuildMs);
}

TArray<FString> FLithosLoadReport::Lines() const
{
	TArray<FString> Result;
	Result.Add(Summary());
	if (Slowest.Num() > 0)
	{
		TArray<FString> Parts;
		for (const TPair<FName, double>& Pair : Slowest)
		{
			Parts.Add(FString::Printf(TEXT("%s %.2f ms"), *Pair.Key.ToString(), Pair.Value));
		}
		Result.Add(TEXT("Slowest records: ") + FString::Join(Parts, TEXT(", ")));
	}
	if (EngineTextKeys > 0)
	{
		Result.Add(FString::Printf(TEXT("Engine text: %d keys in %.1f ms (push %.1f)"), EngineTextKeys, EngineTextMs, EngineTextPushMs));
	}
	return Result;
}

bool FLithosRegistry::Build()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Lithos::Build);
	const double BuildStart = FPlatformTime::Seconds();
	double ParseEnd = 0.0;
	double MergeEnd = 0.0;
	/** Seconds spent on each record across the three stages. */
	TMap<FLithosKey, double> RecordSeconds;

	Records.Empty();
	Definitions.Empty();
	TextTables.Empty();
	Errors = LoadErrors;
	Warnings.Empty();

	auto PriorityOf = [this](FName Root)
	{
		const FRootInfo* Info = Roots.FindByPredicate([Root](const FRootInfo& I) { return I.Name == Root; });
		return Info ? Info->Priority : 0;
	};
	auto RootIndexOf = [this](FName Root)
	{
		return Roots.IndexOfByPredicate([Root](const FRootInfo& I) { return I.Name == Root; });
	};

	// Stage 1: parse every file into a record. Lower root priority first (equal priority: the root added first), then path, so error
	// order is stable and a later layer is always parsed after the layer it may replace.
	TArray<const FSource*> Ordered;
	for (const FSource& Source : Sources)
	{
		if (!Source.bText)
		{
			Ordered.Add(&Source);
		}
	}
	Ordered.StableSort([&](const FSource& A, const FSource& B)
	{
		const int32 PA = PriorityOf(A.Root);
		const int32 PB = PriorityOf(B.Root);
		if (PA != PB)
		{
			return PA < PB;
		}
		const int32 IA = RootIndexOf(A.Root);
		const int32 IB = RootIndexOf(B.Root);
		return IA != IB ? IA < IB : A.RelativePath < B.RelativePath;
	});

	for (const FSource* Source : Ordered)
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(Lithos::Parse);
		const double ParseStart = FPlatformTime::Seconds();
		TOptional<FLithosKey> TimedKey;
		ON_SCOPE_EXIT
		{
			if (TimedKey.IsSet())
			{
				RecordSeconds.FindOrAdd(TimedKey.GetValue()) += FPlatformTime::Seconds() - ParseStart;
			}
		};
		const FLithosTypeDesc& Type = Types.FindChecked(Source->TypeName);
		FString Folder, Subfolder, IdString, Error;
		if (!Lithos::SplitPath(Source->RelativePath, Folder, Subfolder, IdString, Error))
		{
			AddError(Source->DisplayFile, 0, NAME_None, Error);
			continue;
		}
		const FName ID(*IdString);
		const FLithosKey Key(Source->TypeName, ID);
		TimedKey = Key;

		FRockJsonNode Root;
		if (!Lithos::ParseJsonc(Source->Text, FName(*Source->DisplayFile), Root, Errors))
		{
			// The parser reports file and line; tag the record name onto what it just added.
			for (FLithosError& E : Errors)
			{
				if (E.File == Source->DisplayFile && E.Record.IsEmpty())
				{
					E.Record = IdString;
				}
			}
			continue;
		}

		// "Patch": true merges this file onto the record of the layer below instead of replacing it (T-1057).
		bool bPatch = false;
		if (const FRockJsonNode* PatchField = Root.FindField(Lithos::KeyPatch))
		{
			if (PatchField->Type != FRockJsonNode::EType::Bool)
			{
				AddError(Source->DisplayFile, PatchField->Line, ID, TEXT("Patch must be true or false"));
				continue;
			}
			bPatch = PatchField->bBool;
			Root.RemoveField(Lithos::KeyPatch);
		}

		// A Mod or User root replaces (or patches) the record of a lower root; anything else with the same ID is an error (T-1056).
		const Lithos::ERootKind NewKind = GetRootKind(Source->Root);
		if (bPatch && !Lithos::CanReplace(NewKind))
		{
			AddError(Source->DisplayFile, 0, ID, FString::Printf(TEXT("Patch is only allowed in a Mod or User root; root %s is a Core or Plugin root"), *Source->Root.ToString()));
			continue;
		}
		const FLithosRecord* Existing = Records.Find(Key);
		if (bPatch && !Existing)
		{
			AddError(Source->DisplayFile, 0, ID, FString::Printf(TEXT("Patch has nothing to patch: no record \"%s\" of type %s in a lower root"), *IdString, *Source->TypeName.ToString()));
			continue;
		}
		TArray<FLithosLayer> LowerLayers;
		FString ModOverModWarning;
		if (Existing)
		{
			if (!Lithos::CanReplace(NewKind) || Existing->Root == Source->Root)
			{
				AddError(Source->DisplayFile, 0, ID, FString::Printf(TEXT("duplicate ID \"%s\" in type %s, already defined by %s (root %s, this file is root %s); an ID is the file name and is unique per type, in any folder"),
					*IdString, *Source->TypeName.ToString(), *Existing->SourceFile, *Existing->Root.ToString(), *Source->Root.ToString()));
				continue;
			}
			LowerLayers = Existing->Layers;
			if (!bPatch && NewKind == Lithos::ERootKind::Mod && GetRootKind(Existing->Root) == Lithos::ERootKind::Mod)
			{
				ModOverModWarning = FString::Printf(TEXT("mod %s replaces record \"%s\" (type %s) of mod %s (%s); the later mod wins"),
					*Source->Root.ToString(), *IdString, *Source->TypeName.ToString(), *Existing->Root.ToString(), *Existing->SourceFile);
			}
		}

		// A patch starts from the record below (its Own, parent and text keys) and the file's content is merged on at the end.
		FLithosRecord Record;
		if (bPatch)
		{
			Record = *Existing;
		}
		Record.ID = ID;
		Record.TypeName = Source->TypeName;
		Record.Folder = Subfolder;
		Record.Root = Source->Root;
		Record.SourceFile = Source->DisplayFile;
		Record.bPatch = bPatch;
		Record.Layers = MoveTemp(LowerLayers);
		Record.Layers.Add({ Source->Root, Source->DisplayFile, bPatch });
		bool bHeaderOk = true;
		if (const FRockJsonNode* Extends = Root.FindField(Lithos::KeyExtends))
		{
			if (Extends->Type != FRockJsonNode::EType::String || Extends->String.IsEmpty())
			{
				AddError(Source->DisplayFile, Extends->Line, ID, TEXT("Extends must be the ID of a record, as a string"));
				bHeaderOk = false;
			}
			else if (bPatch && FName(*Extends->String) != Record.Parent)
			{
				AddError(Source->DisplayFile, Extends->Line, ID, FString::Printf(TEXT("Patch together with a different Extends: the patched record %s; a patch cannot change its parent"),
					Record.Parent.IsNone() ? TEXT("has no Extends") : *FString::Printf(TEXT("extends \"%s\""), *Record.Parent.ToString())));
				bHeaderOk = false;
			}
			else
			{
				Record.Parent = FName(*Extends->String);
				Record.ParentLine = Extends->Line;
			}
		}
		if (const FRockJsonNode* Abstract = Root.FindField(Lithos::KeyAbstract))
		{
			if (Abstract->Type != FRockJsonNode::EType::Bool)
			{
				AddError(Source->DisplayFile, Abstract->Line, ID, TEXT("Abstract must be true or false"));
				bHeaderOk = false;
			}
			else
			{
				Record.bAbstract = Abstract->bBool;
			}
		}
		if (const FRockJsonNode* TextKeys = Root.FindField(Lithos::KeyTextKeys))
		{
			if (!TextKeys->IsObject())
			{
				AddError(Source->DisplayFile, TextKeys->Line, ID, TEXT("TextKeys must be an object of text field to key, e.g. { \"DisplayName\": \"Weapon.Shared.Rifle\" }"));
				bHeaderOk = false;
			}
			else
			{
				for (int32 Index = 0; Index < TextKeys->Keys.Num(); ++Index)
				{
					const FString& FieldName = TextKeys->Keys[Index];
					const FRockJsonNode& KeyNode = TextKeys->Items[Index];
					if (!Type.TextFields.Contains(FName(*FieldName)))
					{
						AddError(Source->DisplayFile, KeyNode.Line, ID, FString::Printf(TEXT("TextKeys names \"%s\", which is not a text field of %s"), *FieldName, *Type.TypeName.ToString()));
						bHeaderOk = false;
					}
					else if (KeyNode.Type != FRockJsonNode::EType::String || KeyNode.String.IsEmpty())
					{
						AddError(Source->DisplayFile, KeyNode.Line, ID, FString::Printf(TEXT("TextKeys \"%s\" must be a text key as a non-empty string"), *FieldName));
						bHeaderOk = false;
					}
					else
					{
						Record.OwnTextKeys.Add(FName(*FieldName), FName(*KeyNode.String));
					}
				}
			}
		}
		if (!bHeaderOk)
		{
			continue;
		}
		Root.RemoveField(Lithos::KeyExtends);
		Root.RemoveField(Lithos::KeyAbstract);
		Root.RemoveField(Lithos::KeyTextKeys);
		Root.RemoveField(Lithos::KeySchema);
		if (bPatch)
		{
			Lithos::MergeRecordJson(Type.Struct, Record.Own, Root);
		}
		else
		{
			Record.Own = MoveTemp(Root);
		}
		Records.Add(Key, MoveTemp(Record));
		if (!ModOverModWarning.IsEmpty())
		{
			FLithosError& Warning = Warnings.AddDefaulted_GetRef();
			Warning.File = Source->DisplayFile;
			Warning.Record = IdString;
			Warning.Message = ModOverModWarning;
		}
	}

	ParseEnd = FPlatformTime::Seconds();

	// Stage 2: merge each record over its parents.
	BuildTextTables();
	TArray<FLithosKey> Keys;
	Records.GetKeys(Keys);
	Keys.Sort([](const FLithosKey& A, const FLithosKey& B) { return A.LexicalLess(B); });

	TSet<FLithosKey> Ok, Failed;
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(Lithos::Merge);
		for (const FLithosKey& Key : Keys)
		{
			const double MergeStart = FPlatformTime::Seconds();
			TArray<FLithosKey> Chain;
			ResolveMerged(Key, Chain, Ok, Failed);
			RecordSeconds.FindOrAdd(Key) += FPlatformTime::Seconds() - MergeStart;
		}
	}
	MergeEnd = FPlatformTime::Seconds();

	// Stage 3: build a definition from every concrete record that merged.
	TRACE_CPUPROFILER_EVENT_SCOPE(Lithos::BuildDefinitions);
	for (const FLithosKey& Key : Keys)
	{
		const FName ID = Key.ID;
		FLithosRecord& Record = Records.FindChecked(Key);
		if (Record.bAbstract || !Ok.Contains(Key))
		{
			continue;
		}
		const double DefinitionStart = FPlatformTime::Seconds();
		ON_SCOPE_EXIT { RecordSeconds.FindOrAdd(Key) += FPlatformTime::Seconds() - DefinitionStart; };
		const FLithosTypeDesc& Type = Types.FindChecked(Record.TypeName);
		TSharedRef<FStructOnScope> Definition = MakeShared<FStructOnScope>(Type.Struct);
		if (!Lithos::ConvertNodeToStruct(Record.Merged, Type.Struct, Definition->GetStructMemory(), ID.ToString(), Errors, AssetResolver.Get()))
		{
			continue;
		}
		// Every type gets its declared curve inputs checked (T-1172), whether or not it has a bake step.
		FLithosBakeErrors BakeErrors;
		Lithos::CheckDeclaredValueInputs(Type.Struct, Definition->GetStructMemory(), BakeErrors.Messages);
		if (Type.Bake)
		{
			Type.Bake(*this, Record, Definition->GetStructMemory(), BakeErrors);
		}
		if (BakeErrors.Messages.Num() > 0)
		{
			for (const FString& Message : BakeErrors.Messages)
			{
				AddError(Record.SourceFile, Record.Merged.Line, ID, Message);
			}
			continue;
		}
		Definitions.Add(Key, Definition);
	}

	const double BuildEnd = FPlatformTime::Seconds();
	FLithosLoadReport Report;
	Report.ScanMs = PendingScanSeconds * 1000.0;
	PendingScanSeconds = 0.0;
	Report.ParseMs = (ParseEnd - BuildStart) * 1000.0;
	Report.MergeMs = (MergeEnd - ParseEnd) * 1000.0;
	Report.BuildMs = (BuildEnd - MergeEnd) * 1000.0;
	Report.TotalMs = Report.ScanMs + Report.ParseMs + Report.MergeMs + Report.BuildMs;
	for (const FSource& Source : Sources)
	{
		(Source.bText ? Report.TextFiles : Report.RecordFiles)++;
		Report.Bytes += FTCHARToUTF8_Convert::ConvertedLength(*Source.Text, Source.Text.Len());
	}
	Report.Records = Records.Num();
	Report.Definitions = Definitions.Num();
	Report.Errors = Errors.Num();
	RecordSeconds.ValueSort([](double A, double B) { return A > B; });
	for (const TPair<FLithosKey, double>& Pair : RecordSeconds)
	{
		if (Report.Slowest.Num() >= 5)
		{
			break;
		}
		Report.Slowest.Emplace(FName(*Pair.Key.ToString()), Pair.Value * 1000.0);
	}
	PublishEngineText(Report);
	LoadReport = MoveTemp(Report);

	for (const FString& Line : LoadReport.Lines())
	{
		UE_LOG(LogLithos, Log, TEXT("%s"), *Line);
	}
	for (const FLithosError& Warning : Warnings)
	{
		UE_LOG(LogLithos, Warning, TEXT("%s"), *Warning.ToString());
	}
	const float BudgetMs = GetLoadWarnMs();
	if (BudgetMs > 0.f)
	{
		TArray<FString> Over;
		auto Check = [&](const TCHAR* Name, double Ms)
		{
			if (Ms > BudgetMs)
			{
				Over.Add(FString::Printf(TEXT("%s %.1f ms"), Name, Ms));
			}
		};
		Check(TEXT("total"), LoadReport.TotalMs);
		Check(TEXT("read"), LoadReport.ScanMs);
		Check(TEXT("parse"), LoadReport.ParseMs);
		Check(TEXT("merge"), LoadReport.MergeMs);
		Check(TEXT("build"), LoadReport.BuildMs);
		if (Over.Num() > 0)
		{
			const FString Slowest = LoadReport.Slowest.Num() > 0 ? LoadReport.Slowest[0].Key.ToString() : FString(TEXT("none"));
			UE_LOG(LogLithos, Warning, TEXT("Lithos load is over the %.0f ms budget (Lithos.LoadWarnMs): %s. %d records, slowest %s"),
				BudgetMs, *FString::Join(Over, TEXT(", ")), LoadReport.Records, *Slowest);
		}
	}

	return Errors.Num() == 0;
}

bool FLithosRegistry::ResolveMerged(const FLithosKey& Key, TArray<FLithosKey>& Chain, TSet<FLithosKey>& Ok, TSet<FLithosKey>& Failed)
{
	if (Ok.Contains(Key))
	{
		return true;
	}
	if (Failed.Contains(Key))
	{
		return false;
	}
	const FName ID = Key.ID;
	FLithosRecord& Record = Records.FindChecked(Key);
	if (Chain.Contains(Key))
	{
		FString Path;
		for (const FLithosKey& Link : Chain)
		{
			Path += Link.ID.ToString() + TEXT(" -> ");
		}
		AddError(Record.SourceFile, Record.ParentLine, ID, FString::Printf(TEXT("Extends cycle: %s%s"), *Path, *ID.ToString()));
		Failed.Add(Key);
		return false;
	}

	// An entry's "Base" names a record of the type registered for the entry's struct (T-1013). That record is merged first, on demand,
	// so a weapon is always done before the item that uses it; a base that cannot be used fails this record.
	bool bBaseFailed = false;
	const Lithos::FBaseLayerResolver ResolveBase = [&](const UScriptStruct* EntryStruct, const FRockJsonNode& BaseNode, FRockJsonNode& OutLayer)
	{
		auto Fail = [&](const FString& Message)
		{
			AddError(BaseNode.File.ToString(), BaseNode.Line, ID, Message);
			bBaseFailed = true;
			return false;
		};
		if (BaseNode.Type != FRockJsonNode::EType::String || BaseNode.String.IsEmpty())
		{
			return Fail(TEXT("Base must be the ID of a record, as a string"));
		}
		// The type registered for the entry's struct: an exact match first, then a type whose struct the entry derives from; the first by name.
		FName BaseType;
		bool bExact = false;
		for (const TPair<FName, FLithosTypeDesc>& Pair : Types)
		{
			const bool bThisExact = Pair.Value.Struct == EntryStruct;
			const bool bMatches = bThisExact || (Pair.Value.Struct && EntryStruct->IsChildOf(Pair.Value.Struct));
			if (bMatches && (BaseType.IsNone() || (bThisExact && !bExact) || (bThisExact == bExact && Pair.Key.LexicalLess(BaseType))))
			{
				BaseType = Pair.Key;
				bExact = bThisExact;
			}
		}
		if (BaseType.IsNone())
		{
			return Fail(FString::Printf(TEXT("Base \"%s\": %s is not the struct of any registered record type, so there is no record for Base to name"), *BaseNode.String, *EntryStruct->GetName()));
		}
		const FLithosKey BaseKey(BaseType, FName(*BaseNode.String));
		if (!Records.Contains(BaseKey))
		{
			FString Hint;
			for (const FName OtherType : GetTypeNames())
			{
				if (OtherType != BaseType && Records.Contains(FLithosKey(OtherType, BaseKey.ID)))
				{
					Hint = FString::Printf(TEXT(" (there is a %s of that name; Base names a record of type %s)"), *OtherType.ToString(), *BaseType.ToString());
					break;
				}
			}
			return Fail(FString::Printf(TEXT("Base \"%s\", which does not exist in type %s%s"), *BaseNode.String, *BaseType.ToString(), *Hint));
		}
		Chain.Add(Key);
		const bool bBaseOk = ResolveMerged(BaseKey, Chain, Ok, Failed);
		Chain.Pop();
		if (!bBaseOk)
		{
			return Fail(FString::Printf(TEXT("Base \"%s\" (type %s) has errors of its own, see above"), *BaseNode.String, *BaseType.ToString()));
		}
		OutLayer = Records.FindChecked(BaseKey).Merged;
		return true;
	};
	const FLithosTypeDesc* RecordType = Types.Find(Record.TypeName);

	if (Record.Parent.IsNone())
	{
		Record.Merged = Record.Own;
		if (RecordType)
		{
			Lithos::ExpandEntryBases(RecordType->Struct, Record.Merged, ResolveBase);
		}
		if (bBaseFailed)
		{
			Failed.Add(Key);
			return false;
		}
		Record.TextKeys = Record.OwnTextKeys;
		Ok.Add(Key);
		return true;
	}

	// Extends names a record of the same type; the same name in another type is a different record.
	const FLithosKey ParentKey(Record.TypeName, Record.Parent);
	const FLithosRecord* Parent = Records.Find(ParentKey);
	if (!Parent)
	{
		FString Hint;
		for (const FName OtherType : GetTypeNames())
		{
			if (OtherType != Record.TypeName && Records.Contains(FLithosKey(OtherType, Record.Parent)))
			{
				Hint = FString::Printf(TEXT(" (there is a %s of that name; Extends names a record of the same type)"), *OtherType.ToString());
				break;
			}
		}
		AddError(Record.SourceFile, Record.ParentLine, ID, FString::Printf(TEXT("Extends \"%s\", which does not exist in type %s%s"), *Record.Parent.ToString(), *Record.TypeName.ToString(), *Hint));
		Failed.Add(Key);
		return false;
	}

	Chain.Add(Key);
	const bool bParentOk = ResolveMerged(ParentKey, Chain, Ok, Failed);
	Chain.Pop();
	if (!bParentOk)
	{
		Failed.Add(Key);
		return false;
	}

	// Records may have been re-hashed by nothing here (no adds), so references stay valid.
	FLithosRecord& ParentRecord = Records.FindChecked(ParentKey);
	Record.Merged = ParentRecord.Merged;
	Lithos::MergeRecordJson(RecordType ? RecordType->Struct : nullptr, Record.Merged, Record.Own, &ResolveBase);
	if (RecordType)
	{
		Lithos::ExpandEntryBases(RecordType->Struct, Record.Merged, ResolveBase);
	}
	if (bBaseFailed)
	{
		Failed.Add(Key);
		return false;
	}
	Record.TextKeys = ParentRecord.TextKeys;
	for (const TPair<FName, FName>& Pair : Record.OwnTextKeys)
	{
		Record.TextKeys.Add(Pair.Key, Pair.Value);
	}
	Ok.Add(Key);
	return true;
}

const void* FLithosRegistry::FindDefinitionRaw(FName TypeName, FName ID, const UScriptStruct* Struct) const
{
	const TSharedPtr<FStructOnScope>* Found = Definitions.Find(FLithosKey(TypeName, ID));
	if (!Found || (*Found)->GetStruct() != Struct)
	{
		return nullptr;
	}
	return (*Found)->GetStructMemory();
}

const void* FLithosRegistry::FindDefinitionByStruct(FName ID, const UScriptStruct* Struct) const
{
	const void* Result = nullptr;
	FName FirstType;
	for (const TPair<FName, FLithosTypeDesc>& Pair : Types)
	{
		if (Pair.Value.Struct != Struct)
		{
			continue;
		}
		if (const void* Found = FindDefinitionRaw(Pair.Key, ID, Struct))
		{
			if (!Result || Pair.Key.LexicalLess(FirstType))
			{
				Result = Found;
				FirstType = Pair.Key;
			}
		}
	}
	return Result;
}

TArray<FName> FLithosRegistry::GetIDs(FName TypeName) const
{
	TArray<FName> Out;
	for (const TPair<FLithosKey, TSharedPtr<FStructOnScope>>& Pair : Definitions)
	{
		if (Pair.Key.Type == TypeName)
		{
			Out.Add(Pair.Key.ID);
		}
	}
	Out.Sort([](const FName& A, const FName& B) { return A.ToString() < B.ToString(); });
	return Out;
}

TArray<FLithosKey> FLithosRegistry::GetRecordKeys() const
{
	TArray<FLithosKey> Out;
	Records.GetKeys(Out);
	Out.Sort([](const FLithosKey& A, const FLithosKey& B) { return A.LexicalLess(B); });
	return Out;
}

void FLithosRegistry::BuildTextTables()
{
	auto PriorityOf = [this](FName Root)
	{
		const FRootInfo* Info = Roots.FindByPredicate([Root](const FRootInfo& I) { return I.Name == Root; });
		return Info ? Info->Priority : 0;
	};

	for (const FSource& Source : Sources)
	{
		if (!Source.bText)
		{
			continue;
		}
		const FString Culture = FPaths::GetBaseFilename(Source.RelativePath);
		if (!Lithos::IsValidSegment(Culture))
		{
			AddError(Source.DisplayFile, 0, NAME_None, FString::Printf(TEXT("\"%s\" is not a language name (use the culture, e.g. en.jsonc or pt-BR.jsonc)"), *Culture));
			continue;
		}
		const FString CultureKey = Culture.ToLower();
		if (TextTables.ContainsByPredicate([&](const FTextTable& T) { return T.Root == Source.Root && T.Culture == CultureKey; }))
		{
			AddError(Source.DisplayFile, 0, NAME_None, FString::Printf(TEXT("a second %s text file in root %s"), *Culture, *Source.Root.ToString()));
			continue;
		}
		FRockJsonNode Parsed;
		if (!Lithos::ParseJsonc(Source.Text, FName(*Source.DisplayFile), Parsed, Errors))
		{
			continue;
		}
		FTextTable Table;
		Table.Root = Source.Root;
		Table.Priority = PriorityOf(Source.Root);
		Table.Culture = CultureKey;
		Table.File = Source.DisplayFile;
		for (int32 Index = 0; Index < Parsed.Keys.Num(); ++Index)
		{
			const FRockJsonNode& Value = Parsed.Items[Index];
			if (Parsed.Keys[Index].IsEmpty())
			{
				AddError(Source.DisplayFile, Value.Line, NAME_None, TEXT("a text key cannot be empty"));
			}
			else if (Value.Type != FRockJsonNode::EType::String)
			{
				AddError(Source.DisplayFile, Value.Line, NAME_None, FString::Printf(TEXT("text for \"%s\" must be a string, not %s"), *Parsed.Keys[Index], FRockJsonNode::TypeName(Value.Type)));
			}
			else
			{
				Table.Strings.Add(FName(*Parsed.Keys[Index]), Value.String);
			}
		}
		TextTables.Add(MoveTemp(Table));
	}
	TextTables.StableSort([](const FTextTable& A, const FTextTable& B)
	{
		return A.Priority != B.Priority ? A.Priority > B.Priority : A.Root.LexicalLess(B.Root);
	});
}

bool FLithosRegistry::TryFindString(FName Key, const TArray<FString>& Cultures, FString& OutString) const
{
	for (const FString& Culture : Cultures)
	{
		for (const FTextTable& Table : TextTables)
		{
			if (Table.Culture.Equals(Culture, ESearchCase::IgnoreCase))
			{
				if (const FString* Found = Table.Strings.Find(Key))
				{
					OutString = *Found;
					return true;
				}
			}
		}
	}
	return false;
}

FText FLithosRegistry::FindText(FName Key, const TArray<FString>& Cultures) const
{
	TArray<FString> Order = Cultures;
	Order.Add(DefaultCulture);
	FString Found;
	if (TryFindString(Key, Order, Found))
	{
		// Runtime-loaded text has no localization key or namespace of its own; it is shown as written.
		return FText::AsCultureInvariant(MoveTemp(Found));
	}
	return FText::AsCultureInvariant(FString::Printf(TEXT("[%s]"), *Key.ToString()));
}

FText FLithosRegistry::FindText(FName Key) const
{
	if (EngineText.IsValid() && !Key.IsNone()
		&& TextTables.ContainsByPredicate([Key](const FTextTable& Table) { return Table.Strings.Contains(Key); }))
	{
		// Table text looks its source string up live and its display string in the localization manager's live table, so a copy kept
		// anywhere follows a language change and a reload (T-1188).
		return FText::FromStringTable(EngineText->GetTableId(), Key.ToString(), EStringTableLoadingPolicy::Find);
	}
	FInternationalization& I18N = FInternationalization::Get();
	return FindText(Key, I18N.GetPrioritizedCultureNames(I18N.GetCurrentLanguage()->GetName()));
}

void FLithosRegistry::EnableEngineText(FName TableId)
{
	if (TableId.IsNone() || (EngineText.IsValid() && EngineText->GetTableId() == TableId))
	{
		return;
	}
	EngineText.Reset();
	EngineText = MakeShared<Lithos::EngineText::FState>(TableId);
}

FName FLithosRegistry::GetEngineTextTable() const
{
	return EngineText.IsValid() ? EngineText->GetTableId() : NAME_None;
}

void FLithosRegistry::PublishEngineText(FLithosLoadReport& Report)
{
	if (!EngineText.IsValid())
	{
		return;
	}
	TRACE_CPUPROFILER_EVENT_SCOPE(Lithos::EngineText);
	const double Start = FPlatformTime::Seconds();
	TSharedRef<Lithos::EngineText::FSnapshot> Snapshot = MakeShared<Lithos::EngineText::FSnapshot>();
	// TextTables is sorted highest priority first, so the first table of a culture that has a key is the winner.
	for (const FTextTable& Table : TextTables)
	{
		TMap<FString, FString>& Culture = Snapshot->Cultures.FindOrAdd(Table.Culture);
		for (const TPair<FName, FString>& Pair : Table.Strings)
		{
			const FString Key = Pair.Key.ToString();
			if (!Culture.Contains(Key))
			{
				Culture.Add(Key, Pair.Value);
			}
			Snapshot->SourceStrings.Add(Key);
		}
	}
	const TMap<FString, FString>* Default = Snapshot->Cultures.Find(DefaultCulture.ToLower());
	for (TPair<FString, FString>& Pair : Snapshot->SourceStrings)
	{
		const FString* Found = Default ? Default->Find(Pair.Key) : nullptr;
		Pair.Value = Found ? *Found : FString::Printf(TEXT("[%s]"), *Pair.Key);
	}
	Report.EngineTextPushMs = EngineText->Publish(Snapshot, Report.EngineTextKeys);
	Report.EngineTextMs = (FPlatformTime::Seconds() - Start) * 1000.0;
}

TArray<FString> FLithosRegistry::GetTextCultures() const
{
	TArray<FString> Out;
	for (const FTextTable& Table : TextTables)
	{
		Out.AddUnique(Table.Culture);
	}
	Out.Sort();
	return Out;
}

TArray<FName> FLithosRegistry::GetMissingText() const
{
	TArray<FName> Missing;
	const TArray<FString> Default = { DefaultCulture };
	for (const FLithosKey& RecordKey : GetRecordKeys())
	{
		if (!Definitions.Contains(RecordKey))
		{
			continue;
		}
		const FLithosTypeDesc& Type = Types.FindChecked(RecordKey.Type);
		for (const FName Field : Type.TextFields)
		{
			const FName Key = GetTextKey(RecordKey.Type, RecordKey.ID, Field);
			FString Unused;
			if (!TryFindString(Key, Default, Unused))
			{
				Missing.AddUnique(Key);
			}
		}
	}
	Missing.Sort([](const FName& A, const FName& B) { return A.ToString() < B.ToString(); });
	return Missing;
}

namespace LithosRegistryPrivate
{
	void SortIssues(TArray<FLithosTextIssue>& Issues)
	{
		Issues.Sort([](const FLithosTextIssue& A, const FLithosTextIssue& B)
		{
			return A.File != B.File ? A.File < B.File : A.Key.ToString() < B.Key.ToString();
		});
	}
}
using namespace LithosRegistryPrivate;

TArray<FLithosTextIssue> FLithosRegistry::GetUnusedText() const
{
	TSet<FName> Used;
	for (const TPair<FLithosKey, TSharedPtr<FStructOnScope>>& Pair : Definitions)
	{
		const FLithosTypeDesc& Type = Types.FindChecked(Pair.Key.Type);
		for (const FName Field : Type.TextFields)
		{
			Used.Add(GetTextKey(Pair.Key.Type, Pair.Key.ID, Field));
		}
	}
	TArray<FLithosTextIssue> Out;
	for (const FTextTable& Table : TextTables)
	{
		for (const TPair<FName, FString>& String : Table.Strings)
		{
			if (!Used.Contains(String.Key))
			{
				Out.Add({ String.Key, Table.Culture, Table.File });
			}
		}
	}
	SortIssues(Out);
	return Out;
}

TArray<FLithosTextIssue> FLithosRegistry::GetUntranslatedText() const
{
	TSet<FName> InDefault;
	for (const FTextTable& Table : TextTables)
	{
		if (Table.Culture.Equals(DefaultCulture, ESearchCase::IgnoreCase))
		{
			for (const TPair<FName, FString>& String : Table.Strings)
			{
				InDefault.Add(String.Key);
			}
		}
	}
	TArray<FLithosTextIssue> Out;
	for (const FTextTable& Table : TextTables)
	{
		if (Table.Culture.Equals(DefaultCulture, ESearchCase::IgnoreCase))
		{
			continue;
		}
		for (const TPair<FName, FString>& String : Table.Strings)
		{
			if (!InDefault.Contains(String.Key))
			{
				Out.Add({ String.Key, Table.Culture, Table.File });
			}
		}
	}
	SortIssues(Out);
	return Out;
}

FName FLithosRegistry::GetTextKey(FName TypeName, FName RecordID, FName Field) const
{
	if (const FLithosRecord* Record = Records.Find(FLithosKey(TypeName, RecordID)))
	{
		if (const FName* Explicit = Record->TextKeys.Find(Field))
		{
			return *Explicit;
		}
	}
	return Lithos::TextKey(TypeName, RecordID, Field);
}
