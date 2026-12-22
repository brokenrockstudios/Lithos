// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FLithosRegistry;
struct FLithosKey;

/**
 * The record editor (T-159): double-clicking a record in the Content Browser opens a details panel over its resolved definition.
 * A value that differs from the parent's shows a reset arrow (reset to parent); a value without one is inherited. Save writes only the
 * changed values into the file's text (Lithos::PatchRecordText), so comments and layout survive, and checks the file out in source control.
 */
namespace LithosEditor
{
	/** The loaded record whose file is Filename (a path on disk), or false when no record of the registry came from that file. */
	LITHOSEDITOR_API bool FindRecordForFile(const FLithosRegistry& Registry, const FString& Filename, FLithosKey& OutKey);

	/**
	 * Like FindRecordForFile, but also matches a file that a mod or user layer overrides (a lower layer of the record). The editor opens
	 * those read-only. Other callers (rename, delete) must keep using FindRecordForFile, which only knows the top file.
	 */
	LITHOSEDITOR_API bool FindRecordForLayerFile(const FLithosRegistry& Registry, const FString& Filename, FLithosKey& OutKey);

	/**
	 * True when saving Filename as the record Key would write into a file whose values do not count (a layer above it wins). OutRoot is the
	 * root of the top layer, for the "overridden by <root>" line. False when Filename is the top layer or the record is unknown.
	 */
	LITHOSEDITOR_API bool IsOverridden(const FLithosRegistry& Registry, const FLithosKey& Key, const FString& Filename, FName& OutRoot);

	/**
	 * Writes NewText to the record file Filename. Nothing is written when NewText is what the file already holds (the file stays byte identical,
	 * keeps its time stamp and is not checked out). Refuses when the file no longer holds ExpectedCurrent (it changed on disk since the editor read it).
	 * Checks the file out through source control when bUseSourceControl is set and source control is on (tests pass false); a read-only file that could not be checked out is an error, never forced writable.
	 * The file's UTF-8 byte order mark, if it has one, is kept.
	 */
	LITHOSEDITOR_API bool SaveRecordText(const FString& Filename, const FString& ExpectedCurrent, const FString& NewText, FText& OutError, bool bUseSourceControl = true);

	/** Opens (or brings to the front) the record editor window for a record file. False when the file is not a loaded record, with OutError saying why. */
	LITHOSEDITOR_API bool OpenRecordEditor(const FString& Filename, FText& OutError);
}
