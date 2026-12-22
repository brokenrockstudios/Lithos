// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class IAssetRegistry;

/** One asset of the index: what the Asset Registry knows without loading it (T-782). */
struct FRockAssetIndexEntry
{
	/** Package path, e.g. "/Game/Weapons/IronCrossbow/SK_IronCrossbow". */
	FString Path;
	/** Short class name, e.g. "SkeletalMesh". */
	FString Class;
	/** Package path of the skeleton (skeletal meshes, animations), empty otherwise. */
	FString Skeleton;
	/** Package path of the parent (material instances), empty otherwise. */
	FString Parent;
};

/**
 * Asset index for agents and tools that cannot open the editor: path, class, skeleton and material parent of every asset, written as
 * `*.g.jsonc` files under `game/AssetIndex/`. `Roots/<Root>.g.jsonc` holds the shipped content (one file per top-level `/Game` folder, a
 * root over the size limit is split by its first sub folder), `RAW/<Pack>.g.jsonc` one marketplace pack of `/Game/RAW`. Never read at
 * runtime, never staged, never edited by hand. Design and numbers: `Docs/Proposals/TextAssetReferences.md`, Lithos DevNotes "T-780".
 */
namespace LithosEditor
{
	/** Folder of the generated files below the project directory. */
	LITHOSEDITOR_API extern const TCHAR* const AssetIndexFolder;
	/** Subfolders of the index: shipped roots and RAW packs. A file key starts with one of them plus a slash. */
	LITHOSEDITOR_API extern const TCHAR* const AssetIndexRootsFolder;
	LITHOSEDITOR_API extern const TCHAR* const AssetIndexRawFolder;

	/** Default size limit of one file, in characters. A root above it is split by first sub folder. */
	constexpr int32 AssetIndexMaxFileChars = 1000000;

	/** `<Project>/AssetIndex`. */
	LITHOSEDITOR_API FString AssetIndexDirectory();

	/**
	 * Whether an asset belongs in the index: below `/Game`, not in `Developers`, `Temp`, `Collections` or the external actor and object
	 * folders, and not a class no record can name (textures, render targets, redirectors).
	 */
	LITHOSEDITOR_API bool IsIndexed(const FString& PackagePath, const FString& ClassName);

	/** The package path inside an Asset Registry tag value: `Class'/Game/A/B.B'`, `/Game/A/B.B` and `/Game/A/B` all give `/Game/A/B`. Empty for "None". */
	LITHOSEDITOR_API FString PackagePathFromTag(const FString& TagValue);

	/** Every asset of the registry below `/Game` (waits for the scan to finish first). Not filtered; BuildAssetIndexFiles does that. */
	LITHOSEDITOR_API TArray<FRockAssetIndexEntry> GatherAssetIndexEntries(IAssetRegistry& Registry);

	/**
	 * The index as file text, keyed by the path below `AssetIndex/` with forward slashes ("Roots/Weapons.g.jsonc", "RAW/StylArts.g.jsonc").
	 * Entries sorted by path, one JSON object per line, LF line endings, no timestamps: the same registry always gives the same bytes.
	 */
	LITHOSEDITOR_API TMap<FString, FString> BuildAssetIndexFiles(const TArray<FRockAssetIndexEntry>& Entries, int32 MaxFileChars = AssetIndexMaxFileChars);

	/** Writes the files that differ from what is on disk (read-only flag cleared first). Returns the files written. */
	LITHOSEDITOR_API TArray<FString> WriteAssetIndexFiles(const TMap<FString, FString>& Files, const FString& Directory);
}
