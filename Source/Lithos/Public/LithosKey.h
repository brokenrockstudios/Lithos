// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

#include "LithosKey.generated.h"

/**
 * Names one record: its type and its ID. An ID is the record's file name and is unique per type only (T-229), so the same
 * name in two types is two records and every lookup carries the type.
 */
USTRUCT()
struct LITHOS_API FLithosKey
{
	GENERATED_BODY()

	UPROPERTY()
	FName Type;

	UPROPERTY()
	FName ID;

	FLithosKey() = default;
	FLithosKey(FName InType, FName InID) : Type(InType), ID(InID) {}

	bool operator==(const FLithosKey& Other) const { return Type == Other.Type && ID == Other.ID; }
	bool operator!=(const FLithosKey& Other) const { return !(*this == Other); }

	/** Type, then ID, each compared as text (the order of every list the registry returns). */
	bool LexicalLess(const FLithosKey& Other) const
	{
		return Type != Other.Type ? Type.LexicalLess(Other.Type) : ID.LexicalLess(Other.ID);
	}

	/** "Type/ID", for messages. */
	FString ToString() const { return Type.ToString() + TEXT("/") + ID.ToString(); }

	friend uint32 GetTypeHash(const FLithosKey& Key) { return HashCombine(GetTypeHash(Key.Type), GetTypeHash(Key.ID)); }
};
