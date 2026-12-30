// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "LithosJson.h"

class UScriptStruct;
class FProperty;

namespace Lithos
{
	class IAssetResolver;

	/** True when the struct holds only what a record may hold (see FLithosRegistry::RegisterType). */
	bool ValidateStructType(const UScriptStruct* Struct, FString& OutError);

	/** The engine math structs a record may hold as members (T-1018): vector and rotator are `[a, b, c]`, colors a hex string. */
	enum class EMathStruct : uint8 { None, Vector, Rotator, LinearColor, Color };

	/** Which math struct this is, or None. */
	EMathStruct GetMathStruct(const UScriptStruct* Struct);

	/** Reads "RRGGBB" or "RRGGBBAA" (hex digits only, alpha FF when omitted). False for anything else. */
	bool ParseHexColor(const FString& Text, FColor& Out);

	/** "RRGGBB", or "RRGGBBAA" when alpha is not 255. */
	FString ColorToHex(const FColor& Color);

	/** True for a `TArray<FInstancedStruct>` member (T-985). Its `BaseStruct` metadata names the struct entries must derive from. */
	bool IsInstancedList(const FProperty* Property);

	/**
	 * The struct the entries of an instanced list must derive from: its `BaseStruct` metadata, or in a game build, which has none, what
	 * LITHOS_LIST_BASE declared. Null with an empty OutError when there is neither; null with an error when the metadata names no struct.
	 */
	const UScriptStruct* ResolveInstancedBase(const FProperty* List, FString& OutError);

	/** Every struct an entry of Base may use (Base and its children), sorted by name. Walks all structs: editor and tests, not load. */
	TArray<const UScriptStruct*> GetInstancedChoices(const UScriptStruct* Base);

	/** The name a record uses for Struct: its name without prefix, minus `<Base>_` when it starts with that (`Sound` for `FRockItemFragment_Sound`). */
	FString InstancedTypeName(const UScriptStruct* Base, const UScriptStruct* Struct);

	/** The struct a record's `Type` names (the short or the full name), or null. Does not check it derives from the base. */
	const UScriptStruct* FindInstancedStruct(const UScriptStruct* Base, const FString& TypeName);

	/** The "Name" of a list entry's JSON ("" without one). An entry is identified by its struct type and this name: one per pair per list, so a list can hold several entries of a type when they are named. */
	FString InstancedEntryName(const FRockJsonNode& Entry);

	/** Reserved key of an object inside a record (an instanced-list entry or a struct member): the ID of a record of the type registered for that object's struct, layered under it (T-1013). */
	extern const TCHAR* const KeyEntryBase;

	/**
	 * Supplies the merged JSON of the record an entry's `"Base"` names. Gets the entry's struct and the `Base` node (for its file and line);
	 * returns false after reporting the problem itself, and the entry is then left as it is.
	 */
	using FBaseLayerResolver = TFunction<bool(const UScriptStruct* EntryStruct, const FRockJsonNode& BaseNode, FRockJsonNode& OutLayer)>;

	/**
	 * Layers Over on Base the way `Extends` does: like MergeJson, except that an instanced list merges by struct type (one entry per
	 * type and Name; the child's entry merges field by field over the parent's, a new type is added, `"$remove": true` drops the parent's).
	 * With a Resolver, a `Base` on an entry or on a struct member of Over becomes the lowest layer under the parent's object (T-1013); call
	 * ExpandEntryBases on the result for objects the parent did not have. Without one, `Base` is an ordinary key.
	 */
	void MergeRecordJson(const UScriptStruct* Struct, FRockJsonNode& Base, const FRockJsonNode& Over, const FBaseLayerResolver* Resolver = nullptr);

	/**
	 * Replaces every object with a `Base` (an entry of an instanced list or a struct member, at any depth below Node) by the base record's
	 * JSON with the object's own fields merged on top. Run on a record after its merge, for the objects that had no parent object to put between the two.
	 */
	void ExpandEntryBases(const UScriptStruct* Struct, FRockJsonNode& Node, const FBaseLayerResolver& Resolver);

	/**
	 * Fills Data (an initialized Struct) from an object node through reflection. Every problem (unknown field, wrong type,
	 * out of range, unknown tag or enum name) is added with the file and line of the offending value.
	 * @return true when nothing was added to OutErrors.
	 */
	bool ConvertNodeToStruct(const FRockJsonNode& Node, const UScriptStruct* Struct, void* Data, const FString& Record, TArray<FLithosError>& OutErrors, const IAssetResolver* Resolver = nullptr);
}
