// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "LithosTestTypes.h"

#include "LithosMapTestTypes.generated.h"

/** A plain struct as a map value: merges field by field under one key (T-360). */
USTRUCT()
struct FLithosTestMapEntry
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Weight = 0;

	UPROPERTY()
	FString Note;
};

/** Every kind of string-keyed map a record may hold (T-360). */
USTRUCT()
struct FLithosTestMapDef
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Count = 0;

	/** Loot weights by name. */
	UPROPERTY()
	TMap<FName, float> Numbers;

	UPROPERTY()
	TMap<FString, FString> Labels;

	/** Declares the input Level, as attribute profiles will. */
	UPROPERTY()
	TMap<FName, FLithosValue> Values;

	UPROPERTY()
	TMap<FName, FLithosTestMapEntry> Entries;

	/** A registered record type as the value: each may carry Base. */
	UPROPERTY()
	TMap<FName, FLithosTestBaseEntry_Gun> Guns;

	UPROPERTY(meta=(LithosType="Thing"))
	TMap<FName, FLithosId> Links;
};

USTRUCT()
struct FLithosTestIntKeyMapDef
{
	GENERATED_BODY()

	UPROPERTY()
	TMap<int32, float> ByLevel;
};

USTRUCT()
struct FLithosTestObjectMapDef
{
	GENERATED_BODY()

	UPROPERTY()
	TMap<FName, TObjectPtr<UObject>> Objects;
};

/** An object pointer one struct down inside the map's value. */
USTRUCT()
struct FLithosTestObjectInMapValueDef
{
	GENERATED_BODY()

	UPROPERTY()
	TMap<FName, FLithosTestObjectDef> Holders;
};

USTRUCT()
struct FLithosTestSetDef
{
	GENERATED_BODY()

	UPROPERTY()
	TSet<FName> Names;
};
