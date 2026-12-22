// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "RockAssetRef.h"
#include "LithosJson.h"
#include "LithosKey.h"
#include "UObject/Class.h"

class FLithosRegistry;

namespace Lithos::EngineText
{
	class FState;
}

/** One finding of the text file lint (T-195): a key in a text file, the language of that file and where it is. */
struct FLithosTextIssue
{
	FName Key;
	/** Lower case, as in the file name (`de`, `pt-br`). */
	FString Culture;
	/** Display path of the text file the key is in. */
	FString File;
};

namespace Lithos
{
	/**
	 * Root priorities. A higher priority wins a text lookup (the base game is the lowest layer, as in most moddable games).
	 * Plugins take 100 to 499 in mount order, mods 500 to 999 in load order (later wins), the user's own override is last.
	 */
	constexpr int32 PriorityCore = 0;
	constexpr int32 PriorityPlugin = 100;
	constexpr int32 PriorityMod = 500;
	constexpr int32 PriorityUser = 1000;

	/**
	 * What a root is (T-1056). Core and Plugin roots only add IDs: the same ID in two of them is an error. A Mod or User root that
	 * defines an existing ID replaces the record of the layer below it.
	 */
	enum class ERootKind : uint8
	{
		Core,
		Plugin,
		Mod,
		User,
	};

	/** The kind a root gets when AddRoot is given only a priority: below PriorityPlugin Core, below PriorityMod Plugin, below PriorityUser Mod, else User. */
	inline ERootKind KindForPriority(int32 Priority)
	{
		return Priority < PriorityPlugin ? ERootKind::Core : Priority < PriorityMod ? ERootKind::Plugin : Priority < PriorityUser ? ERootKind::Mod : ERootKind::User;
	}

	/** True for the kinds that may replace a record of a lower layer. */
	inline bool CanReplace(ERootKind Kind) { return Kind == ERootKind::Mod || Kind == ERootKind::User; }
}

/** One file a record came from: its root and display path. */
struct FLithosLayer
{
	FName Root;
	FString File;
	/** True when this file was a `"Patch": true` file merged onto the layer below (T-1057), false when it replaced or stands alone. */
	bool bPatch = false;
};

/**
 * One record: a file merged with its parents. The ID is the file name, never written in the file, and unique per type (T-229).
 * Nothing in here has been interpreted yet; see FLithosRegistry for the definition built from it.
 */
struct FLithosRecord
{
	FName ID;
	FName TypeName;
	/** The folders between the type folder and the file, with forward slashes ("Bullet"); empty when the file sits in the type folder. Organization only. */
	FString Folder;
	/** The root of the effective (top) layer: game, a plugin, a mod or the user. */
	FName Root;
	/** Display path of the effective (top) file, used in error messages. */
	FString SourceFile;
	/**
	 * Every layer this record came from, lowest first; the last one is Root/SourceFile. One entry unless a Mod or User root replaced
	 * the record (T-1056). Only the top layer's content is used; the rest is for errors and tools.
	 */
	TArray<FLithosLayer> Layers;
	/** True when the top layer is a `"Patch": true` file (T-1057): Own is the lower layers' Own with the patch merged on, so the top file alone is not the record. */
	bool bPatch = false;
	bool bAbstract = false;
	/** The parent record ID from the file's own `Extends` (an ID of the same type), or None. */
	FName Parent;
	/** Line of the `Extends` value, for errors. */
	int32 ParentLine = 0;
	/** The file's own `TextKeys` (text field to key): only what this file wrote. */
	TMap<FName, FName> OwnTextKeys;
	/** OwnTextKeys over the parents' (T-194). A field not in here uses the implicit key `<Type>.<RecordID>.<Field>`. */
	TMap<FName, FName> TextKeys;
	/** The file as written, minus the reserved keys (`Extends`, `Abstract`, `TextKeys`, `$schema`). */
	FRockJsonNode Own;
	/** Own merged over the parents, minus the reserved keys. Value positions point at whichever file wrote each value. */
	FRockJsonNode Merged;
};

/** Collects the problems of one bake step. */
struct FLithosBakeErrors
{
	TArray<FString> Messages;
	void Add(const FString& Message) { Messages.Add(Message); }
};

/** Describes one kind of record. Register with FLithosRegistry::RegisterType. */
struct FLithosTypeDesc
{
	/** The name of the kind, e.g. "Shot". Unique. */
	FName TypeName;
	/** The definition struct. Only plain data is allowed (see FLithosRegistry::RegisterType). */
	const UScriptStruct* Struct = nullptr;
	/** Folder under each Data root, e.g. "Shots". Unique. Folders below it are free organization; the file name is the record ID. */
	FString Folder;
	/**
	 * Optional bake step run after reflection filled the definition: validate ranges, resolve references to other records,
	 * bake curves, fill runtime fields. Report problems through Errors; a record with errors gets no definition.
	 */
	TFunction<void(const FLithosRegistry& Registry, const FLithosRecord& Record, void* Definition, FLithosBakeErrors& Errors)> Bake;
	/**
	 * Optional, for Lithos.List: gives a built definition's display name and one more short detail ("Speed 12, Fast").
	 * Without it the line shows only the ID, the type and where the file is.
	 */
	TFunction<void(const void* Definition, FString& OutName, FString& OutDetail)> Describe;
	/**
	 * Names of the text fields of this kind, e.g. "DisplayName". They are not members of the struct: the record holds no text, and
	 * the consumer asks Lithos::FieldText(Type, ID, "DisplayName"), which reads the key `<Type>.<RecordID>.DisplayName` from the text files,
	 * or the key the record names for it in `TextKeys`.
	 * Lithos.List reports every built record with no default-language string for one of these.
	 */
	TArray<FName> TextFields;
};

/** What the last Build() cost: time per stage and counts, for the load line in LogLithos and `Lithos.List`. */
struct LITHOS_API FLithosLoadReport
{
	/** Reading the files from disk (Rebuild / AddRootDirectory); 0 when the sources were added from strings. */
	double ScanMs = 0.0;
	/** Parsing every file into a record. */
	double ParseMs = 0.0;
	/** Text tables and `Extends` merging. */
	double MergeMs = 0.0;
	/** Converting merged records into definitions, including the type's Bake step. */
	double BuildMs = 0.0;
	/** Scan plus the three stages above. */
	double TotalMs = 0.0;
	/** Engine text (T-1188, after the build, not in TotalMs): string table, snapshot and the push to the localization manager; 0 without EnableEngineText. */
	double EngineTextMs = 0.0;
	/** The UpdateFromLocalizationResource part of EngineTextMs. */
	double EngineTextPushMs = 0.0;
	/** Keys in the string table, keys that went away on a reload included. */
	int32 EngineTextKeys = 0;

	/** Record files and text files given to Build(). */
	int32 RecordFiles = 0;
	int32 TextFiles = 0;
	int32 Records = 0;
	int32 Definitions = 0;
	int32 Errors = 0;
	/** UTF-8 size of the text given to Build(). */
	int64 Bytes = 0;

	/** The slowest records (parse, merge and build together), slowest first, at most 5. */
	TArray<TPair<FName, double>> Slowest;

	/** One line: total, stages, counts. */
	FString Summary() const;

	/** The Summary plus a line for the slowest records. */
	TArray<FString> Lines() const;
};

/**
 * Loads text records, merges `Extends` chains and builds typed, validated definitions.
 *
 * Pure code: it works on strings, so tests need no world. The game uses Get() and AddRootDirectory; tests make their own instance.
 * Callers only ever receive const definitions. Rebuild() (or Build()) replaces them all.
 */
class LITHOS_API FLithosRegistry
{
public:
	/** The game-wide registry. Types register at module startup; call Rebuild() once they have. */
	static FLithosRegistry& Get();

	/**
	 * Registers a kind of record. Refuses (returns false, error filled) when the name or folder is taken or the struct holds anything
	 * but bools, numbers, enums, strings, names, gameplay tags and nested structs or arrays of those: no object, class or soft references,
	 * except FRockAssetRef, the one way text names an asset (T-783).
	 */
	bool RegisterType(const FLithosTypeDesc& Desc, FString& OutError);

	/**
	 * Where FRockAssetRef values are resolved (T-783). Get() uses the live Asset Registry; a test registry has none until set, and then
	 * checks the form of a reference only (an alias is refused). Takes effect on the next Build().
	 */
	void SetAssetResolver(TSharedPtr<const Lithos::IAssetResolver> Resolver) { AssetResolver = MoveTemp(Resolver); }

	/** The resolver set for asset references, or null (the record editor converts records with it). */
	const Lithos::IAssetResolver* GetAssetResolver() const { return AssetResolver.Get(); }

	/** Removes a kind (its module unloaded). Built definitions stay until the next Rebuild(), so the caller rebuilds. */
	void RemoveType(FName TypeName) { Types.Remove(TypeName); }

	bool IsTypeRegistered(FName TypeName) const { return Types.Contains(TypeName); }

	/** The names of every registered kind, sorted. */
	TArray<FName> GetTypeNames() const;

	/** The registered description of a kind, or null. */
	const FLithosTypeDesc* FindType(FName TypeName) const { return Types.Find(TypeName); }

	/** The language every text lookup falls back to before showing the key. Default "en". */
	void SetDefaultCulture(const FString& Culture) { DefaultCulture = Culture; }
	const FString& GetDefaultCulture() const { return DefaultCulture; }

	/**
	 * The string for a text key, from the first language of Cultures that has it. Within one language the highest-priority root
	 * wins (a user override over a mod over a plugin over the game's own Content/Data). The default language is not added here.
	 */
	bool TryFindString(FName Key, const TArray<FString>& Cultures, FString& OutString) const;

	/**
	 * The text for a key in the given languages, as a culture-invariant FText: tries Cultures in order (each with all roots, see
	 * TryFindString), then the default language, and shows `[Key]` when no file has the key. Never null and never empty, so a missing
	 * string is visible on screen. It does not follow a language change; FindText(Key) does when engine text is on.
	 */
	FText FindText(FName Key, const TArray<FString>& Cultures) const;

	/**
	 * The text for a key in the game's language. With EnableEngineText (Get() has it) a key that is in any text file gives string-table
	 * text: it follows a language change and a reload, also in a copy kept in a definition or widget. A key in no file, or a registry
	 * without engine text, gives FindText(Key, <current language chain>), culture-invariant.
	 */
	FText FindText(FName Key) const;

	/**
	 * Serves this registry's text through the engine's localization from the next Build() on (T-1188): a runtime string table with
	 * each key's default-language string, and the Lithos localized text source for the other languages. TableId is the table id and
	 * the namespace of its entries; Get() uses Lithos::EngineTextTable, a test registry its own. Game text rules apply (T-1189):
	 * in the editor and PIE translations load only with Preview Game Language or `Localization.ForceLoadGameLocalizationInEditor`.
	 */
	void EnableEngineText(FName TableId);

	/** The table EnableEngineText set, or None. */
	FName GetEngineTextTable() const;

	/** The languages that have at least one text file, sorted. */
	TArray<FString> GetTextCultures() const;

	/**
	 * The text key of a record's text field: the key the record (or a parent it extends) names in `"TextKeys": { "DisplayName": "Weapon.Shared.Rifle" }`,
	 * else the implicit `<Type>.<RecordID>.<Field>` (the type is in it because an ID is unique per type only). Unknown records get the implicit key.
	 */
	FName GetTextKey(FName TypeName, FName RecordID, FName Field) const;

	/** Text keys of built records that have no string in the default language (explicit keys as named, else `<Type>.<RecordID>.<Field>`), sorted, no duplicates. */
	TArray<FName> GetMissingText() const;

	/**
	 * Keys in any text file (any language, any root) that no built record's text field uses, explicit `TextKeys` included. Typos and
	 * keys left behind by a renamed record. A key in two files is listed once per file. Sorted by file, then key.
	 */
	TArray<FLithosTextIssue> GetUnusedText() const;

	/**
	 * Keys in a text file of a non-default language that no default-language file (any root) has: a translation of a string that
	 * does not exist, or one the default language never got. Sorted by file, then key.
	 */
	TArray<FLithosTextIssue> GetUntranslatedText() const;

	/**
	 * Adds a root of the kind Lithos::KindForPriority gives its priority. Lower priority comes first; roots of one priority keep the
	 * order they were added in (the later wins, so mods are loaded in order).
	 * A duplicate ID within one root, or between Core and Plugin roots, is an error. A Mod or User root that defines an ID a lower
	 * layer already has replaces that record (see FLithosRecord::Layers); two mods doing so log a Warning naming both files and the
	 * later wins. `Extends` resolves against the effective record.
	 */
	void AddRoot(FName Root, int32 Priority);

	/** AddRoot with an explicit kind. */
	void AddRoot(FName Root, int32 Priority, Lithos::ERootKind Kind);

	/** The kind of a root; a root never added is a Core root. */
	Lithos::ERootKind GetRootKind(FName Root) const;

	/** The priority a root was added with; 0 for a root never added. */
	int32 GetRootPriority(FName Root) const;

	/** Warnings of the last Build() (a mod replacing another mod's record), also logged to LogLithos. Not errors: Build() still returns true. */
	const TArray<FLithosError>& GetWarnings() const { return Warnings; }

	/** Adds a root and reads every registered type's folder under Directory from disk. Returns the number of files read. */
	int32 AddRootDirectory(FName Root, int32 Priority, const FString& Directory);

	/**
	 * Adds one file's text. RelativePath is below the root's Data folder with forward slashes ("Shots/Arrow/Broadhead.jsonc": type folder,
	 * free folders, then the file name, which is the record ID).
	 * `Text/<culture>.jsonc` is a text file (flat object, key to string) of that language, not a record.
	 * Files outside every registered type folder, or without the .jsonc extension, are ignored (returns false).
	 */
	bool AddSource(FName Root, const FString& RelativePath, const FString& Text, const FString& DisplayFile = FString());

	/** Drops every record and definition and the added sources, but keeps types and roots. */
	void Clear();

	/** Re-reads every directory root and rebuilds. Sources added with AddSource are dropped. */
	void Rebuild();

	/**
	 * Rebuild() for a running game (T-140): returns the keys whose record or definition changed, appeared or went away (a child of a
	 * changed parent counts), sorted, and fires OnReloaded when there are any. Text-file changes alone report no key. Definitions
	 * are replaced, so callers must not hold a `const T*` across this call; look the record up again at use.
	 */
	TArray<FLithosKey> Reload();

	DECLARE_MULTICAST_DELEGATE_OneParam(FOnReloaded, const TArray<FLithosKey>& /*Changed*/);
	FOnReloaded& OnReloaded() { return ReloadedDelegate; }

	/**
	 * Parses, merges and builds everything added so far. Returns true when there were no errors. Replaces earlier results.
	 * Logs the load line (Log level, always) to LogLithos and a Warning when the total or a stage passes the budget (GetLoadWarnMs).
	 */
	bool Build();

	/** Timings of the last Build(), with the scan time of the reads that came before it. */
	const FLithosLoadReport& GetLoadReport() const { return LoadReport; }

	/** The over-budget limit in ms: this registry's override if set, else the `Lithos.LoadWarnMs` cvar (default 100). 0 or less never warns. */
	float GetLoadWarnMs() const;

	/** Overrides the cvar for this registry (tests). */
	void SetLoadWarnMs(float Milliseconds) { LoadWarnMsOverride = Milliseconds; }

	const TArray<FLithosError>& GetErrors() const { return Errors; }
	bool HasErrors() const { return Errors.Num() > 0; }
	/** Logs every error to LogLithos. */
	void LogErrors() const;

	const FLithosRecord* FindRecord(FName TypeName, FName ID) const { return Records.Find(FLithosKey(TypeName, ID)); }
	const FLithosRecord* FindRecord(const FLithosKey& Key) const { return Records.Find(Key); }

	/**
	 * The built definition of the type that holds T, or null when the ID is unknown in it, abstract, failed to build, or T is not
	 * a registered definition struct. If several types share one struct, the first (by type name) that has the ID answers; use the
	 * overload with the type to be exact.
	 */
	template <typename T>
	const T* FindDefinition(FName ID) const
	{
		return static_cast<const T*>(FindDefinitionByStruct(ID, T::StaticStruct()));
	}

	/** The built definition of ID in the named type, or null when that type has no such concrete, error-free record or it is not a T. */
	template <typename T>
	const T* FindDefinition(FName TypeName, FName ID) const
	{
		return static_cast<const T*>(FindDefinitionRaw(TypeName, ID, T::StaticStruct()));
	}

	const void* FindDefinitionRaw(FName TypeName, FName ID, const UScriptStruct* Struct) const;

	/** FindDefinitionRaw over every type registered with this struct. */
	const void* FindDefinitionByStruct(FName ID, const UScriptStruct* Struct) const;

	/** The built definition of any kind (memory and struct), or null for an unknown, abstract or failed record. */
	const FStructOnScope* FindDefinitionScope(const FLithosKey& Key) const
	{
		const TSharedPtr<FStructOnScope>* Found = Definitions.Find(Key);
		return Found ? Found->Get() : nullptr;
	}

	/** Keys of every record that parsed and merged, abstract ones included, sorted by type then ID. A record with a load error is only in GetErrors(). */
	TArray<FLithosKey> GetRecordKeys() const;

	/** IDs of every built definition of a kind, sorted. */
	TArray<FName> GetIDs(FName TypeName) const;

	/** Number of built (concrete, error-free) definitions. */
	int32 NumDefinitions() const { return Definitions.Num(); }

private:
	struct FSource
	{
		FName Root;
		FName TypeName;
		/** A `Text/<culture>.jsonc` file; TypeName is None. */
		bool bText = false;
		FString RelativePath;
		FString DisplayFile;
		FString Text;
	};

	struct FRootInfo
	{
		FName Name;
		int32 Priority = 0;
		Lithos::ERootKind Kind = Lithos::ERootKind::Core;
		FString Directory;
	};

	/** The strings of one language from one root. */
	struct FTextTable
	{
		FName Root;
		int32 Priority = 0;
		/** Lower case, as in the file name. */
		FString Culture;
		FString File;
		TMap<FName, FString> Strings;
	};

	void AddError(const FString& File, int32 Line, FName Record, const FString& Message);
	void BuildTextTables();
	/** Fills the string table and the text source from TextTables (EnableEngineText only) and times it into Report. */
	void PublishEngineText(FLithosLoadReport& Report);
	int32 ScanDirectory(FName Root, const FString& Directory);
	bool ResolveMerged(const FLithosKey& Key, TArray<FLithosKey>& Chain, TSet<FLithosKey>& Ok, TSet<FLithosKey>& Failed);

	TMap<FName, FLithosTypeDesc> Types;
	TSharedPtr<const Lithos::IAssetResolver> AssetResolver;
	TArray<FRootInfo> Roots;
	TArray<FSource> Sources;
	TMap<FLithosKey, FLithosRecord> Records;
	TMap<FLithosKey, TSharedPtr<FStructOnScope>> Definitions;
	TArray<FLithosError> Errors;
	TArray<FLithosError> Warnings;
	/** Files that could not be read while scanning; part of every Build()'s errors. */
	TArray<FLithosError> LoadErrors;
	/** Sorted by root priority, highest first. */
	TArray<FTextTable> TextTables;
	FString DefaultCulture = TEXT("en");
	/** Set by EnableEngineText; shared, so the type stays incomplete here. */
	TSharedPtr<Lithos::EngineText::FState> EngineText;
	FLithosLoadReport LoadReport;
	/** Disk read time since the last Build(); that Build() moves it into LoadReport. */
	double PendingScanSeconds = 0.0;
	TOptional<float> LoadWarnMsOverride;
	FOnReloaded ReloadedDelegate;
};
