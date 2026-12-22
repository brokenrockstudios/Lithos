// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "ContentBrowserFileDataPayload.h"
#include "CoreMinimal.h"
#include "LithosRename.h"

class FLithosRegistry;
struct FLithosTypeDesc;

/**
 * The Content Browser view of the Data folders (T-231): record files (`.jsonc`) show as items typed by their type folder, and Edit opens the record editor (T-159), or VS Code for a file that is not a loaded record.
 * Records can be created (in a type folder, with a parent picked first) and duplicated (T-158), renamed (the records that name the old ID are rewritten first, all or none),
 * moved between the folders of their own type (the ID does not change) and deleted unless another record names them (T-232). Copy stays refused.
 * Mount a Data folder on a `UContentBrowserFileDataSource` built from MakeFileConfig; the module does this for the game's `Content/Data` (`/Game/Data`).
 */
namespace LithosEditor
{
	/** Display name of the files that sit in no type folder (Schema, Text, NamePools). */
	LITHOSEDITOR_API extern const TCHAR* const OtherFilesTypeName;

	/**
	 * The type a file belongs to, from the first folder below the `Data` folder in its path
	 * (`/Game/Data/Hitscan/Bullet/9x19.jsonc` is the type whose Folder is "Hitscan"). NAME_None when no registered type owns that folder.
	 */
	LITHOSEDITOR_API FName FindTypeForPath(const FLithosRegistry& Registry, FStringView Path);

	/**
	 * The Content Browser mount for the Data folder of a mounted content path (T-295): `/MyPlugin/` on disk at `.../MyPlugin/Content/` gives `/MyPlugin/Data`.
	 * False for `/Game` (the module mounts that one itself), `/Engine`, `/Temp` and content paths without a `Data` folder.
	 */
	LITHOSEDITOR_API bool FindDataMount(const FString& AssetPath, const FString& FileSystemPath, FName& OutMountPath, FString& OutDiskPath);

	/** A stable color per type name, so the same type looks the same across sessions. */
	LITHOSEDITOR_API FLinearColor ColorForType(FName TypeName);

	/**
	 * The text of a new record file: the `$schema` line for its place and, when Parent is not None, `Extends`. Nothing else, so the record is its parent plus whatever the user adds.
	 * @param RelativePath The file below the Data folder, e.g. "Hitscan/Bullet/Rifle.jsonc".
	 */
	LITHOSEDITOR_API FString NewRecordText(const FLithosTypeDesc& Desc, const FString& RelativePath, FName Parent);

	/**
	 * Whether a new or duplicated record may be called Name: the file name rule of the registry (letters, digits, '_' and '-'), an ID no record of the type has yet,
	 * and no file of that name in the folder.
	 * @param InternalPath The pending record's content path (decides the type); @param Filename its path on disk (decides the folder).
	 */
	LITHOSEDITOR_API bool CheckNewRecordName(const FLithosRegistry& Registry, const FString& InternalPath, const FString& Filename, const FString& Name, FText* OutError);

	/**
	 * Writes a new record file at Filename (named by it, typed by InternalPath) and marks it for add through the editor's source control, into the default changelist.
	 * With source control off the file stays on disk only and a line is logged.
	 */
	LITHOSEDITOR_API bool CreateRecordFile(const FLithosRegistry& Registry, const FString& InternalPath, const FString& Filename, FName Parent, FText* OutError);

	/** Asks the user for the parent of a new record (a list of the type's records plus "no parent"). Returns false when cancelled. Modal. */
	LITHOSEDITOR_API bool PickParent(FName TypeName, const TArray<FName>& Candidates, FName& OutParent);

	/**
	 * File access for the rename, move and delete actions through the editor's source control: a file is checked out (or added) before it is written, the write keeps a
	 * byte order mark the file had, and a file that is still read-only afterwards (Perforce off line) fails the check out. Everything lands in the default changelist.
	 */
	LITHOSEDITOR_API Lithos::FLithosFileAccess MakeSourceControlFileAccess();

	/**
	 * Folder and file actions for `.jsonc` records: typed by folder through Registry (which must outlive the config), Create and Duplicate in type folders, Edit opens the record editor (T-159), or VS Code for a file that is not a loaded record.
	 * Delete is refused for a record others name (T-232). Rename and Move are done by ULithosFileDataSource, which this config's Can* checks belong to.
	 * Access reads the files that may name a record (the delete check).
	 */
	LITHOSEDITOR_API ContentBrowserFileData::FFileConfigData MakeFileConfig(const FLithosRegistry& Registry, const Lithos::FLithosFileAccess& Access);

	/** MakeFileConfig with MakeSourceControlFileAccess(). */
	LITHOSEDITOR_API ContentBrowserFileData::FFileConfigData MakeFileConfig(const FLithosRegistry& Registry);

	/** Opens a file in VS Code (`code` on the PATH), or in the default application for the file when VS Code cannot be started. */
	LITHOSEDITOR_API bool OpenInVSCode(const FString& Filename);
}
