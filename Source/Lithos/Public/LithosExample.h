// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "NativeGameplayTags.h"

#include "LithosExample.generated.h"

class FLithosRegistry;

LITHOS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_Lithos_Example_Kind_Plain);
LITHOS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_Lithos_Example_Kind_Fancy);

UENUM()
enum class ELithosExampleMode : uint8
{
	Slow,
	Normal,
	Fast,
};

/** One row of the example's list. */
USTRUCT()
struct FLithosExampleEntry
{
	GENERATED_BODY()

	UPROPERTY()
	FName Label;

	UPROPERTY()
	int32 Weight = 1;
};

/**
 * The built-in example record type, shipped in every build as a debug aid for modders: records of it live in
 * `Content/Data/Examples/`, and `Lithos.List` and `Lithos.Show` show what the loader made of them.
 * Nothing in the game reads it. Its text fields (DisplayName, Description, Tooltip) are not members: the text lives in `Content/Data/Text/<culture>.jsonc`
 * under the keys `<RecordID>.<Field>` (T-189). Names a program compares against belong in a FName or tag member instead.
 */
USTRUCT()
struct LITHOS_API FLithosExampleDefinition
{
	GENERATED_BODY()

	UPROPERTY()
	float Speed = 1.f;

	UPROPERTY()
	int32 Count = 1;

	UPROPERTY()
	bool bEnabled = true;

	UPROPERTY()
	ELithosExampleMode Mode = ELithosExampleMode::Normal;

	UPROPERTY()
	FGameplayTag Kind;

	UPROPERTY()
	TArray<FLithosExampleEntry> Entries;
};

namespace Lithos
{
	/** The type name and folder of the example: records are `Content/Data/Examples/<Name>.jsonc`, IDs `Example.<Name>`. */
	LITHOS_API extern const FName ExampleTypeName;

	/** Registers the types the plugin ships (today the example). Returns false and fills OutError when one is refused. */
	LITHOS_API bool RegisterBuiltInTypes(FLithosRegistry& Registry, FString& OutError);
}
