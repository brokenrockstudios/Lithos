// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "LithosJson.h"
#include "LithosKey.h"
#include "UObject/StructOnScope.h"

class FLithosRegistry;
class FProperty;
class UScriptStruct;

namespace Lithos
{
	class IAssetResolver;

	/** Structural equality of two nodes: same type and value, objects by field name (order ignored), numbers exactly. Positions are not compared. */
	LITHOS_API bool NodesEqual(const FRockJsonNode& A, const FRockJsonNode& B);

	/** A node on one line, the way records write short values: `{ "A": 1, "B": [1, 2] }`. */
	LITHOS_API FString NodeToCompactText(const FRockJsonNode& Node);

	/**
	 * The reverse of ConvertNodeToStruct: every field of the struct as a node (the full tree, defaults included). A float becomes the
	 * shortest number that reads back as the same float, so 0.1f is written 0.1. An asset reference writes the string it was read from.
	 * Used to compare two states of a definition; the result is not meant to be saved as the record.
	 */
	LITHOS_API FRockJsonNode StructToNode(const UScriptStruct* Struct, const void* Data);

	/**
	 * Edits a record file's text so that it says Desired and nothing else changes: comments, layout, key order and every value that
	 * did not change stay byte for byte. This is the record editor's save (T-159).
	 *
	 * @param Text The file as it is on disk.
	 * @param Baseline The full tree the editor was opened on (StructToNode of the resolved definition).
	 * @param Desired The full tree now (StructToNode of the edited definition).
	 * @param ParentBaseline The same tree for the parent record, or for the struct's defaults when there is none. A value edited to equal
	 *        this one is removed from the file (it inherits again) instead of written.
	 * What it does for each value that differs between Desired and Baseline:
	 *  - set in the file: its text is replaced in place (an array of the same length, such as a curve, keeps its layout, only the changed numbers are replaced);
	 *  - equal to the parent's value: the field is removed, with its line and trailing comma (and its object, once that is empty and holds no comment);
	 *  - not in the file: appended to the object it belongs in, in the file's indent and line ending.
	 * `Extends`, `Abstract`, `TextKeys` and `$schema` are never touched. With nothing changed, OutText is Text.
	 * With Struct (the record's definition struct), map members (T-360) also lose keys: a key the edit removed goes from the file when
	 * only this file had it, and is written as `"Key": null` when the parent has it. Without Struct a removed map key is not written.
	 * @return false with OutError set when Text does not parse or the edit could not be made safely; OutText is then Text.
	 */
	LITHOS_API bool PatchRecordText(const FString& Text, const FRockJsonNode& Baseline, const FRockJsonNode& Desired, const FRockJsonNode& ParentBaseline, FString& OutText, FString& OutError,
		const UScriptStruct* Struct = nullptr);
}

/**
 * One record open for editing (T-159): the definition struct filled from the resolved record, the same for its parent, and the
 * file text, so that the edited struct can be written back with Lithos::PatchRecordText.
 * Pure code, no UI; the Slate editor in LithosEditor wraps it. Only the reflected fields are edited: a type's Bake step does not run.
 */
class LITHOS_API FLithosRecordEdit
{
public:
	/** Opens a record of the registry. Fails (OutError set) for an unknown record or one whose merged data does not convert. FileText is the file as on disk. */
	static TSharedPtr<FLithosRecordEdit> Create(const FLithosRegistry& Registry, const FLithosKey& Key, const FString& FileText, FString& OutError);

	/** The same from nodes (tests). ParentMerged is null for a record with no parent; the struct's defaults stand in for it. */
	static TSharedPtr<FLithosRecordEdit> CreateFromNodes(const UScriptStruct* Struct, const FRockJsonNode& Merged, const FRockJsonNode* ParentMerged, const FString& FileText,
		const Lithos::IAssetResolver* Resolver, FString& OutError);

	/** The struct being edited; hand it to a details view. */
	TSharedRef<FStructOnScope> GetEditedStruct() const { return Edited; }
	const UScriptStruct* GetStruct() const { return Struct; }

	/** The parent record's ID, or None. */
	FName GetParent() const { return Parent; }

	/** True when the edited struct no longer equals the one the editor opened on. */
	bool IsDirty() const;

	/** The file text with the edits applied (see Lithos::PatchRecordText). With no edits OutText is the file text, byte for byte. */
	bool BuildText(FString& OutText, FString& OutError) const;

	/** Throws the edits away: the struct goes back to the resolved record. */
	void RevertEdits();

	/** The edits are on disk as SavedText: that text and the edited struct are the new starting point (IsDirty is false). */
	void MarkSaved(const FString& SavedText);

	/** The file text this edit was opened on. */
	const FString& GetFileText() const { return FileText; }

	/**
	 * The dotted path of a value in the edited struct, `Fire.ShotInterval` or `Penetration[2].EnergyCost`, from the address and property a
	 * details view row reports. Empty when the pair is not part of the struct (an array element's property is the array's Inner).
	 */
	FString FindPath(const void* Address, const FProperty* Property) const;

	/** True when the value at Path differs from the parent's (or the default's, with no parent): it is set here, not inherited. */
	bool DiffersFromParent(const FString& Path) const;

	/** Copies the parent's value at Path into the edited struct. An array element the parent does not have resets the whole array. False for an unknown path. */
	bool ResetToParent(const FString& Path);

private:
	const UScriptStruct* Struct = nullptr;
	TSharedRef<FStructOnScope> Edited = MakeShared<FStructOnScope>();
	TSharedPtr<FStructOnScope> Original;
	TSharedPtr<FStructOnScope> ParentValues;
	FRockJsonNode Baseline;
	FRockJsonNode ParentBaseline;
	FString FileText;
	FName Parent;
};
