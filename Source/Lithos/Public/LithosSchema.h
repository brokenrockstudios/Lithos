// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "LithosJson.h"

class FLithosRegistry;
struct FLithosTypeDesc;

/**
 * JSON Schema (draft-07) per registered record type, generated from reflection (T-141). VS Code and agents get completion, tooltips,
 * enum names, clamps and tag categories in `.jsonc` records that name the schema in `$schema`.
 *
 * Tooltips, clamps (`ClampMin`/`ClampMax`) and tag categories (`Categories`) come from UPROPERTY metadata, which only exists with
 * editor-only data: generate in the editor (the tests and `Lithos.WriteSchemas` do). Without it the schema keeps types, names and enums.
 */
namespace Lithos
{
	/** Folder below a Data root that holds the generated schemas: `Content/Data/Schema/`. Not a record folder. */
	LITHOS_API extern const TCHAR* const SchemaFolder;

	/** `<TypeName>.schema.jsonc`. Not `.json`: the editor's import factory claims `.json` under Content (see the proposal's file format section). */
	LITHOS_API FString SchemaFileName(const FLithosTypeDesc& Desc);

	/**
	 * The schema of one record type as text: tab indented, fields in declaration order, no timestamps, so the same code and headers
	 * always give the same bytes. Accepts the reserved keys (`$schema`, `Extends`, `Abstract`, `TextKeys`) and every member of the struct.
	 */
	LITHOS_API FString BuildSchemaText(const FLithosTypeDesc& Desc);

	/**
	 * What a record's `$schema` must say, as a path relative to the record file.
	 * @param RelativePath The file below its Data root with forward slashes, e.g. "Hitscan/Bullet/556x45.jsonc".
	 */
	LITHOS_API FString SchemaReference(const FLithosTypeDesc& Desc, const FString& RelativePath);

	/** Writes one `<Type>.schema.jsonc` per registered type into Directory (created if missing). Returns the files written. */
	LITHOS_API TArray<FString> WriteSchemas(const FLithosRegistry& Registry, const FString& Directory);

	/**
	 * Checks a parsed JSON value against a schema from BuildSchemaText. Understands only what the generator writes: `type`, `enum`,
	 * `properties`, `required`, `additionalProperties: false`, `items`, `minItems`, `maxItems`, `minimum`, `maximum`, `pattern`,
	 * `oneOf` and local `$ref`. A schema that uses anything else is reported, never silently accepted.
	 * @return true when Value is valid; otherwise OutErrors has one entry per problem with the position of the offending value.
	 */
	LITHOS_API bool ValidateAgainstSchema(const FRockJsonNode& Schema, const FRockJsonNode& Value, TArray<FLithosError>& OutErrors);
}
