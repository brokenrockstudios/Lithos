// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "LithosRegistry.h"

#include "LithosId.generated.h"

/**
 * Names one record from a property (T-222). An ID is unique per type only (T-229), so the type comes from the property:
 *
 *   UPROPERTY(EditAnywhere, meta=(LithosType="Mob")) FLithosId Mob;
 *   UPROPERTY(EditAnywhere, meta=(LithosType="Mob")) TArray<FLithosId> Mobs;
 *
 * The LithosEditor module draws it as a dropdown of that type's records, with a warning on an unknown or wrong-type ID and a
 * button that opens the record's file. A list that mixes types (a spawner holding mobs and items) leaves the meta off and sets
 * Type on each entry, which the picker then shows as a second dropdown.
 */
USTRUCT()
struct LITHOS_API FLithosId
{
	GENERATED_BODY()

	/** The record type, or None to use the property's `LithosType` meta. */
	UPROPERTY(EditAnywhere, Category = "Data")
	FName Type;

	/** The record's ID (its file name). */
	UPROPERTY(EditAnywhere, Category = "Data")
	FName ID;

	FLithosId() = default;
	explicit FLithosId(FName InID) : ID(InID) {}
	FLithosId(FName InType, FName InID) : Type(InType), ID(InID) {}

	bool IsNone() const { return ID.IsNone(); }

	/** The key this ID names: Type if set, else DefaultType (the property's `LithosType`). */
	FLithosKey ToKey(FName DefaultType = NAME_None) const { return FLithosKey(Type.IsNone() ? DefaultType : Type, ID); }

	/**
	 * The built definition this ID names, or null when it is unknown, abstract, failed to build or is not a T. Without a Type on the
	 * ID, the type is found from T's struct (see FLithosRegistry::FindDefinition); set Type, or use the overload, to be exact.
	 */
	template <typename T>
	const T* Get(const FLithosRegistry& Registry = FLithosRegistry::Get()) const
	{
		return Type.IsNone() ? Registry.FindDefinition<T>(ID) : Registry.FindDefinition<T>(Type, ID);
	}

	/** The definition in the named type (the property's `LithosType`); an ID of its own Type wins when set. */
	template <typename T>
	const T* Get(FName DefaultType, const FLithosRegistry& Registry = FLithosRegistry::Get()) const
	{
		return Registry.FindDefinition<T>(Type.IsNone() ? DefaultType : Type, ID);
	}

	bool operator==(const FLithosId& Other) const { return Type == Other.Type && ID == Other.ID; }
	bool operator!=(const FLithosId& Other) const { return !(*this == Other); }
	friend uint32 GetTypeHash(const FLithosId& Id) { return HashCombine(GetTypeHash(Id.Type), GetTypeHash(Id.ID)); }
};

namespace Lithos
{
	/** The IDs the picker offers for a type: every concrete, error-free record, sorted. Empty for an unknown type. */
	LITHOS_API TArray<FName> GetIdOptions(const FLithosRegistry& Registry, FName Type);

	/**
	 * Checks that Id names a built record. ExpectedType is the property's `LithosType` (None for a list that mixes types, where
	 * every ID must carry its own Type). Returns an empty string when it is fine, else one sentence saying what is wrong and what
	 * to do ("no Mob record named 'Wolff'", "'Pistol' is a Weapon record, not a Mob"). A None ID is a problem unless bAllowNone.
	 * For `IsDataValid`: add the message with the property name in front.
	 */
	LITHOS_API FString ValidateId(const FLithosRegistry& Registry, FName ExpectedType, const FLithosId& Id, bool bAllowNone = false);
}
