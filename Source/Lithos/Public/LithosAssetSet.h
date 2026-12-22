// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "RockAssetRef.h"

#include "LithosAssetSet.generated.h"


/** One alias of an asset set record. */
USTRUCT()
struct LITHOS_API FRockAssetSetEntryDefinition
{
	GENERATED_BODY()

	/** The name after the dot of `@Set.Alias`. */
	UPROPERTY()
	FName Alias;

	/** A full path, or another alias. */
	UPROPERTY()
	FRockAssetRef Asset;
};

/**
 * An asset set (T-784): the record ID is the set name, `Content/Data/AssetSets/Spectating.jsonc` defines `@Spectating.Timer` and so on.
 * `Assets` is a list of `{ "Alias": ..., "Asset": ... }` rows because Lithos has no map member yet. Lithos only holds the record;
 * the game converts it for the asset catalog (FenAssetSetBridge in LyraGame, T-1055).
 *
 *   { "bPreload": true, "Assets": [ { "Alias": "Timer", "Asset": "/Game/UI/Respawn/W_SpectatingTimer" } ] }
 */
USTRUCT()
struct LITHOS_API FRockAssetSetDefinition
{
	GENERATED_BODY()

	/** Load and hold every asset of the set as soon as it is registered. */
	UPROPERTY()
	bool bPreload = false;

	/** Asking for one alias loads the whole set under that one handle. */
	UPROPERTY()
	bool bLoadWholeGroup = false;

	UPROPERTY()
	TArray<FRockAssetSetEntryDefinition> Assets;
};

namespace Lithos
{
	/** The type name and folder of asset sets: records are `Content/Data/AssetSets/<SetName>.jsonc`. */
	LITHOS_API extern const FName AssetSetTypeName;
}
