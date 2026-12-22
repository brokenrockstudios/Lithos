// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "LithosKey.h"

class FLithosRegistry;

/** One place in a record file that names another record by ID: an `Extends` value, or the `ID` of a FLithosId field (T-232). */
struct LITHOS_API FLithosReference
{
	/** The record whose file holds the reference. */
	FLithosKey Referrer;
	/** The file as the registry knows it (FLithosRecord::Layers). */
	FString File;
	/** `Extends`, or the dotted path of the field (`Drops[1].Item`). */
	FString Field;
	int32 Line = 0;
	/** Character range of the ID string, quotes included, in the file text. */
	int32 Begin = -1;
	int32 End = -1;
};

namespace Lithos
{
	/**
	 * How the rename, move and delete actions touch files. The editor fills it with source control (check out before write, move and delete as
	 * Perforce operations in the default changelist); tests fill it with an in-memory map. Every member must be set except UndoCheckOut.
	 */
	struct LITHOS_API FLithosFileAccess
	{
		TFunction<bool(const FString& File, FString& OutText)> Read;
		/** Makes File writable. False with OutError when it cannot be (another user holds it, Perforce is off line). */
		TFunction<bool(const FString& File, FString& OutError)> CheckOut;
		TFunction<bool(const FString& File, const FString& Text, FString& OutError)> Write;
		/** Gives up a check out that ApplyReferenceEdits made before a later file failed; optional. The editor leaves it unset: a file it checked out stays checked out, unchanged, rather than risk reverting edits the user already had in it. */
		TFunction<void(const FString& File)> UndoCheckOut;
		/** Deletes a file (the editor marks it for delete in source control). Only DeleteRecordFile uses it. */
		TFunction<bool(const FString& File, FString& OutError)> Delete;

		/** Plain disk, no source control: files are written in place as UTF-8 without a BOM, read-only files fail CheckOut. */
		static FLithosFileAccess Disk();
	};

	/** What renaming a record would do, found without changing anything. */
	struct LITHOS_API FLithosRenamePlan
	{
		FLithosKey From;
		FName NewID;
		/** The record's own file, and where it goes (same folder, new name). */
		FString File;
		FString NewFile;
		/** Every `Extends` and record-reference field that names From; these get rewritten. */
		TArray<FLithosReference> References;
		/** File to its text after the rewrite, for every file in References. */
		TMap<FString, FString> NewTexts;
		/** File to its text as read, so a failed rename can put it back. */
		TMap<FString, FString> OldTexts;
		/** Things the rename cannot do or check: item definitions and assets that name the ID, files that failed to load. */
		TArray<FText> Warnings;

		/** The files that will be edited (the referrers), sorted, without duplicates. */
		TArray<FString> GetEditedFiles() const;
	};

	/** What deleting a record would do. */
	struct LITHOS_API FLithosDeletePlan
	{
		FLithosKey Key;
		FString File;
		/** Every record file that names Key. A delete with any of these is refused unless forced. */
		TArray<FLithosReference> References;
		TArray<FText> Warnings;
	};

	/** The reference fields of every record that name Target: `Extends`, and each FLithosId (read through the schema, so a field of another type of the same ID is not counted). */
	LITHOS_API TArray<FLithosReference> FindReferences(const FLithosRegistry& Registry, const FLithosKey& Target, const FLithosFileAccess& Access, TArray<FText>* OutWarnings = nullptr);

	/**
	 * Previews renaming From to NewID: the references to rewrite and their new file text. Changes nothing.
	 * Fails (OutError set) for an unknown record, a record with several layers (a mod's replacement or patch), a name that is not a valid ID,
	 * an ID the type already has, or a file whose text no longer matches what the registry parsed (reload first).
	 */
	LITHOS_API bool PlanRename(const FLithosRegistry& Registry, const FLithosKey& From, FName NewID, const FLithosFileAccess& Access, FLithosRenamePlan& OutPlan, FText& OutError);

	/**
	 * Rewrites the references of a plan, all or none: every edited file is checked out first, and only when all of them are writable
	 * are the new texts written. A failed check out or write leaves every file as it was. Does not move the record's own file; the caller does that
	 * through source control and calls RevertReferenceEdits if the move fails.
	 */
	LITHOS_API bool ApplyReferenceEdits(const FLithosRenamePlan& Plan, const FLithosFileAccess& Access, FText& OutError);

	/** Puts the old text back into every edited file of a plan whose rename failed after ApplyReferenceEdits. */
	LITHOS_API void RevertReferenceEdits(const FLithosRenamePlan& Plan, const FLithosFileAccess& Access);

	/** Previews deleting Key: the references that name it. Changes nothing. Fails (OutError) for an unknown record or one with several layers. */
	LITHOS_API bool PlanDelete(const FLithosRegistry& Registry, const FLithosKey& Key, const FLithosFileAccess& Access, FLithosDeletePlan& OutPlan, FText& OutError);

	/** Whether the delete may go ahead: false with OutError listing the references when others name the record and bForce is not set. */
	LITHOS_API bool CheckDelete(const FLithosDeletePlan& Plan, bool bForce, FText& OutError);

	/** Plans, checks (CheckDelete) and deletes the record's file through Access.Delete. Records that name it keep a dangling reference when bForce is set; the reference test reports them. */
	LITHOS_API bool DeleteRecordFile(const FLithosRegistry& Registry, const FLithosKey& Key, const FLithosFileAccess& Access, bool bForce, FText& OutError);

	/** One line per reference ("Shot/Rifle: Extends (Shots/Rifle.jsonc line 3)"), at most Max of them. */
	LITHOS_API FText DescribeReferences(const TArray<FLithosReference>& References, int32 Max = 10);

	/** The warning every rename and delete carries: item definitions and other assets that name the ID are not edited or checked. */
	LITHOS_API FText AssetReferenceWarning();
}
